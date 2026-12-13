#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightCounterLesson.generated.h"

class ARiverlightCounterCourt;
class ARiverlightDojoFighter;
class ARiverlightEquipmentDrill;
enum class ERiverlightDojoStrike : uint8;

UCLASS()
class ARiverlightCounterLesson : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightCounterLesson();
    virtual void Tick(float DeltaSeconds) override;

    void Bind(ARiverlightDojoFighter& Trainee, ARiverlightDojoFighter& Partner,
        ARiverlightEquipmentDrill* Journal, ARiverlightCounterCourt* Court);
    FString RequestTrial(ARiverlightDojoFighter& Trainee);
    void Slip(ARiverlightDojoFighter& Trainee, int32 Side);
    bool RouteStrike(ARiverlightDojoFighter& Trainee, ERiverlightDojoStrike Move);
    void ObserveContact(ARiverlightDojoFighter& Striker, ARiverlightDojoFighter& Target,
        ERiverlightDojoStrike Move, bool bBlocked);
    void ObserveRecovery(ARiverlightDojoFighter& Fighter);
    void ResetLesson();
    bool IsEngaged() const;
    FString GetPrompt() const;
    void UseAnyaInstructor() { bAnyaInstructor = true; }
    bool HasAnyaInstructor() const { return bAnyaInstructor; }
    int32 GetPasses() const { return Passes; }

private:
    enum class EStage : uint8 { Idle, Settle, Threat, Counter, Recover, Retry, Next, Complete };

    void BeginTrial();
    void Fail(const TCHAR* Reason);
    void Log(const TCHAR* Event, const FString& Details = FString()) const;
    const TCHAR* SideName() const;
    const TCHAR* MoveName() const;

    UPROPERTY() TObjectPtr<ARiverlightDojoFighter> Student;
    UPROPERTY() TObjectPtr<ARiverlightDojoFighter> Rival;
    UPROPERTY() TObjectPtr<ARiverlightEquipmentDrill> RecordKeeper;
    UPROPERTY() TObjectPtr<ARiverlightCounterCourt> Markers;
    EStage Stage = EStage::Idle;
    int32 Attempt = 0;
    int32 Passes = 0;
    int32 Side = -1;
    double StageTime = 0.0;
    double ThreatAt = 0.0;
    FVector LaneOrigin = FVector::ZeroVector;
    FVector LaneEnd = FVector::ZeroVector;
    bool bSlipped = false;
    bool bSlipSettled = false;
    bool bOpeningLogged = false;
    bool bRivalRecovered = false;
    bool bAnyaInstructor = false;
    FString Failure;
};
