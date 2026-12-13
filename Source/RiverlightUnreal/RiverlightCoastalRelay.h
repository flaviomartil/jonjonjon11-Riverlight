#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightCoastalRelay.generated.h"

class ACharacter;
class APlayerController;
class UMaterialInstanceDynamic;
class UTextRenderComponent;

UCLASS()
class ARiverlightCoastalRelay : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightCoastalRelay();
    virtual void Tick(float DeltaSeconds) override;

    bool IsAtDeparture(const ACharacter& Character) const;
    FString ConfirmReturn(APlayerController& Player);
    bool HasArrived() const { return Phase == EPhase::Arrived; }
    bool IsCharging() const { return Phase == EPhase::Armed; }
    FVector GetDepartureFloor() const;
    FVector GetArrivalFloor() const;
    FString GetStatus() const;

    FSimpleMulticastDelegate OnArrived;

protected:
    virtual void BeginPlay() override;

private:
    enum class EPhase : uint8 { Idle, Armed, Settling, Arrived };

    void BuildMarkers();
    void RefreshMarker();
    void Cancel(const TCHAR* Reason);
    void RestoreDeparture(ACharacter& Character, APlayerController& Driver) const;
    void LogEvent(const TCHAR* Event, const ACharacter* Character, const FVector& Position,
        int32 Site, const FString& Extra = FString()) const;

    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> DepartureGlow;
    UPROPERTY() TObjectPtr<UTextRenderComponent> DepartureLabel;

    TWeakObjectPtr<ACharacter> Passenger;
    TWeakObjectPtr<APlayerController> Controller;
    FGuid Token;
    FTransform DepartureTransform;
    FRotator DepartureView = FRotator::ZeroRotator;
    EPhase Phase = EPhase::Idle;
    double ArmedAt = 0.0;
    double MovedAt = 0.0;
    uint64 MoveFrame = 0;
    int32 GroundedFrames = 0;
    bool bShownReady = false;
};
