#pragma once

#include "Math/Vector.h"

struct FRiverlightEarthSample
{
    bool bValid = false;
    double HeightMeters = 0.0;
    double RadiusMeters = 0.0;
    double CentralGravity = 0.0;
    FVector3d EcefMeters = FVector3d::ZeroVector;
    FVector3d EnuMeters = FVector3d::ZeroVector;
    const TCHAR* Id = TEXT("");
    const TCHAR* Label = TEXT("");
};

namespace RiverlightSharedEarthLesson
{
inline constexpr int32 SampleCount = 3;
inline constexpr int32 OrbitalSampleIndex = SampleCount - 1;

[[nodiscard]] FRiverlightEarthSample Sample(int32 Index);
}
