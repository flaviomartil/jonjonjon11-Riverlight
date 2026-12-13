#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightTidegate.generated.h"

class ACharacter;
class ARiverlightEquipmentDrill;
class ARiverlightTidegateScene;

UENUM()
enum class ERiverlightTidegateStage : uint8
{
    Ready, Filling, Holding, Spilling, Draining, Settling, RepairReady, SaveReady, Complete, Fault
};

USTRUCT()
struct FRiverlightHarborView
{
    GENERATED_BODY()

    // Zero identifies districts without the shared workshop.
    UPROPERTY() int32 Revision = 0;
    UPROPERTY() ERiverlightTidegateStage Stage = ERiverlightTidegateStage::Ready;
    UPROPERTY() bool bHighPreset = false;
    UPROPERTY() bool bLowHeld = false;
    UPROPERTY() bool bBraced = false;
    UPROPERTY() bool bOpen = false;
    UPROPERTY() bool bBothFiled = false;
    UPROPERTY() float UpM = 0.0f;
    UPROPERTY() float DownM = 0.0f;
    UPROPERTY() float Flow = 0.0f;
    UPROPERTY() TArray<FTransform> BrokenPanels;

    FString Prompt(int32 Seat) const;
};

UCLASS()
class ARiverlightTidegate : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightTidegate();
    virtual void Tick(float DeltaSeconds) override;

    bool IsAtControls(const ACharacter& Visitor) const;
    FString Interact(ACharacter& Visitor);
    FString ToggleDepth(ACharacter& Visitor);
    bool ResetAtControls(ACharacter& Visitor);
    FString GetHint() const;
    FString GetReadout() const;
    void SetJournal(ARiverlightEquipmentDrill* InJournal);
    void EnableHarborIncident();
    bool HasHarborIncident() const { return bHarborIncident; }

    static bool IsGroundedAtControls(const ACharacter& Visitor, const FTransform& Workshop);
    void ConfigureSharedHarbor(bool bRestoreProof, TDelegate<bool()> InFileProof);
    FString UseSharedHarbor(ACharacter& Visitor, int32 Seat, bool bDepth, int32 ExpectedRevision);
    void ReadSharedHarbor(FRiverlightHarborView& View) const;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    using EStage = ERiverlightTidegateStage;

    void BeginTest();
    void ReachTestLevel();
    void FinishHold();
    void UpdateSpill();
    void UpdateDrain();
    void SaveProof();
    void InitializeInspectionWalk();
    void SetStage(EStage NextStage);
    void PublishWater();
    void AuditSpillVolume();
    double SelectedDepthM() const;
    double LoadN() const;
    double CapacityN() const;
    const TCHAR* StageLabel() const;
    void LogEvent(const TCHAR* Event, const FString& Details = FString()) const;
    void LogInput(const ACharacter& Visitor, const TCHAR* Action, bool bAccepted, const TCHAR* Reason) const;

    UPROPERTY() TObjectPtr<ARiverlightTidegateScene> Scene;
    UPROPERTY() TObjectPtr<ARiverlightEquipmentDrill> Journal;
    EStage Stage = EStage::Ready;
    int32 Trial = 1;
    int32 Run = 0;
    double StageAge = 0.0;
    double StageStartUpstreamM = 0.0;
    double StageStartDownstreamM = 0.0;
    double UpstreamM = 0.0;
    double DownstreamM = 0.0;
    double FlowM3S = 0.0;
    double SpillInitialM3 = 0.0;
    double SpilledM3 = 0.0;
    double DrainedM3 = 0.0;
    double ConservationErrorM3 = 0.0;
    double NextSpillSample = 0.0;
    bool bHighPreset = false;
    bool bBraced = false;
    bool bLowHeld = false;
    bool bHarborIncident = false;
    bool bSharedHarbor = false;
    bool bRestoreSharedProof = false;
    int32 SharedRevision = 1;
    TDelegate<bool()> FileSharedProof;
};
