#include "RiverlightPlayground.h"

#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "RiverlightWaterfrontJournal.h"
#include "RiverlightWaterfrontResident.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightPlayground, Log, All);

namespace
{
constexpr double LaneY = -505;
constexpr double GateX = 385;
constexpr double LiftSeconds = 0.64;
constexpr double LiftCm = 255;
constexpr double PulseRadius = 12;
constexpr double PulseSpeed = 970;
constexpr double PulseRange = 545;
const FVector Pad(-125, LaneY, 0);
const FVector Release(245, -398, 0);
const FVector Repair(580, -403, 0);
const FVector Shelter(584, LaneY, 0);
const FVector GateClosed(GateX, LaneY, 130);

bool Grounded(const ACharacter& Pawn)
{
    const auto* Move = Pawn.GetCharacterMovement();
    return Move->IsMovingOnGround() && Move->CurrentFloor.IsWalkableFloor()
        && FMath::Abs(Move->CurrentFloor.HitResult.ImpactPoint.Z) < 24;
}

bool At(const ACharacter& Pawn, const FVector& Marker, double Radius)
{
    return Grounded(Pawn) && FVector::DistSquared2D(Pawn.GetActorLocation(), Marker) <= FMath::Square(Radius);
}

double ServerTime(const UWorld& World)
{
    const auto* State = World.GetGameState();
    return State ? State->GetServerWorldTimeSeconds() : World.GetTimeSeconds();
}
}

ARiverlightPlayground::ARiverlightPlayground()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("PlaygroundRoot")));
    bReplicates = true;
    bAlwaysRelevant = true;
    SetNetUpdateFrequency(30.f);
    SetMinNetUpdateFrequency(5.f);
    PrimaryActorTick.bCanEverTick = true;
}

void ARiverlightPlayground::BeginPlay()
{
    Super::BeginPlay();
    BuildScene();
    OnRep_View();
}

void ARiverlightPlayground::BuildScene()
{
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    auto* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Cube || !Sphere || !Base)
    {
        UE_LOG(LogRiverlightPlayground, Error, TEXT("Riverlight playground event=assets_missing"));
        return;
    }

    const auto Tint = [this, Base](const TCHAR* Hex)
    {
        auto* Paint = UMaterialInstanceDynamic::Create(Base, this);
        Paint->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FColor::FromHex(Hex)));
        return Paint;
    };
    auto* Stone = Tint(TEXT("425B63"));
    auto* Brass = Tint(TEXT("D89C58"));
    auto* Teal = Tint(TEXT("58CABC"));
    auto* Coral = Tint(TEXT("FF795D"));
    const auto Attach = [this](USceneComponent& Part)
    {
        AddInstanceComponent(&Part);
        Part.SetupAttachment(GetRootComponent());
    };
    const auto Batch = [&](UMaterialInterface* Paint, bool bBlocks)
    {
        auto* Mesh = NewObject<UInstancedStaticMeshComponent>(this);
        Attach(*Mesh);
        Mesh->SetStaticMesh(Cube);
        Mesh->SetMaterial(0, Paint);
        Mesh->SetCastShadow(false);
        Mesh->SetCollisionProfileName(bBlocks ? TEXT("BlockAll") : TEXT("NoCollision"));
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->RegisterComponent();
        return Mesh;
    };
    const auto Place = [](UInstancedStaticMeshComponent& Mesh, const FVector& Center, const FVector& Size)
    {
        Mesh.AddInstance(FTransform(FRotator::ZeroRotator, Center, Size / 100.0));
    };
    const auto Piece = [&](UStaticMesh* Shape, UMaterialInterface* Paint, const FVector& Size, bool bBlocks)
    {
        auto* Mesh = NewObject<UStaticMeshComponent>(this);
        Attach(*Mesh);
        Mesh->SetStaticMesh(Shape);
        Mesh->SetMaterial(0, Paint);
        Mesh->SetRelativeScale3D(Size / 100.0);
        Mesh->SetCollisionProfileName(bBlocks ? TEXT("BlockAllDynamic") : TEXT("NoCollision"));
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCastShadow(false);
        Mesh->RegisterComponent();
        return Mesh;
    };
    const auto Sign = [&](const TCHAR* Message, const FVector& Location, double Yaw, FColor Color)
    {
        auto* Label = NewObject<UTextRenderComponent>(this);
        Attach(*Label);
        Label->SetRelativeLocation(Location);
        Label->SetRelativeRotation(FRotator(0, Yaw, 0));
        Label->SetHorizontalAlignment(EHTA_Center);
        Label->SetText(FText::FromString(Message));
        Label->SetTextRenderColor(Color);
        Label->SetWorldSize(18.f);
        Label->SetCastShadow(false);
        Label->RegisterComponent();
        return Label;
    };
    auto* Walls = Batch(Stone, true);
    auto* Trim = Batch(Brass, false);
    auto* Marks = Batch(Teal, false);
    // Close against the pavilion bay while keeping the repair camera behind the lane.
    constexpr double ShelterRearX = 1000;
    constexpr double SideStartX = 190;
    constexpr double SideCenterX = (SideStartX + ShelterRearX) * 0.5;
    constexpr double SideLength = ShelterRearX - SideStartX;
    for (double Y : {-665., -345.})
    {
        Place(*Walls, FVector(SideCenterX, Y, 156), FVector(SideLength, 28, 312));
        Place(*Trim, FVector(SideCenterX, Y, 313), FVector(SideLength, 35, 5));
        for (double X : {204., 385., 650.})
        {
            Place(*Walls, FVector(X, Y, 166), FVector(32, 42, 332));
        }
    }
    Place(*Walls, FVector(ShelterRearX, LaneY, 156), FVector(24, 348, 312));
    Place(*Walls, FVector(545, LaneY, 312), FVector(250, 322, 18));
    Place(*Walls, FVector(90, -585, 72), FVector(48, 90, 144)); // Pulse cover
    Place(*Walls, FVector(Release.X, Release.Y, 46), FVector(34, 28, 92));
    Place(*Walls, FVector(Repair.X, Repair.Y, 46), FVector(34, 28, 92));
    Place(*Trim, Release + FVector(0, 0, 94), FVector(40, 34, 10));
    Place(*Trim, Repair + FVector(0, 0, 94), FVector(40, 34, 10));
    Place(*Marks, Pad + FVector(0, 0, 5), FVector(95, 105, 2));
    Place(*Marks, Shelter + FVector(0, 0, 5), FVector(112, 105, 2));
    for (double X : {-390., -325., -260., 25., 100., 260., 500.})
    {
        Place(*Marks, FVector(X, X < 0 ? -280 - (X + 390) * 0.8 : LaneY, 5), FVector(28, 10, 2));
    }
    Sign(TEXT("PLAYGROUND  /  SOUTH COURT"), FVector(-390, -248, 164), 90, FColor(164, 246, 222));
    Sign(TEXT("DEFENDER  /  J"), Pad + FVector(0, 67, 104), 180, FColor(164, 246, 222));
    Sign(TEXT("TRAINING RELAY"), FVector(306, LaneY, 188), 180, FColor(255, 201, 151));
    Sign(TEXT("RELEASE  /  E"), Release + FVector(0, 0, 144), 180, FColor(255, 215, 152));
    Sign(TEXT("REPAIR  /  E"), Repair + FVector(0, 0, 144), 180, FColor(164, 246, 222));
    GateSign = Sign(TEXT("SHELTER CLOSED"), GateClosed + FVector(-22, 0, 86), 180, FColor::White);
    Gate = Piece(Cube, Brass, FVector(30, 292, 260), false);
    GateBlocker = Piece(Cube, Brass, FVector(30, 292, 260), true);
    GateBlocker->SetWorldLocation(GateClosed);
    GateBlocker->SetVisibility(false);
    Relay = Piece(Sphere, Coral, FVector(76, 76, 76), false);
    Pulse = Piece(Sphere, Teal, FVector(30, 30, 30), false);
    Impact = Piece(Sphere, Brass, FVector(124, 124, 124), false);
    Impact->SetVisibility(false);
}

void ARiverlightPlayground::Initialize(const FString& MooringSlot, const FString& BeaconSlot)
{
    check(HasAuthority());
    Slots[0] = MooringSlot;
    Slots[1] = BeaconSlot;
    PendingProof = FGuid::NewGuid();
    View.Proof = RiverlightWaterfrontJournal::FindPlaygroundPair(*this, Slots[0], Slots[1]);
    if (View.Proof.IsValid())
    {
        View.bTaviArrived = true;
        View.Crossed = 3;
        SetPhase(EPlaygroundPhase::Restored);
        UE_LOG(LogRiverlightPlayground, Display, TEXT("Riverlight playground event=pair_restored proof=%s"), *View.Proof.ToString());
    }
    const FVector Start = (View.Proof.IsValid() ? Shelter : FVector(142, LaneY, 0)) + FVector(0, 0, 100);
    Resident = GetWorld()->SpawnActor<ARiverlightWaterfrontResident>(Start, FRotator::ZeroRotator);
    if (Resident)
    {
        Resident->SetShelterRole();
    }
}

bool ARiverlightPlayground::IsNearby(const FVector& P) const
{
    return P.X > -520 && P.X < 705 && P.Y > -710 && P.Y < -260 && P.Z < 290;
}

FString ARiverlightPlayground::Hint(int32 Seat, bool bPair) const
{
    if (View.Phase == EPlaygroundPhase::Restored) { return TEXT("Shelter restored   |   Both journals filed"); }
    if (!bPair) { return TEXT("Wait for Mooring and Beacon"); }
    switch (View.Phase)
    {
    case EPlaygroundPhase::Relay:
        return Seat == 0 ? TEXT("Defender   |   Face the moving relay from the teal pad and press J")
            : TEXT("Support   |   Wait for relay contact at the marked release");
    case EPlaygroundPhase::Release:
        return Seat == 0 ? TEXT("Defender   |   Meet Beacon by the shelter gate")
            : TEXT("Support   |   E at the marked release");
    case EPlaygroundPhase::Raising: return TEXT("Gate rising   |   Wait for clearance");
    case EPlaygroundPhase::Escort:
        return View.bTaviArrived && View.Crossed == 3
            ? (Seat == 1 ? TEXT("Support   |   E at repair to file both journals") : TEXT("Defender   |   Beacon can restore the route"))
            : FString::Printf(TEXT("Walk with Tavi through the gate   |   Mooring %s   Beacon %s   Tavi %s"),
                View.Crossed & 1 ? TEXT("in") : TEXT("-"), View.Crossed & 2 ? TEXT("in") : TEXT("-"),
                View.bTaviArrived ? TEXT("in") : TEXT("-"));
    default: return {};
    }
}

void ARiverlightPlayground::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ARiverlightPlayground, View);
    DOREPLIFETIME(ARiverlightPlayground, RelayPosition);
    DOREPLIFETIME(ARiverlightPlayground, PulsePosition);
    DOREPLIFETIME(ARiverlightPlayground, bPulseFlying);
}

void ARiverlightPlayground::ApplyView()
{
    if (!Gate) { return; }
    const double Lift = View.Phase == EPlaygroundPhase::Raising
        ? FMath::Clamp((ServerTime(*GetWorld()) - View.LiftStart) / LiftSeconds, 0., 1.)
        : (View.Phase >= EPlaygroundPhase::Escort ? 1. : 0.);
    Gate->SetWorldLocation(GateClosed + FVector(0, 0, LiftCm * Lift));
    const bool bOpen = View.Phase >= EPlaygroundPhase::Escort;
    GateBlocker->SetCollisionEnabled(bOpen ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
    Relay->SetWorldLocation(RelayPosition + (View.Phase == EPlaygroundPhase::Relay ? FVector::ZeroVector : FVector(0, 0, -71)));
    Relay->SetWorldScale3D(FVector(View.Phase == EPlaygroundPhase::Relay ? .76 : .29));
    Pulse->SetWorldLocation(PulsePosition);
    Pulse->SetVisibility(bPulseFlying);
    Impact->SetVisibility(GetWorld()->GetTimeSeconds() < ImpactUntil);
}

void ARiverlightPlayground::OnRep_View()
{
    if (GateSign)
    {
        GateSign->SetText(FText::FromString(View.Phase == EPlaygroundPhase::Restored ? TEXT("SHELTER RESTORED")
            : View.Phase == EPlaygroundPhase::Escort ? TEXT("SHELTER OPEN")
            : View.Phase == EPlaygroundPhase::Raising ? TEXT("GATE RISING") : TEXT("SHELTER CLOSED")));
    }
    ApplyView();
    if (!HasAuthority())
    {
        UE_LOG(LogRiverlightPlayground, Display, TEXT("Riverlight playground event=replicated phase=%d revision=%d crossed=%u tavi=%d proof=%s"),
            int32(View.Phase), View.Revision, View.Crossed, View.bTaviArrived, *View.Proof.ToString());
    }
}

void ARiverlightPlayground::SetPhase(EPlaygroundPhase Phase)
{
    View.Phase = Phase;
    ++View.Revision;
    OnRep_View();
    ForceNetUpdate();
    UE_LOG(LogRiverlightPlayground, Display, TEXT("Riverlight playground event=phase phase=%d revision=%d"), int32(Phase), View.Revision);
}

void ARiverlightPlayground::UpdatePair(ACharacter* Defender, ACharacter* Support, bool bDeparting)
{
    ACharacter* Current[] = { bDeparting ? nullptr : Defender, bDeparting ? nullptr : Support };
    bool bChanged = false;
    for (int32 Seat = 0; Seat < 2; ++Seat)
    {
        if (Pair[Seat].Get() != Current[Seat] || Pair[Seat].IsStale())
        {
            Pair[Seat] = Current[Seat];
            bGroundedSample[Seat] = bCrossing[Seat] = false;
            if (View.Phase != EPlaygroundPhase::Restored && !bFilingStarted)
            {
                View.Crossed &= ~(1 << Seat);
            }
            bChanged = true;
        }
    }
    if (bChanged)
    {
        FireAt = 0;
        bPulseFlying = false;
        ++View.Revision;
        ForceNetUpdate();
    }
}

FString ARiverlightPlayground::Use(ACharacter& Pawn, int32 Seat, bool bPulse, int32 Revision)
{
    const auto Deny = [&](const TCHAR* Reason)
    {
        UE_LOG(LogRiverlightPlayground, Display, TEXT("Riverlight playground event=denied seat=%d revision=%d reason=%s"), Seat, View.Revision, Reason);
        return FString(Reason);
    };
    if (Seat < 0 || Seat > 1 || Pair[Seat].Get() != &Pawn || !Pair[0].IsValid() || !Pair[1].IsValid()
        || Pair[0] == Pair[1])
    {
        return Deny(TEXT("Both assigned players must be connected"));
    }
    if (Revision != View.Revision) { return Deny(TEXT("Playground changed. Try again")); }
    if (Seat != (bPulse ? 0 : 1)) { return Deny(bPulse ? TEXT("Only Mooring can fire") : TEXT("Only Beacon can operate the shelter")); }
    if (View.Phase == EPlaygroundPhase::Restored) { return TEXT("Both journals already filed"); }
    if (!Resident || !Gate) { return Deny(TEXT("Shelter resources unavailable")); }
    if (bPulse)
    {
        if (View.Phase != EPlaygroundPhase::Relay || !At(Pawn, Pad, 135)) { return Deny(TEXT("Use the Defender pad while the relay is active")); }
        const double Now = GetWorld()->GetTimeSeconds();
        if (Now < ReadyAt || bPulseFlying) { return Deny(TEXT("Pulse recovering")); }
        FireAt = Now + .18;
        ReadyAt = Now + .95;
        return TEXT("Pulse charging   |   Hold your facing");
    }
    if (View.Phase <= EPlaygroundPhase::Release)
    {
        if (!At(Pawn, Release, 124)) { return Deny(TEXT("Stand near the marked release")); }
        if (View.Phase != EPlaygroundPhase::Release) { return Deny(TEXT("Release locked until the relay is hit")); }
        View.LiftStart = ServerTime(*GetWorld());
        SetPhase(EPlaygroundPhase::Raising);
        return TEXT("Release accepted. Stand clear while the gate rises");
    }
    if (View.Phase != EPlaygroundPhase::Escort || !At(Pawn, Repair, 128)
        || !View.bTaviArrived || View.Crossed != 3)
    {
        return Deny(TEXT("Repair needs Tavi and both grounded crossings"));
    }
    return FileProof() ? TEXT("Shelter restored. Both journals filed") : Deny(TEXT("Journal write failed. Press E at repair to retry"));
}

bool ARiverlightPlayground::FileProof()
{
    bFilingStarted = true;
    for (int32 Seat = 0; Seat < 2; ++Seat)
    {
        const bool bWritten = RiverlightWaterfrontJournal::RecordPlaygroundProof(*this, Slots[Seat], PendingProof);
        UE_LOG(LogRiverlightPlayground, Display, TEXT("Riverlight playground event=pair_write seat=%d slot=%s proof=%s ok=%d"),
            Seat, *Slots[Seat], *PendingProof.ToString(), bWritten);
        if (!bWritten) { return false; }
    }
    if (RiverlightWaterfrontJournal::FindPlaygroundPair(*this, Slots[0], Slots[1]) != PendingProof) { return false; }
    View.Proof = PendingProof;
    SetPhase(EPlaygroundPhase::Restored);
    return true;
}

void ARiverlightPlayground::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (HasAuthority() && Gate && Resident)
    {
        const double Now = GetWorld()->GetTimeSeconds();
        if (View.Phase == EPlaygroundPhase::Relay)
        {
            RelayPosition = FVector(324, LaneY + 66 * FMath::Sin(Now * 2.4), 100);
            if (FireAt > 0 && Now >= FireAt)
            {
                FireAt = 0;
                if (ACharacter* Defender = Pair[0].Get(); Defender && Pair[1].IsValid() && At(*Defender, Pad, 135))
                {
                    FlightDirection = Defender->GetActorForwardVector().GetSafeNormal2D();
                    FlightPosition = Defender->GetActorLocation();
                    Remaining = PulseRange;
                    bPulseFlying = true;
                    UE_LOG(LogRiverlightPlayground, Display, TEXT("Riverlight playground event=pulse origin=%s direction=%s"), *FlightPosition.ToString(), *FlightDirection.ToString());
                }
            }
            if (bPulseFlying) { AdvancePulse(DeltaSeconds); }
        }
        if (View.Phase == EPlaygroundPhase::Raising && ServerTime(*GetWorld()) >= View.LiftStart + LiftSeconds)
        {
            SetPhase(EPlaygroundPhase::Escort);
            UE_LOG(LogRiverlightPlayground, Display, TEXT("Riverlight playground event=gate_clear lift_cm=%.0f"), LiftCm);
        }
        if (View.Phase < EPlaygroundPhase::Escort && Now >= NextBlockedLog)
        {
            for (int32 Seat = 0; Seat < 2; ++Seat)
            {
                const ACharacter* Pawn = Pair[Seat].Get();
                if (!Pawn || !Grounded(*Pawn)) { continue; }
                const FVector P = Pawn->GetActorLocation();
                if (P.X < GateX && P.X > GateX - 67 && FMath::Abs(P.Y - LaneY) < 120)
                {
                    UE_LOG(LogRiverlightPlayground, Display, TEXT("Riverlight playground event=closed_threshold seat=%d position=%s collision=%d"),
                        Seat, *P.ToString(), int32(GateBlocker->GetCollisionEnabled()));
                    NextBlockedLog = Now + 1;
                }
            }
        }
        if (View.Phase == EPlaygroundPhase::Escort && Pair[0].IsValid() && Pair[1].IsValid())
        {
            for (int32 Seat = 0; Seat < 2; ++Seat) { TrackCrossing(Seat, *Pair[Seat].Get()); }
            if (!View.bTaviArrived && Grounded(*Resident))
            {
                const FVector Direction = Shelter - Resident->GetActorLocation();
                if (Direction.SizeSquared2D() < FMath::Square(18.0))
                {
                    Resident->GetCharacterMovement()->StopMovementImmediately();
                    View.bTaviArrived = true;
                    ForceNetUpdate();
                    UE_LOG(LogRiverlightPlayground, Display, TEXT("Riverlight playground event=tavi_arrived grounded=1 position=%s"), *Resident->GetActorLocation().ToString());
                }
                else if (FVector::DistSquared2D(Pair[1]->GetActorLocation(), Resident->GetActorLocation()) < FMath::Square(225.0))
                {
                    Resident->AddMovementInput(Direction.GetSafeNormal2D(), FMath::Clamp(Direction.Size2D() / 48.0, .25, 1.), true);
                }
            }
        }
    }
    ApplyView();
}

void ARiverlightPlayground::AdvancePulse(float Seconds)
{
    const double Step = FMath::Min(Remaining, Seconds * PulseSpeed);
    const FVector End = FlightPosition + Step * FlightDirection;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(PlaygroundPulse), false);
    Params.AddIgnoredActor(Pair[0].Get());
    Params.AddIgnoredActor(Pair[1].Get());
    Params.AddIgnoredActor(Resident.Get());
    FHitResult Wall;
    const bool bWall = GetWorld()->SweepSingleByChannel(Wall, FlightPosition, End, FQuat::Identity,
        ECC_Visibility, FCollisionShape::MakeSphere(PulseRadius), Params);
    const FVector Limit = bWall ? Wall.Location : End;
    const FVector ToRelay = FVector(RelayPosition) - FlightPosition;
    const double Forward = FVector::DotProduct(ToRelay, FlightDirection);
    const double RadiusSquared = FMath::Square(38.0 + PulseRadius);
    const double PerpendicularSquared = FMath::Max(0., ToRelay.SizeSquared() - FMath::Square(Forward));
    const double Chord = FMath::Sqrt(FMath::Max(0., RadiusSquared - PerpendicularSquared));
    const double Entry = FMath::Max(0., Forward - Chord);
    const bool bRelay = PerpendicularSquared <= RadiusSquared && Forward + Chord >= 0
        && Entry <= FVector::Dist(FlightPosition, Limit) && (!bWall || Entry < FVector::Dist(FlightPosition, Limit));
    FlightPosition = bRelay ? FlightPosition + FlightDirection * Entry : Limit;
    PulsePosition = FlightPosition;
    Remaining -= Step;
    if (bRelay || bWall || Remaining <= 0)
    {
        bPulseFlying = false;
        if (bRelay || bWall) { PulseImpact(FlightPosition); }
        if (bRelay) { SetPhase(EPlaygroundPhase::Release); }
        UE_LOG(LogRiverlightPlayground, Display, TEXT("Riverlight playground event=%s position=%s blocker=%s"),
            bRelay ? TEXT("relay_hit") : bWall ? TEXT("pulse_blocked") : TEXT("pulse_missed"),
            *FlightPosition.ToString(), *GetNameSafe(Wall.GetActor()));
        ForceNetUpdate();
    }
}

void ARiverlightPlayground::TrackCrossing(int32 Seat, const ACharacter& Pawn)
{
    const FVector P = Pawn.GetActorLocation();
    const bool bInLane = Grounded(Pawn) && FMath::Abs(P.Y - LaneY) < 110 && P.X > GateX - 130 && P.X < 655;
    if (!bInLane) { bCrossing[Seat] = false; }
    if (bInLane && bGroundedSample[Seat] && FVector::DistSquared(P, Previous[Seat]) < FMath::Square(100.0))
    {
        if (Previous[Seat].X < GateX && P.X >= GateX) { bCrossing[Seat] = true; }
        if (bCrossing[Seat] && P.X >= GateX + 90 && !(View.Crossed & (1 << Seat)))
        {
            View.Crossed |= 1 << Seat;
            ForceNetUpdate();
            UE_LOG(LogRiverlightPlayground, Display, TEXT("Riverlight playground event=seat_crossed seat=%d pawn=%s grounded=1 position=%s"),
                Seat, *Pawn.GetName(), *P.ToString());
        }
    }
    Previous[Seat] = P;
    bGroundedSample[Seat] = bInLane;
}

void ARiverlightPlayground::PulseImpact_Implementation(FVector_NetQuantize Position)
{
    if (Impact)
    {
        Impact->SetWorldLocation(Position);
        ImpactUntil = GetWorld()->GetTimeSeconds() + .24;
    }
}
