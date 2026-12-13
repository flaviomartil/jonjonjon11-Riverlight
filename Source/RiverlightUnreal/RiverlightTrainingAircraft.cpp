#include "RiverlightTrainingAircraft.h"

#include "RiverlightAircraftVisual.h"
#include "RiverlightFlightSurveyor.h"
#include "Camera/CameraComponent.h"
#include "CollisionQueryParams.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightAircraft, Log, All);

namespace
{
    constexpr double BoardingRadius = 280.0;
    constexpr double FarShoreX = 2200.0;
    constexpr double SeaLevelZ = -160.0;
    constexpr double HoverLift = 700.0;
    constexpr double AltitudeLimit = 4500.0;
    constexpr double MaximumThrustSpeed = 3300.0;
    constexpr double ReverseSpeed = 750.0;
    constexpr double LateralSpeed = 850.0;
    constexpr double ThrustAcceleration = 2200.0;
    constexpr double SteerAcceleration = 1600.0;
    constexpr double CoastDeceleration = 1400.0;
    constexpr double BrakeDeceleration = 6200.0;
    constexpr double VerticalAcceleration = 1700.0;
    constexpr double ClimbSpeed = 780.0;
    constexpr double DescentSpeed = 500.0;
    constexpr double LandingDescentSpeed = 355.0;
    constexpr double LandingPlanarSpeed = 220.0;
    constexpr double FloorClearance = 2.35;
    constexpr double FlightStep = 1.0 / 120.0;

    FVector IntegrateVelocity(FVector& Velocity, const FVector& Target, double Acceleration, double Seconds)
    {
        const FVector Error = Target - Velocity;
        const double ChangeTime = Error.Size() / Acceleration;
        if (ChangeTime <= UE_SMALL_NUMBER)
        {
            Velocity = Target;
            return Target * Seconds;
        }
        const double EngagedTime = FMath::Min(ChangeTime, Seconds);
        const FVector Previous = Velocity;
        Velocity = ChangeTime <= Seconds ? Target : Previous + Error * (EngagedTime / ChangeTime);
        return (Previous + Velocity) * (0.5 * EngagedTime) + Velocity * (Seconds - EngagedTime);
    }

    bool IsRunwaySurface(const FHitResult& Hit)
    {
        return Hit.IsValidBlockingHit() && Hit.ImpactNormal.Z >= 0.72;
    }
}

ARiverlightTrainingAircraft::ARiverlightTrainingAircraft()
{
    AutoPossessAI = EAutoPossessAI::Disabled;
    AIControllerClass = nullptr;
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    Body = CreateDefaultSubobject<UBoxComponent>(TEXT("AircraftCollision"));
    Body->InitBoxExtent(FVector(160, 145, 55));
    Body->SetCollisionProfileName(TEXT("Pawn"));
    Body->SetGenerateOverlapEvents(false);
    SetRootComponent(Body);

    VisualRoot = CreateDefaultSubobject<USceneComponent>(TEXT("AircraftVisualOrientation"));
    VisualRoot->SetupAttachment(Body);
    Boom = CreateDefaultSubobject<USpringArmComponent>(TEXT("AircraftCameraBoom"));
    Boom->SetupAttachment(Body);
    Boom->SetRelativeRotation(FRotator(-11.0, 0.0, 0.0));
    Boom->SetRelativeLocation(FVector(0, 0, 110));
    Boom->TargetArmLength = 630.f;
    Boom->SocketOffset = FVector(0.0, 58.0, 38.0);
    Boom->ProbeSize = 14.f;
    Boom->bEnableCameraLag = true;
    Boom->CameraLagSpeed = 10.f;
    Boom->CameraLagMaxDistance = 155.f;
    Boom->bUsePawnControlRotation = false;
    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("AircraftCamera"));
    Camera->SetupAttachment(Boom, USpringArmComponent::SocketName);
    Camera->FieldOfView = 78.f;
}

void ARiverlightTrainingAircraft::BeginPlay()
{
    Super::BeginPlay();
    BuildRiverlightAircraftVisual(*this, *VisualRoot);
    FHitResult Floor;
    if (ProbeRunway(120.0, Floor))
    {
        SetActorLocation(Floor.Location + FVector(0, 0, 1.0), true);
        bGrounded = true;
    }
    LaunchTransform = GetActorTransform();
    LogEvent(TEXT("available"), 0.0, FString::Printf(TEXT("grounded=%d radius_cm=%.2f controller=%s"), bGrounded, BoardingRadius, *GetNameSafe(GetController())));
}

APawn* ARiverlightTrainingAircraft::GetPilot() const
{
    return Pilot.Get();
}

double ARiverlightTrainingAircraft::GetSpeedMps() const
{
    return Speed.Size2D() * 0.01;
}

double ARiverlightTrainingAircraft::GetHeightM() const
{
    return (GetActorLocation().Z - Body->GetScaledBoxExtent().Z) * 0.01;
}

FString ARiverlightTrainingAircraft::GetFlightStatus() const
{
    if (bGrounded)
    {
        return TEXT("Parked on the runway");
    }
    if (bLifting)
    {
        return TEXT("Lifting to seven metres");
    }
    if (bLandingAssistance)
    {
        return bRunwayBelow ? TEXT("Landing assist") : TEXT("Find the runway. G or Space resumes flight.");
    }
    if (bBrakeHeld)
    {
        return TEXT("Air brake");
    }
    return Speed.IsNearlyZero(10.0) ? TEXT("Hovering") : TEXT("Flying");
}

bool ARiverlightTrainingAircraft::TryBoard(APlayerController& Player, FString& OutStatus)
{
    auto* Candidate = Cast<ARiverlightFlightSurveyor>(Player.GetPawn());
    const double Distance = Candidate ? FVector::Dist2D(Candidate->GetActorLocation(), GetActorLocation()) : 0.0;
    FHitResult Runway;
    if (IsOccupied() || GetController())
    {
        LogRejection(TEXT("board"), TEXT("occupied"), Candidate);
        OutStatus = TEXT("This training aircraft already has a pilot.");
        return false;
    }
    if (!Candidate || !Candidate->CanTravel() || !Candidate->GetCharacterMovement()->CurrentFloor.IsWalkableFloor())
    {
        LogRejection(TEXT("board"), TEXT("pilot_off_ground"), Candidate);
        OutStatus = TEXT("Land before boarding the aircraft.");
        return false;
    }
    if (!bGrounded || !ProbeRunway(16.0, Runway))
    {
        LogRejection(TEXT("board"), TEXT("aircraft_off_ground"), Candidate);
        OutStatus = TEXT("Wait for the aircraft to park.");
        return false;
    }
    if (Distance > BoardingRadius || FMath::Abs(Candidate->GetActorLocation().Z - GetActorLocation().Z) > 140.0)
    {
        LogRejection(TEXT("board"), TEXT("outside_boarding_radius"), Candidate);
        OutStatus = TEXT("Move closer to the aircraft to board.");
        return false;
    }

    Player.Possess(this);
    if (Player.GetPawn() != this)
    {
        Player.Possess(Candidate);
        LogRejection(TEXT("board"), TEXT("possession_failed"), Candidate);
        OutStatus = TEXT("Unable to take the aircraft controls.");
        return false;
    }
    Pilot = Candidate;
    SeatPilot(*Candidate);
    ClearFlightInput();
    Player.SetControlRotation(GetActorRotation());
    OutStatus = TEXT("Boarded. Press Space to take off.");
    LogEvent(TEXT("board"), 0.0, FString::Printf(TEXT("grounded=1 pilot_hidden=1 distance_cm=%.2f"), Distance));
    return true;
}

void ARiverlightTrainingAircraft::SeatPilot(ARiverlightFlightSurveyor& Passenger)
{
    Passenger.ClearFlightInput();
    Passenger.StopJumping();
    Passenger.GetCharacterMovement()->StopMovementImmediately();
    Passenger.GetCharacterMovement()->SetMovementMode(MOVE_None);
    Passenger.SetActorHiddenInGame(true);
    Passenger.SetActorEnableCollision(false);
    Passenger.SetActorTickEnabled(false);
    Passenger.AttachToComponent(Body, FAttachmentTransformRules::KeepWorldTransform);
    Passenger.SetActorRelativeTransform(FTransform(FRotator::ZeroRotator, FVector(0, 0, 130)));
}

bool ARiverlightTrainingAircraft::FindExit(FVector& Center, double& FloorZ, double& ClearanceRadius) const
{
    const UCapsuleComponent* Capsule = Pilot->GetCapsuleComponent();
    const UCharacterMovementComponent* Movement = Pilot->GetCharacterMovement();
    const ECollisionChannel Channel = Capsule->GetCollisionObjectType();
    const double Radius = Capsule->GetScaledCapsuleRadius();
    const double HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
    const FCollisionResponseParams Responses(Capsule->GetCollisionResponseToChannels());
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(RiverlightAircraftExit), false, Pilot.Get());
    const FVector Offsets[] = { FVector(-35, 255, 0), FVector(-35, -255, 0), FVector(-255, 0, 0) };
    for (const FVector& Offset : Offsets)
    {
        const FVector Around = GetActorTransform().TransformPositionNoScale(Offset);
        FHitResult Floor;
        if (!GetWorld()->LineTraceSingleByChannel(Floor, Around + FVector(0, 0, 125), Around - FVector(0, 0, 155),
                Channel, Query, Responses) || !Movement->IsWalkable(Floor))
        {
            continue;
        }
        const FVector Candidate(Around.X, Around.Y, Floor.ImpactPoint.Z + HalfHeight + FloorClearance);
        constexpr double OverheadGap = 12.0;
        const auto IsBlocked = [&](double TestRadius)
        {
            return GetWorld()->OverlapBlockingTestByChannel(Candidate + FVector(0, 0, OverheadGap * 0.5),
                FQuat::Identity, Channel, FCollisionShape::MakeCapsule(TestRadius, HalfHeight + OverheadGap * 0.5), Query, Responses);
        };
        FHitResult Support;
        if (IsBlocked(Radius + 4.0)
            || !GetWorld()->SweepSingleByChannel(Support, Candidate, Candidate - FVector(0, 0, 8), FQuat::Identity,
                Channel, FCollisionShape::MakeCapsule(Radius, HalfHeight), Query, Responses)
            || !Movement->IsWalkable(Support))
        {
            continue;
        }
        Center = Candidate;
        FloorZ = Floor.ImpactPoint.Z;
        ClearanceRadius = IsBlocked(52.0) ? Radius + 4.0 : 52.0;
        return true;
    }
    return false;
}

bool ARiverlightTrainingAircraft::TryDisembark(APlayerController& Player, FString& OutStatus)
{
    FHitResult Runway;
    if (Player.GetPawn() != this || !IsOccupied())
    {
        LogRejection(TEXT("disembark"), TEXT("no_pilot"));
        OutStatus = TEXT("Board the aircraft first.");
        return false;
    }
    if (!bGrounded || !ProbeRunway(16.0, Runway))
    {
        LogRejection(TEXT("disembark"), TEXT("airborne"));
        OutStatus = TEXT("Land before leaving the aircraft.");
        return false;
    }
    FVector Exit;
    double FloorZ, ClearanceRadius;
    if (!FindExit(Exit, FloorZ, ClearanceRadius))
    {
        LogRejection(TEXT("disembark"), TEXT("exit_blocked"));
        OutStatus = TEXT("The exit is blocked. Land on a clear stretch of runway.");
        return false;
    }

    Pilot->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
    Pilot->SetActorEnableCollision(true);
    if (!Pilot->TeleportTo(Exit, GetActorRotation(), false, false)
        || FVector::DistSquared(Pilot->GetActorLocation(), Exit) > FMath::Square(1.0))
    {
        SeatPilot(*Pilot);
        LogRejection(TEXT("disembark"), TEXT("move_failed"));
        OutStatus = TEXT("Unable to place the pilot beside the aircraft.");
        return false;
    }
    Player.Possess(Pilot);
    if (Player.GetPawn() != Pilot.Get())
    {
        Player.Possess(this);
        SeatPilot(*Pilot);
        LogRejection(TEXT("disembark"), TEXT("possession_failed"));
        OutStatus = TEXT("Unable to restore the walking controls.");
        return false;
    }

    const bool bFarSide = GetActorLocation().X >= FarShoreX && Pilot->GetActorLocation().X >= FarShoreX;
    Pilot->SetActorHiddenInGame(false);
    Pilot->SetActorTickEnabled(true);
    Pilot->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    Pilot->AcceptVehicleLanding(bFarSide);
    Player.SetControlRotation(GetActorRotation());
    const FVector Placed = Pilot->GetActorLocation();
    LogEvent(TEXT("disembark"), 0.0,
        FString::Printf(TEXT("pilot_x_cm=%.2f pilot_y_cm=%.2f pilot_z_cm=%.2f floor_z_cm=%.2f clearance_radius_cm=%.2f side=%s grounded=1 mode=walking pilot_hidden=0"),
            Placed.X, Placed.Y, Placed.Z, FloorZ, ClearanceRadius, bFarSide ? TEXT("far") : TEXT("near")));
    Pilot = nullptr;
    ClearFlightInput();
    OutStatus = TEXT("Pilot back on foot.");
    return true;
}

void ARiverlightTrainingAircraft::SetForward(float Value)
{
    ForwardDemand = FMath::Clamp(Value, -1.f, 1.f);
}

void ARiverlightTrainingAircraft::SetSteer(float Value)
{
    SteerDemand = FMath::Clamp(Value, -1.f, 1.f);
}

void ARiverlightTrainingAircraft::SetClimb(bool bHeld)
{
    bClimbHeld = bHeld;
    if (bHeld && IsOccupied())
    {
        if (bGrounded)
        {
            StartTakeoff();
        }
        else if (bLandingAssistance)
        {
            SetLanding(false);
        }
    }
}

void ARiverlightTrainingAircraft::SetDescent(bool bHeld)
{
    bDescentHeld = bHeld;
}

void ARiverlightTrainingAircraft::SetBrake(bool bHeld)
{
    bBrakeHeld = bHeld;
}

void ARiverlightTrainingAircraft::ClearFlightInput()
{
    ForwardDemand = SteerDemand = 0.f;
    bClimbHeld = bDescentHeld = bBrakeHeld = false;
    bTrackingBrake = false;
}

bool ARiverlightTrainingAircraft::ProbeRunway(double Depth, FHitResult& Hit) const
{
    const FVector Start = GetActorLocation();
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(RiverlightAircraftRunway), false, this);
    const FCollisionResponseParams Responses(Body->GetCollisionResponseToChannels());
    return GetWorld()->SweepSingleByChannel(Hit, Start, Start - FVector(0, 0, Depth), Body->GetComponentQuat(),
        Body->GetCollisionObjectType(), FCollisionShape::MakeBox(Body->GetScaledBoxExtent()), Query, Responses)
        && IsRunwaySurface(Hit);
}

void ARiverlightTrainingAircraft::StartTakeoff()
{
    FHitResult Runway;
    if (!ProbeRunway(16.0, Runway))
    {
        LogRejection(TEXT("launch"), TEXT("unsupported_runway"));
        return;
    }
    bGrounded = false;
    bLifting = true;
    bLandingAssistance = bRunwayBelow = bTrackingBrake = bReportedPeak = bReportedFarShore = false;
    Speed = FVector::ZeroVector;
    TakeoffTarget = GetActorLocation().Z + HoverLift;
    LastCollisionClock = FlightClock - 1.0;
    LogEvent(TEXT("launch"), 0.0);
}

void ARiverlightTrainingAircraft::ToggleLanding()
{
    if (IsOccupied() && !bGrounded)
    {
        SetLanding(!bLandingAssistance);
    }
}

void ARiverlightTrainingAircraft::SetLanding(bool bEnabled)
{
    bLandingAssistance = bEnabled;
    FHitResult Runway;
    bRunwayBelow = bEnabled && ProbeRunway(GetActorLocation().Z - SeaLevelZ, Runway);
    NextFloorProbe = FlightClock + 1.0 / 30.0;
    LogEvent(TEXT("landing_intent"), GetSpeedMps(), FString::Printf(TEXT("enabled=%d"), bEnabled));
}

void ARiverlightTrainingAircraft::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bGrounded || !IsOccupied())
    {
        return;
    }
    if (bLandingAssistance && FlightClock >= NextFloorProbe)
    {
        FHitResult Runway;
        bRunwayBelow = ProbeRunway(GetActorLocation().Z - SeaLevelZ, Runway);
        NextFloorProbe = FlightClock + 1.0 / 30.0;
    }
    double Remaining = FMath::Min(static_cast<double>(DeltaSeconds), 0.2);
    while (Remaining > UE_SMALL_NUMBER && !bGrounded)
    {
        const double Step = FMath::Min(Remaining, FlightStep);
        StepAircraft(Step);
        Remaining -= Step;
    }
    if (GetHeightM() <= SeaLevelZ * 0.01)
    {
        RestoreAtLaunch(TEXT("water"));
    }
    UpdatePresentation(DeltaSeconds);
}

void ARiverlightTrainingAircraft::StepAircraft(double Seconds)
{
    FlightClock += Seconds;
    const FVector Before = GetActorLocation();
    FVector Horizontal(Speed.X, Speed.Y, 0);
    const double BeforeSpeed = Horizontal.Size();
    const FVector Forward = GetActorForwardVector();
    const FVector Right = GetActorRightVector();
    const bool bThrottle = !bLifting && !bBrakeHeld && !bLandingAssistance;
    if (!bBrakeHeld || bLifting)
    {
        bTrackingBrake = false;
    }
    else if (!bTrackingBrake && BeforeSpeed >= 1.0)
    {
        bTrackingBrake = true;
        BrakeDistanceM = BrakeSeconds = 0.0;
        BrakeEntryMps = BeforeSpeed * 0.01;
        LogEvent(TEXT("brake_start"), BrakeEntryMps);
    }

    FVector Delta;
    if (bThrottle)
    {
        FVector ForwardVelocity = Forward * FVector::DotProduct(Horizontal, Forward);
        FVector RightVelocity = Right * FVector::DotProduct(Horizontal, Right);
        const double Target = (ForwardDemand >= 0 ? MaximumThrustSpeed : ReverseSpeed) * ForwardDemand;
        const double ForwardRate = FMath::IsNearlyZero(ForwardDemand) ? CoastDeceleration
            : (ForwardDemand < 0.f && FVector::DotProduct(ForwardVelocity, Forward) > 0.0 ? BrakeDeceleration : ThrustAcceleration);
        Delta = IntegrateVelocity(ForwardVelocity, Forward * Target, ForwardRate, Seconds)
            + IntegrateVelocity(RightVelocity, Right * (LateralSpeed * SteerDemand), SteerAcceleration, Seconds);
        Horizontal = ForwardVelocity + RightVelocity;
    }
    else
    {
        Delta = IntegrateVelocity(Horizontal, FVector::ZeroVector, BrakeDeceleration, Seconds);
    }

    double TargetVertical = 0.0;
    if (bLifting)
    {
        const double LiftLeft = FMath::Max(0.0, TakeoffTarget - Before.Z);
        TargetVertical = FMath::Min(ClimbSpeed, FMath::Sqrt(2.0 * VerticalAcceleration * LiftLeft));
    }
    else if (bClimbHeld)
    {
        TargetVertical = ClimbSpeed;
    }
    else if (bDescentHeld)
    {
        TargetVertical = -DescentSpeed;
    }
    else if (bLandingAssistance && bRunwayBelow && BeforeSpeed <= LandingPlanarSpeed)
    {
        TargetVertical = -LandingDescentSpeed;
    }
    FVector Vertical(0, 0, Speed.Z);
    Delta.Z = IntegrateVelocity(Vertical, FVector(0, 0, TargetVertical), VerticalAcceleration, Seconds).Z;
    const double Ceiling = bLifting ? TakeoffTarget : AltitudeLimit + Body->GetScaledBoxExtent().Z;
    if (Delta.Z > Ceiling - Before.Z)
    {
        Delta.Z = FMath::Max(0.0, Ceiling - Before.Z);
        Vertical.Z = 0.0;
    }
    Speed = Horizontal + Vertical;
    MoveAircraft(Delta);
    if (bGrounded)
    {
        return;
    }
    if (bLifting && GetActorLocation().Z >= TakeoffTarget - 0.5)
    {
        bLifting = false;
        Speed.Z = 0.0;
        LogEvent(TEXT("hover"), GetSpeedMps());
    }

    if (!bReportedFarShore && GetActorLocation().X >= FarShoreX)
    {
        bReportedFarShore = true;
        LogEvent(TEXT("far_side"), GetSpeedMps());
    }
    if (!bThrottle || ForwardDemand < 0.99f)
    {
        bReportedPeak = false;
    }
    else if (!bReportedPeak && FVector::DotProduct(Speed, Forward) >= MaximumThrustSpeed - 1.0)
    {
        bReportedPeak = true;
        LogEvent(TEXT("speed_peak"), GetSpeedMps());
    }

    if (bTrackingBrake)
    {
        BrakeDistanceM += FVector::Dist2D(Before, GetActorLocation()) * 0.01;
        BrakeSeconds += FMath::Min(Seconds, BeforeSpeed / BrakeDeceleration);
        if (Speed.SizeSquared2D() <= UE_SMALL_NUMBER)
        {
            bTrackingBrake = false;
            LogEvent(TEXT("brake_stop"), GetSpeedMps(),
                FString::Printf(TEXT("distance_m=%.4f entry_mps=%.3f duration_s=%.4f"), BrakeDistanceM, BrakeEntryMps, BrakeSeconds));
        }
    }
}

void ARiverlightTrainingAircraft::MoveAircraft(const FVector& Delta)
{
    if (Delta.IsNearlyZero(UE_SMALL_NUMBER))
    {
        return;
    }
    FHitResult Hit;
    SetActorLocation(GetActorLocation() + Delta, true, &Hit);
    if (!Hit.bBlockingHit)
    {
        return;
    }
    const bool bWalkable = IsRunwaySurface(Hit);
    if (bWalkable && Delta.Z < 0.0 && Speed.Size2D() <= LandingPlanarSpeed && (bDescentHeld || bLandingAssistance))
    {
        FinishLanding(Hit);
        return;
    }
    if (FlightClock - LastCollisionClock >= 0.35)
    {
        const double NormalSpeed = FMath::Max(0.0, -FVector::DotProduct(Speed, Hit.ImpactNormal)) * 0.01;
        LogEvent(TEXT("collision"), GetSpeedMps(), FString::Printf(TEXT("surface=%s normal_speed_mps=%.3f"),
            bWalkable ? TEXT("walkable") : TEXT("steep"), NormalSpeed));
        LastCollisionClock = FlightClock;
    }
    const FVector Normal = Hit.Normal.GetSafeNormal();
    Speed -= Normal * FMath::Min(0.0, FVector::DotProduct(Speed, Normal));
    const FVector Slide = FVector::VectorPlaneProject(Delta * (1.0 - Hit.Time), Normal);
    if (!Slide.IsNearlyZero())
    {
        FHitResult SlideHit;
        SetActorLocation(GetActorLocation() + Slide, true, &SlideHit);
        if (SlideHit.bBlockingHit)
        {
            const FVector SlideNormal = SlideHit.Normal.GetSafeNormal();
            Speed -= SlideNormal * FMath::Min(0.0, FVector::DotProduct(Speed, SlideNormal));
        }
    }
    if (bLifting && Normal.Z < -0.3)
    {
        bLifting = false;
        LogEvent(TEXT("hover"), GetSpeedMps(), TEXT("reason=ceiling"));
    }
}

void ARiverlightTrainingAircraft::FinishLanding(const FHitResult& Hit)
{
    const double LandingSpeed = GetSpeedMps();
    const bool bAssisted = bLandingAssistance && !bDescentHeld;
    bGrounded = true;
    bLifting = bLandingAssistance = bRunwayBelow = bTrackingBrake = false;
    Speed = FVector::ZeroVector;
    ClearFlightInput();
    LogEvent(TEXT("land"), LandingSpeed,
        FString::Printf(TEXT("side=%s reason=%s grounded=1 floor_z_cm=%.2f walkable=1"),
            GetActorLocation().X >= FarShoreX ? TEXT("far") : TEXT("near"), bAssisted ? TEXT("assist") : TEXT("manual"), Hit.ImpactPoint.Z));
}

void ARiverlightTrainingAircraft::ResetAircraft()
{
    RestoreAtLaunch(TEXT("user"));
}

void ARiverlightTrainingAircraft::RestoreAtLaunch(const TCHAR* Reason)
{
    bLifting = bLandingAssistance = bRunwayBelow = bReportedPeak = bReportedFarShore = false;
    Speed = FVector::ZeroVector;
    ClearFlightInput();
    SetActorTransform(LaunchTransform, false, nullptr, ETeleportType::TeleportPhysics);
    FHitResult Floor;
    bGrounded = ProbeRunway(16.0, Floor);
    VisiblePitch = VisibleRoll = 0.f;
    LastBankSign = 0;
    VisualRoot->SetRelativeRotation(FRotator::ZeroRotator);
    LogEvent(TEXT("reset"), 0.0, FString::Printf(TEXT("reason=%s grounded=%d"), Reason, bGrounded));
}

void ARiverlightTrainingAircraft::UpdatePresentation(float DeltaSeconds)
{
    const double Lateral = FVector::DotProduct(Speed, GetActorRightVector());
    const float TargetRoll = bGrounded ? 0.f : static_cast<float>(-FMath::Clamp(Lateral / LateralSpeed, -1.0, 1.0) * 26.0);
    const float TargetPitch = bGrounded ? 0.f : static_cast<float>(FMath::Clamp(Speed.Z / ClimbSpeed, -1.0, 1.0) * 5.0);
    VisibleRoll = FMath::FInterpTo(VisibleRoll, TargetRoll, DeltaSeconds, 8.f);
    VisiblePitch = FMath::FInterpTo(VisiblePitch, TargetPitch, DeltaSeconds, 6.f);
    if (bGrounded)
    {
        VisibleRoll = VisiblePitch = 0.f;
    }
    VisualRoot->SetRelativeRotation(FRotator(VisiblePitch, 0, VisibleRoll));

    const int32 BankSign = FMath::Abs(SteerDemand) > 0.1f ? (SteerDemand > 0 ? 1 : -1) : 0;
    if (BankSign == 0)
    {
        LastBankSign = 0;
    }
    else if (!bGrounded && !bLifting && BankSign != LastBankSign && Lateral * BankSign >= 80.0
        && -VisibleRoll * BankSign >= 3.0f)
    {
        LastBankSign = BankSign;
        LogEvent(TEXT("bank"), GetSpeedMps(), FString::Printf(TEXT("axis=%.2f lateral_mps=%.3f bank_deg=%.2f kind=lateral"),
            SteerDemand, Lateral * 0.01, VisibleRoll));
    }
}

void ARiverlightTrainingAircraft::LogEvent(const TCHAR* Event, double Airspeed, const FString& Details) const
{
    const FVector Location = GetActorLocation();
    const APawn* Passenger = GetPilot();
    UE_LOG(LogRiverlightAircraft, Display,
        TEXT("Riverlight aircraft event=%s craft_id=%u pilot_id=%u pilot=%s x_cm=%.2f y_cm=%.2f z_cm=%.2f speed_mps=%.3f alt_m=%.3f %s"),
        Event, GetUniqueID(), Passenger ? Passenger->GetUniqueID() : 0u, *GetNameSafe(Passenger),
        Location.X, Location.Y, Location.Z, Airspeed, GetHeightM(), *Details);
}

void ARiverlightTrainingAircraft::LogRejection(const TCHAR* Action, const TCHAR* Reason, const APawn* AttemptedPilot) const
{
    const FVector Location = GetActorLocation();
    const APawn* Passenger = AttemptedPilot ? AttemptedPilot : GetPilot();
    UE_LOG(LogRiverlightAircraft, Display,
        TEXT("Riverlight aircraft event=rejected craft_id=%u pilot_id=%u pilot=%s x_cm=%.2f y_cm=%.2f z_cm=%.2f speed_mps=%.3f alt_m=%.3f action=%s reason=%s"),
        GetUniqueID(), Passenger ? Passenger->GetUniqueID() : 0u, *GetNameSafe(Passenger),
        Location.X, Location.Y, Location.Z, GetSpeedMps(), GetHeightM(), Action, Reason);
}
