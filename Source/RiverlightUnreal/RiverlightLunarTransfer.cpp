#include "RiverlightLunarTransfer.h"

#include <algorithm>
#include <cmath>

namespace RiverlightLunarTransfer
{
namespace
{
constexpr double LunarHoldRadiusKm = LunarRadiusKm + LunarApproachHeightKm;
constexpr double LegDistanceKm = MeanCenterDistanceKm - EarthDeckRadiusKm - LunarHoldRadiusKm;
constexpr double AccelerationKmS2 = AccelerationMps2 / 1000.0;

static_assert(LegDistanceKm > 0.0 && AccelerationKmS2 > 0.0);

double HalfDurationModelSeconds()
{
    static const double HalfDuration = std::sqrt(LegDistanceKm / AccelerationKmS2);
    return HalfDuration;
}
}

double DurationModelSeconds()
{
    return 2.0 * HalfDurationModelSeconds();
}

FRiverlightLunarTransferSample Sample(double ModelSeconds, bool bToMoon)
{
    const double HalfDuration = HalfDurationModelSeconds();
    const double Duration = 2.0 * HalfDuration;
    // Treat an invalid clock as departure. Clamp a finite overrun or positive infinity to arrival.
    const double Elapsed = ModelSeconds > 0.0 ? std::min(ModelSeconds, Duration) : 0.0;
    const bool bAccelerating = Elapsed < HalfDuration;
    const double TimeFromNearestEndpoint = bAccelerating ? Elapsed : Duration - Elapsed;
    const double DistanceFromNearestEndpointKm = std::min(LegDistanceKm * 0.5,
        0.5 * AccelerationKmS2 * TimeFromNearestEndpoint * TimeFromNearestEndpoint);
    const double TraveledKm = bAccelerating ? DistanceFromNearestEndpointKm : LegDistanceKm - DistanceFromNearestEndpointKm;
    const double RemainingKm = bAccelerating ? LegDistanceKm - DistanceFromNearestEndpointKm : DistanceFromNearestEndpointKm;
    const TCHAR* Phase = TEXT("hold");
    if (Elapsed < Duration)
    {
        Phase = bAccelerating ? TEXT("accelerate") : TEXT("decelerate");
    }

    return {
        EarthDeckRadiusKm + (bToMoon ? TraveledKm : RemainingKm),
        LunarHoldRadiusKm + (bToMoon ? RemainingKm : TraveledKm),
        RemainingKm,
        AccelerationKmS2 * TimeFromNearestEndpoint,
        Elapsed,
        Phase,
    };
}
}
