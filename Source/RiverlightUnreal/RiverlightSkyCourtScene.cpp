#include "RiverlightSkyCourtScene.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/Color.h"
#include "Math/RandomStream.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightSkyCourtScene, Log, All);

namespace
{
    const FName SceneryTag(TEXT("RiverlightWindwardAcademyScene"));
    constexpr double CourtMinX = -6040.0;
    constexpr double CourtMaxX = -1510.0;
    constexpr double CourtHalfWidth = 1830.0;
    constexpr double SeaLevel = -297.0;
    constexpr double ScaleStep = 100.0;
    constexpr int32 WindFleckCount = 48;

    UMaterialInstanceDynamic* Tint(UObject& Owner, UMaterialInterface& Base, const TCHAR* Color, float Roughness)
    {
        UMaterialInstanceDynamic* Instance = UMaterialInstanceDynamic::Create(&Base, &Owner);
        Instance->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FColor::FromHex(Color)));
        Instance->SetScalarParameterValue(TEXT("Roughness"), Roughness);
        return Instance;
    }

    struct FCourtDresser
    {
        AActor& Owner;
        UMaterialInterface& Canvas;
        int32 Pieces = 0;

        UInstancedStaticMeshComponent& Group(UStaticMesh& Mesh, const TCHAR* Name, const TCHAR* Color, bool bShadow = true, float Roughness = 0.83f)
        {
            UInstancedStaticMeshComponent* Group = NewObject<UInstancedStaticMeshComponent>(&Owner, Name);
            Owner.AddInstanceComponent(Group);
            Group->SetupAttachment(Owner.GetRootComponent());
            Group->SetMobility(EComponentMobility::Static);
            Group->SetStaticMesh(&Mesh);
            Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Group->SetGenerateOverlapEvents(false);
            Group->SetCastShadow(bShadow);
            Group->SetMaterial(0, Tint(*Group, Canvas, Color, Roughness));
            Group->RegisterComponent();
            return *Group;
        }

        void Place(UInstancedStaticMeshComponent& Group, const FVector& Center, const FVector& Size,
            const FRotator& Rotation = FRotator::ZeroRotator)
        {
            Group.AddInstance(FTransform(Rotation, Center, Size / 100.0));
            ++Pieces;
        }

        void Sign(const TCHAR* Name, const FText& Label, const FVector& Position, float Size)
        {
            UTextRenderComponent* Text = NewObject<UTextRenderComponent>(&Owner, Name);
            Owner.AddInstanceComponent(Text);
            Text->SetupAttachment(Owner.GetRootComponent());
            Text->SetMobility(EComponentMobility::Static);
            Text->SetRelativeLocation(Position);
            Text->SetRelativeRotation(FRotator(0.0, 180.0, 0.0));
            Text->SetHorizontalAlignment(EHTA_Center);
            Text->SetVerticalAlignment(EVRTA_TextCenter);
            Text->SetTextRenderColor(FColor(245, 228, 198));
            Text->SetWorldSize(Size);
            Text->SetText(Label);
            Text->SetCastShadow(false);
            Text->RegisterComponent();
        }
    };

    void SetSky(UWorld& World)
    {
        World.SpawnActor<ASkyAtmosphere>(FVector::ZeroVector, FRotator::ZeroRotator);
        if (ADirectionalLight* Sun = World.SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-41.0, 17.0, 0.0)))
        {
            auto* Light = CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
            Light->SetMobility(EComponentMobility::Movable);
            Light->SetAtmosphereSunLight(true);
            Light->SetIntensity(28600.0f);
            Light->SetLightColor(FLinearColor(1.0f, 0.94f, 0.81f));
        }
        if (ASkyLight* Sky = World.SpawnActor<ASkyLight>(FVector::ZeroVector, FRotator::ZeroRotator))
        {
            USkyLightComponent* Light = Sky->GetLightComponent();
            Light->SetMobility(EComponentMobility::Movable);
            Light->SetLowerHemisphereColor(FLinearColor(0.095f, 0.126f, 0.149f));
            Light->SetIntensity(1.55f);
            Light->RecaptureSky();
        }
        if (AExponentialHeightFog* Haze = World.SpawnActor<AExponentialHeightFog>(FVector(0.0, 0.0, SeaLevel), FRotator::ZeroRotator))
        {
            UExponentialHeightFogComponent* Fog = Haze->GetComponent();
            Fog->SetFogDensity(0.015f);
            Fog->SetFogHeightFalloff(0.23f);
            Fog->SetStartDistance(2900.0f);
            Fog->SetFogInscatteringColor(FLinearColor(0.31f, 0.45f, 0.55f));
        }
        if (APostProcessVolume* Image = World.SpawnActor<APostProcessVolume>(FVector::ZeroVector, FRotator::ZeroRotator))
        {
            Image->bUnbound = true;
            Image->Settings.bOverride_AutoExposureMinBrightness = true;
            Image->Settings.bOverride_AutoExposureMaxBrightness = true;
            Image->Settings.AutoExposureMinBrightness = 12.0f;
            Image->Settings.AutoExposureMaxBrightness = 12.0f;
            Image->Settings.bOverride_MotionBlurAmount = true;
            Image->Settings.MotionBlurAmount = 0.0f;
        }
    }

    void MarkPracticeFloor(FCourtDresser& Court, UStaticMesh& Cube, UStaticMesh& Cylinder)
    {
        auto& Slate = Court.Group(Cube, TEXT("WindwardCourtSlate"), TEXT("6F8290"), false);
        auto& Border = Court.Group(Cube, TEXT("WindwardCourtEdges"), TEXT("5F6E6F"), false);
        auto& Brass = Court.Group(Cube, TEXT("WindwardRangeMarks"), TEXT("C4B38B"), false);
        auto& Inlay = Court.Group(Cube, TEXT("WindwardLiftInlays"), TEXT("A0C7BA"), false);
        auto& LaunchSeal = Court.Group(Cylinder, TEXT("WindwardLaunchSeal"), TEXT("778F90"), false);
        Court.Place(Border, FVector(-2660.0, 0.0, 0.15), FVector(2105.0, 1162.0, 0.4));
        Court.Place(Slate, FVector(-2660.0, 0.0, 0.65), FVector(2074.0, 1119.0, 0.85));
        for (const double Side : {-1.0, 1.0})
        {
            Court.Place(Brass, FVector(-2650.0, Side * 518.0, 1.7), FVector(2017.0, 8.0, 0.75));
            for (double Distance = -3600.0; Distance <= -1700.0; Distance += ScaleStep)
            {
                const bool bMajor = FMath::Abs(FMath::Fmod(Distance + 3200.0, 500.0)) < 0.01;
                Court.Place(Brass, FVector(Distance, Side * (bMajor ? 469.0 : 492.0), 1.8),
                    FVector(bMajor ? 7.0 : 4.0, bMajor ? 83.0 : 45.0, 0.75));
            }
            Court.Place(Inlay, FVector(-3200.0, Side * 160.0, 1.9), FVector(340.0, 9.0, 0.8));
        }
        Court.Place(LaunchSeal, FVector(-3200.0, 0.0, 1.2), FVector(163.0, 163.0, 0.75));
        const double PointRadius = 231.0;
        for (int32 Point = 0; Point < 48; ++Point)
        {
            const double Degrees = Point * 7.5;
            const double Phase = FMath::DegreesToRadians(Degrees);
            Court.Place(Point % 12 < 2 ? Brass : Inlay,
                FVector(-2220.0 + PointRadius * FMath::Cos(Phase), PointRadius * FMath::Sin(Phase), 1.75),
                FVector(23.5, 7.8, 0.75), FRotator(0.0, Degrees + 90.0, 0.0));
        }
    }

    void FrameDojos(FCourtDresser& Court, UStaticMesh& Cube, UStaticMesh& Cylinder, UStaticMesh& Sphere)
    {
        auto& Stone = Court.Group(Cube, TEXT("WindwardDressedSandstone"), TEXT("A18C74"));
        auto& Basalt = Court.Group(Cube, TEXT("WindwardStoneTrim"), TEXT("687574"));
        auto& Cedar = Court.Group(Cube, TEXT("WindwardCedarFrames"), TEXT("72574C"));
        auto& Copper = Court.Group(Cube, TEXT("WindwardJadeEaves"), TEXT("5C817C"));
        auto& Gauge = Court.Group(Cube, TEXT("WindwardAltitudeStaves"), TEXT("435E65"));
        auto& Tick = Court.Group(Cube, TEXT("WindwardMeterInlays"), TEXT("D4BC8F"), false);
        auto& Leaf = Court.Group(Sphere, TEXT("WindwardSaltGrass"), TEXT("87966C"), false);
        auto& FlagColor = Court.Group(Cube, TEXT("WindwardSiennaPennants"), TEXT("C38861"));
        auto& Lantern = Court.Group(Sphere, TEXT("WindwardCeramicLanterns"), TEXT("DAB585"), false);
        auto& Pods = Court.Group(Cylinder, TEXT("WindwardRailCaps"), TEXT("9D9680"));
        const FVector Shelter(-2675.0, -1230.0, 0.0);
        Court.Place(Basalt, Shelter + FVector(0, 0, 9), FVector(575, 337, 18));
        Court.Place(Stone, Shelter + FVector(85, -148, 137), FVector(307, 28, 232));
        for (const double X : {-242.0, 242.0})
        {
            for (const double Y : {-130.0, 127.0})
            {
                Court.Place(Cedar, Shelter + FVector(X, Y, 126), FVector(29, 29, 216));
            }
            Court.Place(Cedar, Shelter + FVector(X, 0, 252), FVector(28, 318, 27));
        }
        Court.Place(Cedar, Shelter + FVector(0, 127, 250), FVector(515, 28, 24));
        for (const double Side : {-1.0, 1.0})
        {
            Court.Place(Copper, Shelter + FVector(0, Side * 94, 281), FVector(605, 208, 18), FRotator(0, 0, -Side * 16.0));
            Court.Place(Lantern, Shelter + FVector(Side * 146, 144, 212), FVector(35, 40, 45));
        }
        Court.Place(Copper, Shelter + FVector(0, 0, 309), FVector(610, 39, 20));
        Court.Place(Gauge, Shelter + FVector(-272, 0, 216), FVector(14, 223, 43));
        Court.Sign(TEXT("WindwardName"), NSLOCTEXT("WindwardAcademy", "CourtName", "Windward Academy"),
            Shelter + FVector(-281, 0, 216), 24.0f);

        for (const double Side : {-1.0, 1.0})
        {
            const double Y = Side * 650.0;
            Court.Place(Basalt, FVector(-2180, Y, 17), FVector(114, 111, 32));
            Court.Place(Gauge, FVector(-2180, Y, 324), FVector(27, 29, 624));
            Court.Place(Pods, FVector(-2180, Y, 622), FVector(34, 34, 18));
            Court.Place(Lantern, FVector(-2180, Y, 645), FVector(25, 27, 27));
            for (int32 Meter = 1; Meter <= 6; ++Meter)
            {
                Court.Place(Tick, FVector(-2194, Y, Meter * ScaleStep), FVector(4, Meter == 5 ? 57 : 39, Meter == 5 ? 8 : 5));
            }
            Court.Sign(Side < 0.0 ? TEXT("WindwardFiveMetersPort") : TEXT("WindwardFiveMetersStarboard"),
                NSLOCTEXT("WindwardAcademy", "FiveMeterMark", "5 m"), FVector(-2200, Y + Side * 38.0, 502), 19.0f);
            Court.Place(Cedar, FVector(-3370, Side * 780, 166), FVector(16, 17, 327));
            Court.Place(FlagColor, FVector(-3298, Side * 780, 289), FVector(150, 4, 63), FRotator(-4.0, 0.0, Side * 8.0));
            Court.Place(FlagColor, FVector(-3208, Side * 777, 283), FVector(38, 7, 44), FRotator(-9.0, 0.0, Side * 15.0));
        }

        FRandomStream Plants(835411);
        for (int32 Patch = 0; Patch < 78; ++Patch)
        {
            const double Side = Patch % 2 == 0 ? -1.0 : 1.0;
            const double X = Plants.FRandRange(-5790, -1620);
            const double Y = Side * Plants.FRandRange(1190, 1730);
            const double Wide = Plants.FRandRange(17, 61);
            Court.Place(Leaf, FVector(X, Y, 3), FVector(Wide * 2, Wide, Wide * 0.78), FRotator(0, Plants.FRandRange(-70, 70), 0));
        }
    }

    void FrameSea(FCourtDresser& Court, UStaticMesh& Cube, UStaticMesh& Sphere)
    {
        auto& Sea = Court.Group(Cube, TEXT("WindwardOpenWater"), TEXT("4D8294"), false, 0.42f);
        auto& Shoal = Court.Group(Cube, TEXT("WindwardShoal"), TEXT("6FA3A1"), false, 0.58f);
        auto& Freshet = Court.Group(Cube, TEXT("WindwardFoamCrests"), TEXT("ABC2BF"), false);
        auto& LightRock = Court.Group(Cube, TEXT("WindwardPaleCliffLayers"), TEXT("9C8D78"));
        auto& DarkRock = Court.Group(Cube, TEXT("WindwardIronCliffLayers"), TEXT("786C62"));
        auto& Bluff = Court.Group(Sphere, TEXT("WindwardNearSeaStacks"), TEXT("748577"));
        auto& Horizon = Court.Group(Sphere, TEXT("WindwardOuterHeadlands"), TEXT("7D95A0"), false);
        Court.Place(Sea, FVector(24000, 0, SeaLevel - 14), FVector(110000, 110000, 28));

        FRandomStream Fractures(566040);
        for (int32 Index = -9; Index <= 9; ++Index)
        {
            const double Y = Index * 200.0;
            const double Yaw = Fractures.FRandRange(-14.0, 16.0);
            Court.Place(Index % 3 == 0 ? LightRock : DarkRock, FVector(-1518, Y, -75), FVector(205, 225, 105), FRotator(0, Yaw, 0));
            Court.Place(LightRock, FVector(-1495, Y + 43, -181), FVector(272, 220, 105), FRotator(0, -Yaw, 0));
            Court.Place(DarkRock, FVector(-1479, Y + 17, -265), FVector(241, 233, 69), FRotator(0, Yaw, 0));
            Court.Place(Shoal, FVector(-1298, Y + 37, SeaLevel + 1.6), FVector(600, 300, 1.8), FRotator(0, Yaw, 0));
            Court.Place(Freshet, FVector(-1200 + Fractures.FRandRange(-60, 65), Y, SeaLevel + 3),
                FVector(5.5, Fractures.FRandRange(83, 177), 1.05), FRotator(0, -Yaw, 0));
        }
        Court.Place(Bluff, FVector(-720, -2175, -270), FVector(2370, 1340, 814), FRotator(0, 32, 0));
        Court.Place(Bluff, FVector(1940, -2880, -323), FVector(2050, 1770, 1110), FRotator(0, -13, 0));
        Court.Place(Bluff, FVector(390, 3190, -288), FVector(1540, 1860, 690), FRotator(0, 16, 0));
        Court.Place(Bluff, FVector(4180, 4070, -285), FVector(4980, 2200, 1710), FRotator(0, 28, 0));
        Court.Place(Horizon, FVector(13700, -6500, -470), FVector(11300, 7010, 2770), FRotator(0, -19, 0));
        Court.Place(Horizon, FVector(22200, 7390, -596), FVector(18900, 8960, 3090), FRotator(0, 12, 0));
        for (int32 Wave = 0; Wave < 45; ++Wave)
        {
            Court.Place(Freshet, FVector(Fractures.FRandRange(-900, 6100), Fractures.FRandRange(-4900, 5450), SeaLevel + 0.9),
                FVector(Fractures.FRandRange(4.4, 9.1), Fractures.FRandRange(38, 193), 1.0), FRotator(0, Fractures.FRandRange(-15, 11), 0));
        }
    }
}

ARiverlightSkyCourtWind::ARiverlightSkyCourtWind()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickInterval = 1.0f / 32.0f;
    Flecks = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SkyCourtWindTracers"));
    SetRootComponent(Flecks);
    Flecks->SetMobility(EComponentMobility::Movable);
    Flecks->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Flecks->SetGenerateOverlapEvents(false);
    Flecks->SetCastShadow(false);
}

void ARiverlightSkyCourtWind::SetAppearance(UStaticMesh& Sphere, UMaterialInterface& Material)
{
    Flecks->SetStaticMesh(&Sphere);
    Flecks->SetMaterial(0, Tint(*Flecks, Material, TEXT("ABCBC3"), 0.84f));
    for (int32 Index = 0; Index < WindFleckCount; ++Index)
    {
        Flecks->AddInstance(FTransform::Identity);
    }
    Tick(0.0f);
}

void ARiverlightSkyCourtWind::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    WindAge += DeltaSeconds;
    for (int32 Index = 0; Index < Flecks->GetInstanceCount(); ++Index)
    {
        const double Side = Index % 2 == 0 ? -1.0 : 1.0;
        const double Flow = 0.156 + (Index % 5) * 0.013;
        const double Progress = FMath::Fmod(Index * 0.372 + WindAge * Flow, 1.0);
        const double Phase = Progress * UE_DOUBLE_TWO_PI;
        const double Width = 780.0 + (Index % 8) * 33.0;
        const FVector At(-3490.0 + 1900.0 * Progress,
            Side * (Width + 56.0 * FMath::Sin(Phase - 1.1)), 285.0 + (Index % 6) * 51.0 + 34.0 * FMath::Sin(Phase));
        const double Envelope = FMath::Sin(Progress * UE_DOUBLE_PI);
        const FVector Size(37.0 * Envelope + 1.0, 3.8 * Envelope + 0.2, 3.8 * Envelope + 0.2);
        Flecks->UpdateInstanceTransform(Index, FTransform(FRotator(3.9 * FMath::Cos(Phase), Side * 7.0 * FMath::Cos(Phase - 1.1), 0.0), At, Size / 100.0),
            false, Index == Flecks->GetInstanceCount() - 1, true);
    }
}

void BuildRiverlightSkyCourt(UWorld& World)
{
    for (TActorIterator<AActor> It(&World); It; ++It)
    {
        if (It->ActorHasTag(SceneryTag))
        {
            return;
        }
    }
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (!Cube)
    {
        UE_LOG(LogRiverlightSkyCourtScene, Error, TEXT("Sky Court could not load its floor geometry."));
        return;
    }
    AActor* Stage = World.SpawnActor<AActor>(FVector::ZeroVector, FRotator::ZeroRotator);
    if (!Stage)
    {
        return;
    }
    Stage->Tags.Add(SceneryTag);
    USceneComponent* Root = NewObject<USceneComponent>(Stage, TEXT("WindwardCourtRoot"));
    Stage->SetRootComponent(Root);
    Stage->AddInstanceComponent(Root);
    Root->SetMobility(EComponentMobility::Static);
    Root->RegisterComponent();

    UStaticMeshComponent* Floor = NewObject<UStaticMeshComponent>(Stage, TEXT("WindwardWalkableBluff"));
    Stage->AddInstanceComponent(Floor);
    Floor->SetupAttachment(Root);
    Floor->SetMobility(EComponentMobility::Static);
    Floor->SetStaticMesh(Cube);
    Floor->SetRelativeLocation(FVector((CourtMinX + CourtMaxX) / 2.0, 0.0, -172.0));
    Floor->SetRelativeScale3D(FVector((CourtMaxX - CourtMinX) / 100.0, CourtHalfWidth * 0.02, 3.44));
    Floor->SetCollisionProfileName(TEXT("BlockAll"));
    Floor->SetGenerateOverlapEvents(false);
    Floor->RegisterComponent();
    if (World.GetNetMode() == NM_DedicatedServer)
    {
        return;
    }

    UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Sphere || !Cylinder || !Material)
    {
        UE_LOG(LogRiverlightSkyCourtScene, Error, TEXT("Sky Court floor exists but its decorative assets could not be loaded."));
        return;
    }
    Floor->SetMaterial(0, Tint(*Floor, *Material, TEXT("99937D"), 0.89f));
    FCourtDresser Court{*Stage, *Material};
    MarkPracticeFloor(Court, *Cube, *Cylinder);
    FrameDojos(Court, *Cube, *Cylinder, *Sphere);
    FrameSea(Court, *Cube, *Sphere);
    SetSky(World);
    if (ARiverlightSkyCourtWind* Wind = World.SpawnActor<ARiverlightSkyCourtWind>())
    {
        Wind->SetAppearance(*Sphere, *Material);
    }
    UE_LOG(LogRiverlightSkyCourtScene, Display, TEXT("Windward Academy scenery pieces=%d floor_z_cm=0 floor_x_cm=[%.0f,%.0f] floor_half_y_cm=%.0f scale_tick_cm=%.0f wind=visual"),
        Court.Pieces, CourtMinX, CourtMaxX, CourtHalfWidth, ScaleStep);
}
