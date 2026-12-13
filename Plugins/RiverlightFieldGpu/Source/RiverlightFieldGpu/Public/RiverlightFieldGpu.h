#pragma once

#include "CoreMinimal.h"

class UTextureRenderTarget2D;

struct FRiverlightFieldGpuStep
{
    FVector3f SweepStartCm = FVector3f::ZeroVector;
    FVector3f SweepEndCm = FVector3f::ZeroVector;
    float DeltaSeconds = 1.0f / 60.0f;
    float RadiusCm = 70.0f;
    float AccelerationCmPerSecondSquared = 0.0f;
    float VelocityRetention = 1.0f;
    float MaxOffsetCm = 250.0f;
};

class RIVERLIGHTFIELDGPU_API FRiverlightFieldGpu
{
public:
    // Game-thread API. Keep the target alive without resizing until release. Use a single-copy
    // RGBA32f target with UAV enabled before initialization and one pixel per particle.
    static void EnqueueReset(UTextureRenderTarget2D* Output, TArray<FVector3f> SpawnPositions);
    static void EnqueueStep(UTextureRenderTarget2D* Output, const FRiverlightFieldGpuStep& Step);
    static void EnqueueRelease(UTextureRenderTarget2D* Output);

    // Returns row-major texture data for the seeded particles on the game thread. XYZ is the
    // offset from seed in cm and W is speed in cm/s. Empty data indicates a failed readback.
    static void EnqueueReadback(UTextureRenderTarget2D* Output, TFunction<void(TArray<FVector4f>)> Completion);
};
