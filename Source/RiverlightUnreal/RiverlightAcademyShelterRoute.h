#pragma once

#include "CoreMinimal.h"
#include "Containers/ArrayView.h"
#include "GameFramework/Actor.h"
#include "RiverlightAcademyShelterRoute.generated.h"

class ACharacter;
class ARiverlightDojoFighter;
class ARiverlightWaterfrontResident;
class UBoxComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

UCLASS(NotBlueprintable)
class ARiverlightAcademyShelterRoute : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightAcademyShelterRoute();
    virtual void Tick(float DeltaSeconds) override;

    // Spawn at world origin. Assign the three Circle Spar IDs before binding.
    // The existing combat owner owns attacks, targeting, and fighter resets.
    bool BindParticipants(ARiverlightDojoFighter& InPilot, TArrayView<ARiverlightDojoFighter* const> Opponents);
    bool TryInteract(ARiverlightDojoFighter& Interactor, FString& Feedback);
    bool WantsPressure() const;
    bool IsComplete() const;
    int32 GetUnresolvedCount() const;
    FString GetRoutePrompt() const;

    // Call after the combat owner has returned its fighters to their start marks.
    void ResetRoute();

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    enum class EPhase : uint8 { Waiting, Fighting, AwaitingRelease, OpeningGate, Escorting, Complete, Halted };

    struct FParticipant
    {
        TWeakObjectPtr<ARiverlightDojoFighter> Fighter;
        FName Id;
        uint32 ActorId = 0;
        bool bResolved = false;
    };

    void ReadOpponents();
    void BeginGateOpening();
    void RaiseGate(float DeltaSeconds);
    void AdvanceEscort(float DeltaSeconds);
    bool ObserveCrossing(const ACharacter& Walker, const FVector& Previous, float DeltaSeconds, const TCHAR* Event) const;
    void SetGateOpen(bool bOpen);
    void LogRoute(const TCHAR* Event, const FString& Details = FString()) const;

    UPROPERTY() TObjectPtr<UStaticMeshComponent> GateMesh;
    UPROPERTY() TObjectPtr<UBoxComponent> GateBlocker;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> GateSignal;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GateSignalPaint;
    UPROPERTY(Transient) TObjectPtr<ARiverlightWaterfrontResident> Resident;

    TWeakObjectPtr<ARiverlightDojoFighter> Pilot;
    TArray<FParticipant> Participants;
    EPhase Phase = EPhase::Waiting;
    uint32 Trial = 0;
    float EscortSeconds = 0.f;
    float GateRaiseSeconds = 0.f;
    double ResidentWalkCm = 0.0;
    FVector PriorResident = FVector::ZeroVector;
    FVector PriorPilot = FVector::ZeroVector;
    bool bGateOpen = false;
    bool bPlayerCrossed = false;
    bool bResidentCrossed = false;
    bool bResidentArrived = false;
};
