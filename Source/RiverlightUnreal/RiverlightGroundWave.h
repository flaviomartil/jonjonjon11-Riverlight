#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightGroundWave.generated.h"

class ACharacter;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;

void SpawnRiverlightGroundWave(ACharacter& Source, const FVector& Impact, double ImpactMps);

UCLASS(NotBlueprintable, Transient)
class ARiverlightGroundWave : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightGroundWave();
    virtual void Tick(float DeltaSeconds) override;
    void Initialize(ACharacter& Source, double ImpactMps);

private:
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Surface;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Paint;

    TArray<FVector> Vertices;
    TArray<FVector> Normals;
    FVector Up = FVector::UpVector;
    FVector Side = FVector::ForwardVector;
    FVector Across = FVector::RightVector;
    double WalkableDot = 0.7;
    double ImpactMetersPerSecond = 0.0;
    double SpeedCmPerSecond = 0.0;
    double WidthCm = 0.0;
    double PeakAmplitudeCm = 0.0;
    double PaintRadiance = 1.0;
    double Age = 0.0;
    double NextSurfaceSample = 0.0;
    double NextLogSample = 0.0;
    double RadiusCm = 0.0;
    double AmplitudeCm = 0.0;
    int32 ValidSegments = 0;
    uint32 SourcePawnId = 0;

    void SampleFloor();
    void LogWave(const TCHAR* Event) const;
};
