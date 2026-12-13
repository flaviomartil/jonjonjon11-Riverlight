#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightPressureCourt.generated.h"

class UBoxComponent;
class UPrimitiveComponent;
class UStaticMeshComponent;

UCLASS(NotBlueprintable)
class ARiverlightPressureCourt : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightPressureCourt();
    virtual void Tick(float DeltaSeconds) override;

    bool IsPressureReceiver(const UPrimitiveComponent* Component) const;
    bool IsBoltedPressureReceiver(const UPrimitiveComponent* Component) const;
    bool ApplyPressureContact(const FHitResult& Contact, const FVector& Forward, double ImpulseNs,
        uint32 AttackId, uint32 SourceId, double TravelCm, bool bAirborne);

    void ToggleCover();
    bool IsCoverRaised() const { return bCoverRaised; }
    void ResetCourt();

protected:
    virtual void BeginPlay() override;

private:
    struct FMotionObservation
    {
        FVector Origin = FVector::ZeroVector;
        FVector AppliedDirection = FVector::ZeroVector;
        uint32 AttackId = 0;
        uint32 SourceId = 0;
        double Time = 0.0;
        double MaxDistanceCm = 0.0;
        double PeakSpeedMps = 0.0;
        bool bAirborne = false;
        bool bLive = false;
    };

    void PlaceTargets();
    void SetCoverRaised(bool bRaised);
    void ObserveMotion(FMotionObservation& Sample, const UStaticMeshComponent& Body,
        const TCHAR* Receiver, bool bInterrupted) const;

    UPROPERTY() TObjectPtr<UStaticMeshComponent> LooseBody;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> BracedBody;
    UPROPERTY() TObjectPtr<UBoxComponent> Cover;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> CoverFace;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> CoverEmblem;
    FMotionObservation LooseObservation;
    FMotionObservation BracedObservation;
    bool bCoverRaised = false;
};
