#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RiverlightTrackedHandStrike.h"
#include "RiverlightAcademyView.generated.h"

class ARiverlightDojoFighter;
class UCameraComponent;
class URiverlightSimulatedXR;
class URiverlightTrackedXR;
struct FMinimalViewInfo;

UCLASS()
class URiverlightAcademyView : public UActorComponent
{
    GENERATED_BODY()

public:
    URiverlightAcademyView();
    void Initialize(ARiverlightDojoFighter& Fighter, bool bEnableTrackedHands, bool bRequestHeadset);
    void CycleMode();
    bool TryGetCloseView(float DeltaSeconds, FMinimalViewInfo& OutView);
    bool ApplySimulatedLook(float Yaw, float Pitch);
    void SetSimulatedHand(bool bRight, bool bHeld);
    void ResetSimulatedInput();
    bool IsSimulatedXR() const;
    bool IsStandingXR() const;
    bool HasTrackedHandInput() const { return bTrackedHands; }
    bool UsesSimulatedStrikeInput() const { return bTrackedHands && IsSimulatedXR(); }
    bool StepIntoHandRange();
    FString GetHeadsetStatus() const;
    const TCHAR* GetLabel() const;
    void LogContact(const TCHAR* Move, int32 Damage, bool bBlocked) const;
    virtual void TickComponent(float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

private:
    enum class EViewMode : uint8 { Third, First, SimulatedXR };

    void UpdateHeadTransform();
    void ApplyLocalViewPresentation();
    void SampleTrackedHands(float DeltaSeconds);
    void ResetTrackedHands();
    void LogView(const TCHAR* Event, const FString& Details = FString()) const;
    const TCHAR* GetModeTag() const;

    UPROPERTY(Transient) TObjectPtr<UCameraComponent> Head;
    UPROPERTY(Transient) TObjectPtr<URiverlightSimulatedXR> SimulatedRig;
    UPROPERTY(Transient) TObjectPtr<URiverlightTrackedXR> TrackedRig;
    FRiverlightTrackedHandStrike HandStrikes[2];
    bool bTrackedHands = false;
    bool bAppliedStandingView = false;
    EViewMode Mode = EViewMode::Third;
    FRotator SimulatedLook = FRotator::ZeroRotator;
    double NextPoseAt = 0.0;
    double PoseSampleUntil = 0.0;
};
