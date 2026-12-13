#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightAircraftRange.generated.h"

class ARiverlightTrainingAircraft;
class USphereComponent;
class UStaticMeshComponent;

UCLASS()
class ARiverlightAircraftRange : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightAircraftRange();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    void RequestPulse(ARiverlightTrainingAircraft& Aircraft);
    FString GetStatus(const ARiverlightTrainingAircraft& Aircraft) const;
    FVector GetSightPoint(const ARiverlightTrainingAircraft& Aircraft) const;

private:
    void LaunchPulse(ARiverlightTrainingAircraft& Aircraft);
    void AdvancePulse(double DeltaSeconds);
    void RecordLesson();
    void Record(const TCHAR* Event, const FString& Details) const;

    UPROPERTY() TObjectPtr<USphereComponent> Contact;
    UPROPERTY() TObjectPtr<USceneComponent> Pulse;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> BeaconFace;
    UPROPERTY() TWeakObjectPtr<ARiverlightTrainingAircraft> Shooter;

    FTransform GetMuzzle(const ARiverlightTrainingAircraft& Aircraft) const;
    double ChargeEndTime = 0;
    double ReadyTime = 0;
    double TravelSeconds = 0;
    FVector ShotOrigin = FVector::ZeroVector;
    FVector ShotForward = FVector::ForwardVector;
    FString PilotId;
    FString SaveSlot;
    FString Feedback;
    double FeedbackUntil = 0;
    int32 ShotNumber = 0;
    bool bCharging = false;
    bool bFiring = false;
};
