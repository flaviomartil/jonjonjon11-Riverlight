#include "RiverlightQtcFieldMode.h"

#include "RiverlightFieldGpu.h"
#include "RiverlightGameMode.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InputComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Canvas.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

#include <cmath>

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightQtc, Log, All);

namespace
{
    constexpr int32 ParticleCount = 20000;
    constexpr int32 HydrogenSampleCount = 12000;
    constexpr int32 TargetWidth = 256;
    constexpr int32 TargetHeight = FMath::DivideAndRoundUp(ParticleCount, TargetWidth);
    constexpr float FixedStep = 1.0f / 90.0f;
    constexpr int32 MaximumSubsteps = 5;
    const FVector FieldOrigin(215, 0, 170);
    const FVector2D DisplayHalfSize(235, 104);

    struct FAtlasReference
    {
        double DistanceKm;
        const TCHAR* Name;
        const TCHAR* Distance;
        const TCHAR* Meaning;
    };

    constexpr double AstronomicalUnitKm = 149597870.7;
    constexpr double LightYearKm = 9.46073047258e12;
    constexpr FAtlasReference Atlas[] = {
        {384400.0, TEXT("Moon"), TEXT("384,400 km"), TEXT("Mean Earth to Moon separation")},
        {AstronomicalUnitKm, TEXT("Earth orbit"), TEXT("1 AU"), TEXT("One astronomical unit, about 150 million km")},
        {30.05 * AstronomicalUnitKm, TEXT("Neptune"), TEXT("30 AU"), TEXT("Mean orbit distance from the Sun")},
        {4.24 * LightYearKm, TEXT("Proxima"), TEXT("4.24 light-years"), TEXT("Distance to the nearest star beyond the Sun")},
        {100000.0 * LightYearKm, TEXT("Milky Way"), TEXT("100,000 light-years"), TEXT("Approximate diameter of the stellar disk")},
        {2.5e6 * LightYearKm, TEXT("Andromeda"), TEXT("2.5 million light-years"), TEXT("Distance to our nearest large galaxy")},
        {46.0e9 * LightYearKm, TEXT("Horizon"), TEXT("About 46 billion light-years"),
            TEXT("Present particle-horizon radius in standard cosmology")},
    };

    double AtlasY(double DistanceKm)
    {
        const double Min = FMath::LogX(10.0, Atlas[0].DistanceKm);
        const double Max = FMath::LogX(10.0, Atlas[UE_ARRAY_COUNT(Atlas) - 1].DistanceKm);
        return FMath::Lerp(-207.0, 207.0, (FMath::LogX(10.0, DistanceKm) - Min) / (Max - Min));
    }

    FLinearColor Color(const TCHAR* Hex)
    {
        return FLinearColor::FromSRGBColor(FColor::FromHex(Hex));
    }

    UTextureRenderTarget2D* CreateFieldTarget(UObject& Owner, int32 Width, int32 Height)
    {
        UTextureRenderTarget2D* Target = NewObject<UTextureRenderTarget2D>(&Owner);
        Target->bNeedsTwoCopies = false;
        Target->bCanCreateUAV = true;
        Target->Filter = TF_Nearest;
        Target->ClearColor = FLinearColor::Transparent;
        Target->InitCustomFormat(Width, Height, PF_A32B32G32R32F, true);
        Target->UpdateResourceImmediate(true);
        return Target;
    }
}

ARiverlightQtcFieldMode::ARiverlightQtcFieldMode()
{
    DefaultPawnClass = ARiverlightSurveyor::StaticClass();
    PlayerControllerClass = ARiverlightPlayerController::StaticClass();
    HUDClass = ARiverlightQtcFieldHud::StaticClass();
    PrimaryActorTick.bCanEverTick = true;

    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("StudioRoot"));
    Particles = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("FieldParticles"));
    Particles->SetupAttachment(RootComponent);
    Particles->SetRelativeLocation(FieldOrigin);
    Particles->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Particles->SetCastShadow(false);
    Particles->SetBoundsScale(1.8f);

    HydrogenSamples = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("HydrogenSamples"));
    HydrogenSamples->SetupAttachment(RootComponent);
    HydrogenSamples->SetRelativeLocation(FieldOrigin);
    HydrogenSamples->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    HydrogenSamples->SetCastShadow(false);
    HydrogenSamples->SetVisibility(false);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereAsset(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> StudioAsset(
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    Cube = CubeAsset.Object;
    Sphere = SphereAsset.Object;
    StudioMaterial = StudioAsset.Object;
}

void ARiverlightQtcFieldMode::StartPlay()
{
    bVerify = FParse::Param(FCommandLine::Get(), TEXT("RiverlightQtcVerify"));
    SetActorHiddenInGame(false);
    BuildStudio();
    ParticleMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Riverlight/QTC/M_FieldParticles.M_FieldParticles"));
    HydrogenMaterial = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Riverlight/QTC/M_HydrogenSplats.M_HydrogenSplats"), nullptr, LOAD_NoWarn);
    if (ParticleMaterial)
    {
        BuildParticles();
        ResetField();
        if (bVerify)
        {
            VerifyFixture();
        }
    }
    else
    {
        UE_LOG(LogRiverlightQtc, Error, TEXT("QTC-01 particle material missing"));
    }

    Super::StartPlay();

    if (APlayerController* Player = GetWorld()->GetFirstPlayerController())
    {
        EnableInput(Player);
        InputComponent->BindKey(EKeys::E, IE_Pressed, this, &ThisClass::ToggleInteraction);
        InputComponent->BindKey(EKeys::R, IE_Pressed, this, &ThisClass::ResetField);
        InputComponent->BindKey(EKeys::BackSpace, IE_Pressed, this, &ThisClass::ReturnToRuin);
        InputComponent->BindKey(EKeys::F9, IE_Pressed, this, &ThisClass::CaptureStill);
        InputComponent->BindKey(EKeys::F7, IE_Pressed, this, &ThisClass::CycleModel);
        InputComponent->BindKey(EKeys::F8, IE_Pressed, this, &ThisClass::ToggleAtlas);
    }
}

void ARiverlightQtcFieldMode::EndPlay(const EEndPlayReason::Type Reason)
{
    if (Offsets)
    {
        FRiverlightFieldGpu::EnqueueRelease(Offsets);
    }
    if (FixtureOffsets)
    {
        FRiverlightFieldGpu::EnqueueRelease(FixtureOffsets);
    }
    Super::EndPlay(Reason);
}

UStaticMeshComponent* ARiverlightQtcFieldMode::AddStudioMesh(UStaticMesh* Mesh, FName Name,
    const FVector& Location, const FVector& Size, const FLinearColor& Tint, bool bBlocking)
{
    UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(this, Name);
    AddInstanceComponent(Component);
    Component->SetupAttachment(RootComponent);
    Component->SetStaticMesh(Mesh);
    Component->SetRelativeLocation(Location);
    Component->SetRelativeScale3D(Size / 100.0);
    Component->SetCollisionProfileName(bBlocking ? TEXT("BlockAll") : TEXT("NoCollision"));
    Component->SetGenerateOverlapEvents(false);
    if (StudioMaterial)
    {
        UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(StudioMaterial, Component);
        Material->SetVectorParameterValue(TEXT("Color"), Tint);
        Component->SetMaterial(0, Material);
    }
    Component->RegisterComponent();
    return Component;
}

void ARiverlightQtcFieldMode::BuildStudio()
{
    TArray<AActor*> Galleries;
    UGameplayStatics::GetAllActorsWithTag(GetWorld(), TEXT("RiverlightFieldGalleryArt"), Galleries);
    const bool bAuthoredGallery = !Galleries.IsEmpty();
    AddStudioMesh(Cube, TEXT("StudioFloor"), FVector(-130, 0, -18), FVector(1540, 1180, 36), Color(TEXT("263942")), true);
    AddStudioMesh(Cube, TEXT("Backdrop"), FVector(412, 0, 225), FVector(28, 1150, 450), Color(TEXT("172836")), true);
    AddStudioMesh(Cube, TEXT("Ceiling"), FVector(-15, 0, 452), FVector(1120, 1150, 16), Color(TEXT("2D4351")), true);
    AddStudioMesh(Cube, TEXT("WallNorth"), FVector(-15, -566, 225), FVector(1120, 22, 450), Color(TEXT("344F5B")), true);
    AddStudioMesh(Cube, TEXT("WallSouth"), FVector(-15, 566, 225), FVector(1120, 22, 450), Color(TEXT("344F5B")), true);
    AddStudioMesh(Cube, TEXT("FieldBackplate"), FVector(365, 0, 172), FVector(18, 574, 250), Color(TEXT("101D2A")));
    AddStudioMesh(Cube, TEXT("FieldPlinth"), FVector(237, 0, 24), FVector(237, 576, 48), Color(TEXT("263749")), true);
    AddStudioMesh(Cube, TEXT("FieldRail"), FVector(152, 0, 54), FVector(19, 560, 9), Color(TEXT("926A47")));
    AddStudioMesh(Cube, TEXT("ApproachMark"), FVector(-110, 0, 1), FVector(8, 352, 2), Color(TEXT("D2A96B")));
    AddStudioMesh(Cube, TEXT("FieldHeader"), FVector(349, 0, 307), FVector(26, 583, 14), Color(TEXT("507487")));
    for (int32 Side : {-1, 1})
    {
        AddStudioMesh(Cube, FName(FString::Printf(TEXT("FramePost%d"), Side)), FVector(340, Side * 290, 171),
            FVector(44, 24, 262), Color(TEXT("3D5767")));
        AddStudioMesh(Cube, FName(FString::Printf(TEXT("ApproachEdge%d"), Side)), FVector(-285, Side * 179, 1),
            FVector(341, 4, 2), Color(TEXT("54788A")));
    }

    if (bAuthoredGallery)
    {
        TInlineComponentArray<UStaticMeshComponent*> ProxyMeshes(this);
        for (UStaticMeshComponent* Mesh : ProxyMeshes)
        {
            Mesh->SetVisibility(false);
        }
    }

    Pointer = AddStudioMesh(Sphere, TEXT("SweepPointer"), FieldOrigin, FVector(12), Color(TEXT("FFBB70")));
    Pointer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Pointer->SetVisibility(false);

    if (bAuthoredGallery)
    {
        return;
    }

    if (ADirectionalLight* Key = GetWorld()->SpawnActor<ADirectionalLight>(
        FVector(0, 0, 380), FRotator(-29, -10, 0)))
    {
        UDirectionalLightComponent* Light = CastChecked<UDirectionalLightComponent>(Key->GetLightComponent());
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetIntensity(4.0f);
        Light->SetCastShadows(false);
    }
}

void ARiverlightQtcFieldMode::BuildParticles()
{
    Offsets = CreateFieldTarget(*this, TargetWidth, TargetHeight);

    TArray<FVector> Vertices;
    TArray<int32> Triangles;
    TArray<FVector2D> SpriteUVs, FieldUVs;
    RestPositions.Reserve(ParticleCount);
    Vertices.Reserve(ParticleCount * 4);
    Triangles.Reserve(ParticleCount * 6);
    SpriteUVs.Reserve(ParticleCount * 4);
    FieldUVs.Reserve(ParticleCount * 4);

    const FVector2D Corners[] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    FRandomStream Seed(12022026);
    for (int32 Index = 0; Index < ParticleCount; ++Index)
    {
        const float Across = Seed.FRandRange(-1.0f, 1.0f);
        const float Profile = 0.80f + 0.18f * FMath::Cos(Across * UE_PI * 0.75f);
        const FVector Rest(Seed.FRandRange(-39.0f, 43.0f),
            Across * DisplayHalfSize.X, Seed.FRandRange(-1.0f, 1.0f) * DisplayHalfSize.Y * Profile);
        RestPositions.Emplace(Rest);
        const FVector2D DataUV((Index % TargetWidth + 0.5) / TargetWidth, (Index / TargetWidth + 0.5) / TargetHeight);
        const double Size = Seed.FRandRange(1.2f, 2.9f);
        const int32 Base = Vertices.Num();
        for (const FVector2D& Corner : Corners)
        {
            Vertices.Add(Rest + FVector(0, (Corner.X - 0.5) * Size, (Corner.Y - 0.5) * Size));
            SpriteUVs.Add(Corner);
            FieldUVs.Add(DataUV);
        }
        Triangles.Append({Base, Base + 2, Base + 1, Base, Base + 3, Base + 2});
    }

    Particles->CreateMeshSection_LinearColor(0, Vertices, Triangles, {}, SpriteUVs, FieldUVs, {}, {}, {}, {}, false);
    UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(ParticleMaterial, Particles);
    Material->SetTextureParameterValue(TEXT("FieldOffsets"), Offsets);
    Particles->SetMaterial(0, Material);
}

void ARiverlightQtcFieldMode::VerifyFixture()
{
    const TArray<FVector3f> Seeds = {{15, 0, 0}, {115, 0, 0}, {0, 0, 0}, {30, 75, 0}};
    FRiverlightFieldGpuStep Step;
    Step.SweepStartCm = FVector3f(0, -60, 0);
    Step.SweepEndCm = FVector3f(0, 60, 0);
    Step.DeltaSeconds = 0.01f;
    Step.RadiusCm = 70.0f;
    Step.AccelerationCmPerSecondSquared = 2400.0f;
    Step.MaxOffsetCm = 0.0f;
    FixtureOffsets = CreateFieldTarget(*this, Seeds.Num(), 1);
    FRiverlightFieldGpu::EnqueueReset(FixtureOffsets, Seeds);
    FRiverlightFieldGpu::EnqueueStep(FixtureOffsets, Step);
    FRiverlightFieldGpu::EnqueueReadback(FixtureOffsets, [Seeds, Step](const TArray<FVector4f>& Actual)
    {
        float MaxError = 0.0f;
        bool bFinite = Actual.Num() == Seeds.Num();
        for (int32 Index = 0; Index < FMath::Min(Actual.Num(), Seeds.Num()); ++Index)
        {
            const FVector3f Position = Seeds[Index];
            const float NearestY = FMath::Clamp(Position.Y, -60.0f, 60.0f);
            const FVector3f AwayFromSweep = Position - FVector3f(0, NearestY, 0);
            const float Distance = AwayFromSweep.Size();
            const float Weight = FMath::Max(0.0f, 1.0f - Distance / Step.RadiusCm);
            const FVector3f Velocity = AwayFromSweep.GetSafeNormal()
                * (Step.AccelerationCmPerSecondSquared * Step.DeltaSeconds * FMath::Square(Weight));
            const FVector4f Expected(Velocity * Step.DeltaSeconds, Velocity.Size());
            for (int32 Component = 0; Component < 4; ++Component)
            {
                const float Measured = Actual[Index][Component];
                bFinite = bFinite && FMath::IsFinite(Measured);
                MaxError = FMath::Max(MaxError, FMath::Abs(Expected[Component] - Measured));
            }
        }
        constexpr float Tolerance = 0.00002f;
        UE_LOG(LogRiverlightQtc, Display, TEXT("QTC-01 fixture samples=%d max_abs_error=%.8f tolerance=%.8f passed=%d"),
            Actual.Num(), MaxError, Tolerance, bFinite && MaxError <= Tolerance);
    });
}

void ARiverlightQtcFieldMode::BuildHydrogenSamples()
{
    const bool bOneS = Model == ERiverlightFieldModel::Hydrogen1s;
    const int32 RadialShape = bOneS ? 3 : 5;
    const float RadialRate = bOneS ? 2.0f : 1.0f;
    constexpr double CmPerBohr = 13.0;
    constexpr double DotWidthCm = 1.0;
    const FVector2D Corners[] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};

    TArray<FVector> Vertices;
    TArray<int32> Triangles;
    TArray<FVector2D> UVs;
    TArray<FLinearColor> Signs;
    Vertices.Reserve(HydrogenSampleCount * 4);
    Triangles.Reserve(HydrogenSampleCount * 6);
    UVs.Reserve(HydrogenSampleCount * 4);
    Signs.Reserve(HydrogenSampleCount * 4);

    FRandomStream Seed(bOneS ? 12821 : 12822);
    double SumRadiusBohr = 0.0;
    double SumAbsoluteCosine = 0.0;
    double MinimumRelativeZ = 1.0;
    int32 PositiveSamples = 0;
    for (int32 Index = 0; Index < HydrogenSampleCount; ++Index)
    {
        // Shell volume gives r^2 exp(-2r) for 1s and r^4 exp(-r) for 2pz in Bohr units.
        // Generate each gamma radius as the sum of independent exponential samples.
        double RadiusBohr = 0.0;
        for (int32 Term = 0; Term < RadialShape; ++Term)
        {
            RadiusBohr -= FMath::Loge(1.0 - Seed.FRand()) / RadialRate;
        }
        // The 2pz angular distribution is proportional to cos(theta)^2.
        const double UniformCosine = 2.0 * Seed.FRand() - 1.0;
        const double Cosine = bOneS ? UniformCosine : std::cbrt(UniformCosine);
        const double Azimuth = 2.0 * UE_DOUBLE_PI * Seed.FRand();
        const double Sine = FMath::Sqrt(FMath::Max(0.0, 1.0 - Cosine * Cosine));
        const FVector Sample = CmPerBohr * RadiusBohr *
            FVector(Sine * FMath::Cos(Azimuth), Sine * FMath::Sin(Azimuth), Cosine);
        const FLinearColor Sign(!bOneS && Cosine < 0.0 ? 1.0f : 0.0f, 0.0f, 0.0f);
        const int32 Base = Vertices.Num();
        for (const FVector2D& Corner : Corners)
        {
            Vertices.Add(Sample + DotWidthCm * FVector(0.0, Corner.X - 0.5, Corner.Y - 0.5));
            UVs.Add(Corner);
            Signs.Add(Sign);
        }
        Triangles.Append({Base, Base + 2, Base + 1, Base, Base + 3, Base + 2});
        SumRadiusBohr += RadiusBohr;
        SumAbsoluteCosine += FMath::Abs(Cosine);
        MinimumRelativeZ = FMath::Min(MinimumRelativeZ, FMath::Abs(Cosine));
        PositiveSamples += Cosine > 0.0;
    }

    HydrogenSamples->CreateMeshSection_LinearColor(0, Vertices, Triangles, {}, UVs, Signs, {}, false);
    HydrogenSamples->SetMaterial(0, HydrogenMaterial);
    if (bVerify)
    {
        const double MeanRadius = SumRadiusBohr / HydrogenSampleCount;
        const double MeanAbsoluteCosine = SumAbsoluteCosine / HydrogenSampleCount;
        const double PositiveShare = static_cast<double>(PositiveSamples) / HydrogenSampleCount;
        const bool bPassed = FMath::Abs(MeanRadius - (bOneS ? 1.5 : 5.0)) < 0.10
            && FMath::Abs(MeanAbsoluteCosine - (bOneS ? 0.5 : 0.75)) < 0.02
            && FMath::Abs(PositiveShare - 0.5) < 0.02
            && (bOneS || MinimumRelativeZ > 0.0);
        UE_LOG(LogRiverlightQtc, Display,
            TEXT("QTC-02 model=%s samples=%d mean_radius_bohr=%.5f mean_abs_cosine=%.5f positive_share=%.5f min_abs_cosine=%.6f passed=%d"),
            bOneS ? TEXT("1s") : TEXT("2pz"), HydrogenSampleCount, MeanRadius, MeanAbsoluteCosine,
            PositiveShare, MinimumRelativeZ, bPassed);
    }
}

void ARiverlightQtcFieldMode::CycleModel()
{
    if (!HydrogenMaterial)
    {
        return;
    }
    switch (Model)
    {
    case ERiverlightFieldModel::Sweep:
        Model = ERiverlightFieldModel::Hydrogen1s;
        bInteracting = false;
        Pointer->SetVisibility(false);
        ResetField();
        break;
    case ERiverlightFieldModel::Hydrogen1s:
        Model = ERiverlightFieldModel::Hydrogen2pz;
        break;
    case ERiverlightFieldModel::Hydrogen2pz:
        Model = ERiverlightFieldModel::Sweep;
        break;
    case ERiverlightFieldModel::DistanceAtlas:
        ToggleAtlas();
        return;
    }
    const bool bShowHydrogen = Model != ERiverlightFieldModel::Sweep;
    if (bShowHydrogen)
    {
        BuildHydrogenSamples();
    }
    Particles->SetVisibility(!bShowHydrogen);
    HydrogenSamples->SetVisibility(bShowHydrogen);
}

void ARiverlightQtcFieldMode::ToggleAtlas()
{
    if (!HydrogenMaterial)
    {
        return;
    }
    const bool bEnter = Model != ERiverlightFieldModel::DistanceAtlas;
    Model = bEnter ? ERiverlightFieldModel::DistanceAtlas : ERiverlightFieldModel::Sweep;
    bInteracting = false;
    Pointer->SetVisibility(false);
    ResetField();
    if (bEnter)
    {
        AtlasIndex = 0;
        BuildAtlas();
    }
    for (UTextRenderComponent* Label : AtlasLabels)
    {
        Label->SetVisibility(bEnter);
    }
    Particles->SetVisibility(!bEnter);
    HydrogenSamples->SetVisibility(bEnter);
}

void ARiverlightQtcFieldMode::BuildAtlas()
{
    constexpr double VerticalOffset = 67.0;
    TArray<FVector> Vertices;
    TArray<int32> Triangles;
    TArray<FVector2D> UVs;
    TArray<FLinearColor> Signs;
    const auto AddRect = [&](double Y0, double Y1, double Z0, double Z1, bool bSelected)
    {
        const int32 Base = Vertices.Num();
        Vertices.Append({FVector(0, Y0, Z0 + VerticalOffset), FVector(0, Y1, Z0 + VerticalOffset),
            FVector(0, Y1, Z1 + VerticalOffset), FVector(0, Y0, Z1 + VerticalOffset)});
        Triangles.Append({Base, Base + 2, Base + 1, Base, Base + 3, Base + 2});
        for (int32 Vertex = 0; Vertex < 4; ++Vertex)
        {
            UVs.Emplace(0.5, 0.5);
            Signs.Emplace(bSelected ? 1.f : 0.f, 0.f, 0.f);
        }
    };

    AddRect(-207.0, 207.0, -12.5, -11.5, false);
    for (int32 Exponent = 6; Exponent <= 23; ++Exponent)
    {
        const double Y = AtlasY(FMath::Pow(10.0, Exponent));
        if (Y < 207.0)
        {
            AddRect(Y - 0.35, Y + 0.35, -15.8, -8.2, false);
        }
    }
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Atlas); ++Index)
    {
        const double Y = AtlasY(Atlas[Index].DistanceKm);
        const bool bAbove = Index % 2 == 0;
        const bool bSelected = Index == AtlasIndex;
        const double TipZ = bAbove ? 13.0 : -39.0;
        AddRect(Y - 0.6, Y + 0.6, FMath::Min(-12.0, TipZ), FMath::Max(-12.0, TipZ), bSelected);
        AddRect(Y - 2.3, Y + 2.3, -14.3, -9.7, bSelected);
        if (!AtlasLabels.IsValidIndex(Index))
        {
            UTextRenderComponent* Label = NewObject<UTextRenderComponent>(this);
            AddInstanceComponent(Label);
            Label->SetupAttachment(RootComponent);
            Label->SetRelativeLocation(FieldOrigin + FVector(-1.0, Y, VerticalOffset + TipZ + (bAbove ? 12.0 : -5.0)));
            Label->SetRelativeRotation(FRotator(0.0, 180.0, 0.0));
            Label->SetVerticalAlignment(EVRTA_TextCenter);
            Label->SetHorizontalAlignment(EHTA_Center);
            Label->SetWorldSize(9.0);
            Label->SetText(FText::FromString(Atlas[Index].Name));
            Label->RegisterComponent();
            AtlasLabels.Add(Label);
        }
        AtlasLabels[Index]->SetTextRenderColor(bSelected ? FColor(255, 193, 110) : FColor(176, 222, 239));
    }
    HydrogenSamples->CreateMeshSection_LinearColor(0, Vertices, Triangles, {}, UVs, Signs, {}, false);
    HydrogenSamples->SetMaterial(0, HydrogenMaterial);
    if (bVerify)
    {
        UE_LOG(LogRiverlightQtc, Display,
            TEXT("Riverlight atlas selected=%d name=%s distance_km=%.6e log_decades=%.6f display_y_cm=%.3f"),
            AtlasIndex, Atlas[AtlasIndex].Name, Atlas[AtlasIndex].DistanceKm,
            FMath::LogX(10.0, Atlas[AtlasIndex].DistanceKm), AtlasY(Atlas[AtlasIndex].DistanceKm));
    }
}

void ARiverlightQtcFieldMode::ReadField(const TCHAR* Event)
{
    if (!bVerify)
    {
        return;
    }
    FRiverlightFieldGpu::EnqueueReadback(Offsets, [Name = FString(Event)](const TArray<FVector4f>& Actual)
    {
        int32 Moved = 0;
        float PeakCm = 0.0f;
        for (const FVector4f& Value : Actual)
        {
            const float OffsetCm = FVector3f(Value.X, Value.Y, Value.Z).Size();
            Moved += OffsetCm > 0.01f ? 1 : 0;
            PeakCm = FMath::Max(PeakCm, OffsetCm);
        }
        UE_LOG(LogRiverlightQtc, Display, TEXT("QTC-01 readback=%s samples=%d moved=%d quiet=%d max_cm=%.4f"),
            *Name, Actual.Num(), Moved, Actual.Num() - Moved, PeakCm);
    });
}

void ARiverlightQtcFieldMode::ResetField()
{
    if (!Offsets)
    {
        return;
    }
    FRiverlightFieldGpu::EnqueueReset(Offsets, RestPositions);
    ReadField(TEXT("reset"));
    bSweeping = false;
    bHasPreviousPoint = false;
    AccumulatedTime = 0.0f;
    ++ResetCount;
    UE_LOG(LogRiverlightQtc, Display, TEXT("QTC-01 reset=%d particles=%d seed=12022026 fixed_hz=90"),
        ResetCount, RestPositions.Num());
}

void ARiverlightQtcFieldMode::ToggleInteraction()
{
    if (Model == ERiverlightFieldModel::DistanceAtlas)
    {
        AtlasIndex = (AtlasIndex + 1) % UE_ARRAY_COUNT(Atlas);
        BuildAtlas();
        return;
    }
    if (Model != ERiverlightFieldModel::Sweep)
    {
        return;
    }
    bInteracting = !bInteracting && Offsets != nullptr;
    bHasPreviousPoint = false;
    UE_LOG(LogRiverlightQtc, Display, TEXT("QTC-01 interaction=%s"), bInteracting ? TEXT("start") : TEXT("end"));
}

void ARiverlightQtcFieldMode::ReturnToRuin()
{
    UE_LOG(LogRiverlightQtc, Display, TEXT("QTC-01 return_to=SunlitRuin resets=%d sweeps=%d"), ResetCount, SweepCount);
    UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/Maps/SunlitRuin")));
}

void ARiverlightQtcFieldMode::CaptureStill()
{
    FScreenshotRequest::RequestScreenshot(
        FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Screenshots/QtcField.png")), true, true);
}

bool ARiverlightQtcFieldMode::GetSweepPoint(const APlayerController& Player, FVector3f& Point) const
{
    FVector Eye;
    FRotator Rotation;
    Player.GetPlayerViewPoint(Eye, Rotation);
    const FVector Ray = Rotation.Vector();
    if (Ray.X <= 0.08)
    {
        return false;
    }
    const double Distance = (FieldOrigin.X - Eye.X) / Ray.X;
    const FVector Local = Eye + Ray * Distance - FieldOrigin;
    if (Distance < 0 || Distance > 1250 || FMath::Abs(Local.Y) > DisplayHalfSize.X + 24
        || FMath::Abs(Local.Z) > DisplayHalfSize.Y + 24)
    {
        return false;
    }
    Point = FVector3f(0.0f, Local.Y, Local.Z);
    return true;
}

void ARiverlightQtcFieldMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const APlayerController* Player = GetWorld()->GetFirstPlayerController();
    if (Model != ERiverlightFieldModel::Sweep || !Offsets || !Player)
    {
        return;
    }

    FVector3f Point = FVector3f::ZeroVector;
    const bool bOnField = bInteracting && GetSweepPoint(*Player, Point);
    const bool bSweepNow = bOnField && Player->IsInputKeyDown(EKeys::LeftMouseButton);
    Pointer->SetVisibility(bOnField);
    if (bOnField)
    {
        Pointer->SetRelativeLocation(FieldOrigin + FVector(-48, Point.Y, Point.Z));
    }
    if (bSweepNow != bSweeping)
    {
        bSweeping = bSweepNow;
        if (bSweeping)
        {
            ++SweepCount;
        }
        else
        {
            ReadField(TEXT("after_sweep"));
        }
        UE_LOG(LogRiverlightQtc, Display, TEXT("QTC-01 sweep=%s count=%d offset_y=%.2f offset_z=%.2f"),
            bSweeping ? TEXT("held") : TEXT("released"), SweepCount, Point.Y, Point.Z);
    }

    AccumulatedTime = FMath::Min(AccumulatedTime + DeltaSeconds, FixedStep * MaximumSubsteps);
    const int32 StepCount = FMath::FloorToInt(AccumulatedTime / FixedStep);
    const FVector3f SegmentStart = bHasPreviousPoint ? PreviousPoint : Point;
    for (int32 Index = 0; Index < StepCount; ++Index)
    {
        FRiverlightFieldGpuStep Step;
        Step.DeltaSeconds = FixedStep;
        Step.SweepStartCm = FMath::Lerp(SegmentStart, Point, float(Index) / StepCount);
        Step.SweepEndCm = FMath::Lerp(SegmentStart, Point, float(Index + 1) / StepCount);
        Step.RadiusCm = 78.0f;
        Step.AccelerationCmPerSecondSquared = bSweeping ? 3400.0f : 0.0f;
        Step.VelocityRetention = 0.95f;
        Step.MaxOffsetCm = 95.0f;
        FRiverlightFieldGpu::EnqueueStep(Offsets, Step);
    }
    if (StepCount > 0)
    {
        AccumulatedTime -= StepCount * FixedStep;
        PreviousPoint = Point;
        bHasPreviousPoint = bSweeping;
    }
    else if (!bSweeping)
    {
        bHasPreviousPoint = false;
    }
}

void ARiverlightQtcFieldHud::DrawHUD()
{
    Super::DrawHUD();
    const ARiverlightQtcFieldMode* Studio = GetWorld()->GetAuthGameMode<ARiverlightQtcFieldMode>();
    if (!Canvas || !Studio)
    {
        return;
    }
    const auto Model = Studio->GetModel();
    const bool bAtlas = Model == ERiverlightFieldModel::DistanceAtlas;
    const bool bHydrogen = Model == ERiverlightFieldModel::Hydrogen1s || Model == ERiverlightFieldModel::Hydrogen2pz;
    const bool bCanSwitch = Studio->HasHydrogenModels();
    DrawRect(FLinearColor(0.015f, 0.034f, 0.063f, 0.9f), 28, 28, 533, bCanSwitch ? 132 : 106);
    DrawText(bAtlas ? TEXT("Cosmic Distance Atlas") : TEXT("Field Studio"), Color(TEXT("DAF1FA")), 47, 41, nullptr, 1.65f);
    if (bAtlas)
    {
        const FAtlasReference& Reference = Atlas[Studio->GetAtlasIndex()];
        DrawText(FString::Printf(TEXT("%s  |  %s"), Reference.Name, Reference.Distance),
            Color(TEXT("A5C5D8")), 48, 73);
        DrawText(Reference.Meaning, Color(TEXT("A5C5D8")), 48, 101);
        DrawText(TEXT("Log scale  |  E next reference  |  F8 return to field"), Color(TEXT("F2C585")), 48, 128);
        return;
    }
    if (bHydrogen)
    {
        const bool bOneS = Studio->GetModel() == ERiverlightFieldModel::Hydrogen1s;
        DrawText(bOneS ? TEXT("Hydrogen 1s  |  Spherical probability density")
            : TEXT("Hydrogen 2pz  |  Zero probability density on the middle plane"),
            Color(TEXT("A5C5D8")), 48, 73);
        DrawText(bOneS ? TEXT("12,000 samples of possible positions  |  13 cm per Bohr radius")
            : TEXT("Cyan and amber show opposite wavefunction signs"),
            Color(TEXT("A5C5D8")), 48, 101);
        DrawText(bOneS ? TEXT("F7 compare 2pz  |  Backspace return to Sunlit Ruin")
            : TEXT("F7 return to sweep model  |  Backspace return to Sunlit Ruin"),
            Color(TEXT("F2C585")), 48, 128);
        return;
    }
    const FString Mode = Studio->IsFieldReady()
        ? FString::Printf(TEXT("20,000 particles  |  Swept displacement model  |  Reset %d"), Studio->GetResetCount())
        : FString(TEXT("Field material unavailable"));
    DrawText(Mode, Color(TEXT("A5C5D8")), 48, 73);
    DrawText(Studio->IsInteracting() ? TEXT("Hold LMB to sweep  |  R reset  |  E disengage  |  Backspace return")
        : TEXT("WASD to approach  |  E engage  |  Backspace return to Sunlit Ruin"), Color(TEXT("F2C585")), 48, 101);
    if (bCanSwitch)
    {
        DrawText(TEXT("F7 hydrogen models  |  F8 cosmic distance atlas"), Color(TEXT("F2C585")), 48, 128);
    }

    if (Studio->IsInteracting())
    {
        const float X = 0.5f * Canvas->ClipX;
        const float Y = 0.5f * Canvas->ClipY;
        const FLinearColor Sight = Studio->IsSweeping() ? Color(TEXT("FFD396")) : Color(TEXT("C6EAFB"));
        DrawLine(X - 8, Y, X - 3, Y, Sight, 1.5f);
        DrawLine(X + 3, Y, X + 8, Y, Sight, 1.5f);
        DrawLine(X, Y - 8, X, Y - 3, Sight, 1.5f);
        DrawLine(X, Y + 3, X, Y + 8, Sight, 1.5f);
    }
}
