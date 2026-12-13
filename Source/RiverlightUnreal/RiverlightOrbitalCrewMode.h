#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameStateBase.h"
#include "RiverlightOrbitalCrewMode.generated.h"

class ARiverlightOrbitalCraft;
class ARiverlightLunarJourney;
class ARiverlightOrbitalConvoy;
class ARiverlightOrbitalCrewController;
class ARiverlightOrbitalIntercept;
class URiverlightSharedEarthSession;

UENUM()
enum class EOrbitalCrewPhase : uint8 { Waiting, Ready, Flight, Paused, Review };

UENUM()
enum class ELunarCrewStage : uint8
{
    Inactive, EarthDeparture, Outbound, MoonApproach, MoonSurface, MoonDeparture, Inbound, EarthApproach, EarthSurface
};

USTRUCT()
struct FRiverlightOrbitalCrewFrame
{
    GENERATED_BODY()

    UPROPERTY() int32 Sortie = 1;
    UPROPERTY() int32 Revision = 0;
    UPROPERTY() int32 AxesEpoch = 1;
    UPROPERTY() uint8 SeatMask = 0;
    UPROPERTY() uint8 ResetVotes = 0;
    UPROPERTY() uint8 Selected = 0;
    UPROPERTY() uint8 TrackedMask = 0;
    UPROPERTY() uint8 SafeMask = 0;
    UPROPERTY() uint8 BreachMask = 0;
    UPROPERTY() uint8 Escorted = 0;
    UPROPERTY() uint8 ReturnVotes = 0;
    UPROPERTY() EOrbitalCrewPhase Phase = EOrbitalCrewPhase::Waiting;
    UPROPERTY() ELunarCrewStage LunarStage = ELunarCrewStage::Inactive;
    UPROPERTY() uint8 LunarSeats = 0;
    UPROPERTY() uint8 LunarSamples = 0;
    UPROPERTY() uint8 LunarGrounded = 0;
    UPROPERTY() bool bLunarArrivalBlocked = false;
    UPROPERTY() double LunarClock = 0.0;
    UPROPERTY() double LunarClockStart = 0.0;
    UPROPERTY() bool bConvoy = false;

    bool IsLunar() const { return LunarStage != ELunarCrewStage::Inactive; }
    bool IsLunarCruise() const { return LunarStage == ELunarCrewStage::Outbound || LunarStage == ELunarCrewStage::Inbound; }
    double GetLunarPlaySeconds(double ServerTime) const
    {
        return LunarClock + (Phase == EOrbitalCrewPhase::Flight ? FMath::Max(0.0, ServerTime - LunarClockStart) : 0.0);
    }
    UPROPERTY() bool bLargeBody = false;
    UPROPERTY() bool bTracked = false;
    UPROPERTY() bool bCleared = false;
    UPROPERTY() bool bFailed = false;
    UPROPERTY() bool bReturning = false;
    UPROPERTY() double ClearanceM = -1.0;
    UPROPERTY() double RimClearanceM = -1.0;
    UPROPERTY() int32 DeflectionContacts = 0;
    UPROPERTY() FGuid SharedSession;
    UPROPERTY() int32 SharedLeg = 0;
};

UCLASS()
class ARiverlightOrbitalCrewState : public AGameStateBase
{
    GENERATED_BODY()

public:
    ARiverlightOrbitalCrewState();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    const FRiverlightOrbitalCrewFrame& GetCrewFrame() const { return Frame; }
    ARiverlightOrbitalCraft* GetCraft() const { return Craft; }
    ARiverlightOrbitalIntercept* GetMission() const { return GetContact(Frame.Selected); }
    ARiverlightOrbitalIntercept* GetContact(int32 Index) const { return Contacts.IsValidIndex(Index) ? Contacts[Index].Get() : nullptr; }
    int32 GetContactCount() const { return Frame.IsLunar() ? 0 : Frame.bConvoy ? 3 : 1; }
    ARiverlightOrbitalConvoy* GetConvoy() const { return Convoy; }
    static const TCHAR* SeatName(int32 Seat);
    static const TCHAR* ContactName(int32 Index);
    static const TCHAR* PhaseName(EOrbitalCrewPhase Phase);

private:
    friend class ARiverlightOrbitalCrewMode;

    void EnsureScene();
    void Publish(const TCHAR* Event, const FString& Details = FString());
    void Log(const TCHAR* Event, const FString& Details = FString()) const;

    UFUNCTION() void OnRep_Frame();

    UPROPERTY(ReplicatedUsing=OnRep_Frame) FRiverlightOrbitalCrewFrame Frame;
    UPROPERTY(Replicated) TObjectPtr<ARiverlightOrbitalCraft> Craft;
    UPROPERTY(Replicated) TArray<TObjectPtr<ARiverlightOrbitalIntercept>> Contacts;
    UPROPERTY(Replicated) TObjectPtr<ARiverlightOrbitalConvoy> Convoy;

    UPROPERTY() TObjectPtr<ARiverlightLunarJourney> LunarVisual;
    bool bCrewSceneAllowed = true;
    bool bCrewSceneBuilt = false;
};

UCLASS()
class ARiverlightOrbitalCrewMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ARiverlightOrbitalCrewMode();
    virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
    virtual void InitGameState() override;
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId,
        FString& ErrorMessage) override;
    virtual FString InitNewPlayer(APlayerController* NewPlayer, const FUniqueNetIdRepl& UniqueId,
        const FString& Options, const FString& Portal = TEXT("")) override;
    virtual void PostLogin(APlayerController* NewPlayer) override;
    virtual void Logout(AController* Exiting) override;
    virtual void HandleSeamlessTravelPlayer(AController*& Controller) override;
    virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override;

    void ReceiveAxes(ARiverlightOrbitalCrewController& Player, float Forward, float Right, uint8 Holds,
        float Yaw, float Pitch, int32 ExpectedEpoch, int32 Serial);
    void ReceiveAction(ARiverlightOrbitalCrewController& Player, uint8 Action, int32 ExpectedSortie, int32 ExpectedEpoch);

private:
    ARiverlightOrbitalCrewController* SeatOwner(int32 Seat) const;
    bool OwnsSeat(const ARiverlightOrbitalCrewController& Player) const;
    void AttachCrewSeat(ARiverlightOrbitalCrewController& Player, int32 Seat);
    void ActivateCrewSeat(ARiverlightOrbitalCrewController& Player, ARiverlightOrbitalCrewState& State, bool bTravelArrival);
    void ReconcileCrew(ARiverlightOrbitalCrewState& State);
    void SetPaused(ARiverlightOrbitalCrewState& State, bool bPaused);
    void ClearPilotControls(ARiverlightOrbitalCrewState& State);
    void TickLunar(ARiverlightOrbitalCrewState& State);
    void ReceiveLunarAction(ARiverlightOrbitalCrewController& Player, ARiverlightOrbitalCrewState& State,
        uint8 Action, int32 ExpectedEpoch);
    bool SpawnLunarWalker(ARiverlightOrbitalCrewController& Player, bool bMoon);
    void ResetLunarControls(ARiverlightOrbitalCrewState& State);
    void UpdateObjective(ARiverlightOrbitalCrewState& State);
    void UpdateConvoyObjective(ARiverlightOrbitalCrewState& State);
    void StopObjective(ARiverlightOrbitalCrewState& State);
    void ResetReview(ARiverlightOrbitalCrewState& State);
    void RestoreCheckpoint(ARiverlightOrbitalCrewState& State);
    void SaveCheckpoint(ARiverlightOrbitalCrewState& State);
    void VoteReturn(ARiverlightOrbitalCrewController& Player, ARiverlightOrbitalCrewState& State);
    void LogDefense(const FRiverlightOrbitalCrewFrame& Frame, const TCHAR* Event, int32 Seat, const FString& Details) const;
    void Respond(ARiverlightOrbitalCrewState& State, ARiverlightOrbitalCrewController& Controller, const TCHAR* Action,
        const TCHAR* Reason, bool bAccepted, const FString& Feedback = FString()) const;

    UPROPERTY() TObjectPtr<ARiverlightOrbitalCrewController> Pilot;
    UPROPERTY() TObjectPtr<ARiverlightOrbitalCrewController> Systems;
    UPROPERTY() TObjectPtr<ARiverlightOrbitalCrewController> AuthorityObserver;
    UPROPERTY() TObjectPtr<URiverlightSharedEarthSession> Journey;

    FVector2f AppliedAxes = FVector2f::ZeroVector;
    FRotator AppliedAim = FRotator::ZeroRotator;
    double LastAxesReceived = -1.0;
    double LastActionReceived[2] = {-1.0, -1.0};
    int32 LastAxesSerial = 0;
    uint8 AppliedHolds = 0;
    bool bHeadlessAuthority = false;
    bool bHadFullCrew = false;
    bool bCanWriteCheckpoint = false;
    bool bConvoyScenario = false;
    bool bLargeBodyScenario = false;
    bool bLunarRequested = false;
    bool bLunarScenario = false;
    bool bLargeBodyJournalFiled = false;
    FString CheckpointSlot;
    double NextLunarReturnAttempt = 0.0;
    double NextLunarWalkerRetry[2] = {};
    FTimerHandle ExitTimer;
};
