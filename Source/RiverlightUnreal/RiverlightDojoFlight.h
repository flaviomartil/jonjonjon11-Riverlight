#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RiverlightDojoFlight.generated.h"

class ARiverlightDojoFighter;

UCLASS()
class URiverlightDojoFlight : public UActorComponent
{
    GENERATED_BODY()

public:
    URiverlightDojoFlight();
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

    bool IsInFlight() const { return bInFlight; }
    bool IsTakingOff() const { return bTakingOff; }
    bool CanStrikeDuringPursuit() const;
    bool IsLanding() const { return bLanding; }
    double GetAirspeedMps() const { return Velocity.Size2D() * 0.01; }
    double GetHeightM() const;
    FString GetStatus() const;

    void SetForward(float Value);
    void SetRight(float Value);
    void SetClimbHeld(bool bHeld);
    void SetDescentHeld(bool bHeld);
    void SetBoostHeld(bool bHeld);
    void SetBrakeHeld(bool bHeld);
    void ConfigureLunarFlight(const FVector& CourtOrigin);
    void ConfigureLunarPursuitFlight(const FVector& MoonOrigin);
    void ToggleFlight();
    void ClearInput();
    void ResetFlight();
    void LogGroundContact(const TCHAR* Move, const ARiverlightDojoFighter& Receiver, int32 Damage, bool bBlocked) const;

private:
    FVector KineticTargetOffset(const ARiverlightDojoFighter& Fighter) const;
    void StepFlight(ARiverlightDojoFighter& Fighter, double StepSeconds);
    void SweepFlight(ARiverlightDojoFighter& Fighter, const FVector& Displacement);
    bool ProbeLandingFloor(const ARiverlightDojoFighter& Fighter) const;
    void SetLandingAssist(bool bEnabled);
    bool TryFinishLanding(ARiverlightDojoFighter& Fighter, const FHitResult& Hit, double ImpactMps);
    void RestoreGroundPresentation(ARiverlightDojoFighter& Fighter);
    void UpdateFlightPresentation(ARiverlightDojoFighter& Fighter, float DeltaSeconds);
    const TCHAR* PhaseName() const;
    void LogFlight(const TCHAR* Event, const FString& Details = FString()) const;

    FVector Velocity = FVector::ZeroVector;
    FVector GroundCameraOffset = FVector::ZeroVector;
    FVector GroundCameraTargetOffset = FVector::ZeroVector;
    FVector LandedPosition = FVector::ZeroVector;
    FVector LunarCourtOrigin = FVector::ZeroVector;
    float GroundArmLength = 0.f;
    float GroundCameraFov = 0.f;
    float Roll = 0.f;
    float Pitch = 0.f;
    float ForwardInput = 0.f;
    float RightInput = 0.f;
    double LaunchFloorZ = 0.0;
    double TakeoffTargetZ = 0.0;
    double FlightSeconds = 0.0;
    double NextSample = 0.0;
    double NextLandingProbe = 0.0;
    double NextCollisionLog = 0.0;
    double BrakeEntryMps = 0.0;
    double BrakeDistanceM = 0.0;
    double BrakeDurationSeconds = 0.0;

    bool bInFlight = false;
    bool bTakingOff = false;
    bool bPursuitFlight = false;
    bool bLanding = false;
    bool bLandingFloorAvailable = false;
    bool bAwaitGroundWalk = false;
    bool bClimbHeld = false;
    bool bDescentHeld = false;
    bool bBoostHeld = false;
    bool bBrakeHeld = false;
    bool bMeasuringBrake = false;
    bool bBoosting = false;
    bool bReportedBoostPeak = false;
    bool bLunarFlight = false;
    bool bLunarPursuit = false;
};
