#include "RiverlightLunarScene.h"
#include "RiverlightLunarDust.h"
#include "RiverlightLunarPursuitTerrain.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/RandomStream.h"
#include "ProceduralMeshComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightLunarScene, Log, All);

namespace
{
namespace Pursuit = RiverlightLunarPursuitTerrain;
constexpr double MinX = -12000.0;
constexpr double MaxX = 14500.0;
constexpr double HalfY = 8250.0;
constexpr double CellCm = 250.0;
constexpr double CourtHalfLengthCm = 610.0;
constexpr double CourtHalfWidthCm = 570.0;

double CraterHeight(double X, double Y, const FVector2D& Center, double Radius, double Depth, double Rim)
{
    const double RadiusFraction = FVector2D::Distance(FVector2D(X, Y), Center) / Radius;
    const double Bowl = 1.0 - FMath::SmoothStep(0.20, 0.98, RadiusFraction);
    const double Edge = 1.0 - FMath::SmoothStep(0.02, 0.23, FMath::Abs(RadiusFraction - 1.0));
    return -Depth * Bowl + Rim * Edge;
}

double GroundHeight(double X, double Y, bool bCombatCourt = false, bool bPursuit = false)
{
    const double Waves = 45.0 * FMath::Sin(X * 0.0018 + Y * 0.0011)
        + 33.0 * FMath::Cos(Y * 0.0024 - X * 0.00065)
        + 12.0 * FMath::Sin(X * 0.0043 - Y * 0.0036);
    const double Craters = CraterHeight(X, Y, FVector2D(2850, -2180), 1430, 376, 177)
        + CraterHeight(X, Y, FVector2D(6150, 2820), 2350, 570, 229)
        + CraterHeight(X, Y, FVector2D(-4550, 3410), 1230, 265, 132);
    const double RunwayEnd = FMath::SmoothStep(1250.0, 3200.0, X);
    const double RunwaySide = FMath::SmoothStep(1000.0, 1825.0, FMath::Abs(Y));
    const double NaturalRelief = (Waves + Craters) * FMath::Max(RunwayEnd, RunwaySide);
    if (bPursuit && X >= Pursuit::WestCm)
    {
        return Pursuit::HeightAt(X, Y);
    }
    if (!bCombatCourt)
    {
        return NaturalRelief;
    }
    const FVector& Court = RiverlightLunarScene::CourtCenter;
    // Leave at least one full row of flat collision vertices outside the paint.
    const double End = FMath::SmoothStep(850.0, 1420.0, FMath::Abs(X - Court.X));
    const double Side = FMath::SmoothStep(725.0, 1240.0, FMath::Abs(Y - Court.Y));
    const double CourtRelief = FMath::Lerp(Court.Z, NaturalRelief, FMath::Max(End, Side));
    if (bPursuit)
    {
        const double Distance = FVector2D::Distance(FVector2D(X, Y), FVector2D(Pursuit::StartMark));
        return FMath::Lerp(Pursuit::StartMark.Z, CourtRelief, FMath::SmoothStep(390.0, 645.0, Distance));
    }
    return CourtRelief;
}

UMaterialInstanceDynamic* Tint(UObject& Owner, UMaterialInterface& Source, const TCHAR* Hex, float Roughness, float Strength = 1.0f)
{
    auto* Material = UMaterialInstanceDynamic::Create(&Source, &Owner);
    FLinearColor Color = FLinearColor::FromSRGBColor(FColor::FromHex(Hex)) * Strength;
    Color.A = 1.0f;
    Material->SetVectorParameterValue(TEXT("Color"), Color);
    Material->SetScalarParameterValue(TEXT("Roughness"), Roughness);
    return Material;
}

template<typename T>
T& Part(AActor& Stage, const TCHAR* Name)
{
    auto* Component = NewObject<T>(&Stage, FName(Name));
    Stage.AddInstanceComponent(Component);
    Component->SetupAttachment(Stage.GetRootComponent());
    Component->SetMobility(EComponentMobility::Static);
    return *Component;
}

UInstancedStaticMeshComponent& Batch(AActor& Stage, const TCHAR* Name, UStaticMesh& Shape,
    UMaterialInterface& Material, const TCHAR* Hex, bool bShadows = false, float Strength = 1.0f)
{
    auto& Batch = Part<UInstancedStaticMeshComponent>(Stage, Name);
    Batch.SetStaticMesh(&Shape);
    Batch.SetCollisionProfileName(TEXT("NoCollision"));
    Batch.SetGenerateOverlapEvents(false);
    Batch.SetCanEverAffectNavigation(false);
    Batch.SetCastShadow(bShadows);
    Batch.SetMaterial(0, Tint(Batch, Material, Hex, 0.87f, Strength));
    Batch.RegisterComponent();
    return Batch;
}

void Place(UInstancedStaticMeshComponent& Batch, const FVector& Center, const FVector& Dimensions,
    const FRotator& Rotation = FRotator::ZeroRotator, bool bInclude = true)
{
    if (bInclude)
    {
        Batch.AddInstance(FTransform(Rotation, Center, Dimensions / 100.0));
    }
}

struct FSurface
{
    TArray<FVector> Positions;
    TArray<FVector> Normals;
    TArray<int32> Indices;

    void Triangle(const FVector& A, const FVector& B, const FVector& C, const FVector& Facing)
    {
        const int32 Index = Positions.Num();
        Positions.Append({A, B, C});
        if (FVector::DotProduct(FVector::CrossProduct(C - A, B - A), Facing) >= 0.0)
        {
            Indices.Append({Index, Index + 1, Index + 2});
        }
        else
        {
            Indices.Append({Index, Index + 2, Index + 1});
        }
        Normals.Append({Facing, Facing, Facing});
    }

    void Face(const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FVector& Facing)
    {
        const int32 Index = Positions.Num();
        Positions.Append({A, B, C, D});
        if (FVector::DotProduct(FVector::CrossProduct(C - A, B - A), Facing) >= 0.0)
        {
            Indices.Append({Index, Index + 1, Index + 2, Index, Index + 2, Index + 3});
        }
        else
        {
            Indices.Append({Index, Index + 2, Index + 1, Index, Index + 3, Index + 2});
        }
        Normals.Append({Facing, Facing, Facing, Facing});
    }

    void Draw(UProceduralMeshComponent& Mesh, int32 Section, UMaterialInterface& Material, const TCHAR* Color,
        bool bCollision = false, float Strength = 1.0f, UMaterialInterface* Authored = nullptr) const
    {
        Mesh.SetMaterial(Section, Authored ? Authored : Tint(Mesh, Material, Color, 0.93f, Strength));
        Mesh.CreateMeshSection_LinearColor(Section, Positions, Indices, Normals, {}, {}, {}, bCollision);
    }
};

void SurfaceSettings(UProceduralMeshComponent& Surface, bool bCollides)
{
    Surface.SetCollisionProfileName(bCollides ? TEXT("BlockAll") : TEXT("NoCollision"));
    Surface.SetGenerateOverlapEvents(false);
    Surface.SetCanEverAffectNavigation(false);
    Surface.bUseAsyncCooking = false;
}

FSurface GroundGrid(double West, double East, double South, double North, double Spacing,
    bool bCombatCourt, bool bPursuit, double VisualOffset = 0.0)
{
    const int32 Columns = FMath::CeilToInt((East - West) / Spacing) + 1;
    const int32 Rows = FMath::CeilToInt((North - South) / Spacing) + 1;
    FSurface Regolith;
    Regolith.Positions.Reserve(Columns * Rows);
    Regolith.Normals.Reserve(Columns * Rows);
    Regolith.Indices.Reserve(6 * (Columns - 1) * (Rows - 1));
    for (int32 Row = 0; Row < Rows; ++Row)
    {
        const double Y = FMath::Min(South + Row * Spacing, North);
        for (int32 Column = 0; Column < Columns; ++Column)
        {
            const double X = FMath::Min(West + Column * Spacing, East);
            Regolith.Positions.Emplace(X, Y, GroundHeight(X, Y, bCombatCourt, bPursuit) + VisualOffset);
            const double RiseX = (GroundHeight(X + 25, Y, bCombatCourt, bPursuit)
                - GroundHeight(X - 25, Y, bCombatCourt, bPursuit)) / 50.0;
            const double RiseY = (GroundHeight(X, Y + 25, bCombatCourt, bPursuit)
                - GroundHeight(X, Y - 25, bCombatCourt, bPursuit)) / 50.0;
            Regolith.Normals.Add(FVector(-RiseX, -RiseY, 1).GetSafeNormal());
            if (Row + 1 < Rows && Column + 1 < Columns)
            {
                const int32 A = Row * Columns + Column;
                const int32 B = A + Columns;
                Regolith.Indices.Append({A, B, A + 1, A + 1, B, B + 1});
            }
        }
    }

    return Regolith;
}

UMaterialInterface* LunarRegolithMaterial()
{
    return LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Riverlight/Art/Lunar/Materials/M_LunarRegolith.M_LunarRegolith"),
        nullptr, LOAD_NoWarn);
}

void ApplyLunarEjecta(UInstancedStaticMeshComponent& Batch)
{
    if (UStaticMesh* Rock = LoadObject<UStaticMesh>(nullptr,
        TEXT("/Game/Riverlight/Art/Lunar/Meshes/SM_LunarEjecta.SM_LunarEjecta"), nullptr, LOAD_NoWarn))
    {
        Batch.SetStaticMesh(Rock);
        if (UMaterialInterface* Surface = LunarRegolithMaterial())
        {
            Batch.SetMaterial(0, Surface);
        }
    }
}

int32 DrawGround(AActor& Stage, UMaterialInterface& Material, const TCHAR* Name,
    const FSurface& Ground, const TCHAR* Color, bool bCollision)
{
    auto& Mesh = Part<UProceduralMeshComponent>(Stage, Name);
    SurfaceSettings(Mesh, bCollision);
    Mesh.bUseComplexAsSimpleCollision = bCollision;
    if (bCollision && FName(Name) == FName(TEXT("LunarRegolithCollision")))
    {
        Mesh.ComponentTags.Add(TEXT("RiverlightLunarDustTerrain"));
    }
    Ground.Draw(Mesh, 0, Material, Color, bCollision, 1.0f, LunarRegolithMaterial());
    Mesh.RegisterComponent();
    return Ground.Indices.Num() / 3;
}

int32 BuildTerrain(AActor& Stage, UMaterialInterface& Material, bool bCombatCourt, bool bPursuit)
{
    const double ResidentEast = bPursuit ? Pursuit::WestCm : MaxX;
    return DrawGround(Stage, Material, TEXT("LunarRegolithCollision"),
        GroundGrid(MinX, ResidentEast, -HalfY, HalfY, CellCm, bCombatCourt, bPursuit),
        TEXT("8A8A92"), true);
}

void BuildBeyondRidges(AActor& Stage, UMaterialInterface& Material, bool bPursuit)
{
    FSurface Outer;
    constexpr int32 Sectors = 72;
    constexpr int32 Bands = 5;
    const auto Point = [bPursuit](int32 Sector, int32 Band)
    {
        const double Angle = UE_DOUBLE_TWO_PI * Sector / Sectors;
        const double Cos = FMath::Cos(Angle);
        const double Sin = FMath::Sin(Angle);
        const double East = bPursuit ? Pursuit::EastCm : MaxX;
        const double XEdge = (Cos >= 0.0 ? East : -MinX) / FMath::Max(0.001, FMath::Abs(Cos));
        const double YEdge = HalfY / FMath::Max(0.001, FMath::Abs(Sin));
        const double Inner = FMath::Min(XEdge, YEdge) - 125.0;
        const double T = static_cast<double>(Band) / Bands;
        const double Radius = FMath::Lerp(Inner, 133000.0, T);
        const double Ridge = 1850.0 * (0.53 + 0.26 * FMath::Cos(Angle * 7.0 + 1.0)
            + 0.16 * FMath::Sin(Angle * 21.0)) * FMath::Sin(T * UE_DOUBLE_PI);
        const double X = Cos * Radius;
        const double Y = Sin * Radius;
        // Sink the inside horizon edge beneath the low detail pursuit mesh so the layers overlap.
        const double BaseOffset = bPursuit && X > Pursuit::WestCm ? (Band == 0 ? -425.0 : -160.0) : -19.0;
        return FVector(X, Y, GroundHeight(X, Y, bPursuit, bPursuit) + Ridge - T * 2450.0 + BaseOffset);
    };
    for (int32 Band = 0; Band < Bands; ++Band)
    {
        for (int32 Sector = 0; Sector < Sectors; ++Sector)
        {
            FSurface& Surface = Outer;
            Surface.Face(Point(Sector, Band), Point(Sector + 1, Band),
                Point(Sector + 1, Band + 1), Point(Sector, Band + 1), FVector::UpVector);
        }
    }
    auto& Horizon = Part<UProceduralMeshComponent>(Stage, TEXT("DistantCraterRidges"));
    SurfaceSettings(Horizon, false);
    Outer.Draw(Horizon, 0, Material, TEXT("747782"), false, 1.0f, LunarRegolithMaterial());
    Horizon.RegisterComponent();
}

void SurveyPad(AActor& Stage, UStaticMesh& Cube, UStaticMesh& Cylinder, UMaterialInterface& Material,
    UMaterialInterface& Emissive)
{
    auto& Base = Batch(Stage, TEXT("LandingPadSurfaceMarks"), Cylinder, Material, TEXT("555A65"));
    auto& Mark = Batch(Stage, TEXT("LandingGuides"), Cube, Material, TEXT("E4CA99"));
    auto& Housing = Batch(Stage, TEXT("LandingLampHousings"), Cube, Material, TEXT("343D48"), true);
    auto& Light = Batch(Stage, TEXT("LandingLamps"), Cylinder, Emissive, TEXT("8ED9DB"), false, 3400.0f);
    auto& Workbench = Batch(Stage, TEXT("SurveyEquipment"), Cube, Material, TEXT("728487"), true);
    auto& WarmTrim = Batch(Stage, TEXT("SurveyOrangeFrames"), Cube, Material, TEXT("C88E62"), true);
    auto& White = Batch(Stage, TEXT("SurveyPaleParts"), Cube, Material, TEXT("BCBEC3"), true);
    Place(Base, FVector(0, 0, 0.40), FVector(RiverlightLunarScene::LandingPadDiameterCm, RiverlightLunarScene::LandingPadDiameterCm, 0.85));
    Place(Base, RiverlightLunarScene::SurveyPlateCenter + FVector(0, 0, 0.91), FVector(RiverlightLunarScene::SurveyPlateDiameterCm, RiverlightLunarScene::SurveyPlateDiameterCm, 0.83));
    // The visual cradle supports the hull at the transform used for docking.
    for (double Side : {-1.0, 1.0})
    {
        Place(Housing, FVector(-67, Side * 43, 6.0), FVector(81, 65, 12));
        Place(Workbench, FVector(-67, Side * 43, 63.0), FVector(36, 34, 114));
        Place(WarmTrim, FVector(-67, Side * 43, 125.0), FVector(57, 44, 10));
    }
    Place(Housing, FVector(72, 0, 6.0), FVector(76, 56, 12));
    Place(Workbench, FVector(72, 0, 70.0), FVector(39, 32, 128));
    Place(WarmTrim, FVector(72, 0, 139.0), FVector(66, 48, 11));

    for (int32 Segment = 0; Segment < 16; ++Segment)
    {
        const double Degrees = Segment * 22.5;
        const double Angle = FMath::DegreesToRadians(Degrees);
        Place(Mark, FVector(360 * FMath::Cos(Angle), 360 * FMath::Sin(Angle), 1.55),
            FVector(112, 11, 0.59), FRotator(0, Degrees + 90.0, 0));
    }
    for (double Side : {-1.0, 1.0})
    {
        for (double X : {-1090.0, -650.0, 635.0})
        {
            const double Y = Side * 560.0;
            Place(Housing, FVector(X, Y, 5.0), FVector(60, 60, 10));
            Place(Workbench, FVector(X, Y, 25.0), FVector(15, 19, 39));
            Place(Light, FVector(X, Y, 49.0), FVector(34, 34, 12));
        }
        Place(Mark, FVector(160, 350 + Side * 58, 2.0), FVector(59, 5, 0.60));
    }
    for (double X : {-388.0, -255.0, -120.0, 10.0, 300.0, 448.0})
    {
        for (double Side : {-1.0, 1.0})
        {
            Place(Mark, FVector(X, 350 + Side * 11.0, 1.8), FVector(33, 4, 0.60),
                FRotator(0, Side * -35.0, 0));
        }
    }

    Place(Housing, FVector(215, 553, 17), FVector(125, 72, 34));
    Place(Workbench, FVector(215, 553, 66), FVector(103, 57, 72));
    Place(WarmTrim, FVector(215, 553, 95), FVector(114, 61, 15));
    Place(White, FVector(202, 553, 111), FVector(79, 50, 10), FRotator(9, 0, 0));
    Place(Light, FVector(195, 553, 119), FVector(16, 16, 4));
    Place(Workbench, FVector(282, 639, 62), FVector(13, 13, 124));
    Place(WarmTrim, FVector(282, 639, 121), FVector(24, 23, 13));
    Place(White, FVector(282, 639, 137), FVector(8, 41, 31), FRotator(0, 5, 0));

    // Storage and an elevated antenna frame the on-foot view behind the station.
    Place(Housing, FVector(892, 837, 14), FVector(280, 252, 28));
    Place(White, FVector(900, 846, 106), FVector(216, 185, 161));
    Place(Workbench, FVector(779, 849, 109), FVector(36, 141, 116));
    Place(WarmTrim, FVector(882, 846, 179), FVector(240, 197, 23));
    Place(WarmTrim, FVector(767, 862, 118), FVector(9, 41, 78));
    Place(Housing, FVector(943, 886, 243), FVector(12, 12, 151));
    Place(White, FVector(943, 886, 302), FVector(11, 108, 24), FRotator(19, -22, -16));
    Place(Light, FVector(943, 886, 326), FVector(18, 18, 10));
    Place(Workbench, FVector(863, -662, 47), FVector(171, 148, 91));
    Place(WarmTrim, FVector(851, -664, 91), FVector(161, 153, 16));
    Place(White, FVector(782, -664, 49), FVector(31, 131, 63));

    auto& Name = Part<UTextRenderComponent>(Stage, TEXT("LunarSurveyLabel"));
    Name.SetRelativeLocation(FVector(160, 552, 78));
    Name.SetRelativeRotation(FRotator(0, 180, 0));
    Name.SetHorizontalAlignment(EHTA_Center);
    Name.SetVerticalAlignment(EVRTA_TextCenter);
    Name.SetText(NSLOCTEXT("RiverlightLunar", "Survey", "SURVEY"));
    Name.SetTextRenderColor(FColor(235, 235, 215));
    Name.SetWorldSize(16.0f);
    Name.SetCastShadow(false);
    Name.SetCanEverAffectNavigation(false);
    Name.RegisterComponent();
}

void BuildCombatCourt(AActor& Stage, UStaticMesh& Cube, UMaterialInterface& Material,
    UMaterialInterface& Emissive)
{
    const FVector& Center = RiverlightLunarScene::CourtCenter;
    auto& Pavement = Batch(Stage, TEXT("LunarCourtMarkingSurface"), Cube, Material, TEXT("4F5562"));
    auto& Guide = Batch(Stage, TEXT("LunarCourtCoolMarkings"), Cube, Material, TEXT("8AC5C7"));
    auto& Approach = Batch(Stage, TEXT("LunarCourtWarmMarkings"), Cube, Material, TEXT("E9BD82"));
    auto& Frame = Batch(Stage, TEXT("LunarCourtBeaconFrames"), Cube, Material, TEXT("414952"), true);
    auto& Beacon = Batch(Stage, TEXT("LunarCourtBeaconLights"), Cube, Emissive, TEXT("8AD9DE"), false, 2550.0f);
    // Regolith supplies the collision. These thin instanced markings follow the level training footprint.
    Place(Pavement, Center + FVector(0, 0, 0.7), FVector(2 * CourtHalfLengthCm, 2 * CourtHalfWidthCm, 0.6));
    for (double XSign : {-1.0, 1.0})
    {
        for (double YSign : {-1.0, 1.0})
        {
            const FVector Corner = Center + FVector(XSign * 577.0, YSign * 537.0, 1.7);
            Place(Guide, Corner - FVector(XSign * 43.0, 0, 0), FVector(91, 9, 0.7));
            Place(Guide, Corner - FVector(0, YSign * 43.0, 0), FVector(9, 91, 0.7));
        }
    }
    for (int32 Mark = 0; Mark < 24; ++Mark)
    {
        const double Degrees = Mark * 15.0;
        const double Angle = FMath::DegreesToRadians(Degrees);
        const FVector Radial(FMath::Cos(Angle), FMath::Sin(Angle), 0);
        Place(Guide, Center + 218.0 * Radial + FVector(0, 0, 1.7),
            FVector(Mark % 6 ? 42 : 55, 5, 0.7), FRotator(0, Degrees + 90.0, 0));
    }
    Place(Guide, Center + FVector(0, 0, 1.7), FVector(83, 5, 0.7));
    Place(Guide, Center + FVector(0, 0, 1.7), FVector(5, 83, 0.7));
    const FVector& AirSpur = RiverlightLunarScene::CourtAirHome;
    for (double Side : {-1.0, 1.0})
    {
        Place(Approach, RiverlightLunarScene::CourtPilotStart + FVector(0, 51.0 * Side, 1.8), FVector(64, 7, 0.7));
        Place(Approach, RiverlightLunarScene::CourtRivalStart + FVector(0, 51.0 * Side, 1.8), FVector(64, 7, 0.7));
        Place(Guide, FVector(AirSpur.X, AirSpur.Y + 67.0 * Side, Center.Z + 1.8), FVector(35, 9, 0.7));
    }

    for (double X : {555.0, 658.0, 761.0, 889.0})
    {
        for (double Side : {-1.0, 1.0})
        {
            Place(Approach, FVector(X, Center.Y + Side * 12.0, 1.7), FVector(31, 4, 0.6),
                FRotator(0, Side * -37.0, 0));
        }
    }

    for (double Side : {-1.0, 1.0})
    {
        const FVector EndMark = Center + FVector(545, Side * 484, 0);
        Place(Frame, EndMark + FVector(0, 0, 4), FVector(68, 55, 8));
        Place(Frame, EndMark + FVector(0, 0, 56), FVector(22, 27, 106));
        Place(Beacon, EndMark + FVector(0, 0, 111), FVector(49, 40, 12));
        Place(Approach, EndMark + FVector(-25, 0, 2), FVector(96, 5, 0.8));
    }

    // The board is outside the painted bounds and faces pilots approaching from the survey strip.
    const FVector SignBase = Center + FVector(472, 631, 0);
    Place(Frame, SignBase + FVector(0, 0, 52), FVector(14, 14, 104));
    Place(Frame, SignBase + FVector(-3, 0, 101), FVector(10, 181, 44));
    auto& Name = Part<UTextRenderComponent>(Stage, TEXT("LunarCombatCourtLabel"));
    Name.SetRelativeLocation(SignBase + FVector(-9, 0, 100));
    Name.SetRelativeRotation(FRotator(0, 180, 0));
    Name.SetHorizontalAlignment(EHTA_Center);
    Name.SetVerticalAlignment(EVRTA_TextCenter);
    Name.SetText(NSLOCTEXT("RiverlightLunar", "LunarCombatCourt", "LUNAR SPAR / T"));
    Name.SetTextRenderColor(FColor(228, 236, 229));
    Name.SetWorldSize(13.0f);
    Name.SetCastShadow(false);
    Name.SetCanEverAffectNavigation(false);
    Name.RegisterComponent();
    UE_LOG(LogRiverlightLunarScene, Display, TEXT("[RiverlightLunarScene] event=combat_court_ready local_center=%s floor_z_cm=%.1f length_cm=%.0f width_cm=%.0f walk_strip_y_cm=%.0f"),
        *Center.ToCompactString(), Center.Z, CourtHalfLengthCm * 2.0, CourtHalfWidthCm * 2.0, Center.Y);
}

void PursuitGuideLabel(AActor& Stage, const TCHAR* Label, const FVector& Location, float Size)
{
    auto& Name = Part<UTextRenderComponent>(Stage, TEXT("LunarPursuitLabel"));
    Name.SetRelativeLocation(Location);
    Name.SetRelativeRotation(FRotator(0, 180, 0));
    Name.SetHorizontalAlignment(EHTA_Center);
    Name.SetVerticalAlignment(EVRTA_TextCenter);
    Name.SetText(FText::FromString(Label));
    Name.SetTextRenderColor(FColor(240, 237, 223));
    Name.SetWorldSize(Size);
    Name.SetCastShadow(false);
    Name.SetCanEverAffectNavigation(false);
    Name.RegisterComponent();
}

void StoneRing(FVector (&Ring)[8], const FVector& Center, const FVector2D& Half, double Chamfer)
{
    const FVector2D Outline[] = {
        {-Half.X, -Half.Y + Chamfer}, {-Half.X, Half.Y - Chamfer},
        {-Half.X + Chamfer, Half.Y}, {Half.X - Chamfer, Half.Y},
        {Half.X, Half.Y - Chamfer}, {Half.X, -Half.Y + Chamfer},
        {Half.X - Chamfer, -Half.Y}, {-Half.X + Chamfer, -Half.Y}
    };
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Outline); ++Index)
    {
        Ring[Index] = Center + FVector(Outline[Index].X, Outline[Index].Y, 0.0);
    }
}

void StoneBand(FSurface& Stone, const FVector& Bottom, double Height, const FVector2D& Foot,
    const FVector2D& Crown, double Chamfer, FSurface* Inlay = nullptr)
{
    FVector Lower[8];
    FVector Upper[8];
    const FVector Top = Bottom + FVector(0.0, 0.0, Height);
    StoneRing(Lower, Bottom, Foot, Chamfer);
    StoneRing(Upper, Top, Crown, Chamfer);
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Lower); ++Index)
    {
        const int32 Next = (Index + 1) % UE_ARRAY_COUNT(Lower);
        const FVector& A = Lower[Index];
        const FVector& B = Lower[Next];
        const FVector& C = Upper[Next];
        const FVector& D = Upper[Index];
        const FVector Facing = FVector::CrossProduct(D - A, B - A).GetSafeNormal();
        if (Inlay && (Index == 0 || Index == 4))
        {
            const FVector LowLeft = FMath::Lerp(A, B, 0.32);
            const FVector LowRight = FMath::Lerp(A, B, 0.68);
            const FVector HighLeft = FMath::Lerp(D, C, 0.32);
            const FVector HighRight = FMath::Lerp(D, C, 0.68);
            const FVector Across = (B - A).GetSafeNormal();
            const FVector Recess = -Facing * (Foot.X * 0.35);
            Stone.Face(A, LowLeft, HighLeft, D, Facing);
            Stone.Face(LowRight, B, C, HighRight, Facing);
            Stone.Face(LowLeft, LowLeft + Recess, HighLeft + Recess, HighLeft, Across);
            Stone.Face(LowRight + Recess, LowRight, HighRight, HighRight + Recess, -Across);
            Stone.Face(LowLeft, LowRight, LowRight + Recess, LowLeft + Recess, FVector::UpVector);
            Stone.Face(HighLeft + Recess, HighRight + Recess, HighRight, HighLeft, FVector::DownVector);
            Inlay->Face(LowLeft + Recess, LowRight + Recess, HighRight + Recess, HighLeft + Recess, Facing);
        }
        else
        {
            Stone.Face(A, B, C, D, Facing);
        }
        Stone.Triangle(Top, D, C, FVector::UpVector);
    }
}

struct FPursuitMasonry
{
    FSurface Foundation;
    FSurface Masonry;
    FSurface Inlay;

    void AddPillar(const FVector& Base, double Scale)
    {
        const FVector2D Stem = FVector2D(48.0, 54.0) * Scale;
        StoneBand(Foundation, Base + FVector(0, 0, -30.0 * Scale), 76.0 * Scale,
            FVector2D(110.0, 86.0) * Scale, FVector2D(88.0, 71.0) * Scale, 16.0 * Scale);
        StoneBand(Masonry, Base + FVector(0, 0, 46.0 * Scale), 65.0 * Scale,
            FVector2D(70.0, 65.0) * Scale, Stem, 14.0 * Scale);
        StoneBand(Masonry, Base + FVector(0, 0, 111.0 * Scale), 242.0 * Scale,
            Stem, Stem, 13.0 * Scale, &Inlay);
        StoneBand(Foundation, Base + FVector(0, 0, 353.0 * Scale), 30.0 * Scale,
            FVector2D(53.0, 60.0) * Scale, FVector2D(57.0, 65.0) * Scale, 14.0 * Scale);
        StoneBand(Masonry, Base + FVector(0, 0, 383.0 * Scale), 53.0 * Scale,
            FVector2D(57.0, 65.0) * Scale, FVector2D(33.0, 39.0) * Scale, 12.0 * Scale);
    }

    void Install(AActor& Stage, UMaterialInterface& Material, UMaterialInterface& Emissive,
        const TCHAR* Glow) const
    {
        auto& Mesh = Part<UProceduralMeshComponent>(Stage, TEXT("PursuitMasonry"));
        SurfaceSettings(Mesh, false);
        Foundation.Draw(Mesh, 0, Material, TEXT("373D46"));
        Masonry.Draw(Mesh, 1, Material, TEXT("50545F"));
        Inlay.Draw(Mesh, 2, Emissive, Glow, false, &Emissive != &Material ? 2200.0f : 1.0f);
        Mesh.RegisterComponent();
    }
};

void BuildPursuitApproach(AActor& Stage, UStaticMesh& Cube, UMaterialInterface& Material,
    UMaterialInterface& Emissive)
{
    const FVector& Mark = Pursuit::StartMark;
    auto& Base = Batch(Stage, TEXT("PursuitApproachPaint"), Cube, Material, TEXT("444955"));
    auto& Trim = Batch(Stage, TEXT("PursuitApproachInlay"), Cube, Emissive, TEXT("FFC77D"), false,
        &Emissive != &Material ? 1350.0f : 1.0f);
    FPursuitMasonry Stone;
    Place(Base, Mark + FVector(0, 0, 1.0), FVector(238, 234, 1.2));
    for (double Side : {-1.0, 1.0})
    {
        Place(Trim, Mark + FVector(0, Side * 107.0, 1.9), FVector(207.0, 5.5, 0.45));
        Place(Trim, Mark + FVector(8.0, Side * 31.0, 1.9), FVector(64.0, 4.5, 0.45),
            FRotator(0, Side * -45.0, 0));
        Stone.AddPillar(Mark + FVector(132, Side * 154.0, 0.0), 0.55);
    }
    // The sign stays outboard of the center flight line.
    const FVector Sign = Mark + FVector(132.0, 277.0, 0.0);
    StoneBand(Stone.Foundation, Sign + FVector(0, 0, -18.0), 31.0, FVector2D(41.0, 102.0), FVector2D(34.0, 96.0), 10.0);
    StoneBand(Stone.Masonry, Sign + FVector(0, 0, 13.0), 120.0, FVector2D(34.0, 96.0), FVector2D(34.0, 96.0), 9.0);
    StoneBand(Stone.Foundation, Sign + FVector(0, 0, 133.0), 14.0, FVector2D(35.0, 98.0), FVector2D(28.0, 91.0), 9.0);
    PursuitGuideLabel(Stage, TEXT("RIDGE PURSUIT\nPRESS T"), Sign + FVector(-35.0, 0, 82.0), 23.0f);
    Stone.Install(Stage, Material, Emissive, TEXT("FFC77D"));
}

void BuildPursuitCellDetails(AActor& Stage, int32 Column, int32 Row,
    UStaticMesh& Cube, UStaticMesh& Sphere, UStaticMesh& Cylinder,
    UMaterialInterface& Material, UMaterialInterface& Emissive)
{
    const double West = Pursuit::WestCm + Column * Pursuit::CellLengthCm;
    const double South = Pursuit::SouthCm + Row * Pursuit::CellWidthCm;
    auto& Rocks = Batch(Stage, TEXT("PursuitRegolithRocks"), Sphere, Material, TEXT("64636F"), true);
    ApplyLunarEjecta(Rocks);
    FRandomStream Random(86453 + Column * 1329 + Row * 7717);
    for (int32 Index = 0; Index < 18; ++Index)
    {
        const double X = West + Random.FRandRange(240.0, Pursuit::CellLengthCm - 240.0);
        const double Y = South + Random.FRandRange(240.0, Pursuit::CellWidthCm - 240.0);
        if (FMath::Abs(Y - Pursuit::Recovery.Y) < 1440.0)
        {
            continue;
        }
        const double Width = Random.FRandRange(51.0, 350.0);
        const double Height = Width * Random.FRandRange(0.35, 0.78);
        Place(Rocks, FVector(X, Y, Pursuit::HeightAt(X, Y) + Height * 0.14),
            FVector(Width, Width * Random.FRandRange(0.60, 0.95), Height),
            FRotator(-12, Random.FRandRange(0.0, 360.0), 13));
    }
    if (Row != 1)
    {
        return;
    }

    const bool bRecovery = Column == Pursuit::ColumnCount - 1;
    const TCHAR* Names[] = {TEXT("FOOTHILLS"), TEXT("SADDLE"), TEXT("RIM"), TEXT("RECOVERY")};
    FPursuitMasonry Stone;
    const double GateX = West + 1020.0;
    for (double Side : {-1.0, 1.0})
    {
        const double Y = Pursuit::StartMark.Y + 522.0 * Side;
        const FVector Base(GateX, Y, Pursuit::HeightAt(GateX, Y));
        Stone.AddPillar(Base, 1.0);
        if (Side > 0.0)
        {
            const FVector Sign = Base + FVector(0.0, 171.0, 182.0);
            StoneBand(Stone.Foundation, Sign, 81.0, FVector2D(44.0, 128.0), FVector2D(44.0, 128.0), 12.0);
            PursuitGuideLabel(Stage, Names[Column], Sign + FVector(-45.0, 0.0, 41.0), 38.0f);
        }
        if (bRecovery)
        {
            const FVector Edge = Pursuit::Recovery + FVector(291.0, Side * 485.0, 0.0);
            Stone.AddPillar(FVector(Edge.X, Edge.Y, Pursuit::HeightAt(Edge.X, Edge.Y)), 0.44);
        }
    }
    Stone.Install(Stage, Material, Emissive, bRecovery ? TEXT("FFC77D") : TEXT("79E9F1"));
    if (!bRecovery)
    {
        return;
    }

    auto& Pad = Batch(Stage, TEXT("PursuitLandingPaint"), Cylinder, Material, TEXT("484D59"));
    auto& PadTrim = Batch(Stage, TEXT("PursuitLandingGuide"), Cube, Emissive, TEXT("FFC77D"), false,
        &Emissive != &Material ? 1250.0f : 1.0f);
    Place(Pad, Pursuit::Recovery + FVector(0, 0, 0.95), FVector(860.0, 860.0, 0.95));
    for (int32 Tick = 0; Tick < 20; ++Tick)
    {
        const double Yaw = Tick * 18.0;
        const double Angle = FMath::DegreesToRadians(Yaw);
        const FVector Offset(404.0 * FMath::Cos(Angle), 404.0 * FMath::Sin(Angle), 1.85);
        Place(PadTrim, Pursuit::Recovery + Offset, FVector(8.0, 71.0, 0.70), FRotator(0, Yaw, 0));
    }
    for (double Side : {-1.0, 1.0})
    {
        Place(PadTrim, Pursuit::Recovery + FVector(0, Side * 68.0, 1.85), FVector(216.0, 8.0, 0.70));
    }
    Place(PadTrim, Pursuit::Recovery + FVector(0, 0, 1.85), FVector(8.0, 138.0, 0.70));
}

void ScatterRocks(AActor& Stage, UStaticMesh& Sphere, UMaterialInterface& Material, bool bCombatCourt, bool bPursuit)
{
    auto& Dark = Batch(Stage, TEXT("DarkBasalt"), Sphere, Material, TEXT("5B5C67"), true);
    auto& Light = Batch(Stage, TEXT("PaleEjecta"), Sphere, Material, TEXT("A5A0A5"), true);
    ApplyLunarEjecta(Dark);
    ApplyLunarEjecta(Light);
    FRandomStream Random(420812);
    for (int32 Rock = 0; Rock < 112; ++Rock)
    {
        const double X = Random.FRandRange(-10700, 13400);
        const double Y = Random.FRandRange(-7400, 7400);
        if (FMath::Abs(Y) < 1180 && X < 1520)
        {
            continue;
        }
        const double Width = Random.FRandRange(44, 410);
        const double Height = Width * Random.FRandRange(0.30, 0.52);
        const FVector& Court = RiverlightLunarScene::CourtCenter;
        const bool bInCourt = bCombatCourt && FMath::Abs(X - Court.X) < CourtHalfLengthCm + 0.6 * Width
            && FMath::Abs(Y - Court.Y) < CourtHalfWidthCm + 0.6 * Width;
        // Consume the same seeded draws even when a rock is omitted from the court footprint.
        const bool bInPursuit = bPursuit && (X >= Pursuit::WestCm
            || FVector2D::Distance(FVector2D(X, Y), FVector2D(Pursuit::StartMark)) < 630.0);
        Place(Rock % 3 ? Dark : Light, FVector(X, Y, GroundHeight(X, Y, bCombatCourt, bPursuit) + Height * 0.23),
            FVector(Width, Width * Random.FRandRange(0.6, 0.99), Height),
            FRotator(Random.FRandRange(-10, 10), Random.FRandRange(0, 360), Random.FRandRange(-16, 16)), !bInCourt && !bInPursuit);
    }
}

void FallbackEarthrise(AActor& Stage, UMaterialInterface& Emissive, const FVector& EarthCenter, double EarthRadius)
{
    constexpr int32 Rows = 30;
    constexpr int32 Columns = 60;
    FSurface Patches[5];
    const auto SphereDirection = [](double Lat, double Lon)
    {
        return FVector(-FMath::Cos(Lat) * FMath::Cos(Lon), FMath::Cos(Lat) * FMath::Sin(Lon), FMath::Sin(Lat));
    };
    const auto Region = [](double Lat, double Lon)
    {
        const double PerturbedLon = Lon + 0.14 * FMath::Sin(8.2 * Lat + 1.9 * Lon);
        const double PerturbedLat = Lat + 0.12 * FMath::Sin(9.3 * Lon - 0.9 * Lat);
        const auto InOval = [&](double X, double Y, double RX, double RY)
        {
            return FMath::Square((PerturbedLon - X) / RX) + FMath::Square((PerturbedLat - Y) / RY) < 1.0;
        };
        if (FMath::Abs(Lat) > 1.20 + 0.08 * FMath::Sin(Lon * 6.0))
        {
            return 4;
        }
        const double Cloud = FMath::Sin(7.4 * Lat + 1.2 * FMath::Sin(3.5 * Lon))
            + 0.73 * FMath::Sin(5.6 * Lon - 3.2 * Lat);
        if (Cloud > 1.37)
        {
            return 3;
        }
        if (InOval(-0.65, 0.43, 0.48, 0.32) || InOval(-0.35, -0.24, 0.22, 0.42)
            || InOval(0.95, 0.54, 0.64, 0.32) || InOval(0.55, 0.02, 0.31, 0.43)
            || InOval(1.62, -0.44, 0.31, 0.21))
        {
            return 2;
        }
        return FMath::Abs(Lat) < 0.40 && FMath::Cos(Lon * 4.2 + Lat) > 0.23 ? 1 : 0;
    };

    for (int32 Row = 0; Row < Rows; ++Row)
    {
        const double LatA = FMath::Lerp(-1.5706, 1.5706, static_cast<double>(Row) / Rows);
        const double LatB = FMath::Lerp(-1.5706, 1.5706, static_cast<double>(Row + 1) / Rows);
        for (int32 Column = 0; Column < Columns; ++Column)
        {
            const double LonA = UE_DOUBLE_TWO_PI * Column / Columns - UE_DOUBLE_PI;
            const double LonB = UE_DOUBLE_TWO_PI * (Column + 1) / Columns - UE_DOUBLE_PI;
            const FVector EdgeA = SphereDirection(LatA, LonA);
            const FVector EdgeB = SphereDirection(LatA, LonB);
            const FVector EdgeC = SphereDirection(LatB, LonB);
            const FVector EdgeD = SphereDirection(LatB, LonA);
            const FVector Facing = (EdgeA + EdgeB + EdgeC + EdgeD).GetSafeNormal();
            Patches[Region(0.5 * (LatA + LatB), 0.5 * (LonA + LonB))].Face(
                EarthCenter + EarthRadius * EdgeA, EarthCenter + EarthRadius * EdgeB,
                EarthCenter + EarthRadius * EdgeC, EarthCenter + EarthRadius * EdgeD, Facing);
        }
    }
    auto& Earth = Part<UProceduralMeshComponent>(Stage, TEXT("LunarEarthrise"));
    SurfaceSettings(Earth, false);
    Earth.SetCastShadow(false);
    const TCHAR* Colors[] = {TEXT("32698C"), TEXT("5B92AD"), TEXT("647D61"), TEXT("BCDBE5"), TEXT("D5EAF7")};
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Colors); ++Index)
    {
        Patches[Index].Draw(Earth, Index, Emissive, Colors[Index], false, 3300.0f);
    }
    Earth.RegisterComponent();
}

void SkyArtwork(AActor& Stage, UStaticMesh& Sphere, UMaterialInterface& Emissive)
{
    const FVector EarthCenter(115000.0, 22000.0, 19800.0);
    constexpr double EarthRadius = 2030.0;
    if (UMaterialInterface* Map = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Riverlight/Art/Lunar/Materials/M_Earthrise.M_Earthrise"), nullptr, LOAD_NoWarn))
    {
        auto& Earth = Part<UStaticMeshComponent>(Stage, TEXT("LunarEarthrise"));
        Earth.SetStaticMesh(&Sphere);
        Earth.SetCollisionProfileName(TEXT("NoCollision"));
        Earth.SetGenerateOverlapEvents(false);
        Earth.SetCastShadow(false);
        Earth.SetRelativeLocation(EarthCenter);
        Earth.SetRelativeScale3D(FVector(EarthRadius / 50.0));
        Earth.SetMaterial(0, Map);
        Earth.RegisterComponent();
    }
    else
    {
        FallbackEarthrise(Stage, Emissive, EarthCenter, EarthRadius);
    }

    auto& Stars = Batch(Stage, TEXT("LunarSkyStars"), Sphere, Emissive, TEXT("AEC0D5"), false, 3100.0f);
    FRandomStream Random(709623);
    for (int32 Index = 0; Index < 116; ++Index)
    {
        const double Distance = 176000.0;
        const double Y = Random.FRandRange(-210000, 210000);
        const double Z = Random.FRandRange(6000, 122000);
        const double Size = Index % 16 == 0 ? 89.0 : Random.FRandRange(24, 49);
        Place(Stars, FVector(Distance, Y, Z), FVector(Size));
    }
}
}

double RiverlightLunarPursuitTerrain::HeightAt(double X, double Y)
{
    if (X < WestCm)
    {
        return GroundHeight(X, Y, true, true);
    }
    const double Run = X - WestCm;
    const double WestJoin = FMath::SmoothStep(0.0, 2350.0, Run);
    const double Undulation = 72.0 + 46.0 * FMath::Sin(Run * 0.00034 + Y * 0.00047)
        + 25.0 * FMath::Cos(Run * 0.0011 - Y * 0.0016);
    const double SaddleRise = 120.0 * FMath::Exp(-FMath::Square((X - Saddle.X + 0.28 * Y) / 1800.0));
    const double RetainingRise = 96.0 * FMath::SmoothStep(13800.0, Recovery.X, X);
    const double NorthRidge = 810.0 * (0.74 + 0.26 * FMath::Sin(Run * 0.00058 + 1.8))
        * FMath::Exp(-FMath::Square((Y - 4900.0 + 800.0 * FMath::Sin(Run * 0.00042)) / 1450.0));
    const double SouthRidge = 1180.0 * (0.75 + 0.25 * FMath::Sin(Run * 0.00037 - 1.1))
        * FMath::Exp(-FMath::Square((Y + 4350.0 + 1040.0 * FMath::Cos(Run * 0.00051)) / 1600.0));
    const double Bowls = CraterHeight(X, Y, FVector2D(8820.0, 3780.0), 1810.0, 420.0, 177.0)
        + CraterHeight(X, Y, FVector2D(15440.0, -4750.0), 2220.0, 544.0, 223.0)
        + CraterHeight(X, Y, FVector2D(21960.0, 5300.0), 1850.0, 485.0, 199.0);
    const double RidgeRelief = Undulation + SaddleRise + RetainingRise + NorthRidge + SouthRidge + Bowls;
    const double ShapedRelief = FMath::Lerp(GroundHeight(WestCm, Y, true), RidgeRelief, WestJoin);
    const double FromRecovery = FVector2D::Distance(FVector2D(X, Y), FVector2D(Recovery));
    return FMath::Lerp(Recovery.Z, ShapedRelief, FMath::SmoothStep(495.0, 1010.0, FromRecovery));
}

AActor* BuildRiverlightLunarScene(UWorld& World, const FVector& Origin, bool bCombatCourt, bool bPursuit, bool bSharedCrew)
{
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    auto* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    auto* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Cube || !Sphere || !Cylinder || !Material)
    {
        UE_LOG(LogRiverlightLunarScene, Error, TEXT("[RiverlightLunarScene] event=unavailable reason=basic_scene_assets"));
        return nullptr;
    }
    AActor* Stage = World.SpawnActor<AActor>(Origin, FRotator::ZeroRotator);
    if (Stage)
    {
        Stage->Tags.Add(TEXT("RiverlightLunarSurface"));
        auto* Root = NewObject<USceneComponent>(Stage, TEXT("LunarLocalFrame"));
        Stage->SetRootComponent(Root);
        Stage->AddInstanceComponent(Root);
        Root->SetMobility(EComponentMobility::Static);
        Root->SetRelativeLocation(Origin);
        Root->RegisterComponent();

        const int32 TerrainTriangles = BuildTerrain(*Stage, *Material, bCombatCourt, bPursuit);
        BuildBeyondRidges(*Stage, *Material, bPursuit);
        UMaterialInterface* Emissive = GEngine ? GEngine->EmissiveMeshMaterial.Get() : nullptr;
        SurveyPad(*Stage, *Cube, *Cylinder, *Material, Emissive ? *Emissive : *Material);
        if (bSharedCrew)
        {
            PursuitGuideLabel(*Stage, TEXT("GRAVITY SURVEY  /  E"), FVector(160, 551, 113), 19.0f);
            for (int32 Seat = 0; Seat < 2; ++Seat)
            {
                const double Y = Seat == 0 ? 295.0 : 405.0;
                auto& Label = Part<UTextRenderComponent>(*Stage, Seat == 0 ? TEXT("PilotLane") : TEXT("SystemsLane"));
                Label.SetRelativeLocation(FVector(-495, Y, 113));
                Label.SetHorizontalAlignment(EHTA_Center);
                Label.SetVerticalAlignment(EVRTA_TextCenter);
                Label.SetWorldSize(14.0f);
                Label.SetText(FText::FromString(Seat == 0 ? TEXT("PILOT\nB REBOARD") : TEXT("SYSTEMS\nB REBOARD")));
                Label.SetTextRenderColor(Seat == 0 ? FColor(143, 240, 216) : FColor(255, 204, 131));
                Label.SetCastShadow(false);
                Label.SetCanEverAffectNavigation(false);
                Label.RegisterComponent();
            }
        }
        if (bCombatCourt)
        {
            BuildCombatCourt(*Stage, *Cube, *Material, Emissive ? *Emissive : *Material);
        }
        if (bPursuit)
        {
            // A coarse color mesh keeps distant terrain visible after real cells release.
            DrawGround(*Stage, *Material, TEXT("PursuitDistantRegolith"),
                GroundGrid(Pursuit::WestCm - 180.0, Pursuit::EastCm, Pursuit::SouthCm, Pursuit::NorthCm,
                    1000.0, true, true, -225.0), TEXT("7C7B86"), false);
            BuildPursuitApproach(*Stage, *Cube, *Material, Emissive ? *Emissive : *Material);
        }
        if (!bSharedCrew && !bPursuit && World.GetNetMode() == NM_Standalone)
        {
            auto* Dust = NewObject<URiverlightLunarDust>(Stage, TEXT("LunarDust"));
            Stage->AddInstanceComponent(Dust);
            Dust->RegisterComponent();
        }
        ScatterRocks(*Stage, *Sphere, *Material, bCombatCourt, bPursuit);
        if (Emissive)
        {
            SkyArtwork(*Stage, *Sphere, *Emissive);
        }
        UE_LOG(LogRiverlightLunarScene, Display, TEXT("[RiverlightLunarScene] event=ready origin=%s terrain_triangles=%d pad_z_cm=0 approach_clear=1 walk_strip_y_cm=350 earthrise=%d"),
            *Origin.ToCompactString(), TerrainTriangles, Emissive != nullptr);
    }
    return Stage;
}

AActor* SpawnRiverlightLunarPursuitCell(UWorld& World, const FVector& Origin, int32 Column, int32 Row)
{
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    auto* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    auto* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Cube || !Sphere || !Cylinder || !Material)
    {
        UE_LOG(LogRiverlightLunarScene, Error, TEXT("[RiverlightLunarScene] event=pursuit_cell_unavailable col=%d row=%d"), Column, Row);
        return nullptr;
    }
    auto* Cell = World.SpawnActor<AActor>(Origin, FRotator::ZeroRotator);
    if (!Cell)
    {
        return nullptr;
    }
    Cell->Tags.Add(TEXT("RiverlightLunarPursuitCell"));
    auto* Root = NewObject<USceneComponent>(Cell, TEXT("LunarPursuitCellFrame"));
    Cell->SetRootComponent(Root);
    Cell->AddInstanceComponent(Root);
    Root->SetMobility(EComponentMobility::Static);
    Root->SetRelativeLocation(Origin);
    Root->RegisterComponent();

    const double West = Pursuit::WestCm + Column * Pursuit::CellLengthCm;
    const double South = Pursuit::SouthCm + Row * Pursuit::CellWidthCm;
    DrawGround(*Cell, *Material, TEXT("PursuitCellCollision"),
        GroundGrid(West, West + Pursuit::CellLengthCm, South, South + Pursuit::CellWidthCm,
            CellCm, true, true), TEXT("8A8A92"), true);
    UMaterialInterface* Emissive = GEngine ? GEngine->EmissiveMeshMaterial.Get() : nullptr;
    BuildPursuitCellDetails(*Cell, Column, Row, *Cube, *Sphere, *Cylinder, *Material,
        Emissive ? *Emissive : *Material);
    return Cell;
}
