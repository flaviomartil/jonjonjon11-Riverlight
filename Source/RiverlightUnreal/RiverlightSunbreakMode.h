#pragma once

#include "RiverlightGameMode.h"
#include "RiverlightSunbreakTrial.h"
#include "RiverlightSunbreakMode.generated.h"

class ARiverlightRealmTransit;
class UCanvas;
class UStaticMeshComponent;
class UTextRenderComponent;

UCLASS()
class ARiverlightSunbreakPilot : public ARiverlightSurveyor
{
    GENERATED_BODY()

public:
    ARiverlightSunbreakPilot();
    virtual void BeginPlay() override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    virtual void Tick(float Seconds) override;

    const FRiverlightSunbreakTrial& GetTrial() const { return Trial; }
    double GetRaceSpeed() const { return Speed; }
    FString GetLocalPrompt() const;
    static FVector BoardwalkArrival();
    void SetRealmRoute(const FVector& Origin, ARiverlightRealmTransit& Route);

private:
    void Confirm();
    void ResetVehicle();
    void TravelBack();
    void MouseYaw(float Value);
    void MousePitch(float Value);
    void SetVehicle(bool bEnabled);
    void ExitRace();
    void Drive(float Seconds, double Throttle, double Turn, double Brake);
    void ShowCheckpoint();

    FRiverlightSunbreakTrial Trial;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> VehicleRoot;
    UPROPERTY(Transient) TObjectPtr<UTextRenderComponent> Checkpoint;
    double Speed = 0.0;
    double SteeringYaw = 0.0;
    FVector Drift = FVector::ZeroVector;
    FVector RealmOrigin = FVector::ZeroVector;
    TWeakObjectPtr<ARiverlightRealmTransit> RealmRoute;
};

void DrawRiverlightSunbreakHUD(AHUD& HUD, const UCanvas& Canvas, const ARiverlightSunbreakPilot& Pilot);

namespace RiverlightSunbreakArt
{
    AActor* BuildBay(UWorld& World, const FVector& Origin, TArray<TWeakObjectPtr<AActor>>& OutEnvironment);
    void SetRealmEnvironment(const TArray<TWeakObjectPtr<AActor>>& Environment, bool bEnabled);
}

UCLASS()
class ARiverlightSunbreakHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
};

UCLASS()
class RIVERLIGHTUNREAL_API ARiverlightSunbreakMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ARiverlightSunbreakMode();
    virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
    virtual void RestartPlayer(AController* Player) override;

private:
    void BuildBay();
};
