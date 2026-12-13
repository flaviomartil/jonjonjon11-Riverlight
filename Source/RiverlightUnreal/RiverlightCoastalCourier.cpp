#include "RiverlightCoastalCourier.h"

#include "RiverlightAircraftVisual.h"
#include "RiverlightCoastalTraverseCoordinates.h"
#include "Camera/CameraComponent.h"
#include "CollisionQueryParams.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/SpringArmComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightCoastalCourier, Log, All);

namespace
{
using RiverlightCoastalTraverseCoordinates::Floor;
using RiverlightCoastalTraverseCoordinates::SiteName;

constexpr double CmPerMeter = RiverlightGeodesy::CentimetersPerMeter;
constexpr double FlightStep = 1.0 / 120.0;
constexpr double BodyHalfHeight = 55.0;
constexpr double FloorGap = 2.15;
constexpr double TakeoffHeight = 5500.0;
constexpr double ThrustSpeed = 38000.0;
constexpr double ReverseSpeed = 3500.0;
constexpr double ThrustAcceleration = 14000.0;
constexpr double BrakeAcceleration = 16500.0;
constexpr double CoastDeceleration = 2800.0;
constexpr double VerticalAcceleration = 1800.0;
constexpr double ClimbVelocity = 3000.0;
constexpr double ApproachRange = 180000.0;
constexpr double ApproachClearance = 5500.0;
constexpr double LandingPlanarSpeed = 125.0;
constexpr double LandingVerticalSpeed = 330.0;
constexpr double LandingRadius = 650.0;
const FVector ParkingOffset(-850.0, 0.0, 0.0);

FVector ParkingFloor(int32 Site)
{
    return Floor(Site) + ParkingOffset;
}

int32 IdentifyDeck(const FHitResult& Hit, const FVector& Center)
{
    if (!Hit.IsValidBlockingHit() || Hit.ImpactNormal.Z < 0.72)
    {
        return INDEX_NONE;
    }
    for (int32 Site : {0, 1})
    {
        const FVector Berth = ParkingFloor(Site);
        if (FVector::DistSquared2D(Center, Berth) <= FMath::Square(LandingRadius)
            && FMath::Abs(Hit.ImpactPoint.Z - Berth.Z) <= 5.0)
        {
            return Site;
        }
    }
    return INDEX_NONE;
}

FVector IntegrateVelocity(FVector& Present, const FVector& Target, double Acceleration, double Step)
{
    const FVector Error = Target - Present;
    const double TimeToTarget = Error.Size() / Acceleration;
    if (TimeToTarget <= UE_SMALL_NUMBER)
    {
        Present = Target;
        return Target * Step;
    }
    const double AcceleratingTime = FMath::Min(TimeToTarget, Step);
    const FVector Before = Present;
    Present += Error * (AcceleratingTime / TimeToTarget);
    return (Before + Present) * (0.5 * AcceleratingTime) + Present * (Step - AcceleratingTime);
}
}

ARiverlightCoastalCourier::ARiverlightCoastalCourier()
{
    AutoPossessAI = EAutoPossessAI::Disabled;
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;

    Body = CreateDefaultSubobject<UBoxComponent>(TEXT("CourierCollision"));
    Body->InitBoxExtent(FVector(160, 145, BodyHalfHeight));
    Body->SetCollisionProfileName(TEXT("Pawn"));
    Body->SetGenerateOverlapEvents(false);
    SetRootComponent(Body);

    VisualRoot = CreateDefaultSubobject<USceneComponent>(TEXT("CourierVisual"));
    VisualRoot->SetupAttachment(Body);
    Boom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CourierChaseBoom"));
    Boom->SetupAttachment(Body);
    Boom->SetRelativeTransform(FTransform(FRotator(-15, 0, 0), FVector(0, 0, 120)));
    Boom->SocketOffset = FVector(0, 35, 55);
    Boom->TargetArmLength = 760.f;
    Boom->ProbeSize = 14.f;
    Boom->bEnableCameraLag = true;
    Boom->CameraLagSpeed = 8.f;
    Boom->CameraLagMaxDistance = 185.f;
    Boom->bUsePawnControlRotation = false;
    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("CourierChaseCamera"));
    Camera->SetupAttachment(Boom, USpringArmComponent::SocketName);
    Camera->FieldOfView = 78.f;
}

void ARiverlightCoastalCourier::BeginPlay()
{
    Super::BeginPlay();
    BuildRiverlightAircraftVisual(*this, *VisualRoot);
    FHitResult FloorHit;
    if (ProbeDeck(FloorHit))
    {
        LandedSite = IdentifyDeck(FloorHit, GetActorLocation());
    }
}

FVector ARiverlightCoastalCourier::SpawnLocation()
{
    return ParkingFloor(0) + FVector(0, 0, BodyHalfHeight + FloorGap);
}

bool ARiverlightCoastalCourier::ProbeDeck(FHitResult& Hit) const
{
    const FVector Position = GetActorLocation();
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(RiverlightCourierDeck), false, this);
    const FCollisionResponseParams Responses(Body->GetCollisionResponseToChannels());
    return GetWorld()->SweepSingleByChannel(Hit, Position, Position - FVector(0, 0, 16), Body->GetComponentQuat(),
        Body->GetCollisionObjectType(), FCollisionShape::MakeBox(Body->GetScaledBoxExtent()), Query, Responses);
}

int32 ARiverlightCoastalCourier::GetLandedSite() const
{
    if (bAirborne || LandedSite == INDEX_NONE)
    {
        return INDEX_NONE;
    }
    FHitResult Hit;
    return ProbeDeck(Hit) && IdentifyDeck(Hit, GetActorLocation()) == LandedSite ? LandedSite : INDEX_NONE;
}

FVector ARiverlightCoastalCourier::GetDestinationFloor() const
{
    return ParkingFloor(DestinationSite);
}

double ARiverlightCoastalCourier::GetDestinationRangeM() const
{
    return FVector::Dist2D(GetActorLocation(), GetDestinationFloor()) / CmPerMeter;
}

double ARiverlightCoastalCourier::GetSpeedMps() const
{
    return Velocity.Size() / CmPerMeter;
}

double ARiverlightCoastalCourier::GetReferenceFloorZ() const
{
    const double NorthFraction = (GetActorLocation().Y - Floor(0).Y) / (Floor(1).Y - Floor(0).Y);
    return FMath::Lerp(Floor(0).Z, Floor(1).Z, FMath::Clamp(NorthFraction, 0.0, 1.0));
}

double ARiverlightCoastalCourier::GetHeightM() const
{
    return (GetActorLocation().Z - Body->GetScaledBoxExtent().Z - GetReferenceFloorZ()) / CmPerMeter;
}

void ARiverlightCoastalCourier::FlightAxisForward(float Value)
{
    ForwardInput = FMath::Clamp(Value, -1.f, 1.f);
    if (FMath::Abs(ForwardInput) > 0.10f)
    {
        CancelApproach(TEXT("throttle"));
    }
}

void ARiverlightCoastalCourier::FlightAxisRight(float Value)
{
    SteerInput = FMath::Clamp(Value, -1.f, 1.f);
    if (FMath::Abs(SteerInput) > 0.10f)
    {
        CancelApproach(TEXT("steering"));
    }
}

void ARiverlightCoastalCourier::SetClimbHeld(bool bHeld)
{
    bClimbHeld = bHeld;
    if (bHeld)
    {
        CancelApproach(TEXT("climb"));
    }
}

void ARiverlightCoastalCourier::SetDescentHeld(bool bHeld)
{
    bDescentHeld = bHeld;
    if (bHeld)
    {
        CancelApproach(TEXT("descent"));
    }
}

void ARiverlightCoastalCourier::SetBrakeHeld(bool bHeld)
{
    if (bHeld && !bBrakeHeld && bAirborne)
    {
        CancelApproach(TEXT("brake"));
        if (Velocity.Size2D() > CmPerMeter)
        {
            LogFlight(TEXT("courier_brake"), DestinationSite);
        }
    }
    bBrakeHeld = bHeld;
}

void ARiverlightCoastalCourier::ClearFlightInput()
{
    ForwardInput = SteerInput = 0.f;
    bClimbHeld = bDescentHeld = bBrakeHeld = false;
}

FString ARiverlightCoastalCourier::ToggleFlight()
{
    if (bAirborne)
    {
        return TEXT("The courier is flying. Use R for approach or C for manual descent.");
    }
    const int32 Site = GetLandedSite();
    if (!GetController() || Site == INDEX_NONE)
    {
        return TEXT("Takeoff requires a pilot and a firm landing berth.");
    }
    ClearFlightInput();
    DestinationSite = 1 - Site;
    bAirborne = bLifting = true;
    HoverTargetZ = GetActorLocation().Z + TakeoffHeight;
    NextSample = FlightSeconds + 0.5;
    LogFlight(TEXT("courier_takeoff"), Site);
    return TEXT("Lifting to 55 metres. Use Q to face the destination berth.");
}

FString ARiverlightCoastalCourier::ToggleApproach()
{
    if (bApproaching)
    {
        CancelApproach(TEXT("toggle"));
        return TEXT("Landing assist cancelled. Manual controls restored.");
    }
    const double RangeCm = GetDestinationRangeM() * CmPerMeter;
    const double StopDistance = Velocity.SizeSquared2D() / (2.0 * BrakeAcceleration);
    const TCHAR* Reason = nullptr;
    FString Message;
    if (!bAirborne || bLifting)
    {
        Reason = TEXT("flight_required");
        Message = TEXT("Finish the lift before requesting assisted landing.");
    }
    else if (RangeCm > ApproachRange)
    {
        Reason = TEXT("out_of_range");
        Message = TEXT("Fly within 1.8 km to request assisted landing.");
    }
    else if (StopDistance > 1000.0 && RangeCm < StopDistance + 5000.0)
    {
        Reason = TEXT("brake_required");
        Message = TEXT("Hold Ctrl to brake, then request landing again.");
    }
    if (Reason)
    {
        LogFlight(TEXT("courier_approach_denied"), DestinationSite, FString::Printf(TEXT("reason=%s"), Reason));
        return Message;
    }
    bApproaching = true;
    bAligned = false;
    LogFlight(TEXT("courier_approach"), DestinationSite);
    return FString::Printf(TEXT("Assisted landing engaged at %s."), SiteName(DestinationSite));
}

void ARiverlightCoastalCourier::CancelApproach(const TCHAR* Reason)
{
    if (bApproaching)
    {
        bApproaching = bAligned = false;
        LogFlight(TEXT("courier_approach_cancelled"), DestinationSite, FString::Printf(TEXT("reason=%s"), Reason));
    }
}

void ARiverlightCoastalCourier::FaceDestination()
{
    const FVector ToBerth = GetDestinationFloor() - GetActorLocation();
    if (ToBerth.SizeSquared2D() > FMath::Square(250.0))
    {
        const FRotator Bearing(0.0, ToBerth.Rotation().Yaw, 0.0);
        SetActorRotation(Bearing);
        if (AController* PilotController = GetController())
        {
            PilotController->SetControlRotation(Bearing);
        }
        LogFlight(TEXT("courier_bearing"), DestinationSite);
    }
}

void ARiverlightCoastalCourier::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bAirborne)
    {
        // Sweep fixed-size substeps so neither a fast approach nor an ordinary frame hitch bypasses the deck.
        double Remaining = FMath::Min(static_cast<double>(DeltaSeconds), 0.20);
        while (Remaining > UE_SMALL_NUMBER && bAirborne)
        {
            const double Step = FMath::Min(Remaining, FlightStep);
            StepFlight(Step);
            Remaining -= Step;
        }
        if (bAirborne && FlightSeconds >= NextSample)
        {
            NextSample = FlightSeconds + 0.5;
            LogFlight(TEXT("courier_sample"), DestinationSite);
        }
    }
    UpdatePresentation(DeltaSeconds);
}

void ARiverlightCoastalCourier::StepFlight(double StepSeconds)
{
    FlightSeconds += StepSeconds;
    const FVector Position = GetActorLocation();
    const FVector ToBerth = GetDestinationFloor() - Position;
    const FVector ToBerthPlanar(ToBerth.X, ToBerth.Y, 0);
    FVector Horizontal(Velocity.X, Velocity.Y, 0);
    FVector Vertical(0, 0, Velocity.Z);
    FVector Demand = FVector::ZeroVector;
    double PlanarAcceleration = ThrustAcceleration;
    double VerticalDemand = 0.0;
    bool bLanding = false;

    if (bLifting)
    {
        const double LiftRemaining = FMath::Max(0.0, HoverTargetZ - Position.Z);
        VerticalDemand = FMath::Min(ClimbVelocity, FMath::Sqrt(2.0 * VerticalAcceleration * LiftRemaining));
    }
    else if (bApproaching)
    {
        const double Range = ToBerthPlanar.Size();
        const double HeightAboveDeck = -ToBerth.Z - Body->GetScaledBoxExtent().Z;
        PlanarAcceleration = BrakeAcceleration;
        const double ApproachSpeed = FMath::Min3(19000.0, Range * 0.95, FMath::Sqrt(2.0 * 10000.0 * Range));
        Demand = ToBerthPlanar.GetSafeNormal() * ApproachSpeed;
        bAligned |= Range < 95.0 && Horizontal.SizeSquared() < FMath::Square(90.0);
        VerticalDemand = bAligned ? -FMath::Clamp(HeightAboveDeck * 0.95, 220.0, 2000.0)
            : FMath::Clamp((ApproachClearance - HeightAboveDeck) * 0.95, 0.0, ClimbVelocity);
        bLanding = bAligned;
    }
    else
    {
        if (!FMath::IsNearlyZero(SteerInput, 0.02f))
        {
            FRotator Heading = GetActorRotation();
            const double TurnRate = FMath::Lerp(70.0, 21.0, FMath::Clamp(Horizontal.Size() / ThrustSpeed, 0.0, 1.0));
            Heading.Yaw += SteerInput * TurnRate * StepSeconds;
            SetActorRotation(Heading);
        }
        const double RequestedSpeed = ForwardInput * (ForwardInput >= 0.f ? ThrustSpeed : ReverseSpeed);
        Demand = bBrakeHeld ? FVector::ZeroVector : GetActorForwardVector() * RequestedSpeed;
        PlanarAcceleration = bBrakeHeld ? BrakeAcceleration
            : FMath::IsNearlyZero(ForwardInput, 0.02f) ? CoastDeceleration : ThrustAcceleration;
        if (bClimbHeld != bDescentHeld)
        {
            const double ReferenceFloor = GetReferenceFloorZ();
            const double Clearance = Position.Z - Body->GetScaledBoxExtent().Z - ReferenceFloor;
            const bool bNearBerth = FVector::DistSquared2D(Position, ParkingFloor(0)) <= FMath::Square(LandingRadius)
                || FVector::DistSquared2D(Position, ParkingFloor(1)) <= FMath::Square(LandingRadius);
            VerticalDemand = bClimbHeld ? ClimbVelocity : -FMath::Clamp(Clearance * 0.85, 220.0, 1800.0);
            if (bDescentHeld && !bNearBerth)
            {
                VerticalDemand = FMath::Max(VerticalDemand, (1800.0 - Clearance) * 0.95);
            }
            bLanding = bDescentHeld && bNearBerth;
        }
    }

    FVector Displacement = IntegrateVelocity(Horizontal, Demand, PlanarAcceleration, StepSeconds);
    Displacement += IntegrateVelocity(Vertical, FVector(0, 0, VerticalDemand), VerticalAcceleration, StepSeconds);
    const double Ceiling = bLifting ? HoverTargetZ : GetReferenceFloorZ() + Body->GetScaledBoxExtent().Z + 42000.0;
    if (Position.Z + Displacement.Z > Ceiling)
    {
        Displacement.Z = FMath::Max(0.0, Ceiling - Position.Z);
        Vertical.Z = 0.0;
    }
    Velocity = Horizontal + Vertical;
    MoveSwept(Displacement, bLanding);
    if (bLifting && GetActorLocation().Z >= HoverTargetZ - 0.5)
    {
        bLifting = false;
        Velocity.Z = 0.0;
        LogFlight(TEXT("courier_hover"), DestinationSite);
    }
}

void ARiverlightCoastalCourier::MoveSwept(const FVector& Displacement, bool bDescendingToDeck)
{
    if (Displacement.IsNearlyZero(UE_SMALL_NUMBER))
    {
        return;
    }
    const FVector Before = GetActorLocation();
    FHitResult Hit;
    SetActorLocation(Before + Displacement, true, &Hit, ETeleportType::None);
    const double StepMeters = FVector::Dist(Before, GetActorLocation()) / CmPerMeter;
    PathMeters += StepMeters;
    MaxStepMeters = FMath::Max(MaxStepMeters, StepMeters);
    if (!Hit.bBlockingHit)
    {
        return;
    }

    const int32 Site = IdentifyDeck(Hit, GetActorLocation());
    if (Site != INDEX_NONE && bDescendingToDeck && Displacement.Z < 0.0
        && Velocity.SizeSquared2D() <= FMath::Square(LandingPlanarSpeed)
        && FMath::Abs(Velocity.Z) <= LandingVerticalSpeed)
    {
        TouchDown(Hit, Site);
        return;
    }
    const FVector Normal = Hit.Normal.GetSafeNormal();
    const double NormalSpeed = FMath::Min(0.0, FVector::DotProduct(Velocity, Normal));
    Velocity -= Normal * NormalSpeed;
    if (FlightSeconds >= NextCollisionLog)
    {
        NextCollisionLog = FlightSeconds + 0.5;
        LogFlight(TEXT("courier_collision"), DestinationSite,
            FString::Printf(TEXT("normal_mps=%.3f normal_z=%.3f"), -NormalSpeed / CmPerMeter, Normal.Z));
    }
    if (bLifting && Normal.Z < -0.30)
    {
        bLifting = false;
    }
}

void ARiverlightCoastalCourier::TouchDown(const FHitResult& Hit, int32 Site)
{
    const bool bAssisted = bApproaching;
    const double LandingSpeed = GetSpeedMps();
    bAirborne = bLifting = bApproaching = bAligned = false;
    LandedSite = Site;
    DestinationSite = 1 - Site;
    Velocity = FVector::ZeroVector;
    ClearFlightInput();
    LogFlight(TEXT("courier_landed"), Site,
        FString::Printf(TEXT("floor_z_cm=%.3f touchdown_mps=%.3f walkable=1 reason=%s"),
            Hit.ImpactPoint.Z, LandingSpeed, bAssisted ? TEXT("assist") : TEXT("manual")));
}

void ARiverlightCoastalCourier::UpdatePresentation(float DeltaSeconds)
{
    const double ForwardSpeed = FVector::DotProduct(Velocity, GetActorForwardVector());
    const float Pace = static_cast<float>(FMath::Clamp(FMath::Abs(ForwardSpeed) / ThrustSpeed, 0.0, 1.0));
    const float TurnInput = bAirborne && !bLifting && !bApproaching ? SteerInput : 0.f;
    const float TargetBank = -TurnInput * FMath::Lerp(22.f, 34.f, Pace);
    const float TargetPitch = bAirborne ? -Pace * 5.f + static_cast<float>(Velocity.Z / ClimbVelocity) * 4.f : 0.f;
    VisibleBank = FMath::FInterpTo(VisibleBank, TargetBank, DeltaSeconds, 7.f);
    VisiblePitch = FMath::FInterpTo(VisiblePitch, TargetPitch, DeltaSeconds, 6.f);
    VisualRoot->SetRelativeRotation(FRotator(VisiblePitch, 0, VisibleBank));
    Boom->TargetArmLength = FMath::FInterpTo(Boom->TargetArmLength, 760.f + Pace * 160.f, DeltaSeconds, 3.5f);
    Camera->SetFieldOfView(FMath::FInterpTo(Camera->FieldOfView, 78.f + 9.f * Pace, DeltaSeconds, 3.5f));
    const int32 BankSign = FMath::Abs(TurnInput) > 0.10f ? (TurnInput > 0.f ? 1 : -1) : 0;
    if (BankSign == 0)
    {
        ReportedBankSign = 0;
    }
    else if (BankSign != ReportedBankSign && -VisibleBank * BankSign >= 5.f)
    {
        ReportedBankSign = BankSign;
        LogFlight(TEXT("courier_bank"), DestinationSite);
    }
}

FString ARiverlightCoastalCourier::GetStatus() const
{
    if (!bAirborne)
    {
        const int32 Site = GetLandedSite();
        return Site == INDEX_NONE ? TEXT("Berth check failed") : FString::Printf(TEXT("Parked at %s"), SiteName(Site));
    }
    if (bLifting)
    {
        return TEXT("Vertical lift. Thrust unlocks at 55 metres.");
    }
    if (bApproaching)
    {
        return bAligned ? TEXT("Aligned. Descending to the deck.") : TEXT("Holding clearance and slowing for the berth.");
    }
    if (bBrakeHeld)
    {
        return TEXT("Airbrake engaged");
    }
    return FString::Printf(TEXT("Flying toward %s"), SiteName(DestinationSite));
}

void ARiverlightCoastalCourier::LogFlight(const TCHAR* Event, int32 Site, const FString& Details) const
{
    const FVector Location = GetActorLocation();
    UE_LOG(LogRiverlightCoastalCourier, Display,
        TEXT("[RiverlightCoastalCourier] event=%s site=%d craft=%u elapsed=%.3f speed_mps=%.3f x_cm=%.3f y_cm=%.3f z_cm=%.3f path_m=%.3f max_step_m=%.6f height_m=%.3f range_m=%.3f yaw_deg=%.3f bank_deg=%.3f %s"),
        Event, Site, GetUniqueID(), FlightSeconds, GetSpeedMps(), Location.X, Location.Y, Location.Z,
        PathMeters, MaxStepMeters, GetHeightM(), FVector::Dist2D(Location, ParkingFloor(Site)) / CmPerMeter,
        GetActorRotation().Yaw, VisibleBank, *Details);
}
