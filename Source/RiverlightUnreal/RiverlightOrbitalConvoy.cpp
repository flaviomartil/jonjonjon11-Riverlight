#include "RiverlightOrbitalConvoy.h"

#include "Algo/Reverse.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Net/UnrealNetwork.h"
#include "ProceduralMeshComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightOrbitalConvoy, Log, All);

namespace RiverlightOrbitalConvoy
{
constexpr int32 ShuttleCount = 3;
constexpr uint8 FullCrossingMask = (1 << ShuttleCount) - 1;
constexpr double StartOffset = 7600.0;
constexpr double HoldOffset = 1800.0;
constexpr double CorridorOffset = -1200.0;
constexpr double TailClearance = 550.0;
constexpr double StagingSpeed = 800.0;
constexpr double TransitSpeed = 1050.0;
const FVector ShuttleOffsets[ShuttleCount] = { FVector(0, -530, 305), FVector(360, 0, 465), FVector(720, 505, 300) };
const FLinearColor ShuttleTrim[ShuttleCount] = { FLinearColor(0.93f, 0.51f, 0.07f), FLinearColor(0.17f, 0.42f, 0.66f), FLinearColor(0.16f, 0.59f, 0.34f) };

const TCHAR* PhaseName(ERiverlightEscortPhase Phase)
{
    switch (Phase)
    {
        case ERiverlightEscortPhase::Staging: return TEXT("staging");
        case ERiverlightEscortPhase::Holding: return TEXT("holding");
        case ERiverlightEscortPhase::Transit: return TEXT("transit");
        case ERiverlightEscortPhase::Arrived: return TEXT("arrived");
        case ERiverlightEscortPhase::Halted: return TEXT("halted");
        default: return TEXT("idle");
    }
}

FLinearColor SignalColor(ERiverlightEscortPhase Phase)
{
    if (Phase == ERiverlightEscortPhase::Arrived || Phase == ERiverlightEscortPhase::Transit)
    {
        return FLinearColor(0.48f, 0.95f, 0.56f);
    }
    if (Phase == ERiverlightEscortPhase::Halted)
    {
        return FLinearColor(0.93f, 0.095f, 0.047f);
    }
    return FLinearColor(1.0f, 0.64f, 0.095f);
}

struct FShuttleSurface
{
    TArray<FVector> Vertices;
    TArray<FVector> Normals;
    TArray<FVector2D> UVs;
    TArray<int32> Indices;

    void AddFace(TArray<FVector> Polygon, const FVector& Outward)
    {
        FVector Normal = FVector::CrossProduct(Polygon[1] - Polygon[0], Polygon[2] - Polygon[0]).GetSafeNormal();
        if (FVector::DotProduct(Normal, Outward) < 0.0)
        {
            Algo::Reverse(Polygon);
            Normal = -Normal;
        }
        const int32 First = Vertices.Num();
        const FVector Along = (Polygon[1] - Polygon[0]).GetSafeNormal();
        const FVector Across = FVector::CrossProduct(Normal, Along);
        for (const FVector& P : Polygon)
        {
            Vertices.Add(P);
            Normals.Add(Normal);
            UVs.Emplace(FVector::DotProduct(P, Along) * 0.01, FVector::DotProduct(P, Across) * 0.01);
        }
        for (int32 Index = 2; Index < Polygon.Num(); ++Index)
        {
            Indices.Append({First, First + Index - 1, First + Index});
        }
    }

    void Apply(UProceduralMeshComponent& Mesh, int32 Section) const
    {
        Mesh.CreateMeshSection_LinearColor(Section, Vertices, Indices, Normals, UVs,
            TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
    }
};

void BuildCourierHull(FShuttleSurface& Top, FShuttleSurface& Keel)
{
    // Each ring stores X, half width, and half height in centimeters.
    const FVector Rings[] = { FVector(-170, 55, 28), FVector(-112, 87, 40), FVector(40, 87, 42),
        FVector(127, 58, 35), FVector(178, 24, 13) };
    constexpr int32 Sides = 8;
    constexpr double Step = UE_DOUBLE_TWO_PI / Sides;
    const auto Vertex = [](const FVector& Ring, double Angle)
    {
        return FVector(Ring.X, Ring.Y * FMath::Cos(Angle), Ring.Z * FMath::Sin(Angle));
    };
    TArray<FVector> Nose;
    TArray<FVector> Aft;
    for (int32 Side = 0; Side < Sides; ++Side)
    {
        const double First = Side * Step;
        const double Next = First + Step;
        const double Middle = (First + Next) * 0.5;
        const FVector Outward(0, FMath::Cos(Middle), FMath::Sin(Middle));
        FShuttleSurface& Surface = Outward.Z < -0.20 ? Keel : Top;
        for (int32 Ring = 1; Ring < UE_ARRAY_COUNT(Rings); ++Ring)
        {
            const FVector& A = Rings[Ring - 1];
            const FVector& B = Rings[Ring];
            Surface.AddFace({Vertex(A, First), Vertex(B, First), Vertex(B, Next), Vertex(A, Next)}, Outward);
        }
        Aft.Add(Vertex(Rings[0], First));
        Nose.Add(Vertex(Rings[UE_ARRAY_COUNT(Rings) - 1], First));
    }
    Keel.AddFace(MoveTemp(Aft), -FVector::ForwardVector);
    Top.AddFace(MoveTemp(Nose), FVector::ForwardVector);
}
}

using namespace RiverlightOrbitalConvoy;

ARiverlightOrbitalConvoy::ARiverlightOrbitalConvoy()
{
    bReplicates = true;
    bAlwaysRelevant = true;
    SetNetUpdateFrequency(22.f);
    SetMinNetUpdateFrequency(8.f);
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickGroup = TG_PostPhysics;

    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("CivilianConvoy"));
    const FName Names[] = { FName(TEXT("CourierLead")), FName(TEXT("CourierCenter")), FName(TEXT("CourierTrail")) };
    for (const FName Name : Names)
    {
        auto* Shuttle = CreateDefaultSubobject<USceneComponent>(Name);
        Shuttle->SetupAttachment(RootComponent);
        ShuttleRoots.Add(Shuttle);
    }
}

void ARiverlightOrbitalConvoy::BeginPlay()
{
    Super::BeginPlay();
    if (GetNetMode() != NM_DedicatedServer && FApp::CanEverRender())
    {
        for (int32 Index = 0; Index < ShuttleCount; ++Index)
        {
            BuildShuttleVisual(Index);
        }
        UpdatePresentation();
    }
}

void ARiverlightOrbitalConvoy::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ThisClass, Frame);
}

void ARiverlightOrbitalConvoy::BeginEscort(const FVector& InterceptorBerth)
{
    if (!HasAuthority() || IsEscortActive() || InterceptorBerth.ContainsNaN())
    {
        return;
    }
    Frame = FRiverlightOrbitalConvoySnapshot();
    Frame.Berth = InterceptorBerth;
    Frame.Phase = ERiverlightEscortPhase::Staging;
    LeadOffset = StartOffset;
    Frame.LeadOffsetCm = static_cast<float>(LeadOffset);
    NextSample = 0.50;
    SetActorTickEnabled(true);
    LogEscort(TEXT("escort_begin"), TEXT("participants=3"));
    UpdatePresentation();
    ForceNetUpdate();
}

void ARiverlightOrbitalConvoy::StopEscort()
{
    if (!HasAuthority() || !IsEscortActive())
    {
        return;
    }
    LogEscort(TEXT("escort_stop"));
    Frame.Phase = ERiverlightEscortPhase::Idle;
    Frame.bPaused = false;
    SetActorTickEnabled(false);
    UpdatePresentation();
    ForceNetUpdate();
}

void ARiverlightOrbitalConvoy::SetEscortPaused(bool bPaused)
{
    if (!HasAuthority() || !IsEscortActive() || Frame.bPaused == bPaused)
    {
        return;
    }
    Frame.bPaused = bPaused;
    LogEscort(bPaused ? TEXT("escort_pause") : TEXT("escort_resume"));
    ForceNetUpdate();
}

void ARiverlightOrbitalConvoy::SetCorridorState(bool bAllThreatsClear, bool bAnyBreach)
{
    if (!HasAuthority() || !IsEscortActive() || HasArrived() || WasHalted())
    {
        return;
    }
    if (bAnyBreach)
    {
        Frame.Phase = ERiverlightEscortPhase::Halted;
        LogEscort(TEXT("escort_halted"), TEXT("all_threats_clear=0 any_breach=1"));
        SetActorTickEnabled(false);
    }
    else if (bAllThreatsClear && Frame.Phase != ERiverlightEscortPhase::Transit)
    {
        Frame.Phase = ERiverlightEscortPhase::Transit;
        LogEscort(TEXT("corridor_release"), TEXT("all_threats_clear=1 any_breach=0"));
    }
    else
    {
        return;
    }
    UpdatePresentation();
    ForceNetUpdate();
}

int32 ARiverlightOrbitalConvoy::GetEscortedCount() const
{
    return int32((Frame.CrossedMask & 1) != 0) + int32((Frame.CrossedMask & 2) != 0) + int32((Frame.CrossedMask & 4) != 0);
}

FString ARiverlightOrbitalConvoy::GetEscortStatus() const
{
    if (Frame.bPaused)
    {
        return TEXT("Civilian convoy paused");
    }
    switch (Frame.Phase)
    {
        case ERiverlightEscortPhase::Staging: return TEXT("3 civilian shuttles approaching the holding point");
        case ERiverlightEscortPhase::Holding: return TEXT("3 shuttles holding for corridor clearance");
        case ERiverlightEscortPhase::Transit:
            return FString::Printf(TEXT("Convoy crossing   |   %d / 3 through"), GetEscortedCount());
        case ERiverlightEscortPhase::Arrived: return TEXT("3 / 3 civilian shuttles safely through");
        case ERiverlightEscortPhase::Halted: return TEXT("Civilian convoy stopped outside the corridor");
        default: return TEXT("Civilian convoy standing by");
    }
}

FVector ARiverlightOrbitalConvoy::PositionAt(int32 ShuttleIndex, double LeadOffsetCm) const
{
    return FVector(Frame.Berth) + FVector(LeadOffsetCm, 0, 0) + ShuttleOffsets[ShuttleIndex];
}

FVector ARiverlightOrbitalConvoy::GetLeadPosition() const
{
    return GetShuttlePosition(0);
}

FVector ARiverlightOrbitalConvoy::GetShuttlePosition(int32 ShuttleIndex) const
{
    if (ShuttleIndex < 0 || ShuttleIndex >= ShuttleCount)
    {
        return FVector(Frame.Berth);
    }
    const double ReplicaStep = !HasAuthority() && !Frame.bPaused ? FMath::Clamp(ReplicaAge, 0.0, 0.05) : 0.0;
    const double PredictedOffset = LeadOffset - ReplicaStep * GetTravelSpeedCm();
    const double Offset = Frame.Phase == ERiverlightEscortPhase::Staging ? FMath::Max(HoldOffset, PredictedOffset) : PredictedOffset;
    return PositionAt(ShuttleIndex, Offset);
}

double ARiverlightOrbitalConvoy::GetTravelSpeedCm() const
{
    if (Frame.Phase == ERiverlightEscortPhase::Staging)
    {
        return StagingSpeed;
    }
    return Frame.Phase == ERiverlightEscortPhase::Transit ? TransitSpeed : 0.0;
}

void ARiverlightOrbitalConvoy::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!Frame.bPaused && IsEscortActive())
    {
        if (HasAuthority() && !HasArrived() && !WasHalted())
        {
            AdvanceEscort(DeltaSeconds);
        }
        else if (!HasAuthority())
        {
            ReplicaAge += DeltaSeconds;
        }
    }
    UpdatePresentation();
}

void ARiverlightOrbitalConvoy::AdvanceEscort(double Seconds)
{
    const double PreviousTime = Frame.SimSeconds;
    const double PreviousOffset = LeadOffset;
    const double Speed = GetTravelSpeedCm();
    Frame.SimSeconds += Seconds;
    LeadOffset -= Speed * Seconds;
    if (Frame.Phase == ERiverlightEscortPhase::Staging && LeadOffset <= HoldOffset)
    {
        LeadOffset = HoldOffset;
        Frame.LeadOffsetCm = static_cast<float>(LeadOffset);
        Frame.Phase = ERiverlightEscortPhase::Holding;
        LogEscort(TEXT("escort_hold"), TEXT("all_threats_clear=0 any_breach=0"), PreviousTime + (PreviousOffset - HoldOffset) / Speed);
        ForceNetUpdate();
    }
    else if (Frame.Phase == ERiverlightEscortPhase::Transit)
    {
        for (int32 Index = 0; Index < ShuttleCount; ++Index)
        {
            const uint8 Bit = 1 << Index;
            const double CrossLeadOffset = CorridorOffset - ShuttleOffsets[Index].X;
            if ((Frame.CrossedMask & Bit) == 0 && LeadOffset <= CrossLeadOffset)
            {
                Frame.CrossedMask |= Bit;
                const FVector Crossing = PositionAt(Index, CrossLeadOffset);
                const double CrossingTime = PreviousTime + FMath::Max(0.0, (PreviousOffset - CrossLeadOffset) / Speed);
                LogEscort(TEXT("shuttle_crossed"), FString::Printf(TEXT("shuttle=%d x_cm=%.3f y_cm=%.3f z_cm=%.3f"),
                    Index + 1, Crossing.X, Crossing.Y, Crossing.Z), CrossingTime);
                ForceNetUpdate();
            }
        }
        const double FinishOffset = CorridorOffset - ShuttleOffsets[ShuttleCount - 1].X - TailClearance;
        if (Frame.CrossedMask == FullCrossingMask && LeadOffset <= FinishOffset)
        {
            LeadOffset = FinishOffset;
            Frame.SimSeconds = PreviousTime + (PreviousOffset - FinishOffset) / Speed;
            Frame.Phase = ERiverlightEscortPhase::Arrived;
            Frame.LeadOffsetCm = static_cast<float>(LeadOffset);
            LogEscort(TEXT("escort_complete"), TEXT("all_threats_clear=1 any_breach=0"));
            ForceNetUpdate();
            SetActorTickEnabled(false);
        }
    }
    Frame.LeadOffsetCm = static_cast<float>(LeadOffset);
    if (Frame.SimSeconds >= NextSample)
    {
        NextSample = Frame.SimSeconds + 0.50;
        LogEscort(TEXT("convoy_sample"));
    }
}

void ARiverlightOrbitalConvoy::OnRep_ConvoyFrame()
{
    const bool bPhaseChanged = SignalPhase != Frame.Phase;
    const bool bPauseChanged = bReplicaWasPaused != Frame.bPaused;
    bReplicaWasPaused = Frame.bPaused;
    ReplicaAge = 0.0;
    LeadOffset = Frame.LeadOffsetCm;
    SetActorTickEnabled(IsEscortActive() && !HasArrived() && !WasHalted());
    UpdatePresentation();
    if (bPhaseChanged || bPauseChanged || (IsEscortActive() && Frame.SimSeconds >= NextReplicaSample))
    {
        NextReplicaSample = Frame.SimSeconds + 0.50;
        LogEscort(TEXT("replica"));
    }
}

void ARiverlightOrbitalConvoy::BuildShuttleVisual(int32 ShuttleIndex)
{
    auto* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    if (!Base || !Cube || !Sphere)
    {
        return;
    }

    const auto Paint = [this, Base](const FLinearColor& Color)
    {
        auto* Tint = UMaterialInstanceDynamic::Create(Base, this);
        Tint->SetVectorParameterValue(TEXT("Color"), Color);
        return Tint;
    };
    auto* Root = ShuttleRoots[ShuttleIndex].Get();
    auto* Trim = Paint(ShuttleTrim[ShuttleIndex]);
    auto* Ivory = Paint(FLinearColor(0.82f, 0.79f, 0.665f));
    auto* Slate = Paint(FLinearColor(0.053f, 0.091f, 0.14f));
    auto* Cockpit = Paint(FLinearColor(0.12f, 0.33f, 0.50f));
    auto* Signal = Paint(SignalColor(Frame.Phase));
    SignalTints.Add(Signal);

    auto* Hull = NewObject<UProceduralMeshComponent>(this);
    AddInstanceComponent(Hull);
    Hull->SetupAttachment(Root);
    Hull->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Hull->SetCastShadow(false);
    FShuttleSurface Top;
    FShuttleSurface Keel;
    BuildCourierHull(Top, Keel);
    Top.Apply(*Hull, 0);
    Keel.Apply(*Hull, 1);
    Hull->SetMaterial(0, Ivory);
    Hull->SetMaterial(1, Slate);
    Hull->RegisterComponent();

    const auto AddPart = [this, Root](UStaticMesh* Mesh, UMaterialInterface* Material, const FVector& Offset,
        const FVector& Scale, const FRotator& Rotation = FRotator::ZeroRotator)
    {
        auto* Part = NewObject<UStaticMeshComponent>(this);
        AddInstanceComponent(Part);
        Part->SetupAttachment(Root);
        Part->SetRelativeLocationAndRotation(Offset, Rotation);
        Part->SetRelativeScale3D(Scale);
        Part->SetStaticMesh(Mesh);
        Part->SetMaterial(0, Material);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCastShadow(false);
        Part->RegisterComponent();
    };

    AddPart(Sphere, Cockpit, FVector(89, 0, 31), FVector(1.20, 0.83, 0.52));
    AddPart(Cube, Trim, FVector(17, 0, 41), FVector(0.17, 1.12, 0.05));
    AddPart(Sphere, Signal, FVector(-38, 0, 55), FVector(0.46, 0.46, 0.27));
    for (const double Side : {-1.0, 1.0})
    {
        AddPart(Cube, Ivory, FVector(-35, Side * 104.0, -12), FVector(1.48, 0.88, 0.12), FRotator(0, -Side * 12.0, 0));
        AddPart(Cube, Trim, FVector(-52, Side * 141.0, -3), FVector(0.97, 0.20, 0.10), FRotator(0, -Side * 12.0, 0));
        AddPart(Sphere, Slate, FVector(-109, Side * 87.0, -17), FVector(1.30, 0.49, 0.48));
        AddPart(Sphere, Signal, FVector(-164, Side * 87.0, -17), FVector(0.25, 0.42, 0.41));
    }
}

void ARiverlightOrbitalConvoy::UpdatePresentation()
{
    const bool bVisible = IsEscortActive();
    for (int32 Index = 0; Index < ShuttleRoots.Num(); ++Index)
    {
        auto* Shuttle = ShuttleRoots[Index].Get();
        Shuttle->SetHiddenInGame(!bVisible, true);
        if (bVisible)
        {
            Shuttle->SetWorldLocationAndRotation(GetShuttlePosition(Index), FRotator(0, 180.0, 0));
        }
    }
    if (SignalPhase != Frame.Phase)
    {
        const FLinearColor Signal = SignalColor(Frame.Phase);
        for (UMaterialInstanceDynamic* Tint : SignalTints)
        {
            Tint->SetVectorParameterValue(TEXT("Color"), Signal);
        }
        SignalPhase = Frame.Phase;
    }
}

void ARiverlightOrbitalConvoy::LogEscort(const TCHAR* Event, const FString& Detail, double EventSeconds) const
{
    const FVector Lead = PositionAt(0, LeadOffset);
    const FVector Center = PositionAt(1, LeadOffset);
    const FVector Trail = PositionAt(2, LeadOffset);
    UE_LOG(LogRiverlightOrbitalConvoy, Display,
        TEXT("Riverlight convoy event=%s phase=%s sim_s=%.6f paused=%d escorted=%d corridor_x_cm=%.3f lead_x_cm=%.3f lead_y_cm=%.3f lead_z_cm=%.3f shuttle_1_x_cm=%.3f shuttle_1_y_cm=%.3f shuttle_1_z_cm=%.3f shuttle_2_x_cm=%.3f shuttle_2_y_cm=%.3f shuttle_2_z_cm=%.3f shuttle_3_x_cm=%.3f shuttle_3_y_cm=%.3f shuttle_3_z_cm=%.3f%s%s"),
        Event, PhaseName(Frame.Phase), EventSeconds >= 0 ? EventSeconds : Frame.SimSeconds, Frame.bPaused,
        GetEscortedCount(), Frame.Berth.X + CorridorOffset, Lead.X, Lead.Y, Lead.Z, Lead.X, Lead.Y, Lead.Z,
        Center.X, Center.Y, Center.Z, Trail.X, Trail.Y, Trail.Z, Detail.IsEmpty() ? TEXT("") : TEXT(" "), *Detail);
}
