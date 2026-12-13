#include "RiverlightMoonDomeScene.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RandomStream.h"
#include "ProceduralMeshComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightMoonDome, Log, All);

namespace
{
constexpr double DomeRadius = 3600000.0;
constexpr double DomeWest = -5000.0;
constexpr double Summit = 377600.0;
const FVector DomeCenter(DomeWest + DomeRadius, 0, 0);
const FVector MountainCenter(1710000, 435000, 0);

template <typename T>
T& Part(AActor& Stage, const TCHAR* Name)
{
    auto* Component = NewObject<T>(&Stage, FName(Name));
    Stage.AddInstanceComponent(Component);
    Component->SetupAttachment(Stage.GetRootComponent());
    Component->SetMobility(EComponentMobility::Static);
    Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Component->SetCanEverAffectNavigation(false);
    Component->SetGenerateOverlapEvents(false);
    return *Component;
}

UMaterialInstanceDynamic* Tint(UObject& Owner, UMaterialInterface& Material, const TCHAR* Hex, float Strength)
{
    auto* Instance = UMaterialInstanceDynamic::Create(&Material, &Owner);
    FLinearColor Color = FLinearColor::FromSRGBColor(FColor::FromHex(Hex)) * Strength;
    Color.A = 1.0f;
    Instance->SetVectorParameterValue(TEXT("Color"), Color);
    Instance->SetScalarParameterValue(TEXT("Roughness"), 0.92f);
    return Instance;
}

UInstancedStaticMeshComponent& Batch(AActor& Stage, const TCHAR* Name, UStaticMesh& Mesh,
    UMaterialInterface& Material, const TCHAR* Color, bool bShadows, float Strength = 1.0f)
{
    auto& Instances = Part<UInstancedStaticMeshComponent>(Stage, Name);
    Instances.SetStaticMesh(&Mesh);
    Instances.SetMaterial(0, Tint(Instances, Material, Color, Strength));
    Instances.SetCastShadow(bShadows);
    Instances.RegisterComponent();
    return Instances;
}

void Place(UInstancedStaticMeshComponent& Batch, const FVector& P, const FVector& Dimensions,
    const FRotator& Rotation = FRotator::ZeroRotator)
{
    Batch.AddInstance(FTransform(Rotation, P, Dimensions / 100.0));
}

struct FSurface
{
    TArray<FVector> Vertices;
    TArray<FVector> Normals;
    TArray<int32> Indices;

    void Add(const FVector& A, const FVector& B, const FVector& C, const FVector& D)
    {
        FVector Normal = FVector::CrossProduct(C - A, B - A).GetSafeNormal();
        if (Normal.IsNearlyZero())
        {
            Normal = FVector::CrossProduct(D - A, C - A).GetSafeNormal();
        }
        const int32 I = Vertices.Num();
        Vertices.Append({A, B, C, D});
        if (Normal.Z < 0)
        {
            Indices.Append({I, I + 2, I + 1, I, I + 3, I + 2});
            Normal = -Normal;
        }
        else
        {
            Indices.Append({I, I + 1, I + 2, I, I + 2, I + 3});
        }
        Normals.Append({Normal, Normal, Normal, Normal});
    }
};

template <int32 SectionCount>
void Draw(AActor& Stage, const TCHAR* Name, UMaterialInterface& Material,
    const FSurface (&Sections)[SectionCount], const TCHAR* const (&Colors)[SectionCount])
{
    auto& Mesh = Part<UProceduralMeshComponent>(Stage, Name);
    Mesh.SetCastShadow(false);
    for (int32 Index = 0; Index < SectionCount; ++Index)
    {
        const auto& Surface = Sections[Index];
        if (!Surface.Indices.IsEmpty())
        {
            Mesh.SetMaterial(Index, Tint(Mesh, Material, Colors[Index], 1.0f));
            Mesh.CreateMeshSection_LinearColor(Index, Surface.Vertices, Surface.Indices, Surface.Normals, {}, {}, {}, false);
        }
    }
    Mesh.RegisterComponent();
}

bool ExistingFloor(UWorld& World, const FVector& Origin, const FVector2D& XY, FVector& Point)
{
    const FVector Position = Origin + FVector(XY.X, XY.Y, 0);
    FHitResult Hit;
    if (!World.LineTraceSingleByChannel(Hit, Position + FVector(0, 0, 4000), Position - FVector(0, 0, 2500), ECC_Visibility))
    {
        return false;
    }
    Point = Hit.ImpactPoint - Origin;
    return true;
}

int32 BuildGarden(AActor& Stage, const FVector& Origin, UStaticMesh& Cylinder, UStaticMesh& Sphere, UMaterialInterface& Material)
{
    // This skin follows the resident collision grid rather than replacing the walking surface.
    constexpr int32 Columns = 43;
    constexpr int32 Rows = 23;
    constexpr double Step = 250.0;
    constexpr double West = -4750.0;
    constexpr double South = -7500.0;
    auto& World = *Stage.GetWorld();
    TArray<FVector> Vertices;
    TBitArray<> Grounded;
    Vertices.SetNum(Columns * Rows);
    Grounded.Init(false, Vertices.Num());
    for (int32 Row = 0; Row < Rows; ++Row)
    {
        for (int32 Column = 0; Column < Columns; ++Column)
        {
            const int32 I = Row * Columns + Column;
            Grounded[I] = ExistingFloor(World, Origin, FVector2D(West + Column * Step, South + Row * Step), Vertices[I]);
            if (Grounded[I])
            {
                Vertices[I].Z += 2.4;
            }
        }
    }
    FSurface Meadow[4];
    for (int32 Row = 0; Row + 1 < Rows; ++Row)
    {
        for (int32 Column = 0; Column + 1 < Columns; ++Column)
        {
            const int32 I = Row * Columns + Column;
            if (!Grounded[I] || !Grounded[I + 1] || !Grounded[I + Columns] || !Grounded[I + Columns + 1])
            {
                continue;
            }
            const FVector Mid = (Vertices[I] + Vertices[I + Columns + 1]) * 0.5;
            const double Edge = FMath::Square((Mid.X - 370.0) / 5450.0)
                + FMath::Square((Mid.Y + 4500.0) / 3175.0);
            if (Edge > 1.0 + 0.08 * FMath::Sin(Mid.Y * 0.0021))
            {
                continue;
            }
            const double PathY = -2800.0 - 312.0 * FMath::Sin(Mid.X * 0.00058);
            const double Patch = FMath::Sin(Mid.X * 0.0019 + Mid.Y * 0.0016) + 0.55 * FMath::Cos(Mid.Y * 0.0013);
            const int32 Band = FMath::Abs(Mid.Y - PathY) <= 152.0 ? 3 : Patch > 0.49 ? 2 : Patch < -0.52 ? 0 : 1;
            Meadow[Band].Add(Vertices[I], Vertices[I + Columns], Vertices[I + Columns + 1], Vertices[I + 1]);
        }
    }
    const TCHAR* Colors[] = {TEXT("3D653B"), TEXT("528647"), TEXT("6A9950"), TEXT("97856A")};
    Draw(Stage, TEXT("GreenMeadowOnRegolith"), Material, Meadow, Colors);

    auto& Trunks = Batch(Stage, TEXT("MeadowTrunks"), Cylinder, Material, TEXT("655148"), true);
    auto& Deep = Batch(Stage, TEXT("ForestShadeCrowns"), Sphere, Material, TEXT("2B613A"), true);
    auto& Fresh = Batch(Stage, TEXT("ForestLightCrowns"), Sphere, Material, TEXT("497E42"), true);
    auto& Light = Batch(Stage, TEXT("YoungLeaves"), Sphere, Material, TEXT("75A559"), true);
    auto& Blossoms = Batch(Stage, TEXT("MeadowFlowers"), Sphere, Material, TEXT("F4C376"), false);
    FRandomStream Random(377672);
    int32 TreeCount = 0;
    for (int32 I = 0; I < 85; ++I)
    {
        const FVector2D XY(Random.FRandRange(-4200, 5200), Random.FRandRange(-6930, -2130));
        const double Edge = FMath::Square((XY.X - 370.0) / 4900.0) + FMath::Square((XY.Y + 4500.0) / 2800.0);
        const double PathY = -2800.0 - 312.0 * FMath::Sin(XY.X * 0.00058);
        FVector Base;
        if (Edge > 1.0 || FMath::Abs(XY.Y - PathY) < 220.0 || !ExistingFloor(World, Origin, XY, Base))
        {
            continue;
        }
        const double Height = Random.FRandRange(312, 745);
        const double Breadth = Height * Random.FRandRange(0.52f, 0.75f);
        Place(Trunks, Base + FVector(0, 0, Height * 0.44), FVector(23, 25, Height * 0.89));
        Place(Deep, Base + FVector(0, 0, Height * 0.80), FVector(Breadth, Breadth * 0.77, Height * 0.33));
        for (int32 Lobe = 0; Lobe < 5; ++Lobe)
        {
            const double Theta = Lobe * UE_DOUBLE_TWO_PI / 5.0 + Random.FRandRange(-0.4f, 0.4f);
            const double Spread = Breadth * Random.FRandRange(0.14f, 0.34f);
            const FVector P = Base + FVector(Spread * FMath::Cos(Theta), Spread * FMath::Sin(Theta),
                Height * Random.FRandRange(0.79f, 1.02f));
            Place(Lobe % 3 == 0 ? Light : Fresh, P, FVector(Breadth * 0.48, Breadth * 0.51, Height * 0.30));
        }
        ++TreeCount;
    }
    for (int32 I = 0; I < 155; ++I)
    {
        const FVector2D XY(Random.FRandRange(-3170, 4110), Random.FRandRange(-5600, -2110));
        const double PathY = -2800.0 - 312.0 * FMath::Sin(XY.X * 0.00058);
        FVector Base;
        if (FMath::Abs(XY.Y - PathY) > 105.0 && ExistingFloor(World, Origin, XY, Base))
        {
            Place(I % 4 == 0 ? Blossoms : Light, Base + FVector(0, 0, 15), FVector(11, 14, 30));
        }
    }
    return TreeCount;
}

FVector PlainsPoint(int32 Sector, int32 Ring)
{
    constexpr int32 Sectors = 84;
    constexpr int32 Rings = 18;
    const double Angle = Sector * UE_DOUBLE_TWO_PI / Sectors;
    const double R = DomeRadius * Ring / Rings;
    FVector P = DomeCenter + FVector(R * FMath::Cos(Angle), R * FMath::Sin(Angle), -2400);
    const double Beyond = FMath::SmoothStep(105000.0, 335000.0, P.X);
    const double Relief = 8900.0 + 8500.0 * FMath::Sin(P.X * 0.000011 + P.Y * 0.000014)
        + 4100.0 * FMath::Cos(P.X * 0.000024 - P.Y * 0.000019);
    P.Z += Beyond * Relief * (1.0 - FMath::SmoothStep(DomeRadius - 80000.0, DomeRadius, R));
    return P;
}

void BuildPlains(AActor& Stage, UMaterialInterface& Material)
{
    FSurface Plain[4];
    for (int32 Ring = 0; Ring < 18; ++Ring)
    {
        for (int32 Sector = 0; Sector < 84; ++Sector)
        {
            const double Patch = FMath::Sin(Sector * 0.31 + Ring * 0.72) + FMath::Cos(Sector * 0.79 - Ring * 1.25);
            const int32 Color = Patch < -1.2 ? 0 : Patch > 1.24 ? 3 : Patch > 0.15 ? 2 : 1;
            Plain[Color].Add(PlainsPoint(Sector, Ring), PlainsPoint(Sector + 1, Ring),
                PlainsPoint(Sector + 1, Ring + 1), PlainsPoint(Sector, Ring + 1));
        }
    }
    const TCHAR* Colors[] = {TEXT("315248"), TEXT("355640"), TEXT("406540"), TEXT("527346")};
    Draw(Stage, TEXT("DomeCountryPlains"), Material, Plain, Colors);
}

// This height evaluator is separate from the radial mesh so survey data can replace the authored shape.
double MountainHeight(double Fraction, double Angle)
{
    const double Main = Summit * FMath::Pow(1.0 - Fraction, 1.69);
    const double Channels = FMath::Sin(11 * Angle + Fraction * 10.4)
        + 0.42 * FMath::Cos(19 * Angle - Fraction * 7.3);
    const double Ridges = 35500.0 * Channels * Fraction * FMath::Square(1.0 - Fraction);
    return FMath::Clamp(Main + Ridges, 0.0, Summit);
}

FVector MountainPoint(int32 Sector, int32 Ring)
{
    const double Angle = Sector * UE_DOUBLE_TWO_PI / 72.0;
    const double Fraction = static_cast<double>(Ring) / 29.0;
    const double BaseRadius = 807000 + 44500 * FMath::Sin(3 * Angle + 0.3) + 60500 * FMath::Cos(Angle + 0.46);
    return MountainCenter + FVector(BaseRadius * Fraction * FMath::Cos(Angle),
        BaseRadius * Fraction * FMath::Sin(Angle), MountainHeight(Fraction, Angle));
}

void BuildMountain(AActor& Stage, UMaterialInterface& Material)
{
    FSurface Rock[6];
    for (int32 Ring = 0; Ring < 29; ++Ring)
    {
        for (int32 Sector = 0; Sector < 72; ++Sector)
        {
            const double SnowLine = 5.3 + 1.3 * FMath::Sin(Sector * 0.58) + 0.7 * FMath::Cos(Sector * 0.99);
            const int32 Layer = Ring <= 2 ? 5 : Ring < SnowLine ? 4 : Ring < 12 ? 3
                : Ring < 17 ? 2 : Ring < 24 ? 1 : 0;
            Rock[Layer].Add(MountainPoint(Sector, Ring), MountainPoint(Sector + 1, Ring),
                MountainPoint(Sector + 1, Ring + 1), MountainPoint(Sector, Ring + 1));
        }
    }
    const TCHAR* Colors[] = {TEXT("406447"), TEXT("345547"), TEXT("4A5651"),
        TEXT("65616A"), TEXT("C6D0DA"), TEXT("E3EAEF")};
    Draw(Stage, TEXT("LunarStratovolcano"), Material, Rock, Colors);
}

FVector CanopyPoint(double Azimuth, double Elevation)
{
    const double R = DomeRadius * FMath::Cos(Elevation);
    return DomeCenter + FVector(R * FMath::Cos(Azimuth), R * FMath::Sin(Azimuth), DomeRadius * FMath::Sin(Elevation));
}

void CanopySegment(UInstancedStaticMeshComponent& Batch, const FVector& From, const FVector& To, double Width)
{
    const FVector Delta = To - From;
    Place(Batch, (From + To) * 0.5, FVector(Delta.Size() * 1.004, Width, Width), Delta.Rotation());
}

int32 BuildCanopy(AActor& Stage, UStaticMesh& Cube, UMaterialInterface& Material, bool bEmissive)
{
    auto& Ribs = Batch(Stage, TEXT("FieldCanopyLatitudeRibs"), Cube, Material, TEXT("45849A"), false, bEmissive ? 970.0f : 1.0f);
    auto& Main = Batch(Stage, TEXT("FieldCanopyArc"), Cube, Material, TEXT("70CFDF"), false, bEmissive ? 1020.0f : 1.0f);
    constexpr int32 Segments = 144;
    for (double Degrees : {2.0, 6.0, 15.0, 29.0, 46.0, 66.0})
    {
        const double Elevation = FMath::DegreesToRadians(Degrees);
        for (int32 Segment = 0; Segment < Segments; ++Segment)
        {
            const double Angle = Segment * UE_DOUBLE_TWO_PI / Segments;
            const double Next = (Segment + 1) * UE_DOUBLE_TWO_PI / Segments;
            const double SlowPulse = 0.62 + 0.38 * FMath::Square(FMath::Sin(Angle * 3.0 + Elevation));
            CanopySegment(Ribs, CanopyPoint(Angle, Elevation), CanopyPoint(Next, Elevation), 2650.0 * SlowPulse);
        }
    }
    for (double Angle : {-2.4, -1.84, -1.22, -0.66, 0.05, 0.69, 1.27, 1.93, 2.5})
    {
        for (int32 Segment = 0; Segment < 35; ++Segment)
        {
            const double A = Segment * 0.5 * UE_DOUBLE_PI / 35.0;
            const double B = (Segment + 1) * 0.5 * UE_DOUBLE_PI / 35.0;
            CanopySegment(Main, CanopyPoint(Angle, A), CanopyPoint(Angle, B), 2550.0);
        }
    }
    return Ribs.GetInstanceCount() + Main.GetInstanceCount();
}
}

void BuildRiverlightMoonDomeScene(UWorld& World, const FVector& MoonOrigin)
{
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    auto* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    auto* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Cube || !Cylinder || !Sphere || !Material)
    {
        return;
    }
    auto* Stage = World.SpawnActor<AActor>();
    if (!Stage)
    {
        return;
    }
    Stage->Tags.Add(TEXT("RiverlightMoonDome"));
    auto* Root = NewObject<USceneComponent>(Stage, TEXT("MoonDomeFrame"));
    Stage->SetRootComponent(Root);
    Root->SetMobility(EComponentMobility::Static);
    Root->SetRelativeLocation(MoonOrigin);
    Root->RegisterComponent();
    const int32 Trees = BuildGarden(*Stage, MoonOrigin, *Cylinder, *Sphere, *Material);
    BuildPlains(*Stage, *Material);
    BuildMountain(*Stage, *Material);
    auto* Glow = GEngine ? GEngine->EmissiveMeshMaterial.Get() : nullptr;
    const int32 Ribs = BuildCanopy(*Stage, *Cube, Glow ? *Glow : *Material, Glow != nullptr);
    UE_LOG(LogRiverlightMoonDome, Display,
        TEXT("[RiverlightMoonDomeScene] event=ready radius_m=36000 diameter_m=72000 west_x_cm=-5000 peak_m=3776 terrain=authored trees=%d canopy_segments=%d garden_floor=resident"),
        Trees, Ribs);
}
