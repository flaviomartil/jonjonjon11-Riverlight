#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "RiverlightSharedEarthTravel.h"
#include "RiverlightWatchState.generated.h"

class APlayerController;
class UMaterialInstanceDynamic;
class USceneComponent;
class UStaticMeshComponent;

UENUM()
enum class ERiverlightWatchPhase : uint8
{
    Waiting,
    Approaching,
    Locked,
    PulseTransit,
    Diverted,
    Failed
};

USTRUCT()
struct FRiverlightWatchSnapshot
{
    GENERATED_BODY()

    UPROPERTY() ERiverlightWatchPhase Phase = ERiverlightWatchPhase::Waiting;
    UPROPERTY() int32 Round = 0;
    UPROPERTY() int32 Sequence = 0;
    UPROPERTY() int32 Connected = 0;
    UPROPERTY() double StartedAt = 0.0;
    UPROPERTY() double ImpactAt = 0.0;
    UPROPERTY() double LockExpiresAt = 0.0;
    UPROPERTY() double PulseStartedAt = 0.0;
    UPROPERTY() double PulseArrivesAt = 0.0;
    UPROPERTY() FVector Intercept = FVector::ZeroVector;
    UPROPERTY() FString Surveyor;
    UPROPERTY() FString Interceptor;
    UPROPERTY() FRiverlightSharedWatchView SharedWatch;
};

UCLASS()
class ARiverlightWatchState : public AGameStateBase
{
    GENERATED_BODY()

public:
    ARiverlightWatchState();
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    FString TrySurvey(APlayerController& Player, int32 ExpectedSequence = INDEX_NONE);
    FString TryIntercept(APlayerController& Player, int32 ExpectedSequence = INDEX_NONE);
    void NotifyPlayerJoined(APlayerController& Player);
    void NotifyPlayerLeft(APlayerController& Player);

    friend class ARiverlightWatchGameMode;
    const FRiverlightSharedWatchView& GetSharedWatch() const { return Snapshot.SharedWatch; }
    bool IsWatchActive() const { return bWatchActive; }
    ERiverlightWatchPhase GetPhase() const { return Snapshot.Phase; }
    int32 GetRoundId() const { return Snapshot.Round; }
    int32 GetSequence() const { return Snapshot.Sequence; }
    int32 GetConnectedPlayers() const { return Snapshot.Connected; }
    FString GetWatchStatus() const;
    FString GetWatchReadout() const;
    FVector GetThreatPosition() const;
    FVector GetPulsePosition() const;
    bool IsThreatActive() const;
    bool IsPulseActive() const;

protected:
    virtual void BeginPlay() override;

private:
    UFUNCTION() void OnRep_WatchSnapshot();

    using FWatchRoster = TMap<FString, APlayerController*>;
    FWatchRoster GatherRoster() const;
    void RefreshRoster(double Now);
    void AdvanceEncounter(double Now);
    void ChangePhase(ERiverlightWatchPhase Phase, const TCHAR* Reason);
    void ReleaseLock(const TCHAR* Reason);
    FString TryAction(APlayerController& Player, int32 ExpectedSequence, bool bIntercept);
    FString ReportDecision(const APlayerController& Player, const TCHAR* Action, bool bAccepted,
        const TCHAR* Reason, FString Feedback) const;
    void LogSnapshot(const TCHAR* Event, const FString& Details = FString()) const;
    void InitializeCheckpoint();
    void SaveCheckpoint();
    void LogCheckpoint(const TCHAR* Event) const;
    FVector ApproachPosition(double AtTime) const;
    void PresentEncounter();

    UPROPERTY(ReplicatedUsing = OnRep_WatchSnapshot) FRiverlightWatchSnapshot Snapshot;
    UPROPERTY() TObjectPtr<USceneComponent> RockRoot;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> RockBody;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> RockLobe;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> TrackTrail;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> PulseBody;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> PulseTrail;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> TrackTint;

    TSet<TWeakObjectPtr<APlayerController>> Departed;
    FString CheckpointSlot;
    double NextRosterSync = 0.0;
    bool bWatchActive = false;
    bool bShowingDiversion = false;
    bool bCanWriteCheckpoint = false;
};
