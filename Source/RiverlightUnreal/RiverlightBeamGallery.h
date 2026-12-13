#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightBeamGallery.generated.h"

class ACharacter;
class APlayerController;
class ARiverlightBeamGalleryScene;
class ARiverlightEquipmentDrill;

UCLASS()
class ARiverlightBeamGallery : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightBeamGallery();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    void SetJournal(ARiverlightEquipmentDrill* InJournal);
    bool IsAtControls(const ACharacter& Visitor) const;
    bool IsNearGallery(const ACharacter& Visitor) const;
    FString BeginBeam(APlayerController& Player);
    void ReleaseBeam(APlayerController& Player, const TCHAR* Reason = TEXT("release"));
    FString ToggleShutter(APlayerController& Player);
    bool ResetAtControls(APlayerController& Player);
    FVector GetAimPoint(const APlayerController& Player) const;
    FString GetHint() const;
    FString GetReadout() const;

private:
    FHitResult Trace(const APlayerController& Player) const;
    bool CanUse(const APlayerController& Player) const;
    void StopBeam(const TCHAR* Reason);
    void TransferEnergy(APlayerController& Player, double DeltaSeconds);
    void RecordLesson();
    void LogInput(const APlayerController& Player, const TCHAR* Action, const TCHAR* Verb,
        bool bAccepted, const TCHAR* Reason) const;
    void Log(const TCHAR* Event, const FString& Detail = FString()) const;

    UPROPERTY() TObjectPtr<ARiverlightBeamGalleryScene> Scene;
    UPROPERTY() TObjectPtr<ARiverlightEquipmentDrill> Journal;
    TWeakObjectPtr<APlayerController> Operator;
    int32 Trial = 1;
    int32 Shot = 0;
    double Charge = 0.0;
    double Emitted = 0.0;
    double Restored = 0.0;
    double ShutterEnergy = 0.0;
    double ShieldLeft = 0.0;
    double ReceiverEnergy = 0.0;
    double Lost = 0.0;
    double RechargeDelay = 0.0;
    double NextSample = 0.0;
    FName LastSurface;
    bool bOpen = false;
    bool bHeld = false;
    bool bRecorded = false;
    bool bSaveFailed = false;
};
