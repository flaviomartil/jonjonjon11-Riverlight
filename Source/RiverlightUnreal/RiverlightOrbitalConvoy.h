#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "GameFramework/Actor.h"
#include "RiverlightOrbitalConvoy.generated.h"

class UMaterialInstanceDynamic;
class USceneComponent;

UENUM()
enum class ERiverlightEscortPhase : uint8 { Idle, Staging, Holding, Transit, Arrived, Halted };

USTRUCT()
struct FRiverlightOrbitalConvoySnapshot
{
    GENERATED_BODY()

    UPROPERTY() FVector_NetQuantize10 Berth = FVector::ZeroVector;
    UPROPERTY() float LeadOffsetCm = 0.f;
    UPROPERTY() uint8 CrossedMask = 0;
    UPROPERTY() double SimSeconds = 0.0;
    UPROPERTY() ERiverlightEscortPhase Phase = ERiverlightEscortPhase::Idle;
    UPROPERTY() bool bPaused = false;
};

UCLASS()
class ARiverlightOrbitalConvoy : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightOrbitalConvoy();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    void BeginEscort(const FVector& InterceptorBerth);
    void StopEscort();
    void SetEscortPaused(bool bPaused);
    void SetCorridorState(bool bAllThreatsClear, bool bAnyBreach);

    bool IsEscortActive() const { return Frame.Phase != ERiverlightEscortPhase::Idle; }
    bool HasArrived() const { return Frame.Phase == ERiverlightEscortPhase::Arrived; }
    bool WasHalted() const { return Frame.Phase == ERiverlightEscortPhase::Halted; }
    int32 GetEscortedCount() const;
    FString GetEscortStatus() const;
    FVector GetLeadPosition() const;
    FVector GetShuttlePosition(int32 ShuttleIndex) const;

private:
    UFUNCTION() void OnRep_ConvoyFrame();
    void AdvanceEscort(double Seconds);
    void UpdatePresentation();
    void BuildShuttleVisual(int32 ShuttleIndex);
    double GetTravelSpeedCm() const;
    FVector PositionAt(int32 ShuttleIndex, double LeadOffsetCm) const;
    void LogEscort(const TCHAR* Event, const FString& Detail = FString(), double EventSeconds = -1.0) const;

    UPROPERTY() TArray<TObjectPtr<USceneComponent>> ShuttleRoots;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> SignalTints;
    UPROPERTY(ReplicatedUsing=OnRep_ConvoyFrame) FRiverlightOrbitalConvoySnapshot Frame;

    double LeadOffset = 0.0;
    double ReplicaAge = 0.0;
    double NextSample = 0.0;
    double NextReplicaSample = 0.0;
    ERiverlightEscortPhase SignalPhase = ERiverlightEscortPhase::Idle;
    bool bReplicaWasPaused = false;
};
