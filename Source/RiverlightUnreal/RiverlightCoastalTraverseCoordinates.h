#pragma once

#include "RiverlightGeodesy.h"

namespace RiverlightCoastalTraverseCoordinates
{
inline constexpr RiverlightGeodesy::FGeodeticCoordinate Stations[] = {
    RiverlightGeodesy::CoastalSurfaceAnchor, {46.37, -124.10, 0.0}
};

inline const TCHAR* SiteName(int32 Site)
{
    return Site == 0 ? TEXT("Saltwind Point") : TEXT("Tideglass Head");
}

struct FRouteDatum
{
    FVector3d TideglassEnuMeters = FVector3d::ZeroVector;
    double RoundTripMeters = 0.0;
    bool bValid = false;
};

inline const FRouteDatum& Datum()
{
    static const FRouteDatum Result = []
    {
        using namespace RiverlightGeodesy;
        FRouteDatum Data;
        FEnuFrame SaltwindFrame;
        FVector3d TideglassEcef;
        if (!TryMakeEnuFrame(Stations[0], SaltwindFrame) || !TryGeodeticToEcef(Stations[1], TideglassEcef))
        {
            return Data;
        }

        Data.TideglassEnuMeters = SaltwindFrame.EcefToEnuMeters(TideglassEcef);
        FGeodeticCoordinate Reconstructed;
        FVector3d ReconstructedEcef;
        if (TryEcefToGeodetic(SaltwindFrame.EnuToEcefMeters(Data.TideglassEnuMeters), Reconstructed)
            && TryGeodeticToEcef(Reconstructed, ReconstructedEcef))
        {
            Data.RoundTripMeters = FVector3d::Distance(ReconstructedEcef, TideglassEcef);
            Data.bValid = Data.RoundTripMeters < 0.01 && Data.TideglassEnuMeters.Y > 0.0;
        }
        return Data;
    }();
    return Result;
}

inline FVector Floor(int32 Site)
{
    return Site == 0 ? FVector::ZeroVector : RiverlightGeodesy::EnuMetersToWorldCentimeters(Datum().TideglassEnuMeters);
}

inline FVector PadSpawn(int32 Site)
{
    return Floor(Site) + FVector(0, 0, 100);
}
}
