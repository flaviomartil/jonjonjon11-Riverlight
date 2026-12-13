#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RiverlightGameMode.h"
#include "RiverlightDojoFighter.generated.h"

class ARiverlightLiveCourtyard;

class UAnimMontage;
class UAnimSequence;
class UCurveVector;
class URiverlightDojoFlight;
class URiverlightVRoidAppearance;
class URiverlightAcademyView;
class URiverlightKineticImpact;
class URiverlightKineticTraversal;
struct FRiverlightLedgePlantTargets;
class ARiverlightPracticeGate;
class ARiverlightPracticeFord;

UCLASS()
class URiverlightDojoDrive : public UActorComponent
{
    GENERATED_BODY()

public:
    URiverlightDojoDrive();
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
};

enum class ERiverlightDojoStrike : uint8
{
    Jab,
    RoundKick,
    HighSweep,
    RisingHand,
    ClinchThrow,
    AirHand,
    TrackedHand,
    AirFinisher,
    LeftPunch,
    ChargedPunch,
    Hook,
    FrontKick,
    SideKick,
    RelayPalm,
    RelayHeel,
    RelayBladeQuick,
    RelayBladeReturn,
    RelayCheckHand,
    RelayShiftHand,
    RelayLeadLeft,
    RelayLeadRight,
    RelayGuardReturn,
    RelayQuickLeft,
    RelayQuickRight,
    RelayRangeCheck,
    RelayStepHandLeft,
    RelayStepHandRight,
    RelayStepKickLeft,
    RelayStepKickRight,
    RelayTapLowHand,
    RelayTapHighHand,
    RelayTapLowLeg,
    RelayTapHighLeg,
    RelayTapCross,
    RelayTapShin,
    RelayTapDrive,
    RelayTapInside,
    RelayTapSweep,
    RelayTapOutside,
    RelayTapHighHook,
    RelayTapHighHammer,
    RelayTapHighSnap,
    RelayTapHighWheel,
    RelayTapApproach,
    NeriRangeCheck,
    IronreedPlantedHand,
    RelayTapGuardReturn,
    RelayGroupSweep,
    RelayTapRisingPalm,
    RelayTapSideThrust,
    RelayTapRunningKick,
    RelayTapLeverUppercut,
    RelayTapStepHighLeft,
    RelayTapStepHighRight,
    RelayBladeOverhead,
    RelayTapHeelCheck,
    RelayTapLowBackfist,
    IronreedLowStepKick,
    RelayTapLandingHighPalm,
    RelayTapBodyCheck,
    RelayTapArcKick,
    RelayTapGroupCrossPalm,
};

enum class ERiverlightProjectedMove : uint8
{
    Slash,
    Pressure,
    Water
};

struct FRiverlightProjectedRelease
{
    FVector Origin = FVector::ZeroVector;
    FVector Direction = FVector::ForwardVector;
    uint32 AttackId = 0;
    bool bPowered = false;
    ERiverlightProjectedMove Move = ERiverlightProjectedMove::Slash;
};

USTRUCT()
struct FRiverlightSparringFighterSnapshot
{
    GENERATED_BODY()

    UPROPERTY() uint32 Sequence = 0;
    UPROPERTY() uint32 PoseId = 0;
    UPROPERTY() double PoseStartedAt = 0.0;
    UPROPERTY() double FeedbackAt = 0.0;
    UPROPERTY() double ClinchPhaseStartedAt = 0.0;
    UPROPERTY() double ClinchOriginZ = 0.0;
    UPROPERTY() FVector ContactPoint = FVector::ZeroVector;
    UPROPERTY() FString Feedback;
    UPROPERTY() float PoseRate = 1.f;
    UPROPERTY() float PosePosition = 0.f;
    UPROPERTY() uint8 Pose = 0;
    UPROPERTY() uint8 Phase = 0;
    UPROPERTY() int32 Health = 100;
    UPROPERTY() bool bEnabled = false;
    UPROPERTY() bool bRoleAssigned = false;
    UPROPERTY() bool bRival = false;
    UPROPERTY() bool bGuardHeld = false;
    UPROPERTY() bool bContact = false;
    UPROPERTY() bool bBlocked = false;
    UPROPERTY() bool bSuspended = false;
    UPROPERTY() bool bClinchInitiator = false;
};

UCLASS()
class ARiverlightDojoFighter : public ARiverlightSurveyor
{
    GENERATED_BODY()

public:
    ARiverlightDojoFighter();
    virtual void BeginPlay() override;
    virtual void CalcCamera(float DeltaSeconds, FMinimalViewInfo& OutView) override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void PossessedBy(AController* NewController) override;
    virtual void UnPossessed() override;
    void RequestRelayJumpStrike(ERiverlightDojoStrike GroundMove, const FVector& Direction);
    bool CanUseRelayJumpStrike() const;
    bool IsRelayJumpStrikeActive() const;
    bool HasRelayRoundMotion() const;
    bool HasRelayRoundQueuedTarget() const;
    virtual void Jump() override;
    virtual void StopJumping() override;
    virtual void OnJumped_Implementation() override;
    virtual void Landed(const FHitResult& Hit) override;
    virtual void OnMovementModeChanged(EMovementMode PreviousMode, uint8 PreviousCustomMode) override;
    virtual void MoveBlockedBy(const FHitResult& Impact) override;
    virtual void NotifyHit(UPrimitiveComponent* MyComp, AActor* Other, UPrimitiveComponent* OtherComp,
        bool bSelfMoved, FVector HitLocation, FVector HitNormal, FVector NormalImpulse, const FHitResult& Hit) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    void SetOpponent(ARiverlightDojoFighter* Other, bool bPracticeRival);
    void SetLunarCombatStance(ARiverlightDojoFighter* Partner);
    void SetPracticeGate(ARiverlightPracticeGate* Gate);
    void SetPracticeFord(ARiverlightPracticeFord* Ford);
    void EnableLiveCourtyardCombat();
    bool ToggleCourtyardFocus();
    bool HasCourtyardFocus() const;
    FVector GetCourtyardFocusBearing() const;
    bool HasCourtyardPursuit() const { return bCourtyardPursuit; }
    void EnableLaunchPursuit() { bLaunchPursuit = true; }
    void EnableKineticAirCombat();
    void EnableKineticStyleComparison() { bKineticStyleComparison = true; }
    bool IsKineticStyleComparisonEnabled() const { return bKineticStyleComparison; }
    bool IsKineticLongKicksSelected() const { return bKineticLongKicks; }
    void ToggleKineticStyle();
    void TryKineticStyleAttack();
    FString GetKineticStyleHint() const;
    bool IsKineticGuardResponseEnabled() const;
    FString GetKineticGuardResponseHint() const;
    void ClearKineticGuardResponse(const TCHAR* Reason);
    bool TryKineticAirFinisher();
    void EnableAcademyViewModes(bool bTrackedHands, bool bRequestHeadset);
    URiverlightAcademyView* GetAcademyView() const { return AcademyView; }
    bool CanFollowRisingLaunch() const;
    FString GetLaunchPursuitPrompt() const;
    void LogLaunchPursuit(const TCHAR* Event, const FString& Details = FString()) const;
    URiverlightDojoFlight* GetDojoFlight() const { return DojoFlight.Get(); }
    void SetAcademyAirHealth(int32 NewHealth);
    bool GetAcademyVisibleHand(FVector& Out) const;
    bool HasIronreedAppearance() const;
    float SampleKickContactPose(float DeltaSeconds, FVector& OutWorldTarget) const;
    void SetGroundSparId(FName Id);
    void SetGroundSparPracticeHealth(int32 StartingHealth);
    FName GetGroundSparId() const { return GroundSparId; }
    const ARiverlightDojoFighter* GetSparringOpponent() const { return Opponent.Get(); }
    uint32 GetGroundSparAttackId() const { return GroundSparAttackId; }
    bool CompletedNeriCheckMissed(uint32 AttackId, const ARiverlightDojoFighter& Receiver) const;
    bool IsGroundSparTargetAvailable() const;
    const TCHAR* GetGroundSparTargetBlockReason() const;
    bool TrySetGroundSparTarget(ARiverlightDojoFighter& Other);
    void SetGroundSparRivalPressure(bool bEnabled, float WarmupSeconds);
    void EnableCompactStudentStyle();
    void EnableNetworkSparring();
    void SuspendNetworkSparring();
    void SetSparringClinchEnabled(bool bEnabled);
    bool TrySparringClinchAction();
    bool IsSparringClinchInitiator() const { return IsClinchBusy() && bClinchInitiator; }
    bool CanCommitSparringClinch() const;
    bool IsNetworkSparring() const { return bNetworkSparring; }
    bool IsSparringRival() const { return bRival; }
    uint32 GetSparringSequence() const { return SparringSnapshot.Sequence; }
    uint32 GetSparringPoseId() const { return SparringSnapshot.PoseId; }
    const TCHAR* GetSparringPhase() const { return PhaseName(); }
    void ToggleRivalPressure();
    void SetGuard(bool bHeld);
    void SubmitDojoForward(float Value);
    void SubmitDojoRight(float Value);
    void ClearDojoMovement();
    void TryStrike(ERiverlightDojoStrike Strike, FVector FreeSwingDirection = FVector::ZeroVector,
        ARiverlightDojoFighter* ConfirmedBranchReceiver = nullptr);
    bool GetCourtyardBranchSource(const ARiverlightDojoFighter& Receiver, ERiverlightDojoStrike& Strike,
        bool& bCanCancel, ERiverlightDojoStrike Followup = ERiverlightDojoStrike::TrackedHand) const;
    float GetGroundHitReactionRemaining() const;
    bool TryBeginProjectedAttack(ERiverlightProjectedMove Move, const FVector& Direction,
        TFunction<void(const FRiverlightProjectedRelease&)> OnRelease);
    void CancelProjectedAttackWindup(const TCHAR* Reason);
    bool IsProjectedAttackActive() const { return Phase == EPhase::ProjectedAttack; }
    void SetCounterPractice(bool bEnabled);
    bool TryCounterSlip(int32 Side);
    bool TryStandardRetreatInput();
    bool IsStandardRetreatActive() const { return bStandardRetreat; }
    const TCHAR* GetStandardDefenseCue() const;
    void ClearStandardDefenseInput();
    bool TryRelayStickStep(int32 Side);
    bool RequestRelayStepAttack(ERiverlightDojoStrike Move);
    bool RequestRelayVaultAttack(ERiverlightDojoStrike Move);
    bool HasRelayVaultHint() const;
    bool IsCounterSlipActive() const { return Phase == EPhase::CounterSlip; }
    bool IsCounterReady() const;
    ERiverlightDojoStrike GetActiveStrike() const { return ActiveStrike; }
    bool CanBufferCourtyardNeutralStrike() const;
    bool IsCounterStrikeActive() const { return Phase == EPhase::Striking; }
    const TCHAR* GetGroundStrikePhaseCue() const;
    bool DidCounterStrikeLand() const { return bStrikeLanded; }
    bool IsCounterAttackWindowOpen() const;
    bool StartCounterPressureStrike();
    float GetCounterSlipTravelCm() const { return CounterSlipTravel; }
    void SetRisingPractice(bool bEnabled);
    bool SetDojoCrouch(bool bHeld);
    bool TryRisingHandStrike();
    bool StartRisingHighSweep();
    bool IsRisingHighSweepActive() const { return Phase == EPhase::Striking && ActiveStrike == ERiverlightDojoStrike::HighSweep; }
    bool IsRisingHighContactWindowActive() const;
    bool IsRisingHighWindowOpen() const;
    float GetRisingHighClearanceCm() const { return ClosestContactCm; }
    bool IsRisingAirborneReaction() const;
    void SetClinchPractice(bool bEnabled);
    bool TryClinchReach();
    bool TryClinchThrow();
    void TryAcademyClinchShove();
    void TryRelaySideThrow(int8 Side = 1);
    bool IsClinchBusy() const;
    bool HasClinchHold() const;
    bool DidClinchThrowRecover() const { return bClinchThrowRecovered; }
    bool IsClinchReceiverAirborne() const;
    FString GetClinchPrompt() const;
    const TCHAR* GetCourtyardClinchCue() const;
    const TCHAR* GetClinchStepCue() const;
    void SetEquipmentReady(bool bReady) { bEquipmentReady = bReady; }
    void SetFreeTraversal(bool bEnabled) { bFreeTraversal = bEnabled; }
    void EnableKineticTraversal(bool bUseExperimentalPose = true);
    bool GetKineticLedgePlant(FRiverlightLedgePlantTargets& Targets) const;
    void SetKineticWallRunGait(bool bRunning);
    FString GetKineticTraversalHint() const;
    FString GetWallKickoffHint() const;
    bool BeginEquipmentAction(bool bBlade, float Duration);
    bool IsUsingEquipment() const { return Phase == EPhase::Equipment; }
    void ResetDrill(const FVector& Start, const FRotator& Facing);
    bool AllowsMovement() const;
    bool HasRelayBlade() const { return RelayBlade != nullptr; }
    bool SetRelayBladeDrawn(bool bDrawn);
    bool RequestRelayBladeStrike(ERiverlightDojoStrike Input, const FVector& Direction);
    bool CanShowRelayBladeControls() const;
    bool CycleRelayForm();
    bool CanUseRelayTapStance(bool bAllowVault = false) const;
    FString GetRelayGuardSweepCue() const;
    void RevokeRelayGroupSweep() { RelayGroupSweep = {}; }
    bool UsesRelayForm() const;
    bool CanUseRelayForms() const;
    bool TryRelayGuardReturnInput();
    void RequestRelayFormStrike(ERiverlightDojoStrike Input, const FVector& Direction);
    const TCHAR* GetRelayFormHint() const;
    bool UsesStandardStepTaps() const;
    const TCHAR* GetRelayStepHint() const;
    bool HasRelayWeight() const { return bRelayWeightHeld; }

    bool IsGuarding() const { return bGuardHeld && Phase == EPhase::Ready; }
    bool IsPressuring() const { return bPressure; }
    int32 GetHealth() const { return Health; }
    const FString& GetFeedback() const { return Feedback; }
    double GetFeedbackTime() const { return FeedbackTime; }
    FVector GetContactPoint() const { return ContactPoint; }
    bool HasContactFeedback() const { return bContactFeedback; }
    bool WasContactBlocked() const { return bLastBlocked; }

private:
    friend class URiverlightKineticTraversal;
    friend class URiverlightDojoDrive;
    bool KeepsRelayFourBeatReceiver(const ARiverlightDojoFighter& Receiver, uint32 SourceAttackId) const;
    friend class URiverlightDojoFlight;
    friend class ARiverlightLiveCourtyard;
    void ReceiveRelayWeightImpact(const FVector& TravelDirection);
    bool bRelayWeightHeld = false;
    friend class URiverlightAcademyView;

    enum class EPhase : uint8 {
        Ready, Striking, Equipment, Reacting, Down, CounterSlip,
        RelayWeightThrow, ClinchReach, ClinchHeld, ClinchWindup, ClinchReleased, ClinchAir, ClinchLand, ClinchUnwind,
        ProjectedAttack
    };
    enum class EMovementIntent : uint8 { Neutral, Forward, Back, Left, Right };
    enum class EResponseKind : uint8 { Light, Heavy, Guard };
    enum class ESparringPose : uint8 {
        None, Guard, Jab, Kick, Light, Heavy, Back,
        ClinchReach, ClinchGrip, ClinchBrace, ClinchRelease, ClinchFlight, ClinchLand, ClinchEscape
    };

    struct FMotionCheck
    {
        FVector Origin = FVector::ZeroVector;
        FVector Direction = FVector::ZeroVector;
        double StartedAt = 0.0;
        double EntrySpeed = 0.0;
        EMovementIntent From = EMovementIntent::Neutral;
        EMovementIntent To = EMovementIntent::Neutral;
        bool bActive = false;
        bool bNeutralReached = false;
        bool bGuardStop = false;
    };

    struct FCompactSweepFit
    {
        FVector NativePoint = FVector::ZeroVector;
        FVector VisiblePoint = FVector::ZeroVector;
        FVector TargetCenter = FVector::ZeroVector;
        double NativeClearance = 0.0;
        double VisibleClearance = 0.0;
        double TargetRadius = 0.0;
        double TargetHalfHeight = 0.0;
        float Seconds = 0.0f;
        bool bNativeEligible = false;
    };

    void DriveFootwork(float DeltaSeconds);
    void ReadFootwork(float DeltaSeconds);
    void SetFootworkLean(float Pitch, float Roll);
    void ApplyFootworkMeshPose();
    void TickReaction(float DeltaSeconds);
    bool QueueKineticGuardResponse();
    void TickKineticGuardResponse();
    void RecordKineticLedgePlant();
    void UpdateKineticClimbView(const FRotator& View, float DeltaSeconds);
    bool IsKineticGuardResponseGrounded() const;
    void LogKineticGuardResponse(const TCHAR* Event, const FString& Details = FString()) const;
    void FinishReaction();
    void TickDojoCrouch(float DeltaSeconds);
    void TickRisingReaction(float DeltaSeconds);
    void LogRisingStance(const TCHAR* Event) const;
    void LogRisingFlight(const TCHAR* Event) const;
    bool CanUseRisingStance() const;
    bool IsClinchGrounded() const;
    bool HasClinchFacingAndRange() const;
    bool IsSparringClinchAvailable() const;
    void FreezeClinchRootMotion();
    void FinishClinchAction();
    void CancelClinch(const TCHAR* Reason);
    void CancelSparringClinch(const TCHAR* Reason);
    void PublishClinchPhase(const TCHAR* Reason);
    void TickClinch(float DeltaSeconds);
    void TickReplicaClinchPose();
    void ApplyClinchLean(float Seconds, double OriginZ);
    void TickClinchReach(float PriorSeconds, float DeltaSeconds);
    void ReleaseClinchHold(bool bEscaped = false);
    void ResumeClinchPose();
    bool IsAcademyClinchShovePractice() const;
    bool HasMatchingClinchReceiver(EPhase ExpectedPhase) const;
    enum class EClinchStepFinish : uint8 { None, Forward, Right, Left, Shove };
    bool OwnsRelayClinchStepInput() const;
    bool CanMoveRelayClinchPair() const;
    bool TryRelayClinchStep(int32 Side);
    bool BufferClinchStepFinish(EClinchStepFinish Finish);
    void TickRelayClinchStep();
    void ClearRelayClinchStep();
    bool CanStartAcademyClinchShove() const;
    bool CanUseRelaySideThrow(EPhase ReceiverPhase, int8 Side = 1) const;
    bool FindRelaySideThrowLaunch(int8 Side, FVector& Launch) const;
    void TickAcademyClinchShove();
    void LogAcademyClinchShove(const TCHAR* Event) const;
    void LaunchClinchReceiver();
    void ObserveClinchLanding(const FHitResult& Hit);
    void LogClinch(const TCHAR* Event, const FString& Details = FString()) const;
    FString DescribeClinchContact() const;
    FString DescribeClinchFlight() const;
    void LogForm(const TCHAR* Event, const FString& Details = FString()) const;
    void LogReversal(const TCHAR* Event) const;
    void LogStop(const TCHAR* Event) const;
    void LogResponse(const TCHAR* Event) const;
    static const TCHAR* MovementName(EMovementIntent Intent);
    static const TCHAR* ResponseName(EResponseKind Response);
    const TCHAR* PhaseName() const;
    void TickStrike(float DeltaSeconds);
    void TickRelayBladeContact(ARiverlightDojoFighter* Defender, float PriorSeconds);
    bool CanReachWithRelayBlade(const ARiverlightDojoFighter* Defender) const;
    void LowerRelayBlade();
    void ClearRelayBladeLink();
    UPROPERTY(Transient)
    TObjectPtr<USceneComponent> RelayBlade;
    FTransform PreviousRelayBlade = FTransform::Identity;
    uint32 RelayBladeLinkAttack = 0;
    ERiverlightDojoStrike RelayBladeLinkMove = ERiverlightDojoStrike::RelayBladeReturn;
    enum class ERelayForm : uint8 { Standard, Brace, Switchstep };
    ERelayForm RelayForm = ERelayForm::Standard;
    bool bRelayLeftLead = true;
    uint32 RelayFormLinkAttack = 0;
    uint32 RelayKickBranchSource = 0;
    bool bRelayKickBranchRevoked = false;
    struct FRelayGuardReturn
    {
        TWeakObjectPtr<ARiverlightDojoFighter> Sender;
        uint32 AttackId = 0;
        double RecoveredAt = -1;
        double ActionableAt = -1;
        bool bBuffered = false;
    } RelayGuardReturn;
    bool CanReturnRelayGuard() const;
    void TickRelayGuardReturn();
    enum class EStandardDefenseInput : uint8 { None, Return, Left, Right, Retreat };
    struct FStandardDefense
    {
        TWeakObjectPtr<ARiverlightDojoFighter> Rival;
        uint32 AttackId = 0;
        EStandardDefenseInput Input = EStandardDefenseInput::None;
        double ReadyDeadline = -1;
        bool bTimed = false;
    } StandardDefense;
    double GuardPressedAt = -1;
    bool CanUseStandardDefense() const;
    bool CanReachStandardReturn(const ARiverlightDojoFighter& Rival) const;
    bool BufferStandardDefenseStep(int32 Side);
    bool HandleStandardDefenseStrike(ERiverlightDojoStrike Move);
    void TickStandardDefense();
    bool StartCounterSlip(int32 Side, bool bRequireSupportedPath);
    bool CanRouteStandardRetreat() const;
    bool HasClearRelayFormPath(const ARiverlightDojoFighter& Defender, const FVector& Target, float Radius) const;
    bool CanLinkRelayKick(const ARiverlightDojoFighter& Defender, ERiverlightDojoStrike Followup) const;
    bool IsRelayFormReceiver(const ARiverlightDojoFighter* Defender) const;
    void TickProjectedAttack(float DeltaSeconds);
    void EndProjectedAttack(const TCHAR* Reason);
    bool TryTrackedHandStrike(const FVector& From, const FVector& To, double SpeedCmS, bool bRight, const TCHAR* Source);
    bool TryStepIntoTrackedHandRange();
    void TickRival();
    bool HasKineticAirWindow() const;
    bool CanKineticFollowup(ERiverlightDojoStrike Strike) const;
    void TickKineticAirBuffer();
    void LogKineticCombat(const TCHAR* Event, const FString& Details = FString()) const;
    void BeginCompactBackstep(const ARiverlightDojoFighter& Defender);
    void TickCompactBackstep();
    void FinishCompactBackstep(const TCHAR* Reason);
    const URiverlightVRoidAppearance* GetCompactAppearance() const;
    void LogCompactSweep(const TCHAR* Outcome, const ARiverlightDojoFighter& Defender, const FCompactSweepFit& Fit) const;
    void LogCompactReceiver(const ARiverlightDojoFighter& Attacker, const FVector& Point, double SkinDistance) const;
    void TickCounterSlip(float DeltaSeconds);
    void FinishCounterSlip(const TCHAR* Reason);
    void LogCounterSlip(const TCHAR* Event) const;
    void ReceiveStrike(ARiverlightDojoFighter& Attacker, ERiverlightDojoStrike Strike,
        const FVector& Point, float ContactSeconds, double SkinDistance, double VisualError,
        const FVector& SweepDirection = FVector::ZeroVector);
    void PlayPose(UAnimSequence* Sequence, float Rate, float BlendIn, float BlendOut, bool bLoop = false);
    void StopPose(float BlendTime, bool bPublishPose = true);
    bool IsLiveCourtyardPlayer() const { return bLiveCourtyardCombat && IsPlayerControlled(); }
    bool UsesAcademyFootwork() const;
    void RefreshGuardPose();
    void RefreshAcademyGuard();
    void StopAcademyGuard(float BlendTime);
    void SetLocomotionFootIK(bool bEnabled);
    void Record(const FString& Message);
    void ApplyPracticeColor();
    void EnterAcademyFlightPose();
    void ExitAcademyFlightPose();
    void ResetGroundSparExchange();
    void TryUseIronreed(AController* NewController);
    double LogIronreedContact(const FName& VisualBone, const TCHAR* MoveLabel, const TCHAR* SourceBone,
        float ContactSeconds, const FVector& SourceLimb, const FVector& VisualLimb, const FVector& SweepPoint) const;
    void ConfigureSparringWardrobe();
    void PublishSparring(const TCHAR* Reason, const FString& Details = FString());
    void TrackSparringPose(ESparringPose Pose, float Rate, float Position = 0.f);
    void ApplyReplicaPose(uint32 PoseId, ESparringPose Pose, float Rate, double StartedAt, float Position);
    void SampleSparringMotion();
    void LogSparring(const TCHAR* Event, const FString& Details = FString()) const;
    double SparringTime() const;
    ESparringPose IdentifySparringPose(const UAnimSequence* Sequence) const;
    static const TCHAR* SparringPoseName(ESparringPose Pose);
    UFUNCTION() void OnRep_SparringSnapshot();
    UFUNCTION(NetMulticast, Reliable) void MulticastSparringPose(uint32 PoseId, uint8 Pose, float Rate, double StartedAt, float Position);

    UPROPERTY() TObjectPtr<ARiverlightDojoFighter> Opponent;
    void TickRelayGroupSweep(float PriorSeconds, float DeltaSeconds, const FVector& Limb);
    bool HasRunningKickPath(const FVector& End, double FloorZ);
    bool CanKeepRunningKickReceiver(const ARiverlightLiveCourtyard& Court,
        const ARiverlightDojoFighter& Receiver, const FVector& End, const FVector& Bearing) const;
    bool TickRunningKick(const ARiverlightLiveCourtyard* Court, ARiverlightDojoFighter* Receiver,
        float& SampleSeconds, bool& bSweepPriorLimb);

    struct FRunningKick
    {
        TWeakObjectPtr<ARiverlightDojoFighter> Receiver;
        FVector Origin = FVector::ZeroVector;
        FVector Bearing = FVector::ZeroVector;
        double FloorZ = 0;
        double Budget = 0;
        double Accepted = 0;
        float PreviousActiveSample = -1;
        uint32 Attack = 0;
        uint32 Round = 0;
        bool bGroup = false;
    } RunningKick;

    struct FRelayGuardSweepCharge
    {
        uint32 Round = 0;
        double ExpiresAt = 0;
        bool bQueued = false;

        bool IsLive(uint32 CurrentRound, double Now) const
        {
            return Round != 0 && Round == CurrentRound && Now < ExpiresAt;
        }
    } RelayGuardSweepCharge;

    struct FRelayGroupSweep
    {
        TWeakObjectPtr<ARiverlightDojoFighter> Roster[3];
        uint32 Round = 0;
        uint32 Attack = 0;
        uint8 Spent = 0;
        bool bBlocked = false;
        bool bCleanHit = false;
        bool bCharged = false;
    } RelayGroupSweep;
    TWeakObjectPtr<ARiverlightDojoFighter> GroundSparStrikeTarget;
    UPROPERTY(ReplicatedUsing = OnRep_SparringSnapshot) FRiverlightSparringFighterSnapshot SparringSnapshot;
    UPROPERTY() TObjectPtr<URiverlightDojoDrive> FootworkDrive;
    UPROPERTY(Transient) TObjectPtr<URiverlightKineticTraversal> KineticTraversal;
    UPROPERTY() TSubclassOf<class UAnimInstance> KineticLedgeAnimClass;
    double NextLedgePlantSampleAt = 0.0;
    float KineticClimbViewYaw = 0.f;
    float KineticClimbViewTargetYaw = 0.f;
    float KineticWallViewBlend = 0.f;
    float KineticWallViewShoulder = 0.f;
    bool bKineticClimbViewActive = false;
    UPROPERTY(Transient) TObjectPtr<URiverlightKineticImpact> KineticImpact;
    UPROPERTY(Transient) TObjectPtr<URiverlightDojoFlight> DojoFlight;
    UPROPERTY() TObjectPtr<UAnimSequence> JabPose;
    UPROPERTY() TObjectPtr<UAnimSequence> KickPose;
    UPROPERTY() TObjectPtr<UAnimSequence> GuardPose;
    UPROPERTY() TObjectPtr<UAnimSequence> AcademyGuardPose;
    UPROPERTY(Transient) TObjectPtr<UAnimMontage> AcademyGuardMontage;
    bool bAcademyGuardAttempted = false;
    UPROPERTY() TObjectPtr<UAnimSequence> LightResponse;
    UPROPERTY() TObjectPtr<UAnimSequence> HeavyResponse;
    UPROPERTY() TObjectPtr<UAnimSequence> BackResponse;
    UPROPERTY() TObjectPtr<UAnimSequence> LandPose;
    UPROPERTY() TObjectPtr<UAnimSequence> KineticWallRunGait;
    UPROPERTY() TObjectPtr<UAnimMontage> CurrentPose;
    TWeakObjectPtr<UAnimMontage> KineticWallRunMontage;
    UPROPERTY() TObjectPtr<UAnimSequence> CounterSlipLeft;
    UPROPERTY() TObjectPtr<UAnimSequence> CounterSlipRight;
    UPROPERTY() TObjectPtr<UAnimSequence> AcademyCounterStepLeft;
    UPROPERTY() TObjectPtr<UAnimSequence> AcademyCounterStepRight;
    UPROPERTY() TObjectPtr<UAnimSequence> StandardRetreatPose;
    UPROPERTY() TObjectPtr<UCurveVector> StandardRetreatPath;
    UPROPERTY() TObjectPtr<UCurveVector> CounterSlipPath;
    UPROPERTY(Transient) TObjectPtr<URiverlightVRoidAppearance> IronreedAppearance;
    UPROPERTY(Transient) TObjectPtr<URiverlightAcademyView> AcademyView;

    int32 Health = 100;
    EPhase Phase = EPhase::Ready;
    ERiverlightDojoStrike ActiveStrike = ERiverlightDojoStrike::Jab;
    FName GroundSparId = NAME_None;
    FName GroundSparCommittedTargetId = NAME_None;
    FName GroundSparLastAttackerId = NAME_None;
    uint32 GroundSparAttackId = 0;
    uint32 CompletedNeriMissId = 0;
    TWeakObjectPtr<ARiverlightDojoFighter> CompletedNeriMissReceiver;
    uint32 CourtyardBranchAttackId = 0;
    uint32 CourtyardBranchPreviousAttackId = 0;
    bool bCourtyardJabReturnUsed = false;
    uint32 GroundSparReceivedAttackId = 0;
    FRiverlightProjectedRelease ProjectedAttack;
    TFunction<void(const FRiverlightProjectedRelease&)> ProjectedAttackCallback;
    double ProjectedAttackStartYaw = 0.0;
    FString Feedback;
    double FeedbackTime = -10;
    double NextRivalAttack = 0;
    double CompactBackstepStartedAt = 0;
    FVector CompactBackstepOrigin = FVector::ZeroVector;
    FVector CompactBackstepDirection = FVector::ZeroVector;
    uint16 CompactBackstepMotion = 0;
    TOptional<FCompactSweepFit> CompactClosestSweep;
    float PhaseSeconds = 0;
    float ReactionDuration = 0;
    float ClosestContactCm = TNumericLimits<float>::Max();
    TWeakObjectPtr<ARiverlightPracticeGate> PracticeGate;
    TWeakObjectPtr<ARiverlightPracticeFord> PracticeFord;
    bool bReportedPracticeGateBlock = false;
    FVector PreviousLimb = FVector::ZeroVector;
    FVector PreviousVisualLimb = FVector::ZeroVector;
    FVector ContactPoint = FVector::ZeroVector;
    FVector ResponseStart = FVector::ZeroVector;
    FVector ResponseDirection = FVector::ZeroVector;
    float ResponseTravel = 0;
    uint32 RelayGuardSweepResponseRound = 0;
    float ResponsePeakSpeed = 0;
    float ResponseSpeed = 0;
    float NextResponseSample = 0;
    EResponseKind ResponseKind = EResponseKind::Light;
    bool bRelayOverheadGuardRecoil = false;
    float MovePeakSpeed = 0;
    bool IsSoloRelayPractice() const;
    bool IsInRelayCombatArea() const;
    UPROPERTY()
    TObjectPtr<UAnimSequence> RelayVaultPose;
    UPROPERTY()
    TObjectPtr<UAnimSequence> RelaySideThrowPose;

    UPROPERTY()
    TObjectPtr<UAnimSequence> RelaySideThrowLeftPose;

    UPROPERTY()
    TObjectPtr<UAnimSequence> RelaySideFallLeftPose;
    UPROPERTY()
    TObjectPtr<UAnimSequence> RelaySideFallPose;
    bool bRelayNaturalJump = false;
    bool bRelayJumpSpent = false;
    TOptional<ERiverlightDojoStrike> RelayLandingBuffer;
    double RelayBufferUntil = 0;
    uint32 RelayLandingAttackId = 0;
    TWeakObjectPtr<ARiverlightDojoFighter> RelayLandingReceiver;
    bool bStandardLandingPalm = false;
    bool bStandardLandingClosed = false;
    bool bRelayLandingSupported = false;

    void CloseStandardLandingChoice();
    double RelayLandedAt = -1;
    double JumpStart = 0;
    double JumpPeak = 0;
    FVector MoveOrigin = FVector::ZeroVector;
    FVector NeutralMeshLocation = FVector::ZeroVector;
    FQuat NeutralMeshRotation = FQuat::Identity;
    FVector NeutralMeshScale = FVector::OneVector;
    FVector PreviousFootLeft = FVector::ZeroVector;
    FVector PreviousFootRight = FVector::ZeroVector;
    FVector PreviousMoveVelocity = FVector::ZeroVector;
    FVector DriveDirection = FVector::ZeroVector;
    FVector AcademyTargetBearing = FVector::ZeroVector;
    FVector CounterSlipOrigin = FVector::ZeroVector;
    FVector CounterSlipDirection = FVector::ZeroVector;
    FVector CounterLungeOrigin = FVector::ZeroVector;
    FVector CounterLungeDirection = FVector::ZeroVector;
    FVector HighSweepLimbPoint = FVector::ZeroVector;
    FVector HighSweepAxisPoint = FVector::ZeroVector;
    FMotionCheck Reversal;
    FMotionCheck Stop;
    EMovementIntent MovementIntent = EMovementIntent::Neutral;
    EMovementIntent LastDriveIntent = EMovementIntent::Neutral;
    double IntentTime = 0;
    double SettleTime = 0;
    double NextFootworkSample = 0;
    double NextSparringMotion = 0;
    uint32 LastReplicaPose = 0;
    ESparringPose LastReplicaPoseKind = ESparringPose::None;
    float ForwardIntent = 0;
    float RightIntent = 0;
    float LeanPitch = 0;
    float LeanRoll = 0;
    void ResolveLiveCourtyardCamera(float DeltaSeconds, FMinimalViewInfo& View);
    double LiveCameraShoulder = 52.0;
    double LiveCameraArm = 500.0;
    double NextLiveCameraReport = 0.0;
    bool bLiveCameraShoulderSearch = false;
    float CameraSideBlend = 0;
    float CounterSlipTravel = 0.f;
    float CounterSlipSpeed = 0.f;
    float CounterSlipPeakSpeed = 0.f;
    float CounterSlipNextSample = 0.f;
    int32 CounterSlipSide = 0;
    bool bStandardRetreat = false;
    FName CounterSlipClip;
    bool bAcademyCounterStep = false;
    bool CanKeepRelayStepAttack(const ARiverlightDojoFighter* Receiver) const;
    bool CanConsumeRelayStepAttack(const ARiverlightDojoFighter* Receiver) const;
    bool HasRelayStepReach(const ARiverlightDojoFighter& Receiver, ERiverlightDojoStrike Move) const;
    TWeakObjectPtr<ARiverlightDojoFighter> RelayStepReceiver;
    TOptional<ERiverlightDojoStrike> RelayStepAttack;
    bool bStandardStepTaps = false;
    uint16 CounterSlipMotion = 0;
    uint8 CounterSlipPreviousRootMotion = 0;
    float DojoCrouchAlpha = 0.f;
    float HighSweepMinWristZ = 0.f;
    float HighSweepMaxWristZ = 0.f;
    float RisingNextFlightSample = 0.f;
    float RisingLandingAt = 0.f;
    double RisingFloorZ = 0.0;
    double RisingPeakZ = 0.0;
    FVector RisingImpulse = FVector::ZeroVector;
    double ClinchStartedAt = 0.0;
    double ClinchReleasedAt = 0.0;
    double ClinchFloorZ = 0.0;
    double ClinchPeakZ = 0.0;
    double ClinchBestClearance = TNumericLimits<double>::Max();
    float ClinchNextAirSample = 0.f;
    uint32 ClinchAction = 0;
    uint32 NextClinchAction = 0;
    uint8 ClinchPreviousRootMotion = 0;
    FVector ClinchPreviousHand = FVector::ZeroVector;
    FVector ClinchClosestHand = FVector::ZeroVector;
    FVector ClinchClosestBody = FVector::ZeroVector;
    FVector ClinchOrigin = FVector::ZeroVector;
    FVector ClinchLaunchVelocity = FVector::ZeroVector;
    struct FRelayClinchStep
    {
        TWeakObjectPtr<ARiverlightDojoFighter> Receiver;
        FVector Direction = FVector::ZeroVector;
        FVector Start = FVector::ZeroVector;
        FVector ReceiverStart = FVector::ZeroVector;
        double FloorZ = 0.0;
        double ReceiverFloorZ = 0.0;
        double Travel = 0.0;
        float EndSeconds = 0.f;
        uint32 Action = 0;
        EClinchStepFinish Finish = EClinchStepFinish::None;
    } RelayClinchStep;
    const TCHAR* ClinchStepFeedback = nullptr;
    FVector ClinchShoveDirection = FVector::ZeroVector;
    const TCHAR* ClinchShoveStop = nullptr;
    bool bEquipmentReady = false;
    bool bGuardHeld = false;
    uint32 GuardRevision = 0;
    bool bPressure = false;
    bool bRival = false;
    bool bFreeTraversal = false;
    bool bCounterReactionLean = false;
    bool bStrikeLanded = false;
    bool bRivalUsesKick = false;
    bool bCompactStudentStyle = false;
    bool bCompactPreviousLimbValid = false;
    bool bCompactNativeFallback = false;
    bool bCompactPhantomReported = false;
    bool bContactFeedback = false;
    bool bLastBlocked = false;
    bool bActivelyDriving = false;
    bool bLoggedDriveStart = false;
    bool bWaitingForSettle = false;
    bool bHasFootSamples = false;
    bool bNetworkSparring = false;
    bool bSparringSuspended = false;
    bool bSparringRoleAssigned = false;
    bool bSparringDressed = false;
    bool bCounterPractice = false;
    bool bCounterPressureStrike = false;
    bool bRisingPractice = false;
    bool bDojoCrouchHeld = false;
    bool bLoggedLowStance = false;
    bool bLogUprightStance = false;
    bool bRisingReaction = false;
    bool bRisingLeftFloor = false;
    bool bRisingLanded = false;
    bool bLaunchPursuit = false;
    bool bKineticAirCombat = false;
    bool bKineticStyleComparison = false;
    bool bKineticLongKicks = false;
    FString KineticStyleResult;
    bool bKineticGuardResponse = false;
    uint32 KineticStrikeSerial = 0;
    double KineticPunishCueUntil = -1.0;
    struct FKineticGuardResponse
    {
        TWeakObjectPtr<ARiverlightDojoFighter> Rival;
        uint32 AttackSerial = 0;
        double PressedAt = -1.0;
        bool bCommitted = false;
    };
    FKineticGuardResponse KineticGuardResponse;
    bool bKineticFinisherLanded = false;
    bool bKineticPursuitSpent = false;
    int32 KineticAirLinks = 0;
    double KineticLaunchAt = -1.0;
    double KineticAirBufferUntil = 0.0;
    TOptional<ERiverlightDojoStrike> BufferedKineticAirStrike;
    bool bPursuitFollowed = false;
    bool bPursuitTouchdown = false;
    bool bPursuitCompleted = false;
    bool bLiveCourtyardCombat = false;
    bool bCourtyardFocus = false;
    bool bCourtyardPursuit = false;
    TWeakObjectPtr<ARiverlightDojoFighter> CourtyardLaunchReceiver;
    bool bClinchPractice = false;
    bool bSparringClinchEnabled = false;
    bool bClinchInitiator = false;
    bool bReplicaClinchLeanActive = false;
    bool bClinchRootMotionOverridden = false;
    bool bClinchSawAirborne = false;
    bool bClinchThrowRecovered = false;
    // Signed relative to the initiator's pair-facing right. Both actors carry the same sign.
    int8 ClinchThrowSide = 0;
    int8 BlockedClinchThrowSide = 0;
};
