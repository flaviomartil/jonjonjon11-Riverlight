#include "RiverlightSunlitRuin.h"
#include "RiverlightCyberspace.h"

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
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/Color.h"
#include "Math/RandomStream.h"
#include "Math/RotationMatrix.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightRuin, Log, All);

namespace
{
    struct FRuinPalette
    {
        explicit FRuinPalette(AActor& Owner)
            : Owner(Owner)
        {
            Root = NewObject<USceneComponent>(&Owner, TEXT("SunlitRuinRoot"));
            Owner.SetRootComponent(Root);
            Owner.AddInstanceComponent(Root);
            Root->SetMobility(EComponentMobility::Static);
            Root->RegisterComponent();
        }

        UInstancedStaticMeshComponent* Group(const TCHAR* Name, UStaticMesh* Mesh, const TCHAR* Color, bool bSolid = false, bool bShadows = true)
        {
            UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(&Owner, Name);
            Owner.AddInstanceComponent(Component);
            Component->SetupAttachment(Root);
            Component->SetMobility(EComponentMobility::Static);
            Component->SetStaticMesh(Mesh);
            Component->SetCollisionProfileName(bSolid ? TEXT("BlockAll") : TEXT("NoCollision"));
            Component->SetGenerateOverlapEvents(false);
            Component->SetCastShadow(bShadows);
            if (BaseMaterial)
            {
                UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(BaseMaterial, Component);
                Material->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FColor::FromHex(Color)));
                Material->SetScalarParameterValue(TEXT("Roughness"), 0.83f);
                Component->SetMaterial(0, Material);
            }
            Component->RegisterComponent();
            ++Groups;
            return Component;
        }

        void Place(UInstancedStaticMeshComponent* Component, const FVector& Center, const FVector& Size, const FRotator& Rotation = FRotator::ZeroRotator)
        {
            Component->AddInstance(FTransform(Rotation, Center, Size / 100.0));
            ++Objects;
        }

        AActor& Owner;
        USceneComponent* Root;
        UMaterialInterface* BaseMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
        int32 Groups = 0;
        int32 Objects = 0;
    };

    bool HasAuthoredMesh(UWorld& World, FName Tag)
    {
        TArray<AActor*> Actors;
        UGameplayStatics::GetAllActorsWithTag(&World, Tag, Actors);
        for (const AActor* Actor : Actors)
        {
            if (const AStaticMeshActor* MeshActor = Cast<AStaticMeshActor>(Actor))
            {
                if (MeshActor->GetStaticMeshComponent()->GetStaticMesh())
                {
                    return true;
                }
            }
        }
        return false;
    }

    void LightRuin(UWorld& World)
    {
        World.SpawnActor<ASkyAtmosphere>(FVector::ZeroVector, FRotator::ZeroRotator);

        if (ADirectionalLight* Sun = World.SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-41.0, 32.0, 0.0)))
        {
            UDirectionalLightComponent* Light = CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
            Light->SetMobility(EComponentMobility::Movable);
            Light->SetLightColor(FLinearColor(1.0f, 0.91f, 0.77f));
            Light->SetIntensity(32000.0f);
            Light->SetAtmosphereSunLight(true);
        }

        if (ASkyLight* Sky = World.SpawnActor<ASkyLight>(FVector::ZeroVector, FRotator::ZeroRotator))
        {
            USkyLightComponent* Light = Sky->GetLightComponent();
            Light->SetMobility(EComponentMobility::Movable);
            Light->SetIntensity(1.25f);
            Light->SetLowerHemisphereColor(FLinearColor(0.065f, 0.085f, 0.10f));
            Light->RecaptureSky();
        }

        if (AExponentialHeightFog* Haze = World.SpawnActor<AExponentialHeightFog>(FVector(0.0, 0.0, -75.0), FRotator::ZeroRotator))
        {
            UExponentialHeightFogComponent* Fog = Haze->GetComponent();
            Fog->SetFogDensity(0.018f);
            Fog->SetFogHeightFalloff(0.20f);
            Fog->SetStartDistance(1000.0f);
            Fog->SetFogInscatteringColor(FLinearColor(0.24f, 0.37f, 0.48f));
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
}

void BuildRiverlightSunlitRuin(UWorld& World, bool bCyberArrival)
{
    if (bCyberArrival && RiverlightCyberspace::BuildArrival(World))
    {
        return;
    }
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    UStaticMesh* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
    if (!Cube || !Sphere || !Cylinder || !Cone)
    {
        UE_LOG(LogRiverlightRuin, Error, TEXT("Sunlit Ruin could not load the Unreal basic shape meshes."));
        return;
    }

    AActor* Stage = World.SpawnActor<AActor>(FVector::ZeroVector, FRotator::ZeroRotator);
    if (!Stage)
    {
        return;
    }
    Stage->Tags.Add(TEXT("RiverlightSunlitRuin"));
    FRuinPalette Ruin(*Stage);
    FRandomStream Layout(71030);

    UInstancedStaticMeshComponent* Ground = Ruin.Group(TEXT("MeadowFloor"), Cube, TEXT("849766"), true);
    Ruin.Place(Ground, FVector(1450.0, 0.0, -50.0), FVector(8100.0, 6000.0, 100.0));

    UInstancedStaticMeshComponent* Flagstones[] = {
        Ruin.Group(TEXT("PaleFlagstones"), Cube, TEXT("BEAB90")),
        Ruin.Group(TEXT("MidFlagstones"), Cube, TEXT("AF9A81")),
        Ruin.Group(TEXT("LightFlagstones"), Cube, TEXT("CFC4A8"))
    };
    UInstancedStaticMeshComponent* Border = Ruin.Group(TEXT("GreenStoneInlay"), Cube, TEXT("4A6561"));
    UInstancedStaticMeshComponent* Brass = Ruin.Group(TEXT("BronzeInlay"), Cube, TEXT("B5885D"));
    for (int32 Row = 0; Row < 19; ++Row)
    {
        const double X = -1100.0 + Row * 115.0;
        for (int32 Column = -1; Column <= 1; ++Column)
        {
            const double Y = Column * 91.0 + Layout.FRandRange(-1.2f, 1.2f);
            Ruin.Place(Flagstones[Layout.RandRange(0, 2)], FVector(X, Y, -0.4), FVector(112.0, 87.0, 3.0),
                FRotator(0.0, Layout.FRandRange(-0.55f, 0.55f), 0.0));
        }
        for (const double Side : {-1.0, 1.0})
        {
            Ruin.Place(Border, FVector(X, 145.0 * Side, 0.2), FVector(110.0, 9.0, 3.0));
            if (Row % 3 == 1)
            {
                Ruin.Place(Brass, FVector(X, 160.0 * Side, 0.6), FVector(10.0, 10.0, 3.0), FRotator(0.0, 45.0, 0.0));
            }
        }
    }

    UInstancedStaticMeshComponent* PaleStone = Ruin.Group(TEXT("CutLimestone"), Cube, TEXT("CFBA9A"), true);
    UInstancedStaticMeshComponent* WarmStone = Ruin.Group(TEXT("WeatheredLimestone"), Cube, TEXT("AA957C"), true);
    UInstancedStaticMeshComponent* DarkStone = Ruin.Group(TEXT("BasaltCoping"), Cube, TEXT("55645E"), true);
    UInstancedStaticMeshComponent* Rubble = Ruin.Group(TEXT("LooseMasonry"), Cube, TEXT("948674"));
    UInstancedStaticMeshComponent* Copper = Ruin.Group(TEXT("OxidizedCopper"), Cylinder, TEXT("4A7667"));
    for (const double Side : {-1.0, 1.0})
    {
        const double ArchY = Side * 410.0;
        const double ArchX = Side < 0.0 ? 585.0 : 330.0;
        for (const double Leg : {-1.0, 1.0})
        {
            const double PierY = ArchY + Leg * 98.0;
            Ruin.Place(DarkStone, FVector(ArchX, PierY, 17.0), FVector(99.0, 93.0, 34.0));
            for (int32 Course = 0; Course < 5; ++Course)
            {
                Ruin.Place(Course % 3 == 1 ? WarmStone : PaleStone, FVector(ArchX, PierY, 49.0 + Course * 29.1), FVector(75.0, 58.0, 27.5));
            }
            Ruin.Place(DarkStone, FVector(ArchX, PierY, 182.0), FVector(86.0, 71.0, 14.0));
        }

        for (int32 Segment = 0; Segment <= 8; ++Segment)
        {
            if (Side < 0.0 && (Segment == 2 || Segment == 3))
            {
                continue;
            }
            const double Degrees = 180.0 * Segment / 8.0;
            const double Radians = FMath::DegreesToRadians(Degrees);
            const FVector Center(ArchX, ArchY + 98.0 * FMath::Cos(Radians), 185.0 + 98.0 * FMath::Sin(Radians));
            Ruin.Place(Segment % 3 == 1 ? WarmStone : PaleStone, Center, FVector(79.0, 47.0, 40.0), FRotator(0.0, 0.0, Degrees - 90.0));
        }

        const double RimY = Side * 555.0;
        for (int32 Course = 0; Course < 3; ++Course)
        {
            for (int32 Block = 0; Block < 8 - Course * 2; ++Block)
            {
                const double BlockX = 140.0 + (Block + 0.5 * Course) * 82.0;
                Ruin.Place(Course == 2 ? DarkStone : WarmStone, FVector(BlockX, RimY, 15.0 + Course * 30.0), FVector(79.0, 58.0, 29.0));
            }
        }
        for (int32 Fragment = 0; Fragment < 16; ++Fragment)
        {
            const double Size = Layout.FRandRange(16.0f, 49.0f);
            Ruin.Place(Rubble, FVector(Layout.FRandRange(190.0f, 800.0f), Side * Layout.FRandRange(265.0f, 565.0f), 5.0 + Size * 0.17),
                FVector(Size, Size * 0.68, Size * 0.39), FRotator(0.0, Layout.FRandRange(0.0f, 180.0f), 0.0));
        }
    }

    for (const double Y : {-272.0, 266.0})
    {
        const double X = Y < 0.0 ? -190.0 : -130.0;
        Ruin.Place(DarkStone, FVector(X, Y, 12.0), FVector(58.0, 58.0, 24.0));
        Ruin.Place(PaleStone, FVector(X, Y, 60.0), FVector(39.0, 42.0, 73.0));
        Ruin.Place(DarkStone, FVector(X, Y, 101.0), FVector(46.0, 48.0, 9.0));
        Ruin.Place(Copper, FVector(X, Y, 111.0), FVector(35.0, 35.0, 15.0));
        Ruin.Place(Brass, FVector(X - 20.0, Y, 72.0), FVector(3.0, 16.0, 24.0));
    }

    UInstancedStaticMeshComponent* Trunks = Ruin.Group(TEXT("MeadowTreeTrunks"), Cylinder, TEXT("685545"));
    UInstancedStaticMeshComponent* Branches = Ruin.Group(TEXT("MeadowTreeBranches"), Cylinder, TEXT("827256"));
    UInstancedStaticMeshComponent* Foliage[] = {
        Ruin.Group(TEXT("DeepLeafClumps"), Sphere, TEXT("405F51")),
        Ruin.Group(TEXT("SageLeafClumps"), Sphere, TEXT("6A825F")),
        Ruin.Group(TEXT("SunLeafClumps"), Sphere, TEXT("9A9C61"))
    };
    const bool bAuthoredFoliage = HasAuthoredMesh(World, TEXT("RiverlightSunlitFoliage"));
    if (bAuthoredFoliage)
    {
        Trunks->SetVisibility(false);
        Branches->SetVisibility(false);
        for (UInstancedStaticMeshComponent* Proxy : Foliage)
        {
            Proxy->SetVisibility(false);
        }
    }
    const FVector TreeSites[] = {
        FVector(-380.0, -630.0, 295.0), FVector(-155.0, 648.0, 245.0), FVector(355.0, -754.0, 280.0),
        FVector(795.0, 724.0, 320.0), FVector(920.0, -882.0, 238.0), FVector(1190.0, -583.0, 225.0),
        FVector(1395.0, 420.0, 235.0), FVector(1520.0, 980.0, 264.0), FVector(1730.0, -1300.0, 270.0)
    };
    for (const FVector& Tree : TreeSites)
    {
        const double Height = Tree.Z;
        Ruin.Place(Trunks, FVector(Tree.X, Tree.Y, Height * 0.40), FVector(24.0, 24.0, Height * 0.82), FRotator(-4.0, 0.0, 4.0));
        for (int32 Crown = 0; Crown < 4; ++Crown)
        {
            const double Degrees = 96.0 * Crown + Tree.X * 0.14;
            const double Radians = FMath::DegreesToRadians(Degrees);
            const FVector Direction(FMath::Cos(Radians), FMath::Sin(Radians), 0.0);
            const FVector BranchBase(Tree.X, Tree.Y, Height * 0.60);
            const FVector BranchTip = BranchBase + Direction * (Height * 0.30) + FVector(0.0, 0.0, Height * 0.37 + Crown * 12.0);
            const FVector Branch = BranchTip - BranchBase;
            const FRotator BranchRotation = FRotationMatrix::MakeFromZ(Branch.GetSafeNormal()).Rotator();
            Ruin.Place(Branches, (BranchBase + BranchTip) * 0.5, FVector(10.0, 10.0, Branch.Size()), BranchRotation);
            Ruin.Place(Foliage[Crown % 3], BranchTip + Direction * 26.0, FVector(Height * 0.56, Height * 0.51, Height * 0.42),
                FRotator(5.0, Degrees, -9.0));
        }
        Ruin.Place(Foliage[1], FVector(Tree.X, Tree.Y, Height + 54.0), FVector(Height * 0.56, Height * 0.59, Height * 0.41));
    }

    UInstancedStaticMeshComponent* Grass = Ruin.Group(TEXT("CourtGrasses"), Cone, TEXT("617F53"), false, false);
    UInstancedStaticMeshComponent* FlowerStem = Ruin.Group(TEXT("FlowerStems"), Cylinder, TEXT("516C44"), false, false);
    UInstancedStaticMeshComponent* Flowers[] = {
        Ruin.Group(TEXT("MeadowPink"), Sphere, TEXT("B96F78"), false, false),
        Ruin.Group(TEXT("MeadowGold"), Sphere, TEXT("E4BE72"), false, false),
        Ruin.Group(TEXT("MeadowCream"), Sphere, TEXT("E4CEAE"), false, false)
    };
    for (int32 Plant = 0; !bAuthoredFoliage && Plant < 425; ++Plant)
    {
        const double X = Layout.FRandRange(-1140.0f, 1160.0f);
        const double Side = Plant % 2 == 0 ? -1.0 : 1.0;
        const double Y = Side * Layout.FRandRange(177.0f, Plant % 3 == 0 ? 760.0f : 298.0f);
        const double Height = Layout.FRandRange(8.0f, 27.0f);
        Ruin.Place(Grass, FVector(X, Y, Height * 0.43), FVector(7.0, 8.0, Height), FRotator(Layout.FRandRange(-14.0f, 15.0f), 0.0, 12.0));
        if (Plant % 4 != 0)
        {
            continue;
        }
        const double StemHeight = Height + 9.0;
        Ruin.Place(FlowerStem, FVector(X + 9.0, Y, StemHeight * 0.5), FVector(1.9, 1.9, StemHeight));
        Ruin.Place(Flowers[(Plant / 4) % 3], FVector(X + 9.0, Y, StemHeight), FVector(11.0, 10.0, 6.0));
    }

    UInstancedStaticMeshComponent* CoastalBluff = Ruin.Group(TEXT("CoastalBluffs"), Sphere, TEXT("637E73"), false, false);
    UInstancedStaticMeshComponent* ForeHills = Ruin.Group(TEXT("MeadowHills"), Sphere, TEXT("819678"), false, false);
    UInstancedStaticMeshComponent* FarRidges = Ruin.Group(TEXT("FarRidges"), Sphere, TEXT("678894"), false, false);
    Ruin.Place(CoastalBluff, FVector(2430.0, -1110.0, -155.0), FVector(2660.0, 2020.0, 690.0), FRotator(0.0, 22.0, 0.0));
    Ruin.Place(ForeHills, FVector(2205.0, 1310.0, -230.0), FVector(2140.0, 2500.0, 750.0), FRotator(0.0, 35.0, 0.0));
    Ruin.Place(ForeHills, FVector(2900.0, 650.0, -300.0), FVector(2100.0, 1660.0, 670.0), FRotator(0.0, -24.0, 0.0));
    Ruin.Place(FarRidges, FVector(4880.0, -2110.0, -275.0), FVector(2880.0, 3200.0, 1040.0));
    Ruin.Place(FarRidges, FVector(6170.0, 2450.0, -210.0), FVector(3900.0, 4200.0, 1390.0), FRotator(0.0, 39.0, 0.0));
    FarRidges->SetVisibility(!HasAuthoredMesh(World, TEXT("RiverlightSunlitHeadlands")));

    UInstancedStaticMeshComponent* Tower = Ruin.Group(TEXT("SurveyTowerLimestone"), Cylinder, TEXT("C0AB87"));
    UInstancedStaticMeshComponent* TowerRoof = Ruin.Group(TEXT("SurveyTowerCopper"), Cone, TEXT("537B75"));
    Ruin.Place(Tower, FVector(2440.0, -1110.0, 275.0), FVector(108.0, 108.0, 222.0));
    Ruin.Place(Tower, FVector(2440.0, -1110.0, 388.0), FVector(147.0, 147.0, 22.0));
    Ruin.Place(DarkStone, FVector(2390.0, -1110.0, 345.0), FVector(12.0, 22.0, 36.0));
    Ruin.Place(TowerRoof, FVector(2440.0, -1110.0, 432.0), FVector(148.0, 148.0, 78.0));
    Ruin.Place(Copper, FVector(2440.0, -1110.0, 476.0), FVector(8.0, 8.0, 17.0));

    // Keep collision and original dimensions while replacing the rendered surfaces.
    if (auto* GroundSurface = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Riverlight/Art/SunlitRuin/Materials/M_MeadowGround.M_MeadowGround")))
    {
        Ground->SetMaterial(0, GroundSurface);
        ForeHills->SetMaterial(0, GroundSurface);
    }
    if (auto* StoneSurface = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Riverlight/Art/SunlitRuin/Materials/M_RuinStone.M_RuinStone")))
    {
        PaleStone->SetMaterial(0, StoneSurface);
        WarmStone->SetMaterial(0, StoneSurface);
        Rubble->SetMaterial(0, StoneSurface);
        CoastalBluff->SetMaterial(0, StoneSurface);
    }
    if (auto* PathSurface = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Riverlight/Art/FieldGallery/Materials/M_GallerySlate.M_GallerySlate")))
    {
        for (UInstancedStaticMeshComponent* Flagstone : Flagstones)
        {
            Flagstone->SetMaterial(0, PathSurface);
        }
    }
    LightRuin(World);
    UE_LOG(LogRiverlightRuin, Display, TEXT("Sunlit Ruin runtime scene ready: %d authored instances across %d mesh groups."), Ruin.Objects, Ruin.Groups);
}
