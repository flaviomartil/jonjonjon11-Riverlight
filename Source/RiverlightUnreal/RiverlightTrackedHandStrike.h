#pragma once

#include "CoreMinimal.h"

// One recognizer per hand. The caller validates tracking, owns hits, and consumes only accepted contacts.
struct FRiverlightTrackedHandStrike
{
    // Supply the rigid frame common to the pose source. Forward is expressed in that frame.
    bool Sample(const FTransform& GripWorld, const FTransform& MotionFrameWorld, double DeltaSeconds,
        FVector& From, FVector& To, double& OutSpeedCmS, const FVector& ForwardInMotionFrame = FVector::ForwardVector,
        const FVector* FreestyleCenterInMotionFrame = nullptr);
    void Consume();
    void Reset();
    bool IsExtending() const { return Phase == EPhase::Extending; }

private:
    enum class EPhase : uint8 { Settling, Ready, Extending, Recovering };

    FVector PreviousLocal = FVector::ZeroVector;
    FVector StrikeAxis = FVector::ForwardVector;
    EPhase Phase = EPhase::Settling;
    double SettledSeconds = 0.0;
    double ExtensionSeconds = 0.0;
    double StartForwardCm = 0.0;
    double PeakForwardCm = 0.0;
    int32 ForwardSamples = 0;
    bool bHasPrevious = false;
};
