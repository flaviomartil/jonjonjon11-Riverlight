#include "RiverlightSharedEarthLesson.h"

#include "RiverlightGeodesy.h"

namespace RiverlightSharedEarthLesson
{
namespace
{
using namespace RiverlightGeodesy;

// WGS 84 geocentric gravitational constant, in cubic metres per second squared.
constexpr double EarthGravitationalParameter = 3.986004418e14;

struct FReferenceSample
{
    FGeodeticCoordinate Coordinate;
    const TCHAR* Id;
    const TCHAR* Label;
};

constexpr FReferenceSample References[] = {
    {CoastalSurfaceAnchor, TEXT("surface"), TEXT("Coastal reference")},
    {CoastalNearSpaceAnchor, TEXT("near_space"), TEXT("Near-space reference")},
    {CoastalOrbitalAnchor, TEXT("orbital"), TEXT("Orbital altitude")},
};
static_assert(UE_ARRAY_COUNT(References) == SampleCount);
}

FRiverlightEarthSample Sample(int32 Index)
{
    if (Index < 0 || Index >= SampleCount)
    {
        return {};
    }

    const FReferenceSample& Reference = References[Index];
    RiverlightGeodesy::FEnuFrame Coast;
    FVector3d Position;
    if (!RiverlightGeodesy::TryMakeEnuFrame(RiverlightGeodesy::CoastalSurfaceAnchor, Coast)
        || !RiverlightGeodesy::TryGeodeticToEcef(Reference.Coordinate, Position))
    {
        return {};
    }

    FRiverlightEarthSample Result;
    Result.bValid = true;
    Result.HeightMeters = Reference.Coordinate.HeightMeters;
    Result.RadiusMeters = Position.Length();
    Result.CentralGravity = EarthGravitationalParameter / Position.SquaredLength();
    Result.EcefMeters = Position;
    Result.EnuMeters = Coast.EcefToEnuMeters(Position);
    Result.Id = Reference.Id;
    Result.Label = Reference.Label;
    return Result;
}
}
