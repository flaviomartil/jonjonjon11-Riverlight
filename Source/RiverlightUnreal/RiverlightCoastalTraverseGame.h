#pragma once

#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "RiverlightCoastalTraverseGame.generated.h"

class ARiverlightCoastalCourier;
class ARiverlightCoastalRelay;
class ARiverlightCoastalTraversePilot;
class ARiverlightWatchController;

UCLASS()
class ARiverlightCoastalTraverseMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ARiverlightCoastalTraverseMode();
    virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
    virtual void PostLogin(APlayerController* NewPlayer) override;

    bool FileJournal();
    bool HasArchivedTraverse() const { return bHasArchivedTraverse; }
    bool HasArchivedCourier() const { return bHasArchivedCourier; }

    void ToggleCourierSeat(ARiverlightWatchController& Player);
    void UseCourierRelay(ARiverlightWatchController& Player);
    bool HandleCourierSurvey(ARiverlightWatchController& Player);
    bool CanExitAfterCourier(const ARiverlightCoastalTraversePilot& Pilot) const;
    void LogCourierReturnWalk(const ARiverlightCoastalTraversePilot& Pilot) const;
    bool IsCourierStudent(const ARiverlightCoastalTraversePilot& Pilot) const;
    const ARiverlightCoastalRelay* GetRelay() const { return Relay.Get(); }
    FString GetCourierStatus() const;

private:
    void CreateCourierStations();
    void DisembarkCourier(ARiverlightWatchController& Player);
    void OnCourierArrived();
    bool FileCourierJournal();
    static void LogJournal(const TCHAR* Event, const class URiverlightAcademyRecord& Record, bool bCourier);

    UPROPERTY() TObjectPtr<ARiverlightCoastalCourier> Courier;
    UPROPERTY() TObjectPtr<ARiverlightCoastalRelay> Relay;
    UPROPERTY(Transient) TObjectPtr<ARiverlightCoastalTraversePilot> SeatedPilot;
    TWeakObjectPtr<ARiverlightCoastalTraversePilot> CourierStudent;
    FVector CourierExit = FVector::ZeroVector;
    bool bCargoRecorded = false;
    bool bHasArchivedTraverse = false;
    bool bHasArchivedCourier = false;
};

UCLASS()
class ARiverlightCoastalTraverseHUD : public AHUD
{
    GENERATED_BODY()

public:
    virtual void DrawHUD() override;
};
