#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightCircleSpar.generated.h"

class ARiverlightDojoFighter;
class UStaticMeshComponent;

UCLASS()
class ARiverlightCircleSpar : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightCircleSpar();
    virtual void Tick(float DeltaSeconds) override;

    bool Bind(ARiverlightDojoFighter& Player, ARiverlightDojoFighter& Front, bool bUseNamedRoster, bool bShelterRoute = false);
    void SwitchTarget();
    void TogglePressure();
    void SetPressureActive(bool bEnabled);
    void Reset();

    ARiverlightDojoFighter* GetSelectedRival() const;
    ARiverlightDojoFighter* GetOtherRival() const;
    ARiverlightDojoFighter* GetFrontRival() const { return FrontRival.Get(); }
    ARiverlightDojoFighter* GetSideRival() const { return SideRival.Get(); }
    ARiverlightDojoFighter* GetJammerRival() const { return JammerRival.Get(); }
    ARiverlightDojoFighter* GetPressureRival() const { return PressureRival.Get(); }
    bool IsPressureActive() const { return bPressureActive; }
    bool UsesNamedRoster() const { return bNamedRoster; }
    const TCHAR* GetRivalName(const ARiverlightDojoFighter& Fighter) const;

protected:
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    ARiverlightDojoFighter* OtherThan(const ARiverlightDojoFighter* Rival) const;
    ARiverlightDojoFighter* FindShelterRival(const ARiverlightDojoFighter* Pivot, bool bIncludePivot) const;
    bool HasShelterStrike(const ARiverlightDojoFighter* Except) const;
    void ResetShelterOpponents();
    void SetMarker(UStaticMeshComponent& Marker, ARiverlightDojoFighter* Rival, double Height);
    void Select(ARiverlightDojoFighter& Rival);
    void BeginTurn(ARiverlightDojoFighter& Rival, double Now);
    void FinishTurn(double Now, const TCHAR* Reason);
    void MoveStandby(ARiverlightDojoFighter& Rival, const FVector& Home) const;

    TWeakObjectPtr<ARiverlightDojoFighter> Student;
    TWeakObjectPtr<ARiverlightDojoFighter> FrontRival;
    TWeakObjectPtr<ARiverlightDojoFighter> SideRival;
    TWeakObjectPtr<ARiverlightDojoFighter> JammerRival;
    TWeakObjectPtr<ARiverlightDojoFighter> SelectedRival;
    TWeakObjectPtr<ARiverlightDojoFighter> PressureRival;
    TWeakObjectPtr<ARiverlightDojoFighter> NextPressureRival;

    UPROPERTY() TObjectPtr<UStaticMeshComponent> FocusMarker;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> PressureMarker;

    FVector TurnOrigin = FVector::ZeroVector;
    double TurnStartedAt = 0.0;
    double NextTurnAt = 0.0;
    double ShelterTargetQueueUntil = 0.0;
    uint32 InitialAttackId = 0;
    uint32 Turn = 0;
    bool bSideResetPending = false;
    bool bShelterResetPending = false;
    bool bPressureActive = false;
    bool bAttackObserved = false;
    bool bNamedRoster = false;
    bool bShelterRoute = false;
};
