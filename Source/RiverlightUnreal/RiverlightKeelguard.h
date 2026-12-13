#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RiverlightKeelguard.generated.h"

class ACharacter;
class UProceduralMeshComponent;
class USkeletalMeshComponent;

// Rigid presentation mounted to the evaluated VRoid body. Combat and locomotion still use the fighter.
UCLASS(NotBlueprintable, Transient)
class URiverlightKeelguard : public UActorComponent
{
    GENERATED_BODY()

public:
    URiverlightKeelguard();

    static URiverlightKeelguard* AttachTo(ACharacter& Character, USkeletalMeshComponent& Body, bool bInitiallyWorn = false);
    void Detach();

    void SetWorn(bool bInWorn);
    bool IsWorn() const { return bWorn; }
    bool IsShowing() const;
    void SetLocalViewPresentation(bool bHideHead, bool bHideBody);

protected:
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
    bool BuildPlates(ACharacter& Character, USkeletalMeshComponent& Body);
    void ApplyPanelVisibility();
    int32 CountVisibleParts() const;

    UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Skin;
    UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Plates;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> WearPanel;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> RightGauntlet;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> RightBoot;
    bool bWorn = false;
    double NextPoseAt = 0.0;
};
