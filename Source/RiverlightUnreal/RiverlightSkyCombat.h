#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightNeonBattleDirector.h"
#include "RiverlightNeonWeapons.h"
#include "RiverlightSkyCombat.generated.h"

class ACharacter;
class ARiverlightDojoFighter;
class ARiverlightFlightSurveyor;
class ARiverlightNeonBattleCity;
class UAnimMontage;
class UAnimSequence;
class UCapsuleComponent;
class URiverlightDojoFlight;
class USkeletalMeshComponent;
class UStaticMeshComponent;
enum class ERelayTap : uint8;

UCLASS()
class ARiverlightSkyRival : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightSkyRival();
    virtual void BeginPlay() override;
    UCapsuleComponent* GetBody() const { return Body; }
    USkeletalMeshComponent* GetMesh() const { return Mesh; }

private:
    UPROPERTY() TObjectPtr<UCapsuleComponent> Body;
    UPROPERTY() TObjectPtr<USkeletalMeshComponent> Mesh;
};

UCLASS()
class ARiverlightSkyCombat : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightSkyCombat();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void Tick(float DeltaSeconds) override;

    void ConfigureNeonBattle(ARiverlightNeonBattleCity& City);
    ARiverlightNeonBattleCity* GetNeonCity() const;
    void SetRealmTravelSuspended(bool bSuspended);
    bool IsNeonBattle() const { return NeonBattle != nullptr; }
    int32 GetNeonHostileCount() const;
    bool TryNeonPursuit();
    bool CanBeginNeonTraversal() const;
    void ResolveNeonTraversal(bool bLanded);
    bool HasBufferedNeonTraversalStrike() const { return NeonTraversalStrike.IsSet(); }
    FString TryNeonDriveKick();
    FString TryNeonRailBurst();
    bool BeginNeonChi(const FTransform* TrackedHand = nullptr);
    FString ReleaseNeonChi(const FTransform* TrackedHand = nullptr);
    void UpdateNeonChiHand(const FTransform& TrackedHand);
    void CancelNeonChi();
    bool IsNeonChiCharging() const { return ChiChargeStartedAt >= 0.0; }
    float GetNeonChiCharge() const;
    bool HasBufferedNeonChi() const { return BufferedChiTap.IsSet(); }
    FString TryNeonTap(ERelayTap Tap);
    struct FTrackedGroundChoice
    {
        ARiverlightNeonBattleDirector::EStrike Strike;
        ARiverlightNeonBattleDirector::ETapBeat Beat;
    };
    bool CanAcceptTrackedGroundContact() const { return NeonInputs.IsEmpty() && NeonPoseSeconds <= 0.f; }
    TOptional<FTrackedGroundChoice> ChooseTrackedGroundContact(bool bHigh, bool bHasLiveLead, bool bLeadMatches) const;
    void ConfirmTrackedGroundContact(bool bHigh, ARiverlightNeonBattleDirector::ETapBeat Beat, const FVector& Aim);
    uint64 GetTrackedGroundChainToken() const;
    void CancelTrackedGroundChain(uint64 ExpectedToken = 0);
    void OfferNeonGroundDirection(const FVector2D& Direction);
    bool HasNeonWeapon() const { return NeonWeapon != ERiverlightNeonWeapon::Unarmed; }
    FString ChangeNeonWeapon(bool bStow = false);
    const TCHAR* GetNeonWeaponName() const;
    const TCHAR* GetNeonWeaponGuardCue() const;
    bool UpdateTrackedNeonWeapon(const FTransform* RightHand, const FTransform* LeftHand, float DeltaSeconds);
    void ClearTrackedNeonWeapon();
    void CancelNeonWeaponAction(const TCHAR* Reason = TEXT("combat_input_cleared"));
    const TCHAR* GetNeonMoveCue() const { return NeonPoseSeconds > 0.f ? *NeonMoveCue : nullptr; }
    const TCHAR* GetNeonGroundCombatCue() const;
    FString TryNeonGrab(const FVector* ContactPoint = nullptr);
    bool HasNeonGrab() const;
    void CancelNeonGrab();
    void BindPilot(ARiverlightFlightSurveyor& NewPilot);
    void BindDojoPilot(ARiverlightDojoFighter& NewPilot, URiverlightDojoFlight& NewFlight);
    void BindLunarPilot(ARiverlightDojoFighter& NewPilot, URiverlightDojoFlight& NewFlight,
        const FVector& CourtOrigin, const FVector& RivalOffset = FVector(410.0, 0.0, 496.0));
    void ConfigureLunarPursuit(const TArray<FVector>& WorldWaypoints);
    FString TryMelee();
    FString TryPulse();
    bool CanBeginPilotAttack() const;
    FString ToggleAimAssist();
    FString TogglePressure();
    void SetGuard(bool bHeld);
    void ResetCombat();

    int32 GetPilotHealth() const;
    int32 GetRivalHealth() const { return RivalHealth; }
    bool IsAimAssisted() const { return bAimAssisted; }
    bool IsPressureActive() const { return bPressure; }
    bool IsGuardHeld() const { return bGuard; }
    bool HasRival() const { return IsValid(Rival.Get()); }
    uint32 GetRivalUniqueId() const;
    bool IsPulseVisible() const;
    FVector GetPulsePosition() const { return PulseLocation; }
    FVector GetRivalPosition() const;
    bool HasCompletedTraining() const { return bTrained; }
    bool HasPursuitLineOfSight() const { return bPursuitLineOfSight; }
    bool HasPursuitTargetLock() const { return bPursuitTargetLocked; }
    bool IsPursuitRouteComplete() const;
    bool HasPursuitFinishContact() const { return bPursuitFinishContact; }
    int32 GetPursuitWaypoint() const;
    bool TryReadNeonDiveCue(FVector& Direction, float& TimeToContact) const;
    FString GetCombatStatus() const;

private:
    enum class EPilotAction : uint8 { Idle, Melee, Charging, Pulse, Recovering };
    enum class ERivalAction : uint8 { Idle, Cue, Swing, Recovering, Down };

    enum class ENeonAttack : uint8 { Jab, Smash, DriveKick, ArcKick, HighPunch, LowKick, RailBurst };
    FString BeginNeonStrike(ENeonAttack Move);
    FString CommitNeonStrike(ENeonAttack Move, bool bJuggleOnly = false, uint32 RequiredChain = 0,
        const FVector& GroundDirection = FVector::ZeroVector);
    int32 AdvanceNeonChain(ENeonAttack Move, const FVector& Aim, bool bGrounded, uint32 RequiredChain);
    int32 FindNeonChainLink(ENeonAttack Move) const;
    static int32 FindNeonChainOpener(ENeonAttack Move);
    void SetNeonChainBeat(ENeonAttack Move, ARiverlightNeonBattleDirector::ETapBeat Beat);
    FVector CaptureNeonGroundDirection();
    bool IsNewGroundBearing(const FVector& GroundDirection) const;
    void RestoreGroundStrikeFacing();
    void PlayNeonPose(UAnimSequence* Sequence, float Rate, bool bLoop);
    void TickNeonBattle(float DeltaSeconds);
    void ApplyNeonGuard(bool bHeld);
    bool CanContinueNeonChi(bool bTracked) const;
    bool IsNeonChiIntentCurrent() const;
    void EndNeonChiHold();
    FString CommitNeonChiRelease(const FVector& Aim, const FTransform* TrackedHand, float Charge);
    void TickNeonChiCharge();
    void LoadNeonWeaponPoses();
    void RebuildNeonWeaponVisual();
    void TickNeonWeapon(float DeltaSeconds);
    FString RequestNeonWeaponMove(ERiverlightNeonWeaponMove Move, const FVector& DriveAim = FVector::ZeroVector);
    void StartNeonWeaponMove(ERiverlightNeonWeaponMove Move, bool bAirLinkOnly, bool bReturnOnly, uint64 CounterSpawn,
        const FVector& DriveAim);
    bool ReadNeonWeaponPose(FTransform& OutPose) const;
    void BindPilotActor(ACharacter& NewPilot);
    void BindDojoPilotAt(ARiverlightDojoFighter& NewPilot, URiverlightDojoFlight& NewFlight, const FVector& NewRivalOrigin);
    bool IsPilotInFlight() const;
    double GetPilotAirspeedMps() const;
    void PlayPilotPose(UAnimSequence* Sequence, bool bLoop, float Rate = 1.f);
    void StopDojoPilotPose();
    void ShowDojoRival(bool bVisible);
    void UpdatePilot(float Seconds);
    void UpdateRival(float Seconds);
    void AdvancePursuitWaypoint(const FVector& PilotPosition);
    void UpdatePursuitSighting();
    bool CanSeePursuitRivalFrom(const FVector& Origin) const;
    void RegisterPursuitContact();
    void UpdatePulse(float Seconds);
    void UpdatePresentation(float Seconds);
    void RefreshPilotStance();
    void StartRivalCue();
    void StartRivalSwing();
    void FinishRivalAction();
    void CheckTraining();
    void ReleasePulse();
    void EndPulse(const TCHAR* Event, const TCHAR* Reason, const FHitResult* Hit = nullptr);
    bool CheckHandSweep(AActor& Striker, AActor& Receiver,
        UCapsuleComponent& Body, const FVector& Previous, const FVector& Current, FVector& Contact) const;
    FString Reject(const TCHAR* Event, const TCHAR* Reason, const TCHAR* Message);
    void LogSky(const TCHAR* Event, const FString& Details = FString()) const;
    void LogPulse(const TCHAR* Event, const FString& Details = FString()) const;
    FVector CurrentAim() const;
    FVector Hand(const USkeletalMeshComponent& Mesh) const;
    void FlashAt(const FVector& Position, bool bBlocked);

    UPROPERTY() TObjectPtr<ARiverlightNeonBattleDirector> NeonBattle;
    TWeakObjectPtr<ARiverlightNeonBattleCity> NeonCity;
    UPROPERTY() TObjectPtr<UAnimSequence> NeonSmashPose;
    UPROPERTY() TArray<TObjectPtr<UAnimSequence>> NeonTapPoses;
    UPROPERTY() TObjectPtr<UAnimSequence> NeonDriveKick;
    UPROPERTY() TObjectPtr<UAnimSequence> NeonBoostKick;
    UPROPERTY() TObjectPtr<UAnimSequence> NeonWallRunKick;
    UPROPERTY() TObjectPtr<UAnimSequence> NeonRailBurst;
    UPROPERTY() TObjectPtr<UAnimSequence> NeonThrowPose;
    UPROPERTY() TObjectPtr<UAnimSequence> NeonAirRehitPose;
    UPROPERTY() TObjectPtr<UAnimSequence> NeonAirSlamPose;
    UPROPERTY() TObjectPtr<UAnimSequence> NeonChiTapPose;
    UPROPERTY() TObjectPtr<UAnimSequence> NeonChiHoldPose;
    UPROPERTY() TObjectPtr<UAnimSequence> NeonChiChargedPose;
    UPROPERTY() TArray<TObjectPtr<UAnimSequence>> NeonWeaponPoses;
    UPROPERTY() TArray<TObjectPtr<UAnimSequence>> NeonWeaponGuardPoses;
    UPROPERTY() TObjectPtr<USceneComponent> NeonWeaponRoot;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> NeonWeaponParts;
    ERiverlightNeonWeapon NeonWeapon = ERiverlightNeonWeapon::Unarmed;
    struct FQueuedNeonWeapon
    {
        ERiverlightNeonWeaponMove Move;
        double Expires;
        bool bAirLinkOnly;
        bool bReturnOnly;
        uint64 CounterSpawn;
        FVector DriveAim;
    };
    TArray<FQueuedNeonWeapon, TInlineAllocator<2>> QueuedWeaponMoves;
    double TrackedWeaponLinkExpiry = 0.0;
    FVector WeaponPoseAim = FVector::ForwardVector;
    ERiverlightNeonWeaponMove WeaponPoseMove = ERiverlightNeonWeaponMove::Open;
    TOptional<FTransform> TrackedWeaponPose;
    bool bTrackedWeaponSwingSpent = false;
    bool bTrackedWeaponSupportReady = false;
    bool bPlayingWeaponPose = false;
    struct FNeonAttackInput
    {
        double ExpiresAt = 0.;
        ENeonAttack Move = ENeonAttack::Jab;
        bool bJuggleOnly = false;
        uint32 RequiredChain = 0;
        FVector GroundDirection = FVector::ZeroVector;
    };
    TArray<FNeonAttackInput, TInlineAllocator<2>> NeonInputs;
    TOptional<ENeonAttack> NeonTraversalStrike;
    FString NeonMoveCue;
    float NeonPoseSeconds = 0.f;
    float NeonChainLinkSeconds = 0.f;
    int32 NeonChainBeat = 0;
    uint32 NeonChainSequence = 0;
    uint32 LastDamageInterruptSerial = 0;
    ENeonAttack NeonChainStart = ENeonAttack::Jab;
    ENeonAttack NeonChainLast = ENeonAttack::Jab;
    FVector NeonChainBearing = FVector::ZeroVector;
    bool bMovementAimedChain = false;
    bool bTrackedGroundChain = false;
    FVector2D PendingGroundTapDirection = FVector2D::ZeroVector;
    double PendingGroundTapUntil = -1.;
    TOptional<bool> OrientToMovementBeforeStrike;
    bool bNeonPursuitWasActive = false;
    struct FBufferedChiTap
    {
        FVector Aim;
        double ExpiresAt;
    };

    TOptional<FBufferedChiTap> BufferedChiTap;
    double ChiChargeStartedAt = -1.0;
    uint32 ChiIntentDamageSerial = 0;
    bool bChiIntentInDojo = false;
    bool bChiNeedsTrackedHand = false;
    bool bChiHoldPose = false;

    UPROPERTY() TObjectPtr<ACharacter> Pilot;
    UPROPERTY() TObjectPtr<UAnimSequence> NeonGroundGuardPose;
    UPROPERTY() TObjectPtr<ARiverlightFlightSurveyor> FlightPilot;
    UPROPERTY() TObjectPtr<ARiverlightDojoFighter> DojoPilot;
    UPROPERTY() TObjectPtr<URiverlightDojoFlight> DojoFlight;
    UPROPERTY(Transient) TObjectPtr<UAnimMontage> DojoPilotMontage;
    UPROPERTY() TObjectPtr<ARiverlightSkyRival> Rival;
    UPROPERTY() TObjectPtr<UAnimSequence> HoverPose;
    UPROPERTY() TObjectPtr<UAnimSequence> PunchPose;
    UPROPERTY() TObjectPtr<UAnimSequence> GuardPose;
    UPROPERTY() TObjectPtr<UAnimSequence> ReceivePose;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> PulseCore;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> PulseWake;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> RivalCue;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> GuardRing;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> ContactFlash;

    EPilotAction PilotAction = EPilotAction::Idle;
    ERivalAction RivalAction = ERivalAction::Idle;
    FVector RivalOrigin = FVector::ZeroVector;
    FVector LunarCourtOrigin = FVector::ZeroVector;
    TArray<FVector> PursuitWaypoints;
    FVector RivalVelocity = FVector::ZeroVector;
    FVector PilotPriorHand = FVector::ZeroVector;
    FVector PilotPriorVisibleHand = FVector::ZeroVector;
    FVector RivalPriorHand = FVector::ZeroVector;
    FVector PulseLocation = FVector::ZeroVector;
    FVector PulseStart = FVector::ZeroVector;
    FVector PulseDirection = FVector::ZeroVector;
    FVector HeldAim = FVector::ForwardVector;
    FVector FlashPosition = FVector::ZeroVector;
    FRotator MeleeHeading = FRotator::ZeroRotator;
    FString Feedback;
    double SimSeconds = 0.0;
    double NextRivalSample = 0.0;
    double NextRivalCue = 0.0;
    float PilotPhaseAge = 0.f;
    float RivalPhaseAge = 0.f;
    float FlashRemaining = 0.f;
    double PulseAge = 0.0;
    double PulseTravel = 0.0;
    double NextPulseSample = 0.0;
    int32 ActionCounter = 0;
    int32 PilotActionId = 0;
    int32 RivalActionId = 0;
    int32 PilotHealth = 100;
    int32 RivalHealth = 100;
    int32 PursuitWaypoint = 0;
    bool bAimAssisted = false;
    bool bPulseAssisted = false;
    bool bPulseMoving = false;
    bool bPressure = false;
    bool bGuard = false;
    double NeonGuardReleaseAt = -1.0;
    bool bWasFlying = false;
    bool bWasProjectedAttackActive = false;
    bool bPilotHandContact = false;
    bool bPilotHadVisibleHand = false;
    bool bRivalHandContact = false;
    bool bPulseProved = false;
    bool bMeleeProved = false;
    bool bCounterProved = false;
    bool bTrained = false;
    bool bFlashGuarded = false;
    bool bLastCounterBlocked = false;
    bool bLunarCombat = false;
    bool bPursuitSightingSampled = false;
    bool bPursuitLineOfSight = false;
    bool bPursuitTargetLocked = false;
    bool bPursuitFinishContact = false;
};
