#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "RiverlightWatchGame.generated.h"

class APlayerStart;
class ARiverlightWatchController;
class URiverlightSharedEarthSession;
class ARiverlightLunarCombat;
class ARiverlightSkyCombat;

UCLASS()
class ARiverlightWatchGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ARiverlightWatchGameMode();
    virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
    virtual void InitGameState() override;
    virtual void HandleSeamlessTravelPlayer(AController*& Controller) override;
    virtual void RestartPlayer(AController* NewPlayer) override;
    virtual void Tick(float DeltaSeconds) override;
    int32 GetRegionalSeat(const APlayerController& Player) const;
    void VoteForAcademy(ARiverlightWatchController& Player, const FGuid& Outing, bool bCancel);
    void FileRegionalDiversion();
    virtual void PreLogin(const FString& Options, const FString& Address,
        const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
    virtual FString InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId,
        const FString& Options, const FString& Portal = TEXT("")) override;
    virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
    virtual bool MustSpectate_Implementation(APlayerController* NewPlayerController) const override;
    virtual void PostLogin(APlayerController* NewPlayer) override;
    virtual void Logout(AController* Exiting) override;

private:
    UPROPERTY()
    TObjectPtr<APlayerStart> SurveyReturnStart;

    void AttachRegionalSeat(ARiverlightWatchController& Player, int32 Seat);
    uint8 PlayersAtReturnGate() const;
    void ClearReturnVotes(const TCHAR* Reason);

    UPROPERTY() TObjectPtr<URiverlightSharedEarthSession> RegionalJourney;
    UPROPERTY() TObjectPtr<ARiverlightWatchController> RegionalSeats[2];
    bool bRegionalRequested = false;

    TSet<FName> ActiveCallsigns;
    FTimerHandle EmptyHostTimer;
    bool bHeadlessObserver = false;
    bool bHadFullCrew = false;
};

UCLASS()
class ARiverlightWatchController : public APlayerController
{
    GENERATED_BODY()

public:
    virtual void SetupInputComponent() override;
    virtual void FlushPressedKeys() override;
    virtual void OnUnPossess() override;

    friend class ARiverlightWatchGameMode;
    FName ArrivalCallsign;
    FString GetOperatorFeedback() const;
    void ShowLocalFeedback(const FString& Message);

private:
    void Forward(float Value);
    void Strafe(float Value);
    void LookYaw(float Value);
    void LookPitch(float Value);
    void StickYaw(float Value);
    void StickPitch(float Value);
    void Jump();
    void StopJump();
    void Survey();
    void PreviousSurveySample();
    void TravelEarthSurvey();
    void TravelUpperAir();
    void TravelCoastalTraverse();
    void ApproachCoastalStation();
    void UseCoastalRelay();
    void ToggleCoastalFrameCapture();
    void ToggleFlightMode();
    void ToggleVehicleSeat();
    void ServiceKeelguard();
    void Intercept();
    void LunarKick();
    void BeginLunarGuard();
    void EndLunarGuard();
    void ToggleLunarAirPressure();
    void ClearLunarInput();
    ARiverlightLunarCombat* FindLunarCombat(bool bRequireActive = true) const;
    ARiverlightSkyCombat* FindLunarAirCombat() const;
    void ReturnToAcademy();
    void CancelAcademyVote();
    UFUNCTION(Server, Reliable) void ServerAcademyVote(FGuid Outing, bool bCancel);

    UFUNCTION(Server, Reliable)
    void ServerUseStation(bool bSurvey, int32 ExpectedSequence);

    UFUNCTION(Client, Reliable)
    void ClientStationFeedback(const FString& Message);

    FString Feedback;
    double FeedbackUntil = -1.0;
};

UCLASS()
class ARiverlightWatchHUD : public AHUD
{
    GENERATED_BODY()

public:
    virtual void DrawHUD() override;

private:
    int32 LastDrawnSequence = INDEX_NONE;
    FGuid LastDrawnProof;
};
