#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "Engine/TimerHandle.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "RiverlightSparringGame.generated.h"

class ARiverlightDojoFighter;
class ARiverlightSparringCamera;
enum class ERiverlightDojoStrike : uint8;

UENUM()
enum class ESparringPhase : uint8 { Waiting, Live, Review };

USTRUCT()
struct FRiverlightSparringRound
{
    GENERATED_BODY()

    UPROPERTY() int32 RoundId = 0;
    UPROPERTY() int32 Revision = 0;
    UPROPERTY() uint8 SeatMask = 0;
    UPROPERTY() uint8 RematchVotes = 0;
    UPROPERTY() ESparringPhase Phase = ESparringPhase::Waiting;
    UPROPERTY() bool bClinchEnabled = false;
};

USTRUCT()
struct FRiverlightSparringImpact
{
    GENERATED_BODY()

    UPROPERTY() int32 Serial = 0;
    UPROPERTY() int32 RoundId = 0;
    UPROPERTY() int32 ReceiverHealth = 0;
    UPROPERTY() uint8 StrikerSeat = 0;
    UPROPERTY() uint8 Move = 0;
    UPROPERTY() bool bBlocked = false;
    UPROPERTY() FVector_NetQuantize Point;
    UPROPERTY() double ServerSeconds = 0.0;
};

UCLASS()
class ARiverlightSparringState : public AGameStateBase
{
    GENERATED_BODY()

public:
    ARiverlightSparringState();
    virtual void BeginPlay() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    static const TCHAR* SeatName(int32 Seat);
    static const TCHAR* PhaseName(ESparringPhase Phase);
    static int32 CountSeats(uint8 SeatMask);
    const FRiverlightSparringRound& GetRound() const { return Round; }
    const FRiverlightSparringImpact* GetLatestImpact() const;
    ARiverlightDojoFighter* GetFighter(int32 Seat) const;

private:
    friend class ARiverlightSparringGameMode;

    void PublishRound(const TCHAR* Reason);
    void PublishImpact(int32 StrikerSeat, ERiverlightDojoStrike Move, bool bBlocked,
        int32 ReceiverHealth, const FVector& Point);
    void LogRound(const TCHAR* Event, const TCHAR* Reason) const;
    static void LogImpact(const TCHAR* Event, const FRiverlightSparringImpact& Impact);

    UFUNCTION() void OnRep_Round();
    UFUNCTION() void OnRep_Impacts();

    UPROPERTY(ReplicatedUsing=OnRep_Round) FRiverlightSparringRound Round;
    UPROPERTY(ReplicatedUsing=OnRep_Impacts) TArray<FRiverlightSparringImpact> Impacts;
    UPROPERTY(Replicated) TObjectPtr<ARiverlightDojoFighter> HarborFighter;
    UPROPERTY(Replicated) TObjectPtr<ARiverlightDojoFighter> RidgeFighter;

    int32 NextImpactSerial = 0;
    int32 LastSeenImpact = 0;
};

UCLASS()
class ARiverlightSparringController : public APlayerController
{
    GENERATED_BODY()

public:
    ARiverlightSparringController();
    virtual void SetupInputComponent() override;
    virtual void FlushPressedKeys() override;
    virtual void PlayerTick(float DeltaTime) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    int32 GetSparringSeat() const { return Seat; }

private:
    friend class ARiverlightSparringGameMode;
    enum class EAction : uint8 { Jab, Kick, GuardOn, GuardOff, Jump, Rematch, Clinch };
    static const TCHAR* ActionName(EAction Action);

    void SetForward(float Value);
    void SetRight(float Value);
    void Jab();
    void Kick();
    void Clinch();
    void GuardOn();
    void GuardOff();
    void ToggleGuard();
    void Jump();
    void Rematch();
    void SendAction(EAction Action);
    void UpdateLocalCamera(const ARiverlightSparringState& State);

    UFUNCTION(Server, Unreliable) void ServerAxes(float Forward, float Right, int32 ExpectedRound, int32 InputSerial);
    UFUNCTION(Server, Reliable) void ServerAction(uint8 Action, int32 ExpectedRound);

    UPROPERTY(Replicated) int32 Seat = INDEX_NONE;
    UPROPERTY() TObjectPtr<ARiverlightSparringCamera> LocalCamera;

    float ForwardInput = 0.0f;
    float RightInput = 0.0f;
    float SentForward = 0.0f;
    float SentRight = 0.0f;
    int32 SentRound = INDEX_NONE;
    int32 NextInputSerial = 0;
    int32 LastReceivedSerial = 0;
    double NextSend = 0.0;
    double NextChangedSend = 0.0;
    double LastAxesReceived = -1.0;
    double LastAttackReceived = -1.0;
    FVector2f AppliedAxes = FVector2f::ZeroVector;
    bool bLoggedReady = false;
    bool bGuardHeld = false;
    bool bGuardLatched = false;
};

UCLASS()
class ARiverlightSparringGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ARiverlightSparringGameMode();
    virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
    virtual FString InitNewPlayer(APlayerController* Player, const FUniqueNetIdRepl& UniqueId,
        const FString& Options, const FString& Portal = TEXT("")) override;
    virtual void PostLogin(APlayerController* NewPlayer) override;
    virtual void Logout(AController* Exiting) override;

    void NotifyFighterContact(ARiverlightDojoFighter& Striker, ARiverlightDojoFighter& Receiver,
        ERiverlightDojoStrike Move, bool bBlocked, const FVector& Point);
    void NotifyClinchLanded(ARiverlightDojoFighter& Striker, ARiverlightDojoFighter& Receiver, const FVector& Point);
    void NotifyFighterRecovered(ARiverlightDojoFighter& Fighter);

private:
    friend class ARiverlightSparringController;
    using EAction = ARiverlightSparringController::EAction;

    ARiverlightSparringController* GetSeat(int32 Seat) const;
    bool OwnsSeat(const ARiverlightSparringController& Player) const;
    int32 SeatForFighter(const ARiverlightDojoFighter& Fighter) const;
    void StartRound(const TCHAR* Reason);
    void ClearInput(ARiverlightSparringController& Player);
    void AcceptAxes(ARiverlightSparringController& Player, float Forward, float Right, int32 ExpectedRound, int32 InputSerial);
    void AcceptAction(ARiverlightSparringController& Player, EAction Action, int32 ExpectedRound);
    void RejectAction(const ARiverlightSparringController& Player, EAction Action, const TCHAR* Reason) const;

    UPROPERTY() TObjectPtr<ARiverlightSparringController> HarborPlayer;
    UPROPERTY() TObjectPtr<ARiverlightSparringController> RidgePlayer;
    FTimerHandle ShutdownTimer;
    bool bClinchEnabled = false;
    bool bHeadlessAuthority = false;
    bool bHadTwoPlayers = false;
};
