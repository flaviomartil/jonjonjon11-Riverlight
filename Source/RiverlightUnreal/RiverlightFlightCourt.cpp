#include "RiverlightFlightCourt.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/Color.h"
#include "Math/RandomStream.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightFlightCourt, Log, All);

namespace
{
    constexpr double LaunchMinX = -5500.0;
    constexpr double LaunchMaxX = -1700.0;
    constexpr double LaunchHalfWidth = 2300.0;
    constexpr double LandingMinX = 2200.0;
    constexpr double LandingMaxX = 11500.0;
    constexpr double LandingHalfWidth = 3100.0;
    constexpr double SeaLevel = -160.0;
    constexpr double LandingCenterX = 6600.0;
    constexpr double RulerStep = 1000.0;

    struct FCoastScene
    {
        FCoastScene(AActor& InOwner, UMaterialInterface& InMaterial)
            : Owner(InOwner), Base(InMaterial)
        {
            Root = NewObject<USceneComponent>(&Owner, TEXT("FlightCourtRoot"));
            Owner.SetRootComponent(Root);
            Owner.AddInstanceComponent(Root);
            Root->SetMobility(EComponentMobility::Static);
            Root->RegisterComponent();
        }

        UInstancedStaticMeshComponent& Group(const TCHAR* Name, UStaticMesh& Mesh, const TCHAR* Srgb,
            bool bSolid = false, bool bShadow = true, float Roughness = 0.84f)
        {
            UInstancedStaticMeshComponent* Group = NewObject<UInstancedStaticMeshComponent>(&Owner, Name);
            Owner.AddInstanceComponent(Group);
            Group->SetupAttachment(Root);
            Group->SetMobility(EComponentMobility::Static);
            Group->SetStaticMesh(&Mesh);
            Group->SetCollisionProfileName(bSolid ? TEXT("BlockAll") : TEXT("NoCollision"));
            Group->SetGenerateOverlapEvents(false);
            Group->SetCastShadow(bShadow);
            UMaterialInstanceDynamic* Tint = UMaterialInstanceDynamic::Create(&Base, Group);
            Tint->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FColor::FromHex(Srgb)));
            Tint->SetScalarParameterValue(TEXT("Roughness"), Roughness);
            Group->SetMaterial(0, Tint);
            Group->RegisterComponent();
            return *Group;
        }

        void Place(UInstancedStaticMeshComponent& Group, const FVector& Center, const FVector& Size,
            const FRotator& Rotation = FRotator::ZeroRotator)
        {
            Group.AddInstance(FTransform(Rotation, Center, Size / 100.0));
            ++Instances;
        }

        AActor& Owner;
        UMaterialInterface& Base;
        USceneComponent* Root;
        int32 Instances = 0;
    };

    void LightCoast(UWorld& World)
    {
        World.SpawnActor<ASkyAtmosphere>(FVector::ZeroVector, FRotator::ZeroRotator);
        if (ADirectionalLight* Sun = World.SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-43.0, 32.0, 0.0)))
        {
            UDirectionalLightComponent* Light = CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
            Light->SetMobility(EComponentMobility::Movable);
            Light->SetAtmosphereSunLight(true);
            Light->SetIntensity(34000.0f);
            Light->SetLightColor(FLinearColor(1.0f, 0.95f, 0.86f));
        }
        if (ASkyLight* Sky = World.SpawnActor<ASkyLight>(FVector::ZeroVector, FRotator::ZeroRotator))
        {
            USkyLightComponent* Light = Sky->GetLightComponent();
            Light->SetMobility(EComponentMobility::Movable);
            Light->SetLowerHemisphereColor(FLinearColor(0.08f, 0.12f, 0.16f));
            Light->SetIntensity(1.4f);
            Light->RecaptureSky();
        }
        if (AExponentialHeightFog* Haze = World.SpawnActor<AExponentialHeightFog>(FVector(0.0, 0.0, SeaLevel), FRotator::ZeroRotator))
        {
            UExponentialHeightFogComponent* Fog = Haze->GetComponent();
            Fog->SetFogDensity(0.008f);
            Fog->SetFogHeightFalloff(0.18f);
            Fog->SetStartDistance(4200.0f);
            Fog->SetFogInscatteringColor(FLinearColor(0.32f, 0.48f, 0.58f));
        }
        if (APostProcessVolume* View = World.SpawnActor<APostProcessVolume>(FVector::ZeroVector, FRotator::ZeroRotator))
        {
            View->bUnbound = true;
            View->Settings.bOverride_AutoExposureMinBrightness = true;
            View->Settings.bOverride_AutoExposureMaxBrightness = true;
            View->Settings.AutoExposureMinBrightness = 12.0f;
            View->Settings.AutoExposureMaxBrightness = 12.0f;
            View->Settings.bOverride_MotionBlurAmount = true;
            View->Settings.MotionBlurAmount = 0.0f;
        }
    }

    void ShapeCoast(FCoastScene& Coast, UStaticMesh& Cube, UStaticMesh& Sphere)
    {
        auto& Earth = Coast.Group(TEXT("FlightCourtCollision"), Cube, TEXT("8C9273"), true);
        auto& Stone = Coast.Group(TEXT("ShoreBedrock"), Cube, TEXT("887E6D"));
        auto& Mineral = Coast.Group(TEXT("LightShoreMineral"), Cube, TEXT("AB9D84"));
        auto& Groundcover = Coast.Group(TEXT("CoastalDuneGrass"), Sphere, TEXT("879969"), false, false);
        auto& Slate = Coast.Group(TEXT("SeaStacks"), Sphere, TEXT("708778"), false, false);
        auto& Horizon = Coast.Group(TEXT("DistantHeadlands"), Sphere, TEXT("718A93"), false, false);
        Coast.Place(Earth, FVector((LaunchMinX + LaunchMaxX) * 0.5, 0.0, -160.0),
            FVector(LaunchMaxX - LaunchMinX, LaunchHalfWidth * 2.0, 320.0));
        Coast.Place(Earth, FVector((LandingMinX + LandingMaxX) * 0.5, 0.0, -160.0),
            FVector(LandingMaxX - LandingMinX, LandingHalfWidth * 2.0, 320.0));

        FRandomStream Landforms(7180);
        for (const double Side : {-1.0, 1.0})
        {
            for (int32 Stratum = 0; Stratum < 19; ++Stratum)
            {
                const double Y = Stratum * 340.0 - 3060.0;
                const bool bLaunch = Side < 0.0;
                const double Cut = bLaunch ? LaunchMaxX : LandingMinX;
                if (bLaunch && FMath::Abs(Y) > 2380.0)
                {
                    continue;
                }
                Coast.Place(Stratum % 3 == 1 ? Mineral : Stone, FVector(Cut + Side * 56.0, Y, -85.0),
                    FVector(Landforms.FRandRange(220.0f, 382.0f), Landforms.FRandRange(330.0f, 420.0f), 96.0),
                    FRotator(0.0, Landforms.FRandRange(-13.0f, 13.0f), 0.0));
                Coast.Place(Stone, FVector(Cut + Side * 39.0, Y + 82.0, -132.0), FVector(155.0, 228.0, 43.0),
                    FRotator(0.0, Landforms.FRandRange(-13.0f, 14.0f), 0.0));
            }
        }

        for (const double Side : {-1.0, 1.0})
        {
            Coast.Place(Groundcover, FVector(-3760.0, Side * 1810.0, -95.0), FVector(2900.0, 920.0, 370.0),
                FRotator(0.0, Side * 8.0, 0.0));
            Coast.Place(Groundcover, FVector(5060.0, Side * 2320.0, -190.0), FVector(5600.0, 1230.0, 650.0),
                FRotator(0.0, Side * 6.0, 0.0));
            Coast.Place(Groundcover, FVector(10060.0, Side * 2600.0, -155.0), FVector(3300.0, 1590.0, 670.0),
                FRotator(0.0, Side * 13.0, 0.0));
        }
        Coast.Place(Slate, FVector(1500.0, -4130.0, -320.0), FVector(1070.0, 790.0, 420.0));
        Coast.Place(Slate, FVector(2420.0, -4590.0, -310.0), FVector(860.0, 740.0, 730.0));
        Coast.Place(Slate, FVector(5220.0, 3860.0, -270.0), FVector(1980.0, 1120.0, 640.0), FRotator(0.0, 25.0, 0.0));
        Coast.Place(Slate, FVector(12800.0, -2050.0, -200.0), FVector(3790.0, 3290.0, 1550.0), FRotator(0.0, 19.0, 0.0));
        Coast.Place(Slate, FVector(14700.0, 1990.0, -550.0), FVector(6300.0, 3760.0, 2000.0), FRotator(0.0, 14.0, 0.0));
        Coast.Place(Horizon, FVector(22500.0, 6610.0, -740.0), FVector(19200.0, 9900.0, 3400.0), FRotator(0.0, 16.0, 0.0));
        Coast.Place(Horizon, FVector(31300.0, -6700.0, -680.0), FVector(21900.0, 11400.0, 3620.0), FRotator(0.0, -15.0, 0.0));
    }

    void LayWater(FCoastScene& Coast, UStaticMesh& Cube)
    {
        auto& Water = Coast.Group(TEXT("SeaSurface"), Cube, TEXT("4E8598"), false, false, 0.35f);
        auto& Shelf = Coast.Group(TEXT("ShallowTurquoiseShelf"), Cube, TEXT("6DA7A8"), false, false, 0.5f);
        auto& DeepRipples = Coast.Group(TEXT("SeaSurfaceStreaks"), Cube, TEXT("72A3AE"), false, false, 0.56f);
        auto& Foam = Coast.Group(TEXT("NearShoreFoam"), Cube, TEXT("B0CECC"), false, false);
        Coast.Place(Water, FVector(15400.0, 0.0, SeaLevel - 22.0), FVector(95000.0, 98000.0, 44.0));

        FRandomStream Pattern(381278);
        for (const double Side : {-1.0, 1.0})
        {
            const double Cut = Side < 0.0 ? LaunchMaxX : LandingMinX;
            const double ShelfHalfWidth = Side < 0.0 ? LaunchHalfWidth : LandingHalfWidth;
            for (double Y = -ShelfHalfWidth; Y <= ShelfHalfWidth; Y += 450.0)
            {
                const double Width = Pattern.FRandRange(410.0f, 670.0f);
                const double Yaw = Pattern.FRandRange(-7.0f, 7.0f);
                Coast.Place(Shelf, FVector(Cut - Side * 100.0, Y, SeaLevel + 1.0), FVector(Width, 530.0, 1.8), FRotator(0.0, Yaw, 0.0));
                Coast.Place(Foam, FVector(Cut - Side * Pattern.FRandRange(154.0f, 219.0f), Y + 52.0, SeaLevel + 2.7),
                    FVector(Pattern.FRandRange(7.0f, 18.0f), Pattern.FRandRange(122.0f, 371.0f), 1.0), FRotator(0.0, Yaw, 0.0));
            }
        }

        for (int32 Streak = 0; Streak < 92; ++Streak)
        {
            const double X = Pattern.FRandRange(-1370.0f, 1840.0f);
            const double Y = Pattern.FRandRange(-6990.0f, 6990.0f);
            Coast.Place(DeepRipples, FVector(X, Y, SeaLevel + 0.8), FVector(Pattern.FRandRange(3.0f, 9.0f),
                Pattern.FRandRange(48.0f, 244.0f), 0.8), FRotator(0.0, Pattern.FRandRange(-13.0f, 15.0f), 0.0));
        }
    }

    void MarkRunways(FCoastScene& Coast, UStaticMesh& Cube)
    {
        auto& Asphalt = Coast.Group(TEXT("WarmedSlateRunways"), Cube, TEXT("747B78"), false, false);
        auto& Apron = Coast.Group(TEXT("SandstoneRunwayShoulders"), Cube, TEXT("C2AF8C"), false, false);
        auto& Stripe = Coast.Group(TEXT("WarmWhiteFlightMarkings"), Cube, TEXT("DDD5B8"), false, false);
        auto& Jade = Coast.Group(TEXT("LandingPadGreen"), Cube, TEXT("557A67"), false, false);
        auto& Tell = Coast.Group(TEXT("AmberApproachMarkings"), Cube, TEXT("E1AC6B"), false, false);

        Coast.Place(Apron, FVector(-3610.0, 0.0, 0.0), FVector(3570.0, 1215.0, 2.0));
        Coast.Place(Asphalt, FVector(-3560.0, 0.0, 1.1), FVector(3495.0, 1070.0, 1.8));
        Coast.Place(Apron, FVector(6660.0, 0.0, 0.0), FVector(8630.0, 1470.0, 2.0));
        Coast.Place(Asphalt, FVector(6640.0, 0.0, 1.1), FVector(8340.0, 1280.0, 1.8));
        Coast.Place(Jade, FVector(LandingCenterX, 0.0, 2.15), FVector(1580.0, 1030.0, 0.5));

        for (const double Side : {-1.0, 1.0})
        {
            Coast.Place(Stripe, FVector(-3570.0, Side * 503.0, 2.5), FVector(3420.0, 12.0, 1.0));
            Coast.Place(Stripe, FVector(6640.0, Side * 611.0, 2.5), FVector(8280.0, 12.0, 1.0));
            for (double X = -5000.0; X <= -2000.0; X += RulerStep)
            {
                Coast.Place(Stripe, FVector(X, Side * 451.0, 2.6), FVector(18.0, 96.0, 1.0));
            }
            for (double X = 3000.0; X <= 10000.0; X += RulerStep)
            {
                Coast.Place(Stripe, FVector(X, Side * 549.0, 2.6), FVector(18.0, 114.0, 1.0));
            }
            for (int32 Index = 1; Index <= 4; ++Index)
            {
                Coast.Place(Tell, FVector(2640.0, Side * Index * 117.0, 2.6), FVector(340.0, 43.0, 1.0));
                Coast.Place(Tell, FVector(-2070.0, Side * Index * 102.0, 2.6), FVector(245.0, 37.0, 1.0));
            }
            for (const double Dx : {-550.0, 550.0})
            {
                Coast.Place(Stripe, FVector(LandingCenterX + Dx, Side * 310.0, 2.9), FVector(33.0, 144.0, 1.0));
                Coast.Place(Stripe, FVector(LandingCenterX + Dx * 0.86, Side * 382.0, 2.9), FVector(181.0, 30.0, 1.0));
            }
        }

        for (double X = -5000.0; X <= -2450.0; X += 360.0)
        {
            Coast.Place(Stripe, FVector(X, 0.0, 2.6), FVector(152.0, 14.0, 1.0));
        }
        for (double X = 3190.0; X <= 10550.0; X += 420.0)
        {
            Coast.Place(Stripe, FVector(X, 0.0, 2.6), FVector(174.0, 14.0, 1.0));
        }
        for (int32 Segment = 0; Segment < 48; ++Segment)
        {
            const double Degrees = 7.5 * Segment;
            const double Angle = FMath::DegreesToRadians(Degrees);
            Coast.Place(Tell, FVector(LandingCenterX + 280.0 * FMath::Cos(Angle), 280.0 * FMath::Sin(Angle), 3.0),
                FVector(36.0, 17.0, 1.0), FRotator(0.0, Degrees + 90.0, 0.0));
        }
    }

    void StageBeacons(FCoastScene& Coast, UStaticMesh& Cube, UStaticMesh& Cylinder, UStaticMesh& Sphere)
    {
        auto& Plaster = Coast.Group(TEXT("FlightStationPlaster"), Cube, TEXT("CEC5AA"), true);
        auto& Timber = Coast.Group(TEXT("CedarFlightStation"), Cube, TEXT("765A48"), true);
        auto& Copper = Coast.Group(TEXT("OxidizedCopperRoof"), Cube, TEXT("54746E"));
        auto& Stanchions = Coast.Group(TEXT("FlightBeaconPosts"), Cylinder, TEXT("6F6659"));
        auto& Lamps = Coast.Group(TEXT("AmberFlightBeacons"), Sphere, TEXT("E7B978"));
        auto& Grass = Coast.Group(TEXT("CushionPlantings"), Sphere, TEXT("748760"), false, false);
        auto& SunGrass = Coast.Group(TEXT("SaltMeadowPlantings"), Sphere, TEXT("9AA26B"), false, false);

        const FVector BeaconSites[] = {FVector(-1810.0, -772.0, 0.0), FVector(-1810.0, 772.0, 0.0),
            FVector(2380.0, -820.0, 0.0), FVector(2380.0, 820.0, 0.0), FVector(5820.0, -812.0, 0.0),
            FVector(5820.0, 812.0, 0.0), FVector(7380.0, -812.0, 0.0), FVector(7380.0, 812.0, 0.0)};
        for (const FVector& Beacon : BeaconSites)
        {
            Coast.Place(Stanchions, Beacon + FVector(0.0, 0.0, 29.0), FVector(26.0, 26.0, 58.0));
            Coast.Place(Stanchions, Beacon + FVector(0.0, 0.0, 57.0), FVector(37.0, 37.0, 13.0));
            Coast.Place(Lamps, Beacon + FVector(0.0, 0.0, 74.0), FVector(32.0, 32.0, 31.0));
        }

        const FVector Stations[] = {FVector(-3570.0, -1340.0, 0.0), FVector(8290.0, 1630.0, 0.0)};
        for (const FVector& Site : Stations)
        {
            Coast.Place(Plaster, Site + FVector(0.0, 0.0, 13.0), FVector(555.0, 428.0, 26.0));
            Coast.Place(Plaster, Site + FVector(172.0, 0.0, 132.0), FVector(34.0, 366.0, 222.0));
            for (const double X : {-232.0, 191.0})
            {
                for (const double Y : {-179.0, 179.0})
                {
                    Coast.Place(Timber, Site + FVector(X, Y, 144.0), FVector(25.0, 25.0, 234.0));
                }
            }
            Coast.Place(Timber, Site + FVector(-28.0, 0.0, 267.0), FVector(490.0, 398.0, 24.0));
            for (const double Side : {-1.0, 1.0})
            {
                Coast.Place(Copper, Site + FVector(-28.0, Side * 118.0, 305.0), FVector(557.0, 258.0, 19.0),
                    FRotator(0.0, 0.0, Side * 16.0));
            }
            Coast.Place(Lamps, Site + FVector(-246.0, 0.0, 228.0), FVector(38.0, 38.0, 43.0));
        }

        FRandomStream Scrub(907726);
        for (int32 Grove = 0; Grove < 90; ++Grove)
        {
            const bool bOnArrival = Grove % 3 != 0;
            const double X = bOnArrival ? Scrub.FRandRange(2600.0f, 10800.0f) : Scrub.FRandRange(-5310.0f, -1940.0f);
            const double Y = (Grove % 2 == 0 ? -1.0 : 1.0) * Scrub.FRandRange(915.0f, bOnArrival ? 2090.0f : 1880.0f);
            const double Radius = Scrub.FRandRange(27.0f, 100.0f);
            Coast.Place(Grove % 4 == 0 ? SunGrass : Grass, FVector(X, Y, 9.0), FVector(Radius * 2.0, Radius * 1.12, Radius * 0.74),
                FRotator(0.0, Scrub.FRandRange(0.0f, 180.0f), 0.0));
        }
    }
}

void BuildRiverlightFlightCourt(UWorld& World)
{
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Cube || !Cylinder || !Sphere || !Material)
    {
        UE_LOG(LogRiverlightFlightCourt, Error, TEXT("Flight court could not load the basic shapes and their material."));
        return;
    }

    AActor* Stage = World.SpawnActor<AActor>(FVector::ZeroVector, FRotator::ZeroRotator);
    if (!Stage)
    {
        return;
    }
    Stage->Tags.Add(TEXT("RiverlightFlightCourt"));
    FCoastScene Coast(*Stage, *Material);
    ShapeCoast(Coast, *Cube, *Sphere);
    LayWater(Coast, *Cube);
    MarkRunways(Coast, *Cube);
    StageBeacons(Coast, *Cube, *Cylinder, *Sphere);
    LightCoast(World);

    UE_LOG(LogRiverlightFlightCourt, Display,
        TEXT("Flight court ready instances=%d floor_z_cm=0 launch_x_cm=[%.0f,%.0f] landing_x_cm=[%.0f,%.0f] gap_cm=%.0f sea_z_cm=%.0f landing_center_x_cm=%.0f ruler_step_cm=%.0f"),
        Coast.Instances, LaunchMinX, LaunchMaxX, LandingMinX, LandingMaxX, LandingMinX - LaunchMaxX, SeaLevel, LandingCenterX, RulerStep);
}
