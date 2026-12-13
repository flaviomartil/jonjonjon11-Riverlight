#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightContactEffect.h"
#include "RiverlightLunarCombat.generated.h"

class ARiverlightDojoFighter;
class USoundBase;
enum class ERiverlightDojoStrike : uint8;
class ARiverlightLunarPursuitTerrain;
class ARiverlightSkyCombat;
class ARiverlightWatchController;

UCLASS()
class ARiverlightLunarCombat : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightLunarCombat();
    static bool IsEnabled(const UWorld& World);
    static bool IsPursuitEnabled(const UWorld& World);

    void BindCourt(const FVector& FloorOrigin, bool bPersonalPractice = false);
    void SetSurfacePilot(ARiverlightDojoFighter& Fighter);
    void BeginNewPursuitVisit();
    void LeaveSurface();
    void Start(ARiverlightWatchController& Player);
    void Reset(ARiverlightWatchController& Player);
    bool IsActiveFor(const ARiverlightWatchController& Player) const;
    bool CanFlyFromBase(const ARiverlightWatchController& Player) const;
    bool HasCompleted() const { return bCompleted; }
    bool IsPursuit() const { return bRegionalPursuit; }
    ARiverlightDojoFighter* GetGroundRival() const { return GroundRival; }
    ARiverlightSkyCombat* GetSkyCombat() const { return SkyCombat; }

    void NotifyGroundContact(ARiverlightDojoFighter& Striker, ARiverlightDojoFighter& Receiver,
        ERiverlightDojoStrike Move, const FVector& Point, const FVector& Direction, bool bBlocked);

    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float DeltaSeconds) override;

private:
    void StartPursuit(ARiverlightWatchController& Player);
    void ResetPursuit(ARiverlightWatchController& Player);
    void TickPursuit(ARiverlightWatchController& Player);

    UPROPERTY() TObjectPtr<ARiverlightDojoFighter> Pilot;
    UPROPERTY() TObjectPtr<ARiverlightDojoFighter> GroundRival;
    UPROPERTY() TObjectPtr<ARiverlightSkyCombat> SkyCombat;
    UPROPERTY() TObjectPtr<ARiverlightLunarPursuitTerrain> PursuitTerrain;
    UPROPERTY(Transient) TObjectPtr<USoundBase> GuardCue;
    UPROPERTY(Transient) TObjectPtr<USoundBase> LightCue;
    UPROPERTY(Transient) TObjectPtr<USoundBase> MediumCue;
    FRiverlightContactEffect ContactEffect;
    FVector CourtOrigin = FVector::ZeroVector;
    FVector MoonOrigin = FVector::ZeroVector;
    bool bRegionalPursuit = false;
    bool bPersonalFlightPractice = false;
    bool bActive = false;
    bool bCompleted = false;
    bool bLifted = false;
    bool bLanded = false;
};
