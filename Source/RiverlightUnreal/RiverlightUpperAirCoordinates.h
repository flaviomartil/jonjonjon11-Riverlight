#pragma once

#include "RiverlightGeodesy.h"

namespace RiverlightUpperAirCoordinates
{
inline constexpr double BeaconEastMeters = 6000.0;
inline constexpr double BeaconHeightMeters = RiverlightGeodesy::CoastalNearSpaceAnchor.HeightMeters;
inline const FVector3d LaunchFloor(-160.0, -270.0, 0.0);
inline const FVector3d BeaconFeet = LaunchFloor + RiverlightGeodesy::EnuMetersToWorldCentimeters(
    FVector3d(BeaconEastMeters, 0.0, BeaconHeightMeters));
}
