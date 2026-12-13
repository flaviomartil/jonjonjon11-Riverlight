#pragma once

#include "Engine/EngineTypes.h"
#include "PhysicsEngine/PhysicalAnimationComponent.h"
#include "RiverlightKineticImpact.generated.h"

UCLASS()
class URiverlightKineticImpact final : public UPhysicalAnimationComponent
{
    GENERATED_BODY()

public:
    explicit URiverlightKineticImpact(const FObjectInitializer& ObjectInitializer);
    void PlayFinisherReaction(USkeletalMeshComponent& Mesh, const FVector& Away);
    void ClearReaction(const TCHAR* Reason);

    virtual void TickComponent(float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    void LogSkipped(const TCHAR* Reason) const;

    TWeakObjectPtr<USkeletalMeshComponent> ActiveMesh;
    FCollisionResponseContainer PreviousResponses;
    FName PreviousProfile;
    double StartedAt = 0.0;
    double NextSampleAt = 0.0;
    double PeakDisplacementCm = 0.0;
    bool bPreviousOverlap = false;
};
