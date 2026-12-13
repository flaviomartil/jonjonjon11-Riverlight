#include "RiverlightMoonBaseScene.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightMoonBase, Log, All);

namespace
{
constexpr double DeckTop = 25.0;
constexpr double NorthEdge = -390.0;
constexpr double BerthPathX = -430.0;
constexpr double BerthRampWidth = 430.0;
constexpr double LaneY = -1050.0;

template <typename T>
T& AddPart(AActor& Stage, const TCHAR* Name)
{
    auto* Component = NewObject<T>(&Stage, FName(Name));
    Stage.AddInstanceComponent(Component);
    Component->SetupAttachment(Stage.GetRootComponent());
    Component->SetMobility(EComponentMobility::Static);
    return *Component;
}

UMaterialInstanceDynamic* Paint(UObject& Owner, UMaterialInterface& Material, const TCHAR* Color, float Intensity)
{
    auto* Tint = UMaterialInstanceDynamic::Create(&Material, &Owner);
    FLinearColor Linear = FLinearColor::FromSRGBColor(FColor::FromHex(Color)) * Intensity;
    Linear.A = 1.0f;
    Tint->SetVectorParameterValue(TEXT("Color"), Linear);
    Tint->SetScalarParameterValue(TEXT("Roughness"), 0.88f);
    return Tint;
}

UInstancedStaticMeshComponent& AddBatch(AActor& Stage, const TCHAR* Name, UStaticMesh& Shape,
    UMaterialInterface& Material, const TCHAR* Color, bool bSolid = false, float Intensity = 1.0f)
{
    auto& Batch = AddPart<UInstancedStaticMeshComponent>(Stage, Name);
    Batch.SetStaticMesh(&Shape);
    Batch.SetMaterial(0, Paint(Batch, Material, Color, Intensity));
    Batch.SetCollisionProfileName(bSolid ? TEXT("BlockAll") : TEXT("NoCollision"));
    Batch.SetGenerateOverlapEvents(false);
    Batch.SetCanEverAffectNavigation(false);
    Batch.SetCastShadow(bSolid);
    Batch.RegisterComponent();
    return Batch;
}

void Place(UInstancedStaticMeshComponent& Batch, const FVector& Center, const FVector& Size,
    const FRotator& Rotation = FRotator::ZeroRotator)
{
    Batch.AddInstance(FTransform(Rotation, Center, Size / 100.0));
}

void Beam(UInstancedStaticMeshComponent& Batch, const FVector& A, const FVector& B, double Width, double Depth)
{
    Place(Batch, (A + B) * 0.5, FVector((B - A).Size(), Width, Depth), (B - A).Rotation());
}

void Label(AActor& Stage, const TCHAR* Name, const TCHAR* Message, const FVector& Position,
    float Size, const TCHAR* Color, double Yaw = 180.0, double Pitch = 0.0)
{
    auto& Letters = AddPart<UTextRenderComponent>(Stage, Name);
    Letters.SetRelativeLocationAndRotation(Position, FRotator(Pitch, Yaw, 0.0));
    Letters.SetHorizontalAlignment(EHTA_Center);
    Letters.SetVerticalAlignment(EVRTA_TextCenter);
    Letters.SetTextRenderColor(FColor::FromHex(Color));
    Letters.SetWorldSize(Size);
    Letters.SetText(FText::FromString(Message));
    Letters.SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Letters.SetCastShadow(false);
    Letters.RegisterComponent();
}

struct FMasonry
{
    TArray<FVector> Vertices;
    TArray<FVector> Normals;
    TArray<int32> Triangles;

    void Solid(const FVector (&Corners)[8])
    {
        static constexpr int32 Faces[][4] = {
            {0, 1, 2, 3}, {4, 5, 6, 7}, {0, 1, 5, 4},
            {1, 2, 6, 5}, {2, 3, 7, 6}, {3, 0, 4, 7},
        };
        FVector Center = FVector::ZeroVector;
        for (const auto& Corner : Corners)
        {
            Center += Corner;
        }
        Center *= 0.125;
        for (const auto& Face : Faces)
        {
            const FVector A = Corners[Face[0]];
            const FVector B = Corners[Face[1]];
            const FVector C = Corners[Face[2]];
            const FVector D = Corners[Face[3]];
            FVector Normal = FVector::CrossProduct(C - A, B - A).GetSafeNormal();
            const bool bReverse = FVector::DotProduct(Normal, (A + B + C + D) * 0.25 - Center) < 0.0;
            const int32 Base = Vertices.Num();
            Vertices.Append({A, B, C, D});
            if (bReverse)
            {
                Normal = -Normal;
                Triangles.Append({Base, Base + 2, Base + 1, Base, Base + 3, Base + 2});
            }
            else
            {
                Triangles.Append({Base, Base + 1, Base + 2, Base, Base + 2, Base + 3});
            }
            Normals.Append({Normal, Normal, Normal, Normal});
        }
    }

    void AddButtress(double X, double Y, double Width, double Depth, double Height, double Lean)
    {
        const double HalfX = Width * 0.5;
        const double HalfY = Depth * 0.5;
        const double UpperY = Y + Lean;
        const double UpperX = X + Width * 0.16;
        const double Crown = DeckTop + Height;
        const FVector Corners[] = {
            {X - HalfX, Y - HalfY, DeckTop}, {X + HalfX, Y - HalfY, DeckTop},
            {X + HalfX, Y + HalfY, DeckTop}, {X - HalfX, Y + HalfY, DeckTop},
            {UpperX - HalfX * 0.55, UpperY - HalfY * 0.64, Crown},
            {UpperX + HalfX * 0.55, UpperY - HalfY * 0.64, Crown},
            {UpperX + HalfX * 0.55, UpperY + HalfY * 0.64, Crown},
            {UpperX - HalfX * 0.55, UpperY + HalfY * 0.64, Crown},
        };
        Solid(Corners);
    }

    void Draw(AActor& Stage, const TCHAR* Name, UMaterialInterface& Material, const TCHAR* Color) const
    {
        auto& Mesh = AddPart<UProceduralMeshComponent>(Stage, Name);
        Mesh.SetCollisionProfileName(TEXT("BlockAll"));
        Mesh.SetGenerateOverlapEvents(false);
        Mesh.SetCanEverAffectNavigation(false);
        Mesh.bUseAsyncCooking = false;
        Mesh.bUseComplexAsSimpleCollision = true;
        Mesh.SetMaterial(0, Paint(Mesh, Material, Color, 1.0f));
        Mesh.CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, {}, {}, {}, true);
        Mesh.RegisterComponent();
    }
};

void AddObservatory(AActor& Stage, UInstancedStaticMeshComponent& Iron,
    UInstancedStaticMeshComponent& Coils, UInstancedStaticMeshComponent& Frames,
    UInstancedStaticMeshComponent& Cyan, UInstancedStaticMeshComponent& Ivory)
{
    // The instrument is behind the player-facing control mark and outside the flight corridor.
    constexpr double BayX = -350.0;
    constexpr double BayY = -1465.0;
    constexpr double ApertureX = -456.0;
    constexpr double ApertureZ = 471.0;
    Place(Iron, FVector(BayX, BayY, 76.0), FVector(496, 430, 102));
    Place(Coils, FVector(ApertureX + 15, BayY, 212), FVector(314, 314, 202));
    Place(Coils, FVector(ApertureX + 48, BayY, ApertureZ), FVector(330, 330, 85), FRotator(90, 0, 0));
    Place(Frames, FVector(-716, -1355, 93), FVector(155, 104, 135));
    Place(Frames, FVector(-734, -1334, 168), FVector(146, 128, 25), FRotator(14, 0, 0));
    Place(Cyan, FVector(-806, -1334, 165), FVector(8, 89, 4), FRotator(14, 0, 0));
    for (int32 Segment = 0; Segment < 24; ++Segment)
    {
        const double A = Segment * UE_DOUBLE_TWO_PI / 24.0;
        const double B = (Segment + 1) * UE_DOUBLE_TWO_PI / 24.0;
        const FVector Center(ApertureX, BayY, ApertureZ);
        const FVector P = Center + FVector(0, FMath::Cos(A) * 222, FMath::Sin(A) * 222);
        const FVector Q = Center + FVector(0, FMath::Cos(B) * 222, FMath::Sin(B) * 222);
        Beam(Frames, P, Q, 48, 31);
        Beam(Cyan, P + FVector(-17, 0, 0), Q + FVector(-17, 0, 0), 8, 7);
        if (Segment % 4 == 0)
        {
            const FVector Wider = Center + FVector(0, FMath::Cos(A) * 251, FMath::Sin(A) * 251);
            Beam(Ivory, P + FVector(-10, 0, 0), Wider + FVector(-10, 0, 0), 15, 12);
        }
    }
    Label(Stage, TEXT("ObservatorySign"), TEXT("OBSERVATORY / E"), FVector(-672, -1271, 272), 31,
        TEXT("CFF6F7"), 161.0);
    Label(Stage, TEXT("ObservatoryTile"), TEXT("OBSERVATION MARK"), FVector(-630, LaneY, 26.4), 18,
        TEXT("F4F3ED"), 180.0, 90.0);
}
}

void BuildRiverlightMoonBaseScene(UWorld& World, const FVector& MoonOrigin)
{
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    auto* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Cube || !Cylinder || !Material)
    {
        return;
    }
    auto* Stage = World.SpawnActor<AActor>();
    if (!Stage)
    {
        return;
    }
    Stage->Tags.Add(TEXT("RiverlightMoonBase"));
    auto* Root = NewObject<USceneComponent>(Stage, TEXT("MoonBaseFrame"));
    Stage->SetRootComponent(Root);
    Root->SetMobility(EComponentMobility::Static);
    Root->SetRelativeLocation(MoonOrigin);
    Root->RegisterComponent();

    auto* Glow = GEngine ? GEngine->EmissiveMeshMaterial.Get() : nullptr;
    UMaterialInterface& Emissive = Glow ? *Glow : *Material;
    auto& Slab = AddBatch(*Stage, TEXT("WalkableBastionSlab"), *Cube, *Material, TEXT("545866"), true);
    auto& Stone = AddBatch(*Stage, TEXT("SolidBasaltPlinths"), *Cube, *Material, TEXT("3E4551"), true);
    auto& Iron = AddBatch(*Stage, TEXT("BrushedStructuralAlloy"), *Cube, *Material, TEXT("444C59"));
    auto& Frames = AddBatch(*Stage, TEXT("EquipmentSupports"), *Cube, *Material, TEXT("303644"));
    auto& Coils = AddBatch(*Stage, TEXT("ApertureAndPowerCouplings"), *Cylinder, *Material, TEXT("575A67"));
    auto& Panels = AddBatch(*Stage, TEXT("DeckPanels"), *Cube, *Material, TEXT("606979"));
    auto& Ivory = AddBatch(*Stage, TEXT("IvoryWayfinding"), *Cube, *Material, TEXT("DAC7AD"));
    auto& Cyan = AddBatch(*Stage, TEXT("CyanFittedNeon"), *Cube, Emissive, TEXT("54DDFF"), false, Glow ? 1720.0f : 1.0f);
    auto& Amber = AddBatch(*Stage, TEXT("AmberBerthInlay"), *Cube, Emissive, TEXT("FFC487"), false, Glow ? 1270.0f : 1.0f);

    constexpr double SlabBottom = -120.0;
    Place(Slab, FVector(-560, -1095, (DeckTop + SlabBottom) * 0.5), FVector(2380, 1410, DeckTop - SlabBottom));
    for (double Y : {-1380.0, -720.0})
    {
        for (int32 Section = 0; Section < 10; ++Section)
        {
            const double X = -1618.0 + Section * 224.0;
            Place(Panels, FVector(X, Y, 25.38), FVector(218, 168, 0.65));
        }
    }
    for (double Y : {LaneY - 185.0, LaneY + 185.0})
    {
        for (int32 Section = 0; Section < 17; ++Section)
        {
            const double X = -1650.0 + Section * 132.0;
            Place(Ivory, FVector(X, Y, 25.65), FVector(83, 6, 1.0));
            if (Section % 4 == 0)
            {
                Place(Cyan, FVector(X, Y, 25.92), FVector(47, 5, 0.52));
            }
        }
    }
    for (double Side : {-1.0, 1.0})
    {
        for (double X : {-774.0, -492.0})
        {
            const double Y = LaneY + 117.0 * Side;
            Place(Cyan, FVector(X, Y, 25.78), FVector(38, 7, 1.15));
            Place(Cyan, FVector(X, Y - 19.0 * Side, 25.80), FVector(6, 39, 1.15));
        }
    }

    FMasonry Ramp;
    const double RampWest = BerthPathX - BerthRampWidth * 0.5;
    const double RampEast = BerthPathX + BerthRampWidth * 0.5;
    const FVector RampCorners[] = {
        {RampWest, NorthEdge - 2, -35}, {RampEast, NorthEdge - 2, -35},
        {RampEast, -205, -35}, {RampWest, -205, -35},
        {RampWest, NorthEdge - 2, DeckTop}, {RampEast, NorthEdge - 2, DeckTop},
        {RampEast, -205, 0}, {RampWest, -205, 0},
    };
    Ramp.Solid(RampCorners);
    Ramp.Draw(*Stage, TEXT("WalkableBerthRamp"), *Material, TEXT("686A78"));
    for (double Side : {-1.0, 1.0})
    {
        const double X = BerthPathX + 186.0 * Side;
        Beam(Amber, FVector(X, NorthEdge, DeckTop + 1.4), FVector(X, -207, 1.5), 6.5, 0.8);
        Place(Amber, FVector(X, -504, DeckTop + 1.1), FVector(6.5, 214, 0.8));
    }

    FMasonry Buttresses;
    constexpr double Spines[][5] = {
        {-1500, -1616, 373, 286, 810}, {-104, -1655, 355, 255, 1010}, {419, -1598, 283, 270, 643},
        {-1560, -568, 305, 262, 720}, {-1030, -569, 320, 275, 885}, {425, -537, 245, 225, 875},
    };
    for (const auto& Spine : Spines)
    {
        const double X = Spine[0], Y = Spine[1], Width = Spine[2], Depth = Spine[3], Height = Spine[4];
        const double Out = Y < LaneY ? -1.0 : 1.0;
        const double Lean = Out * 40.0;
        Buttresses.AddButtress(X, Y, Width, Depth, Height, Lean);
        const double NearY = Y - Out * Depth * 0.5;
        const double TowardTopY = Y + Lean - Out * Depth * 0.32;
        const FVector Foot(X - Width * 0.36, NearY - 2.0 * Out, DeckTop + 81.0);
        const FVector Crown(X - Width * 0.04, TowardTopY - 4.0 * Out, DeckTop + Height - 69.0);
        Beam(Frames, Foot, Crown, 35, 16);
        Beam(Cyan, Foot - FVector(0, Out * 9.0, 0), Crown - FVector(0, Out * 9.0, 0), 10, 5);
        Place(Ivory, FVector(X + Width * 0.03, TowardTopY - Out * 7.0, DeckTop + Height - 57.0),
            FVector(81, 22, 12));
    }
    Buttresses.Draw(*Stage, TEXT("FacetedBasaltButtresses"), *Material, TEXT("444D5D"));

    // The low wall ends well outside the straight berth transfer from the central lane.
    Place(Stone, FVector(-1204, -414, 56), FVector(1038, 47, 62));
    Place(Stone, FVector(234, -414, 56), FVector(768, 47, 62));
    Place(Stone, FVector(-566, -1775, 56), FVector(2311, 44, 62));
    Place(Cyan, FVector(-1204, -414, 87.8), FVector(1034, 5, 2.3));
    Place(Cyan, FVector(234, -414, 87.8), FVector(764, 5, 2.3));
    Place(Cyan, FVector(-566, -1775, 87.8), FVector(2307, 5, 2.3));

    AddObservatory(*Stage, Iron, Coils, Frames, Cyan, Ivory);
    Place(Stone, FVector(-598, -1493, 51.0), FVector(302, 397, 51.5));
    Place(Stone, FVector(215, -717, 68.4), FVector(425, 251, 86.8));
    for (double Y : {-789.0, -717.0, -645.0})
    {
        Place(Coils, FVector(226, Y, 170), FVector(59, 59, 117));
        Place(Frames, FVector(183, Y, 221), FVector(93, 58, 29));
        Place(Cyan, FVector(135, Y, 220), FVector(5, 34, 10));
    }
    for (double Y : {-901.0, -514.0})
    {
        Place(Stone, FVector(214, Y, 237.5), FVector(62, 28, 425));
    }
    Place(Iron, FVector(200, -707, 477), FVector(43, 433, 102));
    Place(Frames, FVector(182, -707, 477), FVector(12, 412, 83));
    Place(Amber, FVector(174, -707, 433.1), FVector(3, 412, 3));
    Label(*Stage, TEXT("StationTitle"), TEXT("LUNAR BASTION"), FVector(173, -707, 480), 45, TEXT("D5F5FF"));
    Place(Iron, FVector(3, -724, 140.5), FVector(11, 188, 58));
    Label(*Stage, TEXT("ServiceSign"), TEXT("SUIT SERVICE"), FVector(-5, -724, 142), 19, TEXT("FFD4A9"));
    Label(*Stage, TEXT("BerthSign"), TEXT("KESTREL BERTH"), FVector(-431, -433, 26.8), 17, TEXT("F4E0AD"), 90.0, 90.0);

    const int32 Instances = Slab.GetInstanceCount() + Stone.GetInstanceCount() + Iron.GetInstanceCount()
        + Frames.GetInstanceCount() + Coils.GetInstanceCount() + Panels.GetInstanceCount() + Ivory.GetInstanceCount()
        + Cyan.GetInstanceCount() + Amber.GetInstanceCount();
    UE_LOG(LogRiverlightMoonBase, Display,
        TEXT("[RiverlightMoonBaseScene] event=ready origin=%s slab_x_cm=2380 slab_y_cm=1410 floor_z_cm=25 ramp_width_cm=430 geometry_triangles=%d instances=%d"),
        *MoonOrigin.ToCompactString(), (Ramp.Triangles.Num() + Buttresses.Triangles.Num()) / 3, Instances);
}
