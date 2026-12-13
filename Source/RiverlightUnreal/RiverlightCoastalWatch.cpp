#include "RiverlightCoastalWatch.h"

#include "Algo/Reverse.h"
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
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/Color.h"
#include "Math/RandomStream.h"
#include "Math/RotationMatrix.h"
#include "ProceduralMeshComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightCoastalWatch, Log, All);

namespace
{
    const FName SceneTag(TEXT("RiverlightCoastalWatchScene"));
    constexpr double SeaLevel = -294.0;
    const FVector AntennaAim(0.866025403784, 0.0, 0.5);

    UMaterialInstanceDynamic* Tint(UObject& Outer, UMaterialInterface& Base, const TCHAR* Color, float Roughness)
    {
        UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(&Base, &Outer);
        Material->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FColor::FromHex(Color)));
        Material->SetScalarParameterValue(TEXT("Roughness"), Roughness);
        return Material;
    }

    struct FWatchScenery
    {
        AActor& Owner;
        UMaterialInterface& Base;
        int32 Instances = 0;

        UInstancedStaticMeshComponent& Group(UStaticMesh& Mesh, const TCHAR* Name, const TCHAR* Color,
            bool bShadow = true, float Roughness = 0.84f)
        {
            UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(&Owner, Name);
            Owner.AddInstanceComponent(Component);
            Component->SetupAttachment(Owner.GetRootComponent());
            Component->SetMobility(EComponentMobility::Static);
            Component->SetStaticMesh(&Mesh);
            Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Component->SetGenerateOverlapEvents(false);
            Component->SetCastShadow(bShadow);
            Component->SetMaterial(0, Tint(*Component, Base, Color, Roughness));
            Component->RegisterComponent();
            return *Component;
        }

        void Place(UInstancedStaticMeshComponent& Component, const FVector& Position, const FVector& Size,
            const FRotator& Rotation = FRotator::ZeroRotator)
        {
            Component.AddInstance(FTransform(Rotation, Position, Size / 100.0));
            ++Instances;
        }

        void AddText(const TCHAR* Name, const FText& Label, const FVector& Position)
        {
            UTextRenderComponent* Text = NewObject<UTextRenderComponent>(&Owner, Name);
            Owner.AddInstanceComponent(Text);
            Text->SetupAttachment(Owner.GetRootComponent());
            Text->SetMobility(EComponentMobility::Static);
            Text->SetRelativeLocation(Position);
            Text->SetRelativeRotation(FRotator(0, 180, 0));
            Text->SetHorizontalAlignment(EHTA_Center);
            Text->SetVerticalAlignment(EVRTA_TextCenter);
            Text->SetWorldSize(21.0f);
            Text->SetTextRenderColor(FColor(252, 235, 197));
            Text->SetText(Label);
            Text->SetCastShadow(false);
            Text->RegisterComponent();
        }
    };

    void LightHeadland(UWorld& World)
    {
        World.SpawnActor<ASkyAtmosphere>(FVector::ZeroVector, FRotator::ZeroRotator);
        if (ADirectionalLight* Sun = World.SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-40.0, 29.0, 0.0)))
        {
            UDirectionalLightComponent* Light = CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
            Light->SetMobility(EComponentMobility::Movable);
            Light->SetAtmosphereSunLight(true);
            Light->SetIntensity(35000.0f);
            Light->SetLightColor(FLinearColor(1.0f, 0.95f, 0.83f));
        }
        if (ASkyLight* Sky = World.SpawnActor<ASkyLight>(FVector::ZeroVector, FRotator::ZeroRotator))
        {
            USkyLightComponent* Light = Sky->GetLightComponent();
            Light->SetMobility(EComponentMobility::Movable);
            Light->SetIntensity(1.65f);
            Light->SetLowerHemisphereColor(FLinearColor(0.10f, 0.125f, 0.15f));
            Light->RecaptureSky();
        }
        if (AExponentialHeightFog* Fog = World.SpawnActor<AExponentialHeightFog>(FVector(0, 0, SeaLevel), FRotator::ZeroRotator))
        {
            UExponentialHeightFogComponent* Layer = Fog->GetComponent();
            Layer->SetFogDensity(0.013f);
            Layer->SetFogHeightFalloff(0.18f);
            Layer->SetStartDistance(2300.0f);
            Layer->SetFogInscatteringColor(FLinearColor(0.33f, 0.47f, 0.57f));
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

    void BuildLandscape(FWatchScenery& Watch, UStaticMesh& Cube, UStaticMesh& Sphere)
    {
        auto& Sea = Watch.Group(Cube, TEXT("WatchOcean"), TEXT("46788C"), false, 0.39f);
        auto& Shoal = Watch.Group(Cube, TEXT("WatchShoals"), TEXT("649798"), false, 0.48f);
        auto& Foam = Watch.Group(Cube, TEXT("WatchWaterGlints"), TEXT("A2BFBC"), false);
        auto& BluffA = Watch.Group(Cube, TEXT("WatchWarmStrata"), TEXT("92816B"));
        auto& BluffB = Watch.Group(Cube, TEXT("WatchDarkStrata"), TEXT("766D60"));
        auto& Island = Watch.Group(Sphere, TEXT("WatchHeadlands"), TEXT("73878A"), false);
        auto& NearIsland = Watch.Group(Sphere, TEXT("WatchOutlyingRock"), TEXT("6E7E70"));
        auto& Hedges = Watch.Group(Sphere, TEXT("WatchSaltMeadow"), TEXT("879661"), false);
        auto& DarkHedges = Watch.Group(Sphere, TEXT("WatchShadeGrass"), TEXT("667C57"), false);
        Watch.Place(Sea, FVector(23350, 0, SeaLevel - 13), FVector(93000, 98000, 26));
        FRandomStream Detail(112820);
        for (int32 Band = -6; Band <= 6; ++Band)
        {
            const double Y = Band * 196.0;
            const double Yaw = Detail.FRandRange(-13.0f, 13.0f);
            Watch.Place(Band % 3 == 0 ? BluffA : BluffB, FVector(1193, Y, -95), FVector(245, 247, 129), FRotator(0, Yaw, 0));
            Watch.Place(BluffA, FVector(1167, Y + 32, -221), FVector(273, 215, 95), FRotator(0, -Yaw, 0));
            Watch.Place(Shoal, FVector(1290 + 0.045 * FMath::Abs(Y), Y, SeaLevel + 1), FVector(590, 263, 1.8), FRotator(0, Yaw, 0));
            Watch.Place(Foam, FVector(1380 + 0.05 * FMath::Abs(Y), Y + 55, SeaLevel + 2), FVector(9, 78, 1.3), FRotator(0, Yaw, 0));
        }
        for (int32 Wave = 0; Wave < 40; ++Wave)
        {
            Watch.Place(Foam, FVector(Detail.FRandRange(1460, 4300), Detail.FRandRange(-4120, 4120), SeaLevel + 1.2),
                FVector(Detail.FRandRange(3, 8), Detail.FRandRange(42, 138), 0.5), FRotator(0, Detail.FRandRange(-14, 14), 0));
        }
        Watch.Place(NearIsland, FVector(1560, -2210, -276), FVector(870, 1060, 526), FRotator(0, -22, 0));
        Watch.Place(NearIsland, FVector(1960, 2370, -270), FVector(970, 1580, 689), FRotator(0, 39, 0));
        Watch.Place(Island, FVector(8650, -5690, -482), FVector(8600, 6030, 2320), FRotator(0, -19, 0));
        Watch.Place(Island, FVector(13000, 5980, -329), FVector(13600, 7020, 1960), FRotator(0, 19, 0));
        Watch.Place(Island, FVector(20500, -7800, -534), FVector(17800, 9200, 2910), FRotator(0, 27, 0));
        for (int32 Plant = 0; Plant < 68; ++Plant)
        {
            const double Side = Plant % 2 == 0 ? -1.0 : 1.0;
            const double X = Detail.FRandRange(-1010, 1110);
            const double Y = Side * Detail.FRandRange(950, 1160);
            const double Radius = Detail.FRandRange(18, 64);
            Watch.Place(Plant % 3 == 1 ? DarkHedges : Hedges, FVector(X, Y, 1), FVector(Radius * 2.0, Radius, Radius * 0.64));
        }
    }

    void BuildShelter(FWatchScenery& Watch, UStaticMesh& Cube)
    {
        auto& Basalt = Watch.Group(Cube, TEXT("WatchBasaltPlinths"), TEXT("66736D"));
        auto& Wall = Watch.Group(Cube, TEXT("WatchLimeWalls"), TEXT("C6BBA2"));
        auto& Wood = Watch.Group(Cube, TEXT("WatchTreatedTimber"), TEXT("6F5245"));
        auto& Teal = Watch.Group(Cube, TEXT("WatchEnamelEaves"), TEXT("436D65"));
        const FVector Site(-150, -856, 0);
        Watch.Place(Basalt, Site + FVector(0, 0, 10), FVector(490, 311, 20));
        Watch.Place(Wall, Site + FVector(4, -133, 120), FVector(449, 25, 207));
        Watch.Place(Wood, Site + FVector(108, -112, 87), FVector(142, 18, 96));
        Watch.Place(Teal, Site + FVector(111, -100, 98), FVector(111, 8, 66));
        for (const double X : {-208.0, 206.0})
        {
            for (const double Y : {-112.0, 113.0})
            {
                Watch.Place(Wood, Site + FVector(X, Y, 128), FVector(26, 26, 224));
            }
            Watch.Place(Wood, Site + FVector(X, 0, 240), FVector(30, 286, 28));
        }
        Watch.Place(Wood, Site + FVector(0, 117, 239), FVector(441, 28, 23));
        Watch.Place(Teal, Site + FVector(0, -86, 262), FVector(535, 191, 18), FRotator(0, 0, 15));
        Watch.Place(Teal, Site + FVector(0, 86, 262), FVector(535, 191, 18), FRotator(0, 0, -15));
        Watch.Place(Teal, Site + FVector(0, 0, 290), FVector(544, 39, 18));

        for (int32 Block = -4; Block <= 4; ++Block)
        {
            const double Y = Block * 237.0;
            if (FMath::Abs(Y) < 210.0)
            {
                continue;
            }
            Watch.Place(Basalt, FVector(1130, Y, 15), FVector(54, 222, 30));
            Watch.Place(Wall, FVector(1130, Y - 102, 50), FVector(30, 34, 69));
            Watch.Place(Wood, FVector(1130, Y, 72), FVector(28, 228, 11));
        }
    }

    void BuildConsoles(FWatchScenery& Watch, UStaticMesh& Cube)
    {
        auto& Walk = Watch.Group(Cube, TEXT("WatchInspectionPavers"), TEXT("AA9F8B"), false);
        auto& SurveyPad = Watch.Group(Cube, TEXT("WatchSurveyTiles"), TEXT("516E70"), false);
        auto& SurveyTrim = Watch.Group(Cube, TEXT("WatchSurveyInsets"), TEXT("8ABABA"), false);
        auto& PulsePad = Watch.Group(Cube, TEXT("WatchDeflectionTiles"), TEXT("967453"), false);
        auto& PulseTrim = Watch.Group(Cube, TEXT("WatchDeflectionInsets"), TEXT("DFB987"), false);
        auto& Panel = Watch.Group(Cube, TEXT("WatchConsoleHousing"), TEXT("3E5152"));
        auto& SurveyDisplay = Watch.Group(Cube, TEXT("WatchSurveyDisplay"), TEXT("95D0CD"), false, 0.4f);
        auto& DeflectDisplay = Watch.Group(Cube, TEXT("WatchDeflectionDisplay"), TEXT("EBC589"), false, 0.4f);

        for (int32 Tile = -7; Tile <= 8; ++Tile)
        {
            Watch.Place(Walk, FVector(Tile * 119, 0, 0.2), FVector(115, 117, 1.5));
        }
        for (const double Side : {-1.0, 1.0})
        {
            const bool bSurvey = Side < 0.0;
            const double Y = Side * 270.0;
            auto& Pad = bSurvey ? SurveyPad : PulsePad;
            auto& Trim = bSurvey ? SurveyTrim : PulseTrim;
            auto& Display = bSurvey ? SurveyDisplay : DeflectDisplay;
            Watch.Place(Pad, FVector(-225, Y, 0.8), FVector(545, 211, 2.5));
            for (const double Rail : {-1.0, 1.0})
            {
                Watch.Place(Trim, FVector(-225, Y + Rail * 96, 2.3), FVector(530, 4.2, 0.7));
                Watch.Place(Trim, FVector(-160, Y + Rail * 19, 2.4), FVector(31, 8, 0.8));
            }
            for (const double Distance : {-400.0, -300.0})
            {
                Watch.Place(Trim, FVector(Distance, Y - 25, 2.4), FVector(74, 4.5, 0.8), FRotator(0, 38, 0));
                Watch.Place(Trim, FVector(Distance, Y + 25, 2.4), FVector(74, 4.5, 0.8), FRotator(0, -38, 0));
            }

            Watch.Place(Panel, FVector(50, Y, 12), FVector(96, 104, 24));
            Watch.Place(Panel, FVector(58, Y, 48), FVector(61, 74, 73));
            Watch.Place(Panel, FVector(51, Y, 92), FVector(85, 121, 17), FRotator(13, 0, 0));
            Watch.Place(Display, FVector(43, Y, 102), FVector(43, 62, 3), FRotator(13, 0, 0));
            Watch.Place(Trim, FVector(51, Y - 46, 101), FVector(8, 9, 4));
            Watch.Place(Trim, FVector(71, Y + 43, 107), FVector(9, 15, 4));
            Watch.Place(Panel, FVector(110, Y, 164), FVector(14, 163, 46));
            Watch.Place(Panel, FVector(116, Y - 51, 85), FVector(11, 12, 170));
            Watch.Place(Panel, FVector(116, Y + 51, 85), FVector(11, 12, 170));
            Watch.Place(Trim, FVector(102, Y, 147), FVector(3, 144, 4));
            Watch.AddText(bSurvey ? TEXT("SurveyName") : TEXT("DeflectionName"),
                bSurvey ? NSLOCTEXT("RiverlightCoastalWatch", "Survey", "Survey") : NSLOCTEXT("RiverlightCoastalWatch", "Deflection", "Deflection"),
                FVector(101, Y, 165));
        }
    }

    void BuildDish(FWatchScenery& Watch, const TCHAR* Name, const FVector& Center, double Scale, bool bDeflector)
    {
        UProceduralMeshComponent* Body = NewObject<UProceduralMeshComponent>(&Watch.Owner, Name);
        Watch.Owner.AddInstanceComponent(Body);
        Body->SetupAttachment(Watch.Owner.GetRootComponent());
        Body->SetMobility(EComponentMobility::Static);
        Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Body->SetGenerateOverlapEvents(false);

        const FVector Right = FVector::RightVector;
        const FVector Cross = FVector::CrossProduct(AntennaAim, Right);
        const FVector2D Shape[] = {{-20, 12}, {-13, 42}, {2, 68}, {20, 86}, {25, 87},
            {25, 80}, {11, 62}, {-1, 40}, {-10, 13}, {-20, 12}};
        struct FBand
        {
            TArray<FVector> Vertices;
            TArray<int32> Indices;
            TArray<FVector> Normals;
        };
        FBand Bands[3];
        constexpr int32 Segments = 40;
        for (int32 Ring = 1; Ring < UE_ARRAY_COUNT(Shape); ++Ring)
        {
            FBand& Band = Bands[Ring <= 3 ? 0 : Ring <= 5 ? 1 : 2];
            for (int32 Segment = 0; Segment < Segments; ++Segment)
            {
                const double First = UE_DOUBLE_TWO_PI * Segment / Segments;
                const double Last = UE_DOUBLE_TWO_PI * (Segment + 1) / Segments;
                const FVector A = FMath::Cos(First) * Right + FMath::Sin(First) * Cross;
                const FVector B = FMath::Cos(Last) * Right + FMath::Sin(Last) * Cross;
                const FVector2D Back = Shape[Ring - 1] * Scale;
                const FVector2D Front = Shape[Ring] * Scale;
                TArray<FVector> Points{Center + AntennaAim * Back.X + A * Back.Y, Center + AntennaAim * Front.X + A * Front.Y,
                    Center + AntennaAim * Front.X + B * Front.Y, Center + AntennaAim * Back.X + B * Back.Y};
                FVector Normal = FVector::CrossProduct(Points[2] - Points[0], Points[1] - Points[0]).GetSafeNormal();
                const FVector Wanted = Ring <= 3 ? A + B - AntennaAim : Ring <= 5 ? A + B + AntennaAim : AntennaAim - (A + B) * 0.5;
                if (FVector::DotProduct(Normal, Wanted) < 0.0)
                {
                    Algo::Reverse(Points);
                    Normal = -Normal;
                }
                const int32 Start = Band.Vertices.Num();
                Band.Vertices.Append(Points);
                Band.Normals.Append({Normal, Normal, Normal, Normal});
                Band.Indices.Append({Start, Start + 1, Start + 2, Start, Start + 2, Start + 3});
            }
        }

        const TCHAR* Colors[] = {bDeflector ? TEXT("B57653") : TEXT("7D9692"), TEXT("E3D4B2"), TEXT("688487")};
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Bands); ++Index)
        {
            const FBand& Band = Bands[Index];
            Body->CreateMeshSection_LinearColor(Index, Band.Vertices, Band.Indices, Band.Normals, {}, {}, {}, false);
            Body->SetMaterial(Index, Tint(*Body, Watch.Base, Colors[Index], 0.55f));
        }
        Body->RegisterComponent();
    }

    void BuildInstruments(FWatchScenery& Watch, UStaticMesh& Cube, UStaticMesh& Cylinder, UStaticMesh& Sphere)
    {
        auto& Footing = Watch.Group(Cube, TEXT("WatchDishFootings"), TEXT("AFA48E"));
        auto& Frame = Watch.Group(Cube, TEXT("WatchDishBracing"), TEXT("4D6060"));
        auto& Mast = Watch.Group(Cylinder, TEXT("WatchDishGimbals"), TEXT("587371"));
        auto& Glass = Watch.Group(Sphere, TEXT("WatchDishGlass"), TEXT("8ED4D2"), false, 0.3f);
        for (const double Side : {-1.0, 1.0})
        {
            const double Y = Side * 450.0;
            const FVector Center(970, Y, 276);
            Watch.Place(Footing, FVector(944, Y, 12), FVector(168, 150, 24));
            Watch.Place(Mast, FVector(932, Y, 41), FVector(92, 92, 58));
            Watch.Place(Mast, FVector(932, Y, 144), FVector(47, 47, 196));
            Watch.Place(Frame, FVector(939, Y, 221), FVector(82, 69, 33));
            for (const double Brace : {-1.0, 1.0})
            {
                Watch.Place(Frame, FVector(932, Y + Brace * 32, 101), FVector(14, 12, 149), FRotator(0, 0, Brace * 20));
            }
            const FVector Mount = Center - AntennaAim * 13.0;
            Watch.Place(Mast, Mount, FVector(41, 41, 53), FRotationMatrix::MakeFromZ(AntennaAim).Rotator());
            const FVector Aperture = Side > 0.0 ? FVector(992, 450, 289) : Center + AntennaAim * 23.0;
            Watch.Place(Glass, Aperture, FVector(19, 19, 17), FRotationMatrix::MakeFromZ(AntennaAim).Rotator());
            BuildDish(Watch, Side > 0.0 ? TEXT("DeflectionDish") : TEXT("SurveyDish"), Center, Side > 0.0 ? 1.0 : 0.89, Side > 0.0);
        }
    }
}

void BuildRiverlightCoastalWatch(UWorld& World)
{
    for (TActorIterator<AActor> It(&World); It; ++It)
    {
        if (It->ActorHasTag(SceneTag))
        {
            return;
        }
    }

    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (!Cube)
    {
        UE_LOG(LogRiverlightCoastalWatch, Error, TEXT("Coastal Watch could not load its collision floor mesh."));
        return;
    }
    AActor* Owner = World.SpawnActor<AActor>(FVector::ZeroVector, FRotator::ZeroRotator);
    if (!Owner)
    {
        return;
    }
    Owner->Tags.Add(SceneTag);
    USceneComponent* Root = NewObject<USceneComponent>(Owner, TEXT("CoastalWatchRoot"));
    Owner->SetRootComponent(Root);
    Owner->AddInstanceComponent(Root);
    Root->SetMobility(EComponentMobility::Static);
    Root->RegisterComponent();

    UStaticMeshComponent* Floor = NewObject<UStaticMeshComponent>(Owner, TEXT("WatchCollisionFloor"));
    Owner->AddInstanceComponent(Floor);
    Floor->SetupAttachment(Root);
    Floor->SetMobility(EComponentMobility::Static);
    Floor->SetStaticMesh(Cube);
    Floor->SetRelativeLocation(FVector(50, 0, -180));
    Floor->SetRelativeScale3D(FVector(23, 24.8, 3.6));
    Floor->SetCollisionProfileName(TEXT("BlockAll"));
    Floor->SetGenerateOverlapEvents(false);
    Floor->RegisterComponent();
    UE_LOG(LogRiverlightCoastalWatch, Display, TEXT("Coastal Watch floor z_cm=0 bounds_x_cm=[-1100,1200] bounds_y_cm=[-1240,1240] net_mode=%d"), World.GetNetMode());
    if (World.GetNetMode() == NM_DedicatedServer)
    {
        return;
    }

    UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Sphere || !Cylinder || !Material)
    {
        UE_LOG(LogRiverlightCoastalWatch, Error, TEXT("Coastal Watch floor built but scenery assets are unavailable."));
        return;
    }
    Floor->SetMaterial(0, Tint(*Floor, *Material, TEXT("99997D"), 0.86f));
    FWatchScenery Watch{*Owner, *Material};
    BuildLandscape(Watch, *Cube, *Sphere);
    BuildShelter(Watch, *Cube);
    BuildConsoles(Watch, *Cube);
    BuildInstruments(Watch, *Cube, *Cylinder, *Sphere);
    LightHeadland(World);
    UE_LOG(LogRiverlightCoastalWatch, Display, TEXT("Coastal Watch scenery instances=%d survey=(-160,-270,0) deflection=(-160,270,0) aperture=(992,450,289)"), Watch.Instances);
}
