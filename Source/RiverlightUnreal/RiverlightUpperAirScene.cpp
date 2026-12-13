#include "RiverlightUpperAirScene.h"

#include "RiverlightCoastalWatch.h"
#include "RiverlightUpperAirCoordinates.h"

#include "Algo/Reverse.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/RandomStream.h"
#include "ProceduralMeshComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightUpperAirScene, Log, All);

namespace
{
    const FVector BeaconCenter = RiverlightUpperAirCoordinates::BeaconFeet + FVector(0.0, 0.0, 115.0);
    constexpr double BeaconInnerRadius = 3750.0;
    constexpr double BeaconOuterRadius = 4300.0;
    constexpr double BeaconReadoutRadius = 510.0;
    constexpr double PlanetRadius = 32000000.0;
    constexpr double EarthRadiusKm = 6371.0088;
    constexpr double CoarseOceanHeight = -344.0;
    const FVector ViewUp(-0.2419218956, 0.0, 0.9702957263);
    const FVector ViewEast(0.9702957263, 0.0, 0.2419218956);

    UMaterialInstanceDynamic* Paint(UObject& Outer, UMaterialInterface& Base, const TCHAR* Color, float Strength)
    {
        UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(&Base, &Outer);
        FLinearColor Value = FLinearColor::FromSRGBColor(FColor::FromHex(Color)) * Strength;
        Value.A = 1.0;
        Material->SetVectorParameterValue(TEXT("Color"), Value);
        return Material;
    }

    struct FPatch
    {
        TArray<FVector> Positions;
        TArray<int32> Indices;
        TArray<FVector> Normals;

        void Face(TArray<FVector> Points, const FVector& Wanted)
        {
            FVector Normal = FVector::CrossProduct(Points[2] - Points[0], Points[1] - Points[0]).GetSafeNormal();
            if (FVector::DotProduct(Normal, Wanted) < 0.0)
            {
                Algo::Reverse(Points);
                Normal *= -1.0;
            }
            const int32 First = Positions.Num();
            for (const FVector& Position : Points)
            {
                Positions.Add(Position);
                Normals.Add(Normal);
            }
            for (int32 Index = 2; Index < Points.Num(); ++Index)
            {
                Indices.Append({First, First + Index - 1, First + Index});
            }
        }

        void Put(UProceduralMeshComponent& Mesh, int32 Section, UMaterialInterface& Material, const TCHAR* Color, float Strength)
        {
            if (!Indices.IsEmpty())
            {
                Mesh.CreateMeshSection_LinearColor(Section, Positions, Indices, Normals, {}, {}, {}, false);
                Mesh.SetMaterial(Section, Paint(Mesh, Material, Color, Strength));
            }
        }
    };

    UProceduralMeshComponent& MeshFor(AActor& Owner, USceneComponent& Parent, const TCHAR* Name)
    {
        UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(&Owner, Name);
        Owner.AddInstanceComponent(Mesh);
        Mesh->SetupAttachment(&Parent);
        Mesh->SetMobility(Parent.GetMobility());
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCastShadow(false);
        return *Mesh;
    }

    FVector PlanetPoint(double Polar, double Azimuth, double Radius)
    {
        const FVector Direction = ViewUp * FMath::Cos(Polar) + FMath::Sin(Polar)
            * (ViewEast * FMath::Cos(Azimuth) + FVector::RightVector * FMath::Sin(Azimuth));
        return Direction * Radius;
    }

    void PutPlanet(AActor& Owner, USceneComponent& Parent, UMaterialInterface& Emissive)
    {
        UProceduralMeshComponent& Globe = MeshFor(Owner, Parent, TEXT("UpperAirEarthHemisphere"));
        FPatch Cover[7];
        constexpr int32 Rings = 91;
        constexpr int32 Sectors = 160;
        for (int32 Ring = 0; Ring < Rings; ++Ring)
        {
            const double A = FMath::DegreesToRadians(Ring * 0.55);
            const double B = FMath::DegreesToRadians((Ring + 1) * 0.55);
            for (int32 Sector = 0; Sector < Sectors; ++Sector)
            {
                const double C = UE_DOUBLE_TWO_PI * Sector / Sectors;
                const double D = UE_DOUBLE_TWO_PI * (Sector + 1) / Sectors;
                const double Azimuth = (C + D) * 0.5;
                const double East = FMath::Cos(Azimuth) * (Ring + 0.5) * 0.55;
                const double North = FMath::Sin(Azimuth) * (Ring + 0.5) * 0.55;
                const double Coast = 0.6 + 0.7 * FMath::Sin(North * 0.38) + 0.24 * FMath::Sin(North * 0.97)
                    - 0.09 * North + 0.25 * FMath::Sin(North * 2.12);
                const double Inland = East - Coast;
                const double Weather = FMath::Sin(East * 1.38 + North * 0.93) + 0.51 * FMath::Sin(East * 2.17 - North * 1.32);
                const int32 Band = Weather > 1.42 ? 6 : Inland > 2.3 ? (North > 2.4 || Weather > 0.2 ? 4 : 5)
                    : Inland > 0.0 ? 3 : Inland > -1.7 ? 2 : Weather > 0.21 ? 1 : 0;
                const FVector P0 = PlanetPoint(A, C, PlanetRadius);
                const FVector P1 = PlanetPoint(B, C, PlanetRadius);
                const FVector P2 = PlanetPoint(B, D, PlanetRadius);
                const FVector P3 = PlanetPoint(A, D, PlanetRadius);
                if (Ring == 0)
                {
                    Cover[Band].Face({P0, P1, P2}, P1);
                }
                else
                {
                    Cover[Band].Face({P0, P1, P2, P3}, P1);
                }
            }
        }
        const TCHAR* Palette[] = {TEXT("174E77"), TEXT("205D83"), TEXT("297E87"), TEXT("63836D"),
            TEXT("778A66"), TEXT("9A8866"), TEXT("B4C8C7")};
        for (int32 Section = 0; Section < UE_ARRAY_COUNT(Cover); ++Section)
        {
            Cover[Section].Put(Globe, Section, Emissive, Palette[Section], Section == 6 ? 2350.0f : 4020.0f);
        }
        Globe.RegisterComponent();

        UProceduralMeshComponent& Limb = MeshFor(Owner, Parent, TEXT("UpperAirBlueLimb"));
        const double Angles[] = {9.55, 10.1, 10.58, 11.11};
        const TCHAR* Hues[] = {TEXT("2C839E"), TEXT("51B7CE"), TEXT("325E85")};
        for (int32 Band = 0; Band < UE_ARRAY_COUNT(Hues); ++Band)
        {
            FPatch Ring;
            const double Near = FMath::DegreesToRadians(Angles[Band]);
            const double Far = FMath::DegreesToRadians(Angles[Band + 1]);
            const double Radius = PlanetRadius + 10800.0 + Band * 4900.0;
            for (int32 Index = 0; Index < Sectors; ++Index)
            {
                const double A = UE_DOUBLE_TWO_PI * Index / Sectors;
                const double B = UE_DOUBLE_TWO_PI * (Index + 1) / Sectors;
                const FVector P0 = PlanetPoint(Near, A, Radius);
                Ring.Face({P0, PlanetPoint(Far, A, Radius), PlanetPoint(Far, B, Radius), PlanetPoint(Near, B, Radius)}, P0);
            }
            Ring.Put(Limb, Band, Emissive, Hues[Band], 4800.0f);
        }
        Limb.RegisterComponent();
    }

    void PutStars(AActor& Owner, USceneComponent& Parent, UMaterialInterface& Emissive)
    {
        UProceduralMeshComponent& Field = MeshFor(Owner, Parent, TEXT("UpperAirDistantStars"));
        FPatch Sapphire;
        FPatch Gold;
        FRandomStream Layout(124110);
        constexpr double Radius = 44000000.0;
        for (int32 Index = 0; Index < 420; ++Index)
        {
            const double Z = Layout.FRandRange(-0.18, 1.0);
            const double Az = Layout.FRandRange(0.0, UE_DOUBLE_TWO_PI);
            const double Across = FMath::Sqrt(FMath::Max(0.0, 1.0 - Z * Z));
            const FVector Direction(Across * FMath::Cos(Az), Across * FMath::Sin(Az), Z);
            const FVector Right(-FMath::Sin(Az), FMath::Cos(Az), 0);
            const FVector Up = FVector::CrossProduct(Direction, Right);
            const double Width = Radius * (Index % 19 == 0 ? 0.00118 : Layout.FRandRange(0.00063, 0.0009));
            const FVector At = Direction * Radius;
            (Index % 4 == 0 ? Gold : Sapphire).Face({At + Up * Width, At + Right * Width,
                At - Up * Width, At - Right * Width}, -Direction);
        }
        Sapphire.Put(Field, 0, Emissive, TEXT("C5E2F0"), 9000.0f);
        Gold.Put(Field, 1, Emissive, TEXT("F2E5C6"), 7600.0f);
        Field.RegisterComponent();
    }

    void PutSeaAndHeadlands(AActor& Owner, USceneComponent& Parent, UMaterialInterface& Emissive)
    {
        UProceduralMeshComponent& Low = MeshFor(Owner, Parent, TEXT("UpperAirWiderCoast"));
        FPatch Ocean;
        FPatch Mainland;
        FPatch Shoal;
        constexpr double Reach = 160000000.0;
        Ocean.Face({FVector(-Reach, -Reach, CoarseOceanHeight), FVector(Reach, -Reach, CoarseOceanHeight),
            FVector(Reach, Reach, CoarseOceanHeight), FVector(-Reach, Reach, CoarseOceanHeight)}, FVector::UpVector);
        auto Coastline = [](double Side)
        {
            return -4700.0 + 3500.0 * FMath::Sin(Side / 11500.0) + 4900.0 * FMath::Sin(Side / 29400.0)
                - 2500.0 * FMath::Cos(Side / 94000.0) - 0.06 * FMath::Abs(Side);
        };
        for (int32 Strip = -140; Strip < 140; ++Strip)
        {
            const double A = Strip * 10000.0;
            const double B = (Strip + 1) * 10000.0;
            const double X = Coastline(A);
            const double NextX = Coastline(B);
            Mainland.Face({FVector(-Reach, A, -274), FVector(X, A, -274), FVector(NextX, B, -274), FVector(-Reach, B, -274)}, FVector::UpVector);
            Shoal.Face({FVector(X, A, -320), FVector(X + 2800, A, -320), FVector(NextX + 2800, B, -320), FVector(NextX, B, -320)}, FVector::UpVector);
        }
        Ocean.Put(Low, 0, Emissive, TEXT("2B6480"), 3250.0f);
        Mainland.Put(Low, 1, Emissive, TEXT("647866"), 2400.0f);
        Shoal.Put(Low, 2, Emissive, TEXT("4F8B8D"), 3000.0f);
        Low.RegisterComponent();
    }

    void PutCloudFields(AActor& Owner, USceneComponent& Parent, UStaticMesh& Sphere, UMaterialInterface& Base)
    {
        UInstancedStaticMeshComponent* Cloud = NewObject<UInstancedStaticMeshComponent>(&Owner, TEXT("UpperAirCoastalClouds"));
        Owner.AddInstanceComponent(Cloud);
        Cloud->SetupAttachment(&Parent);
        Cloud->SetMobility(EComponentMobility::Static);
        Cloud->SetStaticMesh(&Sphere);
        Cloud->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Cloud->SetGenerateOverlapEvents(false);
        Cloud->SetCastShadow(false);
        Cloud->SetMaterial(0, Paint(*Cloud, Base, TEXT("C5D6D9"), 1.0f));
        Cloud->RegisterComponent();
        FRandomStream Form(6400599);
        const double Altitudes[] = {120000.0, 463000.0, 1070000.0};
        for (int32 Layer = 0; Layer < UE_ARRAY_COUNT(Altitudes); ++Layer)
        {
            for (int32 Band = 0; Band < 21; ++Band)
            {
                const double Side = Band % 2 == 0 ? -1.0 : 1.0;
                const double X = Band * 56500.0 - 150000.0 + Form.FRandRange(-24000.0, 24000.0);
                const double Y = Side * Form.FRandRange(34000.0, 272000.0);
                const double Width = Form.FRandRange(27000.0, 92000.0) * (1.0 + Layer * 0.23);
                const double Height = Form.FRandRange(3500.0, 9100.0) * (1.0 - Layer * 0.26);
                for (int32 Puff = 0; Puff < 6; ++Puff)
                {
                    const FVector Position(X + Puff * Width * 0.22, Y + Form.FRandRange(-16000.0, 16000.0),
                        Altitudes[Layer] + Form.FRandRange(-1250.0, 1250.0));
                    const FVector Size(Width * Form.FRandRange(0.55, 1.1), Width * Form.FRandRange(0.38, 0.57), Height);
                    Cloud->AddInstance(FTransform(FRotator(0.0, Form.FRandRange(-11.0, 11.0), 0.0), Position, Size / 100.0));
                }
            }
        }
    }

    FVector GatePoint(double Radius, double Angle, double Depth)
    {
        return FVector(Depth, Radius * FMath::Cos(Angle), Radius * FMath::Sin(Angle));
    }

    void GateArc(FPatch& Patch, double Inner, double Outer, double Start, double End)
    {
        const int32 Segments = FMath::Max(1, FMath::CeilToInt((End - Start) / 4.0));
        for (int32 Index = 0; Index < Segments; ++Index)
        {
            const double A = FMath::DegreesToRadians(FMath::Lerp(Start, End, Index / static_cast<double>(Segments)));
            const double B = FMath::DegreesToRadians(FMath::Lerp(Start, End, (Index + 1) / static_cast<double>(Segments)));
            for (const double Side : {-1.0, 1.0})
            {
                const double X = Side * 82.0;
                Patch.Face({GatePoint(Inner, A, X), GatePoint(Outer, A, X), GatePoint(Outer, B, X), GatePoint(Inner, B, X)}, FVector(Side, 0, 0));
            }
            const FVector OuterA = GatePoint(Outer, A, -82.0);
            const FVector OuterB = GatePoint(Outer, B, -82.0);
            Patch.Face({OuterA, OuterB, GatePoint(Outer, B, 82.0), GatePoint(Outer, A, 82.0)}, OuterA + OuterB);
        }
    }

    UTextRenderComponent* PutLabel(AActor& Owner, USceneComponent& Parent, const TCHAR* Name, const FText& Label,
        const FVector& Position, float Size, double Yaw)
    {
        UTextRenderComponent* Text = NewObject<UTextRenderComponent>(&Owner, Name);
        Owner.AddInstanceComponent(Text);
        Text->SetupAttachment(&Parent);
        Text->SetMobility(EComponentMobility::Static);
        Text->SetRelativeLocation(Position);
        Text->SetRelativeRotation(FRotator(0, Yaw, 0));
        Text->SetText(Label);
        Text->SetHorizontalAlignment(EHTA_Center);
        Text->SetVerticalAlignment(EVRTA_TextCenter);
        Text->SetTextRenderColor(FColor(167, 236, 244));
        Text->SetWorldSize(Size);
        Text->SetCastShadow(false);
        Text->RegisterComponent();
        return Text;
    }

    void PutLaunchMark(AActor& Owner, USceneComponent& Parent, UMaterialInterface& Emissive)
    {
        UProceduralMeshComponent& Mark = MeshFor(Owner, Parent, TEXT("UpperAirLaunchMarker"));
        Mark.SetRelativeLocation(RiverlightUpperAirCoordinates::LaunchFloor);
        FPatch Chevrons;
        for (const double X : {-96.0, -49.0, -2.0})
        {
            for (const double Side : {-1.0, 1.0})
            {
                Chevrons.Face({FVector(X + 27.0, 0, 3.7), FVector(X + 17.0, 0, 3.7),
                    FVector(X, Side * 45.0, 3.7), FVector(X + 10.0, Side * 45.0, 3.7)}, FVector::UpVector);
            }
        }
        Chevrons.Put(Mark, 0, Emissive, TEXT("8AC7CE"), 2700.0f);
        Mark.RegisterComponent();
        PutLabel(Owner, Parent, TEXT("UpperAirLaunchText"), NSLOCTEXT("RiverlightUpperAirScene", "LaunchMarker", "Upper-air launch"),
            RiverlightUpperAirCoordinates::LaunchFloor + FVector(62, -141, 91), 20.0f, 180.0);
    }

    void PutGate(AActor& Owner, USceneComponent& Parent, UMaterialInterface& Emissive)
    {
        UProceduralMeshComponent& Gate = MeshFor(Owner, Parent, TEXT("UpperAirFixedSurveyGate"));
        Gate.SetRelativeLocation(BeaconCenter);
        FPatch Frame;
        FPatch Accents;
        FPatch Pips;
        FPatch ReadoutBorder;
        FPatch Readout;
        for (int32 Quarter = 0; Quarter < 4; ++Quarter)
        {
            const double Angle = Quarter * 90.0;
            GateArc(Frame, BeaconInnerRadius, BeaconOuterRadius, Angle + 6.0, Angle + 84.0);
            GateArc(Accents, BeaconInnerRadius - 92.0, BeaconInnerRadius + 130.0, Angle + 22.0, Angle + 68.0);
            GateArc(Pips, BeaconOuterRadius + 94.0, BeaconOuterRadius + 403.0, Angle - 4.0, Angle + 4.0);
            GateArc(ReadoutBorder, BeaconReadoutRadius - 70.0, BeaconReadoutRadius - 23.0, Angle + 5.0, Angle + 85.0);
            GateArc(Readout, BeaconReadoutRadius - 23.0, BeaconReadoutRadius + 23.0, Angle + 5.0, Angle + 85.0);
            GateArc(ReadoutBorder, BeaconReadoutRadius + 23.0, BeaconReadoutRadius + 70.0, Angle + 5.0, Angle + 85.0);
        }
        Frame.Put(Gate, 0, Emissive, TEXT("4BBCCB"), 5200.0f);
        Accents.Put(Gate, 1, Emissive, TEXT("99FFFF"), 8500.0f);
        Pips.Put(Gate, 2, Emissive, TEXT("CBE9DF"), 5100.0f);
        ReadoutBorder.Put(Gate, 3, Emissive, TEXT("163C55"), 3500.0f);
        Readout.Put(Gate, 4, Emissive, TEXT("72E7EB"), 7600.0f);
        Gate.RegisterComponent();
    }
}

ARiverlightUpperAirVista::ARiverlightUpperAirVista()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("UpperAirVistaRoot"));
    RootComponent->SetMobility(EComponentMobility::Static);
    Planet = CreateDefaultSubobject<USceneComponent>(TEXT("UpperAirPlanetFrame"));
    Planet->SetupAttachment(RootComponent);
    Stars = CreateDefaultSubobject<USceneComponent>(TEXT("UpperAirStarFrame"));
    Stars->SetupAttachment(RootComponent);
}

void ARiverlightUpperAirVista::Build(UMaterialInterface& Emissive)
{
    PutGate(*this, *RootComponent, Emissive);
    const FText Label = NSLOCTEXT("RiverlightUpperAirScene", "SurveyGate", "110 km | Survey gate");
    WestGateText = PutLabel(*this, *RootComponent, TEXT("GateTextWest"), Label,
        BeaconCenter + FVector(-150, 0, 5000), 540.0f, 180.0);
    EastGateText = PutLabel(*this, *RootComponent, TEXT("GateTextEast"), Label,
        BeaconCenter + FVector(150, 0, 5000), 540.0f, 0.0);
    EastGateText->SetVisibility(false);
    PutPlanet(*this, *Planet, Emissive);
    PutStars(*this, *Stars, Emissive);
    Planet->SetVisibility(false, true);
    Stars->SetVisibility(false, true);
}

void ARiverlightUpperAirVista::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const APlayerController* Controller = UGameplayStatics::GetPlayerController(this, 0);
    if (!Controller || !Controller->IsLocalController() || !Controller->PlayerCameraManager || !Controller->GetPawn())
    {
        return;
    }
    const FVector Camera = Controller->PlayerCameraManager->GetCameraLocation();
    if (WestGateText && EastGateText)
    {
        const bool bViewFromWest = Camera.X < BeaconCenter.X;
        WestGateText->SetVisibility(bViewFromWest);
        EastGateText->SetVisibility(!bViewFromWest);
    }
    const double HeightKm = FMath::Max(0.0, Camera.Z / 100000.0);
    const bool bPlanet = HeightKm >= 8.0;
    const bool bStars = HeightKm >= 29.0;
    if (Planet->IsVisible() != bPlanet)
    {
        Planet->SetVisibility(bPlanet, true);
    }
    if (Stars->IsVisible() != bStars)
    {
        Stars->SetVisibility(bStars, true);
    }
    if (bPlanet)
    {
        const double Blend = FMath::SmoothStep(8.0, 45.0, HeightKm);
        const double Distance = PlanetRadius * (1.0 + HeightKm / EarthRadiusKm + 0.18 * (1.0 - Blend));
        Planet->SetWorldLocation(Camera - ViewUp * Distance);
    }
    if (bStars)
    {
        Stars->SetWorldLocation(Camera);
    }
}

void BuildRiverlightUpperAirScene(UWorld& World)
{
    BuildRiverlightCoastalWatch(World);
    if (World.GetNetMode() == NM_DedicatedServer)
    {
        return;
    }
    for (TActorIterator<ARiverlightUpperAirVista> It(&World); It; ++It)
    {
        return;
    }

    UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    UMaterialInterface* Emissive = GEngine ? GEngine->EmissiveMeshMaterial.Get() : nullptr;
    if (!Sphere || !Base || !Emissive)
    {
        UE_LOG(LogRiverlightUpperAirScene, Error, TEXT("Upper Air coast ready but the distant art assets could not be loaded."));
        return;
    }
    ARiverlightUpperAirVista* Vista = World.SpawnActor<ARiverlightUpperAirVista>();
    if (!Vista)
    {
        return;
    }
    // The root is fixed. Only the distant view frames follow the local camera.
    USceneComponent& Root = *Vista->GetRootComponent();
    PutSeaAndHeadlands(*Vista, Root, *Emissive);
    PutCloudFields(*Vista, Root, *Sphere, *Base);
    PutLaunchMark(*Vista, Root, *Emissive);
    Vista->Build(*Emissive);
    UE_LOG(LogRiverlightUpperAirScene, Display,
        TEXT("Upper Air scenery coast_cm=%s gate_center_cm=%s gate_feet_cm=%s gate_aperture_radius_cm=%.0f cloud_layers_km=1.20,4.63,10.70 horizon=schematic"),
        *RiverlightUpperAirCoordinates::LaunchFloor.ToCompactString(), *BeaconCenter.ToCompactString(),
        *RiverlightUpperAirCoordinates::BeaconFeet.ToCompactString(), BeaconInnerRadius);
}
