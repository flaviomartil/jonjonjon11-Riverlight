#include "RiverlightGroundWave.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RotationMatrix.h"
#include "ProceduralMeshComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightGroundWave, Log, All);

namespace
{
constexpr int32 SegmentCount = 40;
constexpr int32 ProfilePointCount = 3;
constexpr int32 VerticesPerSegment = 2 * ProfilePointCount;
constexpr double StartingRadiusCm = 82.0;
constexpr double LifetimeSeconds = 1.25;
constexpr double SurfaceSampleSeconds = 1.0 / 24.0;
constexpr double LogSampleSeconds = 0.15;
constexpr double SearchAboveCm = 150.0;
constexpr double SearchBelowCm = 460.0;
constexpr double ClearFloorCm = 2.2;
const FName ColorParameter(TEXT("Color"));
}

ARiverlightGroundWave::ARiverlightGroundWave()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    Surface = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("GroundWaveSurface"));
    SetRootComponent(Surface);
    Surface->SetCollisionProfileName(TEXT("NoCollision"));
    Surface->SetGenerateOverlapEvents(false);
    Surface->SetCanEverAffectNavigation(false);
    Surface->SetCastShadow(false);
}

void ARiverlightGroundWave::Initialize(ACharacter& Source, double ImpactMps)
{
    SourcePawnId = Source.GetUniqueID();
    ImpactMetersPerSecond = ImpactMps;
    const double Strength = FMath::GetMappedRangeValueClamped(FVector2D(4.0, 12.0), FVector2D(0.0, 1.0), ImpactMps);
    SpeedCmPerSecond = FMath::Lerp(730.0, 1440.0, Strength);
    WidthCm = FMath::Lerp(100.0, 170.0, Strength);
    PeakAmplitudeCm = FMath::Lerp(14.0, 38.0, Strength);

    if (const UCharacterMovementComponent* Movement = Source.GetCharacterMovement())
    {
        Up = -Movement->GetGravityDirection();
        WalkableDot = Movement->GetWalkableFloorZ();
    }
    const FMatrix TangentFrame = FRotationMatrix::MakeFromZ(Up);
    Side = TangentFrame.GetUnitAxis(EAxis::X);
    Across = TangentFrame.GetUnitAxis(EAxis::Y);

    UMaterialInterface* Material = GEngine ? GEngine->EmissiveMeshMaterial.Get() : nullptr;
    if (Material)
    {
        PaintRadiance = 620.0;
    }
    else
    {
        Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    }
    if (Material)
    {
        Paint = UMaterialInstanceDynamic::Create(Material, this);
        Surface->SetMaterial(0, Paint);
    }

    Vertices.SetNumZeroed(SegmentCount * VerticesPerSegment);
    Normals.Init(Up, Vertices.Num());
    TArray<int32> Triangles;
    Triangles.Reserve(SegmentCount * (ProfilePointCount - 1) * 6);
    for (int32 Segment = 0; Segment < SegmentCount; ++Segment)
    {
        for (int32 Band = 0; Band < ProfilePointCount - 1; ++Band)
        {
            const int32 A = Segment * VerticesPerSegment + Band;
            const int32 B = A + ProfilePointCount;
            Triangles.Append({A, B, B + 1, A, B + 1, A + 1});
        }
    }

    SampleFloor();
    Surface->CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, {}, {}, {}, false);
    NextSurfaceSample = SurfaceSampleSeconds;
    NextLogSample = LogSampleSeconds;
    SetActorTickEnabled(true);
    LogWave(TEXT("start"));
}

void ARiverlightGroundWave::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    Age = FMath::Min(Age + DeltaSeconds, LifetimeSeconds);
    if (Age >= LifetimeSeconds)
    {
        RadiusCm = StartingRadiusCm + SpeedCmPerSecond * Age;
        AmplitudeCm = 0.0;
        ValidSegments = 0;
        LogWave(TEXT("end"));
        Destroy();
        return;
    }

    if (Age >= NextSurfaceSample)
    {
        SampleFloor();
        Surface->UpdateMeshSection_LinearColor(0, Vertices, Normals, {}, {}, {});
        NextSurfaceSample = (FMath::FloorToDouble(Age / SurfaceSampleSeconds) + 1.0) * SurfaceSampleSeconds;
        if (Age >= NextLogSample)
        {
            LogWave(TEXT("sample"));
            NextLogSample = Age + LogSampleSeconds;
        }
    }
}

void ARiverlightGroundWave::SampleFloor()
{
    RadiusCm = StartingRadiusCm + SpeedCmPerSecond * Age;
    const double Fade = 1.0 - FMath::SmoothStep(0.22, LifetimeSeconds, Age);
    const double Rise = FMath::Lerp(0.30, 1.0, FMath::SmoothStep(0.0, 0.11, Age));
    AmplitudeCm = PeakAmplitudeCm * Rise * Fade;
    if (Paint)
    {
        Paint->SetVectorParameterValue(ColorParameter,
            FLinearColor(0.24f, 0.70f, 1.0f) * static_cast<float>(PaintRadiance * Rise * Fade * Fade));
    }

    const double Radii[] = {RadiusCm - WidthCm * 0.47, RadiusCm, RadiusCm + WidthCm * 0.53};
    const double Lifts[] = {ClearFloorCm, ClearFloorCm + AmplitudeCm, ClearFloorCm};
    const FVector Origin = GetActorLocation();
    const FCollisionObjectQueryParams Terrain(ECC_WorldStatic);
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(RiverlightGroundWave), false, GetOwner());
    FVector SampledPoints[SegmentCount][ProfilePointCount];
    FVector SampledNormals[SegmentCount][ProfilePointCount];
    bool Supported[SegmentCount] = {};
    for (int32 Segment = 0; Segment < SegmentCount; ++Segment)
    {
        const double Angle = Segment * UE_DOUBLE_TWO_PI / SegmentCount;
        const FVector Radial = Side * FMath::Cos(Angle) + Across * FMath::Sin(Angle);
        Supported[Segment] = true;
        for (int32 Point = 0; Point < ProfilePointCount; ++Point)
        {
            const FVector Probe = Origin + Radial * Radii[Point];
            FHitResult Hit;
            if (!GetWorld()->LineTraceSingleByObjectType(Hit, Probe + Up * SearchAboveCm, Probe - Up * SearchBelowCm,
                Terrain, Query) || FVector::DotProduct(Hit.ImpactNormal, Up) < WalkableDot)
            {
                Supported[Segment] = false;
                break;
            }
            SampledPoints[Segment][Point] = Hit.ImpactPoint - Origin + Up * Lifts[Point];
            SampledNormals[Segment][Point] = Hit.ImpactNormal;
        }
    }

    // Omit each wedge that crosses a missing or unwalkable floor sample.
    ValidSegments = 0;
    for (int32 Segment = 0; Segment < SegmentCount; ++Segment)
    {
        const int32 Next = (Segment + 1) % SegmentCount;
        const bool bSupported = Supported[Segment] && Supported[Next];
        ValidSegments += bSupported;
        for (int32 Point = 0; Point < ProfilePointCount; ++Point)
        {
            const int32 Index = Segment * VerticesPerSegment + Point;
            Vertices[Index] = bSupported ? SampledPoints[Segment][Point] : FVector::ZeroVector;
            Vertices[Index + ProfilePointCount] = bSupported ? SampledPoints[Next][Point] : FVector::ZeroVector;
            Normals[Index] = bSupported ? SampledNormals[Segment][Point] : Up;
            Normals[Index + ProfilePointCount] = bSupported ? SampledNormals[Next][Point] : Up;
        }
    }
}

void ARiverlightGroundWave::LogWave(const TCHAR* Event) const
{
    const FVector Contact = GetActorLocation();
    UE_LOG(LogRiverlightGroundWave, Display, TEXT("[RiverlightGroundWave] event=%s pawn_id=%u impact_mps=%.3f age_s=%.3f radius_m=%.3f amplitude_cm=%.3f speed_mps=%.3f valid_segments=%d contact_x_cm=%.3f contact_y_cm=%.3f contact_z_cm=%.3f"),
        Event, SourcePawnId, ImpactMetersPerSecond, Age, RadiusCm / 100.0, AmplitudeCm, SpeedCmPerSecond / 100.0, ValidSegments,
        Contact.X, Contact.Y, Contact.Z);
}

void SpawnRiverlightGroundWave(ACharacter& Source, const FVector& Impact, double ImpactMps)
{
    UWorld* World = Source.GetWorld();
    if (!World || World->GetNetMode() == NM_DedicatedServer || Impact.ContainsNaN() || !FMath::IsFinite(ImpactMps)
        || ImpactMps <= 0.0)
    {
        return;
    }

    FActorSpawnParameters SpawnParams;
    SpawnParams.Owner = &Source;
    SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    if (ARiverlightGroundWave* Wave = World->SpawnActor<ARiverlightGroundWave>(Impact, FRotator::ZeroRotator, SpawnParams))
    {
        Wave->Initialize(Source, ImpactMps);
    }
}
