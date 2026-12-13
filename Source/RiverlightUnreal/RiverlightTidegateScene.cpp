#include "RiverlightTidegateScene.h"
#include "RiverlightTidegate.h"

#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightTidegateScene, Log, All);

namespace
{
constexpr int32 PanelCount = 4;
constexpr int32 FoamCount = 11;
constexpr double BedZ = 42.0;
constexpr double HalfLength = 300.0;
constexpr double HalfWidth = 80.0;
constexpr double HalfBasinCenter = HalfLength * 0.5;
constexpr double MaxDepthCm = 90.0;
constexpr double VisibleFlow = 0.018;
constexpr double MaxFlow = 1.65;
constexpr double DebrisSampleSeconds = 0.25;
constexpr double SettledSpeedCmS = 8.0;
constexpr double SettledAngularSpeedDegS = 22.0;

const TCHAR* PanelColors[PanelCount] = {TEXT("B87543"), TEXT("BE804D"), TEXT("CC8C52"), TEXT("AB693B")};
const FVector InspectionGatePosition(-125.0, -310.0, 65.0);

bool InsideBasin(const FVector& Local)
{
    return FMath::Abs(Local.X) <= 320.0 && FMath::Abs(Local.Y) <= 112.0 && Local.Z >= 32.0 && Local.Z <= 218.0;
}
}

ARiverlightTidegateScene::ARiverlightTidegateScene()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickGroup = TG_PostPhysics;

    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("TidegateRoot")));
    GetRootComponent()->SetMobility(EComponentMobility::Static);
    Cube = ConstructorHelpers::FObjectFinder<UStaticMesh>(TEXT("/Engine/BasicShapes/Cube.Cube")).Object;
    Sphere = ConstructorHelpers::FObjectFinder<UStaticMesh>(TEXT("/Engine/BasicShapes/Sphere.Sphere")).Object;
    SurfaceMaterial = ConstructorHelpers::FObjectFinder<UMaterialInterface>(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")).Object;
}

void ARiverlightTidegateScene::BeginPlay()
{
    Super::BeginPlay();
    InitializeGeometry();
}

void ARiverlightTidegateScene::InitializeGeometry()
{
    if (bSceneReady)
    {
        return;
    }
    if (!Cube || !Sphere || !SurfaceMaterial)
    {
        UE_LOG(LogRiverlightTidegateScene, Error, TEXT("Riverlight tidegate_scene event=unavailable reason=primitives"));
        return;
    }

    BuildBasin();
    BuildGate();
    BuildWater();
    bSceneReady = true;
    DrawWater();
    DrawFlow();
    UE_LOG(LogRiverlightTidegateScene, Display,
        TEXT("Riverlight tidegate_scene event=ready pieces=%d bed_z_cm=%.1f half_length_cm=%.1f inner_width_cm=%.1f flow_dir_x=-1 foam=%d"),
        Panels.Num(), BedZ, HalfLength, HalfWidth * 2.0, Foam.Num());
}

void ARiverlightTidegateScene::Paint(UStaticMeshComponent& Part, const TCHAR* Color, float Roughness)
{
    auto* Material = Cast<UMaterialInstanceDynamic>(Part.GetMaterial(0));
    if (!Material)
    {
        Material = Part.CreateDynamicMaterialInstance(0, SurfaceMaterial);
    }
    if (Material)
    {
        Material->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FColor::FromHex(Color)));
        Material->SetScalarParameterValue(TEXT("Roughness"), Roughness);
    }
}

UStaticMeshComponent* ARiverlightTidegateScene::Shape(const TCHAR* Name, UStaticMesh* Mesh, const FVector& At, const FVector& Size,
    const TCHAR* Color, bool bMovable, const FRotator& Rotation)
{
    auto* Part = NewObject<UStaticMeshComponent>(this, FName(Name));
    AddInstanceComponent(Part);
    Part->SetupAttachment(GetRootComponent());
    Part->SetMobility(bMovable ? EComponentMobility::Movable : EComponentMobility::Static);
    Part->SetStaticMesh(Mesh);
    Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetGenerateOverlapEvents(false);
    Part->SetCanEverAffectNavigation(false);
    Part->SetRelativeTransform(FTransform(Rotation, At, Size / 100.0));
    Paint(*Part, Color, 0.63f);
    Part->RegisterComponent();
    return Part;
}

void ARiverlightTidegateScene::AddBasinCollision(const TCHAR* Name, const FVector& At, const FVector& Extent, bool bBlocksPawn)
{
    auto* Box = NewObject<UBoxComponent>(this, FName(Name));
    AddInstanceComponent(Box);
    Box->SetupAttachment(GetRootComponent());
    Box->SetMobility(EComponentMobility::Static);
    Box->SetRelativeLocation(At);
    Box->SetBoxExtent(Extent);
    Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Box->SetCollisionObjectType(ECC_WorldStatic);
    Box->SetCollisionResponseToAllChannels(ECR_Ignore);
    Box->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
    if (bBlocksPawn)
    {
        Box->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
    }
    Box->SetGenerateOverlapEvents(false);
    Box->SetCanEverAffectNavigation(false);
    Box->RegisterComponent();
}

void ARiverlightTidegateScene::AddSign(const TCHAR* Name, const FText& Label, const FVector& At, float Size,
    const FColor& Color, const FRotator& Rotation)
{
    auto* Sign = NewObject<UTextRenderComponent>(this, FName(Name));
    AddInstanceComponent(Sign);
    Sign->SetupAttachment(GetRootComponent());
    Sign->SetMobility(EComponentMobility::Static);
    Sign->SetRelativeLocation(At);
    Sign->SetRelativeRotation(Rotation);
    Sign->SetText(Label);
    Sign->SetHorizontalAlignment(EHTA_Center);
    Sign->SetVerticalAlignment(EVRTA_TextCenter);
    Sign->SetTextRenderColor(Color);
    Sign->SetWorldSize(Size);
    Sign->SetCastShadow(false);
    Sign->RegisterComponent();
}

void ARiverlightTidegateScene::BuildBasin()
{
    Shape(TEXT("RaisedStoneBed"), Cube, FVector(0, 0, 21), FVector(620, 187, 42), TEXT("77847C"));
    Shape(TEXT("NearBasinFascia"), Cube, FVector(0, -86, 48), FVector(620, 12, 53), TEXT("36545B"));
    Shape(TEXT("NearLip"), Cube, FVector(0, -91, 74), FVector(620, 16, 8), TEXT("C08F53"));
    Shape(TEXT("FarRetainingWall"), Cube, FVector(0, 85, 94), FVector(620, 12, 104), TEXT("435E62"));
    Shape(TEXT("FarLip"), Cube, FVector(0, 85, 148), FVector(620, 17, 8), TEXT("C3965F"));

    for (int32 End = 0; End < 2; ++End)
    {
        const double Side = End == 0 ? -1.0 : 1.0;
        Shape(*FString::Printf(TEXT("BasinEnd%d"), End), Cube, FVector(Side * 306, 0, 88), FVector(12, 175, 92), TEXT("3B5B61"));
        Shape(*FString::Printf(TEXT("BasinEndLip%d"), End), Cube, FVector(Side * 306, 0, 136), FVector(17, 184, 8), TEXT("BE9260"));
    }

    AddBasinCollision(TEXT("BasinBed"), FVector(0, 0, 21), FVector(307, 88, 21), true);
    AddBasinCollision(TEXT("NearContainment"), FVector(0, -88, 118), FVector(310, 7, 76), true);
    AddBasinCollision(TEXT("FarContainment"), FVector(0, 88, 118), FVector(310, 7, 76), true);
    AddBasinCollision(TEXT("DownstreamContainment"), FVector(-306, 0, 118), FVector(7, 95, 76), true);
    AddBasinCollision(TEXT("UpstreamContainment"), FVector(306, 0, 118), FVector(7, 95, 76), true);
    AddBasinCollision(TEXT("DebrisCeiling"), FVector(0, 0, 202), FVector(310, 95, 8), false);

    for (int32 Index = 0; Index < 5; ++Index)
    {
        const double X = -289.0 + Index * 144.5;
        Shape(*FString::Printf(TEXT("FasciaButtress%d"), Index), Cube, FVector(X, -94, 42), FVector(23, 10, 65), TEXT("597477"));
        Shape(*FString::Printf(TEXT("FasciaRivet%d"), Index), Sphere, FVector(X, -101, 56), FVector(7, 4, 7), TEXT("DBB577"));
    }

    Shape(TEXT("UpstreamGauge"), Cube, FVector(205, 70, BedZ + 52), FVector(12, 9, 108), TEXT("E9CF95"));
    for (int32 Level = 1; Level <= 9; ++Level)
    {
        const double TickWidth = Level % 3 == 0 ? 19.0 : 10.0;
        Shape(*FString::Printf(TEXT("GaugeTick%d"), Level), Cube, FVector(211 - TickWidth * 0.25, 64, BedZ + Level * 10.0),
            FVector(TickWidth, 3.5, 1.8), TEXT("293E44"));
    }

    const FColor Parchment = FColor::FromHex(TEXT("F2E0B7"));
    const FRotator TowardOperator(0, -51, 0);
    Shape(TEXT("WorkshopSignBeam"), Cube, FVector(88, 69, 215), FVector(175, 13, 44), TEXT("28464D"), false, FRotator(0, 39, 0));
    Shape(TEXT("WorkshopSignStand"), Cube, FVector(88, 76, 174), FVector(14, 14, 87), TEXT("647D76"));
    AddSign(TEXT("WorkshopTitle"), NSLOCTEXT("RiverlightTidegate", "Title", "TIDEGATE WORKSHOP"), FVector(94, 61, 215), 13, Parchment, TowardOperator);

    Shape(TEXT("UpstreamPlaque"), Cube, FVector(191, -95, 48), FVector(89, 7, 25), TEXT("203F46"));
    AddSign(TEXT("UpstreamLabel"), NSLOCTEXT("RiverlightTidegate", "Upstream", "UPSTREAM"), FVector(191, -99, 48), 10, Parchment, FRotator(0, -90, 0));
    Shape(TEXT("ReceivingPlaque"), Cube, FVector(-176, -95, 48), FVector(93, 7, 25), TEXT("203F46"));
    AddSign(TEXT("ReceivingLabel"), NSLOCTEXT("RiverlightTidegate", "Receiving", "CATCH BASIN"), FVector(-176, -99, 48), 9, Parchment, FRotator(0, -90, 0));

    Shape(TEXT("ControlPlinth"), Cube, FVector(145, -210, 38), FVector(105, 39, 76), TEXT("4B6868"));
    Shape(TEXT("ControlConsole"), Cube, FVector(145, -210, 75), FVector(112, 47, 17), TEXT("263F45"), false, FRotator(-9, 0, 0));
    Shape(TEXT("ControlKnob"), Sphere, FVector(117, -218, 88), FVector(22, 20, 15), TEXT("CB9560"));
    Shape(TEXT("ControlButton"), Cube, FVector(160, -219, 87), FVector(25, 20, 8), TEXT("65A59C"));
    AddBasinCollision(TEXT("ConsoleCollision"), FVector(145, -210, 42), FVector(54, 22, 42), true);
}

bool ARiverlightTidegateScene::BuildInspectionWalk(bool bShared)
{
    if (!bSceneReady || InspectionGate)
    {
        return false;
    }

    for (const double Y : {-394.0, -226.0})
    {
        const int32 Side = Y < -310.0 ? 0 : 1;
        Shape(*FString::Printf(TEXT("InspectionGuide%d"), Side), Cube, FVector(-215.0, Y, 58.0),
            FVector(180.0, 16.0, 116.0), TEXT("405C65"));
        AddBasinCollision(*FString::Printf(TEXT("InspectionGuideCollision%d"), Side), FVector(-215.0, Y, 74.0),
            FVector(90.0, 8.0, 74.0), true);
        Shape(*FString::Printf(TEXT("InspectionPost%d"), Side), Cube, FVector(-125.0, Y, 171.0),
            FVector(23.0, 22.0, 342.0), TEXT("42616A"));
    }
    Shape(TEXT("InspectionHeader"), Cube, FVector(-125.0, -310.0, 331.0),
        FVector(29.0, 191.0, 24.0), TEXT("344D58"));
    AddSign(TEXT("InspectionTitle"), NSLOCTEXT("RiverlightTidegate", "InspectionWalk", "INSPECTION WALK"),
        FVector(-109.0, -310.0, 331.0), 12, FColor::FromHex(TEXT("FFE8B4")), FRotator::ZeroRotator);

    InspectionGate = Shape(TEXT("InspectionGate"), Cube, InspectionGatePosition,
        FVector(15.0, 170.0, 130.0), TEXT("BA6E45"), true);
    InspectionGate->SetCollisionObjectType(ECC_WorldStatic);
    InspectionGate->SetCollisionResponseToAllChannels(ECR_Ignore);
    InspectionGate->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
    InspectionSignal = Shape(TEXT("InspectionSignal"), Sphere, FVector(-109.0, -226.0, 298.0),
        FVector(18.0, 19.0, 19.0), TEXT("FFC46B"));
    if (bShared)
    {
        SetInspectionWalkOpen(false);
        Shape(TEXT("HarborControlMarker"), Cube, FVector(145, -315, 1.0),
            FVector(100, 84, 2), TEXT("E8BD55"));
        Shape(TEXT("HarborRoleBoard"), Cube, FVector(145, -232, 143),
            FVector(178, 8, 64), TEXT("28464D"));
        const FColor Parchment = FColor::FromHex(TEXT("F2E0B7"));
        AddSign(TEXT("MooringBoard"), FText::FromString(TEXT("MOORING  /  TESTS")),
            FVector(145, -238, 154), 11, Parchment, FRotator(0, -90, 0));
        AddSign(TEXT("BeaconBoard"), FText::FromString(TEXT("BEACON  /  BRACE")),
            FVector(145, -238, 135), 11, Parchment, FRotator(0, -90, 0));
    }
    return true;
}

void ARiverlightTidegateScene::SetInspectionWalkOpen(bool bOpen)
{
    if (!InspectionGate)
    {
        return;
    }
    bInspectionOpen = bOpen;
    InspectionGate->SetCollisionEnabled(bOpen ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryOnly);
    InspectionGate->SetRelativeLocation(InspectionGatePosition + FVector(0.0, 0.0, bOpen ? 201.0 : 0.0));
    Paint(*InspectionSignal, bOpen ? TEXT("69F6C0") : TEXT("FFC46B"), 0.38f);
    const FVector Position = InspectionGate->GetComponentLocation();
    UE_LOG(LogRiverlightTidegateScene, Display,
        TEXT("Riverlight tidegate_scene event=inspection_access open=%d pawn_blocked=%d x_cm=%.1f y_cm=%.1f gate_z_cm=%.1f"),
        bOpen, InspectionGate->IsQueryCollisionEnabled() && InspectionGate->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block,
        Position.X, Position.Y, Position.Z);
}

void ARiverlightTidegateScene::ReadBrokenPanels(TArray<FTransform>& OutPanels) const
{
    OutPanels.Reset();
    if (bGateBroken)
    {
        for (const UStaticMeshComponent* Panel : Panels)
        {
            OutPanels.Add(Panel->GetComponentTransform().GetRelativeTransform(GetActorTransform()));
        }
    }
}

void ARiverlightTidegateScene::ApplyHarborPreview(const FRiverlightHarborView& View)
{
    if (GetNetMode() != NM_Client)
    {
        return;
    }
    bSharedPreview = true;
    // Initial replication can arrive before the client world's BeginPlay.
    InitializeGeometry();
    if (!InspectionGate && !BuildInspectionWalk(true))
    {
        return;
    }

    const bool bBroken = View.BrokenPanels.Num() == Panels.Num();
    if (bBroken)
    {
        bGateBroken = true;
        for (int32 Index = 0; Index < Panels.Num(); ++Index)
        {
            Panels[Index]->SetRelativeTransform(View.BrokenPanels[Index]);
        }
    }
    else if (bGateBroken || bGateBraced != View.bBraced)
    {
        RestoreGate(View.bBraced);
    }
    if (bInspectionOpen != View.bOpen)
    {
        SetInspectionWalkOpen(View.bOpen);
    }
    SetWater(View.UpM, View.DownM, View.Flow);
}

void ARiverlightTidegateScene::BuildGate()
{
    for (int32 Side = -1; Side <= 1; Side += 2)
    {
        Shape(*FString::Printf(TEXT("GateStonePost%d"), Side), Cube, FVector(0, Side * 83, 97), FVector(21, 14, 114), TEXT("293F44"));
        Shape(*FString::Printf(TEXT("GatePostCap%d"), Side), Cube, FVector(0, Side * 83, 154), FVector(26, 18, 8), TEXT("A07450"));
    }
    Shape(TEXT("GateHeader"), Cube, FVector(0, 0, 159), FVector(16, 181, 11), TEXT("526D6E"));
    Shape(TEXT("GateHeaderTrim"), Cube, FVector(11, 0, 161), FVector(8, 183, 5), TEXT("D3A96F"));

    Panels.Reserve(PanelCount);
    AnchoredPanels.Reserve(PanelCount);
    PanelContacts.SetNumZeroed(PanelCount);
    for (int32 Index = 0; Index < PanelCount; ++Index)
    {
        const double Y = (Index % 2 == 0 ? -1.0 : 1.0) * 39.5;
        const double Z = BedZ + 27.0 + (Index / 2) * 54.0;
        auto* Panel = Shape(*FString::Printf(TEXT("GatePanel%d"), Index + 1), Cube, FVector(0, Y, Z), FVector(10, 76, 52),
            PanelColors[Index], true);
        Panel->SetCollisionObjectType(ECC_PhysicsBody);
        Panel->SetCollisionResponseToAllChannels(ECR_Ignore);
        Panel->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
        Panel->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
        Panel->SetLinearDamping(1.35f);
        Panel->SetAngularDamping(2.55f);
        Panel->SetNotifyRigidBodyCollision(true);
        Panel->OnComponentHit.AddDynamic(this, &ThisClass::OnPanelHit);
        Panels.Add(Panel);
        AnchoredPanels.Add(Panel->GetRelativeTransform());
    }

    // Two separate cross-members make the repaired fixture readable from either viewing lane.
    for (int32 Sign = -1; Sign <= 1; Sign += 2)
    {
        auto* Brace = Shape(*FString::Printf(TEXT("ReplacementBrace%d"), Sign), Cube, FVector(9, 0, BedZ + 53),
            FVector(9, 170, 11), TEXT("EDBC74"), false, FRotator(0, 0, Sign * 34.0));
        Brace->SetVisibility(false);
        Braces.Add(Brace);
    }
}

void ARiverlightTidegateScene::BuildWater()
{
    for (int32 Basin = 0; Basin < 2; ++Basin)
    {
        auto* Volume = Shape(*FString::Printf(TEXT("WaterVolume%d"), Basin), Cube, FVector::ZeroVector, FVector::OneVector,
            TEXT("277683"), true);
        auto* Top = Shape(*FString::Printf(TEXT("WaterSurface%d"), Basin), Cube, FVector::ZeroVector, FVector::OneVector,
            TEXT("72C9C6"), true);
        Paint(*Top, TEXT("72C9C6"), 0.16f);
        Volume->SetCastShadow(false);
        Top->SetCastShadow(false);
        WaterVolumes.Add(Volume);
        WaterSurfaces.Add(Top);
    }

    Spill = Shape(TEXT("WaterSpillSheet"), Sphere, FVector::ZeroVector, FVector::OneVector, TEXT("57C4C0"), true);
    Spill->SetCastShadow(false);
    for (int32 Index = 0; Index < FoamCount; ++Index)
    {
        auto* Streak = Shape(*FString::Printf(TEXT("SpillFoam%d"), Index), Sphere, FVector::ZeroVector, FVector::OneVector,
            Index % 3 == 0 ? TEXT("E1F5DA") : TEXT("AEE5D8"), true);
        Streak->SetCastShadow(false);
        Foam.Add(Streak);
    }
}

void ARiverlightTidegateScene::SetWater(double UpM, double DownM, double FlowM3S)
{
    if (!bSceneReady)
    {
        return;
    }
    UpDepthCm = FMath::Clamp(UpM * 100.0, 0.0, MaxDepthCm);
    DownDepthCm = FMath::Clamp(DownM * 100.0, 0.0, MaxDepthCm);
    Flow = FMath::Clamp(FlowM3S, 0.0, MaxFlow);
    DrawWater();
    DrawFlow();
    UpdateTickState();
}

void ARiverlightTidegateScene::DrawWater()
{
    const double Depths[] = { UpDepthCm, DownDepthCm };
    for (int32 Basin = 0; Basin < WaterVolumes.Num(); ++Basin)
    {
        const double Depth = Depths[Basin];
        const bool bHasWater = Depth >= 0.5;
        WaterVolumes[Basin]->SetVisibility(bHasWater);
        WaterSurfaces[Basin]->SetVisibility(bHasWater);
        if (bHasWater)
        {
            const double X = Basin == 0 ? HalfBasinCenter : -HalfBasinCenter;
            const FVector CrossSection(HalfLength - 6.0, HalfWidth * 2.0, Depth);
            WaterVolumes[Basin]->SetRelativeTransform(FTransform(FQuat::Identity,
                FVector(X, 0, BedZ + Depth * 0.5), CrossSection / 100.0));
            WaterSurfaces[Basin]->SetRelativeTransform(FTransform(FQuat::Identity,
                FVector(X, 0, BedZ + Depth), FVector(CrossSection.X, CrossSection.Y, 1.7) / 100.0));
        }
    }
}

void ARiverlightTidegateScene::DrawFlow()
{
    const bool bVisible = bGateBroken && Flow > VisibleFlow;
    Spill->SetVisibility(bVisible);
    for (UStaticMeshComponent* Streak : Foam)
    {
        Streak->SetVisibility(bVisible);
    }
    if (!bVisible)
    {
        return;
    }

    const double Strength = FMath::Sqrt(Flow / MaxFlow);
    const double Time = GetWorld()->GetTimeSeconds();
    const FVector Start(6, 0, BedZ + UpDepthCm - 1.0);
    const FVector End(-95.0, 0, BedZ + DownDepthCm + 3.0);
    const FVector Span = End - Start;
    Spill->SetRelativeTransform(FTransform(Span.Rotation(), (Start + End) * 0.5,
        FVector(Span.Length() + 14.0, 91.0 * Strength + 15.0, 12.0 * Strength + 4.0) / 100.0));
    for (int32 Index = 0; Index < Foam.Num(); ++Index)
    {
        const double Fraction = FMath::Frac(Time * (0.74 + Strength * 0.77) + Index * 0.173);
        const double X = 3.0 - Fraction * 275.0;
        const double Y = ((Index % 4) - 1.5) * 28.0 * (0.4 + Strength * 0.6) + 5.0 * FMath::Sin(8.0 * Fraction + Index);
        const double Drop = FMath::Clamp(Fraction * 3.0, 0.0, 1.0);
        const double Z = BedZ + FMath::Lerp(UpDepthCm, DownDepthCm, Drop) + 2.2;
        const double Length = (9.0 + Strength * (21.0 + Index % 4 * 3.0)) * (0.55 + 0.45 * FMath::Sin(PI * Fraction));
        Foam[Index]->SetRelativeTransform(FTransform(FQuat::Identity, FVector(X, Y, Z),
            FVector(Length, 6.0 + Strength * 7.0, 2.2 + Strength * 1.9) / 100.0));
    }
}

bool ARiverlightTidegateScene::HasIntactGate(bool bBraced) const
{
    if (!bSceneReady || bGateBroken || bGateBraced != bBraced || Panels.Num() != PanelCount)
    {
        return false;
    }
    for (int32 Index = 0; Index < Panels.Num(); ++Index)
    {
        if (!Panels[Index] || Panels[Index]->IsSimulatingPhysics() || Panels[Index]->GetAttachParent() != GetRootComponent()
            || !Panels[Index]->GetRelativeTransform().Equals(AnchoredPanels[Index], 0.02))
        {
            return false;
        }
    }
    return Braces.Num() == 2 && Braces[0]->IsVisible() == bBraced && Braces[1]->IsVisible() == bBraced;
}

bool ARiverlightTidegateScene::BreakGate()
{
    if (GetNetMode() == NM_Client || !HasIntactGate(false))
    {
        return false;
    }

    bGateBroken = true;
    bDebrisSettled = false;
    bContainmentFault = false;
    DebrisSeconds = SlowSeconds = PeakSpeed = 0.0;
    NextDebrisSample = DebrisSampleSeconds;
    int32 Simulating = 0;
    for (int32 Index = 0; Index < Panels.Num(); ++Index)
    {
        auto* Panel = Panels[Index].Get();
        PanelContacts[Index] = 0;
        Panel->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        Panel->SetSimulatePhysics(true);
        if (Panel->IsSimulatingPhysics())
        {
            ++Simulating;
            const double Side = Index % 2 == 0 ? -1.0 : 1.0;
            Panel->SetPhysicsLinearVelocity(GetActorRotation().RotateVector(FVector(-152.0 - Index * 20.0, Side * 17.0, 24.0 + Index * 7.0)));
            Panel->SetPhysicsAngularVelocityInDegrees(GetActorRotation().RotateVector(FVector(Side * 12.0, -123.0 - Index * 21.0, Side * 15.0)));
        }
    }
    if (Simulating != PanelCount)
    {
        UE_LOG(LogRiverlightTidegateScene, Error, TEXT("Riverlight tidegate_scene event=break_failed pieces=%d simulating=%d"), Panels.Num(), Simulating);
        RestoreGate(false);
        return false;
    }
    UE_LOG(LogRiverlightTidegateScene, Display, TEXT("Riverlight tidegate_scene event=break pieces=%d simulating=%d"), Panels.Num(), Simulating);
    UpdateTickState();
    return true;
}

void ARiverlightTidegateScene::RestoreGate(bool bBraced)
{
    if (!bSceneReady)
    {
        return;
    }
    bGateBroken = false;
    bGateBraced = bBraced;
    bDebrisSettled = false;
    bContainmentFault = false;
    int32 Attached = 0;
    int32 Simulating = 0;
    for (int32 Index = 0; Index < Panels.Num(); ++Index)
    {
        auto* Panel = Panels[Index].Get();
        Panel->SetSimulatePhysics(false);
        Panel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        if (Panel->GetAttachParent() != GetRootComponent())
        {
            Panel->AttachToComponent(GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
        }
        Panel->SetRelativeTransform(AnchoredPanels[Index], false, nullptr, ETeleportType::TeleportPhysics);
        Paint(*Panel, bBraced ? TEXT("426D70") : PanelColors[Index], 0.63f);
        PanelContacts[Index] = 0;
        Attached += Panel->GetAttachParent() == GetRootComponent();
        Simulating += Panel->IsSimulatingPhysics();
    }
    for (UStaticMeshComponent* Brace : Braces)
    {
        Brace->SetVisibility(bBraced);
    }
    DrawFlow();
    UE_LOG(LogRiverlightTidegateScene, Display, TEXT("Riverlight tidegate_scene event=reset braced=%d pieces=%d attached=%d simulating=%d"),
        bGateBraced, Panels.Num(), Attached, Simulating);
    UpdateTickState();
}

void ARiverlightTidegateScene::OnPanelHit(UPrimitiveComponent* Panel, AActor* OtherActor, UPrimitiveComponent* OtherComponent,
    FVector NormalImpulse, const FHitResult& Hit)
{
    if (!bGateBroken || !OtherComponent || OtherComponent->GetCollisionObjectType() != ECC_WorldStatic)
    {
        return;
    }
    for (int32 Index = 0; Index < Panels.Num(); ++Index)
    {
        if (Panels[Index] == Panel)
        {
            ++PanelContacts[Index];
            return;
        }
    }
}

void ARiverlightTidegateScene::ReadDebris(float DeltaSeconds)
{
    DebrisSeconds += DeltaSeconds;
    const bool bSampleNow = DebrisSeconds >= NextDebrisSample;
    bool bAllSlow = true;
    bool bAllContacted = true;
    int32 ContactCount = 0;
    double MaxSpeed = 0.0;
    double MaxAngularSpeed = 0.0;
    for (int32 Index = 0; Index < Panels.Num(); ++Index)
    {
        auto* Panel = Panels[Index].Get();
        const FVector Local = GetActorTransform().InverseTransformPosition(Panel->GetComponentLocation());
        const double Speed = Panel->GetPhysicsLinearVelocity().Size();
        const double AngularSpeed = Panel->GetPhysicsAngularVelocityInDegrees().Size();
        const bool bInside = InsideBasin(Local);
        const bool bSimulating = Panel->IsSimulatingPhysics();
        if (!bInside || !bSimulating)
        {
            UE_LOG(LogRiverlightTidegateScene, Error,
                TEXT("Riverlight tidegate_scene event=debris_bounds piece=%d x_cm=%.2f y_cm=%.2f z_cm=%.2f simulating=%d"),
                Index + 1, Local.X, Local.Y, Local.Z, bSimulating);
            bContainmentFault = true;
            for (UStaticMeshComponent* Piece : Panels)
            {
                Piece->SetPhysicsLinearVelocity(FVector::ZeroVector);
                Piece->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
                Piece->SetSimulatePhysics(false);
            }
            Panel->SetWorldLocation(GetActorTransform().TransformPosition(FVector(-158.0, 0, BedZ + 8.0)), false, nullptr,
                ETeleportType::TeleportPhysics);
            return;
        }
        if (bSampleNow)
        {
            UE_LOG(LogRiverlightTidegateScene, Display,
                TEXT("Riverlight tidegate_scene event=debris_sample piece=%d x_cm=%.2f y_cm=%.2f z_cm=%.2f speed_cm_s=%.2f angular_deg_s=%.2f displacement_cm=%.2f contacts=%d bounded=1 simulating=1 elapsed_s=%.3f"),
                Index + 1, Local.X, Local.Y, Local.Z, Speed, AngularSpeed,
                FVector::Dist(Local, AnchoredPanels[Index].GetLocation()), PanelContacts[Index], DebrisSeconds);
        }
        bAllSlow &= Speed <= SettledSpeedCmS && AngularSpeed <= SettledAngularSpeedDegS;
        bAllContacted &= PanelContacts[Index] > 0;
        ContactCount += PanelContacts[Index];
        MaxSpeed = FMath::Max(MaxSpeed, Speed);
        MaxAngularSpeed = FMath::Max(MaxAngularSpeed, AngularSpeed);
    }

    if (bSampleNow)
    {
        NextDebrisSample = DebrisSeconds + DebrisSampleSeconds;
    }
    PeakSpeed = FMath::Max(PeakSpeed, MaxSpeed);
    SlowSeconds = bAllSlow && bAllContacted ? SlowSeconds + DeltaSeconds : 0.0;
    if (SlowSeconds >= 0.35 && DebrisSeconds >= 0.75)
    {
        bDebrisSettled = true;
        UE_LOG(LogRiverlightTidegateScene, Display,
            TEXT("Riverlight tidegate_scene event=debris_settled pieces=%d simulating=%d contacts=%d peak_cm_s=%.2f settle_speed_cm_s=%.2f angular_deg_s=%.2f elapsed_s=%.3f bounded=1"),
            Panels.Num(), Panels.Num(), ContactCount, PeakSpeed, MaxSpeed, MaxAngularSpeed, DebrisSeconds);
    }
}

void ARiverlightTidegateScene::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bSharedPreview && bGateBroken && !bDebrisSettled && !bContainmentFault)
    {
        ReadDebris(DeltaSeconds);
    }
    if (Flow > VisibleFlow)
    {
        DrawFlow();
    }
    UpdateTickState();
}

void ARiverlightTidegateScene::UpdateTickState()
{
    SetActorTickEnabled(bGateBroken && ((!bSharedPreview && !bDebrisSettled && !bContainmentFault) || Flow > VisibleFlow));
}
