#include "RiverlightGeodesy.h"

#include "Logging/LogMacros.h"
#include <cmath>
#include <limits>

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightGeodesy, Log, All);

namespace RiverlightGeodesy
{
namespace
{
constexpr double DegreesToRadians = 0.017453292519943295769;
constexpr double RadiansToDegrees = 1.0 / DegreesToRadians;
constexpr double HalfPi = 90.0 * DegreesToRadians;

// This sphere encloses the WGS 84 ellipsoid's evolute, where geodetic normals can be ambiguous.
constexpr double MinimumUniqueRadiusMeters = Wgs84SemiMajorMeters * Wgs84EccentricitySquared
    / (1.0 - Wgs84Flattening);

double NormalizeLongitude(double LongitudeDegrees)
{
    const double Wrapped = std::remainder(LongitudeDegrees, 360.0);
    return Wrapped == 180.0 ? -180.0 : Wrapped;
}

double PrimeVerticalRadius(double SinLatitude)
{
    return Wgs84SemiMajorMeters / std::sqrt(1.0 - Wgs84EccentricitySquared * SinLatitude * SinLatitude);
}

double DistanceMeters(const FVector3d& A, const FVector3d& B)
{
    return std::hypot(A.X - B.X, A.Y - B.Y, A.Z - B.Z);
}
}

bool TryGeodeticToEcef(const FGeodeticCoordinate& Coordinate, FVector3d& OutEcefMeters)
{
    if (!std::isfinite(Coordinate.LatitudeDegrees) || std::abs(Coordinate.LatitudeDegrees) > 90.0
        || !std::isfinite(Coordinate.LongitudeDegrees) || !std::isfinite(Coordinate.HeightMeters))
    {
        return false;
    }

    // NGA WGS 84 and IOGP EPSG Guidance Note 7-2, method 9602.
    const double Latitude = Coordinate.LatitudeDegrees * DegreesToRadians;
    const double Longitude = NormalizeLongitude(Coordinate.LongitudeDegrees) * DegreesToRadians;
    const double SinLatitude = std::sin(Latitude);
    const double CosLatitude = std::abs(Coordinate.LatitudeDegrees) == 90.0 ? 0.0 : std::cos(Latitude);
    const double Radius = PrimeVerticalRadius(SinLatitude);
    const double VerticalRadius = Radius * (1.0 - Wgs84EccentricitySquared);
    if (Coordinate.HeightMeters <= -VerticalRadius)
    {
        return false;
    }

    const double Horizontal = (Radius + Coordinate.HeightMeters) * CosLatitude;
    const FVector3d EcefMeters(
        Horizontal * std::cos(Longitude),
        Horizontal * std::sin(Longitude),
        (VerticalRadius + Coordinate.HeightMeters) * SinLatitude);

    const double GeocentricRadius = std::hypot(EcefMeters.X, EcefMeters.Y, EcefMeters.Z);
    if (!std::isfinite(GeocentricRadius) || GeocentricRadius <= MinimumUniqueRadiusMeters)
    {
        return false;
    }
    OutEcefMeters = EcefMeters;
    return true;
}

bool TryEcefToGeodetic(const FVector3d& EcefMeters, FGeodeticCoordinate& OutCoordinate)
{
    if (!std::isfinite(EcefMeters.X) || !std::isfinite(EcefMeters.Y) || !std::isfinite(EcefMeters.Z))
    {
        return false;
    }

    const double Horizontal = std::hypot(EcefMeters.X, EcefMeters.Y);
    const double Vertical = std::abs(EcefMeters.Z);
    const double GeocentricRadius = std::hypot(Horizontal, Vertical);
    if (!std::isfinite(GeocentricRadius) || GeocentricRadius <= MinimumUniqueRadiusMeters)
    {
        return false;
    }

    if (Horizontal == 0.0)
    {
        OutCoordinate = {std::copysign(90.0, EcefMeters.Z), 0.0, Vertical - Wgs84SemiMinorMeters};
        return true;
    }
    const double Longitude = NormalizeLongitude(std::atan2(EcefMeters.Y, EcefMeters.X) * RadiansToDegrees);
    if (Vertical == 0.0)
    {
        OutCoordinate = {0.0, Longitude, Horizontal - Wgs84SemiMajorMeters};
        return true;
    }

    // Solve the method 9602 latitude equation in the appropriate quadrant without dividing by
    // cos(latitude). The guard above excludes the central region with competing normal solutions.
    double Low = 0.0;
    double High = HalfPi;
    for (int32 Iteration = 0; Iteration < 52; ++Iteration)
    {
        const double Candidate = (Low + High) * 0.5;
        const double SinLatitude = std::sin(Candidate);
        const double CosLatitude = std::cos(Candidate);
        const double Residual =
            Horizontal * SinLatitude - Vertical * CosLatitude
            - Wgs84EccentricitySquared * PrimeVerticalRadius(SinLatitude) * SinLatitude * CosLatitude;
        if (Residual < 0.0)
        {
            Low = Candidate;
        }
        else
        {
            High = Candidate;
        }
    }

    const double Latitude = (Low + High) * 0.5;
    const double SinLatitude = std::sin(Latitude);
    const double CosLatitude = std::cos(Latitude);

    // Project onto the unit ellipsoid normal to recover height. This stays stable near the poles.
    const double Height = Horizontal * CosLatitude + Vertical * SinLatitude
        - Wgs84SemiMajorMeters * std::sqrt(1.0 - Wgs84EccentricitySquared * SinLatitude * SinLatitude);
    if (!std::isfinite(Height))
    {
        return false;
    }
    OutCoordinate = {
        std::copysign(Latitude * RadiansToDegrees, EcefMeters.Z),
        Longitude,
        Height
    };
    return true;
}

bool TryMakeEnuFrame(const FGeodeticCoordinate& Anchor, FEnuFrame& OutFrame)
{
    FEnuFrame Frame;
    if (!TryGeodeticToEcef(Anchor, Frame.OriginEcefMeters))
    {
        return false;
    }

    // IOGP EPSG Guidance Note 7-2 methods 9836 and 9837. At a pole the supplied anchor meridian
    // fixes the tangent orientation even though longitude cannot be recovered from the pole's ECEF position.
    const double Latitude = Anchor.LatitudeDegrees * DegreesToRadians;
    const double Longitude = NormalizeLongitude(Anchor.LongitudeDegrees) * DegreesToRadians;
    const double SinLatitude = std::sin(Latitude);
    const double CosLatitude = std::abs(Anchor.LatitudeDegrees) == 90.0 ? 0.0 : std::cos(Latitude);
    const double SinLongitude = std::sin(Longitude);
    const double CosLongitude = std::cos(Longitude);
    Frame.East = FVector3d(-SinLongitude, CosLongitude, 0.0);
    Frame.North = FVector3d(-SinLatitude * CosLongitude, -SinLatitude * SinLongitude, CosLatitude);
    Frame.Up = FVector3d(CosLatitude * CosLongitude, CosLatitude * SinLongitude, SinLatitude);
    OutFrame = Frame;
    return true;
}

FVector3d FEnuFrame::EcefToEnuMeters(const FVector3d& EcefMeters) const
{
    const FVector3d Offset = EcefMeters - OriginEcefMeters;
    return FVector3d(
        FVector3d::DotProduct(Offset, East),
        FVector3d::DotProduct(Offset, North),
        FVector3d::DotProduct(Offset, Up));
}

FVector3d FEnuFrame::EnuToEcefMeters(const FVector3d& EnuMeters) const
{
    const FVector3d Offset = East * EnuMeters.X + North * EnuMeters.Y + Up * EnuMeters.Z;
    return OriginEcefMeters + Offset;
}


namespace
{
bool CheckCoastalAnchor(const TCHAR* Name, const FGeodeticCoordinate& Anchor, const FEnuFrame& SurfaceFrame)
{
    FVector3d Ecef = FVector3d::ZeroVector;
    FGeodeticCoordinate Recovered;
    const bool bConverted = TryGeodeticToEcef(Anchor, Ecef) && TryEcefToGeodetic(Ecef, Recovered);
    const FVector3d Enu = SurfaceFrame.EcefToEnuMeters(Ecef);
    const double HeightError = std::abs(Recovered.HeightMeters - Anchor.HeightMeters);
    const double AngleError = std::fmax(
        std::abs(Recovered.LatitudeDegrees - Anchor.LatitudeDegrees),
        std::abs(NormalizeLongitude(Recovered.LongitudeDegrees - Anchor.LongitudeDegrees)));
    const double EnuError = DistanceMeters(Enu, FVector3d(0.0, 0.0, Anchor.HeightMeters));
    const double ReverseEnuError = DistanceMeters(SurfaceFrame.EnuToEcefMeters(Enu), Ecef);
    const bool bPassed = bConverted && HeightError <= 1e-6 && AngleError <= 1e-9
        && EnuError <= 1e-6 && ReverseEnuError <= 1e-6;

    UE_LOG(LogRiverlightGeodesy, Display,
        TEXT("Riverlight geodesy fixture=%s passed=%d lat_deg=%.10f lon_deg=%.10f h_m=%.6f "
             "x_m=%.6f y_m=%.6f z_m=%.6f east_m=%.6f north_m=%.6f up_m=%.6f "
             "angle_error_deg=%.9g height_error_m=%.9g enu_error_m=%.9g enu_reverse_error_m=%.9g"),
        Name, bPassed ? 1 : 0, Recovered.LatitudeDegrees, Recovered.LongitudeDegrees, Recovered.HeightMeters,
        Ecef.X, Ecef.Y, Ecef.Z, Enu.X, Enu.Y, Enu.Z, AngleError, HeightError, EnuError, ReverseEnuError);
    return bPassed;
}

bool CheckCardinals()
{
    struct FCardinal
    {
        FGeodeticCoordinate Coordinate;
        FVector3d ExpectedEcef;
        double ExpectedLongitude;
    };
    const FCardinal Cardinals[] = {
        {{0.0, 0.0, 0.0}, FVector3d(Wgs84SemiMajorMeters, 0.0, 0.0), 0.0},
        {{0.0, 90.0, 0.0}, FVector3d(0.0, Wgs84SemiMajorMeters, 0.0), 90.0},
        {{0.0, -90.0, 0.0}, FVector3d(0.0, -Wgs84SemiMajorMeters, 0.0), -90.0},
        {{0.0, 180.0, 0.0}, FVector3d(-Wgs84SemiMajorMeters, 0.0, 0.0), -180.0},
        {{90.0, -124.1, 400000.0}, FVector3d(0.0, 0.0, Wgs84SemiMinorMeters + 400000.0), 0.0},
        {{-90.0, 123.0, -25.0}, FVector3d(0.0, 0.0, -Wgs84SemiMinorMeters + 25.0), 0.0}
    };
    int32 Passed = 0;
    for (const FCardinal& Cardinal : Cardinals)
    {
        FVector3d Ecef = FVector3d::ZeroVector;
        FGeodeticCoordinate Inverse;
        if (TryGeodeticToEcef(Cardinal.Coordinate, Ecef) && TryEcefToGeodetic(Ecef, Inverse)
            && DistanceMeters(Ecef, Cardinal.ExpectedEcef) <= 1e-6
            && std::abs(Inverse.LatitudeDegrees - Cardinal.Coordinate.LatitudeDegrees) <= 1e-9
            && std::abs(Inverse.LongitudeDegrees - Cardinal.ExpectedLongitude) <= 1e-9
            && std::abs(Inverse.HeightMeters - Cardinal.Coordinate.HeightMeters) <= 1e-6)
        {
            ++Passed;
        }
    }

    FEnuFrame Equator;
    const FVector3d Local(1.0, 2.0, 3.0);
    const bool bAxes = TryMakeEnuFrame({0.0, 0.0, 0.0}, Equator)
        && DistanceMeters(Equator.EnuToEcefMeters(Local), FVector3d(Wgs84SemiMajorMeters + 3.0, 1.0, 2.0)) <= 1e-6
        && DistanceMeters(EnuMetersToWorldCentimeters(Local), FVector3d(100.0, 200.0, 300.0)) <= 1e-9
        && DistanceMeters(WorldCentimetersToEnuMeters(EnuMetersToWorldCentimeters(Local)), Local) <= 1e-9;

    constexpr int32 Total = static_cast<int32>(sizeof(Cardinals) / sizeof(Cardinals[0]));
    const bool bPassed = Passed == Total && bAxes;
    UE_LOG(LogRiverlightGeodesy, Display,
        TEXT("Riverlight geodesy fixture=cardinals passed=%d samples=%d/%d world_x=east world_y=north world_z=up cm_per_m=%.0f axes=%d"),
        bPassed ? 1 : 0, Passed, Total, CentimetersPerMeter, bAxes ? 1 : 0);
    return bPassed;
}

bool CheckEpsgReference()
{
    // Independent worked North Sea example from IOGP EPSG Guidance Note 7-2, method 9602.
    const FGeodeticCoordinate Reference{
        53.0 + 48.0 / 60.0 + 33.820 / 3600.0,
        2.0 + 7.0 / 60.0 + 46.380 / 3600.0,
        73.0
    };
    const FVector3d ReferenceEcef(3771793.968, 140253.342, 5124304.349);
    FVector3d Ecef = FVector3d::ZeroVector;
    FGeodeticCoordinate Inverse;
    const bool bConverted = TryGeodeticToEcef(Reference, Ecef) && TryEcefToGeodetic(ReferenceEcef, Inverse);
    const double EcefError = DistanceMeters(Ecef, ReferenceEcef);
    const double HeightError = std::abs(Inverse.HeightMeters - Reference.HeightMeters);
    const bool bGeocentric = bConverted && EcefError <= 0.02 && HeightError <= 0.02
        && std::abs(Inverse.LatitudeDegrees - Reference.LatitudeDegrees) <= 2e-7
        && std::abs(Inverse.LongitudeDegrees - Reference.LongitudeDegrees) <= 2e-7;

    // The same point has a published ENU result for a 55 N, 5 E, 200 m origin in methods 9836 and 9837.
    FEnuFrame Frame;
    const bool bFrame = TryMakeEnuFrame({55.0, 5.0, 200.0}, Frame);
    const FVector3d ExpectedEnu(-189013.869, -128642.040, -4220.171);
    const FVector3d Enu = Frame.EcefToEnuMeters(ReferenceEcef);
    const double EnuError = DistanceMeters(Enu, ExpectedEnu);
    const double ReverseEnuError = DistanceMeters(Frame.EnuToEcefMeters(Enu), ReferenceEcef);
    const bool bTopocentric = bFrame && EnuError <= 0.02 && ReverseEnuError <= 1e-6;
    UE_LOG(LogRiverlightGeodesy, Display,
        TEXT("Riverlight geodesy fixture=epsg_9602_9836 passed=%d geographic=%d topocentric=%d "
             "ecef_error_m=%.9g height_error_m=%.9g enu_error_m=%.9g enu_reverse_error_m=%.9g"),
        bGeocentric && bTopocentric ? 1 : 0, bGeocentric ? 1 : 0, bTopocentric ? 1 : 0,
        EcefError, HeightError, EnuError, ReverseEnuError);
    return bGeocentric && bTopocentric;
}

bool CheckInputValidation()
{
    const double Invalid = std::numeric_limits<double>::quiet_NaN();
    FVector3d Ecef = FVector3d::ZeroVector;
    FGeodeticCoordinate Geodetic;
    FVector3d NonFinite = FVector3d::ZeroVector;
    NonFinite.X = Invalid;
    const bool bBadRejected =
        !TryGeodeticToEcef({91.0, 0.0, 0.0}, Ecef)
        && !TryGeodeticToEcef({0.0, Invalid, 0.0}, Ecef)
        && !TryGeodeticToEcef({0.0, 0.0, -Wgs84SemiMajorMeters}, Ecef)
        && !TryEcefToGeodetic(FVector3d::ZeroVector, Geodetic)
        && !TryEcefToGeodetic(NonFinite, Geodetic);

    FGeodeticCoordinate Wrapped = CoastalSurfaceAnchor;
    Wrapped.LongitudeDegrees -= 360.0;
    const bool bSignedWrapped = TryGeodeticToEcef(Wrapped, Ecef) && TryEcefToGeodetic(Ecef, Geodetic)
        && std::abs(Geodetic.LongitudeDegrees - CoastalSurfaceAnchor.LongitudeDegrees) <= 1e-9;
    const bool bPassed = bBadRejected && bSignedWrapped;
    UE_LOG(LogRiverlightGeodesy, Display,
        TEXT("Riverlight geodesy fixture=input_validation passed=%d invalid_rejected=%d signed_wrapped=%d inverse_lon_deg=%.10f"),
        bPassed ? 1 : 0, bBadRejected ? 1 : 0, bSignedWrapped ? 1 : 0, Geodetic.LongitudeDegrees);
    return bPassed;
}
}

bool RunRiverlightGeodesyChecks()
{
    FEnuFrame SurfaceFrame;
    const bool bSurfaceFrame = TryMakeEnuFrame(CoastalSurfaceAnchor, SurfaceFrame);
    const bool bGround = CheckCoastalAnchor(TEXT("ground"), CoastalSurfaceAnchor, SurfaceFrame);
    const bool bNearSpace = CheckCoastalAnchor(TEXT("near_space_110km"), CoastalNearSpaceAnchor, SurfaceFrame);
    const bool bOrbital = CheckCoastalAnchor(TEXT("near_earth_400km"), CoastalOrbitalAnchor, SurfaceFrame);
    const bool bCardinals = CheckCardinals();
    const bool bEpsg = CheckEpsgReference();
    const bool bValidation = CheckInputValidation();
    const bool bPassed = bSurfaceFrame && bGround && bNearSpace && bOrbital && bCardinals && bEpsg && bValidation;
    UE_LOG(LogRiverlightGeodesy, Display,
        TEXT("Riverlight geodesy fixture=suite passed=%d datum=WGS84 semi_major_m=%.1f inverse_flattening=%.12f"),
        bPassed ? 1 : 0, Wgs84SemiMajorMeters, Wgs84InverseFlattening);
    return bPassed;
}
}
