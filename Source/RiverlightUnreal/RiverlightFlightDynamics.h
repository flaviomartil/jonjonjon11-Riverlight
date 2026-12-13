#pragma once

#include "CoreMinimal.h"

namespace RiverlightFlightDynamics
{
    // Integrate exactly through the part of a step spent accelerating, then cruise if needed.
    inline FVector ApproachVelocity(FVector& Velocity, const FVector& Target, double Acceleration, double Step)
    {
        const FVector Difference = Target - Velocity;
        const double Distance = Difference.Size();
        if (Distance <= UE_SMALL_NUMBER)
        {
            Velocity = Target;
            return Target * Step;
        }
        const double TimeToTarget = Distance / Acceleration;
        const double ChangingTime = FMath::Min(Step, TimeToTarget);
        const FVector Previous = Velocity;
        Velocity = TimeToTarget <= Step ? Target : Velocity + Difference * (ChangingTime / TimeToTarget);
        return (Previous + Velocity) * (0.5 * ChangingTime) + Velocity * (Step - ChangingTime);
    }
}
