#pragma once

#include "Math/Vector.h"

namespace RiverlightGeodesy
{
inline constexpr double Wgs84SemiMajorMeters = 6378137.0;
inline constexpr double Wgs84InverseFlattening = 298.257223563;
inline constexpr double Wgs84Flattening = 1.0 / Wgs84InverseFlattening;
inline constexpr double Wgs84SemiMinorMeters = Wgs84SemiMajorMeters * (1.0 - Wgs84Flattening);
inline constexpr double Wgs84EccentricitySquared = Wgs84Flattening * (2.0 - Wgs84Flattening);
inline constexpr double CentimetersPerMeter = 100.0;

struct FGeodeticCoordinate
{
    double LatitudeDegrees = 0.0;
    double LongitudeDegrees = 0.0;
    double HeightMeters = 0.0;
};

inline constexpr FGeodeticCoordinate CoastalSurfaceAnchor{46.25, -124.10, 0.0};
inline constexpr FGeodeticCoordinate CoastalNearSpaceAnchor{46.25, -124.10, 110000.0};
inline constexpr FGeodeticCoordinate CoastalOrbitalAnchor{46.25, -124.10, 400000.0};

// Height is above the WGS 84 ellipsoid. Longitude is positive east and may wrap by whole turns.
// The conversions leave the output unchanged on invalid, nonfinite, or ambiguous deep-core input.
[[nodiscard]] RIVERLIGHTUNREAL_API bool TryGeodeticToEcef(const FGeodeticCoordinate& Coordinate, FVector3d& OutEcefMeters);

// Returns longitude in [-180, 180). On the exact spin axis, longitude is undefined and reported as zero.
[[nodiscard]] RIVERLIGHTUNREAL_API bool TryEcefToGeodetic(const FVector3d& EcefMeters, FGeodeticCoordinate& OutCoordinate);

class RIVERLIGHTUNREAL_API FEnuFrame;
[[nodiscard]] RIVERLIGHTUNREAL_API bool TryMakeEnuFrame(const FGeodeticCoordinate& Anchor, FEnuFrame& OutFrame);

// A fixed tangent frame at one anchor. Use TryMakeEnuFrame before transforming finite positions.
class RIVERLIGHTUNREAL_API FEnuFrame
{
public:
    [[nodiscard]] FVector3d EcefToEnuMeters(const FVector3d& EcefMeters) const;
    [[nodiscard]] FVector3d EnuToEcefMeters(const FVector3d& EnuMeters) const;
    [[nodiscard]] const FVector3d& GetOriginEcefMeters() const { return OriginEcefMeters; }

private:
    friend bool TryMakeEnuFrame(const FGeodeticCoordinate& Anchor, FEnuFrame& OutFrame);

    FVector3d OriginEcefMeters = FVector3d::ZeroVector;
    FVector3d East = FVector3d(1.0, 0.0, 0.0);
    FVector3d North = FVector3d(0.0, 1.0, 0.0);
    FVector3d Up = FVector3d(0.0, 0.0, 1.0);
};

// Riverlight's local positional convention is X east, Y north, Z up. World positions use centimetres.
// These helpers change units and do not transform attitudes or define an Earth-wide Unreal world origin.
[[nodiscard]] inline FVector3d EnuMetersToWorldCentimeters(const FVector3d& EnuMeters)
{
    return EnuMeters * CentimetersPerMeter;
}

[[nodiscard]] inline FVector3d WorldCentimetersToEnuMeters(const FVector3d& WorldCentimeters)
{
    return WorldCentimeters / CentimetersPerMeter;
}

// Emits the ground, altitude, cardinal, input-validation, and IOGP EPSG fixture results to the engine log.
RIVERLIGHTUNREAL_API bool RunRiverlightGeodesyChecks();
}
