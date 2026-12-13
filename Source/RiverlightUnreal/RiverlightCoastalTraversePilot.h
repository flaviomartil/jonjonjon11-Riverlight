#pragma once

#include "RiverlightGameMode.h"
#include "RiverlightCoastalTraversePilot.generated.h"

class UAnimSequence;

UCLASS()
class ARiverlightCoastalTraversePilot : public ARiverlightSurveyor
{
    GENERATED_BODY()

public:
    ARiverlightCoastalTraversePilot();
    virtual void Tick(float DeltaSeconds) override;

    void FlightAxisForward(float Value);
    void FlightAxisRight(float Value);
    void SetClimbHeld(bool bHeld);
    void SetDescentHeld(bool bHeld);
    void SetBoostHeld(bool bHeld);
    void SetBrakeHeld(bool bHeld);
    void ClearFlightInput();
    void ToggleFlight();
    FString ToggleApproach();
    FString RecordStation();
    void FaceDestination();

    bool IsInFlight() const { return bInFlight; }
    bool IsApproaching() const { return bApproach; }
    bool HasRecordedOutbound() const { return bOutboundRecorded; }
    bool HasCompletedRoute() const { return bRouteComplete; }
    bool CanExitRoute() const;
    int32 GetDestinationSite() const { return bOutboundRecorded ? 0 : 1; }
    double GetSpeedMps() const;
    double GetHeightM() const;
    double GetDestinationRangeM() const;
    FVector GetDestinationFloor() const;
    FString GetStatus() const;

protected:
    virtual void BeginPlay() override;

private:
    FVector Feet() const;
    FVector ViewAxis(EAxis::Type Axis) const;
    bool IsGrounded() const;
    int32 PadUnderfoot() const;
    void StepFlight(double StepSeconds);
    void SweepFlight(const FVector& Displacement);
    void FinishLanding(const FHitResult& FloorHit);
    void CancelApproach(const TCHAR* Reason);
    void PresentFlight(float DeltaSeconds);
    void LogRoute(const TCHAR* Event, int32 Site, const FString& Extra = FString()) const;

    UPROPERTY() TObjectPtr<UAnimSequence> AirPose;

    FVector AirVelocity = FVector::ZeroVector;
    FVector LandingOrigin = FVector::ZeroVector;
    FVector GroundMeshLocation = FVector::ZeroVector;
    FQuat GroundMeshRotation = FQuat::Identity;
    FVector GroundCameraOffset = FVector::ZeroVector;
    double LiftGoalZ = 0.0;
    double ElapsedSeconds = 0.0;
    double NextSample = 0.0;
    double NextCollisionLog = 0.0;
    double TravelMeters = 0.0;
    double MaxStepMeters = 0.0;
    float GroundArmLength = 0.f;
    float GroundFov = 0.f;
    float ForwardInput = 0.f;
    float RightInput = 0.f;
    float VisiblePitch = 0.f;
    float VisibleBank = 0.f;
    int32 LastLandedSite = INDEX_NONE;

    bool bInFlight = false;
    bool bLift = false;
    bool bApproach = false;
    bool bApproachAligned = false;
    bool bClimbHeld = false;
    bool bDescentHeld = false;
    bool bBoostHeld = false;
    bool bBrakeHeld = false;
    bool bWaitingForWalk = false;
    bool bLoggedReady = false;
    bool bOutboundRecorded = false;
    bool bRouteComplete = false;
};
