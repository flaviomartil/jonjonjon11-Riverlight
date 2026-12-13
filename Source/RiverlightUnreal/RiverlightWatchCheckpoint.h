#pragma once

#include "CoreMinimal.h"

enum class ERiverlightWatchPhase : uint8;

struct FRiverlightWatchCheckpoint
{
    int32 Round = 0;
    int32 Sequence = 0;
    ERiverlightWatchPhase Outcome{};
    FString Surveyor;
    FString Interceptor;
    FVector Intercept = FVector::ZeroVector;
    double InterceptModelSeconds = 0.0;
};

namespace RiverlightWatchCheckpoint
{
    constexpr int32 SchemaVersion = 1;

    enum class ELoadResult
    {
        Missing,
        Restored,
        Invalid
    };

    bool ResolveSlot(FString& Slot);
    ELoadResult Load(const FString& Slot, FRiverlightWatchCheckpoint& Checkpoint, FString& Failure);
    bool SaveNew(const FString& Slot, const FRiverlightWatchCheckpoint& Checkpoint, FString& Failure);
}
