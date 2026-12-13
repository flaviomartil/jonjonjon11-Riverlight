#pragma once

#include "RiverlightGameMode.h"
#include "RiverlightGeodesy.h"
#include "RiverlightUpperAirPilot.generated.h"

class UAnimSequence;

UCLASS()
class ARiverlightUpperAirPilot : public ARiverlightSurveyor
{
    GENERATED_BODY()

public:
    ARiverlightUpperAirPilot();
    virtual void Tick(float DeltaSeconds) override;

    void FlightAxisForward(float Value);
    void FlightAxisRight(float Value);
    void SetClimbHeld(bool bHeld);
    void SetDescentHeld(bool bHeld);
    void SetBoostHeld(bool bHeld);
    void SetBrakeHeld(bool bHeld);
    void ClearFlightInput();
    void ToggleFlight();
    FString TryMeasureBeacon();

    bool IsInFlight() const { return bInFlight; }
    bool HasBeacon() const { return bBeaconRecorded; }
    double GetRecordedBeaconHeightMeters() const { return RecordedBeaconHeightMeters; }
    bool HasReturnedToAnchor() const { return bReturnedToAnchor; }
    bool CanTravel() const;
    double GetHeightM() const;
    double GetEllipsoidHeightM() const;
    double GetSpeedMps() const;
    double GetAirspeedMps() const { return GetSpeedMps(); }
    FVector GetBeaconPosition() const;
    FString GetFlightStatus() const;
    FString GetFlightReadout() const;

protected:
    virtual void BeginPlay() override;

private:
    FVector ViewAxis(EAxis::Type Axis) const;
    void StepAir(double Step);
    void SweepFlight(const FVector& RequestedDelta);
    void FinishLanding(const FHitResult& Floor, FVector LandingSpeed);
    void CancelReturn(const TCHAR* Reason);
    void PresentFlight(float DeltaSeconds);
    void RestoreGroundPose();
    void LogAltitudeCrossing(double BeforeHeight, double AfterHeight);
    void LogFlight(const TCHAR* Event, const FString& Details = FString()) const;
    FVector LocalFeetCm() const;
    RiverlightGeodesy::FGeodeticCoordinate ReadGeodetic() const;

    UPROPERTY() TObjectPtr<UAnimSequence> AirPose;

    RiverlightGeodesy::FEnuFrame GeodeticFrame;
    FVector VelocityCm = FVector::ZeroVector;
    FVector GroundMeshLocation = FVector::ZeroVector;
    FQuat GroundMeshRotation = FQuat::Identity;
    FVector GroundCameraOffset = FVector::ZeroVector;
    FVector WalkingOrigin = FVector::ZeroVector;
    FVector BrakeOrigin = FVector::ZeroVector;
    double TakeoffTargetM = 0.0;
    double SimSeconds = 0.0;
    double NextSample = 0.0;
    double TravelMeters = 0.0;
    double LongestStepMeters = 0.0;
    double LastStepMeters = 0.0;
    double LastCollision = -1.0;
    double BrakeStartedAt = 0.0;
    double BrakeEntryMps = 0.0;
    double RecordedBeaconHeightMeters = 0.0;
    float GroundCameraFov = 72.f;
    float GroundArmLength = 422.f;
    float ForwardInput = 0.f;
    float RightInput = 0.f;
    float VisiblePitch = 0.f;
    float VisibleBank = 0.f;

    bool bHasDatum = false;
    bool bReportedReady = false;
    bool bInFlight = false;
    bool bLifting = false;
    bool bClimbHeld = false;
    bool bDescentHeld = false;
    bool bBoostHeld = false;
    bool bBrakeHeld = false;
    bool bBraceMeasured = false;
    bool bReportedSurveyAltitude = false;
    bool bBeaconRecorded = false;
    bool bReturnAssisted = false;
    bool bReturnAligned = false;
    bool bReturnedToAnchor = false;
    bool bWaitingForWalk = false;
};
