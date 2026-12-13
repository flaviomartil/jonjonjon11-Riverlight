#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightRisingLesson.generated.h"

class ARiverlightCounterCourt;
class ARiverlightDojoFighter;
class ARiverlightEquipmentDrill;
enum class ERiverlightDojoStrike : uint8;

UCLASS()
class ARiverlightRisingLesson : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightRisingLesson();
    virtual void Tick(float DeltaSeconds) override;

    void Bind(ARiverlightDojoFighter& Trainee, ARiverlightDojoFighter& Partner,
        ARiverlightEquipmentDrill* Journal, ARiverlightCounterCourt* Court);
    FString RequestTrial(ARiverlightDojoFighter& Trainee);
    bool RouteCrouch(ARiverlightDojoFighter& Trainee, bool bHeld);
    bool RouteRisingStrike(ARiverlightDojoFighter& Trainee);
    void ObserveContact(ARiverlightDojoFighter& Striker, ARiverlightDojoFighter& Target,
        ERiverlightDojoStrike Move, bool bBlocked);
    void ObserveRecovery(ARiverlightDojoFighter& Fighter);
    void ResetLesson();
    bool IsEngaged() const;
    FString GetPrompt() const;

private:
    enum class EStage : uint8 { Idle, Settle, Threat, Opening, Strike, Recover, Retry, Complete };

    void BeginTrial();
    void TickThreat(double Now);
    void TickRecovery(double Now);
    void Retry(const TCHAR* Reason, const TCHAR* Prompt);
    void Log(const TCHAR* Event, const FString& Details = FString()) const;

    UPROPERTY() TObjectPtr<ARiverlightDojoFighter> Student;
    UPROPERTY() TObjectPtr<ARiverlightDojoFighter> Rival;
    UPROPERTY() TObjectPtr<ARiverlightEquipmentDrill> RecordKeeper;
    UPROPERTY() TObjectPtr<ARiverlightCounterCourt> Markers;

    EStage Stage = EStage::Idle;
    int32 Attempt = 0;
    int32 LowFrames = 0;
    double StageAt = 0.0;
    double ThreatAt = 0.0;
    double AirborneAt = 0.0;
    double NextAirSampleAt = 0.0;
    double MaxLowTopCm = 0.0;
    double PeakRivalZ = 0.0;
    FVector RivalContactLocation = FVector::ZeroVector;
    bool bComparisonTrial = false;
    bool bStandingReference = false;
    bool bLowThroughout = false;
    bool bCrouchHeld = false;
    bool bReleaseAfterSweep = false;
    bool bAirborne = false;
    bool bLanded = false;
    bool bRivalRecovered = false;
    FString RetryPrompt;
};
