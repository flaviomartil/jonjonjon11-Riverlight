#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightPlayground.generated.h"

class ARiverlightWaterfrontResident;
class UStaticMeshComponent;
class UTextRenderComponent;

UENUM()
enum class EPlaygroundPhase : uint8 { Relay, Release, Raising, Escort, Restored };

USTRUCT()
struct FRiverlightPlaygroundView
{
    GENERATED_BODY()

    UPROPERTY() EPlaygroundPhase Phase = EPlaygroundPhase::Relay;
    UPROPERTY() int32 Revision = 1;
    UPROPERTY() float LiftStart = 0;
    UPROPERTY() uint8 Crossed = 0;
    UPROPERTY() bool bTaviArrived = false;
    UPROPERTY() FGuid Proof;
};

UCLASS()
class ARiverlightPlayground : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightPlayground();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    bool IsNearby(const FVector& Position) const;
    const FRiverlightPlaygroundView& GetView() const { return View; }
    FString Hint(int32 Seat, bool bPair) const;
    void Initialize(const FString& MooringSlot, const FString& BeaconSlot);
    void UpdatePair(ACharacter* Defender, ACharacter* Support, bool bDeparting);
    FString Use(ACharacter& Pawn, int32 Seat, bool bPulse, int32 Revision);

private:
    void BuildScene();
    void ApplyView();
    void SetPhase(EPlaygroundPhase Phase);
    void AdvancePulse(float Seconds);
    void TrackCrossing(int32 Seat, const ACharacter& Pawn);
    bool FileProof();
    UFUNCTION(NetMulticast, Unreliable) void PulseImpact(FVector_NetQuantize Position);

    UFUNCTION() void OnRep_View();
    UPROPERTY(ReplicatedUsing=OnRep_View) FRiverlightPlaygroundView View;
    UPROPERTY(Replicated) FVector_NetQuantize RelayPosition;
    UPROPERTY(Replicated) FVector_NetQuantize PulsePosition;
    UPROPERTY(Replicated) bool bPulseFlying = false;
    UPROPERTY() TObjectPtr<ARiverlightWaterfrontResident> Resident;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Gate;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> GateBlocker;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Relay;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Pulse;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Impact;
    UPROPERTY() TObjectPtr<UTextRenderComponent> GateSign;
    TWeakObjectPtr<ACharacter> Pair[2];
    FVector Previous[2];
    bool bGroundedSample[2] = {};
    bool bCrossing[2] = {};
    FString Slots[2];
    bool bFilingStarted = false;
    FGuid PendingProof;
    FVector FlightPosition = FVector::ZeroVector;
    FVector FlightDirection = FVector::ZeroVector;
    double Remaining = 0.0;
    double FireAt = 0.0;
    double ReadyAt = 0.0;
    double ImpactUntil = 0.0;
    double NextBlockedLog = 0.0;
};
