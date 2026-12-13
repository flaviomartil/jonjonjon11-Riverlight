#include "RiverlightTrackedHandStrike.h"

namespace
{
constexpr double MaxSampleIntervalSeconds = 0.10;
constexpr double MaxTrackingRadiusCm = 600.0;
constexpr double MaxTrackingStepCm = 28.0;
constexpr double MaxTrackingSpeedCmS = 1400.0;
constexpr double NeutralSpeedCmS = 30.0;
constexpr double NeutralSeconds = 0.06;
constexpr double MinForwardSpeedCmS = 70.0;
constexpr double MinForwardFraction = 0.70;
constexpr double CommitTravelCm = 6.0;
constexpr double MaxExtensionSeconds = 0.28;
constexpr double RetractionCm = 8.0;
constexpr double ReturnToStartCm = 2.0;

bool IsForwardStrike(const FVector& Step, const FVector& Axis, double StepCm, double DeltaSeconds)
{
    const double ForwardCm = FVector::DotProduct(Step, Axis);
    return ForwardCm >= MinForwardSpeedCmS * DeltaSeconds && ForwardCm >= MinForwardFraction * StepCm;
}
}

bool FRiverlightTrackedHandStrike::Sample(const FTransform& GripWorld, const FTransform& MotionFrameWorld,
    double DeltaSeconds, FVector& From, FVector& To, double& OutSpeedCmS, const FVector& ForwardInMotionFrame,
    const FVector* FreestyleCenterInMotionFrame)
{
    if (!FMath::IsFinite(DeltaSeconds) || DeltaSeconds <= 0.0 || DeltaSeconds > MaxSampleIntervalSeconds
        || !GripWorld.IsValid() || !MotionFrameWorld.IsValid())
    {
        Reset();
        return false;
    }

    const FVector LocalPosition = MotionFrameWorld.InverseTransformPositionNoScale(GripWorld.GetLocation());
    if (LocalPosition.ContainsNaN() || LocalPosition.SizeSquared() > FMath::Square(MaxTrackingRadiusCm))
    {
        Reset();
        return false;
    }
    if (!bHasPrevious)
    {
        PreviousLocal = LocalPosition;
        bHasPrevious = true;
        return false;
    }

    const FVector StartLocal = PreviousLocal;
    const FVector Step = LocalPosition - StartLocal;
    PreviousLocal = LocalPosition;
    const double TravelCm = Step.Size();
    const double SpeedCmS = TravelCm / DeltaSeconds;
    if (TravelCm > MaxTrackingStepCm || SpeedCmS > MaxTrackingSpeedCmS)
    {
        Reset();
        PreviousLocal = LocalPosition;
        bHasPrevious = true;
        return false;
    }

    if (Phase == EPhase::Settling)
    {
        SettledSeconds = SpeedCmS <= NeutralSpeedCmS ? SettledSeconds + DeltaSeconds : 0.0;
        if (SettledSeconds >= NeutralSeconds)
        {
            Phase = EPhase::Ready;
        }
        return false;
    }

    if (Phase == EPhase::Ready)
    {
        if (ForwardInMotionFrame.ContainsNaN())
        {
            return false;
        }
        FVector Axis = ForwardInMotionFrame.GetSafeNormal();
        if (FreestyleCenterInMotionFrame && SpeedCmS >= MinForwardSpeedCmS)
        {
            const FVector Swing = Step.GetSafeNormal();
            const FVector Outward = (LocalPosition - *FreestyleCenterInMotionFrame).GetSafeNormal();
            if (FVector::DotProduct(Swing, Axis) > -.34
                && FVector::DotProduct(Swing, Outward) > -.22
                && FVector::DotProduct(LocalPosition - *FreestyleCenterInMotionFrame, Axis) > 1.0)
            {
                Axis = Swing;
            }
        }
        if (IsForwardStrike(Step, Axis, TravelCm, DeltaSeconds))
        {
            StrikeAxis = Axis;
            StartForwardCm = FVector::DotProduct(StartLocal, StrikeAxis);
            PeakForwardCm = FVector::DotProduct(LocalPosition, StrikeAxis);
            ExtensionSeconds = DeltaSeconds;
            ForwardSamples = 1;
            Phase = EPhase::Extending;
        }
        return false;
    }

    const double CurrentForwardCm = FVector::DotProduct(LocalPosition, StrikeAxis);
    PeakForwardCm = FMath::Max(PeakForwardCm, CurrentForwardCm);

    if (Phase == EPhase::Extending)
    {
        ExtensionSeconds += DeltaSeconds;
        if (ExtensionSeconds <= MaxExtensionSeconds && IsForwardStrike(Step, StrikeAxis, TravelCm, DeltaSeconds))
        {
            ++ForwardSamples;
            if (ForwardSamples >= 2 && CurrentForwardCm - StartForwardCm >= CommitTravelCm)
            {
                // Place both endpoints in the current frame to exclude locomotion and heading change from hand travel.
                From = MotionFrameWorld.TransformPositionNoScale(StartLocal);
                To = MotionFrameWorld.TransformPositionNoScale(LocalPosition);
                OutSpeedCmS = SpeedCmS;
                return true;
            }
            return false;
        }
        Phase = EPhase::Recovering;
    }

    const double DrawBackCm = PeakForwardCm - CurrentForwardCm;
    if (DrawBackCm >= RetractionCm || (DrawBackCm >= ReturnToStartCm && CurrentForwardCm <= StartForwardCm + ReturnToStartCm))
    {
        Phase = EPhase::Ready;
    }
    return false;
}

void FRiverlightTrackedHandStrike::Consume()
{
    if (Phase == EPhase::Extending)
    {
        Phase = EPhase::Recovering;
    }
}

void FRiverlightTrackedHandStrike::Reset()
{
    *this = FRiverlightTrackedHandStrike();
}
