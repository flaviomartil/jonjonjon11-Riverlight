#include "RiverlightEarthSurveyScene.h"

#include "Algo/Reverse.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/Color.h"
#include "Math/RandomStream.h"
#include "Math/RotationMatrix.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "ProceduralMeshComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightEarthSurveyScene, Log, All);

namespace
{
    const FName SceneTag(TEXT("RiverlightEarthSurveyScene"));
    constexpr double Latitude = 46.25;
    constexpr double Longitude = -124.10;
    constexpr double SurveyGlobeRadiusCm = 10500.0;
    constexpr double DistantGlobeRadiusCm = 82000.0;
    const FVector DistantGlobeCenter(15000.0, 74.0, -86500.0);
    constexpr double LimbOffsetsCm[] = {18.0, 31.0, 43.0};
    constexpr double MinimumLimbDistance = 1.025;
    constexpr double MaximumLimbDistance = 8.0;
    constexpr double AltitudeKm = 400.0;
    constexpr double MeanRadiusKm = 6371.0088;
    constexpr double OrbitalDistance = SurveyGlobeRadiusCm * (1.0 + AltitudeKm / MeanRadiusKm);
    constexpr double DeckObliquity = 33.0;
    constexpr double MapStep = 0.75;
    constexpr double MapWest = -180.0;
    constexpr int32 MapCols = 160;
    constexpr int32 MapRows = 116;

    // Made with Natural Earth, 1:110m Land (public domain). Rasterized as corner occupancy at 0.75 degrees.
    // https://www.naturalearthdata.com/downloads/110m-physical-vectors/
    // https://www.naturalearthdata.com/about/terms-of-use/
    // https://raw.githubusercontent.com/nvkelso/natural-earth-vector/v5.1.2/geojson/ne_110m_land.geojson
    // Input SHA-256 9e0729ee253ca7d7a5c4ae9395fb1902264c5377c52e224d13dd85010e2835d9.
    constexpr uint64 LandMask[][3] = {
        {0x0000000000000000ull, 0x0000000000000000ull, 0x00000001FFFFFFC0ull},
        {0x0000000000000000ull, 0x0000000000000000ull, 0x00000001FFFFFFC0ull},
        {0x0000000000000000ull, 0x0000000000000000ull, 0x00000001FFFFFF80ull},
        {0x0000000000000000ull, 0x0000000000000000ull, 0x00000001FFFFFF00ull},
        {0x0000000000000000ull, 0x0000000000000000ull, 0x00000001FFFFFE00ull},
        {0x0000000000000000ull, 0x0000000000000000ull, 0x00000001FFFFFC00ull},
        {0x0000000000000000ull, 0x0000000000000000ull, 0x00000001FFFFFE00ull},
        {0x0000000000000000ull, 0x0000000000000000ull, 0x00000001FFFFFE00ull},
        {0x0000000000000000ull, 0x0000000000000000ull, 0x00000001FFFFFE00ull},
        {0x0000000000000000ull, 0x0000000000000000ull, 0x00000001FFFFFE00ull},
        {0x0000000000000000ull, 0x0000000000000000ull, 0x00000001FFFFFF20ull},
        {0x0000000000000000ull, 0x0000000000000000ull, 0x00000001FFFFFF18ull},
        {0x0000000000000000ull, 0x0000000000000000ull, 0x000000007FFFF9EEull},
        {0x0000000000000000ull, 0x0000000000000000ull, 0x000000007FFCF003ull},
        {0x0000000000000000ull, 0xC000000000000000ull, 0x0000000058FFF001ull},
        {0x0000000000000000ull, 0xC000000000000000ull, 0x00000000001D8001ull},
        {0x0000000000000000ull, 0xE000000000000000ull, 0x0000000000030001ull},
        {0x0000000000000000ull, 0xF000000000000000ull, 0x0000000000000001ull},
        {0x0000000000000000ull, 0xFE00000000000000ull, 0x0000000000000001ull},
        {0x0000000000000000ull, 0xFFC0000000000000ull, 0x0000000000000003ull},
        {0x0000000000000000ull, 0xFFE0000000000000ull, 0x0000000000000003ull},
        {0x0000000000000000ull, 0xFFF0800000000000ull, 0x0000000000000000ull},
        {0x0000000000000000ull, 0x07FFE00000000000ull, 0x0000000000000000ull},
        {0x0000000000000000ull, 0x07FFFC0000000000ull, 0x0000000000000000ull},
        {0x0000000000000000ull, 0x07FFFF0000000000ull, 0x0000000001820600ull},
        {0x0000000000000000ull, 0x0FC1FFC000000000ull, 0x00000000001F0000ull},
        {0x0000000200000000ull, 0x0F00FFF000000000ull, 0x0000000000078000ull},
        {0x0000000000000000ull, 0x0F007FF000000000ull, 0x0000000000003E00ull},
        {0x0000000000000000ull, 0x1F007FF000000000ull, 0x0000000000000F00ull},
        {0x0000000000000000ull, 0x00003FF000000000ull, 0x00000000000001C0ull},
        {0x0000000000000000ull, 0x00003FF800000000ull, 0x000000000000007Bull},
        {0x0000000000000000ull, 0x00003FF840000000ull, 0x0000000000000000ull},
        {0x0000000000000000ull, 0x00003FFC20000000ull, 0x0000000000000000ull},
        {0x0000000000000000ull, 0x00003FFF18000000ull, 0x0000000000000100ull},
        {0x0000000000000000ull, 0x00007FFF88000000ull, 0x0000000000000010ull},
        {0x0000000000000000ull, 0x00007FFF8C000000ull, 0x0000000000000238ull},
        {0x0000000000000000ull, 0x00007FFFC7000000ull, 0x0000000000000038ull},
        {0x0000000000000000ull, 0x00007FFFE3800000ull, 0x000000000000001Cull},
        {0x0000000000000000ull, 0x0000FFFFFB000000ull, 0x000000000000001Cull},
        {0x0000000000000000ull, 0x0183FFFFF9800000ull, 0x000000000000000Cull},
        {0x0000000000000000ull, 0xC1FFFFFFFCC00000ull, 0x000000000000000Eull},
        {0x0000000000000000ull, 0xFFFFFFFFFCC00000ull, 0x000000000000000Full},
        {0x0000000000000000ull, 0xFFFFFFFFFE600000ull, 0x000000000000000Full},
        {0x0000000000000000ull, 0xFFFFFFFFFFE00000ull, 0x000000000000001Full},
        {0x0000000000000000ull, 0xFFFFFFFFFFF00000ull, 0x000000000000007Full},
        {0x0000000000000000ull, 0xFFFFFFFFFFF80000ull, 0x00000000000000FFull},
        {0x0000000000000000ull, 0xFFFFFFFFFFFF0000ull, 0x00000000000001FFull},
        {0x0000000000000000ull, 0xFFFFFFFFFFFF8000ull, 0x00000000000007FFull},
        {0x0000000000000000ull, 0xFFFFFFFFFFFFC000ull, 0x00000000000007FFull},
        {0x0000000000000000ull, 0xFFFFFFFFFFFFC000ull, 0x00000000000007FFull},
        {0x0000000000000000ull, 0xFFFFFFFFFFFFE000ull, 0x0000000000000FFFull},
        {0x0000000000000000ull, 0xFFFFFFFFFFFFF000ull, 0x0000000000000FFFull},
        {0x0000000000000000ull, 0xFFFFFFFFFFFFF000ull, 0x0000000000000FFFull},
        {0x0000000000000000ull, 0xFFFFFFFFFFFFF800ull, 0x0000000000003FFFull},
        {0x0000000000000000ull, 0xFFFFFFFFFFFFF800ull, 0x0000000000003FFFull},
        {0x0000000000000000ull, 0xFFFFFFFFFFFFF800ull, 0x000000000000FFFFull},
        {0x0000000000000000ull, 0xFFFFFFFFFFFFF800ull, 0x000000000003FFFFull},
        {0x0000000000000000ull, 0xFFFFFFFFFFFFFC00ull, 0x000000000003FFFFull},
        {0x0000000000000000ull, 0xFFFFFFFFFFFFF800ull, 0x000000000007FFFFull},
        {0x0000000000000000ull, 0xFFFFFFFFFFFFF800ull, 0x00000000071FFFFFull},
        {0x0000000000000000ull, 0xFFFFFFFFFFFFF800ull, 0x000000003C7FFFFFull},
        {0x0000000000000000ull, 0xFFFFFFFFFFFFF800ull, 0x00000000FFFFFFFFull},
        {0x0000000000000000ull, 0xFFFFFFFFFFFFF800ull, 0x000000008BFFFFFFull},
        {0x0000000000000000ull, 0xFFFFFFFFFFFFF800ull, 0x0000000003FBFFFFull},
        {0x0000000000000000ull, 0xFFFFFFFFFFFFEC00ull, 0x0000000003FFFFFFull},
        {0x0000000000000000ull, 0xFFFFFFFFFFFFEE00ull, 0x0000000007DFFFFFull},
        {0x0000000000000000ull, 0xFFFFFFFFFFFFFB80ull, 0x00000000187FFFFFull},
        {0x0000000000000000ull, 0xFFFFFFFFFFFFFFC0ull, 0x00000000F0FFFFFFull},
        {0x0000000000000000ull, 0xFFFFFFFFFFFFFFC0ull, 0x00000001FFFFFFFFull},
        {0x0000000000000000ull, 0xFFFFFFFFFFFFFFC0ull, 0x00000001FFFFFF9Full},
        {0x0000000000000000ull, 0xFFFFFFFFFFFFFFE0ull, 0x00000001FFFFFF0Full},
        {0x8000000000000000ull, 0xFFFFFFFFFFFFFFF1ull, 0x00000001FFFFFF87ull},
        {0x8000000000000000ull, 0xFFFFFFFFFFFFFFF9ull, 0x00000001FFFFFF87ull},
        {0x0000000000600000ull, 0xFFFFFFFFFFFFFFFCull, 0x00000001FFFFFFC7ull},
        {0x0000000003000000ull, 0x3FFFFFFFFFFFFFFEull, 0x00000000FFFFFE00ull},
        {0x0000000018000000ull, 0x0FFFFFFFFFFFFFFFull, 0x000000003FFFFC00ull},
        {0x8000000CE0000000ull, 0x01FFFFFFFFFFFFFFull, 0x000000007FFFFC00ull},
        {0xC0000019C0000000ull, 0x001FFFFFFFFFFFFFull, 0x000000003FFFFC00ull},
        {0xFE00000790000000ull, 0x000FFFFFFFFFFFFFull, 0x000000001FBFFF00ull},
        {0xFF800047FF000000ull, 0x0003FFFFFFFFFFFFull, 0x000000000E0FFF00ull},
        {0xFFF807DFFFCC0000ull, 0x0003FFFFFFFFFFFFull, 0x00000000040FFE00ull},
        {0xFFFFE7BFFFF00000ull, 0x0007FFFFFFFFFFFFull, 0x00000000000FFE00ull},
        {0xFFFFFFFFFFF80000ull, 0x000FFFFFFFFFFFFFull, 0x000000000001FE00ull},
        {0xFFFFFFFFFFF00000ull, 0x001FFFFFFFFFFFFFull, 0x0000000000E06F42ull},
        {0xFFFFFFFFFFE04000ull, 0x007FFFFFFFFFFFFFull, 0x00000000033C0000ull},
        {0xFFFFFFFFFC000000ull, 0xE0FFFFFFFFFFFFFFull, 0x0000000003FF003Dull},
        {0xFFFFFFFFFE900300ull, 0xE7FFFFFFFFFFFFFFull, 0x0000000001FFFF07ull},
        {0xFFFFFFFFFFFC03C1ull, 0xDFFFFFFFFFFFFFFFull, 0x000000000C7FFE00ull},
        {0xFFFFFFFFFFFC3FFDull, 0x3FFFFFFFFFFFFFFFull, 0x000000001F3FC000ull},
        {0xFFFFFFFFFF000F7Full, 0xFFFFFFFFFFFFFFFFull, 0x000000003FFF8007ull},
        {0xFFFFFFFFFFE0003Full, 0xE7FEFFFF7FFFFFFFull, 0x0000000007FF8C0Full},
        {0xFFFFFFFFFFF8000Full, 0xC7FCE01F00FFFFFFull, 0x00000000007FC007ull},
        {0xF9FFFFFFFFC00000ull, 0xC2F9A0E1FE0FFFFFull, 0x00000000003FFC0Full},
        {0x000FFFFFFF800000ull, 0xC01E63FFFFF064FFull, 0x00000000003FFE01ull},
        {0x0000017FFC000000ull, 0xFC3F007FFE000000ull, 0x00000000001FFFFFull},
        {0x000000018000000Full, 0xFE1F001FFFE07000ull, 0x000000000001FFFFull},
        {0x0000000000000000ull, 0xFF00FC1EFFFCFE00ull, 0x0000000000001FFFull},
        {0x0000000000000000ull, 0xFE0E7F0F66F7FC00ull, 0x000000000000005Full},
        {0x0000000000000000ull, 0x3C7E7C1C003FF800ull, 0x00000000000001E6ull},
        {0x0000000000000000ull, 0x000000000000FC00ull, 0x0000000000000000ull},
        {0x0000000000000000ull, 0xFFEF3807FC000000ull, 0x000000000000003Full},
        {0x0000000000000000ull, 0x01E03F078FE00000ull, 0x0000000000000006ull},
        {0x0000000000000000ull, 0xFE7F3C00E00FC000ull, 0x00000001FFF8007Full},
        {0x0000000000000000ull, 0xF8000000001E0000ull, 0x00000001FFF0003Full},
        {0x0000000000000000ull, 0xC000C4003C000000ull, 0x00000001FFFF81FFull},
        {0x0000000000000000ull, 0xF7F8E3E018000000ull, 0x00000001FFFC07FFull},
        {0x0000000000000000ull, 0xDFFE000000000000ull, 0x00000001FE003FFFull},
        {0x0000000000000000ull, 0x0FFF000000000000ull, 0x00000001FFC7FFFCull},
        {0x0000000000000000ull, 0xFE38000000000000ull, 0x00000001FC7FFFFFull},
        {0x0000000000000000ull, 0xFF80000000000000ull, 0x00000001E0FFFFFFull},
        {0x0000000000000000ull, 0xC000000000000000ull, 0x000000003FFFFFFDull},
        {0x0000000000000000ull, 0x0000000000000000ull, 0x0000000000000000ull},
        {0x0000000000000000ull, 0x0000000000000000ull, 0x0000000000000000ull},
        {0x0000000000000000ull, 0x0000000000000000ull, 0x0000000000000000ull},
        {0x0000000000000000ull, 0x0000000000000000ull, 0x0000000000000000ull},
        {0x0000000000000000ull, 0x0000000000000000ull, 0x0000000000000000ull},
        {0x0000000000000000ull, 0x0000000000000000ull, 0x0000000000000000ull},
    };
    static_assert(UE_ARRAY_COUNT(LandMask) == MapRows + 1);

    UMaterialInstanceDynamic* Tint(UObject& Outer, UMaterialInterface& Material, const TCHAR* Color, float Roughness)
    {
        UMaterialInstanceDynamic* Instance = UMaterialInstanceDynamic::Create(&Material, &Outer);
        Instance->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FColor::FromHex(Color)));
        Instance->SetScalarParameterValue(TEXT("Roughness"), Roughness);
        return Instance;
    }

    UMaterialInstanceDynamic* Emit(UObject& Outer, UMaterialInterface& Material, const TCHAR* Color, float Radiance)
    {
        UMaterialInstanceDynamic* Instance = UMaterialInstanceDynamic::Create(&Material, &Outer);
        FLinearColor Emission = FLinearColor::FromSRGBColor(FColor::FromHex(Color)) * Radiance;
        Emission.A = 1.0f;
        Instance->SetVectorParameterValue(TEXT("Color"), Emission);
        return Instance;
    }

    struct FEarthFrame
    {
        explicit FEarthFrame(bool bDistantBackdrop)
            : RadiusCm(bDistantBackdrop ? DistantGlobeRadiusCm : SurveyGlobeRadiusCm)
        {
            const double Lat = FMath::DegreesToRadians(Latitude);
            const double Lon = FMath::DegreesToRadians(Longitude);
            const double Tilt = FMath::DegreesToRadians(DeckObliquity);
            UpGeographic = FVector(FMath::Cos(Lat) * FMath::Cos(Lon), FMath::Cos(Lat) * FMath::Sin(Lon), FMath::Sin(Lat));
            EastGeographic = FVector(-FMath::Sin(Lon), FMath::Cos(Lon), 0.0);
            NorthGeographic = FVector::CrossProduct(UpGeographic, EastGeographic);
            UpDeck = FVector(-FMath::Sin(Tilt), 0.0, FMath::Cos(Tilt));
            EastDeck = FVector(FMath::Cos(Tilt), 0.0, FMath::Sin(Tilt));
            Center = bDistantBackdrop ? DistantGlobeCenter : FVector(-1040.0, 74.0, 162.0) - UpDeck * OrbitalDistance;
        }

        double LayerRadius(double SurveyOffsetCm) const
        {
            // Keep the layers separated by the same fraction of a globe segment at both scales.
            return RadiusCm + SurveyOffsetCm * (RadiusCm / SurveyGlobeRadiusCm);
        }

        FVector SurfaceDirection(double LatDegrees, double LonDegrees) const
        {
            const double Lat = FMath::DegreesToRadians(LatDegrees);
            const double Lon = FMath::DegreesToRadians(LonDegrees);
            const FVector Direction(FMath::Cos(Lat) * FMath::Cos(Lon), FMath::Cos(Lat) * FMath::Sin(Lon), FMath::Sin(Lat));
            return UpDeck * FVector::DotProduct(Direction, UpGeographic)
                + EastDeck * FVector::DotProduct(Direction, EastGeographic)
                + FVector::RightVector * FVector::DotProduct(Direction, NorthGeographic);
        }

        FVector UpGeographic;
        FVector EastGeographic;
        FVector NorthGeographic;
        FVector UpDeck;
        FVector EastDeck;
        FVector Center;
        const double RadiusCm;
    };

    struct FOrbitalSurface
    {
        TArray<FVector> Points;
        TArray<int32> Triangles;
        TArray<FVector> Normals;

        void Face(TArray<FVector> Directions, const FVector& Center, double Radius, double NormalSign = 1.0)
        {
            if (Directions.Num() < 3)
            {
                return;
            }
            const FVector Cross = FVector::CrossProduct(Directions[2] - Directions[0], Directions[1] - Directions[0]);
            if (FVector::DotProduct(Cross, Directions[0]) * NormalSign < 0.0)
            {
                Algo::Reverse(Directions);
            }
            const int32 Start = Points.Num();
            for (const FVector& Direction : Directions)
            {
                Points.Add(Center + Radius * Direction);
                Normals.Add(Direction * NormalSign);
            }
            for (int32 Index = 2; Index < Directions.Num(); ++Index)
            {
                Triangles.Append({Start, Start + Index - 1, Start + Index});
            }
        }

        void Apply(UProceduralMeshComponent& Mesh, UMaterialInterface& Material, int32 Section, const TCHAR* Color, float Radiance)
        {
            if (!Triangles.IsEmpty())
            {
                Mesh.CreateMeshSection_LinearColor(Section, Points, Triangles, Normals, {}, {}, {}, false);
                Mesh.SetMaterial(Section, Emit(Mesh, Material, Color, Radiance));
            }
        }
    };

    UProceduralMeshComponent& AddSurface(AActor& Owner, const TCHAR* Name)
    {
        UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(&Owner, Name);
        Owner.AddInstanceComponent(Mesh);
        Mesh->SetupAttachment(Owner.GetRootComponent());
        Mesh->SetMobility(EComponentMobility::Static);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCastShadow(false);
        return *Mesh;
    }

    void BuildOcean(UProceduralMeshComponent& Mesh, UMaterialInterface& Material, const FEarthFrame& Earth)
    {
        FOrbitalSurface Water[4];
        for (int32 Row = 0; Row < 96; ++Row)
        {
            const double South = -90.0 + Row * 1.875;
            const double North = South + 1.875;
            for (int32 Column = 0; Column < 192; ++Column)
            {
                const double West = -180.0 + Column * 1.875;
                const double East = West + 1.875;
                const double LatitudeAbs = FMath::Abs((South + North) * 0.5);
                const double Variation = 5.0 * FMath::Sin(FMath::DegreesToRadians(West * 2.0 + South * 6.0));
                const int32 Tone = FMath::Clamp(FMath::FloorToInt((LatitudeAbs + Variation) / 18.0) - 1, 0, 3);
                Water[Tone].Face({Earth.SurfaceDirection(South, West), Earth.SurfaceDirection(South, East),
                    Earth.SurfaceDirection(North, East), Earth.SurfaceDirection(North, West)}, Earth.Center, Earth.RadiusCm);
            }
        }
        const TCHAR* Colors[] = {TEXT("246991"), TEXT("2E789D"), TEXT("286C98"), TEXT("3C7EA2")};
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Water); ++Index)
        {
            Water[Index].Apply(Mesh, Material, Index, Colors[Index], 4900.0f);
        }
    }

    bool IsLand(int32 Row, int32 Column)
    {
        return (LandMask[Row][Column / 64] & (uint64(1) << (Column % 64))) != 0;
    }

    struct FMapPoint
    {
        FVector2D Coordinate;
        bool bLand;
    };

    void ClipLandTriangle(FOrbitalSurface& Surface, const FEarthFrame& Earth, const FMapPoint* Points)
    {
        TArray<FVector> Directions;
        for (int32 Corner = 0; Corner < 3; ++Corner)
        {
            const FMapPoint& A = Points[Corner];
            const FMapPoint& B = Points[(Corner + 1) % 3];
            if (A.bLand)
            {
                Directions.Add(Earth.SurfaceDirection(A.Coordinate.X, A.Coordinate.Y));
            }
            if (A.bLand != B.bLand)
            {
                const FVector2D Coast = (A.Coordinate + B.Coordinate) * 0.5;
                Directions.Add(Earth.SurfaceDirection(Coast.X, Coast.Y));
            }
        }
        Surface.Face(MoveTemp(Directions), Earth.Center, Earth.LayerRadius(4.0));
    }

    void BuildLand(AActor& Owner, UMaterialInterface& Material, const FEarthFrame& Earth)
    {
        UProceduralMeshComponent& Land = AddSurface(Owner, TEXT("NaturalEarthLand"));
        FOrbitalSurface Terrain[5];
        for (int32 Row = 0; Row < MapRows; ++Row)
        {
            const double South = Row * MapStep;
            const double North = South + MapStep;
            for (int32 Column = 0; Column < MapCols; ++Column)
            {
                const double West = MapWest + Column * MapStep;
                const double East = West + MapStep;
                const FMapPoint A{FVector2D(South, West), IsLand(Row, Column)};
                const FMapPoint B{FVector2D(South, East), IsLand(Row, Column + 1)};
                const FMapPoint C{FVector2D(North, East), IsLand(Row + 1, Column + 1)};
                const FMapPoint D{FVector2D(North, West), IsLand(Row + 1, Column)};
                if (!(A.bLand || B.bLand || C.bLand || D.bLand))
                {
                    continue;
                }
                const double Inland = FMath::Sin(FMath::DegreesToRadians(West * 7.0))
                    + 0.4 * FMath::Sin(FMath::DegreesToRadians(South * 16.0 + West * 13.0));
                const int32 Tone = South > 73.0 || (West > -73.0 && South > 62.0) ? 4
                    : South < 36.0 && Inland > 0.1 ? 3 : South > 55.0 ? 1 : Inland > 0.15 ? 2 : 0;
                const FMapPoint First[] = {A, B, C};
                const FMapPoint Second[] = {A, C, D};
                ClipLandTriangle(Terrain[Tone], Earth, First);
                ClipLandTriangle(Terrain[Tone], Earth, Second);
            }
        }
        const TCHAR* Colors[] = {TEXT("7E926D"), TEXT("748B73"), TEXT("9AA17A"), TEXT("AD9D75"), TEXT("BCD0D0")};
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Terrain); ++Index)
        {
            Terrain[Index].Apply(Land, Material, Index, Colors[Index], 3150.0f);
        }
        Land.RegisterComponent();
    }

    void BuildClouds(AActor& Owner, UMaterialInterface& Material, const FEarthFrame& Earth)
    {
        UProceduralMeshComponent& Clouds = AddSurface(Owner, TEXT("PaintedCloudBands"));
        FOrbitalSurface SunCloud;
        FOrbitalSurface CloudEdges;
        FRandomStream Weather(4014625);
        struct FCloudBand { double Lat; double Lon; double Span; double Drift; };
        constexpr FCloudBand Bands[] = {{35.0, -140.0, 12.4, 2.8}, {49.0, -143.0, 11.2, -3.9},
            {57.0, -126.0, 7.9, 1.1}, {41.8, -106.5, 6.8, 1.8}, {28.0, -127.0, 8.2, -1.9}};
        for (const FCloudBand& Band : Bands)
        {
            for (int32 Cluster = 0; Cluster < 13; ++Cluster)
            {
                const double Sweep = Weather.FRandRange(-1.0, 1.0);
                const double Lat = Band.Lat + Sweep * Band.Drift + Weather.FRandRange(-1.2, 1.2);
                const double Lon = Band.Lon + Band.Span * Sweep;
                const double Height = Weather.FRandRange(0.25, 0.83);
                const double Width = Weather.FRandRange(0.9, 2.4);
                TArray<FVector> Directions;
                for (int32 Step = 0; Step < 12; ++Step)
                {
                    const double Phase = UE_DOUBLE_TWO_PI * Step / 12.0;
                    Directions.Add(Earth.SurfaceDirection(Lat + FMath::Sin(Phase) * Height + FMath::Cos(Phase) * Width * 0.20,
                        Lon + FMath::Cos(Phase) * Width));
                }
                (Cluster % 3 == 1 ? CloudEdges : SunCloud).Face(MoveTemp(Directions), Earth.Center,
                    Earth.LayerRadius(16.0 + Cluster * 0.19));
            }
        }
        SunCloud.Apply(Clouds, Material, 0, TEXT("D8E4DC"), 2750.0f);
        CloudEdges.Apply(Clouds, Material, 1, TEXT("A6C6C9"), 2350.0f);
        Clouds.RegisterComponent();
    }

    void BuildLimbBand(UProceduralMeshComponent& Mesh, UMaterialInterface& Material, int32 Layer)
    {
        constexpr int32 Segments = 320;
        FOrbitalSurface Band;
        Band.Points.Reserve(2 * Segments);
        Band.Normals.Init(FVector::UpVector, 2 * Segments);
        Band.Triangles.Reserve(6 * Segments);
        for (int32 Step = 0; Step < Segments; ++Step)
        {
            const double Angle = UE_DOUBLE_TWO_PI * Step / Segments;
            const FVector Edge(FMath::Cos(Angle), FMath::Sin(Angle), 0.0);
            Band.Points.Add(Edge * 0.88);
            Band.Points.Add(Edge);
            const int32 A = Step * 2;
            const int32 B = ((Step + 1) % Segments) * 2;
            // Unreal front-face winding as viewed from local +Z.
            Band.Triangles.Append({A, B, A + 1, A + 1, B, B + 1});
        }

        const TCHAR* Colors[] = {TEXT("64A8C5"), TEXT("4482AC"), TEXT("2D526F")};
        Band.Apply(Mesh, Material, 0, Colors[Layer], 3250.0f);
    }

    struct FDeckDressing
    {
        AActor& Owner;
        UMaterialInterface& Material;

        UInstancedStaticMeshComponent& Batch(UStaticMesh& Mesh, const TCHAR* Name, const TCHAR* Color, bool bShadows = true,
            float Roughness = 0.80f)
        {
            UInstancedStaticMeshComponent* Instances = NewObject<UInstancedStaticMeshComponent>(&Owner, Name);
            Owner.AddInstanceComponent(Instances);
            Instances->SetupAttachment(Owner.GetRootComponent());
            Instances->SetMobility(EComponentMobility::Static);
            Instances->SetStaticMesh(&Mesh);
            Instances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Instances->SetGenerateOverlapEvents(false);
            Instances->SetCastShadow(bShadows);
            Instances->SetMaterial(0, Tint(*Instances, Material, Color, Roughness));
            Instances->RegisterComponent();
            return *Instances;
        }

        void Place(UInstancedStaticMeshComponent& Mesh, const FVector& Position, const FVector& Size,
            const FRotator& Rotation = FRotator::ZeroRotator)
        {
            Mesh.AddInstance(FTransform(Rotation, Position, Size / 100.0));
        }

        void Sign(const TCHAR* Name, const FText& Label, const FVector& Position, float Size, FColor Color)
        {
            UTextRenderComponent* Text = NewObject<UTextRenderComponent>(&Owner, Name);
            Owner.AddInstanceComponent(Text);
            Text->SetupAttachment(Owner.GetRootComponent());
            Text->SetMobility(EComponentMobility::Static);
            Text->SetRelativeLocation(Position);
            Text->SetRelativeRotation(FRotator(0, 180, 0));
            Text->SetHorizontalAlignment(EHTA_Center);
            Text->SetVerticalAlignment(EVRTA_TextCenter);
            Text->SetWorldSize(Size);
            Text->SetTextRenderColor(Color);
            Text->SetText(Label);
            Text->SetCastShadow(false);
            Text->RegisterComponent();
        }
    };

    void AddDeckCollision(AActor& Owner, const TCHAR* Name, const FVector& Position, const FVector& HalfExtent, bool bFloor = false)
    {
        UBoxComponent* Edge = NewObject<UBoxComponent>(&Owner, Name);
        Owner.AddInstanceComponent(Edge);
        Edge->SetupAttachment(Owner.GetRootComponent());
        Edge->SetMobility(EComponentMobility::Static);
        Edge->SetRelativeLocation(Position);
        Edge->SetBoxExtent(HalfExtent);
        if (bFloor)
        {
            Edge->SetCollisionProfileName(TEXT("BlockAll"));
        }
        else
        {
            Edge->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
            Edge->SetCollisionObjectType(ECC_WorldStatic);
            Edge->SetCollisionResponseToAllChannels(ECR_Ignore);
            Edge->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
        }
        Edge->SetGenerateOverlapEvents(false);
        Edge->RegisterComponent();
    }

    void BuildDeck(FDeckDressing& Deck, UStaticMesh& Cube, UStaticMesh& Cylinder)
    {
        auto& Strongback = Deck.Batch(Cube, TEXT("SurveyDeckStructure"), TEXT("586B72"));
        auto& Paving = Deck.Batch(Cube, TEXT("SurveySandstoneA"), TEXT("A79C87"), false);
        auto& PavingBright = Deck.Batch(Cube, TEXT("SurveySandstoneB"), TEXT("C3B393"), false);
        auto& Lane = Deck.Batch(Cube, TEXT("SurveyDeckMeasureLane"), TEXT("596D70"), false);
        auto& Rim = Deck.Batch(Cube, TEXT("SurveyDeckWarmRim"), TEXT("C2A978"));
        auto& Accent = Deck.Batch(Cube, TEXT("SurveyCeladonInlay"), TEXT("8BB8B3"), false, 0.42f);
        auto& DarkHousing = Deck.Batch(Cube, TEXT("SurveyInstrumentHousing"), TEXT("384D58"));
        auto& Disc = Deck.Batch(Cylinder, TEXT("SurveyInstrumentBrass"), TEXT("BFA06A"));
        Deck.Place(Strongback, FVector(-211, 0, -54), FVector(1630, 933, 26));
        Deck.Place(Rim, FVector(-211, 0, -17), FVector(1635, 935, 12));
        Deck.Place(Strongback, FVector(-211, 0, -10), FVector(1623, 916, 8));

        for (int32 Row = 0; Row < 12; ++Row)
        {
            const double X = -944.0 + Row * 132.0;
            for (int32 Column = -3; Column <= 3; ++Column)
            {
                Deck.Place((Row + Column * 2) % 5 == 0 ? PavingBright : Paving, FVector(X, Column * 127.0, 0.45), FVector(128, 123, 1.6));
            }
        }
        Deck.Place(Lane, FVector(-492, 0, 1.5), FVector(808, 212, 1.2));
        for (const double Side : {-1.0, 1.0})
        {
            Deck.Place(Accent, FVector(-492, Side * 101, 2.3), FVector(806, 3.4, 0.5));
            Deck.Place(Accent, FVector(-165, Side * 22.0, 2.1), FVector(34, 9, 0.5));
            Deck.Place(Rim, FVector(-204, Side * 449, 65), FVector(1590, 11, 8));
            for (int32 Post = 0; Post < 11; ++Post)
            {
                const double X = -958.0 + Post * 148.0;
                Deck.Place(Strongback, FVector(X, Side * 449, 30), FVector(10, 10, 60));
                if (Post % 2 == 0)
                {
                    Deck.Place(Accent, FVector(X, Side * 449, 68), FVector(12, 13, 10));
                }
            }
        }
        Deck.Place(Rim, FVector(578, 0, 65), FVector(10, 892, 8));
        for (const double Y : {-414.0, -275.0, -137.0, 0.0, 137.0, 275.0, 414.0})
        {
            Deck.Place(Strongback, FVector(578, Y, 30), FVector(9, 9, 60));
        }
        Deck.Place(Lane, FVector(468, 0, 1.35), FVector(66, 197, 1.2));
        Deck.Place(Accent, FVector(471, 0, 2.3), FVector(3.5, 188, 0.6));

        // Instrument face and operating side are local to the deck. The measuring model owns the adjacent display.
        Deck.Place(DarkHousing, FVector(50, 0, 8), FVector(124, 150, 16));
        Deck.Place(DarkHousing, FVector(50, 0, 53), FVector(57, 72, 74));
        Deck.Place(Rim, FVector(50, 0, 91), FVector(83, 131, 16), FRotator(13, 0, 0));
        Deck.Place(DarkHousing, FVector(48, 0, 101), FVector(65, 114, 12), FRotator(13, 0, 0));
        Deck.Place(Accent, FVector(42, 0, 109), FVector(43, 78, 3), FRotator(13, 0, 0));
        Deck.Place(Disc, FVector(61, -49, 111), FVector(9, 9, 7));
        Deck.Place(Disc, FVector(60, 48, 111), FVector(9, 9, 7));
        Deck.Place(DarkHousing, FVector(101, 0, 146), FVector(10, 230, 68));
        Deck.Place(Strongback, FVector(103, -89, 58), FVector(8, 10, 111));
        Deck.Place(Strongback, FVector(103, 89, 58), FVector(8, 10, 111));
        Deck.Place(Rim, FVector(94, 0, 118), FVector(4, 221, 4));
        Deck.Sign(TEXT("SurveyDeckTitle"), NSLOCTEXT("EarthSurveyScene", "EarthSurvey", "Earth Survey"), FVector(94, 0, 160), 27, FColor(248, 235, 203));
        Deck.Sign(TEXT("SurveyGlobeLabel"), NSLOCTEXT("EarthSurveyScene", "SchematicGlobe", "Schematic globe"), FVector(93, 0, 135), 15, FColor(164, 222, 214));
    }

    void DressSky(AActor& Owner, UMaterialInterface& Emissive)
    {
        UProceduralMeshComponent& Sky = AddSurface(Owner, TEXT("DistantStarfield"));
        FOrbitalSurface ColdStars;
        FOrbitalSurface WarmStars;
        FRandomStream Astronomy(4612400);
        constexpr double Distance = 38500.0;
        for (int32 Point = 0; Point < 475; ++Point)
        {
            const double Z = Astronomy.FRandRange(-0.22, 1.0);
            const double Azimuth = Astronomy.FRandRange(0.0, UE_DOUBLE_TWO_PI);
            const double Horizontal = FMath::Sqrt(FMath::Max(0.0, 1.0 - Z * Z));
            const FVector Direction(Horizontal * FMath::Cos(Azimuth), Horizontal * FMath::Sin(Azimuth), Z);
            const double HalfWidth = 0.5 * (Point % 23 == 0 ? 112.0 : Astronomy.FRandRange(55.0, 82.0)) / Distance;
            const FVector Right(-FMath::Sin(Azimuth), FMath::Cos(Azimuth), 0.0);
            const FVector Up = FVector::CrossProduct(Direction, Right);
            (Point % 4 == 0 ? WarmStars : ColdStars).Face({
                (Direction - Right * HalfWidth).GetSafeNormal(), (Direction + Up * HalfWidth).GetSafeNormal(),
                (Direction + Right * HalfWidth).GetSafeNormal(), (Direction - Up * HalfWidth).GetSafeNormal()},
                FVector::ZeroVector, Distance, -1.0);
        }
        ColdStars.Apply(Sky, Emissive, 0, TEXT("B8D9F2"), 10000.0f);
        WarmStars.Apply(Sky, Emissive, 1, TEXT("F2E3BD"), 8200.0f);
        Sky.RegisterComponent();
    }

    void LightDeck(UWorld& World)
    {
        if (ADirectionalLight* Sun = World.SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-49.0, 24.0, 0.0)))
        {
            UDirectionalLightComponent* Light = CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
            Light->SetMobility(EComponentMobility::Movable);
            Light->SetForwardShadingPriority(1);
            Light->SetIntensity(17000.0f);
            Light->SetLightColor(FLinearColor(1.0f, 0.96f, 0.91f));
        }
        if (ADirectionalLight* Fill = World.SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-19.0, -23.0, 0.0)))
        {
            UDirectionalLightComponent* Light = CastChecked<UDirectionalLightComponent>(Fill->GetLightComponent());
            Light->SetMobility(EComponentMobility::Movable);
            Light->SetIntensity(4300.0f);
            Light->SetLightColor(FLinearColor(0.64f, 0.81f, 1.0f));
            Light->SetCastShadows(false);
        }
        if (APostProcessVolume* View = World.SpawnActor<APostProcessVolume>(FVector::ZeroVector, FRotator::ZeroRotator))
        {
            View->bUnbound = true;
            View->Settings.bOverride_AutoExposureMinBrightness = true;
            View->Settings.bOverride_AutoExposureMaxBrightness = true;
            View->Settings.AutoExposureMinBrightness = 12.15f;
            View->Settings.AutoExposureMaxBrightness = 12.15f;
            View->Settings.bOverride_MotionBlurAmount = true;
            View->Settings.MotionBlurAmount = 0.0f;
        }
    }
}

ARiverlightEarthSurveyVista::ARiverlightEarthSurveyVista()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;
}

void ARiverlightEarthSurveyVista::EnableLimb(UMaterialInterface& Emissive, const FVector& Center, double Radius)
{
    LimbMaterial = &Emissive;
    EarthCenter = Center;
    EarthRadius = Radius;
    bLogLimb = FParse::Param(FCommandLine::Get(), TEXT("RiverlightEarthLimbDiagnostics"));
    SetActorTickEnabled(true);
}

void ARiverlightEarthSurveyVista::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);

    for (int32 Index = LocalLimbs.Num() - 1; Index >= 0; --Index)
    {
        FLocalLimb& Limb = LocalLimbs[Index];
        if (!Limb.Controller.IsValid() || !Limb.Controller->GetLocalPlayer())
        {
            for (UProceduralMeshComponent* Band : Limb.Bands)
            {
                Band->DestroyComponent();
            }
            LocalLimbs.RemoveAtSwap(Index);
        }
    }

    for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        APlayerController* Controller = It->Get();
        if (!Controller || !Controller->GetLocalPlayer() || LocalLimbs.ContainsByPredicate(
            [Controller](const FLocalLimb& Limb) { return Limb.Controller.Get() == Controller; }))
        {
            continue;
        }

        FLocalLimb& Limb = LocalLimbs.AddDefaulted_GetRef();
        Limb.Controller = Controller;
        for (int32 Layer = 0; Layer < UE_ARRAY_COUNT(Limb.Bands); ++Layer)
        {
            auto* Band = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
            AddInstanceComponent(Band);
            Band->SetupAttachment(GetRootComponent());
            Band->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Band->SetGenerateOverlapEvents(false);
            Band->SetCanEverAffectNavigation(false);
            Band->SetCastShadow(false);
            Band->SetVisibility(false);
            BuildLimbBand(*Band, *LimbMaterial, Layer);
            Band->RegisterComponent();
            Limb.Bands[Layer] = Band;
        }

        // The ordinary local view builds its hidden primitive list from its controller.
        for (const FLocalLimb& Other : LocalLimbs)
        {
            if (Other.Controller == Controller)
            {
                continue;
            }
            for (int32 Layer = 0; Layer < UE_ARRAY_COUNT(Limb.Bands); ++Layer)
            {
                Controller->HiddenPrimitiveComponents.Add(Other.Bands[Layer]);
                Other.Controller->HiddenPrimitiveComponents.Add(Limb.Bands[Layer]);
            }
        }
    }

    for (FLocalLimb& Limb : LocalLimbs)
    {
        const APlayerCameraManager* Manager = Limb.Controller->PlayerCameraManager;
        const FVector Camera = Manager ? Manager->GetCameraLocation() : EarthCenter;
        const FVector Offset = Camera - EarthCenter;
        const double Distance = Offset.Size();
        const bool bValid = Manager && Manager->GetViewTarget() && !Camera.ContainsNaN()
            && Distance >= MinimumLimbDistance * EarthRadius && Distance <= MaximumLimbDistance * EarthRadius;
        if (bValid && (!Limb.bVisible || !Camera.Equals(Limb.LastCamera, 0.1)))
        {
            const FVector Axis = Offset / Distance;
            const FQuat Rotation = FRotationMatrix::MakeFromZ(Axis).ToQuat();
            const double TangentDepth = FMath::Square(EarthRadius) / Distance;
            for (int32 Layer = 0; Layer < UE_ARRAY_COUNT(Limb.Bands); ++Layer)
            {
                const double Shell = EarthRadius * (1.0 + LimbOffsetsCm[Layer] / SurveyGlobeRadiusCm);
                // Stagger behind the surface tangent so the globe clips the inner edge
                // and the brighter inner band covers the inward overlap of the outer bands.
                const double Plane = TangentDepth - EarthRadius * (0.012 + 0.003 * Layer);
                const double ProjectedRadius = (Distance - Plane) * Shell / FMath::Sqrt(FMath::Square(Distance) - FMath::Square(Shell));
                Limb.Bands[Layer]->SetWorldTransform(FTransform(Rotation, EarthCenter + Axis * Plane,
                    FVector(ProjectedRadius, ProjectedRadius, 1.0)));
            }
            Limb.LastCamera = Camera;
            if (bLogLimb && !Limb.bLogged)
            {
                const double OuterShell = EarthRadius * (1.0 + LimbOffsetsCm[2] / SurveyGlobeRadiusCm);
                const double Width = FMath::RadiansToDegrees(FMath::Asin(OuterShell / Distance) - FMath::Asin(EarthRadius / Distance));
                UE_LOG(LogRiverlightEarthSurveyScene, Display,
                    TEXT("Earth limb camera_cm=%s center_cm=%s globe_radius_cm=%.3f outer_radius_cm=%.3f width_deg=%.4f"),
                    *Camera.ToCompactString(), *EarthCenter.ToCompactString(), EarthRadius, OuterShell, Width);
                Limb.bLogged = true;
            }
        }
        if (bValid != Limb.bVisible)
        {
            for (UProceduralMeshComponent* Band : Limb.Bands)
            {
                Band->SetVisibility(bValid);
            }
            Limb.bVisible = bValid;
        }
    }
}

void BuildRiverlightEarthSurveyScene(UWorld& World, bool bDistantBackdrop)
{
    for (TActorIterator<AActor> It(&World); It; ++It)
    {
        if (It->ActorHasTag(SceneTag))
        {
            return;
        }
    }
    ARiverlightEarthSurveyVista* Owner = World.SpawnActor<ARiverlightEarthSurveyVista>();
    if (!Owner)
    {
        return;
    }
    Owner->Tags.Add(SceneTag);
    USceneComponent* Root = NewObject<USceneComponent>(Owner, TEXT("OrbitalDeckRoot"));
    Owner->SetRootComponent(Root);
    Owner->AddInstanceComponent(Root);
    Root->SetMobility(EComponentMobility::Static);
    Root->RegisterComponent();
    AddDeckCollision(*Owner, TEXT("WalkableOrbitalDeck"), FVector(-205, 0, -21), FVector(805, 455, 21), true);
    AddDeckCollision(*Owner, TEXT("SafetyFore"), FVector(579, 0, 200), FVector(8, 455, 200));
    AddDeckCollision(*Owner, TEXT("SafetyAft"), FVector(-990, 0, 200), FVector(8, 455, 200));
    AddDeckCollision(*Owner, TEXT("SafetyPort"), FVector(-205, -449, 200), FVector(805, 8, 200));
    AddDeckCollision(*Owner, TEXT("SafetyStarboard"), FVector(-205, 449, 200), FVector(805, 8, 200));
    if (World.GetNetMode() == NM_DedicatedServer)
    {
        return;
    }

    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    UMaterialInterface* Emissive = GEngine ? GEngine->EmissiveMeshMaterial.Get() : nullptr;
    if (!Cube || !Cylinder || !Material || !Emissive)
    {
        UE_LOG(LogRiverlightEarthSurveyScene, Error, TEXT("Earth Survey floor built but native render assets are unavailable."));
        return;
    }
    FDeckDressing Deck{*Owner, *Material};
    BuildDeck(Deck, *Cube, *Cylinder);
    DressSky(*Owner, *Emissive);
    const FEarthFrame Earth(bDistantBackdrop);
    UProceduralMeshComponent& Ocean = AddSurface(*Owner, TEXT("CurvedOcean"));
    BuildOcean(Ocean, *Emissive, Earth);
    Ocean.RegisterComponent();
    BuildLand(*Owner, *Emissive, Earth);
    BuildClouds(*Owner, *Emissive, Earth);
    Owner->EnableLimb(*Emissive, Earth.Center, Earth.RadiusCm);
    LightDeck(World);
    UE_LOG(LogRiverlightEarthSurveyScene, Display,
        TEXT("Earth Survey deck ground_cm=0 schematic_globe=1 sample_lat_deg=%.2f sample_lon_deg=%.2f displayed_altitude_km=%.0f deck_obliquity_deg=%.0f land_source=natural_earth_110m plinth_cm=(50,0,0) operator_cm=(-165,0,0)"),
        Latitude, Longitude, AltitudeKm, DeckObliquity);
    if (bDistantBackdrop)
    {
        const double OuterRadius = Earth.LayerRadius(LimbOffsetsCm[UE_ARRAY_COUNT(LimbOffsetsCm) - 1]);
        UE_LOG(LogRiverlightEarthSurveyScene, Display,
            TEXT("Earth Survey backdrop=distant center_x_cm=%.3f center_y_cm=%.3f center_z_cm=%.3f render_radius_cm=%.3f outer_radius_cm=%.3f max_z_bound_cm=%.3f max_origin_distance_bound_cm=%.3f"),
            Earth.Center.X, Earth.Center.Y, Earth.Center.Z, Earth.RadiusCm, OuterRadius, Earth.Center.Z + OuterRadius,
            Earth.Center.Size() + OuterRadius);
    }
}

void BuildRiverlightLunarCrewEarthBerth(UWorld& World)
{
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Cube || !Material)
    {
        return;
    }
    for (TActorIterator<AActor> It(&World); It; ++It)
    {
        if (!It->ActorHasTag(SceneTag))
        {
            continue;
        }
        FDeckDressing Deck{**It, *Material};
        auto& Pad = Deck.Batch(*Cube, TEXT("LunarCrewEarthPad"), TEXT("2A5F69"));
        auto& Trim = Deck.Batch(*Cube, TEXT("LunarCrewEarthTrim"), TEXT("83E1DD"), false);
        auto& Systems = Deck.Batch(*Cube, TEXT("LunarCrewSystemsLane"), TEXT("FFCB83"), false);
        const FVector Berth = RiverlightEarthSurveyScene::CraftBerth;
        Deck.Place(Pad, Berth + FVector(0, 0, -45), FVector(310, 218, 7));
        for (double Y : {-111.0, 111.0})
        {
            Deck.Place(Trim, Berth + FVector(0, Y, -39), FVector(300, 4.6, 4.5));
        }
        Deck.Place(Trim, FVector(-530, 265, 2), FVector(146, 92, 3));
        Deck.Place(Systems, FVector(-530, 375, 2), FVector(146, 92, 3));
        Deck.Sign(TEXT("LunarCrewEarthExit"), NSLOCTEXT("RiverlightLunarCrew", "EarthBerth", "LUNAR SURVEY  /  EARTH BERTH"),
            FVector(-394, 320, 115), 16.0f, FColor(183, 241, 245));
        return;
    }
}
