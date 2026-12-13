#include "RiverlightWaveBench.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "Serialization/Archive.h"
#include "UObject/UObjectGlobals.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightWaveBench, Log, All);

namespace
{
    constexpr double GravityMps2 = 9.81;
    constexpr double ModelDepthsM[] = {0.20, 0.80};
    constexpr double LaunchY = -263.0;
    constexpr double AbsorberY = 220.0;
    constexpr double GaugeY[] = {-205.0, 195.0};
    constexpr double GaugeSpacingM = (GaugeY[1] - GaugeY[0]) / 100.0;
    constexpr double ChannelBedZ = 37.0;
    constexpr double ControlReachCm = 215.0;
    const FVector ControlPoint(270.0, 0.0, 0.0);

    struct FWaveFoamMark
    {
        FVector Offset;
        FVector Size;
        const TCHAR* Color;
    };

    const FWaveFoamMark CrestMarks[] = {
        {FVector(0, 0, 3), FVector(172, 30, 18), TEXT("49CFCB")},
        {FVector(0, 1, 10), FVector(157, 10, 8), TEXT("C6F2DD")},
        {FVector(-59, -12, 7), FVector(41, 16, 10), TEXT("EFF4D8")},
        {FVector(-14, -14, 8), FVector(38, 15, 9), TEXT("E0F5D8")},
        {FVector(44, -15, 8), FVector(48, 14, 10), TEXT("E9F5E2")},
        {FVector(68, -32, 3), FVector(30, 14, 6), TEXT("83DCCE")},
        {FVector(-35, -30, 3), FVector(51, 11, 6), TEXT("8FE8CF")},
        {FVector(19, -49, 3), FVector(45, 14, 6), TEXT("63CDBE")},
        {FVector(-67, -53, 2), FVector(21, 10, 4), TEXT("A9EBDC")},
    };

    FLinearColor FlumeColor(const TCHAR* Hex)
    {
        return FLinearColor::FromSRGBColor(FColor::FromHex(Hex));
    }
}

bool FRiverlightWaveSnapshot::NetSerialize(FArchive& Archive, UPackageMap* /*Map*/, bool& bOutSuccess)
{
    Archive << StartedAt << ShallowSeconds << DeepSeconds << RunNumber << DepthIndex << ReachedGauges << bPulseMoving;
    bOutSuccess = !Archive.IsError();
    return true;
}

ARiverlightWaveBench::ARiverlightWaveBench()
{
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("FlumeRoot"));
    RootComponent->SetMobility(EComponentMobility::Static);
    bReplicates = true;
    bAlwaysRelevant = true;
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
}

void ARiverlightWaveBench::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ARiverlightWaveBench, Snapshot);
}

UStaticMeshComponent* ARiverlightWaveBench::AddShape(UStaticMesh* Mesh, UMaterialInterface* Material,
    const FVector& Position, const FVector& Dimensions, const TCHAR* Color, bool bMovable, bool bCollision)
{
    UStaticMeshComponent* Shape = NewObject<UStaticMeshComponent>(this);
    AddInstanceComponent(Shape);
    Shape->SetupAttachment(RootComponent);
    Shape->SetMobility(bMovable ? EComponentMobility::Movable : EComponentMobility::Static);
    Shape->SetStaticMesh(Mesh);
    Shape->SetRelativeLocation(Position);
    Shape->SetRelativeScale3D(Dimensions / 100.0);
    Shape->SetGenerateOverlapEvents(false);
    Shape->SetCollisionProfileName(bCollision ? TEXT("BlockAll") : TEXT("NoCollision"));
    Shape->CanCharacterStepUpOn = ECB_No;
    Shape->SetCastShadow(!bMovable);
    UMaterialInstanceDynamic* Tint = UMaterialInstanceDynamic::Create(Material, Shape);
    Tint->SetVectorParameterValue(TEXT("Color"), FlumeColor(Color));
    Tint->SetScalarParameterValue(TEXT("Roughness"), bMovable ? 0.32f : 0.83f);
    Shape->SetMaterial(0, Tint);
    Shape->RegisterComponent();
    return Shape;
}

UTextRenderComponent* ARiverlightWaveBench::AddLabel(const FVector& Position, const FText& Text, float WorldSize, const FColor& Color)
{
    UTextRenderComponent* Label = NewObject<UTextRenderComponent>(this);
    AddInstanceComponent(Label);
    Label->SetupAttachment(RootComponent);
    Label->SetRelativeLocation(Position);
    Label->SetHorizontalAlignment(EHTA_Center);
    Label->SetVerticalAlignment(EVRTA_TextCenter);
    Label->SetWorldSize(WorldSize);
    Label->SetTextRenderColor(Color);
    Label->SetText(Text);
    Label->SetCastShadow(false);
    Label->RegisterComponent();
    return Label;
}

void ARiverlightWaveBench::BeginPlay()
{
    Super::BeginPlay();

    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Cube || !Sphere || !Material)
    {
        UE_LOG(LogRiverlightWaveBench, Error, TEXT("Riverlight waterfront event=wave_bench_unavailable reason=assets"));
        return;
    }

    const auto Box = [this, Cube, Material](const FVector& Position, const FVector& Size, const TCHAR* Color, bool bCollision = false)
    {
        return AddShape(Cube, Material, Position, Size, Color, false, bCollision);
    };
    Box(FVector(0, 0, 24), FVector(224, 642, 26), TEXT("554842"), true);
    Box(FVector(0, 0, 37), FVector(192, 616, 4), TEXT("1C4A51"));
    Box(FVector(-107, 0, 86), FVector(14, 642, 103), TEXT("806554"), true);
    Box(FVector(107, 0, 42), FVector(13, 642, 17), TEXT("82644D"));
    for (const double Side : {-1.0, 1.0})
    {
        Box(FVector(0, Side * 309, 85), FVector(221, 22, 101), TEXT("815F48"), true);
        Box(FVector(0, Side * 315, 137), FVector(226, 26, 8), TEXT("C09D72"));
        for (const double Across : {-91.0, 91.0})
        {
            Box(FVector(Across, Side * 252, 13), FVector(16, 23, 26), TEXT("4D514B"));
        }
    }
    Box(FVector(-106, 0, 137), FVector(18, 614, 8), TEXT("C49E72"));
    Box(FVector(107, 0, 132), FVector(9, 620, 5), TEXT("BE9A6B"));
    for (const double Y : {-276.0, -160.0, 0.0, 158.0, 276.0})
    {
        Box(FVector(108, Y, 88), FVector(9, 9, 90), TEXT("B48F59"));
    }

    WaterColumn = AddShape(Cube, Material, FVector::ZeroVector, FVector(189, 613, 20), TEXT("227577"), true);
    WaterSurface = AddShape(Cube, Material, FVector::ZeroVector, FVector(189, 613, 2), TEXT("408F8D"), true);

    Box(FVector(-113, -268, 151), FVector(16, 56, 34), TEXT("496157"));
    Box(FVector(-101, -268, 151), FVector(11, 40, 15), TEXT("B7C3A6"));
    for (const double Y : {227.0, 240.0, 253.0, 266.0, 279.0})
    {
        Box(FVector(0, Y, 49), FVector(178, 3, 8), TEXT("284E55"));
    }

    Box(FVector(-111, 0, 187), FVector(15, 266, 77), TEXT("284347"));
    Box(FVector(-102, 0, 151), FVector(2, 253, 4), TEXT("A78B5F"));
    AddLabel(FVector(-100, 0, 201), NSLOCTEXT("RiverlightWaterfront", "WaveFlumeTitle", "Wave flume"),
        27.0f, FColor(248, 224, 179));
    DepthLabel = AddLabel(FVector(-100, 0, 169), FText::GetEmpty(), 22.0f, FColor(160, 234, 223));

    for (int32 Index = 0; Index < UE_ARRAY_COUNT(GaugeY); ++Index)
    {
        const double Y = GaugeY[Index];
        Box(FVector(-97, Y, 112), FVector(8, 12, 103), TEXT("BEB298"));
        Box(FVector(-100, Y, 175), FVector(15, 91, 42), TEXT("434E48"));
        const FText Name = Index == 0 ? NSLOCTEXT("RiverlightWaterfront", "FlumeGaugeA", "A  0 m")
            : NSLOCTEXT("RiverlightWaterfront", "FlumeGaugeB", "B  4 m");
        AddLabel(FVector(-90, Y, 178), Name, 22.0f, FColor(250, 230, 194));
        UStaticMeshComponent* Lamp = AddShape(Sphere, Material, FVector(-84, Y, 145), FVector(15, 16, 16), TEXT("74553C"), true);
        GaugeLamps.Add(CastChecked<UMaterialInstanceDynamic>(Lamp->GetMaterial(0)));
    }
    for (int32 Meter = 0; Meter <= 4; ++Meter)
    {
        const double Y = GaugeY[0] + Meter * 100.0;
        Box(FVector(108, Y, 135.5), FVector(11, 5, 2.5), TEXT("F1D8A4"));
    }

    for (const FWaveFoamMark& Mark : CrestMarks)
    {
        UStaticMeshComponent* Shape = AddShape(Sphere, Material, FVector::ZeroVector, Mark.Size, Mark.Color, true);
        Shape->SetVisibility(false);
        Foam.Add(Shape);
    }

    if (HasAuthority())
    {
        RefreshDepth();
    }
    else
    {
        OnRep_Snapshot();
    }
    UE_LOG(LogRiverlightWaveBench, Display,
        TEXT("Riverlight waterfront event=wave_bench_ready distance_m=%.3f gauge_a_y_cm=%.1f gauge_b_y_cm=%.1f reach_cm=%.1f gravity_m_s2=%.2f"),
        GaugeSpacingM, GaugeY[0], GaugeY[1], ControlReachCm, GravityMps2);
}

bool ARiverlightWaveBench::IsAtBench(const ACharacter& Visitor) const
{
    const UCharacterMovementComponent* Movement = Visitor.GetCharacterMovement();
    const FVector Center = GetActorTransform().TransformPosition(ControlPoint);
    return WaterSurface && Movement && Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor()
        && FMath::Abs(Movement->CurrentFloor.HitResult.ImpactPoint.Z - Center.Z) <= 16.0
        && FVector::DistSquared2D(Center, Visitor.GetActorLocation()) <= FMath::Square(ControlReachCm);
}

void ARiverlightWaveBench::RestoreIdleSnapshot(const FRiverlightWaveSnapshot& Saved)
{
    if (!HasAuthority() || Saved.bPulseMoving || Saved.DepthIndex > 1)
    {
        return;
    }
    Snapshot = Saved;
    Snapshot.StartedAt = 0.0;
    Snapshot.ReachedGauges = 0;
    if (WaterSurface)
    {
        RefreshDepth();
    }
    ForceNetUpdate();
}

double ARiverlightWaveBench::GetDepthM() const
{
    return ModelDepthsM[Snapshot.DepthIndex];
}

double ARiverlightWaveBench::GetSpeedMps() const
{
    // Long gravity waves on still water in the shallow-water limit.
    return FMath::Sqrt(GravityMps2 * GetDepthM());
}

double ARiverlightWaveBench::GetWaveClock() const
{
    const AGameStateBase* State = GetWorld()->GetGameState();
    return State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

void ARiverlightWaveBench::RefreshDepth()
{
    const double DepthCm = GetDepthM() * 100.0;
    const double ColumnHeight = DepthCm - 2.0;
    WaterColumn->SetRelativeLocation(FVector(0, 0, ChannelBedZ + ColumnHeight * 0.5));
    WaterColumn->SetRelativeScale3D(FVector(1.89, 6.13, ColumnHeight / 100.0));
    WaterSurface->SetRelativeLocation(FVector(0, 0, ChannelBedZ + DepthCm - 1.0));
    DepthLabel->SetText(FText::FromString(FString::Printf(TEXT("Depth %.2f m"), GetDepthM())));
    UpdateGaugeLamps();
}

void ARiverlightWaveBench::UpdateGaugeLamps()
{
    const uint8 Reached = (GaugeSeconds[0] >= 0.0 ? 1 : 0) | (GaugeSeconds[1] >= 0.0 ? 2 : 0);
    if (Reached == LitGauges)
    {
        return;
    }
    LitGauges = Reached;
    for (int32 Index = 0; Index < GaugeLamps.Num(); ++Index)
    {
        const TCHAR* Color = GaugeSeconds[Index] < 0.0 ? TEXT("74553C") : Index == 0 ? TEXT("FFDC9C") : TEXT("B5F8D4");
        GaugeLamps[Index]->SetVectorParameterValue(TEXT("Color"), FlumeColor(Color));
    }
}

FString ARiverlightWaveBench::ToggleDepth(ACharacter& Visitor)
{
    if (!HasAuthority())
    {
        return TEXT("The host controls the flume.");
    }
    const bool bAtBench = IsAtBench(Visitor);
    if (!bAtBench || Snapshot.bPulseMoving)
    {
        UE_LOG(LogRiverlightWaveBench, Display, TEXT("Riverlight waterfront event=wave_rejected action=depth reason=%s"),
            bAtBench ? TEXT("pulse_active") : TEXT("range_or_floor"));
        return bAtBench ? TEXT("Wait for the current crest to reach the end.") : TEXT("Stand on the apron beside the flume.");
    }

    Snapshot.DepthIndex = 1 - Snapshot.DepthIndex;
    Snapshot.ReachedGauges = 0;
    GaugeSeconds[0] = GaugeSeconds[1] = -1.0;
    RefreshDepth();
    ForceNetUpdate();
    const FVector Position = Visitor.GetActorLocation();
    UE_LOG(LogRiverlightWaveBench, Display,
        TEXT("Riverlight waterfront event=wave_depth depth_m=%.3f speed_m_s=%.6f player_x_cm=%.2f player_y_cm=%.2f player_z_cm=%.2f grounded=1"),
        GetDepthM(), GetSpeedMps(), Position.X, Position.Y, Position.Z);
    return FString::Printf(TEXT("Depth set to %.2f m. Send another pulse with E."), GetDepthM());
}

FString ARiverlightWaveBench::LaunchPulse(ACharacter& Visitor)
{
    if (!HasAuthority())
    {
        return TEXT("The host controls the flume.");
    }
    const bool bAtBench = IsAtBench(Visitor);
    if (!bAtBench || Snapshot.bPulseMoving)
    {
        UE_LOG(LogRiverlightWaveBench, Display, TEXT("Riverlight waterfront event=wave_rejected action=launch reason=%s"),
            bAtBench ? TEXT("pulse_active") : TEXT("range_or_floor"));
        return bAtBench ? TEXT("The current crest is still moving.") : TEXT("Stand on the apron beside the flume.");
    }

    GaugeSeconds[0] = GaugeSeconds[1] = -1.0;
    PulseElapsed = 0.0;
    Snapshot.ReachedGauges = 0;
    Snapshot.StartedAt = GetWaveClock();
    ++Snapshot.RunNumber;
    Snapshot.bPulseMoving = true;
    UpdateGaugeLamps();
    UpdateCrest(LaunchY);
    SetActorTickEnabled(true);
    ForceNetUpdate();
    const FVector Position = Visitor.GetActorLocation();
    UE_LOG(LogRiverlightWaveBench, Display,
        TEXT("Riverlight waterfront event=wave_launch run=%d depth_m=%.3f speed_m_s=%.6f crest_y_cm=%.1f player_x_cm=%.2f player_y_cm=%.2f player_z_cm=%.2f grounded=1"),
        Snapshot.RunNumber, GetDepthM(), GetSpeedMps(), LaunchY, Position.X, Position.Y, Position.Z);
    return TEXT("Pulse launched. Watch the two gauges mark its passage.");
}

void ARiverlightWaveBench::UpdateCrest(double CenterY)
{
    const double SurfaceZ = WaterSurface->GetRelativeLocation().Z + 1.0;
    for (int32 Index = 0; Index < Foam.Num(); ++Index)
    {
        const FWaveFoamMark& Mark = CrestMarks[Index];
        const double Y = CenterY + Mark.Offset.Y;
        Foam[Index]->SetVisibility(Y >= LaunchY);
        Foam[Index]->SetRelativeLocation(FVector(Mark.Offset.X, Y, SurfaceZ + Mark.Offset.Z));
    }
}

void ARiverlightWaveBench::HideCrest()
{
    for (UStaticMeshComponent* Shape : Foam)
    {
        Shape->SetVisibility(false);
    }
}

void ARiverlightWaveBench::MeasureCrossing(int32 GaugeIndex, double PreviousY, double NextY,
    double PreviousSeconds, double NextSeconds)
{
    const double SensorY = GaugeY[GaugeIndex];
    if (GaugeSeconds[GaugeIndex] >= 0.0 || PreviousY >= SensorY || NextY < SensorY)
    {
        return;
    }

    const double Fraction = (SensorY - PreviousY) / (NextY - PreviousY);
    GaugeSeconds[GaugeIndex] = FMath::Lerp(PreviousSeconds, NextSeconds, Fraction);
    Snapshot.ReachedGauges |= 1 << GaugeIndex;
    UpdateGaugeLamps();
    const FVector World = GetActorTransform().TransformPosition(FVector(0.0, SensorY, ChannelBedZ + GetDepthM() * 100.0));
    UE_LOG(LogRiverlightWaveBench, Display,
        TEXT("Riverlight waterfront event=wave_gauge run=%d depth_m=%.3f gauge=%s crest_y_cm=%.1f elapsed_s=%.6f world_x_cm=%.2f world_y_cm=%.2f world_z_cm=%.2f interpolated=1"),
        Snapshot.RunNumber, GetDepthM(), GaugeIndex == 0 ? TEXT("A") : TEXT("B"), SensorY, GaugeSeconds[GaugeIndex], World.X, World.Y, World.Z);

    if (GaugeIndex == 1 && GaugeSeconds[0] >= 0.0)
    {
        const double MeasuredSeconds = GaugeSeconds[1] - GaugeSeconds[0];
        (Snapshot.DepthIndex == 0 ? Snapshot.ShallowSeconds : Snapshot.DeepSeconds) = MeasuredSeconds;
        LastMeasuredRun = Snapshot.RunNumber;
        UE_LOG(LogRiverlightWaveBench, Display,
            TEXT("Riverlight waterfront event=wave_measured run=%d depth_m=%.3f travel_m=%.3f travel_s=%.6f measured_m_s=%.6f both=%d"),
            Snapshot.RunNumber, GetDepthM(), GaugeSpacingM, MeasuredSeconds, GaugeSpacingM / MeasuredSeconds, HasBothReadings());
    }
    ForceNetUpdate();
}

void ARiverlightWaveBench::StopPulse()
{
    Snapshot.bPulseMoving = false;
    HideCrest();
    SetActorTickEnabled(false);
    ForceNetUpdate();
    UE_LOG(LogRiverlightWaveBench, Display,
        TEXT("Riverlight waterfront event=wave_idle run=%d depth_m=%.3f crest_y_cm=%.1f elapsed_s=%.6f"),
        Snapshot.RunNumber, GetDepthM(), AbsorberY, PulseElapsed);
}

void ARiverlightWaveBench::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!Snapshot.bPulseMoving || DeltaSeconds <= 0.0f)
    {
        return;
    }
    if (!HasAuthority())
    {
        DrawReplicaPulse();
        return;
    }

    const double SpeedCmps = GetSpeedMps() * 100.0;
    const double PreviousSeconds = PulseElapsed;
    const double EndSeconds = (AbsorberY - LaunchY) / SpeedCmps;
    PulseElapsed = FMath::Clamp(GetWaveClock() - Snapshot.StartedAt, PreviousSeconds, EndSeconds);
    const double PreviousY = LaunchY + PreviousSeconds * SpeedCmps;
    const double NextY = LaunchY + PulseElapsed * SpeedCmps;
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(GaugeY); ++Index)
    {
        MeasureCrossing(Index, PreviousY, NextY, PreviousSeconds, PulseElapsed);
    }
    UpdateCrest(NextY);
    if (PulseElapsed >= EndSeconds)
    {
        StopPulse();
    }
}

void ARiverlightWaveBench::OnRep_Snapshot()
{
    if (!WaterSurface)
    {
        return;
    }
    if (Snapshot.RunNumber != ReplicaRun)
    {
        ReplicaRun = Snapshot.RunNumber;
        PulseElapsed = 0.0;
    }
    RefreshDepth();
    DrawReplicaPulse();
    UE_LOG(LogRiverlightWaveBench, Display,
        TEXT("Riverlight waterfront event=wave_replica run=%d depth_m=%.3f active=%d gauges=%d launched_at_s=%.6f shallow_s=%.6f deep_s=%.6f"),
        Snapshot.RunNumber, GetDepthM(), Snapshot.bPulseMoving, Snapshot.ReachedGauges, Snapshot.StartedAt,
        GetShallowTravelSeconds(), GetDeepTravelSeconds());
}

void ARiverlightWaveBench::DrawReplicaPulse()
{
    const double SpeedCmps = GetSpeedMps() * 100.0;
    const double EndSeconds = (AbsorberY - LaunchY) / SpeedCmps;
    if (Snapshot.bPulseMoving)
    {
        PulseElapsed = FMath::Clamp(GetWaveClock() - Snapshot.StartedAt, PulseElapsed, EndSeconds);
    }
    const double CenterY = LaunchY + PulseElapsed * SpeedCmps;
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(GaugeY); ++Index)
    {
        const bool bReached = (Snapshot.ReachedGauges & (1 << Index)) != 0 || (Snapshot.bPulseMoving && CenterY >= GaugeY[Index]);
        GaugeSeconds[Index] = bReached ? (GaugeY[Index] - LaunchY) / SpeedCmps : -1.0;
    }
    UpdateGaugeLamps();
    const bool bVisible = Snapshot.bPulseMoving && PulseElapsed < EndSeconds;
    if (bVisible)
    {
        UpdateCrest(CenterY);
        if (LastLoggedReplicaRun != Snapshot.RunNumber && CenterY >= GaugeY[0])
        {
            LastLoggedReplicaRun = Snapshot.RunNumber;
            const bool bCrestShown = !Foam.IsEmpty() && Foam[0]->IsVisible();
            UE_LOG(LogRiverlightWaveBench, Display,
                TEXT("Riverlight waterfront event=wave_replica_crest run=%d depth_m=%.3f crest_y_cm=%.3f elapsed_s=%.6f visible=%d"),
                Snapshot.RunNumber, GetDepthM(), CenterY, PulseElapsed, bCrestShown);
        }
    }
    else
    {
        HideCrest();
    }
    if (IsActorTickEnabled() != bVisible)
    {
        SetActorTickEnabled(bVisible);
    }
}

FString ARiverlightWaveBench::GetReadout() const
{
    if (Snapshot.bPulseMoving && GaugeSeconds[0] < 0.0)
    {
        return FString::Printf(TEXT("Depth %.2f m  |  Crest approaching gauge A"), GetDepthM());
    }
    if (Snapshot.bPulseMoving && GaugeSeconds[1] < 0.0)
    {
        return FString::Printf(TEXT("Depth %.2f m  |  A to B  %.2f s"), GetDepthM(), FMath::Max(0.0, PulseElapsed - GaugeSeconds[0]));
    }
    const double TravelSeconds = Snapshot.DepthIndex == 0 ? GetShallowTravelSeconds() : GetDeepTravelSeconds();
    if (TravelSeconds > 0.0)
    {
        return FString::Printf(TEXT("Depth %.2f m  |  %.2f m in %.2f s  |  %.2f m/s"),
            GetDepthM(), GaugeSpacingM, TravelSeconds, GaugeSpacingM / TravelSeconds);
    }
    return FString::Printf(TEXT("Depth %.2f m  |  E sends a pulse   Q changes depth"), GetDepthM());
}
