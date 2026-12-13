#include "RiverlightDojoCourtyard.h"
#include "RiverlightCyberspace.h"
#include "RiverlightCollegeMorning.h"

#include "Algo/AnyOf.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/Color.h"
#include "Math/RandomStream.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightDojoCourt, Log, All);

namespace
{
    UMaterialInterface* AcademySurface(const TCHAR* Name)
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverlight/Art/Academy/Materials/%s.%s"), Name, Name);
        return LoadObject<UMaterialInterface>(nullptr, *Path, nullptr, LOAD_NoWarn);
    }

    struct FCourtyardMeshes
    {
        FCourtyardMeshes(AActor& InStage, UMaterialInterface& InMaterial)
            : Stage(InStage), Material(InMaterial)
        {
            Root = NewObject<USceneComponent>(&Stage, TEXT("AcademyCourtyardRoot"));
            Stage.SetRootComponent(Root);
            Stage.AddInstanceComponent(Root);
            Root->SetMobility(EComponentMobility::Static);
            Root->RegisterComponent();
        }

        UInstancedStaticMeshComponent& Batch(const TCHAR* Name, UStaticMesh& Mesh, const TCHAR* Color,
            bool bBlocks = false, bool bCastsShadow = true, UMaterialInterface* Surface = nullptr)
        {
            UInstancedStaticMeshComponent* Batch = NewObject<UInstancedStaticMeshComponent>(&Stage, Name);
            Stage.AddInstanceComponent(Batch);
            Batch->SetupAttachment(Root);
            Batch->SetMobility(EComponentMobility::Static);
            Batch->SetStaticMesh(&Mesh);
            Batch->SetCollisionProfileName(bBlocks ? TEXT("BlockAll") : TEXT("NoCollision"));
            Batch->SetGenerateOverlapEvents(false);
            Batch->SetCastShadow(bCastsShadow);
            UMaterialInstanceDynamic* Tint = UMaterialInstanceDynamic::Create(Surface ? Surface : &Material, Batch);
            const FLinearColor Paint = FLinearColor::FromSRGBColor(FColor::FromHex(Color));
            if (Surface)
            {
                Tint->SetVectorParameterValue(TEXT("Tint"), FMath::Lerp(FLinearColor::White, Paint, 0.52f));
            }
            else
            {
                Tint->SetVectorParameterValue(TEXT("Color"), Paint);
            }
            Tint->SetScalarParameterValue(TEXT("Roughness"), 0.84f);
            Batch->SetMaterial(0, Tint);
            Batch->RegisterComponent();
            return *Batch;
        }

        void Place(UInstancedStaticMeshComponent& Batch, const FVector& Center, const FVector& Size, const FRotator& Rotation = FRotator::ZeroRotator)
        {
            Batch.AddInstance(FTransform(Rotation, Center, Size / 100.0));
            ++Placed;
        }

        AActor& Stage;
        UMaterialInterface& Material;
        USceneComponent* Root;
        int32 Placed = 0;
    };

    void LightCourtyard(UWorld& World)
    {
        World.SpawnActor<ASkyAtmosphere>(FVector::ZeroVector, FRotator::ZeroRotator);
        if (ADirectionalLight* Sun = World.SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-49.0, -27.0, 0.0)))
        {
            UDirectionalLightComponent* Light = CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
            Light->SetMobility(EComponentMobility::Movable);
            Light->SetAtmosphereSunLight(true);
            Light->SetIntensity(38000.0f);
            Light->SetLightColor(FLinearColor(1.0f, 0.94f, 0.81f));
        }
        if (ASkyLight* Sky = World.SpawnActor<ASkyLight>(FVector::ZeroVector, FRotator::ZeroRotator))
        {
            USkyLightComponent* Light = Sky->GetLightComponent();
            Light->SetMobility(EComponentMobility::Movable);
            Light->SetLowerHemisphereColor(FLinearColor(0.10f, 0.11f, 0.13f));
            Light->SetIntensity(1.45f);
            Light->RecaptureSky();
        }
        if (APostProcessVolume* Exposure = World.SpawnActor<APostProcessVolume>(FVector::ZeroVector, FRotator::ZeroRotator))
        {
            Exposure->bUnbound = true;
            Exposure->Settings.bOverride_AutoExposureMinBrightness = true;
            Exposure->Settings.bOverride_AutoExposureMaxBrightness = true;
            Exposure->Settings.AutoExposureMinBrightness = 12.0f;
            Exposure->Settings.AutoExposureMaxBrightness = 12.0f;
            Exposure->Settings.bOverride_MotionBlurAmount = true;
            Exposure->Settings.MotionBlurAmount = 0.0f;
        }
    }

    void LayCourt(FCourtyardMeshes& Court, UStaticMesh& Cube, UStaticMesh& Cylinder)
    {
        auto& Ground = Court.Batch(TEXT("AcademyFloorCollision"), Cube, TEXT("79736C"), true);
        auto& Valley = Court.Batch(TEXT("ValleyFloor"), Cube, TEXT("77896C"), false, false);
        Court.Place(Valley, FVector(0, 0, -420), FVector(42000, 42000, 55));
        Court.Place(Ground, FVector(15.0, 0.0, -60.0), FVector(2300.0, 1850.0, 120.0));

        UMaterialInterface* Slate = AcademySurface(TEXT("M_AcademyPavers"));
        UInstancedStaticMeshComponent* Paving[] = {
            &Court.Batch(TEXT("CourtPaverOchre"), Cube, TEXT("A6947F"), false, false, Slate),
            &Court.Batch(TEXT("CourtPaverSand"), Cube, TEXT("B6A791"), false, false, Slate),
            &Court.Batch(TEXT("CourtPaverSmoke"), Cube, TEXT("9B9184"), false, false, Slate),
        };
        FRandomStream Variation(111830);
        for (int32 Row = -9; Row <= 9; ++Row)
        {
            for (int32 Column = -7; Column <= 7; ++Column)
            {
                if (FMath::Abs(Row) <= 5 && FMath::Abs(Column) <= 3)
                {
                    continue;
                }
                Court.Place(*Paving[Variation.RandRange(0, 2)], FVector(Row * 114.0, Column * 117.0, -0.4), FVector(111.0, 113.0, 3.2));
            }
        }

        auto& MatBed = Court.Batch(TEXT("WovenMatBinding"), Cube, TEXT("222F34"), false, false);
        UMaterialInterface* Weave = AcademySurface(TEXT("M_AcademyMat"));
        auto& DarkMat = Court.Batch(TEXT("WovenMatHunter"), Cube, TEXT("344645"), false, false, Weave);
        auto& LightMat = Court.Batch(TEXT("WovenMatSage"), Cube, TEXT("85ABA3"), false, false, Weave);
        auto& Marking = Court.Batch(TEXT("MeterTickBrass"), Cube, TEXT("C2A374"), false, false);
        auto& CenterMedallion = Court.Batch(TEXT("CourtCenterMedallion"), Cylinder, TEXT("8A775C"), false, false);
        Court.Place(MatBed, FVector(0.0, 0.0, -0.2), FVector(1260.0, 830.0, 4.2));
        for (int32 Row = -5; Row <= 5; ++Row)
        {
            for (int32 Column = -3; Column <= 3; ++Column)
            {
                Court.Place((Row + Column) % 2 == 0 ? DarkMat : LightMat,
                    FVector(Row * 112.8, Column * 116.5, 1.8), FVector(111.0, 115.0, 1.7));
            }
        }

        for (const double Side : {-1.0, 1.0})
        {
            Court.Place(Marking, FVector(0.0, Side * 396.0, 2.7), FVector(1220.0, 2.5, 0.7));
            Court.Place(Marking, FVector(Side * 605.0, 0.0, 2.7), FVector(2.5, 790.0, 0.7));
            for (int32 Meter = -6; Meter <= 6; ++Meter)
            {
                const double Length = Meter == 0 ? 35.0 : 18.0;
                Court.Place(Marking, FVector(Meter * 100.0, Side * (396.0 - Length * 0.5), 2.8), FVector(4.0, Length, 0.8));
            }
            for (int32 Meter = -3; Meter <= 3; ++Meter)
            {
                const double Length = Meter == 0 ? 35.0 : 18.0;
                Court.Place(Marking, FVector(Side * (605.0 - Length * 0.5), Meter * 100.0, 2.8), FVector(Length, 4.0, 0.8));
            }
        }

        for (int32 Segment = 0; Segment < 36; ++Segment)
        {
            const double Degrees = Segment * 10.0;
            const double Angle = FMath::DegreesToRadians(Degrees);
            Court.Place(Marking, FVector(100.0 * FMath::Cos(Angle), 100.0 * FMath::Sin(Angle), 2.8),
                FVector(15.0, 2.7, 0.8), FRotator(0.0, Degrees + 90.0, 0.0));
        }
        Court.Place(CenterMedallion, FVector(0.0, 0.0, 2.8), FVector(19.0, 19.0, 0.9));
        for (const double X : {-400.0, -200.0, 200.0, 400.0})
        {
            Court.Place(Marking, FVector(X, 0.0, 2.8), FVector(15.0, 15.0, 0.8), FRotator(0.0, 45.0, 0.0));
        }
    }

    void BuildFootworkLane(FCourtyardMeshes& Court, UStaticMesh& Cube)
    {
        constexpr double CenterX = -430.0;
        constexpr double Width = 280.0;
        constexpr double Thickness = 24.0;
        auto& Deck = Court.Batch(TEXT("FootworkLaneDeck"), Cube, TEXT("78644E"), true);
        auto& Inlay = Court.Batch(TEXT("FootworkLaneInlay"), Cube, TEXT("D4B881"), false, false);
        auto& Rails = Court.Batch(TEXT("FootworkLaneHandrail"), Cube, TEXT("52483E"), true);
        const FVector Points[] = {
            FVector(CenterX, 372.0, 0.0), FVector(CenterX, 520.0, 48.0),
            FVector(CenterX, 595.0, 48.0), FVector(CenterX, 742.0, 0.0)
        };
        for (int32 Index = 0; Index + 1 < UE_ARRAY_COUNT(Points); ++Index)
        {
            const FVector Delta = Points[Index + 1] - Points[Index];
            const FRotator Rotation = Delta.Rotation();
            const FVector Normal = Rotation.RotateVector(FVector::UpVector);
            const FVector Midpoint = (Points[Index] + Points[Index + 1]) * 0.5;
            Court.Place(Deck, Midpoint - Normal * (Thickness * 0.5), FVector(Delta.Size(), Width, Thickness), Rotation);
            for (const double EdgeX : {-124.0, 124.0})
            {
                Court.Place(Inlay, Midpoint + FVector(EdgeX, 0, 0) + Normal * 0.3,
                    FVector(Delta.Size(), 3.0, 0.6), Rotation);
            }
        }
        Court.Place(Rails, FVector(CenterX - 132.0, 557.5, 125.0), FVector(9.0, 75.0, 9.0));
        for (const double PostY : {524.0, 591.0})
        {
            Court.Place(Rails, FVector(CenterX - 132.0, PostY, 86.0), FVector(9.0, 9.0, 76.0));
        }
        UE_LOG(LogRiverlightDojoCourt, Display,
            TEXT("Riverlight dojo terrain event=footwork_lane center_x_cm=%.1f entry_y_cm=%.1f crest_z_cm=%.1f exit_y_cm=%.1f width_cm=%.1f"),
            CenterX, Points[0].Y, Points[1].Z, Points[3].Y, Width);
    }

    void BuildPavilion(FCourtyardMeshes& Court, UStaticMesh& Cube, UStaticMesh& Cylinder, UStaticMesh& Sphere)
    {
        UMaterialInterface* Timber = AcademySurface(TEXT("M_AcademyTimber"));
        UMaterialInterface* Stone = AcademySurface(TEXT("M_AcademyStone"));
        auto& DarkWood = Court.Batch(TEXT("StainedTimber"), Cube, TEXT("473A37"), true, true, Timber);
        auto& Redwood = Court.Batch(TEXT("LacqueredTimber"), Cube, TEXT("804E43"), true, true, Timber);
        auto& Plaster = Court.Batch(TEXT("WarmLimePlaster"), Cube, TEXT("CCC2AC"), true, true, Stone);
        auto& Plinth = Court.Batch(TEXT("DressedStonePlinth"), Cube, TEXT("746C61"), true, true, Stone);
        auto& GreenWood = Court.Batch(TEXT("PaintedLintel"), Cube, TEXT("355B56"));
        auto& Lattice = Court.Batch(TEXT("ScreenLattice"), Cube, TEXT("77624A"), false, false);
        auto& Brass = Court.Batch(TEXT("PavilionBronze"), Cube, TEXT("AF8C56"), false, false);
        auto& ClayA = Court.Batch(TEXT("RoofClayWarm"), Cube, TEXT("885447"));
        auto& ClayB = Court.Batch(TEXT("RoofClayCool"), Cube, TEXT("74524D"));
        auto& LanternPaper = Court.Batch(TEXT("LanternPaper"), Sphere, TEXT("DDB784"));
        auto& LanternCaps = Court.Batch(TEXT("LanternFittings"), Cylinder, TEXT("4D4A3F"));

        Court.Place(Plinth, FVector(888.0, 0.0, 10.0), FVector(334.0, 1370.0, 20.0));
        Court.Place(Plinth, FVector(711.0, 0.0, 4.0), FVector(29.0, 980.0, 8.0));
        Court.Place(DarkWood, FVector(762.0, 0.0, 337.0), FVector(34.0, 1395.0, 37.0));
        Court.Place(GreenWood, FVector(734.0, 0.0, 354.0), FVector(16.0, 1420.0, 13.0));
        Court.Place(DarkWood, FVector(1046.0, 0.0, 337.0), FVector(31.0, 1385.0, 35.0));

        for (const double Y : {-640.0, -403.0, -168.0, 168.0, 403.0, 640.0})
        {
            Court.Place(Plinth, FVector(774.0, Y, 38.0), FVector(61.0, 52.0, 37.0));
            Court.Place(Redwood, FVector(774.0, Y, 180.0), FVector(32.0, 32.0, 271.0));
            Court.Place(DarkWood, FVector(774.0, Y, 315.0), FVector(52.0, 48.0, 24.0));
            Court.Place(Brass, FVector(754.0, Y, 258.0), FVector(6.0, 31.0, 7.0));
            Court.Place(GreenWood, FVector(805.0, Y, 341.0), FVector(78.0, 35.0, 11.0));
        }

        for (const double Side : {-1.0, 1.0})
        {
            for (const double Bay : {285.0, 521.0})
            {
                const double Y = Side * Bay;
                Court.Place(Plaster, FVector(1006.0, Y, 151.0), FVector(24.0, 212.0, 235.0));
                Court.Place(GreenWood, FVector(990.0, Y, 184.0), FVector(8.0, 171.0, 104.0));
                for (int32 Bar = -4; Bar <= 4; ++Bar)
                {
                    Court.Place(Lattice, FVector(984.0, Y + Bar * 19.0, 184.0), FVector(6.0, 3.1, 108.0));
                }
                for (int32 Rail = -2; Rail <= 2; ++Rail)
                {
                    Court.Place(Lattice, FVector(983.0, Y, 184.0 + Rail * 24.0), FVector(6.0, 174.0, 3.5));
                }
                Court.Place(LanternPaper, FVector(724.0, Y, 267.0), FVector(34.0, 34.0, 46.0));
                Court.Place(LanternCaps, FVector(724.0, Y, 301.0), FVector(3.0, 3.0, 32.0));
                Court.Place(LanternCaps, FVector(724.0, Y, 286.0), FVector(23.0, 23.0, 7.0));
                Court.Place(LanternCaps, FVector(724.0, Y, 247.0), FVector(19.0, 19.0, 6.0));
            }

            for (int32 Course = 0; Course < 4; ++Course)
            {
                const double X = 905.0 + Side * (34.0 + 56.0 * Course);
                const double Z = 467.0 - 31.0 * Course + (Course == 3 ? 12.0 : 0.0);
                const double Pitch = -Side * (Course == 3 ? 11.0 : 29.0);
                for (int32 Tile = -11; Tile <= 11; ++Tile)
                {
                    Court.Place((Tile + Course) % 3 == 0 ? ClayB : ClayA,
                        FVector(X, Tile * 66.0, Z), FVector(71.0, 64.0, 12.0), FRotator(Pitch, 0.0, 0.0));
                }
                for (const double End : {-1.0, 1.0})
                {
                    Court.Place(ClayB, FVector(X, End * 745.0, Z + Course * 2.0), FVector(71.0, 31.0, 16.0), FRotator(Pitch, 0.0, End * (4.0 + Course * 4.0)));
                }
            }
        }
        Court.Place(ClayB, FVector(905.0, 0.0, 490.0), FVector(33.0, 1514.0, 24.0));
        Court.Place(Plaster, FVector(1010.0, 0.0, 281.0), FVector(24.0, 335.0, 82.0));
        Court.Place(GreenWood, FVector(737.0, 0.0, 331.0), FVector(43.0, 148.0, 46.0));
        Court.Place(Brass, FVector(711.0, 0.0, 331.0), FVector(4.0, 22.0, 22.0), FRotator(0.0, 0.0, 45.0));
        Court.Place(Brass, FVector(712.0, 31.0, 331.0), FVector(3.0, 23.0, 2.0));
        Court.Place(Brass, FVector(712.0, -31.0, 331.0), FVector(3.0, 23.0, 2.0));
    }

    void FurnishCollegeResidence(FCourtyardMeshes& Court, UStaticMesh& Cube, bool bSharedMorning)
    {
        using namespace RiverlightCollegeMorning;
        auto* Stone = AcademySurface(TEXT("M_AcademyStone"));
        auto* Timber = AcademySurface(TEXT("M_AcademyTimber"));
        auto& Walls = Court.Batch(TEXT("ResidenceLimeStone"), Cube, TEXT("C7B8A1"), true, true, Stone);
        auto& Plinth = Court.Batch(TEXT("ResidenceStoneTrim"), Cube, TEXT("8B8276"), false, true, Stone);
        auto& Frame = Court.Batch(TEXT("ResidenceTimberFrame"), Cube, TEXT("6C5041"), true, true, Timber);
        auto& Boards = Court.Batch(TEXT("ResidenceFloorboards"), Cube, TEXT("92765F"), false, false, Timber);
        auto& Fittings = Court.Batch(TEXT("ResidenceJoinery"), Cube, TEXT("987453"), false, true, Timber);
        auto& Linen = Court.Batch(TEXT("ResidenceLinen"), Cube, TEXT("D4CCB7"));
        auto& Quilt = Court.Batch(TEXT("ResidenceQuilt"), Cube, TEXT("486D70"));
        auto& Bronze = Court.Batch(TEXT("ResidenceHardware"), Cube, TEXT("AD8E56"));
        auto& Paper = Court.Batch(TEXT("ResidenceSconceShade"), Cube, TEXT("F3C987"));
        auto& Inlays = Court.Batch(TEXT("ResidenceWayfindingInlays"), Cube, TEXT("98E1DC"), false, false,
            AcademySurface(TEXT("M_AcademyGuide")));
        // Use the cooked basic-shape tint for the sunlit floor markers.
        auto& RouteMarkers = Court.Batch(TEXT("ResidenceRouteMarkers"), Cube, TEXT("64EEE8"), false, false);

        for (int32 Board = 0; Board < 12; ++Board)
        {
            Court.Place(Boards, FVector(-940, DoorY - 198 + Board * 36, 1.8), FVector(338, 35.4, 2.0));
        }
        Court.Place(Walls, FVector(-1115, DoorY, 151), FVector(20, 430, 302));
        Court.Place(Walls, FVector(-940, -805, 151), FVector(350, 20, 302));
        // The high courtyard-facing opening admits daylight above the side wall.
        Court.Place(Walls, FVector(-940, -375, 60), FVector(350, 20, 120));
        Court.Place(Walls, FVector(-940, -375, 274), FVector(350, 20, 56));
        for (const double X : {-1088.0, -930.0, -787.0})
        {
            Court.Place(Frame, FVector(X, -375, 183), FVector(14, 22, 128));
        }
        for (const double Side : {-1.0, 1.0})
        {
            Court.Place(Walls, FVector(DoorX, DoorY + Side * 149, 152), FVector(20, 132, 304));
            Court.Place(Frame, FVector(DoorX, DoorY + Side * 89, 119), FVector(30, 12, 238));
            Court.Place(Plinth, FVector(DoorX + 12, DoorY + Side * 151, 15), FVector(7, 126, 30));
        }
        Court.Place(Frame, FVector(DoorX, DoorY, 238), FVector(35, 197, 16));
        Court.Place(Walls, FVector(DoorX, DoorY, 275), FVector(20, DoorWidth, 58));
        Court.Place(Frame, FVector(-940, DoorY, 316), FVector(384, 460, 24));
        Court.Place(Quilt, FVector(-744, DoorY, 242), FVector(7, 148, 22));
        Court.Place(Inlays, FVector(-745, DoorY, 253), FVector(3, 128, 2));
        Court.Place(Plinth, FVector(DoorX, DoorY, 2.0), FVector(32, DoorWidth, 2.5));

        Court.Place(Frame, FVector(-993, -433, 23), FVector(202, 83, 46));
        Court.Place(Fittings, FVector(-1091, -433, 53), FVector(12, 88, 106));
        Court.Place(Linen, FVector(-989, -433, 52), FVector(185, 78, 15));
        Court.Place(Linen, FVector(-1056, -433, 66), FVector(36, 63, 13));
        Court.Place(Quilt, FVector(-963, -433, 62), FVector(117, 80, 7));
        Court.Place(Quilt, FVector(-966, -474, 53), FVector(110, 3, 18));
        Court.Place(Frame, Wardrobe + FVector(0, 0, 97), FVector(132, 58, 194));
        for (const double Side : {-1.0, 1.0})
        {
            Court.Place(Fittings, Wardrobe + FVector(Side * 33, 31, 102), FVector(61, 5, 164));
            Court.Place(Bronze, Wardrobe + FVector(Side * 10, 36, 101), FVector(3, 6, 17));
        }
        Court.Place(Fittings, Wardrobe + FVector(0, 0, 194), FVector(139, 65, 9));
        // The old camera compressed into the non-colliding shade at the rear wall.
        // Mount the fixture above the shoulder sweep and clear of the arrival centerline.
        Court.Place(Paper, FVector(-1086, -650, 246), FVector(19, 34, 27));
        Court.Place(Bronze, FVector(-1090, -650, 230), FVector(23, 40, 5));
        auto* Sconce = NewObject<UPointLightComponent>(&Court.Stage, TEXT("ResidenceSconce"));
        Court.Stage.AddInstanceComponent(Sconce);
        Sconce->SetupAttachment(Court.Root);
        Sconce->SetRelativeLocation(FVector(-1066, -650, 246));
        Sconce->SetIntensity(3800.0f);
        Sconce->SetLightColor(FLinearColor(1.0, 0.77, 0.53));
        Sconce->SetAttenuationRadius(285.0f);
        Sconce->SetCastShadows(false);
        Sconce->RegisterComponent();

        auto* Fill = NewObject<UPointLightComponent>(&Court.Stage, TEXT("ResidenceFloorFill"));
        Court.Stage.AddInstanceComponent(Fill);
        Fill->SetupAttachment(Court.Root);
        Fill->SetRelativeLocation(FVector(-966, -660, 153));
        Fill->SetIntensity(3000.0f);
        Fill->SetLightColor(FLinearColor(0.89f, 0.93f, 1.0f));
        Fill->SetAttenuationRadius(215.0f);
        Fill->SetCastShadows(false);
        Fill->RegisterComponent();

        const auto Sign = [&Court](const TCHAR* Name, const TCHAR* Label, const FVector& P, double Yaw, float Size)
        {
            auto* Text = NewObject<UTextRenderComponent>(&Court.Stage, FName(Name));
            Court.Stage.AddInstanceComponent(Text);
            Text->SetupAttachment(Court.Root);
            Text->SetRelativeLocation(P);
            Text->SetRelativeRotation(FRotator(0, Yaw, 0));
            Text->SetHorizontalAlignment(EHTA_Center);
            Text->SetTextRenderColor(FColor(246, 232, 201));
            Text->SetWorldSize(Size);
            Text->SetText(FText::FromString(Label));
            Text->RegisterComponent();
        };
        Sign(TEXT("ResidenceExitSign"), bSharedMorning ? TEXT("MIRA'S CLASS") : TEXT("COURTYARD"),
            FVector(-784, DoorY, 232), 180, 14);
        Sign(TEXT("ResidenceEntrySign"), TEXT("RESIDENCE"), FVector(-739, DoorY, 242), 0, 12);
        Sign(TEXT("ResidenceWardrobeSign"), bSharedMorning ? TEXT("WARDROBE  E / Q") : TEXT("WARDROBE"), Wardrobe + FVector(0, 37, 174), 90, 10);
        if (bSharedMorning)
        {
            Sign(TEXT("MorningClassSign"), TEXT("FLUME CLASS  /  TIMBER BRIDGE"),
                FVector(-1000, 0, 198), 0, 15);
            Sign(TEXT("MorningBridgeTurn"), TEXT("TIMBER BRIDGE  /  FOLLOW TEAL MARKS"),
                FVector(-630, -285, 160), -90, 12);
            for (double Y = -520; Y < 0; Y += 65)
            {
                Court.Place(RouteMarkers, FVector(-630, Y, 3.0), FVector(12, 23, 2));
            }
            for (double X = -630; X >= -1130; X -= 70)
            {
                Court.Place(RouteMarkers, FVector(X, 0, 3.0), FVector(23, 12, 2));
            }
        }
        for (const double X : {-716.0, -670.0, -630.0})
        {
            Court.Place(RouteMarkers, FVector(X, DoorY, 3.0), FVector(19, 13, 2.0));
        }
        const FVector TowardCourt = CourtArrival - WalkwayTurn;
        if (!bSharedMorning)
        {
            for (const double Fraction : {0.13, 0.24, 0.35})
            {
                Court.Place(RouteMarkers, WalkwayTurn + TowardCourt * Fraction + FVector(0, 0, 3.0),
                    FVector(19, 13, 2.0), TowardCourt.Rotation());
            }
        }
        UE_LOG(LogRiverlightDojoCourt, Display, TEXT("[RiverlightMorning] event=residence_built floor_z=0 door_x=%.1f door_y=%.1f clear_width_cm=%.1f walkway=%s"),
            DoorX, DoorY, DoorWidth, *WalkwayTurn.ToCompactString());
    }

    void FrameCourt(FCourtyardMeshes& Court, UStaticMesh& Cube, UStaticMesh& Cylinder, UStaticMesh& Sphere)
    {
        UMaterialInterface* Stone = AcademySurface(TEXT("M_AcademyStone"));
        auto& SideStone = Court.Batch(TEXT("GardenWallStone"), Cube, TEXT("746F67"), true, true, Stone);
        auto& SidePlaster = Court.Batch(TEXT("GardenWallLime"), Cube, TEXT("B7AA94"), true, true, Stone);
        auto& WallCap = Court.Batch(TEXT("GardenWallCoping"), Cube, TEXT("546360"), true);
        auto& Seats = Court.Batch(TEXT("TrainingBenches"), Cube, TEXT("786253"), true);
        auto& GuideHousing = Court.Batch(TEXT("AcademyWallGuideHousing"), Cube, TEXT("2A363A"), false, false);
        auto& Guides = Court.Batch(TEXT("AcademyWallGuides"), Cube, TEXT("7DE6EC"), false, false,
            AcademySurface(TEXT("M_AcademyGuide")));
        auto& Bark = Court.Batch(TEXT("CourtyardTreesTrunks"), Cylinder, TEXT("615044"));
        auto& DarkLeaves = Court.Batch(TEXT("DarkCourtyardLeaves"), Sphere, TEXT("516854"));
        auto& SunLeaves = Court.Batch(TEXT("LightCourtyardLeaves"), Sphere, TEXT("798760"));
        auto& AutumnLeaves = Court.Batch(TEXT("CopperCourtyardLeaves"), Sphere, TEXT("9F6655"));
        auto& DistantBluffs = Court.Batch(TEXT("BlueGardenBluffs"), Sphere, TEXT("748E91"), false, false);
        auto& DistantHills = Court.Batch(TEXT("SageGardenHills"), Sphere, TEXT("7A8B79"), false, false);

        for (const double Side : {-1.0, 1.0})
        {
            const double WallY = Side * 834.0;
            for (int32 Bay = -3; Bay <= 3; ++Bay)
            {
                const double X = Bay * 222.0 + Side * 38.0;
                Court.Place(SideStone, FVector(X, WallY, 22.0), FVector(218.0, 72.0, 44.0));
                Court.Place(SidePlaster, FVector(X, WallY, 72.0), FVector(203.0, 44.0, 59.0));
                Court.Place(WallCap, FVector(X, WallY, 106.0), FVector(218.0, 69.0, 13.0));
                Court.Place(SideStone, FVector(X + 109.0, WallY, 68.0), FVector(23.0, 74.0, 122.0));
                Court.Place(GuideHousing, FVector(X, WallY - Side * 25.0, 80.0), FVector(186.0, 8.0, 11.0));
                Court.Place(Guides, FVector(X, WallY - Side * 26.4, 80.0), FVector(162.0, 7.0, 2.3));
            }
            for (int32 Index = 0; Index <= 1; ++Index)
            {
                const double X = (Index == 0 ? 115.0 : -215.0) + 66.0 * Side;
                const double SeatY = Side * 660.0;
                Court.Place(Seats, FVector(X, SeatY, 48.0), FVector(172.0, 44.0, 11.0));
                Court.Place(SideStone, FVector(X - 58.0, SeatY, 22.0), FVector(25.0, 39.0, 42.0));
                Court.Place(SideStone, FVector(X + 58.0, SeatY, 22.0), FVector(25.0, 39.0, 42.0));
            }
        }

        const FVector Groves[] = { FVector(464.0, -697.0, 282.0), FVector(600.0, 744.0, 313.0),
            FVector(1280.0, -695.0, 370.0), FVector(1410.0, 463.0, 331.0), FVector(1790.0, 1010.0, 364.0),
            FVector(-270.0, -783.0, 234.0) };
        TArray<AActor*> AuthoredTrees;
        UGameplayStatics::GetAllActorsWithTag(Court.Stage.GetWorld(), TEXT("RiverlightAcademyFoliage"), AuthoredTrees);
        const bool bHasTrees = Algo::AnyOf(AuthoredTrees, [](const AActor* Actor)
        {
            const auto* Tree = Cast<AStaticMeshActor>(Actor);
            return Tree && Tree->GetStaticMeshComponent()->GetStaticMesh();
        });
        for (int32 Index = 0; !bHasTrees && Index < UE_ARRAY_COUNT(Groves); ++Index)
        {
            const FVector& Grove = Groves[Index];
            const double Height = Grove.Z;
            Court.Place(Bark, FVector(Grove.X, Grove.Y, Height * 0.42), FVector(22.0, 22.0, Height * 0.88), FRotator(6.0, 0.0, -4.0));
            for (int32 Crown = 0; Crown < 5; ++Crown)
            {
                const double Degrees = Crown * 73.0 + Index * 25.0;
                const double Angle = FMath::DegreesToRadians(Degrees);
                const FVector Spread(FMath::Cos(Angle) * Height * 0.24, FMath::Sin(Angle) * Height * 0.22, 17.0 * Crown);
                UInstancedStaticMeshComponent& Leaves = Index == 0 || Index == 3 ? AutumnLeaves : (Crown % 3 == 1 ? SunLeaves : DarkLeaves);
                Court.Place(Leaves, Grove + Spread, FVector(Height * 0.52, Height * 0.49, Height * 0.34), FRotator(0.0, Degrees, 0.0));
            }
        }

        Court.Place(DistantHills, FVector(2340.0, -1010.0, -238.0), FVector(2370.0, 1890.0, 774.0));
        Court.Place(DistantHills, FVector(2500.0, 1080.0, -245.0), FVector(2300.0, 2040.0, 820.0));
        Court.Place(DistantBluffs, FVector(3810.0, -1420.0, -297.0), FVector(2910.0, 2620.0, 1290.0), FRotator(0.0, 34.0, 0.0));
        Court.Place(DistantBluffs, FVector(4320.0, 1820.0, -325.0), FVector(2820.0, 2510.0, 1300.0), FRotator(0.0, -23.0, 0.0));
    }
}

bool BuildRiverlightDojoCourtyard(UWorld& World, bool bFootworkLane, bool bCollegeMorning, bool bSharedMorning,
    bool bCyberTraining)
{
    if (bCyberTraining && RiverlightCyberspace::BuildTraining(World))
    {
        return true;
    }
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Cube || !Cylinder || !Sphere || !Material)
    {
        UE_LOG(LogRiverlightDojoCourt, Error, TEXT("Academy dojo could not load the basic shapes and their material."));
        return false;
    }

    AActor* Stage = World.SpawnActor<AActor>(FVector::ZeroVector, FRotator::ZeroRotator);
    if (!Stage)
    {
        return false;
    }
    Stage->Tags.Add(TEXT("RiverlightDojoCourtyard"));
    FCourtyardMeshes Court(*Stage, *Material);
    LayCourt(Court, *Cube, *Cylinder);
    if (bFootworkLane)
    {
        BuildFootworkLane(Court, *Cube);
    }
    BuildPavilion(Court, *Cube, *Cylinder, *Sphere);
    FrameCourt(Court, *Cube, *Cylinder, *Sphere);
    if (bCollegeMorning)
    {
        FurnishCollegeResidence(Court, *Cube, bSharedMorning);
    }
    LightCourtyard(World);
    UE_LOG(LogRiverlightDojoCourt, Display, TEXT("Academy court ready instances=%d floor_top_cm=0 mat_width_cm=830 ruler_step_cm=100 center_ring_radius_cm=100"), Court.Placed);
    return true;
}
