#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightWaterfrontScene.h"
#include "RiverlightLiveCourtyard.generated.h"

class ARiverlightDojoFighter;
class ARiverlightPracticeGate;
class ARiverlightEquipmentDrill;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTextRenderComponent;
class URiverlightVRoidAppearance;
enum class ERiverlightDojoStrike : uint8;
enum class ERelayTap : uint8;

UCLASS(NotBlueprintable, Transient)
class ARiverlightLiveCourtyard : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightLiveCourtyard();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    void BuildTideLampService(const ARiverlightEquipmentDrill* Journal);
    bool IsAtTideLampVaultApproach(const ARiverlightDojoFighter& Fighter) const;
    void ObserveTideLampLanding(ARiverlightDojoFighter& Fighter, const FHitResult& Hit, const FVector& MantleNormal);
    bool TryTideLampCalibration(ARiverlightDojoFighter& Fighter, ARiverlightEquipmentDrill* Journal, FString& Message);
    FString GetTideLampClimbHint(const ARiverlightDojoFighter& Fighter) const;
    bool TryTideLampService(ARiverlightDojoFighter& Fighter, ARiverlightEquipmentDrill* Journal, FString& Message);
    bool IsTideLampCombatant(const ARiverlightDojoFighter& Fighter) const;
    bool IsTideLampEncounter(const ARiverlightDojoFighter& Fighter) const;
    bool ToggleTideLampFocus(ARiverlightDojoFighter& Fighter);
    bool AllowsTideLampContact(const ARiverlightDojoFighter& Attacker, const ARiverlightDojoFighter& Defender) const;
    void ResetTideLampRound(ARiverlightDojoFighter& Fighter);
    FString GetTideLampObjective(const ARiverlightDojoFighter& Fighter) const;

    void SetWaterfrontProps(FRiverlightWaterfrontFightProps Props);
    void EnableCollegeMorning() { bCollegeMorning = true; }
    bool IsCollegeMorning() const { return bCollegeMorning; }
    bool IsInResidence(const ARiverlightDojoFighter& Fighter) const;
    FString GetResidencePrompt(const ARiverlightDojoFighter& Fighter) const;
    bool TryCollegeWardrobe(ARiverlightDojoFighter& Fighter, bool bJacket, FString& Message);
    void BindPlayer(ARiverlightDojoFighter& Fighter);
    void InvalidateFreeStrikeInput(const ARiverlightDojoFighter& Fighter);
    FString GetHitBranchPrompt(const ARiverlightDojoFighter& Fighter) const;
    void EnableOrdinarySoloPractice() { bOrdinarySoloPractice = true; }
    bool IsOrdinarySoloPractice() const { return bOrdinarySoloPractice; }
    bool TryCycleRobot(ARiverlightDojoFighter& Fighter, FString& Message);
    const TCHAR* GetRobotName() const { return bHeavyRobot ? TEXT("Bulwark") : TEXT("Needle"); }
    bool IsAcademyClinchShovePractice(const ARiverlightDojoFighter& Fighter) const;
    bool RoutesStandardLandingPalm(const ARiverlightDojoFighter& Fighter) const;
    FString GetStandardLandingPalmCue(const ARiverlightDojoFighter& Fighter) const;
    bool IsSelectedSoloClinchPair(const ARiverlightDojoFighter& Fighter) const;
    bool UsesSelectedRelayTaps(const ARiverlightDojoFighter& Fighter, bool bAllowVault = false) const;
    bool AllowsRunningKickDestination(const ARiverlightDojoFighter& Fighter, const FVector& End) const;
    friend class ARiverlightDojoFighter;
    friend class URiverlightKineticTraversal;
    static const FVector RelayWallRivalPost;
    static const FName RelayWallRivalTag;
    bool IsWallKickoffPair(const ARiverlightDojoFighter& Fighter, const ARiverlightDojoFighter& Rival) const;
    bool TryRelayGroupSweepInput(ARiverlightDojoFighter& Fighter);
    bool AcceptsRelayGuardSweepBlock(const ARiverlightDojoFighter& Fighter, const ARiverlightDojoFighter& Rival);
    float LimitRelayGuardSweepRecoil(const ARiverlightDojoFighter& Rival, uint32 Round,
        const FVector& Direction, float Distance) const;
    bool HasRelayGroupSweepScope(const ARiverlightDojoFighter& Fighter) const;
    uint32 GetRelayGroupSerial() const { return RelayGroupSerial; }
    ARiverlightDojoFighter* GetRelayGroupSlot(int32 Index) const { return RelayRivals[Index].Get(); }
    bool AllowsRelayGroupSweepContact(const ARiverlightDojoFighter& Fighter,
        const ARiverlightDojoFighter& Rival) const;
    bool IsRelayGroupRival(const ARiverlightDojoFighter& Rival) const;
    bool AllowsRelayGroupRivalContact(const ARiverlightDojoFighter& Rival,
        const ARiverlightDojoFighter* Receiver) const;
    bool IsOrdinaryPursuitPair(const ARiverlightDojoFighter& Fighter, const ARiverlightDojoFighter& Rival) const;
    bool AllowsLeverUppercut(const ARiverlightDojoFighter& Fighter, const ARiverlightDojoFighter& Rival) const;
    bool AllowsStandardDefense(const ARiverlightDojoFighter& Fighter, const ARiverlightDojoFighter& Rival) const;
    void StartStandardGuardReturn(ARiverlightDojoFighter& Fighter, const ARiverlightDojoFighter& Rival);
    void RequestPlayerStrike(ARiverlightDojoFighter& Fighter, ERiverlightDojoStrike Move);
    void TryVaultLandingStrike(ARiverlightDojoFighter& Fighter, ARiverlightDojoFighter& Receiver, ERiverlightDojoStrike Move, bool bSelectedTap);
    void PreparePlayerAttack(ARiverlightDojoFighter& Fighter);
    bool TryRelayGroupAction(ARiverlightDojoFighter& Fighter, FString& Feedback);
    bool TryRelayWeightAction(ARiverlightDojoFighter& Fighter, const FVector& Aim, FString& Feedback);
    FString GetRelayWeightCue(const ARiverlightDojoFighter& Fighter) const;
    bool HasRelayGroupRound() const { return bRelayGroupRound; }
    bool IsNearRelayGroupMarker(const ARiverlightDojoFighter& Fighter) const;
    static const FVector RelayGroupMarker;
    bool CanLeaveRelayGroup(ARiverlightDojoFighter& Fighter);
    bool HandleChallengeFocus(ARiverlightDojoFighter& Fighter);
    bool IsLiveChallengeRival(const ARiverlightDojoFighter& Fighter) const;
    bool AllowsIronreedLink(const ARiverlightDojoFighter& Rival, const ARiverlightDojoFighter* Student, bool bStarting) const;
    bool AllowsSelectedRivalStrike(const ARiverlightDojoFighter& Rival, const ARiverlightDojoFighter* Receiver,
        ERiverlightDojoStrike Strike) const;
    bool AllowsRelayStepStrike(const ARiverlightDojoFighter& Fighter, const ARiverlightDojoFighter& Receiver) const;
    FString GetChallengeStatus() const;
    const TCHAR* GetJadeguardDefenseCue() const;
    void ResetPlayer(ARiverlightDojoFighter& Fighter);
    void RecordFighterHit(ARiverlightDojoFighter& Attacker, ARiverlightDojoFighter& Receiver, ERiverlightDojoStrike Strike);
    void ObserveGuidedAirContact(ARiverlightDojoFighter& Attacker, ARiverlightDojoFighter& Receiver,
        ERiverlightDojoStrike Strike, bool bBlocked, bool bLift, bool bAirFollow, bool bGroundFollow);
    bool TryStepElementBench(const ACharacter& Student, int32 Direction)
    {
        return Waterfront.ElementBench.TryStep(Student, Direction);
    }
    bool TryElementBenchNumberKey(const ACharacter& Student, const FKey& Key)
    {
        return Waterfront.ElementBench.TryNumberKey(Student, Key);
    }
    void SetGuidedSparJournal(ARiverlightEquipmentDrill& Journal);
    bool ToggleGuidedSpar(ARiverlightDojoFighter& Fighter);
    FString GetGuidedSparPrompt(const ARiverlightDojoFighter& Fighter) const;
    void ObserveGuidedThrowRecovery(const ARiverlightDojoFighter& Student, const ARiverlightDojoFighter& Receiver);
    void ObserveGuidedManualLanding(const ARiverlightDojoFighter& Student);
    bool IsNearLiveCombatCamera(const ARiverlightDojoFighter& Fighter) const;
    bool IsGuidedSpikeStep(const ARiverlightDojoFighter& Student) const;
    bool AcceptsGuidedGroundFollow(const ARiverlightDojoFighter& Student, const ARiverlightDojoFighter& Rival);
    void ObserveGuidedAirTouchdown(const ARiverlightDojoFighter& Fighter, const FHitResult& Hit);
    int32 GetVisibleRosterCount() const;
    const ARiverlightDojoFighter* GetPlayerTarget() const;

private:
    struct FBout
    {
        TWeakObjectPtr<ARiverlightDojoFighter> Fighters[2];
        TWeakObjectPtr<ARiverlightPracticeGate> Screen;
        FVector Starts[2];
        FVector Center = FVector::ZeroVector;
        double NextAction = 0;
        double GuardUntil = 0;
        double ResetAt = 0;
        double ThrowAt = 0;
        double JumpAt = 0;
        double OpeningThrowDelay = 0;
        int32 Exchanges = 0;
        int32 Lead = 0;
        int32 Retreating = INDEX_NONE;
        int32 Waypoints[2] = {0, 0};
        bool bSpillover = false;
        bool bGripping = false;
        bool bReturning = false;
    };

    void InitializePlayer(ARiverlightDojoFighter& Fighter);
    bool CanUseWardrobe(const ARiverlightDojoFighter& Fighter) const;
    void LoadCollegeWardrobe(ARiverlightDojoFighter& Fighter);
    void ObserveCollegeMorning(const ARiverlightDojoFighter& Fighter);
    void ExecutePlayerStrike(ARiverlightDojoFighter& Fighter, ERiverlightDojoStrike Move,
        const FVector& Direction, bool bKeepTarget = false);
    void PreparePlayerAttack(ARiverlightDojoFighter& Fighter, const FVector& Direction, double MinimumAlignment);
    ARiverlightDojoFighter* FindPracticeTarget(const ARiverlightDojoFighter& Fighter,
        const FVector& Direction, double MinimumAlignment, bool bChallenge) const;
    bool CycleRelayGroupFocus(ARiverlightDojoFighter& Fighter);
    bool CanChangeRelayGroupFocus(const ARiverlightDojoFighter& Fighter) const;
    void UpdateRelayGroup(ARiverlightDojoFighter& Fighter, double Now);
    bool AllowsRelayGroupPlayerTap(const ARiverlightDojoFighter& Fighter,
        const ARiverlightDojoFighter& Receiver) const;
    void BeginRelayRegroup(const ARiverlightDojoFighter& Fighter, const ARiverlightDojoFighter& Rival,
        int32 Slot, uint32 Round, uint32 Attack, double RecoveryRemaining, double ActiveRemaining);
    void FinishRelayGroupThreat(int32 Index, double Now);
    void EndRelayGroup();
    bool ParkRelayVaultRival();
    void UpdateRelayVaultRivalReturn(double Now);
    bool CanRelocateRelayVaultRival(const ARiverlightDojoFighter& Rival) const;
    void SetRelayGroupApproach(int32 Slot);
    static const FVector RelayVaultRivalPost;
    static const FName RelayVaultRivalTag;
    TWeakObjectPtr<ARiverlightDojoFighter> ParkedRelayVaultRival;
    double RelayVaultReturnAt = 0;
    bool bResetParkedRelayVaultRival = false;
    void CreateRelayWeight();
    void ResetRelayWeight();
    void TickRelayWeight(float DeltaSeconds);
    bool CanUseRelayWeight(const ARiverlightDojoFighter& Fighter) const;
    bool FacesRelayWeight(const ARiverlightDojoFighter& Fighter, const FVector& Aim) const;
    bool CanHitWithRelayWeight(const ARiverlightDojoFighter& Fighter) const;
    bool SweepRelayWeight(const FVector& Start, const FVector& End, FHitResult& Hit) const;
    void ResolveRelayWeightContact(const FHitResult& Hit, const FVector& Direction, double Now);
    enum class ERelayWeight : uint8 { Resting, Carried, Windup, Flying, Settling };
    ERelayWeight RelayWeightState = ERelayWeight::Resting;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> RelayWeightVisual;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> RelayWeightDock;
    TWeakObjectPtr<ARiverlightDojoFighter> RelayWeightHolder;
    TWeakObjectPtr<ARiverlightDojoFighter> RelayWeightReceiver;
    FVector RelayWeightAim = FVector::ZeroVector;
    FVector RelayWeightVelocity = FVector::ZeroVector;
    double RelayWeightReleaseAt = 0;
    double RelayWeightPoseEndsAt = 0;
    double RelayWeightReturnsAt = 0;
    bool bRelayWeightGroupRelease = false;
    FString GetRelayGroupStatus() const;
    void StopRelayFeintMontage();
    void ClearRelayPreparation();
    TWeakObjectPtr<ARiverlightDojoFighter> RelayRivals[3];
    TWeakObjectPtr<ARiverlightDojoFighter> RelayAttacker;
    int32 RelayNextAttacker = 0;
    double RelayNextAttackTime = 0;
    double RelayLeadDeadline = 0;
    double RelayLeadBlockedSince = -1;
    bool bRelayLeadDetouring = false;
    int32 RelayActiveSlot = INDEX_NONE;
    int32 RelayApproaching = INDEX_NONE;
    int32 RelayRecovering = INDEX_NONE;
    struct FRelayPreparation
    {
        int32 Slot = INDEX_NONE;
        TWeakObjectPtr<ARiverlightDojoFighter> Victim;
        FVector Bearing = FVector::ZeroVector;
        double CommitAt = 0;
        TWeakObjectPtr<ARiverlightDojoFighter> Rival;
        uint32 Round = 0;
        double FeintEndsAt = 0;
        TWeakObjectPtr<class UAnimMontage> FeintMontage;
    } RelayPreparation;
    double VioletFeintReadyAt = 0;
    struct FRelayRegroup
    {
        struct FFallback
        {
            FVector Origin = FVector::ZeroVector;
            FVector Direction = FVector::ZeroVector;
        } Fallback[3];
        uint32 Round = 0;
        uint32 Attack = 0;
        double Until = 0;
        double FallbackAt = 0;
        bool bReturnTell = false;
    } RelayRegroup;
    double RelayResultUntil = 0;
    bool bRelayGroupRound = false;
    uint32 RelayGroupSerial = 0;
    uint32 RelayScheduledAttack = 0;
    uint32 RelayRewardedAttacks[3] = {};
    FString RelayGroupResult;
    void UpdateChallenge(ARiverlightDojoFighter& Student, double Now);
    bool IsSelectedRivalPair(const ARiverlightDojoFighter& Rival, const ARiverlightDojoFighter& Student) const;
    void UpdateSelectedRival(ARiverlightDojoFighter& Rival, ARiverlightDojoFighter& Student,
        const FVector& Bearing, double Gap, double Now, bool bNeri);
    void ClearSelectedRival();
    bool IsJadeguardBladePair(const ARiverlightDojoFighter& Rival, const ARiverlightDojoFighter& Student) const;
    bool OwnsJadeguardGuard(const ARiverlightDojoFighter& Rival) const;
    bool UpdateJadeguardDefense(ARiverlightDojoFighter& Rival, const ARiverlightDojoFighter& Student,
        const FVector& Bearing, double Gap, double Now);
    void DropJadeguardGuard();
    void ClearJadeguardDefense();
    void ObserveJadeguardContact(const ARiverlightDojoFighter& Striker, ARiverlightDojoFighter& Receiver,
        ERiverlightDojoStrike Strike, bool bBlocked);
    bool CheckTideLampRound(ARiverlightDojoFighter& Student);
    void EndTideLampRound(bool bDisabled);
    void RefreshTideLampSignal(bool bRestored);
    void BuildTideLampClimb(USceneComponent& Root, UStaticMesh& Cube, UMaterialInterface& Alloy,
        UMaterialInterface& Emitter, const ARiverlightEquipmentDrill* Journal);
    void RefreshTideLampCalibration(bool bCalibrated);
    bool HasTideLampDeckSupport(const ARiverlightDojoFighter& Fighter) const;
    void UpdateTideLampReturn(const ARiverlightDojoFighter* Student);
    ARiverlightDojoFighter* SpawnTideLampMachine(const ARiverlightDojoFighter& Student);
    enum class ETideLampState : uint8 { Fault, Engaged, AwaitingRestore, Restored };
    ETideLampState TideLampState = ETideLampState::Fault;
    TWeakObjectPtr<ARiverlightDojoFighter> TideLampMachine;
    TWeakObjectPtr<AActor> TideLampFixture;
    TWeakObjectPtr<UMaterialInstanceDynamic> TideLampSignal;
    TWeakObjectPtr<UTextRenderComponent> TideLampLabel;
    TWeakObjectPtr<UStaticMeshComponent> TideLampDeck;
    TWeakObjectPtr<UMaterialInstanceDynamic> TideLampCalibrationSignal;
    TWeakObjectPtr<UTextRenderComponent> TideLampCalibrationLabel;
    TWeakObjectPtr<ARiverlightDojoFighter> TideLampMantlePilot;
    bool bTideLampCalibrated = false;
    bool bTideLampGuard = false;
    bool bTideLampReturnRequired = false;
    void UpdateBout(FBout& Bout, double Now);
    bool UpdateWaterfrontBout(FBout& Bout, double Now);
    void ResetBout(FBout& Bout, double Now, bool bInitial);
    void ReleasePlayerTarget();
    bool IsStandardLandingPair(const ARiverlightDojoFighter& Fighter, const ARiverlightDojoFighter* Receiver) const;
    bool CanChooseStandardLandingTap(const ARiverlightDojoFighter& Fighter) const;
    void StartSelectedRelayTap(ARiverlightDojoFighter& Fighter, ERelayTap Tap,
        ERiverlightDojoStrike Move, const FVector& Direction);
    void RequestRelayTap(ARiverlightDojoFighter& Fighter, ERelayTap Tap, const FVector& Direction, bool bGuardReturn = false, int32 StepSide = 0);
    void UpdateRelayTapChain(ARiverlightDojoFighter& Fighter);
    void UpdateHitBranch(ARiverlightDojoFighter& Fighter);
    void NoteMovement();

    enum class EGuidedSpar : uint8
    {
        Idle, CircleLeft, CircleRight, Jab, LeftPunch, RoundKick, Clinch,
        AirRise, AirPursuit, AirHook, AirSpike, AirLand, AirGround, AirRetry, SavePending, Complete, AirComplete
    };

    bool IsGuidedSparActive() const;
    bool IsNearGuidedSparFloor(const ARiverlightDojoFighter& Fighter) const;
    void UpdateGuidedSpar(double Now);
    bool IsGuidedAirActive() const;
    void UpdateGuidedAir(double Now, const ARiverlightDojoFighter& Student, ARiverlightDojoFighter& Rival);
    void SetGuidedSparStep(EGuidedSpar Step, const TCHAR* Cause);
    void StopGuidedSpar(const TCHAR* Cause);
    void SaveGuidedSpar();
    bool IsOnGuidedFloor(const ARiverlightDojoFighter& Fighter) const;
    void RetryGuidedFloor(const ARiverlightDojoFighter& Student, const ARiverlightDojoFighter& Rival);
    void ObserveGuidedHit(ERiverlightDojoStrike Strike);

    TWeakObjectPtr<ARiverlightEquipmentDrill> GuidedJournal;
    TWeakObjectPtr<ARiverlightDojoFighter> GuidedRival;
    EGuidedSpar GuidedStep = EGuidedSpar::Idle;
    FVector PreviousGuidedPosition = FVector::ZeroVector;
    double GuidedTurnDegrees = 0;
    double GuidedDeadline = 0;
    double GuidedLinkDeadline = 0;
    bool bGuidedComboLink = false;
    bool bGuidedFormsSavePending = false;
    bool bOrdinarySoloPractice = false;
    bool bHeavyRobot = false;
    TArray<TWeakObjectPtr<ARiverlightPracticeGate>> GuidedStowedScreens;
    double GuidedFloorZ = 0.0;
    bool bGuidedFloorRetry = false;
    bool bGuidedManualLanding = false;
    bool bGuidedAssistedLandingRetry = false;
    int32 GuidedAirPracticeHealth = 0;
    uint32 GuidedAirAttackId = 0;
    double GuidedAirDeadline = 0.0;

    FRiverlightWaterfrontFightProps Waterfront;
    TArray<FBout, TInlineAllocator<4>> Bouts;
    TArray<TWeakObjectPtr<URiverlightVRoidAppearance>, TInlineAllocator<8>> Roster;
    TWeakObjectPtr<ARiverlightDojoFighter> Player;
    TWeakObjectPtr<ARiverlightDojoFighter> PlayerTarget;
    TOptional<FVector> PreviousMorningGround;
    uint8 JacketStyle = 0;
    uint8 ShoeStyle = 0;
    bool bCollegeMorning = false;
    bool bMorningDoorCrossed = false;
    bool bMorningWalkway = false;
    bool bMorningArrived = false;
    struct FSelectedTapChain
    {
        TWeakObjectPtr<ARiverlightDojoFighter> Receiver;
        TArray<ERelayTap, TInlineAllocator<3>> Pending;
        uint32 AttackId = 0;
        uint8 Beat = 0;
        ERelayTap First{};
        ERelayTap Second{};
        ERelayTap Third{};
        double Deadline = 0;
    };
    FSelectedTapChain SelectedTaps;
    TOptional<ERiverlightDojoStrike> BufferedStrike;
    TOptional<ERiverlightDojoStrike> BufferedBranchRequest;
    uint32 BufferedBranchAttackId = 0;
    uint32 ConfirmedBranchAttackId = 0;
    uint32 InvalidatedBranchAttackId = 0;
    TOptional<ERiverlightDojoStrike> ConfirmedStrike;
    TWeakObjectPtr<ARiverlightDojoFighter> ConfirmedReceiver;
    double ConfirmedStrikeUntil = 0.0;
    FVector BufferedStrikeDirection = FVector::ZeroVector;
    double BufferedStrikeExpires = 0;
    double PlayerEngagedUntil = 0;
    struct FSelectedRival
    {
        TWeakObjectPtr<ARiverlightDojoFighter> Pawn;
        FVector AngleOrigin = FVector::ZeroVector;
        FVector AngleSide = FVector::ZeroVector;
        double AngleUntil = -1;
        uint32 KickAttackId = 0;
        FVector RetreatOrigin = FVector::ZeroVector;
        FVector RetreatDirection = FVector::ZeroVector;
        double RetreatUntil = 0;
        double AdvanceSince = -1;
        double PunishAt = 0;
        TWeakObjectPtr<ARiverlightDojoFighter> IronreedStudent;
        uint32 IronreedOpener = 0;
        uint32 IronreedKick = 0;
    } SelectedRival;
    enum class EJadeguardBeat : uint8 { Idle, Plant, Guard, Recover, Open };
    struct FJadeguardDefense
    {
        TWeakObjectPtr<ARiverlightDojoFighter> Rival;
        TWeakObjectPtr<const ARiverlightDojoFighter> Student;
        EJadeguardBeat Beat = EJadeguardBeat::Idle;
        double BeatUntil = 0;
        double NextPlantAt = 0;
        TOptional<uint32> GuardRevision;
    } JadeguardDefense;
    double NextChallengeAction = 0;
    bool bChallengeLive = false;
    FString ChallengeEnd;
    double NextMovementReport = 0;
    int32 ReportedRosterCount = 0;
    bool bPlayerInitialized = false;
    bool bWaterfrontReported = false;
};
