#include "RiverlightUpperAirPilot.h"

#include "RiverlightUpperAirCoordinates.h"
#include "Animation/AnimSequence.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/SpringArmComponent.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightUpperAir, Log, All);

namespace
{
    constexpr double UpperAirBeaconHeightM = RiverlightUpperAirCoordinates::BeaconHeightMeters;
    constexpr double UpperAirStepSeconds = 1.0 / 120.0;
    constexpr double UpperAirTakeoffLiftM = 6.0;
    constexpr double UpperAirBoostClimbMps = 13500.0;
    constexpr double UpperAirBoostForwardMps = 2300.0;
    constexpr double UpperAirBrakeMps2 = 4400.0;
    constexpr double UpperAirBeaconRadiusM = 2000.0;
    constexpr double UpperAirBeaconHeightToleranceM = 1000.0;
    constexpr double UpperAirBeaconSpeedMps = 300.0;

    double UpperAirSmooth01(double X)
    {
        X = FMath::Clamp(X, 0.0, 1.0);
        return X * X * (3.0 - 2.0 * X);
    }

    FVector UpperAirIntegrate(FVector& Velocity, const FVector& Target, double Acceleration, double Step)
    {
        const FVector Difference = Target - Velocity;
        const double TargetTime = Difference.Size() / Acceleration;
        if (TargetTime <= UE_SMALL_NUMBER)
        {
            Velocity = Target;
            return Target * Step;
        }
        const double EngagedTime = FMath::Min(Step, TargetTime);
        const FVector Before = Velocity;
        Velocity = TargetTime <= Step ? Target : Before + Difference * (EngagedTime / TargetTime);
        return (Before + Velocity) * (0.5 * EngagedTime) + Velocity * (Step - EngagedTime);
    }

    double UpperAirDescentLimitMps(double HeightM)
    {
        // The playable drive reserves a much gentler near-surface stopping envelope.
        const double Slow = FMath::Clamp(HeightM, 0.0, 50.0);
        const double Medium = FMath::Clamp(HeightM - 50.0, 0.0, 1150.0);
        const double Upper = FMath::Max(0.0, HeightM - 1200.0);
        return FMath::Min(14000.0, FMath::Sqrt(9.0 + 2.0 * (19.0 * Slow + 230.0 * Medium + 4100.0 * Upper)));
    }
}

ARiverlightUpperAirPilot::ARiverlightUpperAirPilot()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;

    static ConstructorHelpers::FObjectFinder<UAnimSequence> UpperAirHover(
        TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Jump/MM_Fall_Loop.MM_Fall_Loop"));
    AirPose = UpperAirHover.Object;
}

void ARiverlightUpperAirPilot::BeginPlay()
{
    Super::BeginPlay();
    GroundMeshLocation = GetMesh()->GetRelativeLocation();
    GroundMeshRotation = GetMesh()->GetRelativeRotation().Quaternion();
    GroundCameraOffset = Boom->SocketOffset;
    GroundCameraFov = Camera->FieldOfView;
    GroundArmLength = Boom->TargetArmLength;
    bHasDatum = RiverlightGeodesy::TryMakeEnuFrame(RiverlightGeodesy::CoastalSurfaceAnchor, GeodeticFrame);
}

bool ARiverlightUpperAirPilot::CanTravel() const
{
    return !bInFlight && GetCharacterMovement()->IsMovingOnGround()
        && GetCharacterMovement()->CurrentFloor.IsWalkableFloor();
}

double ARiverlightUpperAirPilot::GetHeightM() const
{
    return FMath::Max(0.0, LocalFeetCm().Z) * 0.01;
}

double ARiverlightUpperAirPilot::GetEllipsoidHeightM() const
{
    return ReadGeodetic().HeightMeters;
}

double ARiverlightUpperAirPilot::GetSpeedMps() const
{
    return (bInFlight ? VelocityCm : GetVelocity()).Size() * 0.01;
}

FVector ARiverlightUpperAirPilot::GetBeaconPosition() const
{
    return RiverlightUpperAirCoordinates::BeaconFeet;
}

FVector ARiverlightUpperAirPilot::LocalFeetCm() const
{
    return GetActorLocation() - RiverlightUpperAirCoordinates::LaunchFloor
        - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
}

RiverlightGeodesy::FGeodeticCoordinate ARiverlightUpperAirPilot::ReadGeodetic() const
{
    RiverlightGeodesy::FGeodeticCoordinate Position = RiverlightGeodesy::CoastalSurfaceAnchor;
    Position.HeightMeters = GetHeightM();
    if (bHasDatum)
    {
        const FVector3d Ecef = GeodeticFrame.EnuToEcefMeters(RiverlightGeodesy::WorldCentimetersToEnuMeters(LocalFeetCm()));
        const bool bConverted = RiverlightGeodesy::TryEcefToGeodetic(Ecef, Position);
        ensureMsgf(bConverted, TEXT("Upper Air flight left the project geodesy fixture's valid domain."));
    }
    return Position;
}

FVector ARiverlightUpperAirPilot::ViewAxis(EAxis::Type Axis) const
{
    const double Yaw = GetController() ? GetController()->GetControlRotation().Yaw : GetActorRotation().Yaw;
    return FRotationMatrix(FRotator(0, Yaw, 0)).GetUnitAxis(Axis);
}

void ARiverlightUpperAirPilot::FlightAxisForward(float Value)
{
    ForwardInput = FMath::Clamp(Value, -1.f, 1.f);
    if (!bInFlight)
    {
        AddMovementInput(ViewAxis(EAxis::X), ForwardInput);
    }
}

void ARiverlightUpperAirPilot::FlightAxisRight(float Value)
{
    RightInput = FMath::Clamp(Value, -1.f, 1.f);
    if (!bInFlight)
    {
        AddMovementInput(ViewAxis(EAxis::Y), RightInput);
    }
}

void ARiverlightUpperAirPilot::SetClimbHeld(bool bHeld)
{
    bClimbHeld = bHeld;
    if (bHeld && bReturnAssisted)
    {
        CancelReturn(TEXT("climb"));
    }
}

void ARiverlightUpperAirPilot::SetDescentHeld(bool bHeld) { bDescentHeld = bHeld; }
void ARiverlightUpperAirPilot::SetBoostHeld(bool bHeld) { bBoostHeld = bHeld; }

void ARiverlightUpperAirPilot::SetBrakeHeld(bool bHeld)
{
    if (bHeld && !bBrakeHeld && bInFlight && GetSpeedMps() >= 0.8)
    {
        bBraceMeasured = true;
        BrakeStartedAt = SimSeconds;
        BrakeOrigin = GetActorLocation();
        BrakeEntryMps = GetSpeedMps();
        LogFlight(TEXT("brake_start"));
    }
    if (!bHeld)
    {
        bBraceMeasured = false;
    }
    bBrakeHeld = bHeld;
}

void ARiverlightUpperAirPilot::ClearFlightInput()
{
    ForwardInput = RightInput = 0.f;
    bClimbHeld = bDescentHeld = bBoostHeld = bBrakeHeld = bBraceMeasured = false;
    ConsumeMovementInputVector();
}

void ARiverlightUpperAirPilot::ToggleFlight()
{
    if (bInFlight)
    {
        if (bReturnAssisted)
        {
            CancelReturn(TEXT("toggle"));
        }
        else if (bBeaconRecorded)
        {
            bReturnAssisted = true;
            bReturnAligned = false;
            LogFlight(TEXT("return_armed"));
        }
        else
        {
            LogFlight(TEXT("return_rejected"), TEXT("reason=beacon_required"));
        }
        return;
    }
    if (!CanTravel())
    {
        LogFlight(TEXT("takeoff_rejected"), TEXT("reason=not_grounded"));
        return;
    }

    StopJumping();
    ClearFlightInput();
    UCharacterMovementComponent* Movement = GetCharacterMovement();
    Movement->StopMovementImmediately();
    Movement->SetMovementMode(MOVE_None);
    VelocityCm = FVector::ZeroVector;
    TakeoffTargetM = GetHeightM() + UpperAirTakeoffLiftM;
    bInFlight = bLifting = true;
    bReturnAssisted = bReturnAligned = bReportedSurveyAltitude = bWaitingForWalk = false;
    bReturnedToAnchor = false;
    TravelMeters = LongestStepMeters = LastStepMeters = 0.0;
    NextSample = SimSeconds + 0.5;
    LastCollision = SimSeconds - 1.0;
    if (AirPose)
    {
        GetMesh()->PlayAnimation(AirPose, true);
    }
    LogFlight(TEXT("takeoff"));
}

void ARiverlightUpperAirPilot::CancelReturn(const TCHAR* Reason)
{
    bReturnAssisted = bReturnAligned = false;
    LogFlight(TEXT("return_cancelled"), FString::Printf(TEXT("reason=%s"), Reason));
}

FString ARiverlightUpperAirPilot::TryMeasureBeacon()
{
    const double Offset = FVector::Dist2D(GetActorLocation(), GetBeaconPosition()) * 0.01;
    const double Extremity = FMath::Abs(GetHeightM() - UpperAirBeaconHeightM);
    const auto Refuse = [&](const TCHAR* Reason, const TCHAR* Message)
    {
        LogFlight(TEXT("beacon_rejected"), FString::Printf(TEXT("reason=%s beacon_error_m=%.6f height_error_m=%.6f"),
            Reason, Offset, Extremity));
        return FString(Message);
    };
    if (bBeaconRecorded)
    {
        return Refuse(TEXT("already_recorded"), TEXT("Beacon recorded. Press G in flight to return to the pad."));
    }
    if (!bInFlight)
    {
        return Refuse(TEXT("not_airborne"), TEXT("Fly to the upper-air beacon to take its reading."));
    }
    if (Offset > UpperAirBeaconRadiusM || Extremity > UpperAirBeaconHeightToleranceM)
    {
        return Refuse(TEXT("outside_beacon"), TEXT("Move to within 2 km of the beacon and within 1 km of its altitude."));
    }
    if (GetSpeedMps() > UpperAirBeaconSpeedMps)
    {
        return Refuse(TEXT("too_fast"), TEXT("Brake below 300 m/s to record the beacon."));
    }

    RecordedBeaconHeightMeters = GetEllipsoidHeightM();
    bBeaconRecorded = true;
    LogFlight(TEXT("beacon_recorded"), FString::Printf(TEXT("beacon_error_m=%.6f height_error_m=%.6f beacon_x_cm=%.3f beacon_y_cm=%.3f beacon_alt_m=%.3f beacon_east_m=%.3f"),
        Offset, Extremity, GetBeaconPosition().X, GetBeaconPosition().Y, UpperAirBeaconHeightM, RiverlightUpperAirCoordinates::BeaconEastMeters));
    return TEXT("Beacon recorded. Press G to guide your flight back to the original pad.");
}

void ARiverlightUpperAirPilot::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bInFlight)
    {
        SimSeconds += DeltaSeconds;
        if (!bReportedReady && CanTravel())
        {
            bReportedReady = true;
            LogFlight(TEXT("ready"), TEXT("datum=WGS84 mode=walking walkable=1"));
        }
        if (bWaitingForWalk && CanTravel())
        {
            const double Distance = FVector::Dist2D(WalkingOrigin, GetActorLocation()) * 0.01;
            if (Distance >= 0.5)
            {
                bWaitingForWalk = false;
                LogFlight(TEXT("walk"), FString::Printf(TEXT("distance_m=%.6f mode=walking"), Distance));
            }
        }
        return;
    }

    double Remaining = FMath::Min(static_cast<double>(DeltaSeconds), 0.25);
    while (Remaining > UE_SMALL_NUMBER && bInFlight)
    {
        const double Step = FMath::Min(Remaining, UpperAirStepSeconds);
        StepAir(Step);
        Remaining -= Step;
    }
    if (bInFlight)
    {
        PresentFlight(DeltaSeconds);
    }
}

void ARiverlightUpperAirPilot::StepAir(double Step)
{
    SimSeconds += Step;
    const FVector Start = GetActorLocation();
    const double Height = GetHeightM();
    const double AirBlend = UpperAirSmooth01(Height / 6500.0);
    FVector Horizontal(VelocityCm.X, VelocityCm.Y, 0);
    FVector Vertical(0, 0, VelocityCm.Z);
    const FVector ToPad(RiverlightUpperAirCoordinates::LaunchFloor.X - Start.X, RiverlightUpperAirCoordinates::LaunchFloor.Y - Start.Y, 0);
    if (bReturnAssisted && !bReturnAligned && ToPad.SizeSquared() <= FMath::Square(65.0) && Horizontal.SizeSquared() <= FMath::Square(140.0))
    {
        bReturnAligned = true;
        LogFlight(TEXT("return_aligned"));
    }

    FVector PlanarDemand = FVector::ZeroVector;
    double PlanarAcceleration = FMath::Lerp(12.0, 1700.0, AirBlend);
    if (bReturnAssisted && !bBrakeHeld)
    {
        const double DistanceM = ToPad.Size() * 0.01;
        const double ReturnSpeed = FMath::Min3(3200.0, 3.8 * DistanceM, FMath::Sqrt(2.0 * 1700.0 * DistanceM));
        PlanarDemand = ToPad.GetSafeNormal() * (ReturnSpeed * 100.0);
        PlanarAcceleration = 3000.0;
    }
    else if (!bLifting && !bBrakeHeld)
    {
        const FVector Direction = (ViewAxis(EAxis::X) * ForwardInput + ViewAxis(EAxis::Y) * RightInput).GetClampedToMaxSize(1.0);
        PlanarDemand = Direction * (FMath::Lerp(20.0, bBoostHeld ? UpperAirBoostForwardMps : 620.0, AirBlend) * 100.0);
        if (Direction.IsNearlyZero())
        {
            PlanarAcceleration = FMath::Lerp(28.0, 1050.0, AirBlend);
        }
    }
    if (bBrakeHeld)
    {
        PlanarAcceleration = FMath::Lerp(34.0, UpperAirBrakeMps2, AirBlend);
    }

    const double HeightRemaining = FMath::Max(0.0, UpperAirBeaconHeightM - Height);
    double VerticalDemand = 0.0;
    double VerticalAcceleration = FMath::Lerp(35.0, UpperAirBrakeMps2, AirBlend);
    if (bLifting)
    {
        const double LiftRemaining = FMath::Max(0.0, TakeoffTargetM - Height);
        VerticalDemand = FMath::Min3(8.0, FMath::Sqrt(2.0 * 14.0 * LiftRemaining), LiftRemaining * 6.0);
        VerticalAcceleration = 20.0;
    }
    else if (bReturnAssisted)
    {
        VerticalDemand = bReturnAligned && !bBrakeHeld ? -UpperAirDescentLimitMps(Height) : 0.0;
        VerticalAcceleration = 5200.0;
    }
    else if (!bBrakeHeld && bClimbHeld)
    {
        if (bBoostHeld)
        {
            VerticalAcceleration = FMath::Lerp(28.0, 4400.0, UpperAirSmooth01(Height / 900.0));
            VerticalDemand = FMath::Min3(UpperAirBoostClimbMps, FMath::Sqrt(2.0 * 3600.0 * HeightRemaining), HeightRemaining * 6.0);
        }
        else
        {
            VerticalDemand = FMath::Min(FMath::Lerp(15.0, 510.0, AirBlend), HeightRemaining * 4.0);
        }
    }
    else if (!bBrakeHeld && bDescentHeld)
    {
        const double LowSurfaceLimit = UpperAirDescentLimitMps(Height);
        const double RequestedSpeed = FMath::Lerp(25.0, bBoostHeld ? UpperAirBoostClimbMps : 510.0, AirBlend);
        VerticalDemand = -FMath::Min(LowSurfaceLimit, RequestedSpeed);
        VerticalAcceleration = FMath::Lerp(50.0, 5200.0, AirBlend);
    }

    FVector Delta = UpperAirIntegrate(Horizontal, PlanarDemand, PlanarAcceleration * 100.0, Step);
    Delta.Z = UpperAirIntegrate(Vertical, FVector(0, 0, VerticalDemand * 100.0), VerticalAcceleration * 100.0, Step).Z;
    // Preserve control if a manual descent stops over terrain with no collision at the reference surface.
    const double MinsZ = GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 5.0;
    Delta.Z = FMath::Max(Delta.Z, MinsZ - Start.Z);
    VelocityCm = Horizontal + Vertical;
    SweepFlight(Delta);
    if (!bInFlight)
    {
        return;
    }

    const double EndHeight = GetHeightM();
    LogAltitudeCrossing(Height, EndHeight);
    if (bLifting && EndHeight >= TakeoffTargetM - 0.10 && FMath::Abs(VelocityCm.Z) <= 65.0)
    {
        bLifting = false;
        LogFlight(TEXT("hover"));
    }
    if (!bReportedSurveyAltitude && EndHeight >= UpperAirBeaconHeightM - 0.6 && FMath::Abs(VelocityCm.Z) <= 30000.0)
    {
        bReportedSurveyAltitude = true;
        LogFlight(TEXT("survey_altitude"));
    }
    if (bBraceMeasured && GetSpeedMps() <= 0.15)
    {
        bBraceMeasured = false;
        LogFlight(TEXT("brake_stop"), FString::Printf(TEXT("entry_mps=%.6f duration_s=%.6f distance_m=%.6f"),
            BrakeEntryMps, SimSeconds - BrakeStartedAt, FVector::Distance(GetActorLocation(), BrakeOrigin) * 0.01));
    }
    if (SimSeconds >= NextSample)
    {
        NextSample += 0.5;
        LogFlight(TEXT("trajectory"), FString::Printf(TEXT("boost=%d climb=%d descent=%d brake=%d forward=%.3f right=%.3f"),
            bBoostHeld, bClimbHeld, bDescentHeld, bBrakeHeld, ForwardInput, RightInput));
    }
}

void ARiverlightUpperAirPilot::SweepFlight(const FVector& RequestedDelta)
{
    if (RequestedDelta.IsNearlyZero(UE_SMALL_NUMBER))
    {
        LastStepMeters = 0.0;
        return;
    }

    const FVector Start = GetActorLocation();
    FHitResult Hit;
    SetActorLocation(Start + RequestedDelta, true, &Hit, ETeleportType::None);
    const bool bWalkable = GetCharacterMovement()->IsWalkable(Hit);
    const bool bIntentionalDescent = (bReturnAssisted && bReturnAligned) || (!bReturnAssisted && bDescentHeld);
    const bool bLanded = bWalkable && bIntentionalDescent && RequestedDelta.Z < 0.0
        && VelocityCm.SizeSquared2D() <= FMath::Square(180.0) && FMath::Abs(VelocityCm.Z) <= 560.0;
    if (Hit.bBlockingHit && !bLanded)
    {
        if (SimSeconds - LastCollision >= 0.5)
        {
            LastCollision = SimSeconds;
            LogFlight(TEXT("collision"), FString::Printf(TEXT("walkable=%d normal_z=%.6f"), bWalkable, Hit.ImpactNormal.Z));
        }
        const FVector Normal = Hit.Normal.GetSafeNormal();
        VelocityCm -= Normal * FMath::Min(0.0, FVector::DotProduct(VelocityCm, Normal));
        const FVector Slide = FVector::VectorPlaneProject(RequestedDelta * (1.0 - Hit.Time), Normal);
        if (!Slide.IsNearlyZero())
        {
            FHitResult SlideHit;
            SetActorLocation(GetActorLocation() + Slide, true, &SlideHit, ETeleportType::None);
            if (SlideHit.bBlockingHit)
            {
                const FVector SlideNormal = SlideHit.Normal.GetSafeNormal();
                VelocityCm -= SlideNormal * FMath::Min(0.0, FVector::DotProduct(VelocityCm, SlideNormal));
            }
        }
        if (bLifting && Normal.Z < -0.3)
        {
            bLifting = false;
            LogFlight(TEXT("hover"), TEXT("reason=ceiling"));
        }
    }
    LastStepMeters = FVector::Distance(Start, GetActorLocation()) * 0.01;
    LongestStepMeters = FMath::Max(LongestStepMeters, LastStepMeters);
    TravelMeters += LastStepMeters;
    if (bLanded)
    {
        FinishLanding(Hit, VelocityCm);
    }
}

void ARiverlightUpperAirPilot::FinishLanding(const FHitResult& Floor, FVector LandingSpeed)
{
    const bool bAssisted = bReturnAssisted;
    const double ErrorM = FVector::Dist2D(RiverlightUpperAirCoordinates::LaunchFloor, GetActorLocation()) * 0.01;
    const bool bAtAnchor = ErrorM <= 2.0 && FMath::Abs(Floor.ImpactPoint.Z - RiverlightUpperAirCoordinates::LaunchFloor.Z) <= 15.0;
    bReturnedToAnchor = bBeaconRecorded && bAtAnchor;
    bInFlight = bLifting = bReturnAssisted = bReturnAligned = false;
    VelocityCm = FVector::ZeroVector;
    ClearFlightInput();
    RestoreGroundPose();
    GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    WalkingOrigin = GetActorLocation();
    bWaitingForWalk = bReturnedToAnchor;
    LogFlight(TEXT("landed"), FString::Printf(TEXT("side=%s reason=%s floor_z_cm=%.6f walkable=1 mode=walking landing_speed_mps=%.6f landing_vz_mps=%.6f"),
        bAtAnchor ? TEXT("anchor") : TEXT("off_anchor"), bAssisted ? TEXT("assist") : TEXT("manual"),
        Floor.ImpactPoint.Z, LandingSpeed.Size() * 0.01, LandingSpeed.Z * 0.01));
}

void ARiverlightUpperAirPilot::LogAltitudeCrossing(double BeforeHeight, double AfterHeight)
{
    for (const int32 BandKm : {10, 40, 80, 100})
    {
        const double Threshold = BandKm * 1000.0;
        if ((BeforeHeight < Threshold) != (AfterHeight < Threshold))
        {
            LogFlight(TEXT("band"), FString::Printf(TEXT("band_km=%d direction=%s"), BandKm,
                AfterHeight > BeforeHeight ? TEXT("up") : TEXT("down")));
        }
    }
}

void ARiverlightUpperAirPilot::PresentFlight(float DeltaSeconds)
{
    const FVector Horizontal(VelocityCm.X, VelocityCm.Y, 0);
    const double Pace = FMath::Clamp(Horizontal.Size() / 150000.0, 0.0, 1.0);
    const double Facing = Horizontal.SizeSquared() > FMath::Square(350.0) ? Horizontal.Rotation().Yaw : ViewAxis(EAxis::X).Rotation().Yaw;
    SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0, Facing, 0), DeltaSeconds, 5.0f));
    const double Rise = FMath::Clamp(VelocityCm.Z / 27000.0, -1.0, 1.0);
    VisiblePitch = FMath::FInterpTo(VisiblePitch, static_cast<float>(-56.0 * Pace + 10.0 * Rise), DeltaSeconds, 6.0f);
    VisibleBank = FMath::FInterpTo(VisibleBank, static_cast<float>(-RightInput * 18.0 * Pace), DeltaSeconds, 6.0f);
    const FQuat Lean = FRotator(VisiblePitch, 0, VisibleBank).Quaternion();
    const FVector Pivot(0, 0, 85.0);
    GetMesh()->SetRelativeLocationAndRotation(GroundMeshLocation + Pivot - Lean.RotateVector(Pivot), Lean * GroundMeshRotation);
    Boom->TargetArmLength = static_cast<float>(FMath::FInterpTo(Boom->TargetArmLength, GroundArmLength + 82.0 + 80.0 * Pace, DeltaSeconds, 4.0f));
    Boom->SocketOffset = FMath::VInterpTo(Boom->SocketOffset, GroundCameraOffset + FVector(0, 6, 32), DeltaSeconds, 4.0f);
    Camera->SetFieldOfView(static_cast<float>(FMath::FInterpTo(Camera->FieldOfView, GroundCameraFov + 12.0 * FMath::Max(Pace, FMath::Abs(Rise)), DeltaSeconds, 4.0f)));
}

void ARiverlightUpperAirPilot::RestoreGroundPose()
{
    VisiblePitch = VisibleBank = 0.f;
    GetMesh()->SetRelativeLocationAndRotation(GroundMeshLocation, GroundMeshRotation);
    if (AirPose)
    {
        GetMesh()->SetAnimationMode(EAnimationMode::AnimationBlueprint);
    }
    Boom->TargetArmLength = GroundArmLength;
    Boom->SocketOffset = GroundCameraOffset;
    Camera->SetFieldOfView(GroundCameraFov);
}

FString ARiverlightUpperAirPilot::GetFlightStatus() const
{
    if (!bInFlight)
    {
        return bReturnedToAnchor ? TEXT("Pad landing complete") : TEXT("On the launch pad");
    }
    if (bLifting)
    {
        return TEXT("Lifting to hover");
    }
    if (bReturnAssisted)
    {
        return bReturnAligned ? TEXT("Guided descent to the pad") : TEXT("Aligning with the launch pad");
    }
    if (bBrakeHeld)
    {
        return TEXT("Air brake");
    }
    if (bClimbHeld && GetHeightM() < UpperAirBeaconHeightM - 1.0)
    {
        return bBoostHeld ? TEXT("High-energy ascent") : TEXT("Climbing");
    }
    if (bDescentHeld)
    {
        return TEXT("Manual descent");
    }
    if (GetHeightM() >= UpperAirBeaconHeightM - 100.0)
    {
        return bBeaconRecorded ? TEXT("Beacon recorded") : TEXT("Beacon approach");
    }
    return GetSpeedMps() < 0.3 ? TEXT("Hovering") : TEXT("Flying");
}

FString ARiverlightUpperAirPilot::GetFlightReadout() const
{
    return FString::Printf(TEXT("WGS 84 height %.3f km    Speed %.1f m/s    Beacon %.2f km away"),
        GetEllipsoidHeightM() * 0.001, GetSpeedMps(), FVector::Dist2D(GetActorLocation(), GetBeaconPosition()) * 0.00001);
}

void ARiverlightUpperAirPilot::LogFlight(const TCHAR* Event, const FString& Details) const
{
    const FVector Position = GetActorLocation();
    const FVector Speed = (bInFlight ? VelocityCm : GetVelocity()) * 0.01;
    const RiverlightGeodesy::FGeodeticCoordinate Geodetic = ReadGeodetic();
    UE_LOG(LogRiverlightUpperAir, Display,
        TEXT("Riverlight upper_air event=%s sim_s=%.4f x_cm=%.3f y_cm=%.3f z_cm=%.3f alt_m=%.6f wgs84_h_m=%.6f latitude_deg=%.10f longitude_deg=%.10f vx_mps=%.6f vy_mps=%.6f vz_mps=%.6f speed_mps=%.6f anchor_error_m=%.6f travel_m=%.6f step_m=%.6f max_step_m=%.6f airborne=%d assist=%d pawn_id=%u %s"),
        Event, SimSeconds, Position.X, Position.Y, Position.Z, GetHeightM(), Geodetic.HeightMeters, Geodetic.LatitudeDegrees,
        Geodetic.LongitudeDegrees, Speed.X, Speed.Y, Speed.Z, Speed.Size(), FVector::Dist2D(Position, RiverlightUpperAirCoordinates::LaunchFloor) * 0.01,
        TravelMeters, LastStepMeters, LongestStepMeters, bInFlight, bReturnAssisted, GetUniqueID(), *Details);
}
