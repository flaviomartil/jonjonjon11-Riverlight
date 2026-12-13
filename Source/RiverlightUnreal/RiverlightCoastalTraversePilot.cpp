#include "RiverlightCoastalTraversePilot.h"

#include "RiverlightCoastalTraverseCoordinates.h"
#include "Animation/AnimSequence.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/SpringArmComponent.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightCoastalTraversePilot, Log, All);

namespace
{
    using RiverlightCoastalTraverseCoordinates::Floor;
    using RiverlightCoastalTraverseCoordinates::SiteName;

    constexpr double StepSeconds = 1.0 / 120.0;
    constexpr double CentimetersPerMeter = 100.0;
    constexpr double TakeoffHeightCm = 2500.0;
    constexpr double BoostSpeedCm = 70000.0;
    constexpr double CruiseSpeedCm = 16500.0;
    constexpr double CruiseAccelerationCm = 23500.0;
    constexpr double BrakeAccelerationCm = 32000.0;
    constexpr double ApproachRangeM = 1600.0;
    constexpr double ApproachClearanceCm = 4800.0;
    constexpr double SurveyRangeCm = 1200.0;
    constexpr double SafeLandingPlanarCm = 160.0;
    constexpr double SafeLandingVerticalCm = 520.0;

    double DistanceToPadCm(const FVector& Point, int32 Site)
    {
        return FVector::Dist2D(Point, Floor(Site));
    }

    int32 ClassifyPad(const FVector& FloorContact, const FVector& Feet)
    {
        for (int32 Site : {0, 1})
        {
            if (DistanceToPadCm(Feet, Site) <= 2100.0 && FMath::Abs(FloorContact.Z - Floor(Site).Z) <= 20.0)
            {
                return Site;
            }
        }
        return INDEX_NONE;
    }

    FVector IntegrateVelocity(FVector& Velocity, const FVector& Demand, double Acceleration, double Step)
    {
        const FVector Change = Demand - Velocity;
        const double TimeToDemand = Change.Size() / Acceleration;
        if (TimeToDemand <= UE_SMALL_NUMBER)
        {
            Velocity = Demand;
            return Velocity * Step;
        }

        const double AcceleratingTime = FMath::Min(Step, TimeToDemand);
        const FVector Before = Velocity;
        Velocity += Change * (AcceleratingTime / TimeToDemand);
        return (Before + Velocity) * (0.5 * AcceleratingTime) + Velocity * (Step - AcceleratingTime);
    }
}

ARiverlightCoastalTraversePilot::ARiverlightCoastalTraversePilot()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Hover(
        TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Jump/MM_Fall_Loop.MM_Fall_Loop"));
    AirPose = Hover.Object;
}

void ARiverlightCoastalTraversePilot::BeginPlay()
{
    Super::BeginPlay();
    GroundMeshLocation = GetMesh()->GetRelativeLocation();
    GroundMeshRotation = GetMesh()->GetRelativeRotation().Quaternion();
    GroundCameraOffset = Boom->SocketOffset;
    GroundArmLength = Boom->TargetArmLength;
    GroundFov = Camera->FieldOfView;
}

void ARiverlightCoastalTraversePilot::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    ElapsedSeconds += DeltaSeconds;
    if (!bInFlight)
    {
        const int32 Site = PadUnderfoot();
        if (!bLoggedReady && Site != INDEX_NONE)
        {
            bLoggedReady = true;
            LogRoute(TEXT("ready"), Site, TEXT("datum=WGS84 mode=walking walkable=1"));
        }
        const double WalkMeters = FVector::Dist2D(LandingOrigin, GetActorLocation()) / CentimetersPerMeter;
        if (bWaitingForWalk && Site == LastLandedSite && WalkMeters >= 0.50)
        {
            bWaitingForWalk = false;
            LogRoute(TEXT("walk_resumed"), Site, FString::Printf(TEXT("walk_m=%.3f mode=walking"), WalkMeters));
        }
        return;
    }

    // Subdivide hitches as well as ordinary frames so a boost never skips a landing surface.
    double Remaining = FMath::Min(static_cast<double>(DeltaSeconds), 0.25);
    while (Remaining > UE_SMALL_NUMBER && bInFlight)
    {
        const double Step = FMath::Min(Remaining, StepSeconds);
        StepFlight(Step);
        Remaining -= Step;
    }
    if (bInFlight)
    {
        PresentFlight(DeltaSeconds);
        if (ElapsedSeconds >= NextSample)
        {
            NextSample = ElapsedSeconds + 0.5;
            LogRoute(TEXT("sample"), GetDestinationSite());
        }
    }
}

FVector ARiverlightCoastalTraversePilot::Feet() const
{
    return GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
}

FVector ARiverlightCoastalTraversePilot::ViewAxis(EAxis::Type Axis) const
{
    const double Yaw = GetController() ? GetController()->GetControlRotation().Yaw : GetActorRotation().Yaw;
    return FRotationMatrix(FRotator(0, Yaw, 0)).GetUnitAxis(Axis);
}

bool ARiverlightCoastalTraversePilot::IsGrounded() const
{
    const UCharacterMovementComponent* Movement = GetCharacterMovement();
    return !bInFlight && Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor();
}

int32 ARiverlightCoastalTraversePilot::PadUnderfoot() const
{
    return IsGrounded() ? ClassifyPad(GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint, Feet()) : INDEX_NONE;
}

bool ARiverlightCoastalTraversePilot::CanExitRoute() const
{
    return bRouteComplete && PadUnderfoot() == 0;
}

double ARiverlightCoastalTraversePilot::GetSpeedMps() const
{
    return (bInFlight ? AirVelocity : GetVelocity()).Size() / CentimetersPerMeter;
}

double ARiverlightCoastalTraversePilot::GetHeightM() const
{
    const FVector Point = Feet();
    const FVector Start = Floor(0);
    const FVector End = Floor(1);
    const FVector2D Leg(End - Start);
    const double Along = FMath::Clamp(FVector2D::DotProduct(FVector2D(Point - Start), Leg) / Leg.SizeSquared(), 0.0, 1.0);
    return FMath::Max(0.0, Point.Z - FMath::Lerp(Start.Z, End.Z, Along)) / CentimetersPerMeter;
}

FVector ARiverlightCoastalTraversePilot::GetDestinationFloor() const
{
    return Floor(GetDestinationSite());
}

double ARiverlightCoastalTraversePilot::GetDestinationRangeM() const
{
    return DistanceToPadCm(GetActorLocation(), GetDestinationSite()) / CentimetersPerMeter;
}

void ARiverlightCoastalTraversePilot::FlightAxisForward(float Value)
{
    ForwardInput = FMath::Clamp(Value, -1.f, 1.f);
    if (!bInFlight)
    {
        AddMovementInput(ViewAxis(EAxis::X), ForwardInput);
    }
}

void ARiverlightCoastalTraversePilot::FlightAxisRight(float Value)
{
    RightInput = FMath::Clamp(Value, -1.f, 1.f);
    if (!bInFlight)
    {
        AddMovementInput(ViewAxis(EAxis::Y), RightInput);
    }
}

void ARiverlightCoastalTraversePilot::SetClimbHeld(bool bHeld)
{
    bClimbHeld = bHeld;
    if (bHeld)
    {
        CancelApproach(TEXT("climb"));
    }
}

void ARiverlightCoastalTraversePilot::SetDescentHeld(bool bHeld)
{
    bDescentHeld = bHeld;
    if (bHeld)
    {
        CancelApproach(TEXT("descend"));
    }
}

void ARiverlightCoastalTraversePilot::SetBoostHeld(bool bHeld)
{
    bBoostHeld = bHeld;
}

void ARiverlightCoastalTraversePilot::SetBrakeHeld(bool bHeld)
{
    if (bHeld && !bBrakeHeld && bInFlight)
    {
        CancelApproach(TEXT("brake"));
        LogRoute(TEXT("brake_started"), GetDestinationSite());
    }
    bBrakeHeld = bHeld;
}

void ARiverlightCoastalTraversePilot::ClearFlightInput()
{
    ForwardInput = RightInput = 0.f;
    bClimbHeld = bDescentHeld = bBoostHeld = bBrakeHeld = false;
}

void ARiverlightCoastalTraversePilot::ToggleFlight()
{
    if (bInFlight)
    {
        return;
    }
    const int32 Site = PadUnderfoot();
    if (Site == INDEX_NONE)
    {
        LogRoute(TEXT("takeoff_denied"), GetDestinationSite(), TEXT("reason=station_pad_required"));
        return;
    }

    StopJumping();
    GetCharacterMovement()->StopMovementImmediately();
    GetCharacterMovement()->SetMovementMode(MOVE_None);
    ClearFlightInput();
    LiftGoalZ = GetActorLocation().Z + TakeoffHeightCm;
    AirVelocity = FVector::ZeroVector;
    bInFlight = bLift = true;
    bWaitingForWalk = false;
    LastLandedSite = INDEX_NONE;
    NextSample = ElapsedSeconds + 0.5;
    NextCollisionLog = ElapsedSeconds;
    if (AirPose)
    {
        GetMesh()->PlayAnimation(AirPose, true);
    }
    LogRoute(TEXT("takeoff"), Site);
}

FString ARiverlightCoastalTraversePilot::ToggleApproach()
{
    const int32 Site = GetDestinationSite();
    if (bApproach)
    {
        CancelApproach(TEXT("toggle"));
        return TEXT("Assisted landing disengaged.");
    }
    if (!bInFlight || bLift)
    {
        LogRoute(TEXT("approach_denied"), Site, TEXT("reason=flight_required"));
        return TEXT("Lift into flight before requesting approach.");
    }

    const double RangeM = GetDestinationRangeM();
    if (RangeM > ApproachRangeM)
    {
        LogRoute(TEXT("approach_denied"), Site, TEXT("reason=out_of_range"));
        return TEXT("Fly within 1.6 km to request assisted landing.");
    }
    const double SpeedSquared = AirVelocity.SizeSquared2D();
    const double StopDistanceM = SpeedSquared / (2.0 * BrakeAccelerationCm * CentimetersPerMeter);
    if (StopDistanceM > 2.0 && StopDistanceM + 25.0 > RangeM)
    {
        LogRoute(TEXT("approach_denied"), Site, TEXT("reason=brake_required"));
        return TEXT("Hold Ctrl to brake, then press R again.");
    }

    bApproach = true;
    bApproachAligned = false;
    LogRoute(TEXT("approach_started"), Site);
    return FString::Printf(TEXT("Assisted landing at %s engaged."), SiteName(Site));
}

void ARiverlightCoastalTraversePilot::CancelApproach(const TCHAR* Reason)
{
    if (bApproach)
    {
        bApproach = bApproachAligned = false;
        LogRoute(TEXT("approach_cancelled"), GetDestinationSite(), FString::Printf(TEXT("reason=%s"), Reason));
    }
}

FString ARiverlightCoastalTraversePilot::RecordStation()
{
    if (bRouteComplete)
    {
        return TEXT("Both stations are recorded. U returns to Coastal Watch.");
    }

    const int32 Site = GetDestinationSite();
    if (LastLandedSite != Site || PadUnderfoot() != Site || DistanceToPadCm(Feet(), Site) > SurveyRangeCm)
    {
        LogRoute(TEXT("record_denied"), Site, TEXT("reason=destination_landing_required"));
        return FString::Printf(TEXT("Land and walk to the center marker at %s to record the station."), SiteName(Site));
    }

    if (Site == 1)
    {
        LogRoute(TEXT("station_recorded"), Site);
        bOutboundRecorded = true;
        return TEXT("Tideglass Head recorded. Q faces Saltwind Point for the return flight.");
    }

    bRouteComplete = true;
    LogRoute(TEXT("route_completed"), Site);
    return TEXT("Coastal traverse complete. U returns to Coastal Watch.");
}

void ARiverlightCoastalTraversePilot::FaceDestination()
{
    AController* PilotController = GetController();
    const FVector Bearing = GetDestinationFloor() - GetActorLocation();
    if (PilotController && Bearing.SizeSquared2D() > FMath::Square(100.0))
    {
        FRotator Look = PilotController->GetControlRotation();
        Look.Yaw = Bearing.Rotation().Yaw;
        PilotController->SetControlRotation(Look);
        LogRoute(TEXT("bearing_set"), GetDestinationSite(), FString::Printf(TEXT("yaw=%.3f"), Look.Yaw));
    }
}

void ARiverlightCoastalTraversePilot::StepFlight(double Step)
{
    const FVector Position = GetActorLocation();
    const FVector Pad = GetDestinationFloor();
    const FVector ToPad(Pad.X - Position.X, Pad.Y - Position.Y, 0);
    FVector FlatVelocity(AirVelocity.X, AirVelocity.Y, 0);
    FVector VerticalVelocity(0, 0, AirVelocity.Z);
    FVector FlatDemand = FVector::ZeroVector;
    double VerticalDemand = 0.0;
    double FlatAcceleration = CruiseAccelerationCm;
    double VerticalAcceleration = 5600.0;

    if (bLift)
    {
        const double RemainingLift = LiftGoalZ - Position.Z;
        VerticalDemand = FMath::Clamp(3.5 * RemainingLift, 0.0, 3000.0);
        if (RemainingLift < 30.0 && FMath::Abs(AirVelocity.Z) < 110.0)
        {
            bLift = false;
            LogRoute(TEXT("hover"), GetDestinationSite());
        }
    }
    else if (bApproach)
    {
        const double Range = ToPad.Size();
        FlatAcceleration = BrakeAccelerationCm;
        const double DesiredSpeed = FMath::Min3(26000.0, 1.25 * Range, FMath::Sqrt(2.0 * 28000.0 * Range));
        FlatDemand = ToPad.GetSafeNormal() * DesiredSpeed;

        // Hold at least the landing corridor clearance until centered and nearly stationary.
        const double FeetAbovePad = Feet().Z - Pad.Z;
        bApproachAligned |= Range <= 90.0 && FlatVelocity.Size() <= 95.0;
        VerticalDemand = bApproachAligned
            ? -FMath::Clamp(1.60 * FeetAbovePad, 240.0, 6500.0)
            : FMath::Clamp(2.0 * (ApproachClearanceCm - FeetAbovePad), 0.0, 3200.0);
    }
    else if (bBrakeHeld)
    {
        FlatAcceleration = BrakeAccelerationCm;
    }
    else
    {
        const FVector Steering = ViewAxis(EAxis::X) * ForwardInput + ViewAxis(EAxis::Y) * RightInput;
        FlatDemand = Steering.GetClampedToMaxSize(1.0) * (bBoostHeld ? BoostSpeedCm : CruiseSpeedCm);
        if (bClimbHeld != bDescentHeld)
        {
            VerticalDemand = bClimbHeld ? (bBoostHeld ? 11500.0 : 4000.0) : -3900.0;
        }
        if (VerticalDemand < 0.0 && GetDestinationRangeM() < 85.0)
        {
            const double Clearance = FMath::Max(0.0, Feet().Z - Pad.Z);
            VerticalDemand = FMath::Max(VerticalDemand, -FMath::Max(250.0, Clearance * 1.55));
        }
    }

    FVector Displacement = IntegrateVelocity(FlatVelocity, FlatDemand, FlatAcceleration, Step);
    Displacement += IntegrateVelocity(VerticalVelocity, FVector(0, 0, VerticalDemand), VerticalAcceleration, Step);
    AirVelocity = FlatVelocity + VerticalVelocity;

    // The authored route has no colliding seabed between stations.
    const double LowestFeetZ = FMath::Min(Floor(0).Z, Floor(1).Z) - 3500.0;
    const double HighestFeetZ = FMath::Max(Floor(0).Z, Floor(1).Z) + 200000.0;
    const double NextFeetZ = Feet().Z + Displacement.Z;
    if (NextFeetZ < LowestFeetZ || NextFeetZ > HighestFeetZ)
    {
        Displacement.Z = FMath::Clamp(NextFeetZ, LowestFeetZ, HighestFeetZ) - Feet().Z;
        AirVelocity.Z = 0.0;
    }
    SweepFlight(Displacement);
}

void ARiverlightCoastalTraversePilot::SweepFlight(const FVector& Displacement)
{
    if (Displacement.IsNearlyZero(UE_SMALL_NUMBER))
    {
        return;
    }

    const FVector Start = GetActorLocation();
    FHitResult Hit;
    SetActorLocation(Start + Displacement, true, &Hit, ETeleportType::None);
    const double StepMeters = FVector::Distance(Start, GetActorLocation()) / CentimetersPerMeter;
    TravelMeters += StepMeters;
    MaxStepMeters = FMath::Max(MaxStepMeters, StepMeters);
    if (!Hit.bBlockingHit)
    {
        return;
    }

    const bool bLandingCommand = (bApproach && bApproachAligned) || (!bApproach && bDescentHeld);
    const bool bWalkable = GetCharacterMovement()->IsWalkable(Hit);
    if (bWalkable && bLandingCommand && Displacement.Z < 0.0
        && AirVelocity.SizeSquared2D() <= FMath::Square(SafeLandingPlanarCm)
        && FMath::Abs(AirVelocity.Z) <= SafeLandingVerticalCm)
    {
        FinishLanding(Hit);
        return;
    }

    const FVector Normal = Hit.Normal.GetSafeNormal();
    AirVelocity -= Normal * FMath::Min(0.0, FVector::DotProduct(AirVelocity, Normal));
    if (bLift && Normal.Z < -0.3)
    {
        bLift = false;
    }
    if (ElapsedSeconds >= NextCollisionLog)
    {
        NextCollisionLog = ElapsedSeconds + 0.5;
        LogRoute(TEXT("collision"), GetDestinationSite(),
            FString::Printf(TEXT("walkable=%d normal_z=%.3f"), bWalkable, Hit.ImpactNormal.Z));
    }
}

void ARiverlightCoastalTraversePilot::FinishLanding(const FHitResult& FloorHit)
{
    const double LandingMps = GetSpeedMps();
    const bool bAssisted = bApproach;
    LastLandedSite = ClassifyPad(FloorHit.ImpactPoint, Feet());
    bInFlight = bLift = bApproach = bApproachAligned = false;
    AirVelocity = FVector::ZeroVector;
    ClearFlightInput();

    VisiblePitch = VisibleBank = 0.f;
    GetMesh()->SetRelativeLocationAndRotation(GroundMeshLocation, GroundMeshRotation);
    if (AirPose)
    {
        GetMesh()->SetAnimationMode(EAnimationMode::AnimationBlueprint);
    }
    Boom->TargetArmLength = GroundArmLength;
    Boom->SocketOffset = GroundCameraOffset;
    Camera->SetFieldOfView(GroundFov);

    GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    bWaitingForWalk = LastLandedSite != INDEX_NONE;
    LandingOrigin = GetActorLocation();
    LogRoute(TEXT("landed"), LastLandedSite,
        FString::Printf(TEXT("reason=%s floor_z_cm=%.3f walkable=1 grounded=%d mode=walking landing_mps=%.3f"),
            bAssisted ? TEXT("assist") : TEXT("manual"), FloorHit.ImpactPoint.Z, IsGrounded(), LandingMps));
}

void ARiverlightCoastalTraversePilot::PresentFlight(float DeltaSeconds)
{
    const FVector Planar(AirVelocity.X, AirVelocity.Y, 0);
    const double Pace = FMath::Clamp(Planar.Size() / BoostSpeedCm, 0.0, 1.0);
    const double Facing = Planar.SizeSquared() > FMath::Square(350.0) ? Planar.Rotation().Yaw : ViewAxis(EAxis::X).Rotation().Yaw;
    SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0, Facing, 0), DeltaSeconds, 5.f));
    const double Rise = FMath::Clamp(AirVelocity.Z / 5500.0, -1.0, 1.0);
    VisiblePitch = FMath::FInterpTo(VisiblePitch, static_cast<float>(-52.0 * Pace + 12.0 * Rise), DeltaSeconds, 6.f);
    VisibleBank = FMath::FInterpTo(VisibleBank, static_cast<float>(-RightInput * 18.0 * Pace), DeltaSeconds, 6.f);
    const FQuat Lean = FRotator(VisiblePitch, 0, VisibleBank).Quaternion();
    const FVector Pivot(0, 0, 85);
    GetMesh()->SetRelativeLocationAndRotation(GroundMeshLocation + Pivot - Lean.RotateVector(Pivot), Lean * GroundMeshRotation);
    const float Arm = GroundArmLength + 85.f + static_cast<float>(110.0 * Pace);
    Boom->TargetArmLength = FMath::FInterpTo(Boom->TargetArmLength, Arm, DeltaSeconds, 4.f);
    Boom->SocketOffset = FMath::VInterpTo(Boom->SocketOffset, GroundCameraOffset + FVector(0, 6, 32), DeltaSeconds, 4.f);
    Camera->SetFieldOfView(FMath::FInterpTo(Camera->FieldOfView, GroundFov + static_cast<float>(14.0 * Pace), DeltaSeconds, 4.f));
}

FString ARiverlightCoastalTraversePilot::GetStatus() const
{
    if (bLift)
    {
        return TEXT("Lifting to 25 m hover");
    }
    if (bApproach)
    {
        return bApproachAligned ? TEXT("Aligned over the pad. Descending to contact") : TEXT("Approaching the landing corridor");
    }
    if (bInFlight)
    {
        return FString::Printf(TEXT("In flight toward %s"), SiteName(GetDestinationSite()));
    }
    if (bRouteComplete)
    {
        return TEXT("Round trip recorded at Saltwind Point");
    }
    if (LastLandedSite == GetDestinationSite())
    {
        return TEXT("Walk to the center marker and press E to log this station");
    }
    return FString::Printf(TEXT("Ready to depart for %s"), SiteName(GetDestinationSite()));
}

void ARiverlightCoastalTraversePilot::LogRoute(const TCHAR* Event, int32 Site, const FString& Extra) const
{
    const FVector Point = Feet();
    UE_LOG(LogRiverlightCoastalTraversePilot, Display,
        TEXT("[RiverlightCoastalTraverse] event=%s site=%d pawn=%u elapsed=%.3f speed_mps=%.3f x_cm=%.3f y_cm=%.3f z_cm=%.3f height_m=%.3f range_m=%.3f travel_m=%.3f max_step_m=%.6f %s"),
        Event, Site, GetUniqueID(), ElapsedSeconds, GetSpeedMps(), Point.X, Point.Y, Point.Z,
        GetHeightM(), GetDestinationRangeM(), TravelMeters, MaxStepMeters, *Extra);
}
