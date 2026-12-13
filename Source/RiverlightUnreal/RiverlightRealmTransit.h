#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightRealmTransit.generated.h"

class ACameraActor;
class ACharacter;
class AHUD;
class ARiverlightFlightSurveyor;
class ARiverlightNeonBattleCity;
class ARiverlightPlayerController;
class ARiverlightSkyCombat;
class ARiverlightSunbreakPilot;
class UCanvas;
class USceneComponent;

UCLASS()
class ARiverlightRealmTransit : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightRealmTransit();

    bool BeginOutbound(ARiverlightPlayerController& Player, ARiverlightSkyCombat& Combat);
    bool BeginReturn(ARiverlightPlayerController& Player);
    bool Cancel();
    bool IsInFlight() const { return bInFlight; }
    void DrawStatus(AHUD& HUD, const UCanvas& Canvas) const;

    virtual void Tick(float DeltaSeconds) override;

private:
    bool BuildRoute();
    bool HasLanding(const ACharacter& Pawn, const AActor& Ground) const;
    void StartFlight(ARiverlightPlayerController& Player, bool bOutbound);
    void SetBayLighting(bool bEnabled);
    void FinishFlight();
    void StopPilot(ACharacter& Pilot) const;

    UPROPERTY() TObjectPtr<USceneComponent> RouteRoot;
    UPROPERTY() TObjectPtr<ACameraActor> Camera;
    UPROPERTY() TObjectPtr<AActor> BayScene;
    UPROPERTY() TObjectPtr<ARiverlightSunbreakPilot> BayPilot;
    TWeakObjectPtr<ARiverlightSkyCombat> CityCombat;
    TWeakObjectPtr<ARiverlightNeonBattleCity> City;
    TWeakObjectPtr<ARiverlightFlightSurveyor> CityPilot;
    TWeakObjectPtr<ARiverlightPlayerController> FlightPlayer;
    TArray<TWeakObjectPtr<AActor>> CityEnvironment;
    TArray<TWeakObjectPtr<AActor>> BayEnvironment;
    TArray<TWeakObjectPtr<USceneComponent>> CitySkyComponents;

    FVector CityView = FVector::ZeroVector;
    FVector BayView = FVector::ZeroVector;
    FRotator CityRotation = FRotator::ZeroRotator;
    FRotator BayRotation = FRotator::ZeroRotator;
    double RouteProgress = 0.0;
    double RouteSpeed = 0.0;
    double Lane = 0.0;
    bool bInFlight = false;
    bool bTowardsBay = false;
    bool bCancelling = false;
    bool bBayLighting = false;
};
