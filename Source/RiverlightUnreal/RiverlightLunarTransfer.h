#pragma once

#include "HAL/Platform.h"

struct FRiverlightLunarTransferSample
{
    double EarthCenterKm;
    double MoonCenterKm;
    double RemainingKm;
    double SpeedKmS;
    double ElapsedModelSeconds;
    const TCHAR* Phase;
};

namespace RiverlightLunarTransfer
{
inline constexpr double EarthDeckRadiusKm = 6778.137;
inline constexpr double MeanCenterDistanceKm = 384400.0;
inline constexpr double LunarRadiusKm = 1737.4;
inline constexpr double LunarApproachHeightKm = 8.0;
inline constexpr double AccelerationMps2 = 2.5;
inline constexpr double ModelSecondsPerPlaySecond = 2400.0;

// Point-to-point fictional drive with constant net acceleration and fixed mean geometry.
// Both holds lie on the line between the body centers. Time is measured from the current leg's departure.
[[nodiscard]] double DurationModelSeconds();
[[nodiscard]] FRiverlightLunarTransferSample Sample(double ModelSeconds, bool bToMoon);
}
