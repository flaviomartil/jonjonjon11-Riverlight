#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightClinchLesson.generated.h"

class ARiverlightCounterCourt;
class ARiverlightDojoFighter;
class ARiverlightEquipmentDrill;

UCLASS()
class ARiverlightClinchLesson : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightClinchLesson();
    virtual void Tick(float DeltaSeconds) override;

    void Bind(ARiverlightDojoFighter& Trainee, ARiverlightDojoFighter& Partner,
        ARiverlightEquipmentDrill* Journal, ARiverlightCounterCourt* Court);
    FString RequestTrial(ARiverlightDojoFighter& Trainee);
    bool RouteClinch(ARiverlightDojoFighter& Trainee);
    void ResetLesson();
    bool IsEngaged() const;
    FString GetPrompt() const;

private:
    enum class EStage : uint8 { Idle, Practice, Retry, JournalPending, Complete };

    void BeginTrial();
    void FileLesson();
    void Log(const TCHAR* Event, const FString& Details = FString()) const;

    UPROPERTY() TObjectPtr<ARiverlightDojoFighter> Student;
    UPROPERTY() TObjectPtr<ARiverlightDojoFighter> Rival;
    UPROPERTY() TObjectPtr<ARiverlightEquipmentDrill> RecordKeeper;
    UPROPERTY() TObjectPtr<ARiverlightCounterCourt> Markers;

    EStage Stage = EStage::Idle;
    int32 Attempt = 0;
    double TrialStartedAt = 0.0;
};
