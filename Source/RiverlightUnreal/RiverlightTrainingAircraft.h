#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "RiverlightTrainingAircraft.generated.h"

class APlayerController;
class ARiverlightFlightSurveyor;
class UBoxComponent;
class UCameraComponent;
class USceneComponent;
class USpringArmComponent;

UCLASS()
class ARiverlightTrainingAircraft : public APawn
{
    GENERATED_BODY()

public:
    ARiverlightTrainingAircraft();
    virtual void Tick(float DeltaSeconds) override;

    bool TryBoard(APlayerController& Player, FString& OutStatus);
    bool TryDisembark(APlayerController& Player, FString& OutStatus);
    void SetForward(float Value);
    void SetSteer(float Value);
    void SetClimb(bool bHeld);
    void SetDescent(bool bHeld);
    void SetBrake(bool bHeld);
    void ToggleLanding();
    void ResetAircraft();
    void ClearFlightInput();

    APawn* GetPilot() const;
    USceneComponent* GetVisualRoot() const { return VisualRoot; }
    double GetSpeedMps() const;
    double GetHeightM() const;
    bool IsGrounded() const { return bGrounded; }
    bool IsOccupied() const { return IsValid(GetPilot()); }
    FString GetFlightStatus() const;

protected:
    virtual void BeginPlay() override;

private:
    void SeatPilot(ARiverlightFlightSurveyor& Passenger);
    bool FindExit(FVector& Center, double& FloorZ, double& ClearanceRadius) const;
    bool ProbeRunway(double Depth, FHitResult& Hit) const;
    void StartTakeoff();
    void SetLanding(bool bEnabled);
    void StepAircraft(double Seconds);
    void MoveAircraft(const FVector& Delta);
    void FinishLanding(const FHitResult& Hit);
    void RestoreAtLaunch(const TCHAR* Reason);
    void UpdatePresentation(float DeltaSeconds);
    void LogEvent(const TCHAR* Event, double Airspeed, const FString& Details = FString()) const;
    void LogRejection(const TCHAR* Action, const TCHAR* Reason, const APawn* AttemptedPilot = nullptr) const;

    UPROPERTY() TObjectPtr<UBoxComponent> Body;
    UPROPERTY() TObjectPtr<USceneComponent> VisualRoot;
    UPROPERTY() TObjectPtr<USpringArmComponent> Boom;
    UPROPERTY() TObjectPtr<UCameraComponent> Camera;
    UPROPERTY(Transient) TObjectPtr<ARiverlightFlightSurveyor> Pilot;

    FTransform LaunchTransform;
    FVector Speed = FVector::ZeroVector;
    float ForwardDemand = 0.f;
    float SteerDemand = 0.f;
    float VisibleRoll = 0.f;
    float VisiblePitch = 0.f;
    double TakeoffTarget = 0.0;
    double FlightClock = 0.0;
    double NextFloorProbe = 0.0;
    double LastCollisionClock = -1.0;
    double BrakeEntryMps = 0.0;
    double BrakeDistanceM = 0.0;
    double BrakeSeconds = 0.0;
    int32 LastBankSign = 0;
    bool bGrounded = false;
    bool bLifting = false;
    bool bClimbHeld = false;
    bool bDescentHeld = false;
    bool bBrakeHeld = false;
    bool bLandingAssistance = false;
    bool bRunwayBelow = false;
    bool bTrackingBrake = false;
    bool bReportedPeak = false;
    bool bReportedFarShore = false;
};
