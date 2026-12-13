#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/BoxComponent.h"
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
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/RotationMatrix.h"
#include "ProceduralMeshComponent.h"

namespace RiverlightSunbreakArt
{
    enum class EFinish : uint8
    {
        Sand, Pavers, Cream, White, Timber, Coral, Orange, Pink, Mint, Seafoam, Blue, DeepBlue,
        Glass, Asphalt, Grass, CourtRed, CourtBlue, SkiPack, BoardwalkSlate, SignalJade, SignalGold, Count
    };

    enum class EShape : uint8 { Cube, Cylinder, Sphere };

    const FLinearColor Colors[] = {
        {.70f, .49f, .255f}, {.57f, .45f, .34f}, {.86f, .72f, .47f}, {.94f, .89f, .69f},
        {.31f, .152f, .093f}, {.89f, .267f, .198f}, {.94f, .44f, .08f}, {.75f, .25f, .48f},
        {.145f, .61f, .39f}, {.38f, .75f, .58f}, {.081f, .46f, .73f}, {.074f, .155f, .27f},
        {.039f, .203f, .27f}, {.079f, .099f, .128f}, {.25f, .45f, .079f}, {.55f, .171f, .085f},
        {.091f, .335f, .41f}, {.65f, .82f, .93f}, {.91f, .78f, .59f}, {.40f, 1.01f, .68f}, {1.45f, .63f, .16f}
    };
    static_assert(UE_ARRAY_COUNT(Colors) == static_cast<int32>(EFinish::Count));

    struct FBatch
    {
        UInstancedStaticMeshComponent* Component = nullptr;
        TArray<FTransform> Transforms;
    };

    struct FScene
    {
        FScene(AActor& InOwner, const FVector& InOrigin) : Owner(InOwner), Origin(InOrigin) {}

        AActor& Owner;
        const FVector Origin;
        UStaticMesh* Meshes[3] = {};
        UMaterialInterface* Alloy = nullptr;
        UMaterialInterface* Emitter = nullptr;
        UMaterialInterface* BoardwalkSlate = nullptr;
        UMaterialInterface* ShopPlaster = nullptr;
        UMaterialInterface* PierTimber = nullptr;
        TMap<int32, FBatch> Batches;

        template<class T>
        T& NewPart(const TCHAR* Name)
        {
            T* Part = NewObject<T>(&Owner, Name);
            Owner.AddInstanceComponent(Part);
            Part->SetupAttachment(Owner.GetRootComponent());
            Part->SetMobility(EComponentMobility::Static);
            return *Part;
        }

        UMaterialInterface* Tint(FLinearColor Color, bool bGlow = false, float Roughness = .80f)
        {
            UMaterialInterface* Base = bGlow && Emitter ? Emitter : Alloy;
            if (UMaterialInstanceDynamic* Paint = Base ? UMaterialInstanceDynamic::Create(Base, &Owner) : nullptr)
            {
                Paint->SetVectorParameterValue(TEXT("Color"), Color);
                Paint->SetScalarParameterValue(TEXT("Roughness"), Roughness);
                Paint->SetScalarParameterValue(TEXT("Metallic"), .0f);
                return Paint;
            }
            return nullptr;
        }

        UMaterialInterface* TintedSurface(UMaterialInterface* Parent, FLinearColor Color)
        {
            if (UMaterialInstanceDynamic* Paint = Parent ? UMaterialInstanceDynamic::Create(Parent, &Owner) : nullptr)
            {
                Paint->SetVectorParameterValue(TEXT("Tint"), Color);
                return Paint;
            }
            return nullptr;
        }

        void CollisionBox(FName Name, FVector Center, FVector Size)
        {
            UBoxComponent& Proxy = NewPart<UBoxComponent>(*Name.ToString());
            Proxy.SetBoxExtent(Size * .5, false);
            Proxy.SetRelativeLocation(Center);
            Proxy.SetCollisionProfileName(TEXT("BlockAll"));
            Proxy.SetGenerateOverlapEvents(false);
            Proxy.SetCanEverAffectNavigation(false);
            Proxy.RegisterComponent();
        }

        void Part(EShape Shape, EFinish Finish, FVector At, FVector Size,
            const FRotator& Rotation = FRotator::ZeroRotator, bool bCollision = false)
        {
            const int32 ShapeIndex = static_cast<int32>(Shape);
            const int32 FinishIndex = static_cast<int32>(Finish);
            const int32 Key = ShapeIndex * 100 + FinishIndex * 2 + static_cast<int32>(bCollision);
            FBatch& Batch = Batches.FindOrAdd(Key);
            if (!Batch.Component)
            {
                const FString Name = FString::Printf(TEXT("SunbreakBatch_%d"), Key);
                UInstancedStaticMeshComponent& Component = NewPart<UInstancedStaticMeshComponent>(*Name);
                Component.SetStaticMesh(Meshes[ShapeIndex]);
                UMaterialInterface* Paint = Finish == EFinish::BoardwalkSlate
                    ? TintedSurface(BoardwalkSlate, Colors[FinishIndex]) : nullptr;
                if (!Paint)
                {
                    Paint = Tint(Colors[FinishIndex], Finish >= EFinish::SignalJade);
                }
                if (Paint) { Component.SetMaterial(0, Paint); }
                Component.SetCollisionProfileName(bCollision ? TEXT("BlockAll") : TEXT("NoCollision"));
                Component.SetGenerateOverlapEvents(false);
                Component.SetCanEverAffectNavigation(false);
                Component.SetCastShadow(Finish != EFinish::Sand && Finish != EFinish::Pavers
                    && Finish != EFinish::Asphalt && Finish != EFinish::BoardwalkSlate && Finish < EFinish::SignalJade);
                Batch.Component = &Component;
            }
            Batch.Transforms.Emplace(Rotation, At, Size * .01);
        }

        void Box(EFinish Finish, FVector At, FVector Size, double Yaw = 0.0, bool bCollision = false)
        {
            Part(EShape::Cube, Finish, At, Size, FRotator(0.0, Yaw, 0.0), bCollision);
        }

        void Bar(EFinish Finish, FVector A, FVector B, double Width, double Height, double Overlap = 2.0,
            bool bCollision = false)
        {
            const FVector Along = B - A;
            Part(EShape::Cube, Finish, (A + B) * .5, FVector(Along.Size() + Overlap, Width, Height),
                FRotationMatrix::MakeFromX(Along).Rotator(), bCollision);
        }

        void Sign(const TCHAR* Name, const TCHAR* Words, FVector At, float Size, double Yaw, const FColor& Color)
        {
            UTextRenderComponent& Text = NewPart<UTextRenderComponent>(Name);
            Text.SetText(FText::FromString(Words));
            Text.SetTextRenderColor(Color);
            Text.SetHorizontalAlignment(EHTA_Center);
            Text.SetVerticalAlignment(EVRTA_TextCenter);
            Text.SetWorldSize(Size);
            Text.SetRelativeLocation(At);
            Text.SetRelativeRotation(FRotator(0, Yaw, 0));
            Text.SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Text.SetCastShadow(false);
            Text.RegisterComponent();
        }

        void Submit()
        {
            for (TPair<int32, FBatch>& Pair : Batches)
            {
                FBatch& Batch = Pair.Value;
                Batch.Component->AddInstances(Batch.Transforms, false, false, false);
                Batch.Component->RegisterComponent();
            }
        }
    };

    void Sunset(UWorld& World, const FVector& Origin, TArray<TWeakObjectPtr<AActor>>& OutEnvironment)
    {
        if (ASkyAtmosphere* Atmosphere = World.SpawnActor<ASkyAtmosphere>(Origin, FRotator::ZeroRotator))
        {
            OutEnvironment.Add(Atmosphere);
            if (!Origin.IsZero())
            {
                USkyAtmosphereComponent* SkyAtmosphere = Atmosphere->GetComponent();
                SkyAtmosphere->TransformMode = ESkyAtmosphereTransformMode::PlanetTopAtComponentTransform;
                SkyAtmosphere->MarkRenderStateDirty();
            }
        }
        if (ADirectionalLight* Sun = World.SpawnActor<ADirectionalLight>(Origin, FRotator(-17, -153, 0)))
        {
            OutEnvironment.Add(Sun);
            auto* Light = CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
            Light->SetMobility(EComponentMobility::Movable);
            Light->SetAtmosphereSunLight(true);
            Light->SetIntensity(33000.f);
            Light->SetLightColor(FLinearColor(1.0f, .87f, .70f));
        }
        if (ASkyLight* Sky = World.SpawnActor<ASkyLight>(Origin, FRotator::ZeroRotator))
        {
            OutEnvironment.Add(Sky);
            auto* Light = CastChecked<USkyLightComponent>(Sky->GetLightComponent());
            Light->SetMobility(EComponentMobility::Movable);
            Light->SetLowerHemisphereColor(FLinearColor(.28f, .30f, .40f));
            Light->SetIntensity(1.35f);
            Light->RecaptureSky();
        }
        if (AExponentialHeightFog* Haze = World.SpawnActor<AExponentialHeightFog>(
            Origin + FVector(0, 0, -50), FRotator::ZeroRotator))
        {
            OutEnvironment.Add(Haze);
            UExponentialHeightFogComponent* Fog = Haze->GetComponent();
            Fog->SetFogDensity(.0021f);
            Fog->SetFogHeightFalloff(.14f);
            Fog->SetStartDistance(4400.f);
            Fog->SetFogInscatteringColor(FLinearColor(.50f, .44f, .53f));
        }
        if (APostProcessVolume* Exposure = World.SpawnActor<APostProcessVolume>(Origin, FRotator::ZeroRotator))
        {
            OutEnvironment.Add(Exposure);
            Exposure->bUnbound = true;
            Exposure->Settings.bOverride_AutoExposureMinBrightness = true;
            Exposure->Settings.bOverride_AutoExposureMaxBrightness = true;
            Exposure->Settings.AutoExposureMinBrightness = 12.0f;
            Exposure->Settings.AutoExposureMaxBrightness = 12.0f;
        }
    }

    void SetRealmEnvironment(const TArray<TWeakObjectPtr<AActor>>& Environment, bool bEnabled)
    {
        TArray<USkyLightComponent*, TInlineAllocator<1>> PendingSkyCaptures;
        for (const TWeakObjectPtr<AActor>& WeakActor : Environment)
        {
            AActor* Actor = WeakActor.Get();
            if (!Actor)
            {
                continue;
            }
            if (APostProcessVolume* Exposure = Cast<APostProcessVolume>(Actor))
            {
                Exposure->bEnabled = bEnabled;
            }

            const bool bWasHidden = Actor->IsHidden();
            Actor->SetActorHiddenInGame(!bEnabled);
            if (USceneComponent* Root = Actor->GetRootComponent())
            {
                Root->SetVisibility(bEnabled, true);
            }
            if (bEnabled && bWasHidden)
            {
                if (ASkyLight* Sky = Cast<ASkyLight>(Actor))
                {
                    PendingSkyCaptures.Add(CastChecked<USkyLightComponent>(Sky->GetLightComponent()));
                }
            }
        }
        for (USkyLightComponent* Light : PendingSkyCaptures)
        {
            Light->RecaptureSky();
        }
    }

    bool PlaceWestPier(FScene& Scene, double X)
    {
        UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr,
            TEXT("/Game/Riverlight/Art/Sunbreak/Meshes/SM_SunbreakWestPier.SM_SunbreakWestPier"));
        if (!Mesh)
        {
            return false;
        }
        UStaticMeshComponent& Pier = Scene.NewPart<UStaticMeshComponent>(TEXT("SunbreakWestPier"));
        Pier.SetStaticMesh(Mesh);
        Pier.SetRelativeLocation(FVector(X, -598, 0));
        Pier.SetCollisionProfileName(TEXT("NoCollision"));
        const auto Apply = [&Pier](FName Slot, UMaterialInterface* Paint)
        {
            const int32 Index = Pier.GetMaterialIndex(Slot);
            if (Index != INDEX_NONE && Paint)
            {
                Pier.SetMaterial(Index, Paint);
            }
        };
        UMaterialInterface* Boards = Scene.TintedSurface(Scene.PierTimber, {.67f, .44f, .25f});
        UMaterialInterface* Piles = Scene.TintedSurface(Scene.PierTimber, {.42f, .26f, .16f});
        Apply(TEXT("PI_Wood"), Boards ? Boards : Scene.Tint({.43f, .24f, .11f}));
        Apply(TEXT("PI_Piles"), Piles ? Piles : Scene.Tint({.24f, .12f, .07f}));
        Apply(TEXT("PI_Rope"), Scene.Tint({.67f, .47f, .24f}));
        Apply(TEXT("PI_Fittings"), Scene.Tint({.12f, .18f, .21f}, false, .32f));
        Apply(TEXT("PI_Paint"), Scene.Tint({.14f, .64f, .59f}, false, .56f));
        Pier.RegisterComponent();
        Scene.CollisionBox(TEXT("SunbreakWestPierDeck"), {X, -598, -8}, {116, 710, 22});
        Scene.CollisionBox(TEXT("SunbreakWestPierHead"), {X, -927, 1}, {244, 89, 21});
        for (int32 Side : {-1, 1})
        {
            const bool bWest = Side < 0;
            Scene.CollisionBox(bWest ? TEXT("PierWestApproachRail") : TEXT("PierEastApproachRail"),
                {X + Side * 51.4, -389.5, 34}, {10, 193, 62});
            Scene.CollisionBox(bWest ? TEXT("PierWestOuterRail") : TEXT("PierEastOuterRail"),
                {X + Side * 51.4, -821, 34}, {10, 114, 62});
            Scene.CollisionBox(bWest ? TEXT("PierWestHeadRail") : TEXT("PierEastHeadRail"),
                {X + Side * 112.0, -929, 42.5}, {10, 68, 62});
        }
        Scene.CollisionBox(TEXT("PierSeawardRail"), {X, -957, 42.5}, {224, 10, 62});
        return true;
    }

    void PlaceShoreRocks(FScene& Scene)
    {
        UStaticMesh* Coast = LoadObject<UStaticMesh>(nullptr,
            TEXT("/Game/Riverlight/Art/SunlitRuin/Meshes/SM_CoastOutcrop.SM_CoastOutcrop"));
        if (!Coast)
        {
            return;
        }
        const auto Place = [&Scene, Coast](const TCHAR* Name, FVector Position, double Yaw, double Scale)
        {
            auto& Rock = Scene.NewPart<UStaticMeshComponent>(Name);
            Rock.SetStaticMesh(Coast);
            Rock.SetRelativeTransform(FTransform(FRotator(0, Yaw, 0), Position, FVector(Scale)));
            Rock.SetCollisionProfileName(TEXT("NoCollision"));
            Rock.RegisterComponent();
        };
        Place(TEXT("SunbreakJettyOutcrop"), {-1210, -440, -48}, 28, .12);
        Place(TEXT("SunbreakOuterOutcrop"), {-1470, -409, -51}, -41, .094);
    }

    void Harbor(FScene& Scene)
    {
        using F = EFinish;
        Scene.Box(F::Sand, {1760, 2700, -76}, {13080, 6300, 146}, 0, true);
        Scene.Box(F::BoardwalkSlate, {380, 100, 0}, {7050, 650, 16}, 0, true);
        Scene.Box(F::Coral, {380, -231, 7}, {7050, 18, 17});
        Scene.Box(F::Cream, {380, -277, -4}, {7050, 62, 16});
        for (int32 X = -2720; X < 3620; X += 140)
        {
            Scene.Box(F::Cream, {static_cast<double>(X), 15, 8.1}, {3, 560, 1});
        }
        for (double X : {-2630.0, -830.0, 1540.0, 2350.0})
        {
            if (X != -830.0 || !PlaceWestPier(Scene, X))
            {
                Scene.Box(F::Timber, {X, -598, -8}, {116, 710, 22}, 0, true);
                Scene.Box(F::Cream, {X, -927, 1}, {244, 89, 21}, 0, true);
                for (double Offset : {-48.0, 48.0})
                {
                    for (double Y : {-375.0, -520.0, -665.0, -810.0, -935.0})
                    {
                        Scene.Part(EShape::Cylinder, F::Cream, {X + Offset, Y, 20}, {15, 15, 65});
                    }
                }
            }
            for (double Direction : {-1.0, 1.0})
            {
                const double Hull = X + Direction * 113.0;
                Scene.Part(EShape::Sphere, F::White, {Hull, -688, -20}, {45, 151, 42}, FRotator(0, -7, 0));
                Scene.Box(F::DeepBlue, {Hull, -678, 8}, {22, 59, 12}, -7);
                Scene.Part(EShape::Cylinder, F::Timber, {Hull, -676, 35}, {4, 4, 74});
                Scene.Box(Direction > 0 ? F::Coral : F::Mint, {Hull + 16, -677, 51}, {32, 4, 44}, -7);
            }
        }
        PlaceShoreRocks(Scene);

        UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
        UMaterialInterface* Shore = LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/Riverlight/Art/Sunbreak/Materials/M_SunbreakShore.M_SunbreakShore"));
        UMaterialInterface* Flow = Shore ? Shore : LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/Riverlight/Art/RelayWaterfront/M_ArchiveCanalFlow.M_ArchiveCanalFlow"));
        if (!Plane || !Flow)
        {
            Scene.Box(F::Seafoam, {0, -28610, -66}, {87000, 56500, 20});
            return;
        }
        UStaticMeshComponent& Water = Scene.NewPart<UStaticMeshComponent>(TEXT("SunbreakHarborWater"));
        Water.SetStaticMesh(Plane);
        Water.SetRelativeLocation(FVector(0, -77500, -43));
        Water.SetRelativeScale3D(FVector(2000, 1542.8, 1));
        auto* WaterPaint = UMaterialInstanceDynamic::Create(Flow, &Scene.Owner);
        if (Shore)
        {
            WaterPaint->SetScalarParameterValue(TEXT("ShoreX"), static_cast<float>(Scene.Origin.X));
            WaterPaint->SetScalarParameterValue(TEXT("ShoreY"), static_cast<float>(Scene.Origin.Y - 360.0));
        }
        else
        {
            WaterPaint->SetVectorParameterValue(TEXT("Color"), FLinearColor(.06f, .42f, .48f));
            WaterPaint->SetScalarParameterValue(TEXT("FlowSpeed"), .61f);
            WaterPaint->SetScalarParameterValue(TEXT("BankX"), static_cast<float>(Scene.Origin.X - 365.0));
        }
        Water.SetMaterial(0, WaterPaint);
        Water.SetCollisionProfileName(TEXT("NoCollision"));
        Water.SetCastShadow(false);
        Water.RegisterComponent();
    }

    bool PlaceStorefront(FScene& Scene, double X, double Y, const TCHAR* Path, const TCHAR* Name, FLinearColor Palette)
    {
        UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Path);
        if (!Mesh)
        {
            return false;
        }
        UStaticMeshComponent& Front = Scene.NewPart<UStaticMeshComponent>(Name);
        Front.SetStaticMesh(Mesh);
        Front.SetRelativeLocation(FVector(X, Y, 0.0));
        Front.SetCollisionProfileName(TEXT("NoCollision"));
        if (const int32 StuccoSlot = Mesh->GetMaterialIndex(TEXT("SB_Stucco")); StuccoSlot != INDEX_NONE)
        {
            if (UMaterialInterface* Stucco = Scene.TintedSurface(Scene.ShopPlaster, Palette))
            {
                Front.SetMaterial(StuccoSlot, Stucco);
            }
        }
        Front.RegisterComponent();
        const FString CollisionName = FString::Printf(TEXT("%sBody"), Name);
        Scene.CollisionBox(FName(*CollisionName), {X, Y + 3, 100}, {414, 320, 200});
        return true;
    }

    void Town(FScene& Scene)
    {
        using F = EFinish;
        struct FBuilding { double X; F Wall; F Trim; };
        constexpr FBuilding Buildings[] = {{-3070, F::Cream, F::Blue}, {-2550, F::Coral, F::Cream},
            {-2040, F::Orange, F::Mint}, {-1490, F::Mint, F::Cream}, {-980, F::Cream, F::Pink},
            {-420, F::Pink, F::Cream}, {2670, F::Seafoam, F::Orange}, {3200, F::Cream, F::Blue},
            {3700, F::Coral, F::Mint}};
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Buildings); ++Index)
        {
            const FBuilding& Building = Buildings[Index];
            const double X = Building.X;
            const double Y = X < 0 ? 1430 + 117 * (Index % 3) : 620 + 123 * (Index % 2);
            if ((X == -980.0 && PlaceStorefront(Scene, X, Y,
                    TEXT("/Game/Riverlight/Art/Sunbreak/Meshes/SM_SunbreakShopA.SM_SunbreakShopA"),
                    TEXT("TideSupply"), {.92f, .76f, .51f}))
                || (X == -420.0 && PlaceStorefront(Scene, X - 44.0, Y,
                    TEXT("/Game/Riverlight/Art/Sunbreak/Meshes/SM_SunbreakShopB.SM_SunbreakShopB"),
                    TEXT("ReefRadio"), {.87f, .43f, .45f})))
            {
                continue;
            }
            const double H = 205 + 47 * (Index % 4);
            Scene.Box(Building.Wall, {X, Y, H * .5}, {422, 328, H});
            Scene.Box(Building.Trim, {X, Y, H + 3}, {458, 367, 20});
            Scene.Box(F::Cream, {X, Y, H + 15}, {383, 301, 8});
            Scene.Box(F::Glass, {X, Y - 165, 40}, {61, 5, 81});
            for (int32 Panel = -2; Panel <= 2; ++Panel)
            {
                Scene.Box(F::Glass, {X + Panel * 70, Y - 167, H - 73}, {46, 7, 53});
                for (double Offset : {-29.0, 29.0})
                {
                    Scene.Box(Building.Trim, {X + Panel * 70 + Offset, Y - 169, H - 73}, {9, 7, 53});
                }
            }
            for (int32 Panel = -6; Panel <= 6; ++Panel)
            {
                Scene.Box(Panel % 2 == 0 ? Building.Trim : F::White,
                    {X + Panel * 29, Y - 189, 105}, {29, 59, 9});
            }
        }
        for (int32 Palm = 0; Palm < 20; ++Palm)
        {
            const double X = -2880.0 + Palm * 320.0;
            const double Y = Palm % 2 == 0 ? -128.0 : 216.0;
            const double H = 164.0 + (Palm * 47) % 113;
            Scene.Bar(F::Timber, {X, Y, 6}, {X + 17, Y - 10, H}, 14, 14);
            Scene.Part(EShape::Cylinder, F::Cream, {X, Y, 8}, {67, 67, 13});
            for (int32 Leaf = 0; Leaf < 7; ++Leaf)
            {
                const double Angle = Leaf * UE_DOUBLE_TWO_PI / 7.0;
                Scene.Bar(Leaf % 2 ? F::Grass : F::Mint, {X + 17, Y - 10, H},
                    {X + 17 + FMath::Cos(Angle) * 92, Y - 10 + FMath::Sin(Angle) * 83, H - 18}, 21, 8);
            }
        }
        Scene.Sign(TEXT("SunbreakBayName"), TEXT("SUNBREAK BAY"), {-2340, -263, 118}, 65.f, -130, FColor(255, 222, 157));
        Scene.Sign(TEXT("SunbreakPublicWaterfront"), TEXT("PUBLIC WATERFRONT"), {-2340, -263, 57}, 22.f, -130,
            FColor(208, 247, 225));
    }

    void Tennis(FScene& Scene)
    {
        using F = EFinish;
        constexpr double Y = 545.0;
        for (double X : {-1680.0, -766.0})
        {
            Scene.Box(F::DeepBlue, {X, Y, 5}, {862, 466, 14}, 0, true);
            Scene.Box(X < -1000 ? F::CourtRed : F::CourtBlue, {X, Y, 12}, {827, 430, 3});
            for (double Line : {-133.0, -112.0, 112.0, 133.0})
            {
                Scene.Box(F::White, {X, Y + Line, 14}, {690, 3, .8});
            }
            for (double Line : {-345.0, -193.0, 193.0, 345.0})
            {
                Scene.Box(F::White, {X + Line, Y, 14}, {3, FMath::Abs(Line) < 200 ? 225.0 : 267.0, .8});
            }
            Scene.Box(F::White, {X, Y, 14}, {385, 3, .8});
            for (double Post : {-155.0, 155.0})
            {
                Scene.Part(EShape::Cylinder, F::White, {X, Y + Post, 34}, {5, 5, 45});
            }
            Scene.Box(F::DeepBlue, {X, Y, 30}, {4, 311, 25});
            Scene.Box(F::White, {X, Y, 43}, {4, 311, 2});
            for (int32 Post = 1; Post <= 10; ++Post)
            {
                Scene.Part(EShape::Cylinder, F::Cream, {X - 435 + Post * 80, Y + 238, 28}, {5, 5, 48});
            }
            Scene.Box(F::Cream, {X, Y + 238, 53}, {822, 4, 4});
            Scene.Box(F::Cream, {X + 5, Y - 240, 17}, {122, 25, 18});
            Scene.Box(F::SignalJade, {X + 5, Y - 252, 25}, {113, 2, 2});
        }
        Scene.Sign(TEXT("SunbreakTennisCourts"), TEXT("TENNIS COURTS"), {-1209, 288, 65}, 27.f, -110,
            FColor(236, 254, 224));
    }

    void Circuit(FScene& Scene)
    {
        using F = EFinish;
        for (int32 Index = 0; Index < FRiverlightSunbreakTrial::TrackPointCount; ++Index)
        {
            const FVector A = FRiverlightSunbreakTrial::TrackPoint(Index);
            const FVector B = FRiverlightSunbreakTrial::TrackPoint(Index + 1);
            Scene.Bar(F::Grass, {A.X, A.Y, 1}, {B.X, B.Y, 1}, 289, 11);
            Scene.Bar(F::Asphalt, A, B, 212, 10, 16, true);
            const FVector Side = FVector::CrossProduct(FVector::UpVector, B - A).GetSafeNormal();
            for (double Sign : {-1.0, 1.0})
            {
                const FVector Curb = Side * 109.0 * Sign + FVector(0, 0, 5.4);
                Scene.Bar(Index % 4 < 2 ? F::Coral : F::White, A + Curb, B + Curb, 16, 3);
            }
            if (Index % 6 == 0)
            {
                Scene.Bar(F::Cream, A + FVector(0, 0, 5.3), B + FVector(0, 0, 5.3), 3.4, .8);
            }
        }
        const auto StartGate = FRiverlightSunbreakTrial::GateAt(FRiverlightSunbreakTrial::StartIndex);
        const FVector Start = StartGate.Center;
        const FVector Along = StartGate.Forward;
        const FVector Across = FVector::CrossProduct(FVector::UpVector, Along);
        const double Yaw = Along.Rotation().Yaw;
        for (int32 Row = 0; Row < 2; ++Row)
        {
            for (int32 Column = 0; Column < 10; ++Column)
            {
                Scene.Box((Row + Column) % 2 == 0 ? F::White : F::DeepBlue,
                    Start + Along * (Row * 11.0 - 5.5) + Across * (Column * 20.0 - 90.0) + FVector(0, 0, 5.8),
                    {11, 20, .9}, Yaw);
            }
        }
        for (double Offset : {-123.0, 123.0})
        {
            Scene.Box(F::Orange, Start + Across * Offset + FVector(0, 0, 69), {19, 27, 147}, Yaw);
        }
        Scene.Box(F::DeepBlue, Start + FVector(0, 0, 146), {26, 270, 18}, Yaw);
        Scene.Box(F::SignalJade, Start - Along * 14 + FVector(0, 0, 146), {3.5, 187, 7}, Yaw);
        Scene.Sign(TEXT("SunbreakFinishGantry"), TEXT("SUNBREAK CIRCUIT"), Start - Along * 16 + FVector(0, 0, 155),
            18.f, Yaw + 180.0, FColor(236, 249, 224));

        Scene.Box(F::Pavers, {420, 2050, 1}, {310, 225, 8}, 0, true);
        Scene.Box(F::DeepBlue, {420, 2102, 36}, {110, 12, 64});
        Scene.Box(F::SignalJade, {420, 2094, 59}, {96, 4, 4});
        Scene.Sign(TEXT("SunbreakRaceEntry"), TEXT("BAY CIRCUIT  |  TIME TRIAL"), {420, 2092, 85}, 25.f,
            -90, FColor(252, 235, 174));
    }

    double RidgeHeight(double X, double Y)
    {
        const double Main = 2660 * FMath::Exp(-FMath::Square((X - 6800) / 2890) - FMath::Square((Y - 5160) / 1880));
        const double Far = 1930 * FMath::Exp(-FMath::Square((X - 9790) / 2940) - FMath::Square((Y - 7740) / 2200));
        const double Flank = 870 * FMath::Exp(-FMath::Square((X - 4550) / 2300) - FMath::Square((Y - 4300) / 1930));
        const double Texture = .91 + .07 * FMath::Sin(X * .003 + Y * .001) + .045 * FMath::Cos(Y * .008 - X * .0009);
        return FMath::Max(0.0, (Main + Far + Flank) * Texture - 70);
    }

    FVector SkiPoint(int32 Index)
    {
        const double T = Index / 97.0;
        const double X = 6740 - 2470 * T + 270 * FMath::Sin(T * UE_DOUBLE_TWO_PI * 2.4);
        const double Y = 5100 - 1760 * T + 126 * FMath::Sin(T * UE_DOUBLE_TWO_PI * 2.3 + .8);
        return {X, Y, RidgeHeight(X, Y) + 25};
    }

    void Ridge(FScene& Scene)
    {
        using F = EFinish;
        UProceduralMeshComponent& Mountain = Scene.NewPart<UProceduralMeshComponent>(TEXT("SunbreakSnowRidge"));
        Mountain.SetCollisionProfileName(TEXT("NoCollision"));
        Mountain.SetCanEverAffectNavigation(false);
        constexpr int32 Width = 144;
        constexpr int32 Height = 120;
        TArray<FVector> Vertices, Normals;
        TArray<FVector2D> UVs;
        TArray<int32> Triangles[3];
        Vertices.Reserve(Width * Height);
        Normals.Reserve(Width * Height);
        UVs.Reserve(Width * Height);
        for (int32 Row = 0; Row < Height; ++Row)
        {
            for (int32 Column = 0; Column < Width; ++Column)
            {
                const double X = 3300.0 + Column * 100.0;
                const double Y = 2200.0 + Row * 100.0;
                const double DX = (RidgeHeight(X - 30, Y) - RidgeHeight(X + 30, Y)) / 60;
                const double DY = (RidgeHeight(X, Y - 30) - RidgeHeight(X, Y + 30)) / 60;
                Vertices.Emplace(X, Y, RidgeHeight(X, Y));
                Normals.Add(FVector(DX, DY, 1).GetSafeNormal());
                UVs.Emplace(X * .003, Y * .003);
            }
        }
        auto Triangle = [&Vertices, &Triangles](int32 A, int32 B, int32 C)
        {
            const FVector Center = (Vertices[A] + Vertices[B] + Vertices[C]) / 3.0;
            const double Altitude = Center.Z + 105 * FMath::Sin(Center.X * .009 + Center.Y * .006);
            TArray<int32>& Section = Triangles[Altitude > 1330 ? 2 : Altitude > 930 ? 1 : 0];
            Section.Add(A);
            Section.Add(B);
            Section.Add(C);
        };
        for (int32 Row = 0; Row < Height - 1; ++Row)
        {
            for (int32 Column = 0; Column < Width - 1; ++Column)
            {
                const int32 A = Row * Width + Column;
                Triangle(A, A + Width, A + 1);
                Triangle(A + 1, A + Width, A + Width + 1);
            }
        }
        const FLinearColor MountainColors[] = {{.27f, .42f, .20f}, {.53f, .58f, .51f}, {.86f, .90f, .93f}};
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Triangles); ++Index)
        {
            Mountain.CreateMeshSection_LinearColor(Index, Vertices, Triangles[Index], Normals, UVs, {}, {}, false);
            Mountain.SetMaterial(Index, Scene.Tint(MountainColors[Index]));
        }
        Mountain.RegisterComponent();

        for (int32 Index = 0; Index < 97; ++Index)
        {
            const FVector A = SkiPoint(Index);
            Scene.Bar(F::SkiPack, A, SkiPoint(Index + 1), 150, 22, 12);
            if (Index % 9 == 0)
            {
                for (double Offset : {-83.0, 83.0})
                {
                    const double Y = A.Y + Offset;
                    const double Z = RidgeHeight(A.X, Y);
                    Scene.Part(EShape::Cylinder, Index % 2 ? F::Coral : F::Blue, {A.X, Y, Z + 57}, {10, 10, 119});
                    Scene.Box(F::White, {A.X, Y, Z + 102}, {15, 26, 19});
                }
            }
        }
        const FVector Top = SkiPoint(0);
        Scene.Box(F::Timber, Top + FVector(130, 140, 26), {273, 182, 58});
        Scene.Box(F::Coral, Top + FVector(130, 140, 58), {295, 207, 10});
    }

    AActor* BuildBay(UWorld& World, const FVector& Origin, TArray<TWeakObjectPtr<AActor>>& OutEnvironment)
    {
        AActor* Bay = World.SpawnActor<AActor>();
        if (!Bay)
        {
            return nullptr;
        }
        Bay->Tags.Add(TEXT("RiverlightSunbreakBayArt"));
        USceneComponent* SceneRoot = NewObject<USceneComponent>(Bay, TEXT("SunbreakBayRoot"));
        Bay->AddInstanceComponent(SceneRoot);
        Bay->SetRootComponent(SceneRoot);
        SceneRoot->SetRelativeLocation(Origin);
        SceneRoot->SetMobility(EComponentMobility::Static);
        SceneRoot->RegisterComponent();

        FScene Scene(*Bay, Origin);
        Scene.Meshes[0] = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
        Scene.Meshes[1] = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
        Scene.Meshes[2] = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
        if (!Scene.Meshes[0] || !Scene.Meshes[1] || !Scene.Meshes[2])
        {
            UE_LOG(LogTemp, Error, TEXT("Sunbreak Bay requires the cooked Engine BasicShapes meshes."));
            Bay->Destroy();
            return nullptr;
        }
        Scene.Alloy = LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/Riverlight/Art/Cyberspace/M_SectorAlloy.M_SectorAlloy"));
        Scene.Emitter = LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/Riverlight/Art/Cyberspace/M_SectorEmitter.M_SectorEmitter"));
        Scene.BoardwalkSlate = LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/Riverlight/Art/Academy/Materials/M_AcademyPavers.M_AcademyPavers"));
        Scene.ShopPlaster = LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/Riverlight/Art/Academy/Materials/M_AcademyStone.M_AcademyStone"));
        Scene.PierTimber = LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/Riverlight/Art/Academy/Materials/M_AcademyTimber.M_AcademyTimber"));
        Harbor(Scene);
        Scene.Sign(TEXT("SunbreakReturn"), TEXT("CURRENT EXCHANGE  |  F / Y"),
            FVector(374, -81, 152), 20.f, -180, FColor(227, 255, 230));
        Town(Scene);
        Tennis(Scene);
        Circuit(Scene);
        Ridge(Scene);
        Scene.Submit();
        Sunset(World, Origin, OutEnvironment);
        UE_LOG(LogTemp, Display, TEXT("Sunbreak Bay native scenery built with %d instanced batches."), Scene.Batches.Num());
        return Bay;
    }
}

void ARiverlightSunbreakMode::BuildBay()
{
    if (UWorld* World = GetWorld())
    {
        TArray<TWeakObjectPtr<AActor>> Environment;
        RiverlightSunbreakArt::BuildBay(*World, FVector::ZeroVector, Environment);
    }
}
