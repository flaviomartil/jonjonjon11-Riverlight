#include "RiverlightCoastalTraverseScene.h"

#include "RiverlightCoastalTraverseCoordinates.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/RandomStream.h"
#include "ProceduralMeshComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightCoastalTraverseScene, Log, All);

namespace
{
    constexpr double SeaZ = -4750.0;
    const FName SceneTag(TEXT("RiverlightCoastalTraverseScenery"));

    UMaterialInstanceDynamic* Tint(UObject& Owner, UMaterialInterface& Base, const TCHAR* Hex, float Strength = 1.0f)
    {
        UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(&Base, &Owner);
        FLinearColor Color = FLinearColor::FromSRGBColor(FColor::FromHex(Hex)) * Strength;
        Color.A = 1.0f;
        Material->SetVectorParameterValue(TEXT("Color"), Color);
        Material->SetScalarParameterValue(TEXT("Roughness"), 0.83f);
        return Material;
    }

    template <typename T>
    T& Part(AActor& Owner, const TCHAR* Name)
    {
        T* Component = NewObject<T>(&Owner, Name);
        Owner.AddInstanceComponent(Component);
        Component->SetupAttachment(Owner.GetRootComponent());
        Component->SetMobility(EComponentMobility::Static);
        return *Component;
    }

    void Block(AActor& Owner, UStaticMesh& Cube, const TCHAR* Name, const FVector& At, const FVector& Size)
    {
        UStaticMeshComponent& Collider = Part<UStaticMeshComponent>(Owner, Name);
        Collider.SetStaticMesh(&Cube);
        Collider.SetRelativeLocation(At);
        Collider.SetRelativeScale3D(Size / 100.0);
        Collider.SetVisibility(false);
        Collider.SetCastShadow(false);
        Collider.SetCollisionProfileName(TEXT("BlockAll"));
        Collider.SetGenerateOverlapEvents(false);
        Collider.RegisterComponent();
    }

    void SetupSky(UWorld& World)
    {
        World.SpawnActor<ASkyAtmosphere>(FVector::ZeroVector, FRotator::ZeroRotator);
        if (ADirectionalLight* Sun = World.SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-34.0, 6.0, 0.0)))
        {
            auto& Light = *CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
            Light.SetMobility(EComponentMobility::Movable);
            Light.SetAtmosphereSunLight(true);
            Light.SetIntensity(26500.0f);
            Light.SetLightColor(FLinearColor(1.0f, 0.91f, 0.76f));
        }
        if (ASkyLight* Sky = World.SpawnActor<ASkyLight>())
        {
            auto& Light = *Sky->GetLightComponent();
            Light.SetMobility(EComponentMobility::Movable);
            Light.SetLowerHemisphereColor(FLinearColor(0.11f, 0.15f, 0.19f));
            Light.SetIntensity(1.45f);
            Light.RecaptureSky();
        }
        if (AExponentialHeightFog* Haze = World.SpawnActor<AExponentialHeightFog>(FVector(0, 0, SeaZ), FRotator::ZeroRotator))
        {
            auto& Fog = *Haze->GetComponent();
            Fog.SetFogDensity(0.0012f);
            Fog.SetFogHeightFalloff(0.12f);
            Fog.SetStartDistance(5500.0f);
            Fog.SetFogInscatteringColor(FLinearColor(0.36f, 0.48f, 0.58f));
        }
        if (APostProcessVolume* Exposure = World.SpawnActor<APostProcessVolume>())
        {
            Exposure->bUnbound = true;
            auto& Settings = Exposure->Settings;
            Settings.bOverride_AutoExposureMinBrightness = true;
            Settings.bOverride_AutoExposureMaxBrightness = true;
            Settings.AutoExposureMinBrightness = 12.0f;
            Settings.AutoExposureMaxBrightness = 12.0f;
            Settings.bOverride_MotionBlurAmount = true;
            Settings.MotionBlurAmount = 0.0f;
        }
    }

    struct FCoastalPatch
    {
        TArray<FVector> Points;
        TArray<int32> Indices;
        TArray<FVector> Normals;

        void Quad(const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FVector& VisibleSide = FVector::UpVector)
        {
            FVector Normal = FVector::CrossProduct(C - A, B - A).GetSafeNormal();
            const bool bReverse = FVector::DotProduct(Normal, VisibleSide) < 0.0;
            if (bReverse)
            {
                Normal *= -1.0;
            }
            const int32 First = Points.Num();
            Points.Append({A, B, C, D});
            Normals.Append({Normal, Normal, Normal, Normal});
            if (bReverse)
            {
                Indices.Append({First, First + 2, First + 1, First, First + 3, First + 2});
            }
            else
            {
                Indices.Append({First, First + 1, First + 2, First, First + 2, First + 3});
            }
        }

        void Submit(UProceduralMeshComponent& Mesh, int32 Index, UMaterialInterface& Base, const TCHAR* Color, float Strength = 1.0f) const
        {
            Mesh.CreateMeshSection_LinearColor(Index, Points, Indices, Normals, {}, {}, {}, false);
            Mesh.SetMaterial(Index, Tint(Mesh, Base, Color, Strength));
        }
    };

    struct FCoastalProfile
    {
        FVector Start;
        FVector Finish;

        double PlatformZ(double Y) const
        {
            return FMath::Lerp(Start.Z, Finish.Z, FMath::Clamp((Y - Start.Y) / (Finish.Y - Start.Y), 0.0, 1.0));
        }

        double ShoreX(double Y) const
        {
            const double SiteRange = FMath::Min(FMath::Abs(Y - Start.Y), FMath::Abs(Y - Finish.Y));
            const double KmNorth = (Y - Start.Y) / 100000.0;
            const double OpenCoast = -23500.0 + 9600.0 * FMath::Sin(1.52 * KmNorth) + 5900.0 * FMath::Sin(3.21 * KmNorth);
            return FMath::Lerp(-7300.0, OpenCoast, FMath::SmoothStep(8200.0, 59000.0, SiteRange));
        }

        double MeadowZ(double Y) const
        {
            const double SiteRange = FMath::Min(FMath::Abs(Y - Start.Y), FMath::Abs(Y - Finish.Y));
            const double Undulation = 320.0 + 460.0 * FMath::Sin(Y / 21200.0) + 235.0 * FMath::Sin(Y / 7710.0);
            return PlatformZ(Y) - 290.0 + Undulation * FMath::SmoothStep(3200.0, 21000.0, SiteRange);
        }

        double RidgeZ(double Y) const
        {
            return MeadowZ(Y) + 4800.0 + 4100.0 * FMath::Square(FMath::Sin(Y / 22350.0))
                + 7700.0 * FMath::Square(FMath::Sin(Y / 111000.0));
        }
    };

    void BuildTerrain(AActor& Owner, const FCoastalProfile& Coast, UMaterialInterface& Land, UMaterialInterface& Emissive)
    {
        UProceduralMeshComponent& Mesh = Part<UProceduralMeshComponent>(Owner, TEXT("TraverseCoastline"));
        Mesh.SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh.SetGenerateOverlapEvents(false);
        Mesh.SetCastShadow(false);
        FCoastalPatch Ocean, Shoals, Breakers, WetRock, Cliff, Meadow, Headlands, Ridge, Interior;
        constexpr double Step = 2100.0;
        for (double Y = Coast.Start.Y - 420000.0; Y < Coast.Finish.Y + 580000.0; Y += Step)
        {
            const double Next = Y + Step;
            const double X = Coast.ShoreX(Y);
            const double NextX = Coast.ShoreX(Next);
            const double Ground = Coast.MeadowZ(Y);
            const double NextGround = Coast.MeadowZ(Next);
            const FVector West(-1, 0, 0);
            constexpr double WestOcean = -7300000.0;
            Ocean.Quad(FVector(WestOcean, Y, SeaZ), FVector(X - 3900.0, Y, SeaZ),
                FVector(NextX - 3900.0, Next, SeaZ), FVector(WestOcean, Next, SeaZ));
            Shoals.Quad(FVector(X - 3900.0, Y, SeaZ), FVector(X + 110.0, Y, SeaZ),
                FVector(NextX + 110.0, Next, SeaZ), FVector(NextX - 3900.0, Next, SeaZ));
            if (FMath::Sin(Y / 1263.0) > -0.45)
            {
                const double Width = 28.0 + 60.0 * FMath::Square(FMath::Sin(Y / 2370.0));
                Breakers.Quad(FVector(X - 420.0 - Width, Y, SeaZ + 3.0), FVector(X - 420.0, Y, SeaZ + 3.0),
                    FVector(NextX - 530.0, Next, SeaZ + 3.0), FVector(NextX - 530.0 - Width, Next, SeaZ + 3.0));
                Breakers.Quad(FVector(X - 1540.0 - Width, Y, SeaZ + 3.0), FVector(X - 1540.0, Y, SeaZ + 3.0),
                    FVector(NextX - 1480.0, Next, SeaZ + 3.0), FVector(NextX - 1480.0 - Width, Next, SeaZ + 3.0));
            }
            WetRock.Quad(FVector(X, Y, SeaZ - 130.0), FVector(X + 360.0, Y, SeaZ + 790.0),
                FVector(NextX + 360.0, Next, SeaZ + 790.0), FVector(NextX, Next, SeaZ - 130.0), West);
            Cliff.Quad(FVector(X + 360.0, Y, SeaZ + 790.0), FVector(X + 900.0, Y, Ground - 80.0),
                FVector(NextX + 900.0, Next, NextGround - 80.0), FVector(NextX + 360.0, Next, SeaZ + 790.0), West);
            Meadow.Quad(FVector(X + 900.0, Y, Ground - 80.0), FVector(12400.0, Y, Ground),
                FVector(12400.0, Next, NextGround), FVector(NextX + 900.0, Next, NextGround - 80.0));
            Headlands.Quad(FVector(12400.0, Y, Ground), FVector(39000.0, Y, Ground + 1560.0),
                FVector(39000.0, Next, NextGround + 1560.0), FVector(12400.0, Next, NextGround));
            Ridge.Quad(FVector(39000.0, Y, Ground + 1560.0), FVector(99000.0, Y, Coast.RidgeZ(Y)),
                FVector(99000.0, Next, Coast.RidgeZ(Next)), FVector(39000.0, Next, NextGround + 1560.0));
            Interior.Quad(FVector(99000.0, Y, Coast.RidgeZ(Y)), FVector(710000.0, Y, Coast.RidgeZ(Y) * 0.59),
                FVector(710000.0, Next, Coast.RidgeZ(Next) * 0.59), FVector(99000.0, Next, Coast.RidgeZ(Next)));
        }
        Ocean.Submit(Mesh, 0, Emissive, TEXT("285E78"), 3400.0f);
        Shoals.Submit(Mesh, 1, Emissive, TEXT("317C86"), 3100.0f);
        Breakers.Submit(Mesh, 2, Emissive, TEXT("90C2BF"), 4200.0f);
        WetRock.Submit(Mesh, 3, Land, TEXT("3A494B"));
        Cliff.Submit(Mesh, 4, Land, TEXT("736C62"));
        Meadow.Submit(Mesh, 5, Land, TEXT("6C805C"));
        Headlands.Submit(Mesh, 6, Land, TEXT("556B4C"));
        Ridge.Submit(Mesh, 7, Land, TEXT("415947"));
        Interior.Submit(Mesh, 8, Land, TEXT("4E6254"));
        Mesh.RegisterComponent();
    }

    struct FStationDresser
    {
        AActor& Owner;
        UMaterialInterface& Base;

        UInstancedStaticMeshComponent& Group(UStaticMesh& Shape, const TCHAR* Name, const TCHAR* Color,
            bool bShadow = true, UMaterialInterface* Alternate = nullptr, float Strength = 1.0f)
        {
            auto& Group = Part<UInstancedStaticMeshComponent>(Owner, Name);
            Group.SetStaticMesh(&Shape);
            Group.SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Group.SetGenerateOverlapEvents(false);
            Group.SetCastShadow(bShadow);
            Group.SetMaterial(0, Tint(Group, Alternate ? *Alternate : Base, Color, Strength));
            Group.RegisterComponent();
            return Group;
        }

        void Place(UInstancedStaticMeshComponent& Group, const FVector& At, const FVector& Size,
            const FRotator& Rotation = FRotator::ZeroRotator)
        {
            Group.AddInstance(FTransform(Rotation, At, Size / 100.0));
        }

        void Sign(const TCHAR* Name, const TCHAR* Label, const FVector& At, float Size, double Yaw)
        {
            UTextRenderComponent& Text = Part<UTextRenderComponent>(Owner, Name);
            Text.SetRelativeLocation(At);
            Text.SetRelativeRotation(FRotator(0, Yaw, 0));
            Text.SetText(FText::FromString(Label));
            Text.SetHorizontalAlignment(EHTA_Center);
            Text.SetVerticalAlignment(EVRTA_TextCenter);
            Text.SetTextRenderColor(FColor(224, 234, 223));
            Text.SetWorldSize(Size);
            Text.SetCastShadow(false);
            Text.RegisterComponent();
        }
    };

    void MarkDeck(FStationDresser& Art, const FVector& At, bool bArrival, UStaticMesh& Cube, UStaticMesh& Cylinder,
        UMaterialInterface& Emissive)
    {
        auto& Stone = Art.Group(Cube, TEXT("StationFoundation"), bArrival ? TEXT("788481") : TEXT("7C7160"));
        auto& Deck = Art.Group(Cube, TEXT("LandingTiles"), bArrival ? TEXT("43565D") : TEXT("515D5D"));
        auto& DeckAlt = Art.Group(Cube, TEXT("LandingTileVariation"), bArrival ? TEXT("4A5C60") : TEXT("586666"));
        auto& Trim = Art.Group(Cube, TEXT("SurveyInlays"), bArrival ? TEXT("9EBFAB") : TEXT("D5B47D"), false);
        auto& Seal = Art.Group(Cylinder, TEXT("LandingSeal"), bArrival ? TEXT("5E7E78") : TEXT("77654F"), false);
        auto& Lamps = Art.Group(Cylinder, TEXT("PadGuideLights"), bArrival ? TEXT("81EECA") : TEXT("FFD381"), false, &Emissive, 3700.0f);
        Art.Place(Stone, At - FVector(0, 0, 220), FVector(4450, 5040, 435));
        for (int32 X = -4; X <= 4; ++X)
        {
            for (int32 Y = -5; Y <= 5; ++Y)
            {
                Art.Place((X * X + Y * Y) % 5 < 2 ? DeckAlt : Deck, At + FVector(487.0 * X, 452.0 * Y, -7.0),
                    FVector(485.0, 450.0, 14.0));
            }
        }
        Art.Place(Seal, At + FVector(0, 0, 1.1), FVector(313, 313, 1.6));
        for (int32 Point = 0; Point < 44; ++Point)
        {
            const double Degrees = Point * 360.0 / 44.0;
            const double Phase = FMath::DegreesToRadians(Degrees);
            const bool bCardinal = Point % 11 == 0;
            Art.Place(Trim, At + FVector(375 * FMath::Cos(Phase), 375 * FMath::Sin(Phase), 2.0),
                FVector(bCardinal ? 115.0 : 35.0, bCardinal ? 21.0 : 9.0, 2.4), FRotator(0, Degrees + 90.0, 0));
        }
        for (const double Side : {-1.0, 1.0})
        {
            Art.Place(Trim, At + FVector(Side * 2080, 0, 2.0), FVector(19, 4810, 3.0));
            Art.Place(Trim, At + FVector(0, Side * 2390, 2.0), FVector(4150, 19, 3.0));
            for (int32 Index = -3; Index <= 3; ++Index)
            {
                Art.Place(Lamps, At + FVector(Side * 2025, Index * 650, 13), FVector(35, 35, 24));
                Art.Place(Trim, At + FVector(Side * 645, Index * 650, 2.0), FVector(120, 8, 2.4));
            }
        }
    }

    void OutfitStation(FStationDresser& Art, const FVector& At, bool bArrival, UStaticMesh& Cube, UStaticMesh& Cylinder,
        UMaterialInterface& Emissive)
    {
        auto& Wood = Art.Group(Cube, TEXT("StationFrames"), bArrival ? TEXT("DFD1B5") : TEXT("795947"));
        auto& Rail = Art.Group(Cube, TEXT("StationRails"), bArrival ? TEXT("626C60") : TEXT("8A9691"));
        auto& Metal = Art.Group(Cube, TEXT("StationRoofSheets"), bArrival ? TEXT("496A64") : TEXT("498B82"));
        auto& Copper = Art.Group(Cylinder, TEXT("StationHardware"), bArrival ? TEXT("9A5749") : TEXT("BA855A"));
        auto& Glass = Art.Group(Cylinder, TEXT("StationLanterns"), bArrival ? TEXT("C7F4D4") : TEXT("FFDE9D"), false, &Emissive, 4000.0f);
        for (const double Side : {-1.0, 1.0})
        {
            Art.Place(Rail, At + FVector(Side * 2175, 0, 114), FVector(18, 4985, 11));
            Art.Place(Rail, At + FVector(0, Side * 2475, 114), FVector(4345, 18, 11));
            Art.Place(Rail, At + FVector(Side * 2175, 0, 58), FVector(12, 4985, 7));
            Art.Place(Rail, At + FVector(0, Side * 2475, 58), FVector(4345, 12, 7));
            for (int32 Index = -8; Index <= 8; ++Index)
            {
                Art.Place(Wood, At + FVector(Side * 2175, Index * 300, 58), FVector(14, 14, 116));
                Art.Place(Wood, At + FVector(Index * 267, Side * 2475, 58), FVector(14, 14, 116));
            }
        }

        const double Facing = bArrival ? -1.0 : 1.0;
        const FVector Shelter = At + FVector(1240, Facing * 2050, 0);
        Art.Place(Wood, Shelter + FVector(0, Facing * 133, 139), FVector(760, 24, 278));
        Art.Place(Rail, Shelter + FVector(0, Facing * 119, 201), FVector(677, 10, 92));
        Art.Place(Wood, Shelter + FVector(0, 90, 38), FVector(638, 66, 15));
        for (const double Side : {-1.0, 1.0})
        {
            Art.Place(Wood, Shelter + FVector(Side * 352, -132, 143), FVector(27, 27, 285));
            Art.Place(Wood, Shelter + FVector(Side * 352, 132, 143), FVector(27, 27, 285));
            Art.Place(Metal, Shelter + FVector(0, Side * 87, 305), FVector(840, 183, 18), FRotator(0, 0, -Side * 16.0));
            Art.Place(Glass, Shelter + FVector(Side * 289, -Facing * 164, 258), FVector(31, 31, 57));
        }
        Art.Place(Metal, Shelter + FVector(0, 0, 334), FVector(853, 45, 21));
        Art.Sign(TEXT("StationSign"), RiverlightCoastalTraverseCoordinates::SiteName(bArrival ? 1 : 0),
            Shelter + FVector(0, Facing * 109, 202), 55.0f, -Facing * 90.0);

        if (!bArrival)
        {
            const FVector Mast = At + FVector(-1640, 1710, 0);
            Art.Place(Copper, Mast + FVector(0, 0, 421), FVector(36, 36, 842));
            Art.Place(Rail, Mast + FVector(0, 0, 600), FVector(536, 24, 24));
            Art.Place(Metal, Mast + FVector(174, 0, 526), FVector(295, 12, 126), FRotator(7, -20, 0));
            Art.Place(Glass, Mast + FVector(0, 0, 859), FVector(57, 57, 49));
            return;
        }

        const FVector Lighthouse = At + FVector(-5450, 6780, -320);
        Art.Place(Copper, Lighthouse + FVector(0, 0, 160), FVector(1360, 1360, 320));
        Art.Place(Wood, Lighthouse + FVector(0, 0, 685), FVector(1140, 1140, 730));
        Art.Place(Copper, Lighthouse + FVector(0, 0, 1000), FVector(935, 935, 170));
        Art.Place(Copper, Lighthouse + FVector(0, 0, 2680), FVector(700, 700, 3210));
        Art.Place(Copper, Lighthouse + FVector(0, 0, 3175), FVector(730, 730, 580));
        Art.Place(Metal, Lighthouse + FVector(0, 0, 4245), FVector(1050, 1050, 200));
        Art.Place(Glass, Lighthouse + FVector(0, 0, 4550), FVector(606, 606, 555));
        Art.Place(Copper, Lighthouse + FVector(0, 0, 4890), FVector(945, 945, 126));
        Art.Place(Copper, Lighthouse + FVector(0, 0, 5072), FVector(260, 260, 338));
        for (const double Side : {-1.0, 1.0})
        {
            Art.Place(Rail, Lighthouse + FVector(Side * 310, 0, 4530), FVector(43, 43, 584));
            Art.Place(Rail, Lighthouse + FVector(0, Side * 310, 4530), FVector(43, 43, 584));
        }
    }

    void PutFirs(FStationDresser& Art, const FVector& At, bool bArrival, UStaticMesh& Cylinder, UStaticMesh& Cone)
    {
        auto& Trunk = Art.Group(Cylinder, TEXT("StationFirsTrunks"), TEXT("514638"));
        auto& Needles = Art.Group(Cone, TEXT("StationFirsNear"), TEXT("3D634D"));
        auto& DarkNeedles = Art.Group(Cone, TEXT("StationFirsOuter"), TEXT("2A5547"));
        FRandomStream Layout(bArrival ? 47103 : 61793);
        for (int32 Index = 0; Index < 76; ++Index)
        {
            const double X = Layout.FRandRange(2900.0, 12200.0);
            const double Y = Layout.FRandRange(-14600.0, 15900.0);
            const double Height = Layout.FRandRange(320.0, 1540.0);
            const double Width = Height * Layout.FRandRange(0.29, 0.47);
            const FVector Base = At + FVector(X, Y, -195);
            Art.Place(Trunk, Base + FVector(0, 0, Height * 0.43), FVector(Width * 0.071, Width * 0.071, Height * 0.86));
            auto& Tree = Index % 3 == 0 ? DarkNeedles : Needles;
            for (int32 Tier = 0; Tier < 3; ++Tier)
            {
                const double Span = Width * (1.0 - Tier * 0.18);
                Art.Place(Tree, Base + FVector(0, 0, Height * (0.38 + Tier * 0.205)), FVector(Span, Span, Height * 0.52));
            }
        }
    }

    AActor* MakeSceneryOwner(UWorld& World, const FVector& Origin)
    {
        AActor* Owner = World.SpawnActor<AActor>();
        if (!Owner)
        {
            return nullptr;
        }
        Owner->Tags.Add(SceneTag);
        USceneComponent* Root = NewObject<USceneComponent>(Owner, TEXT("CoastalTraverseSceneRoot"));
        Owner->SetRootComponent(Root);
        Owner->AddInstanceComponent(Root);
        Root->SetMobility(EComponentMobility::Static);
        Root->SetWorldLocation(Origin);
        Root->RegisterComponent();
        return Owner;
    }

    void SetArrival(UWorld& World)
    {
        const FVector Location = RiverlightCoastalTraverseCoordinates::PadSpawn(0);
        const FRotator Heading(0.0, 90.0, 0.0);
        for (TActorIterator<APlayerStart> Start(&World); Start; ++Start)
        {
            Start->SetActorLocationAndRotation(Location, Heading, false, nullptr, ETeleportType::TeleportPhysics);
            return;
        }
        World.SpawnActor<APlayerStart>(Location, Heading);
    }
}

void BuildRiverlightCoastalTraverseScene(UWorld& World)
{
    for (TActorIterator<AActor> It(&World); It; ++It)
    {
        if (It->ActorHasTag(SceneTag))
        {
            return;
        }
    }
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (!Cube)
    {
        UE_LOG(LogRiverlightCoastalTraverseScene, Error, TEXT("Coastal traverse could not load the walkable floor mesh."));
        return;
    }
    AActor* Route = MakeSceneryOwner(World, FVector::ZeroVector);
    if (!Route)
    {
        return;
    }

    const FCoastalProfile Coast{RiverlightCoastalTraverseCoordinates::Floor(0), RiverlightCoastalTraverseCoordinates::Floor(1)};
    AActor* Stations[2] = {};
    for (int32 Site = 0; Site < 2; ++Site)
    {
        const FVector Floor = Site == 0 ? Coast.Start : Coast.Finish;
        Stations[Site] = MakeSceneryOwner(World, Floor);
        if (!Stations[Site])
        {
            return;
        }
        AActor& Station = *Stations[Site];
        Block(Station, *Cube, Site == 0 ? TEXT("SaltwindLandingDeck") : TEXT("TideglassLandingDeck"),
            FVector(0, 0, -220), FVector(4400, 5000, 440));
        Block(Station, *Cube, TEXT("GuardrailWest"), FVector(-2180, 0, 59), FVector(21, 4990, 118));
        Block(Station, *Cube, TEXT("GuardrailEast"), FVector(2180, 0, 59), FVector(21, 4990, 118));
        Block(Station, *Cube, TEXT("GuardrailSouth"), FVector(0, -2478, 59), FVector(4380, 21, 118));
        Block(Station, *Cube, TEXT("GuardrailNorth"), FVector(0, 2478, 59), FVector(4380, 21, 118));
        UE_LOG(LogRiverlightCoastalTraverseScene, Display,
            TEXT("[RiverlightCoastalTraverse] event=deck_ready site=%d x_cm=%.2f y_cm=%.2f z_cm=%.2f width_m=44 length_m=50"),
            Site, Floor.X, Floor.Y, Floor.Z);
    }
    SetArrival(World);
    if (World.GetNetMode() == NM_DedicatedServer)
    {
        return;
    }

    auto* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    auto* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
    auto* Color = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    UMaterialInterface* Emissive = GEngine ? GEngine->EmissiveMeshMaterial.Get() : nullptr;
    if (!Cylinder || !Cone || !Color || !Emissive)
    {
        UE_LOG(LogRiverlightCoastalTraverseScene, Error, TEXT("Coastal traverse decks are ready but scenic meshes or materials could not be loaded."));
        return;
    }
    BuildTerrain(*Route, Coast, *Color, *Emissive);
    for (int32 Site = 0; Site < 2; ++Site)
    {
        FStationDresser Art{*Stations[Site], *Color};
        MarkDeck(Art, FVector::ZeroVector, Site == 1, *Cube, *Cylinder, *Emissive);
        OutfitStation(Art, FVector::ZeroVector, Site == 1, *Cube, *Cylinder, *Emissive);
        PutFirs(Art, FVector::ZeroVector, Site == 1, *Cylinder, *Cone);
    }
    SetupSky(World);
}
