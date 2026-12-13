#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightLunarTransfer.h"
#include "RiverlightLunarJourney.generated.h"

class ACharacter;
class ARiverlightOrbitalCraft;
class ARiverlightWatchController;
class UMaterialInstanceDynamic;
class URiverlightLunarDust;
class UStaticMeshComponent;

namespace RiverlightLunarRoute
{
    inline const FVector CruiseView(7000000, -8000000, 900000);
    inline constexpr double GateRadiusCm = 1200.0;
    inline constexpr double GateSpeedMps = 3.0;
    inline constexpr double MinimumBearing = 0.95;
    FVector Approach(const FVector& EarthBerth, bool bToMoon);
    FVector SurveyAnchor();
}

UCLASS()
class ARiverlightLunarJourney : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightLunarJourney();
    void Bind(ARiverlightOrbitalCraft& InCraft, const FVector& InEarthBerth,
        bool bCombatCourt = false, bool bPursuit = false, bool bStartAtMoon = false);
    void InitializeCruiseVisual(const FVector& Origin);
    void SetCruiseVisual(bool bVisible, bool bToMoon, const FRiverlightLunarTransferSample& Sample);
    void RegisterPracticePilot(ACharacter& InPilot);
    void LoadJournal();
    bool UseTransfer(ARiverlightWatchController& Player, ACharacter* GroundPilot);
    bool UseSurfaceInstrument(ARiverlightWatchController& Player);
    void LogSeat(ACharacter& GroundPilot, bool bBoarding);
    bool FileReturn(const ACharacter& GroundPilot);
    bool IsAtMoon() const { return bAtMoon; }
    bool IsInTransit() const { return bTransit; }
    bool HasPendingReturn() const { return bReturned && !bFileComplete; }
    bool HasJournal() const { return bHasSavedSurvey; }
    bool HasCombatJournal() const { return bHasSavedCombat; }
    bool HasPursuitJournal() const { return bHasSavedPursuit; }
    bool HasPursuitFromCurrentVisit() const { return bPursuitCompleted; }
    void MarkCombatCompleted() { bCombatCompleted = true; }
    void MarkPursuitCompleted() { bPursuitCompleted = true; }
    bool HasSurfaceSample() const { return bSurfaceSample; }
    FVector GetLunarWalkAnchor() const;
    FVector GetLunarCourtOrigin() const;
    static FVector GetMoonOrigin();
    static FVector GetMoonBerth();
    const FRiverlightLunarTransferSample& GetTransfer() const { return Reading; }

    virtual void Tick(float DeltaSeconds) override;

private:
    void StepTransit(double Seconds);
    void ObserveSurfaceJump();
    void UpdateDestinationDisk();
    void LogTransfer(const TCHAR* Event) const;

    UPROPERTY() TObjectPtr<ARiverlightOrbitalCraft> Craft;
    UPROPERTY() TObjectPtr<ACharacter> Pilot;
    TWeakObjectPtr<URiverlightLunarDust> SurfaceDust;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> DestinationDisk;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> DiskColor;
    FVector EarthBerth = FVector::ZeroVector;
    FRiverlightLunarTransferSample Reading{};
    double PlaySeconds = 0.0;
    double NextTelemetry = 0.0;
    double JumpStartSeconds = 0.0;
    double JumpStartZ = 0.0;
    double JumpPeakZ = 0.0;
    bool bAtMoon = false;
    bool bDepartedEarth = false;
    bool bTransit = false;
    bool bSurfaceSample = false;
    bool bReturned = false;
    bool bFileComplete = false;
    bool bHasSavedSurvey = false;
    bool bHasSavedCombat = false;
    bool bHasSavedPursuit = false;
    bool bCombatCompleted = false;
    bool bPursuitCompleted = false;
    bool bObservingJump = false;
    bool bArrivalObstructed = false;
};
