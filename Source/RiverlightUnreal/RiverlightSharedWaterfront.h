#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "RiverlightFieldCampStore.h"
#include "RiverlightGameMode.h"
#include "RiverlightSharedEarthTravel.h"
#include "RiverlightTidegate.h"
#include "RiverlightSharedWaterfront.generated.h"

class ARiverlightWaterfrontResident;
class ARiverlightPlayground;
class ARiverlightWaveBench;
class UTextRenderComponent;
class URiverlightAcademyRecord;

enum class EWaterfrontTarget : uint8 { None, Mira, Tavi, Bench, Workshop };

USTRUCT()
struct FRiverlightWaterfrontProfileView
{
    GENERATED_BODY()

    UPROPERTY() int32 Seat = INDEX_NONE;
    UPROPERTY() bool bBriefed = false;
    UPROPERTY() bool bPairFiled = false;
    UPROPERTY() bool bConvoyDefenseCompleted = false;
    UPROPERTY() bool bLargeBodyDefenseCompleted = false;
    UPROPERTY() double LargeBodyDefenseRimM = 0.0;
    UPROPERTY() int32 LargeBodyDefenseContacts = 0;
    UPROPERTY() uint8 ObservedDepths = 0;
    UPROPERTY() double Shallow = 0.0;
    UPROPERTY() double Deep = 0.0;

    bool IsFiled() const { return Shallow > Deep && Deep > 0.0; }
};

USTRUCT()
struct FRiverlightBerthView
{
    GENERATED_BODY()

    UPROPERTY() int32 Revision = 0;
    UPROPERTY() uint8 Votes = 0;
    UPROPERTY() uint8 LunarVotes = 0;
    UPROPERTY() bool bLargeBody = false;

    const TCHAR* Scenario() const { return bLargeBody ? TEXT("large_body") : TEXT("convoy"); }
};

UCLASS()
class ARiverlightWaterfrontWalker : public ARiverlightSurveyor
{
    GENERATED_BODY()

public:
    ARiverlightWaterfrontWalker();
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    void SetSeat(int32 PlayerSeat, uint8 Style = 0);
    void SetLunarGravity();

private:
    UFUNCTION() void OnRep_Seat();
    UFUNCTION() void OnRep_LunarGravity();
    UPROPERTY(ReplicatedUsing=OnRep_LunarGravity) bool bLunarGravity = false;

    UPROPERTY() TObjectPtr<UTextRenderComponent> Sign;
    UPROPERTY(ReplicatedUsing=OnRep_Seat) int32 Seat = INDEX_NONE;
};

UCLASS()
class ARiverlightSharedWaterfrontState : public AGameStateBase
{
    GENERATED_BODY()

public:
    virtual void BeginPlay() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    EWaterfrontTarget FindTarget(const ACharacter& Visitor) const;
    ARiverlightWaterfrontWalker* GetWalker(int32 Seat) const;
    static const TCHAR* SeatName(int32 Seat);
    bool IsDeck() const;
    bool IsDistrictReady() const;
    bool HasLocalAcademyScene() const { return bLocalAcademyBuilt; }

    UPROPERTY(Replicated) TObjectPtr<ARiverlightPlayground> Playground;
    UPROPERTY(Replicated) TObjectPtr<ARiverlightWaveBench> Bench;
    UPROPERTY(Replicated) TObjectPtr<ARiverlightWaterfrontResident> Mira;
    UPROPERTY(Replicated) TObjectPtr<ARiverlightWaterfrontResident> Tavi;
    UPROPERTY(Replicated) int32 BenchRevision = 0;
    UPROPERTY(ReplicatedUsing=OnRep_Harbor) FRiverlightHarborView Harbor;
    UPROPERTY(ReplicatedUsing=OnRep_Earth) FRiverlightSharedEarthView Earth;
    UPROPERTY(ReplicatedUsing=OnRep_DefenseBerth) bool bDefenseEnabled = false;
    UPROPERTY(ReplicatedUsing=OnRep_DefenseBerth) FRiverlightBerthView Berth;

private:
    friend class ARiverlightSharedWaterfrontMode;
    UFUNCTION() void OnRep_Earth();
    UFUNCTION() void OnRep_DefenseBerth();
    UFUNCTION() void OnRep_Harbor();
    UPROPERTY() TObjectPtr<ARiverlightTidegateScene> HarborPreview;
    UPROPERTY(Replicated) TObjectPtr<ARiverlightWaterfrontWalker> Mooring;
    UPROPERTY(Replicated) TObjectPtr<ARiverlightWaterfrontWalker> Beacon;
    bool bLocalAcademyBuilt = false;
    int32 LoggedSampleRevision = INDEX_NONE;
    int32 LoggedBerthRevision = INDEX_NONE;
};

UCLASS()
class ARiverlightSharedWaterfrontController : public APlayerController
{
    GENERATED_BODY()

public:
    virtual void SetupInputComponent() override;
    virtual void PlayerTick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    const FRiverlightWaterfrontProfileView& GetProfile() const { return Profile; }
    FString GetFeedback() const;
    void UpdateProfile(const FRiverlightWaterfrontProfileView& View);
    UFUNCTION(Client, Reliable) void ClientWaterfrontFeedback(const FString& Message);

private:
    friend class ARiverlightSharedWaterfrontMode;
    void MoveForward(float Value);
    void MoveRight(float Value);
    void LookRight(float Value);
    void LookUp(float Value);
    void Jump();
    void StopJump();
    void Interact();
    void FirePlaygroundPulse();
    void ChangeDepth();
    void SelectAction(bool bDepth);
    void ToggleTravelVote();
    void ToggleWatchVote();
    void CancelWatchVote();
    void SendWatchVote(bool bCancel);
    UFUNCTION(Server, Reliable) void ServerWatchVote(int32 ExpectedLeg, bool bCancel);
    void LeaveLocalHarbor();
    void ToggleBerthVote();
    void ToggleLunarVote();
    void ToggleBerthMission();
    void ToggleCampVote();
    void ClearWorldInputState();

    UFUNCTION(Server, Reliable) void ServerAcademySceneReady(FGuid Session, int32 Leg);
    UFUNCTION(Server, Reliable) void ServerPlayground(bool bPulse, int32 ExpectedRevision);
    UFUNCTION(Server, Reliable) void ServerWardrobe(bool bTrim, int32 ExpectedLeg);
    UFUNCTION(Server, Reliable) void ServerUse(uint8 Target, bool bDepth, int32 ExpectedRevision);
    UFUNCTION(Server, Reliable) void ServerVote(int32 ExpectedLeg);
    UFUNCTION(Server, Reliable) void ServerBerthVote(int32 ExpectedLeg, int32 ExpectedBerthRevision, bool bLunar);
    UFUNCTION(Server, Reliable) void ServerBerthMission(int32 ExpectedLeg, int32 ExpectedBerthRevision);
    UFUNCTION(Server, Reliable) void ServerCampVote(int32 ExpectedLeg, int32 ExpectedSampleRevision, FGuid ExpectedCamp);
    UFUNCTION() void OnRep_Profile();

    UPROPERTY(ReplicatedUsing=OnRep_Profile) FRiverlightWaterfrontProfileView Profile;
    FString Feedback;
    double FeedbackUntil = 0.0;
    double NextSceneReadyRequest = 0.0;
    double LastRequest = -1.0;
    bool bReadyLogged = false;
    int32 LastLocalZone = INDEX_NONE;
    int32 LastArrivalLeg = INDEX_NONE;
    FGuid LastArrivalSession;
    FGuid LoggedCamp;
    FGuid LoggedCampSession;
    int32 LoggedCampSampleRevision = INDEX_NONE;
    bool bPeerSeen = false;
};

UCLASS()
class ARiverlightSharedWaterfrontHUD : public AHUD
{
    GENERATED_BODY()

public:
    virtual void DrawHUD() override;
};

USTRUCT()
struct FRiverlightWaterfrontSeat
{
    GENERATED_BODY()

    UPROPERTY() TObjectPtr<ARiverlightSharedWaterfrontController> Controller;
    UPROPERTY() TObjectPtr<URiverlightAcademyRecord> Journal;
    FString Slot;
    FTransform GroundedArrival;
    bool bHasArrival = false;
    bool bBriefed = false;
    bool bArrivalLogged = false;
    bool bAcademySceneReady = false;
    bool bTryCampRestore = false;
    bool bLogCampArrival = false;
    uint8 ObservedDepths = 0;
    int32 LastZone = INDEX_NONE;
};

UCLASS()
class ARiverlightSharedWaterfrontMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ARiverlightSharedWaterfrontMode();
    virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
    virtual void InitGameState() override;
    virtual void StartPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
    virtual FString InitNewPlayer(APlayerController* NewPlayer, const FUniqueNetIdRepl& UniqueId,
        const FString& Options, const FString& Portal) override;
    virtual void RestartPlayer(AController* NewPlayer) override;
    virtual void HandleSeamlessTravelPlayer(AController*& Controller) override;
    virtual void Logout(AController* Exiting) override;

private:
    friend class ARiverlightSharedWaterfrontController;
    void ConfirmAcademySceneReady(ARiverlightSharedWaterfrontController& Player);
    void Use(ARiverlightSharedWaterfrontController& Player, EWaterfrontTarget Target, bool bDepth, int32 ExpectedRevision);
    void UseWardrobe(ARiverlightSharedWaterfrontController& Player, bool bTrim, int32 ExpectedLeg);
    void UsePlayground(ARiverlightSharedWaterfrontController& Player, bool bPulse, int32 ExpectedRevision);
    void UpdatePlaygroundPair();
    bool BothHarborReadingsFiled() const;
    bool FileHarborProof();
    void PublishHarbor(bool bImmediate);
    void AttachSeat(ARiverlightSharedWaterfrontController& Player, int32 Seat);
    void SendProfile(int32 Seat);
    uint8 PlayersAtBench(const ARiverlightWaveBench& Bench) const;
    void UpdateLunarJournal(ARiverlightSharedWaterfrontState& State);
    double NextLunarJournalAttempt = 0.0;
    void PublishRoster(int32 Seat, ARiverlightWaterfrontWalker* Pawn);
    uint8 PlayersAtGate() const;
    uint8 PlayersAtWatchGate() const;
    void VoteForWatch(ARiverlightSharedWaterfrontController& Player, int32 ExpectedLeg, bool bCancel);
    void ClearWatchVotes(const TCHAR* Reason);
    void CaptureAcademyFlume();
    uint8 PlayersAtBerth() const;
    void VoteForTravel(ARiverlightSharedWaterfrontController& Player, int32 ExpectedLeg);
    void VoteAtBerth(ARiverlightSharedWaterfrontController& Player, int32 ExpectedLeg, int32 ExpectedBerthRevision, bool bLunar);
    void SelectBerthMission(ARiverlightSharedWaterfrontController& Player, int32 ExpectedLeg, int32 ExpectedBerthRevision);
    void ChangeEarthSample(ARiverlightSharedWaterfrontController& Player, bool bPrevious, int32 ExpectedRevision);
    void VoteAtFieldCamp(ARiverlightSharedWaterfrontController& Player, int32 ExpectedLeg, int32 ExpectedSampleRevision,
        const FGuid& ExpectedCamp);
    void UpdateFieldCampVotes();
    void ClearFieldCampVotes(const TCHAR* Reason);
    bool PrepareCampRestore(const FString& Options, FString& ErrorMessage);
    bool FindFieldCampStart(int32 Seat, FTransform& OutStart) const;
    void LogFieldCampArrival(int32 Seat, const ACharacter& Walker);

    UPROPERTY() TArray<FRiverlightWaterfrontSeat> Seats;
    UPROPERTY() TObjectPtr<ARiverlightWaveBench> Bench;
    UPROPERTY() TObjectPtr<ARiverlightWaterfrontResident> Mira;
    UPROPERTY() TObjectPtr<ARiverlightWaterfrontResident> Tavi;
    UPROPERTY() TObjectPtr<URiverlightSharedEarthSession> Journey;
    UPROPERTY() TObjectPtr<ARiverlightTidegate> Workshop;
    FGuid HarborProof;
    bool bSharedHarbor = false;
    bool bWatchReturn = false;
    double NextHarborUpdate = 0.0;
    FRiverlightFieldCamp RestoredCamp;
    FString ProfilePrefix;
    bool bDeck = false;
    int32 WatchingRun = 0;
    uint8 WatchingSeats = 0;
};
