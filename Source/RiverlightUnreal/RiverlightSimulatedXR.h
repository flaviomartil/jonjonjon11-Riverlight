#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RiverlightSimulatedXR.generated.h"

class USceneComponent;

// Desktop pose simulation. The caller supplies the head pose and desktop input.
UCLASS(Transient)
class URiverlightSimulatedXR : public UActorComponent
{
    GENERATED_BODY()

public:
    URiverlightSimulatedXR();

    bool Initialize(USceneComponent& TrackingRoot);
    void SetRigVisible(bool bVisible);
    void SetHandHeld(bool bRight, bool bHeld);
    bool IsRigVisible() const { return bRigVisible; }
    bool TryGetHandTransform(bool bRight, FTransform& OutWorldTransform) const;

    virtual void TickComponent(float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

protected:
    virtual void OnComponentDestroyed(bool bDestroyingHierarchy) override;

private:
    void ApplyHandPoses();

    UPROPERTY(Transient) TObjectPtr<USceneComponent> LeftGrip;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> RightGrip;

    float LeftExtension = 0.0f;
    float RightExtension = 0.0f;
    bool bLeftHeld = false;
    bool bRightHeld = false;
    bool bRigVisible = false;
};
