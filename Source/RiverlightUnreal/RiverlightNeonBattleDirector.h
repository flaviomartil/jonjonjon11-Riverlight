#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightNeonWeapons.h"
#include "RiverlightNeonBattleDirector.generated.h"

class ARiverlightFlightSurveyor;
class ARiverlightNeonBattleCity;
class ARiverlightSkyCombat;
class UAnimMontage;
class UAnimSequence;
class UInstancedStaticMeshComponent;
class UPrimitiveComponent;
class UStaticMesh;
class UMaterialInterface;
class USoundBase;

UCLASS()
class RIVERLIGHTUNREAL_API ARiverlightNeonBattleDirector : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightNeonBattleDirector();
    virtual void Tick(float DeltaSeconds) override;

    void Configure(ARiverlightNeonBattleCity& NewCity);
    void BindPilot(ARiverlightFlightSurveyor& NewPilot);
    enum class EStrike : uint8
    {
        Jab, JabFinisher, Smash, DriveKick, SweepKick, BoostKick, Cross, HighPunch, HighHook, LiftPunch,
        Backfist, LowKick, ShinKick, LowSweep, HeelCheck, HighSnap, HighWheel, RailBurst, ChiTap, ChiCharged,
        StaffSweep, StaffThrust, StaffLift, StaffWheel,
        SwordCut, SwordReturn, SwordRise, SwordBreak,
        GreatSweep, GreatReturn, GreatRise, GreatOverhead, JuggleRehit, JuggleSlam, JuggleDrive, WallRunKick,
        DrivingStraight, SideKickFinish, GuardReturn
    };
    enum class ETapBeat : uint8 { None, Open, Link, Finish };
    FString BeginPilotStrike(EStrike Strike, const FVector& Aim, ETapBeat Beat = ETapBeat::None,
        bool bMovementAim = false, bool bTrackedTap = false);
    bool CancelTrackedGroundTap();
    void ResolveReadyTrackedGroundTap();
    bool HoldsGroundStrikeFacing() const { return bRequestedAttack && (bMovementAimedTap || UsesMixedFinisherPose()); }
    bool UsesMixedFinisherPose() const;
    void BindMixedFinisherPose(UAnimSequence* Sequence, UAnimMontage* Montage);
    void AdvanceMixedFinisherPose();
    bool CanContinueTap(EStrike Strike, const FVector& Aim) const;
    bool TryBeginGuardReturn(const FVector& Aim);
    const TCHAR* GetGroundCombatCue() const;
    void ReportSpentGroundInput();
    uint32 GetDamageInterruptSerial() const { return DamageInterruptSerial; }
    bool HasActiveBoostKick() const;
    void CancelNeonWallRunKick();
    void SampleBoostKick(const FVector& From, const FVector& To, bool bBlocked, double Seconds);
    enum class ETrackedStrikeResult : uint8 { Ignored, SeekingContact, Spent, Impact };
    ETrackedStrikeResult TryTrackedStrike(const FVector& From, const FVector& To, const FVector& ViewForward,
        double SpeedCmS, ARiverlightSkyCombat& Combat);
    bool CanBeginAttack() const;
    bool CanBeginTraversal() const;
    bool BeginNeonWeapon(ERiverlightNeonWeapon Weapon, ERiverlightNeonWeaponMove Move,
        const FTransform& Pose, const FVector& Aim, bool bAirLinkOnly, uint64 CounterSpawn, const FVector& DriveAim);
    bool CanLinkNeonWeapon(ERiverlightNeonWeapon Weapon, ERiverlightNeonWeaponMove Move, const FVector& Aim) const;
    void ClearWeaponGroundLink() { WeaponGroundLink.Reset(); }
    bool CanBufferWeaponAirLink(ERiverlightNeonWeapon Weapon, ERiverlightNeonWeaponMove Move) const;
    void AdvanceNeonWeapon(const FTransform& Pose, float DeltaSeconds);
    bool TryTrackedNeonWeapon(ERiverlightNeonWeapon Weapon, ERiverlightNeonWeaponMove Move,
        const FTransform& From, const FTransform& To, const FVector& Aim);
    void CancelNeonWeapon(const TCHAR* Reason = nullptr);
    void ReportNeonWeaponPoseUnavailable(const TCHAR* Reason);
    bool CanBufferNeonChiTap() const;
    bool TryCastNeonChi(const FVector& Aim, const FTransform* TrackedHand, float Charge);
    void SetNeonChiPreview(const FVector& Hand, float Charge);
    void ClearNeonChiPreview();
    void CancelNeonChiCast();
    bool CanReboundFromWall() const { return !bGuard && !bRequestedAttack && !ActiveWeapon && !HasGrabbedHostile(); }
    bool IsWindingUp() const { return bRequestedAttack || ActiveWeapon.IsSet(); }
    void SetGuard(bool bHeld, ERiverlightNeonWeapon Weapon = ERiverlightNeonWeapon::Unarmed);
    void CancelWeaponCounter() { WeaponCounter.Reset(); }
    TOptional<ERiverlightNeonWeaponMove> GetWeaponCounterMove(ERiverlightNeonWeapon Weapon, uint64* Spawn = nullptr,
        FVector* AttackerAim = nullptr) const;
    const TCHAR* GetWeaponGuardCue(ERiverlightNeonWeapon Weapon) const;
    FString TryGrabOrThrow(const FVector& Aim, const FVector* ContactPoint = nullptr);
    bool HasGrabbedHostile() const;
    void CancelGrab();
    void UpdateTrackedGrabGrip(const FVector& ContactPoint);
    void ResetBattle();
    bool BeginPursuit(const FVector& Aim, ERiverlightNeonWeapon Weapon);
    bool TryTakeAirDriveOpening(const FVector& Aim, FVector& Entry, FVector& Exit);
    void FinishAirDriveOpening(bool bCrossed);
    bool IsMeridianAscentApproach(const FVector& Position) const;
    bool TryBeginMeridianAscent(const FVector& Aim, TArray<FVector, TInlineAllocator<5>>& Waypoints, FHitResult& Landing);
    bool TryBeginMeridianGridApproach(const FVector& Aim, TArray<FVector, TInlineAllocator<5>>& Waypoints, FHitResult& Landing);
    bool TryBeginMeridianRoofApproach(const FVector& Aim, TArray<FVector, TInlineAllocator<5>>& Waypoints, FHitResult& Landing);
    bool TryRedirectMeridianLanding(const FVector& From, const FVector& FormerDeck,
        TArray<FVector, TInlineAllocator<5>>& Waypoints, FHitResult& Landing) const;
    double GetPursuitCatchDistance(bool bHeadset) const;
    bool ReadAirFollowVelocity(const FVector& From, FVector& Velocity) const;
    bool ReadPursuit(FVector& Location, FVector& Velocity) const;
    bool CanAdvancePursuit(const FVector& From, const FVector& To) const;
    bool HasPursuitCatchClearance(const FVector& TargetLocation) const;
    TOptional<FVector> ReadPursuitWaypoint(const FVector& From);
    bool IsBreachPursuit() const;
    void FinishPursuit(bool bReachedRange);
    FVector GetPursuitFollowUpAim(const FVector& Aim) const;
    TOptional<EStrike> TryBeginJuggleFollowUp(bool bFinisher, const FVector& Aim);
    bool CanBufferJuggleFollowUp(bool bFinisher) const;
    void CancelJuggle();
    bool IsJugglePursuit() const;
    bool HasJuggleFlightClearance() const;
    bool IsDojoTraining() const;
    const TCHAR* GetDojoCue() const;
    bool TryBreakAlongPilotLaunch(const FVector& Start, const FVector& End, float SpeedCmPerSecond);
    int32 GetPilotHealth() const { return PilotHealth; }
    int32 GetRailCharge() const { return RailCharge; }
    int32 GetLastHostileImpactPercent() const { return LastHostileImpactPercent; }
    bool TryReadNeonDiveCue(FVector& Direction, float& TimeToContact) const;
    bool TryGetRailWindupDirection(FVector& Direction) const;
    FString GetStatus() const;
    int32 GetEnemyCount() const;

protected:
    virtual void BeginPlay() override;

private:
    enum class ERole : uint8 { Runner, Bulwark, Glider };
    enum class ERivalMove : uint8 { Jab, Lunge, Bash, Slam, Dive, AirSweep };
    enum class EFlashStyle : uint8 { Trail, Contact, Kick, Smash, Rail, Facade };

    struct FRivalAttack
    {
        float Windup;
        float Recovery;
        double EntryRange;
        double Reach;
        double MinimumDot;
        double AdvanceSpeed;
        int32 Damage;
        double LaunchSpeed;
    };

    struct FStrikeProfile
    {
        float Startup;
        float Cooldown;
        float LaunchSeconds;
        double Range;
        double MinimumDot;
        double LaunchSpeed;
        double Lift;
        double AimBias;
        int32 Damage;
        int32 MaxHits;
        float CityStrength;
        const TCHAR* Cue;
        const TCHAR* Name;
        bool bKick = false;
        double ContactHeight = 0.0;
    };

    struct FBreachOpportunity
    {
        FVector Exit = FVector::ZeroVector;
        FVector Direction = FVector::ZeroVector;
        float Until = -1.f;
        bool bOpen = false;
    };

    struct FUnit
    {
        FVector Location = FVector::ZeroVector;
        FVector Velocity = FVector::ZeroVector;
        FVector Facing = FVector::ForwardVector;
        FVector StrikeDirection = FVector::ForwardVector;
        ERole Role = ERole::Runner;
        ERivalMove Move = ERivalMove::Jab;
        int32 Health = 0;
        int32 ImpactPercent = 0;
        int32 Target = INDEX_NONE;
        float AttackClock = 0.f;
        float CueClock = 0.f;
        float RecoveryPoseClock = 0.f;
        float PickClock = 0.f;
        float LaunchClock = 0.f;
        float StructureImpulse = 0.f;
        FBreachOpportunity Breach;
        float Phase = 0.f;
        double StrikeTravelRemaining = 0.0;
        double ElevatedFloorZ = 0.0;
        TWeakObjectPtr<UPrimitiveComponent> FloorSurface;
        int32 FloorItem = INDEX_NONE;
        uint64 PlayerLaunchSerial = 0;
        uint64 StaffWheelLaunchSerial = 0;
        uint64 SpawnSerial = 0;
        uint64 StrikeTargetSerial = 0;
        TArray<uint64, TInlineAllocator<6>> BodyContactVictims;
        uint8 BodyContactLimit = 0;
        bool bPresent = false;
        bool bTargetsPilot = false;
        bool bPursuedThisLaunch = false;
        bool bThrownByPilot = false;
        bool bAlternateMove = false;
        bool bFallingFromSupport = false;
    };

    struct FFlash
    {
        FVector Location = FVector::ZeroVector;
        FVector Direction = FVector::ForwardVector;
        float Life = 0.f;
        float Duration = 0.f;
        float Radius = 0.f;
        float Length = 0.f;
        EFlashStyle Style = EFlashStyle::Trail;
    };

    static constexpr int32 ChiShotSlots = 12;

    struct FChiCast
    {
        FVector Direction = FVector::ForwardVector;
        float Charge = 0.f;
        float Remaining = 0.f;
        uint32 DamageSerialAtRelease = 0;
        bool bDojoRelease = false;
    };

    struct FChiShot
    {
        FVector Position = FVector::ZeroVector;
        FVector Direction = FVector::ForwardVector;
        float Charge = 0.f;
        float Remaining = 0.f;
        bool bDojoShot = false;
    };

    struct FBatch
    {
        TArray<FTransform> Transforms;
    };

    void CreatePresentation();
    void CreateBatch(int32 Batch, const TCHAR* Name, UStaticMesh& Mesh,
        UMaterialInterface& Parent, const FLinearColor& Color, int32 Count);
    void Present();
    const FUnit* FindCrowdViewLead() const;
    void PresentChi();
    void AdvanceChi(float Seconds);
    void AdvanceChiShot(FChiShot& Shot, float Seconds);
    bool EmitChiShot(const FVector& Hand, const FVector& Direction, float Charge);
    void Step(float Seconds);
    bool SpawnUnit(int32 Index, const FVector& Location);
    void SendWave();
    void BeginSiege(const TCHAR* Reason);
    void PickTarget(int32 Index, const FVector& PilotLocation);
    void UpdateUnit(int32 Index, const FVector& PilotLocation, float Seconds, bool bMayCuePilot, bool bMayCuePilotAir);
    void UpdateLaunched(FUnit& Unit, float Seconds);
    void UpdateDojoTarget(float Seconds);
    bool CanPilotContact(int32 Slot) const;
    bool IsPilotInSpectrumSanctuary() const;
    bool CrossesSpectrumSanctuary(const FVector& From, const FVector& To, double Padding = 0.0) const;
    FVector SpectrumGuardPost(int32 Index) const;
    bool IsPracticeUnit(const FUnit& Unit) const;
    static bool IsDojoCourtPosition(const FVector& Position);
    void SeedJuggle(FUnit& Unit, const FVector& Aim);
    bool IsBreachReady(const FUnit& Unit) const;
    bool FindBreachPursuitPath(const FUnit& Unit, const FVector& Start, TOptional<FVector>& Waypoint) const;
    const FUnit* ReadLastBreach() const;
    void FinishPracticeLanding(const FUnit& Unit);
    bool HitJuggleFollowUp(EStrike Strike, const FVector& Origin);
    bool TryTrackedJuggleRehit(int32 Slot, const FVector& Contact);
    const FUnit* ReadJuggleTarget(double MinHeight = 31.0) const;
    static const FRivalAttack& GetRivalAttack(ERivalMove Move);
    void AdvanceRivalStrike(FUnit& Unit, const FRivalAttack& Attack, float Seconds);
    void ResolveSwing(int32 Index, const FVector& PilotLocation);
    bool TryBraceAgainst(FUnit& Unit, const FVector& Origin, EStrike Strike);
    void ResolvePilotAttack();
    void FinishMixedFinisher(const TCHAR* Result, const TCHAR* Cue, uint64 Spawn);
    bool SweepMixedFinisher(const FVector& Center, const FVector& Limb, float ClipTime);
    bool TryBlockRivalStrike(int32 Slot, const FVector& PilotLocation, bool bHeavy);
    void TryArmDojoGuardDrill();
    void ResolveGuardReturn();
    void SetGroundCombatCue(const TCHAR* Cue);
    int32 FindTapTarget(const FStrikeProfile& Profile, const FVector& Origin, const FVector& Aim) const;
    void InterruptTapTarget(const FUnit& Unit);
    ETrackedStrikeResult ResolveTrackedGroundContact(int32 Slot, const FVector& From, const FVector& Contact,
        const FVector& Direction, ARiverlightSkyCombat& Combat);
    void ChargeRailBurst(int32 Amount);
    void PresentRailBurst(const FVector& Origin, const FVector& Aim, const FStrikeProfile& Profile);
    static const FStrikeProfile& GetStrikeProfile(EStrike Strike);
    void ApplyCleanUnitDamage(FUnit& Unit, int32 Damage);
    bool ApplyPilotHit(FUnit& Unit, const FVector& Origin, const FVector& Direction, EStrike Strike,
        bool bDiveSmash = false, bool bShortRecoil = false, bool bCanStartJuggle = false, bool bWeaponCounter = false,
        int32 DamageOverride = 0);
    bool HasClearStrike(const FVector& From, const FVector& To) const;
    bool StrikeStructure(const FVector& From, const FVector& Toward, const FVector& Direction, float Strength);
    void UpdateGrab(float Seconds);
    void LaunchGrabbedHostile(const FVector& Direction);
    bool CanMoveGrabbedBody(const FVector& Start, const FVector& End) const;
    FRotator GetCombatYaw() const;
    FVector GetGrabCarryPoint() const;
    void ResolveLaunchBodyContacts(FUnit& Launched, const FVector& Start, FVector& End, double ClearDistance);
    void AddFlash(const FVector& Location, const FVector& Direction, float Radius, float Length,
        EFlashStyle Style = EFlashStyle::Trail);
    void RecordFacadeEffect(const FVector& Location, const FVector& Direction, bool bFrameFailure);
    void PresentImpact(int32 Index, const FFlash& Flash);
    bool IsAlly(int32 Index) const;
    bool IsStanding(int32 Index) const;
    double GroundAnchorZ(const FVector& Location) const;
    bool HasUpperAirPressure(const FVector& Location) const
    {
        return Location.Z - GroundAnchorZ(Location) > 1450.0;
    }
    double GetUnitGroundZ(const FUnit& Unit) const;
    bool IsElevatedFighterFloor(const FHitResult& Hit) const;
    bool CanReachMeridianFromCanopy() const;
    bool FindFighterFloor(FHitResult& Hit, const FVector& Foot, double Rise, double Drop) const;
    bool FollowFighterFloor(FUnit& Unit, FVector& Next) const;
    void SetFighterFloor(FUnit& Unit, const FHitResult& Floor) const;
    FVector FindSpacing(const FUnit& Unit) const;

    UPROPERTY() TObjectPtr<ARiverlightFlightSurveyor> Pilot;
    UPROPERTY() TObjectPtr<ARiverlightNeonBattleCity> City;
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Meshes;
    UPROPERTY() TObjectPtr<USoundBase> JabImpact;
    UPROPERTY() TObjectPtr<USoundBase> SmashImpact;
    UPROPERTY() TObjectPtr<USoundBase> CityImpact;

    FChiShot ChiShots[ChiShotSlots];
    TOptional<FChiCast> PendingChiCast;
    float ChiTapRecoveryUntil = -1.f;
    struct FWeaponAirLink
    {
        int32 Slot;
        uint64 SpawnSerial;
        uint64 LaunchSerial;
        bool bFinisher;
        FVector DriveAim;
    };

    struct FWeaponAction
    {
        ERiverlightNeonWeapon Weapon = ERiverlightNeonWeapon::Unarmed;
        ERiverlightNeonWeaponMove Move = ERiverlightNeonWeaponMove::Open;
        FTransform Previous = FTransform::Identity;
        FVector Aim = FVector::ForwardVector;
        float Elapsed = 0.f;
        TArray<uint64, TInlineAllocator<8>> Contacts;
        bool bStoppedByWorld = false;
        bool bFoundLead = false;
        uint64 CounterSpawn = 0;
        FVector CounterSetupOffset = FVector::ZeroVector;
        double CounterBladeClosestCm = TNumericLimits<double>::Max();
        bool bCounterPoseWarningLogged = false;
        uint64 GroundFollowUpSpawn = 0;
        uint64 GroundFollowUpLaunch = 0;
        TOptional<FWeaponAirLink> AirLink;
    };
    TOptional<FWeaponAction> ActiveWeapon;
    struct FWeaponGroundLink
    {
        ERiverlightNeonWeapon Weapon;
        int32 Slot;
        uint64 Spawn;
        uint64 Launch;
        float Until;
        bool bReturned;
    };
    TOptional<FWeaponGroundLink> WeaponGroundLink;
    bool SweepNeonWeapon(FWeaponAction& Action, const FTransform& From, const FTransform& To);
    const FUnit* ReadWeaponAirLink(const FWeaponAirLink& Link) const;
    void ApplyWeaponAirLink(FWeaponAction& Action, EStrike Strike, const FVector& Contact, const FVector& Direction);
    void RecordWeaponBlock(int32 AttackerSlot, double Facing, bool bHeavy, const FVector& Contact);
    struct FWeaponCounter
    {
        ERiverlightNeonWeapon Weapon;
        int32 Slot;
        uint64 Spawn;
        float Until;
    };
    TOptional<FWeaponCounter> WeaponCounter;
    ERiverlightNeonWeapon GuardWeapon = ERiverlightNeonWeapon::Unarmed;
    float GuardRaisedAt = 0.f;
    bool bWeaponGuardSpent = false;
    FVector ChiPreviewHand = FVector::ZeroVector;
    float ChiPreviewCharge = 0.f;
    enum class EJugglePhase : uint8 { Loft, Pursuit, Rehit, Slam };
    struct FJuggleWindow
    {
        int32 Slot;
        uint64 SpawnSerial;
        uint64 LaunchSerial;
        EJugglePhase Phase;
        float Until;
        bool bThroughBreach = false;
        ERiverlightNeonWeapon LoftWeapon = ERiverlightNeonWeapon::Unarmed;
    };
    TOptional<FJuggleWindow> Juggle;
    float PracticeResetRemaining = 0.f;
    float PracticeCompletionRemaining = 0.f;
    int32 PracticeCompletions = 0;
    uint64 PracticeFinisherSerial = 0;
    TArray<FUnit> Units;
    TArray<FFlash> Flashes;
    struct FForegroundRival
    {
        uint64 SpawnSerial = 0;
        bool bCutaway = false;
    };
    TArray<FForegroundRival> ForegroundRivals;
    float NextForegroundViewLog = 0.f;
    int32 LastForegroundCutawayCount = 0;
    TArray<FBatch> Batches;
    TMap<FIntPoint, int32> CrowdCells;
    FRandomStream Random;
    FVector AttackOrigin = FVector::ZeroVector;
    FVector AttackAim = FVector::ForwardVector;
    FVector GrabbedGripOffset = FVector::ZeroVector;
    float Accumulator = 0.f;
    float Elapsed = 0.f;
    float WaveClock = 0.f;
    float ReinforcementClock = 0.f;
    float PilotCooldown = 0.f;
    float PendingAttackTime = 0.f;
    float HitGrace = 0.f;
    float NextUpperAirCue = 0.f;
    float GuardFlash = 0.f;
    float UnarmedGuardUntil = -1.f;
    float GroundCombatCueUntil = -1.f;
    const TCHAR* GroundCombatCue = nullptr;
    uint32 DamageInterruptSerial = 0;
    struct FGuardReturn
    {
        int32 Slot;
        uint64 SpawnSerial;
        float Until;
    };
    TOptional<FGuardReturn> GuardReturnOffer;
    TOptional<FGuardReturn> PendingGuardReturn;
    bool HasGuardReturnContact(const FGuardReturn& Return, const FVector& Origin, const FVector& Aim) const;
    float RecoveryClock = 0.f;
    float PursuitFollowUpUntil = -1.f;
    float GrabTimeRemaining = 0.f;
    float GrabCooldown = 0.f;
    uint64 NextPlayerLaunchSerial = 0;
    uint64 NextUnitSpawnSerial = 0;
    uint64 GrabbedSpawnSerial = 0;
    uint64 PursuitLaunchSerial = 0;
    uint64 AirDriveLaunchSerial = 0;
    ERiverlightNeonWeapon AirDriveWeapon = ERiverlightNeonWeapon::Unarmed;
    float AirDriveBreachCueUntil = -1.f;
    float AirDriveCrossedCueUntil = -1.f;
    struct FAirDriveOpening
    {
        FVector Impact;
        FVector Direction;
        FBox RemovedBounds;
    };
    TOptional<FAirDriveOpening> AirDriveOpening;
    struct FTapTarget
    {
        int32 Slot;
        uint64 SpawnSerial;
        uint64 LaunchSerial;
    };
    TOptional<FTapTarget> TapTarget;
    struct FMixedFinisherPose
    {
        TWeakObjectPtr<UAnimSequence> Sequence;
        TWeakObjectPtr<UAnimMontage> Montage;
        FTransform PreviousMeshTransform;
        float ClipTime = 0.0f;
    };
    TOptional<FMixedFinisherPose> MixedFinisherPose;
    int32 PursuitSlot = INDEX_NONE;
    ERiverlightNeonWeapon PursuitWeapon = ERiverlightNeonWeapon::Unarmed;
    int32 LastBreachSlot = INDEX_NONE;
    TOptional<FVector> PursuitWaypoint;
    int32 GrabbedSlot = INDEX_NONE;
    int32 PilotHealth = 100;
    int32 LastHostileImpactPercent = INDEX_NONE;
    int32 Wave = 0;
    int32 Defeated = 0;
    int32 PlayerLaunches = 0;
    int32 LaunchBodyContacts = 0;
    int32 PlayerBlocks = 0;
    int32 RivalBlocks = 0;
    int32 RailCharge = 0;
    int32 FlashCursor = 0;
    int32 FacadeFlashCursor = 0;
    bool bGuard = false;
    bool bSiegeStarted = false;
    EStrike PendingStrike = EStrike::Jab;
    ETapBeat PendingTapBeat = ETapBeat::None;
    bool bMovementAimedTap = false;
    bool bPendingTrackedTap = false;
    bool bRequestedAttack = false;
    bool bAssetsReady = false;
    bool bGrabbedByGrip = false;
};
