#include "RiverlightDojoFlight.h"

#include "RiverlightDojoFighter.h"
#include "RiverlightFlightDynamics.h"
#include "RiverlightFlightSurveyor.h"
#include "RiverlightGroundWave.h"
#include "RiverlightLiveCourtyard.h"
#include "RiverlightGameMode.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/SpringArmComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightAcademyFlight, Log, All);

namespace
{
constexpr double TakeoffLiftCm = 400.0;
constexpr double PursuitLiftCm = 170.0;
constexpr double PursuitInitialRiseCmS = 500.0;
constexpr double KineticGuideSeconds = 0.65;
constexpr double KineticGuideRangeCm = 420.0;
constexpr double KineticGuideSeparationCm = 76.0;
constexpr double KineticGuideSpeedCmS = 420.0;
constexpr double KineticGuideClosingGain = 12.0;
constexpr double MaxFlightHeightCm = 3000.0;
constexpr double MinFlightHeightCm = -600.0;
constexpr double MinLunarFlightHeightCm = -950.0;
constexpr double CruiseSpeed = 1150.0;
constexpr double BoostSpeed = 2600.0;
constexpr double ThrustAcceleration = 2600.0;
constexpr double CoastDeceleration = 3200.0;
constexpr double BrakeDeceleration = ARiverlightFlightSurveyor::BrakeDecelerationMps2 * 100.0;
constexpr double ClimbSpeed = 600.0;
constexpr double DescentSpeed = 420.0;
constexpr double LandingDescentSpeed = 250.0;
constexpr double LandingHorizontalSpeed = 200.0;
constexpr double VerticalAcceleration = 1800.0;
constexpr double MaxFlightStep = 1.0 / 120.0;
constexpr double RegionalCruiseSpeed = 1800.0;
constexpr double RegionalBoostSpeed = 3800.0;
constexpr double RegionalClimbSpeed = 900.0;
constexpr double RegionalDescentSpeed = 600.0;
constexpr double RegionalLandingSpeed = 400.0;
constexpr double HeavyPracticeImpactMps = 5.5;
const FBox2D RegionalAirspace(FVector2D(-11500.0, -7850.0), FVector2D(23500.0, 7850.0));

bool IsLandingFloor(const UCharacterMovementComponent& Movement, const FHitResult& Hit)
{
    const UPrimitiveComponent* Surface = Hit.GetComponent();
    return Hit.IsValidBlockingHit() && Surface && Surface->GetCollisionObjectType() != ECC_Pawn && Movement.IsWalkable(Hit);
}

FVector ViewForward(const ARiverlightDojoFighter& Fighter)
{
    const AController* Controller = Fighter.GetController();
    return FRotator(0, Controller ? Controller->GetControlRotation().Yaw : Fighter.GetActorRotation().Yaw, 0).Vector();
}
}

URiverlightDojoFlight::URiverlightDojoFlight()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void URiverlightDojoFlight::SetForward(float Value)
{
    ForwardInput = FMath::Clamp(Value, -1.f, 1.f);
}

void URiverlightDojoFlight::SetRight(float Value)
{
    RightInput = FMath::Clamp(Value, -1.f, 1.f);
}

void URiverlightDojoFlight::SetClimbHeld(bool bHeld)
{
    if (bClimbHeld != bHeld && bInFlight)
    {
        LogFlight(TEXT("vertical_input"), FString::Printf(TEXT("direction=climb held=%d"), bHeld));
    }
    bClimbHeld = bHeld;
    if (bInFlight && bLanding && bHeld && !CastChecked<ARiverlightDojoFighter>(GetOwner())->bCourtyardPursuit)
    {
        SetLandingAssist(false);
    }
}

void URiverlightDojoFlight::SetDescentHeld(bool bHeld)
{
    if (bDescentHeld != bHeld && bInFlight)
    {
        LogFlight(TEXT("vertical_input"), FString::Printf(TEXT("direction=descent held=%d"), bHeld));
    }
    bDescentHeld = bHeld;
}

void URiverlightDojoFlight::SetBoostHeld(bool bHeld)
{
    bBoostHeld = bHeld;
}

void URiverlightDojoFlight::SetBrakeHeld(bool bHeld)
{
    bBrakeHeld = bHeld;
}

void URiverlightDojoFlight::ConfigureLunarFlight(const FVector& CourtOrigin)
{
    check(!bInFlight);
    LunarCourtOrigin = CourtOrigin;
    bLunarFlight = true;
    bLunarPursuit = false;
}

void URiverlightDojoFlight::ConfigureLunarPursuitFlight(const FVector& MoonOrigin)
{
    ConfigureLunarFlight(MoonOrigin);
    bLunarPursuit = true;
}

void URiverlightDojoFlight::ClearInput()
{
    ForwardInput = RightInput = 0.f;
    bClimbHeld = bDescentHeld = bBoostHeld = bBrakeHeld = false;
}

double URiverlightDojoFlight::GetHeightM() const
{
    if (const auto* Fighter = Cast<ARiverlightDojoFighter>(GetOwner()))
    {
        return (Fighter->GetActorLocation().Z - Fighter->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - LaunchFloorZ) * 0.01;
    }
    return 0.0;
}

bool URiverlightDojoFlight::CanStrikeDuringPursuit() const
{
    return bPursuitFlight && bInFlight && !bLanding && GetHeightM() >= 0.55;
}

FString URiverlightDojoFlight::GetStatus() const
{
    if (!bInFlight) { return TEXT("On the ground"); }
    if (bTakingOff) { return TEXT("Lifting to hover"); }
    if (bLanding) { return bLandingFloorAvailable ? TEXT("Landing assist") : TEXT("No walkable surface below. G or Space resumes flight."); }
    if (bBrakeHeld) { return TEXT("Air brake"); }
    if (bBoosting) { return TEXT("Boost"); }
    return Velocity.IsNearlyZero(8.0) ? TEXT("Hovering") : TEXT("Flying");
}

const TCHAR* URiverlightDojoFlight::PhaseName() const
{
    if (!bInFlight) { return TEXT("grounded"); }
    if (bTakingOff) { return TEXT("takeoff"); }
    if (bLanding) { return TEXT("landing"); }
    return Velocity.IsNearlyZero(8.0) ? TEXT("hover") : TEXT("flight");
}

void URiverlightDojoFlight::ToggleFlight()
{
    auto* Fighter = Cast<ARiverlightDojoFighter>(GetOwner());
    if (!Fighter || !Fighter->HasAuthority())
    {
        return;
    }
    if (bTakingOff)
    {
        LogFlight(TEXT("landing_denied"), TEXT("reason=takeoff"));
        return;
    }
    if (bInFlight)
    {
        if (!Fighter->bCourtyardPursuit || !bLanding)
        {
            if (Fighter->bCourtyardPursuit)
            {
                if (const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>())
                {
                    if (auto* Courtyard = Mode->GetLiveCourtyard())
                    {
                        Courtyard->ObserveGuidedManualLanding(*Fighter);
                    }
                }
                Fighter->CourtyardLaunchReceiver.Reset();
                Fighter->BufferedKineticAirStrike.Reset();
            }
            SetLandingAssist(!bLanding);
        }
        return;
    }

    auto* Movement = Fighter->GetCharacterMovement();
    const bool bFollowing = Fighter->CanFollowRisingLaunch();
    if (Fighter->bKineticAirCombat && !bFollowing)
    {
        const TCHAR* Reason = Fighter->bGuardHeld ? TEXT("guard")
            : Fighter->bKineticPursuitSpent ? TEXT("launch_spent") : TEXT("need_confirmed_launch");
        LogFlight(TEXT("takeoff_denied"), FString::Printf(TEXT("reason=%s"), Reason));
        Fighter->LogKineticCombat(TEXT("pursuit_denied"), FString::Printf(TEXT("reason=%s"), Reason));
        return;
    }
    if ((!Fighter->IsCounterReady() && !bFollowing) || Fighter->GetHealth() <= 0 || Fighter->bEquipmentReady
        || (Fighter->bClinchPractice && !(Fighter->bCourtyardPursuit && bFollowing))
        || Fighter->IsClinchBusy() || Fighter->bCounterPractice || Fighter->bRisingPractice)
    {
        LogFlight(TEXT("takeoff_denied"), Movement->IsMovingOnGround() ? TEXT("reason=busy") : TEXT("reason=airborne"));
        return;
    }

    const FHitResult Floor = Movement->CurrentFloor.HitResult;
    if (!IsLandingFloor(*Movement, Floor))
    {
        LogFlight(TEXT("takeoff_denied"), TEXT("reason=no_walkable_floor"));
        return;
    }
    LaunchFloorZ = Floor.ImpactPoint.Z;
    bPursuitFlight = bFollowing;
    const double Lift = bFollowing ? PursuitLiftCm : TakeoffLiftCm;
    TakeoffTargetZ = Fighter->GetActorLocation().Z + Lift;
    GroundCameraOffset = Fighter->Boom->SocketOffset;
    GroundCameraTargetOffset = Fighter->Boom->TargetOffset;
    GroundArmLength = Fighter->Boom->TargetArmLength;
    GroundCameraFov = Fighter->Camera->FieldOfView;

    bInFlight = bTakingOff = true;
    bLanding = bLandingFloorAvailable = bAwaitGroundWalk = false;
    bMeasuringBrake = bBoosting = bReportedBoostPeak = false;
    Velocity = FVector(0, 0, bFollowing ? PursuitInitialRiseCmS : 0.0);
    FlightSeconds = NextSample = NextLandingProbe = NextCollisionLog = 0.0;
    if (Fighter->bCourtyardPursuit)
    {
        Fighter->bCourtyardFocus = false;
        Fighter->ClearDojoMovement();
        ClearInput();
    }
    Fighter->EnterAcademyFlightPose();
    Movement->StopMovementImmediately();
    Movement->SetMovementMode(MOVE_None);
    LogFlight(TEXT("takeoff"), FString::Printf(TEXT("floor_z_cm=%.3f normal_z=%.3f lift_cm=%.3f"),
        LaunchFloorZ, Floor.ImpactNormal.Z, Lift));
    if (bFollowing)
    {
        Fighter->Phase = ARiverlightDojoFighter::EPhase::Ready;
        Fighter->bPursuitTouchdown = false;
        Fighter->LogLaunchPursuit(TEXT("pursuit"), FString::Printf(TEXT("lift_cm=%.1f floor_z_cm=%.3f"), Lift, LaunchFloorZ));
        if (Fighter->bKineticAirCombat)
        {
            Fighter->bKineticPursuitSpent = true;
            Fighter->LogKineticCombat(TEXT("pursuit"), FString::Printf(TEXT("lift_cm=%.1f floor_z_cm=%.3f"), Lift, LaunchFloorZ));
        }
    }
}

void URiverlightDojoFlight::SetLandingAssist(bool bEnabled)
{
    const auto* Fighter = Cast<ARiverlightDojoFighter>(GetOwner());
    bLanding = bEnabled;
    bLandingFloorAvailable = bEnabled && Fighter && ProbeLandingFloor(*Fighter);
    NextLandingProbe = FlightSeconds + 0.10;
    LogFlight(TEXT("landing_intent"), FString::Printf(TEXT("enabled=%d floor_available=%d"), bEnabled, bLandingFloorAvailable));
}

bool URiverlightDojoFlight::ProbeLandingFloor(const ARiverlightDojoFighter& Fighter) const
{
    const UCapsuleComponent* Body = Fighter.GetCapsuleComponent();
    const double HalfHeight = Body->GetScaledCapsuleHalfHeight();
    const FVector Start = Fighter.GetActorLocation();
    const double MinimumHeight = bLunarFlight ? MinLunarFlightHeightCm : MinFlightHeightCm;
    const FVector End(Start.X, Start.Y, LaunchFloorZ + MinimumHeight + HalfHeight);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RiverlightAcademyLandingProbe), false, &Fighter);
    FHitResult Hit;
    return Start.Z > End.Z && GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, Body->GetCollisionObjectType(),
        FCollisionShape::MakeCapsule(Body->GetScaledCapsuleRadius() * 0.85, HalfHeight - 3.0), Query,
        FCollisionResponseParams(Body->GetCollisionResponseToChannels())) && IsLandingFloor(*Fighter.GetCharacterMovement(), Hit);
}

void URiverlightDojoFlight::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaTime, TickType, TickFunction);
    auto* Fighter = Cast<ARiverlightDojoFighter>(GetOwner());
    if (!Fighter)
    {
        return;
    }
    if (bInFlight)
    {
        if (bLanding && FlightSeconds >= NextLandingProbe)
        {
            NextLandingProbe = FlightSeconds + 0.10;
            bLandingFloorAvailable = ProbeLandingFloor(*Fighter);
        }
        double Remaining = FMath::Min(static_cast<double>(DeltaTime), 0.25);
        while (Remaining > UE_SMALL_NUMBER && bInFlight)
        {
            const double Step = FMath::Min(Remaining, MaxFlightStep);
            StepFlight(*Fighter, Step);
            Remaining -= Step;
        }
        if (bInFlight)
        {
            UpdateFlightPresentation(*Fighter, DeltaTime);
            if (FlightSeconds >= NextSample)
            {
                NextSample = FlightSeconds + 0.20;
                LogFlight(TEXT("sample"), FString::Printf(TEXT("forward=%.3f right=%.3f climb=%d descent=%d boost=%d brake=%d floor_available=%d"),
                    ForwardInput, RightInput, bClimbHeld, bDescentHeld, bBoosting, bBrakeHeld, bLandingFloorAvailable));
            }
        }
    }
    if (bAwaitGroundWalk && Fighter->GetCharacterMovement()->IsMovingOnGround()
        && Fighter->GetCharacterMovement()->CurrentFloor.IsWalkableFloor())
    {
        const double DistanceM = FVector::Dist2D(LandedPosition, Fighter->GetActorLocation()) * 0.01;
        if (DistanceM >= 0.5 && Fighter->GetVelocity().Size2D() >= 10.0 && Fighter->AllowsMovement())
        {
            bAwaitGroundWalk = false;
            LogFlight(TEXT("walk"), FString::Printf(TEXT("distance_m=%.3f ground_speed_mps=%.3f walkable=1"),
                DistanceM, Fighter->GetVelocity().Size2D() * 0.01));
        }
    }
}

FVector URiverlightDojoFlight::KineticTargetOffset(const ARiverlightDojoFighter& Fighter) const
{
    if (!bPursuitFlight || bLanding || !Fighter.bKineticAirCombat || !IsValid(Fighter.Opponent)
        || !Fighter.Opponent->HasKineticAirWindow())
    {
        return FVector::ZeroVector;
    }
    const FVector ToTarget = Fighter.Opponent->GetActorLocation() - Fighter.GetActorLocation();
    return ToTarget.SizeSquared2D() <= FMath::Square(KineticGuideRangeCm) ? ToTarget : FVector::ZeroVector;
}

void URiverlightDojoFlight::StepFlight(ARiverlightDojoFighter& Fighter, double StepSeconds)
{
    FlightSeconds += StepSeconds;
    const bool bCourtyard = Fighter.bCourtyardPursuit;
    if (bCourtyard && !bLanding)
    {
        const auto* Receiver = Fighter.CourtyardLaunchReceiver.Get();
        const bool bSpikeGrace = Receiver && Receiver->bKineticFinisherLanded && FlightSeconds < 2.2;
        if (!Receiver || (!Receiver->HasKineticAirWindow() && !bSpikeGrace))
        {
            Fighter.CourtyardLaunchReceiver.Reset();
            Fighter.BufferedKineticAirStrike.Reset();
            bTakingOff = false;
            SetLandingAssist(true);
        }
    }
    const FVector Before = Fighter.GetActorLocation();
    const FVector Forward = ViewForward(Fighter);
    const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
    const FVector Direction = (Forward * ForwardInput + Right * RightInput).GetClampedToMaxSize(1.0);
    const FVector TargetOffset = KineticTargetOffset(Fighter);
    const bool bGuide = !TargetOffset.IsNearlyZero() && (bCourtyard
        ? Fighter.Phase == ARiverlightDojoFighter::EPhase::Ready
        : FlightSeconds <= KineticGuideSeconds && !bBrakeHeld && !bBoostHeld
            && ForwardInput >= 0.0f && FMath::Abs(RightInput) < 0.2f);
    const bool bCanThrust = !bCourtyard && (!bTakingOff || bPursuitFlight) && !bLanding && !bBrakeHeld && !Direction.IsNearlyZero(0.01);
    const bool bWasBoosting = bBoosting;
    bBoosting = bCanThrust && bBoostHeld;
    if (bBoosting && !bWasBoosting)
    {
        LogFlight(TEXT("boost_start"));
    }
    if (!bBoosting)
    {
        bReportedBoostPeak = false;
    }

    FVector Planar(Velocity.X, Velocity.Y, 0.0);
    const double PreviousSpeed = Planar.Size();
    if (!bBrakeHeld)
    {
        bMeasuringBrake = false;
    }
    else if (!bMeasuringBrake && PreviousSpeed >= 1.0)
    {
        bMeasuringBrake = true;
        BrakeEntryMps = PreviousSpeed * 0.01;
        BrakeDistanceM = BrakeDurationSeconds = 0.0;
        LogFlight(TEXT("brake_start"), FString::Printf(TEXT("entry_mps=%.3f"), BrakeEntryMps));
    }

    const double MaxBoost = bLunarPursuit ? RegionalBoostSpeed : BoostSpeed;
    const double MaxCruise = bLunarPursuit ? RegionalCruiseSpeed : CruiseSpeed;
    FVector TargetPlanar = bCanThrust ? Direction * (bBoosting ? MaxBoost : MaxCruise) : FVector::ZeroVector;
    if (bGuide)
    {
        const double Speed = FMath::Clamp((TargetOffset.Size2D() - KineticGuideSeparationCm) * KineticGuideClosingGain,
            0.0, KineticGuideSpeedCmS);
        TargetPlanar = TargetOffset.GetSafeNormal2D() * Speed;
    }
    const double Acceleration = bBrakeHeld || bLanding ? BrakeDeceleration
        : (PreviousSpeed > TargetPlanar.Size() ? CoastDeceleration : ThrustAcceleration);
    FVector Displacement = RiverlightFlightDynamics::ApproachVelocity(Planar, TargetPlanar, Acceleration, StepSeconds);
    double DesiredVerticalSpeed = 0.0;
    if (bTakingOff)
    {
        DesiredVerticalSpeed = FMath::Min(ClimbSpeed,
            FMath::Sqrt(2.0 * VerticalAcceleration * FMath::Max(0.0, TakeoffTargetZ - Before.Z)));
    }
    else if (bClimbHeld && !bCourtyard)
    {
        DesiredVerticalSpeed = bLunarPursuit ? RegionalClimbSpeed : ClimbSpeed;
    }
    else if (bDescentHeld && !bCourtyard)
    {
        DesiredVerticalSpeed = -(bLunarPursuit ? RegionalDescentSpeed : DescentSpeed);
    }
    else if (bCourtyard && !bLanding && !TargetOffset.IsNearlyZero())
    {
        DesiredVerticalSpeed = FMath::Clamp((TargetOffset.Z - 28.0) * 7.0, -240.0, 250.0);
    }
    else if (bLanding && (bLandingFloorAvailable || bCourtyard) && PreviousSpeed <= LandingHorizontalSpeed)
    {
        DesiredVerticalSpeed = -(bLunarPursuit ? RegionalLandingSpeed : LandingDescentSpeed);
    }
    FVector Vertical(0, 0, Velocity.Z);
    Displacement.Z = RiverlightFlightDynamics::ApproachVelocity(Vertical, FVector(0, 0, DesiredVerticalSpeed),
        VerticalAcceleration, StepSeconds).Z;
    const double CapsuleBottomAtLaunch = LaunchFloorZ + Fighter.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const double Ceiling = bTakingOff ? TakeoffTargetZ : CapsuleBottomAtLaunch + MaxFlightHeightCm;
    const double Floor = bCourtyard ? CapsuleBottomAtLaunch - 2400.0
        : CapsuleBottomAtLaunch + (bLunarFlight ? MinLunarFlightHeightCm : MinFlightHeightCm);
    const double AllowedZ = FMath::Clamp(Displacement.Z, FMath::Min(0.0, Floor - Before.Z), FMath::Max(0.0, Ceiling - Before.Z));
    if (AllowedZ != Displacement.Z)
    {
        Displacement.Z = AllowedZ;
        Vertical.Z = 0.0;
    }
    if (bLunarPursuit)
    {
        const FVector2D Local = FVector2D(Before - LunarCourtOrigin);
        const FVector2D Destination = Local + FVector2D(Displacement);
        const FVector2D InBounds(
            FMath::Clamp(Destination.X, FMath::Min(Local.X, RegionalAirspace.Min.X), FMath::Max(Local.X, RegionalAirspace.Max.X)),
            FMath::Clamp(Destination.Y, FMath::Min(Local.Y, RegionalAirspace.Min.Y), FMath::Max(Local.Y, RegionalAirspace.Max.Y)));
        if (Destination.X != InBounds.X)
        {
            Displacement.X = InBounds.X - Local.X;
            Planar.X = 0.0;
        }
        if (Destination.Y != InBounds.Y)
        {
            Displacement.Y = InBounds.Y - Local.Y;
            Planar.Y = 0.0;
        }
    }
    Velocity = Planar + Vertical;
    SweepFlight(Fighter, Displacement);
    if (!bInFlight)
    {
        return;
    }
    if (bTakingOff && Fighter.GetActorLocation().Z >= TakeoffTargetZ - 0.5)
    {
        bTakingOff = false;
        Velocity.Z = 0.0;
        LogFlight(TEXT("hover"), TEXT("reason=lift_complete"));
    }
    if (bBoosting && !bReportedBoostPeak && Velocity.Size2D() >= MaxBoost - 1.0)
    {
        bReportedBoostPeak = true;
        LogFlight(TEXT("boost_peak"));
    }
    if (bMeasuringBrake)
    {
        BrakeDistanceM += FVector::Dist2D(Before, Fighter.GetActorLocation()) * 0.01;
        BrakeDurationSeconds += FMath::Min(StepSeconds, PreviousSpeed / BrakeDeceleration);
        if (Velocity.SizeSquared2D() <= UE_SMALL_NUMBER)
        {
            bMeasuringBrake = false;
            LogFlight(TEXT("brake_stop"), FString::Printf(TEXT("entry_mps=%.3f distance_m=%.4f duration_s=%.4f"),
                BrakeEntryMps, BrakeDistanceM, BrakeDurationSeconds));
        }
    }
}

void URiverlightDojoFlight::SweepFlight(ARiverlightDojoFighter& Fighter, const FVector& Displacement)
{
    if (Displacement.IsNearlyZero(UE_SMALL_NUMBER))
    {
        return;
    }
    FHitResult Hit;
    Fighter.SetActorLocation(Fighter.GetActorLocation() + Displacement, true, &Hit, ETeleportType::None);
    if (!Hit.bBlockingHit)
    {
        return;
    }

    const bool bWalkable = IsLandingFloor(*Fighter.GetCharacterMovement(), Hit);
    const double ImpactMps = FMath::Max(0.0, -FVector::DotProduct(Velocity, Hit.ImpactNormal)) * 0.01;
    if (FlightSeconds >= NextCollisionLog)
    {
        NextCollisionLog = FlightSeconds + 0.35;
        LogFlight(TEXT("collision"), FString::Printf(TEXT("surface=%s normal_z=%.3f impact_mps=%.3f"),
            bWalkable ? TEXT("walkable") : TEXT("steep"), Hit.ImpactNormal.Z, ImpactMps));
    }
    if (bWalkable && Displacement.Z < 0.0 && GetAirspeedMps() <= LandingHorizontalSpeed * 0.01
        && (bLanding || bDescentHeld) && TryFinishLanding(Fighter, Hit, ImpactMps))
    {
        return;
    }

    const FVector Normal = Hit.Normal.GetSafeNormal();
    Velocity -= Normal * FMath::Min(0.0, FVector::DotProduct(Velocity, Normal));
    const FVector Slide = FVector::VectorPlaneProject(Displacement * (1.0 - Hit.Time), Normal);
    if (!Slide.IsNearlyZero())
    {
        FHitResult SlideHit;
        Fighter.SetActorLocation(Fighter.GetActorLocation() + Slide, true, &SlideHit, ETeleportType::None);
        if (SlideHit.bBlockingHit)
        {
            const FVector SlideNormal = SlideHit.Normal.GetSafeNormal();
            Velocity -= SlideNormal * FMath::Min(0.0, FVector::DotProduct(Velocity, SlideNormal));
        }
    }
    if (bTakingOff && Normal.Z < -0.3)
    {
        bTakingOff = false;
        LogFlight(TEXT("hover"), TEXT("reason=ceiling"));
    }
}

bool URiverlightDojoFlight::TryFinishLanding(ARiverlightDojoFighter& Fighter, const FHitResult& Hit, double ImpactMps)
{
    auto* Movement = Fighter.GetCharacterMovement();
    FFindFloorResult VerifiedFloor;
    Movement->FindFloor(Fighter.GetActorLocation(), VerifiedFloor, false, &Hit);
    if (!VerifiedFloor.IsWalkableFloor() || !IsLandingFloor(*Movement, VerifiedFloor.HitResult))
    {
        return false;
    }

    Movement->SetMovementMode(MOVE_Walking);
    if (!Movement->IsMovingOnGround() || !Movement->CurrentFloor.IsWalkableFloor())
    {
        Movement->SetMovementMode(MOVE_None);
        return false;
    }

    const bool bAssisted = bLanding && !bDescentHeld;
    const double EntryMps = GetAirspeedMps();
    const bool bFinishedPursuit = bPursuitFlight;
    if (Fighter.bCourtyardPursuit)
    {
        Fighter.CourtyardLaunchReceiver.Reset();
        Fighter.BufferedKineticAirStrike.Reset();
    }
    bInFlight = bTakingOff = bLanding = bLandingFloorAvailable = false;
    bMeasuringBrake = bBoosting = false;
    Fighter.bPursuitTouchdown |= bPursuitFlight;
    if (bFinishedPursuit && Fighter.bCourtyardPursuit)
    {
        const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
        if (auto* Courtyard = Mode ? Mode->GetLiveCourtyard() : nullptr)
        {
            Courtyard->ObserveGuidedAirTouchdown(Fighter, Movement->CurrentFloor.HitResult);
        }
    }
    bPursuitFlight = false;
    Velocity = FVector::ZeroVector;
    LandedPosition = Fighter.GetActorLocation();
    bAwaitGroundWalk = true;
    ClearInput();
    RestoreGroundPresentation(Fighter);
    LogFlight(TEXT("land"), FString::Printf(TEXT("reason=%s floor_z_cm=%.3f normal_z=%.3f impact_mps=%.3f entry_mps=%.3f sweep=1 walkable=1"),
        bAssisted ? TEXT("assist") : TEXT("manual"), Hit.ImpactPoint.Z, Hit.ImpactNormal.Z, ImpactMps, EntryMps));
    if (bFinishedPursuit && Fighter.bKineticAirCombat)
    {
        Fighter.LogKineticCombat(TEXT("player_land"), FString::Printf(TEXT("floor_z_cm=%.3f walkable=1 actionable=%d"),
            VerifiedFloor.HitResult.ImpactPoint.Z, Fighter.AllowsMovement()));
    }
    if (bLunarPursuit && !bAssisted && ImpactMps >= HeavyPracticeImpactMps
        && FParse::Param(FCommandLine::Get(), TEXT("RiverlightMoonBase")))
    {
        SpawnRiverlightGroundWave(Fighter, VerifiedFloor.HitResult.ImpactPoint, ImpactMps);
    }
    return true;
}

void URiverlightDojoFlight::UpdateFlightPresentation(ARiverlightDojoFighter& Fighter, float DeltaSeconds)
{
    const FRotator View = Fighter.GetController() ? Fighter.GetController()->GetControlRotation() : Fighter.GetActorRotation();
    const double Pace = FMath::Clamp(Velocity.Size2D() / (bLunarPursuit ? RegionalBoostSpeed : BoostSpeed), 0.0, 1.0);
    const FVector TargetOffset = KineticTargetOffset(Fighter);
    const bool bFacingTarget = !TargetOffset.GetSafeNormal2D().IsNearlyZero() && !bBoostHeld;
    const double Heading = bFacingTarget ? TargetOffset.Rotation().Yaw
        : Pace > 0.04 ? FVector(Velocity.X, Velocity.Y, 0).Rotation().Yaw : View.Yaw;
    const bool bAirStrike = Fighter.Phase == ARiverlightDojoFighter::EPhase::Striking
        && (Fighter.ActiveStrike == ERiverlightDojoStrike::AirHand || Fighter.ActiveStrike == ERiverlightDojoStrike::AirFinisher);
    if (!bAirStrike)
    {
        Fighter.SetActorRotation(FMath::RInterpTo(Fighter.GetActorRotation(), FRotator(0, Heading, 0), DeltaSeconds,
            bFacingTarget ? 16.0f : 5.0f));
    }

    Pitch = FMath::FInterpTo(Pitch, bAirStrike ? 0.f : static_cast<float>(-52.0 * FMath::Sqrt(Pace)), DeltaSeconds, 6.0f);
    Roll = FMath::FInterpTo(Roll, bAirStrike ? 0.f : static_cast<float>(-22.0 * RightInput * Pace), DeltaSeconds, 5.0f);
    const FQuat Lean = FRotator(Pitch, 0, Roll).Quaternion();
    const FVector Pivot(0, 0, 85.0);
    Fighter.GetMesh()->SetRelativeLocationAndRotation(Fighter.NeutralMeshLocation + Pivot - Lean.RotateVector(Pivot),
        Lean * Fighter.NeutralMeshRotation);

    Fighter.Boom->SetWorldRotation(View);
    Fighter.Boom->TargetArmLength = FMath::FInterpTo(Fighter.Boom->TargetArmLength,
        GroundArmLength + 105.f + static_cast<float>(85.0 * Pace), DeltaSeconds, 4.0f);
    Fighter.Boom->TargetOffset = FMath::VInterpTo(Fighter.Boom->TargetOffset, FVector::ZeroVector, DeltaSeconds, 5.0f);
    const FVector AirOffset(0, 115, 52);
    Fighter.Boom->SocketOffset = FMath::VInterpTo(Fighter.Boom->SocketOffset, AirOffset, DeltaSeconds, 4.0f);
    Fighter.Camera->SetFieldOfView(FMath::FInterpTo(Fighter.Camera->FieldOfView,
        GroundCameraFov + static_cast<float>(7.0 * Pace), DeltaSeconds, 4.0f));
}

void URiverlightDojoFlight::RestoreGroundPresentation(ARiverlightDojoFighter& Fighter)
{
    Pitch = Roll = 0.f;
    Fighter.Boom->TargetArmLength = GroundArmLength;
    Fighter.Boom->SocketOffset = GroundCameraOffset;
    Fighter.Boom->TargetOffset = GroundCameraTargetOffset;
    Fighter.Camera->SetFieldOfView(GroundCameraFov);
    Fighter.ExitAcademyFlightPose();
}

void URiverlightDojoFlight::ResetFlight()
{
    const bool bWasInFlight = bInFlight;
    bInFlight = bTakingOff = bLanding = bLandingFloorAvailable = false;
    bPursuitFlight = bAwaitGroundWalk = bMeasuringBrake = bBoosting = bReportedBoostPeak = false;
    Velocity = FVector::ZeroVector;
    ClearInput();
    if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetOwner()); Fighter && bWasInFlight)
    {
        auto* Movement = Fighter->GetCharacterMovement();
        Movement->StopMovementImmediately();
        FFindFloorResult Floor;
        Movement->FindFloor(Fighter->GetActorLocation(), Floor, false);
        Movement->SetMovementMode(Floor.IsWalkableFloor() && IsLandingFloor(*Movement, Floor.HitResult) ? MOVE_Walking : MOVE_Falling);
        RestoreGroundPresentation(*Fighter);
        LogFlight(TEXT("reset"), TEXT("reason=cancelled_powered_flight"));
    }
}

void URiverlightDojoFlight::LogGroundContact(const TCHAR* Move, const ARiverlightDojoFighter& Receiver,
    int32 Damage, bool bBlocked) const
{
    LogFlight(TEXT("ground_contact"), FString::Printf(TEXT("move=%s outcome=%s damage=%d receiver=%s receiver_hp=%d"),
        Move, bBlocked ? TEXT("block") : TEXT("hit"), Damage, *Receiver.GetName(), Receiver.GetHealth()));
}

void URiverlightDojoFlight::LogFlight(const TCHAR* Event, const FString& Details) const
{
    const auto* Fighter = Cast<ARiverlightDojoFighter>(GetOwner());
    if (!Fighter)
    {
        return;
    }
    const FVector Position = Fighter->GetActorLocation();
    const UCharacterMovementComponent* Movement = Fighter->GetCharacterMovement();
    const TCHAR* Mode = Movement->IsMovingOnGround() ? TEXT("walking") : Movement->IsFalling() ? TEXT("falling") : TEXT("none");
    if (bLunarFlight)
    {
        const FVector Local = Position - LunarCourtOrigin;
        UE_LOG(LogRiverlightAcademyFlight, Display,
            TEXT("[RiverlightLunarFlight] event=%s pawn=%s pawn_id=%u controller=%s local_x_cm=%.3f local_y_cm=%.3f local_z_cm=%.3f ")
            TEXT("alt_m=%.3f speed_mps=%.3f vz_mps=%.3f gravity_mps2=%.3f hp=%d movement_mode=%s phase=%s flight_s=%.3f %s%s"),
            Event, *Fighter->GetName(), Fighter->GetUniqueID(), *GetNameSafe(Fighter->GetController()), Local.X, Local.Y, Local.Z,
            GetHeightM(), GetAirspeedMps(), Velocity.Z * 0.01, FMath::Abs(Movement->GetGravityZ()) * 0.01,
            Fighter->GetHealth(), Mode, PhaseName(), FlightSeconds, *Details, bLunarPursuit ? TEXT(" pursuit=1") : TEXT(""));
        return;
    }
    UE_LOG(LogRiverlightAcademyFlight, Display,
        TEXT("[RiverlightAcademyFlight] event=%s pawn=%s pawn_id=%u controller=%s x_cm=%.3f y_cm=%.3f z_cm=%.3f capsule_z_cm=%.3f ")
        TEXT("alt_m=%.3f speed_mps=%.3f vz_mps=%.3f hp=%d movement_mode=%s phase=%s flight_s=%.3f %s"),
        Event, *Fighter->GetName(), Fighter->GetUniqueID(), *GetNameSafe(Fighter->GetController()),
        Position.X, Position.Y, Position.Z, Fighter->GetCapsuleComponent()->GetComponentLocation().Z,
        GetHeightM(), GetAirspeedMps(), Velocity.Z * 0.01, Fighter->GetHealth(), Mode, PhaseName(), FlightSeconds, *Details);
}
