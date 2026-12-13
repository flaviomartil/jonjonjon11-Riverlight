#include "RiverlightOrbitalCraft.h"

#include "Algo/Reverse.h"
#include "Camera/CameraComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/SpringArmComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "ProceduralMeshComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightOrbitalCraft, Log, All);

namespace RiverlightOrbitalCraft
{
constexpr double FlightStep = 1.0 / 120.0;
constexpr double MaxFlightSpeed = 2400.0;
constexpr double ReverseSpeed = 1200.0;
constexpr double LateralSpeed = 1500.0;
constexpr double VerticalSpeed = 1200.0;
constexpr double ThrustAcceleration = 2000.0;
constexpr double PassiveDeceleration = 480.0;
constexpr double BrakeDeceleration = 3800.0;
constexpr double DockAcceleration = 1850.0;
constexpr double MaxDockSpeed = 1600.0;
// Time needed to brake from the approach speed limit. Taper the final approach
// over this interval so the swept hull settles above the pad.
constexpr double DockResponseSeconds = MaxDockSpeed / DockAcceleration;
constexpr double DockDistance = 10.0;
constexpr double DockSpeed = 20.0;
constexpr double FlightRadius = 30000.0;

FVector IntegrateVelocity(FVector& Velocity, const FVector& Desired, double Acceleration, double Seconds)
{
    const FVector Difference = Desired - Velocity;
    const double ChangeTime = Difference.Size() / Acceleration;
    if (ChangeTime <= UE_SMALL_NUMBER)
    {
        Velocity = Desired;
        return Desired * Seconds;
    }

    const double Accelerating = FMath::Min(ChangeTime, Seconds);
    const FVector PreviousVelocity = Velocity;
    Velocity = ChangeTime <= Seconds ? Desired : Velocity + Difference * (Accelerating / ChangeTime);
    return (PreviousVelocity + Velocity) * (0.5 * Accelerating) + Velocity * (Seconds - Accelerating);
}

struct FOrbitalHullSurface
{
    TArray<FVector> Vertices;
    TArray<int32> Indices;
    TArray<FVector> Normals;
    TArray<FVector2D> TexCoords;

    void AddFace(TArray<FVector> Face, const FVector& Outward)
    {
        FVector Normal = FVector::CrossProduct(Face[1] - Face[0], Face[2] - Face[0]).GetSafeNormal();
        if (FVector::DotProduct(Normal, Outward) < 0)
        {
            Algo::Reverse(Face);
            Normal = -Normal;
        }

        const int32 Start = Vertices.Num();
        const FVector Along = (Face[1] - Face[0]).GetSafeNormal();
        const FVector Across = FVector::CrossProduct(Normal, Along);
        for (const FVector& Position : Face)
        {
            Vertices.Add(Position);
            Normals.Add(Normal);
            TexCoords.Emplace(FVector::DotProduct(Position, Along) * 0.01, FVector::DotProduct(Position, Across) * 0.01);
        }
        for (int32 Index = 2; Index < Face.Num(); ++Index)
        {
            Indices.Append({Start, Start + Index - 1, Start + Index});
        }
    }

    void AddTo(UProceduralMeshComponent& Mesh, int32 Section) const
    {
        Mesh.CreateMeshSection_LinearColor(Section, Vertices, Indices, Normals, TexCoords,
            TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
    }
};

struct FOrbitalHullRing
{
    double X;
    double HalfWidth;
    double HalfHeight;

    FVector Position(double Angle) const
    {
        return FVector(X, HalfWidth * FMath::Cos(Angle), HalfHeight * FMath::Sin(Angle));
    }
};

void MakeFuselage(FOrbitalHullSurface& Top, FOrbitalHullSurface& Keel)
{
    constexpr FOrbitalHullRing Rings[] = {{-160.0, 51.0, 30.0}, {-90.0, 73.0, 43.0},
        {-6.0, 70.0, 47.0}, {101.0, 37.0, 26.0}, {171.0, 12.0, 11.0}};
    constexpr int32 Sides = 12;
    constexpr double Step = UE_DOUBLE_TWO_PI / Sides;

    TArray<FVector> Nose;
    TArray<FVector> Tail;
    for (int32 Index = 0; Index < Sides; ++Index)
    {
        const double FirstAngle = Step * Index;
        const double NextAngle = FirstAngle + Step;
        const double Midpoint = (FirstAngle + NextAngle) * 0.5;
        const FVector Outward(0, FMath::Cos(Midpoint), FMath::Sin(Midpoint));
        FOrbitalHullSurface& Surface = Outward.Z < -0.20 ? Keel : Top;
        Tail.Add(Rings[0].Position(FirstAngle));
        Nose.Add(Rings[UE_ARRAY_COUNT(Rings) - 1].Position(FirstAngle));

        for (int32 Ring = 1; Ring < UE_ARRAY_COUNT(Rings); ++Ring)
        {
            const FOrbitalHullRing& Aft = Rings[Ring - 1];
            const FOrbitalHullRing& Fore = Rings[Ring];
            Surface.AddFace({Aft.Position(FirstAngle), Fore.Position(FirstAngle), Fore.Position(NextAngle), Aft.Position(NextAngle)}, Outward);
        }
    }
    Keel.AddFace(MoveTemp(Tail), -FVector::ForwardVector);
    Top.AddFace(MoveTemp(Nose), FVector::ForwardVector);
}

void MakeWing(FOrbitalHullSurface& Surface, double Side)
{
    const TArray<FVector> Outline = {{68, Side * 47, -7}, {-13, Side * 167, 3},
        {-116, Side * 172, 7}, {-167, Side * 63, -8}, {-118, Side * 43, -11}};
    TArray<FVector> Underside;
    for (const FVector& Corner : Outline)
    {
        Underside.Add(Corner - FVector(0, 0, 13));
    }
    Surface.AddFace(Outline, FVector::UpVector);
    Surface.AddFace(Underside, -FVector::UpVector);
    const FVector Inside(-70.0, Side * 86.0, -10.0);
    for (int32 Index = 0; Index < Outline.Num(); ++Index)
    {
        const int32 Next = (Index + 1) % Outline.Num();
        const FVector Outward = ((Outline[Index] + Outline[Next]) * 0.5 - Inside).GetSafeNormal2D();
        Surface.AddFace({Outline[Index], Underside[Index], Underside[Next], Outline[Next]}, Outward);
    }
}
}

ARiverlightOrbitalCraft::ARiverlightOrbitalCraft()
{
    AutoPossessAI = EAutoPossessAI::Disabled;
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;

    Body = CreateDefaultSubobject<USphereComponent>(TEXT("OrbitalCraftSweep"));
    Body->InitSphereRadius(170.f);
    Body->SetCollisionProfileName(TEXT("Pawn"));
    Body->SetGenerateOverlapEvents(false);
    SetRootComponent(Body);

    VisualRoot = CreateDefaultSubobject<USceneComponent>(TEXT("OrbitalHullOrientation"));
    VisualRoot->SetupAttachment(Body);

    Boom = CreateDefaultSubobject<USpringArmComponent>(TEXT("OrbitalChaseBoom"));
    Boom->SetupAttachment(Body);
    Boom->SetRelativeLocation(FVector(0, 0, 94));
    Boom->SetRelativeRotation(FRotator(-9.0, 0.0, 0.0));
    Boom->TargetArmLength = 575.f;
    Boom->SocketOffset = FVector(0, 37, 20);
    Boom->ProbeSize = 15.f;
    Boom->bUsePawnControlRotation = false;
    Boom->bEnableCameraLag = true;
    Boom->CameraLagSpeed = 12.f;
    Boom->CameraLagMaxDistance = 142.f;

    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("OrbitalChaseCamera"));
    Camera->SetupAttachment(Boom, USpringArmComponent::SocketName);
    Camera->FieldOfView = 78.f;
}

void ARiverlightOrbitalCraft::BeginPlay()
{
    Super::BeginPlay();
    if (HasAuthority())
    {
        Berth = GetActorTransform();
    }
    if (GetNetMode() != NM_DedicatedServer)
    {
        BuildCraftVisual();
    }
    if (HasAuthority())
    {
        LogEvent(TEXT("craft_ready"), FString::Printf(TEXT("collision_radius_cm=%.2f"), Body->GetScaledSphereRadius()));
    }
}

void ARiverlightOrbitalCraft::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ARiverlightOrbitalCraft, Berth);
    DOREPLIFETIME(ARiverlightOrbitalCraft, bTransferTransit);
    DOREPLIFETIME(ARiverlightOrbitalCraft, Velocity);
    DOREPLIFETIME(ARiverlightOrbitalCraft, Phase);
    DOREPLIFETIME(ARiverlightOrbitalCraft, BankDegrees);
    DOREPLIFETIME(ARiverlightOrbitalCraft, bBrakeHeld);
    DOREPLIFETIME(ARiverlightOrbitalCraft, bAtFlightBoundary);
    DOREPLIFETIME(ARiverlightOrbitalCraft, bReturnWasBlocked);
    DOREPLIFETIME(ARiverlightOrbitalCraft, bCrewPaused);
}

void ARiverlightOrbitalCraft::EnableCrewControl()
{
    if (HasAuthority() && !bCrewControlled)
    {
        bCrewControlled = true;
        CrewAim = GetActorRotation();
        bAlwaysRelevant = true;
        SetNetUpdateFrequency(40.0f);
        SetMinNetUpdateFrequency(20.0f);
        SetReplicateMovement(true);
        SetReplicates(true);
    }
}

void ARiverlightOrbitalCraft::SetCrewAim(const FRotator& Aim)
{
    if (HasAuthority() && bCrewControlled && !Aim.ContainsNaN())
    {
        CrewAim = FRotator(FMath::Clamp(FMath::UnwindDegrees(Aim.Pitch), -62.0, 62.0),
            FMath::UnwindDegrees(Aim.Yaw), 0.0);
    }
}

void ARiverlightOrbitalCraft::SetCrewPaused(bool bPaused)
{
    if (!HasAuthority() || !bCrewControlled || bCrewPaused == bPaused)
    {
        return;
    }
    bCrewPaused = bPaused;
    if (IsAirborne())
    {
        LogEvent(bPaused ? TEXT("craft_pause") : TEXT("craft_resume"), FString::Printf(TEXT("clock_s=%.6f"), Clock));
    }
    ForceNetUpdate();
}

void ARiverlightOrbitalCraft::FlightAxisForward(float Value)
{
    ForwardInput = FMath::Clamp(Value, -1.0f, 1.0f);
}

void ARiverlightOrbitalCraft::FlightAxisRight(float Value)
{
    RightInput = FMath::Clamp(Value, -1.0f, 1.0f);
}

void ARiverlightOrbitalCraft::SetClimbHeld(bool bHeld) { bClimbHeld = bHeld; }
void ARiverlightOrbitalCraft::SetDescentHeld(bool bHeld) { bDescentHeld = bHeld; }

void ARiverlightOrbitalCraft::SetBrakeHeld(bool bHeld)
{
    if (bBrakeHeld == bHeld)
    {
        return;
    }
    bBrakeHeld = bHeld;
    bMeasuringBrake = bHeld && Phase == EFlightPhase::Flight && GetSpeedMps() >= 0.2;
    if (bMeasuringBrake)
    {
        BrakeStarted = Clock;
        BrakeDistanceCm = 0.0;
        LogEvent(TEXT("brake_begin"));
    }
}

void ARiverlightOrbitalCraft::ClearFlightInput()
{
    ForwardInput = 0.f;
    RightInput = 0.f;
    bClimbHeld = false;
    bDescentHeld = false;
    SetBrakeHeld(false);
}

bool ARiverlightOrbitalCraft::ToggleLaunchOrDock()
{
    auto* Pilot = GetController();
    if (!HasAuthority() || (!Pilot && !bCrewControlled) || bCrewPaused || bTransferTransit || Phase == EFlightPhase::Returning)
    {
        return false;
    }

    ClearFlightInput();
    if (IsDocked())
    {
        CrewAim = Berth.Rotator();
        if (Pilot)
        {
            Pilot->SetControlRotation(CrewAim);
        }
        Phase = EFlightPhase::Flight;
        bReturnWasBlocked = false;
        NextSample = Clock;
        LogEvent(TEXT("launch"));
    }
    else
    {
        Phase = EFlightPhase::Returning;
        ReturnStarted = Clock;
        LogEvent(TEXT("return_requested"));
    }
    ForceNetUpdate();
    return true;
}

bool ARiverlightOrbitalCraft::ReframeForSoloTransfer(const FVector& Start, const FTransform& TargetBerth, bool bInTransit)
{
    auto* Pilot = GetController();
    if (GetNetMode() != NM_Standalone || !Pilot || !ReframeTransfer(Start, TargetBerth, bInTransit))
    {
        return false;
    }
    Pilot->SetControlRotation(TargetBerth.Rotator());
    return true;
}

ARiverlightLunarCrewCraft::ARiverlightLunarCrewCraft()
{
    GetReplicatedMovement_Mutable().LocationQuantizationLevel = EVectorQuantization::RoundTwoDecimals;
}

bool ARiverlightOrbitalCraft::ReframeForCrewTransfer(const FVector& Start, const FTransform& TargetBerth, bool bInTransit)
{
    if (!HasAuthority() || !bCrewControlled || bCrewPaused || !ReframeTransfer(Start, TargetBerth, bInTransit))
    {
        return false;
    }
    CrewAim = TargetBerth.Rotator();
    ForceNetUpdate();
    return true;
}

bool ARiverlightOrbitalCraft::ReframeTransfer(const FVector& Start, const FTransform& TargetBerth, bool bInTransit)
{
    if (Phase != EFlightPhase::Flight || Start.ContainsNaN() || TargetBerth.ContainsNaN())
    {
        return false;
    }
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(RiverlightTransferFrame), false, this);
    const FCollisionResponseParams Response(Body->GetCollisionResponseToChannels());
    const FCollisionShape Bounds = FCollisionShape::MakeSphere(Body->GetScaledSphereRadius());
    for (const FVector& Location : {Start, TargetBerth.GetLocation()})
    {
        if (GetWorld()->OverlapBlockingTestByChannel(Location, FQuat::Identity, Body->GetCollisionObjectType(), Bounds, Query, Response))
        {
            return false;
        }
    }
    if (!SetActorLocationAndRotation(Start, TargetBerth.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics))
    {
        return false;
    }
    Berth = TargetBerth;
    bTransferTransit = bInTransit;
    Velocity = FVector::ZeroVector;
    ClearFlightInput();
    bAtFlightBoundary = bReturnWasBlocked = false;
    return true;
}

bool ARiverlightOrbitalCraft::IsDocked() const { return Phase == EFlightPhase::Docked; }
bool ARiverlightOrbitalCraft::IsAirborne() const { return !IsDocked(); }

FVector ARiverlightOrbitalCraft::GetFireOrigin() const
{
    return VisualRoot->GetComponentTransform().TransformPosition(FVector(216, 0, -14));
}

FVector ARiverlightOrbitalCraft::GetFireDirection() const { return GetActorForwardVector(); }
double ARiverlightOrbitalCraft::GetSpeedMps() const { return Velocity.Size() * 0.01; }

FString ARiverlightOrbitalCraft::GetFlightStatus() const
{
    if (IsDocked())
    {
        return TEXT("Secured to the orbital berth");
    }
    if (bCrewPaused)
    {
        return TEXT("Flight paused for the returning crew member");
    }
    if (Phase == EFlightPhase::Returning)
    {
        return FString::Printf(TEXT("Berth approach  |  %.1f m remaining"), FVector::Dist(Berth.GetLocation(), GetActorLocation()) * 0.01);
    }
    if (bReturnWasBlocked)
    {
        return TEXT("Berth approach blocked. Clear the path, then press G.");
    }
    if (bAtFlightBoundary)
    {
        return TEXT("Training boundary. Turn back toward the berth.");
    }
    if (bBrakeHeld)
    {
        return TEXT("Braking thrusters");
    }
    return GetSpeedMps() < 0.05 ? TEXT("Holding position in the orbital frame") : TEXT("Orbital flight");
}

void ARiverlightOrbitalCraft::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UpdateCameraAndBank(DeltaSeconds);
    if (!HasAuthority())
    {
        const double Now = GetWorld()->GetTimeSeconds();
        if (Now >= NextReplicaSample)
        {
            NextReplicaSample = Now + 0.25;
            LogReplicaPose();
        }
        return;
    }
    if (IsDocked() || bCrewPaused || bTransferTransit)
    {
        return;
    }

    for (double Remaining = FMath::Min(static_cast<double>(DeltaSeconds), 0.10); Remaining > UE_SMALL_NUMBER;)
    {
        const double Step = FMath::Min(Remaining, RiverlightOrbitalCraft::FlightStep);
        Remaining -= Step;
        Clock += Step;
        if (Phase == EFlightPhase::Flight)
        {
            StepFlight(Step);
        }
        else if (Phase == EFlightPhase::Returning)
        {
            StepReturn(Step);
        }
        else
        {
            break;
        }
    }

    if (IsAirborne() && Clock >= NextSample)
    {
        NextSample = Clock + 0.25;
        LogEvent(TEXT("craft_sample"), FString::Printf(TEXT("forward=%.3f lateral=%.3f climb=%d descent=%d brake=%d bank_deg=%.2f"),
            ForwardInput, RightInput, bClimbHeld, bDescentHeld, bBrakeHeld, BankDegrees));
    }
}

void ARiverlightOrbitalCraft::StepFlight(double Seconds)
{
    namespace Flight = RiverlightOrbitalCraft;
    const FVector Before = GetActorLocation();
    const double ForwardScale = ForwardInput >= 0 ? Flight::MaxFlightSpeed : Flight::ReverseSpeed;
    const FVector RawDesired = GetActorForwardVector() * (ForwardInput * ForwardScale)
        + GetActorRightVector() * (RightInput * Flight::LateralSpeed)
        + FVector::UpVector * ((bClimbHeld - bDescentHeld) * Flight::VerticalSpeed);
    const FVector Desired = bBrakeHeld ? FVector::ZeroVector : RawDesired.GetClampedToMaxSize(Flight::MaxFlightSpeed);
    const double Acceleration = bBrakeHeld ? Flight::BrakeDeceleration : Desired.IsNearlyZero() ? Flight::PassiveDeceleration : Flight::ThrustAcceleration;
    FVector Delta = Flight::IntegrateVelocity(Velocity, Desired, Acceleration, Seconds);

    const FVector FromBerth = Before + Delta - Berth.GetLocation();
    const bool bOutside = FromBerth.SizeSquared() > FMath::Square(Flight::FlightRadius);
    if (bOutside)
    {
        const FVector Outward = FromBerth.GetSafeNormal();
        Delta = Berth.GetLocation() + Outward * Flight::FlightRadius - Before;
        Velocity -= Outward * FMath::Max(0.0, FVector::DotProduct(Outward, Velocity));
        if (!bAtFlightBoundary)
        {
            LogEvent(TEXT("flight_boundary"));
        }
    }
    bAtFlightBoundary = bOutside;
    MoveSwept(Delta);

    if (bMeasuringBrake)
    {
        BrakeDistanceCm += FVector::Dist(Before, GetActorLocation());
        if (Velocity.IsNearlyZero())
        {
            bMeasuringBrake = false;
            LogEvent(TEXT("brake_end"), FString::Printf(TEXT("elapsed_s=%.3f distance_m=%.3f"),
                Clock - BrakeStarted, BrakeDistanceCm * 0.01));
        }
    }
}

void ARiverlightOrbitalCraft::StepReturn(double Seconds)
{
    namespace Flight = RiverlightOrbitalCraft;
    const FVector ToBerth = Berth.GetLocation() - GetActorLocation();
    const double Distance = ToBerth.Size();
    const bool bBerthReached = Distance <= Flight::DockDistance && Velocity.SizeSquared() <= FMath::Square(Flight::DockSpeed);
    const double ApproachSpeed = FMath::Min(Flight::MaxDockSpeed, Distance / Flight::DockResponseSeconds);
    const FVector Desired = ToBerth.GetSafeNormal() * ApproachSpeed;
    const FVector Delta = bBerthReached ? ToBerth : Flight::IntegrateVelocity(Velocity, Desired, Flight::DockAcceleration, Seconds);
    if (!MoveSwept(Delta))
    {
        Phase = EFlightPhase::Flight;
        bReturnWasBlocked = true;
        LogEvent(TEXT("return_aborted"), TEXT("reason=obstacle"));
    }
    else if (bBerthReached)
    {
        Phase = EFlightPhase::Docked;
        Velocity = FVector::ZeroVector;
        bAtFlightBoundary = false;
        bReturnWasBlocked = false;
        SetActorRotation(Berth.GetRotation());
        LogEvent(TEXT("docked"), FString::Printf(TEXT("return_s=%.3f"), Clock - ReturnStarted));
        ForceNetUpdate();
    }
}

bool ARiverlightOrbitalCraft::MoveSwept(const FVector& Delta)
{
    if (Delta.IsNearlyZero())
    {
        return true;
    }
    FHitResult Hit;
    SetActorLocation(GetActorLocation() + Delta, true, &Hit);
    if (!Hit.bBlockingHit)
    {
        return true;
    }
    const FVector Normal = Hit.Normal.GetSafeNormal();
    Velocity -= Normal * FMath::Min(0.0, FVector::DotProduct(Velocity, Normal));
    if (Clock >= NextCollisionReport)
    {
        NextCollisionReport = Clock + 0.25;
        LogEvent(TEXT("craft_collision"), FString::Printf(TEXT("blocking_actor=%s normal_x=%.3f normal_y=%.3f normal_z=%.3f"),
            *GetNameSafe(Hit.GetActor()), Normal.X, Normal.Y, Normal.Z));
    }
    return false;
}

void ARiverlightOrbitalCraft::UpdateCameraAndBank(float Seconds)
{
    if (HasAuthority() && !bCrewPaused)
    {
        const bool bManual = IsManualFlight();
        const AController* Pilot = GetController();
        if (IsAirborne() && (Pilot || bCrewControlled))
        {
            const FRotator View = bManual ? (Pilot ? Pilot->GetControlRotation() : CrewAim) : Berth.Rotator();
            const FRotator Attitude(FMath::Clamp(FMath::UnwindDegrees(View.Pitch), -62.0, 62.0), View.Yaw, 0);
            SetActorRotation(FMath::RInterpTo(GetActorRotation(), Attitude, Seconds, 6.0f));
        }
        const float RequestedBank = bManual && !bBrakeHeld ? RightInput * -31.0f : 0.f;
        BankDegrees = FMath::FInterpTo(BankDegrees, RequestedBank, Seconds, 5.5f);
    }
    VisualRoot->SetRelativeRotation(FRotator(0, 0, BankDegrees));
    const float SpeedLean = static_cast<float>(FMath::Min(GetSpeedMps() / 24.0, 1.0));
    Boom->TargetArmLength = FMath::FInterpTo(Boom->TargetArmLength, 575.f + SpeedLean * 92.f, Seconds, 4.0f);
    Camera->SetFieldOfView(FMath::FInterpTo(Camera->FieldOfView, 78.f + SpeedLean * 5.f, Seconds, 4.0f));
}

void ARiverlightOrbitalCraft::BuildCraftVisual()
{
    auto* Paint = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    auto* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    auto* Tube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    auto* Block = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (!Paint || !Ball || !Tube || !Block)
    {
        UE_LOG(LogRiverlightOrbitalCraft, Error, TEXT("Orbital craft could not load its render materials and trim meshes."));
        return;
    }

    const auto Tint = [Paint](UMeshComponent& Part, int32 Section, const TCHAR* Hex)
    {
        if (auto* Dye = UMaterialInstanceDynamic::Create(Paint, &Part))
        {
            Dye->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FColor::FromHex(Hex)));
            Part.SetMaterial(Section, Dye);
        }
    };
    auto* Hull = NewObject<UProceduralMeshComponent>(this, TEXT("OrbitalFuselage"));
    AddInstanceComponent(Hull);
    Hull->SetupAttachment(VisualRoot);
    Hull->SetCollisionProfileName(TEXT("NoCollision"));
    Hull->SetCanEverAffectNavigation(false);

    RiverlightOrbitalCraft::FOrbitalHullSurface Top, Keel, Wings;
    RiverlightOrbitalCraft::MakeFuselage(Top, Keel);
    RiverlightOrbitalCraft::MakeWing(Wings, -1.0);
    RiverlightOrbitalCraft::MakeWing(Wings, 1.0);
    Top.AddTo(*Hull, 0);
    Keel.AddTo(*Hull, 1);
    Wings.AddTo(*Hull, 2);
    Tint(*Hull, 0, TEXT("528E8C"));
    Tint(*Hull, 1, TEXT("233844"));
    Tint(*Hull, 2, TEXT("DEAA60"));
    Hull->RegisterComponent();

    const auto Trim = [this, &Tint](UStaticMesh* Mesh, const TCHAR* Color, const FVector& Point,
                                   const FVector& Size, const FRotator& Rotation = FRotator::ZeroRotator)
    {
        auto* Part = NewObject<UStaticMeshComponent>(this);
        AddInstanceComponent(Part);
        Part->SetupAttachment(VisualRoot);
        Part->SetMobility(EComponentMobility::Movable);
        Part->SetStaticMesh(Mesh);
        Part->SetRelativeTransform(FTransform(Rotation, Point, Size * 0.01));
        Part->SetCollisionProfileName(TEXT("NoCollision"));
        Part->SetCanEverAffectNavigation(false);
        Part->SetCastShadow(false);
        Tint(*Part, 0, Color);
        Part->RegisterComponent();
    };
    Trim(Ball, TEXT("20293A"), FVector(16, 0, 37), FVector(145, 92, 51));
    Trim(Ball, TEXT("467DAD"), FVector(31, 0, 53), FVector(116, 70, 30));
    Trim(Block, TEXT("B7E4DA"), FVector(4, 0, 66), FVector(56, 7, 4));

    for (const double Side : {-1.0, 1.0})
    {
        const double WingY = Side * 93.0;
        Trim(Tube, TEXT("26434B"), FVector(-108, WingY, 3), FVector(61, 61, 115), FRotator(90, 0, 0));
        Trim(Tube, TEXT("D3DACD"), FVector(-168, WingY, 3), FVector(57, 57, 14), FRotator(90, 0, 0));
        Trim(Ball, TEXT("56E7D1"), FVector(-179, WingY, 3), FVector(24, 42, 42));
        Trim(Block, TEXT("26434B"), FVector(-92, Side * 158, 21), FVector(79, 10, 43), FRotator(0, 0, Side * 18.0));
        Trim(Ball, Side < 0 ? TEXT("F3B07B") : TEXT("B4F6EB"), FVector(-25, Side * 159, 14), FVector(21, 12, 13));
    }

    Trim(Tube, TEXT("3E5263"), FVector(155, 0, -14), FVector(38, 38, 106), FRotator(90, 0, 0));
    Trim(Tube, TEXT("F0C878"), FVector(207, 0, -14), FVector(42, 42, 14), FRotator(90, 0, 0));
    Trim(Ball, TEXT("F4E8AC"), FVector(215, 0, -14), FVector(9, 24, 24));
}

void ARiverlightOrbitalCraft::LogEvent(const TCHAR* Event, const FString& Details) const
{
    const FVector Position = GetActorLocation();
    UE_LOG(LogRiverlightOrbitalCraft, Display,
        TEXT("Riverlight orbit event=%s x_cm=%.3f y_cm=%.3f z_cm=%.3f vx_cm_s=%.3f vy_cm_s=%.3f vz_cm_s=%.3f speed_mps=%.4f berth_error_m=%.4f phase=%s craft_id=%u %s"),
        Event, Position.X, Position.Y, Position.Z, Velocity.X, Velocity.Y, Velocity.Z,
        GetSpeedMps(), FVector::Dist(Position, Berth.GetLocation()) * 0.01, GetPhaseName(), GetUniqueID(), *Details);
}

void ARiverlightOrbitalCraft::LogReplicaPose() const
{
    const FVector Position = GetActorLocation();
    UE_LOG(LogRiverlightOrbitalCraft, Display,
        TEXT("Riverlight orbit replica event=craft_pose x_cm=%.3f y_cm=%.3f z_cm=%.3f speed_mps=%.4f phase=%s paused=%d"),
        Position.X, Position.Y, Position.Z, GetSpeedMps(), GetPhaseName(), bCrewPaused);
}

const TCHAR* ARiverlightOrbitalCraft::GetPhaseName() const
{
    return IsDocked() ? TEXT("docked") : Phase == EFlightPhase::Returning ? TEXT("return") : TEXT("flight");
}
