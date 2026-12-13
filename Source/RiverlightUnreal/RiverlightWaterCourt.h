#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightWaterCourt.generated.h"

class UBoxComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

UCLASS(NotBlueprintable)
class ARiverlightWaterCourt : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightWaterCourt();
    virtual void Tick(float DeltaSeconds) override;

    bool ApplyWaterContact(const FHitResult& Contact, double OfferedLitres, uint32 AttackId, uint32 SourceId,
        uint32 PacketIndex, double TravelCm, bool bAirborne);

    void ToggleCover();
    bool IsCoverRaised() const { return bCoverRaised; }
    void ResetCourt();
    FString GetReadout() const;

protected:
    virtual void BeginPlay() override;

private:
    void SetCoverRaised(bool bRaised);
    void UpdatePresentation();
    void LogState(const TCHAR* Event, const FString& Details = FString()) const;

    UPROPERTY() TObjectPtr<UBoxComponent> Plate;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> PlateFace;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> WetFilm;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Trickle;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> CatchWater;
    UPROPERTY() TObjectPtr<UBoxComponent> Cover;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> CoverFace;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> CoverBand;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> PlatePaint;

    TSet<uint32> AcceptedPackets;
    uint32 CurrentAttack = 0;
    uint32 CurrentSource = 0;
    double PlateTempC = 0.0;
    double DepositedLitres = 0.0;
    double RetainedLitres = 0.0;
    double RunoffLitres = 0.0;
    double EvaporatedLitres = 0.0;
    double WaterHeatKJ = 0.0;
    double SampleElapsed = 0.0;
    bool bLastAirborne = false;
    bool bCoverRaised = false;
};
