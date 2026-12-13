#include "RiverlightSkyCombat.h"

#include "RiverlightDojoFighter.h"
#include "RiverlightCourtyardCombo.h"
#include "RiverlightDojoFlight.h"
#include "RiverlightFlightSurveyor.h"
#include "RiverlightVRoidAppearance.h"
#include "RiverlightNeonBattleCity.h"
#include "RiverlightNeonBattleDirector.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightSky, Log, All);

namespace
{
    const FVector SkyRivalOrigin(-2200.0, 0.0, 496.0);
    const FVector AcademyRivalOrigin(410.0, 0.0, 496.0);
    constexpr double NeonChiFullChargeSeconds = .92;
    constexpr double NeonChiChargedReleaseSeconds = .46;
    constexpr double NeonChiTapBufferSeconds = .30;
    constexpr float SkyHandStartup = 0.205f;
    constexpr float SkyHandClosing = 0.31f;
    constexpr float SkyMeleeDuration = 0.73f;
    constexpr float SkyRivalCueDuration = 0.48f;
    constexpr float SkyPulseChargeDuration = 0.18f;
    constexpr double SkyPulseSpeed = 2200.0;
    constexpr double SkyPulseRadius = 28.0;
    constexpr double SkyPulseMaximumTravel = 2900.0;
    constexpr double SkyHandRadius = 27.0;
    constexpr double SkyInputMeleeRange = 430.0;
    constexpr double SkyAssistConeDegrees = 26.0;
    constexpr double PursuitSpeedCmPerSecond = 1400.0;
    constexpr double PursuitWaypointToleranceCm = 85.0;
    constexpr double PursuitHandoffDistanceCm = 2400.0;
    constexpr double PursuitLockDistanceCm = 5500.0;
    constexpr double PursuitLockConeDegrees = 64.0;

    using ENeonStrike = ARiverlightNeonBattleDirector::EStrike;
    enum class ENeonTapPose : uint8
    {
        LowHand, Cross, JabFinish, HighHand, HighHook, Uppercut,
        LowLeg, Shin, LowSweep, Arc, HighSnap, HighWheel, Backfist, HeelCheck,
        DrivingStraight, SideKickFinish, GuardReturn
    };
    struct FNeonTapMove
    {
        const TCHAR* Clip;
        ENeonStrike Strike;
        float Rate;
        float Hold;
    };
    constexpr FNeonTapMove NeonTapMoves[] = {
        {TEXT("MM_Attack_01"), ENeonStrike::Jab, 2.6f, .23f},
        {TEXT("MM_RelayTapLowHand"), ENeonStrike::Cross, 1.92f, .26f},
        {TEXT("MM_RelayTapGroupCrossPalm"), ENeonStrike::JabFinisher, 1.75f, .39f},
        {TEXT("MM_RelayTapHighHand"), ENeonStrike::HighPunch, 1.60f, .33f},
        {TEXT("MM_RelayTapHighHook"), ENeonStrike::HighHook, 1.67f, .36f},
        {TEXT("MM_RelayTapLeverUppercut"), ENeonStrike::LiftPunch, 1.88f, .47f},
        {TEXT("MM_RelayTapLowLeg"), ENeonStrike::LowKick, 1.50f, .40f},
        {TEXT("MM_RelayTapShin"), ENeonStrike::ShinKick, 1.59f, .40f},
        {TEXT("MM_RelayTapSweep"), ENeonStrike::LowSweep, 1.49f, .50f},
        {TEXT("MM_RelayTapArcKick"), ENeonStrike::SweepKick, 1.49f, .55f},
        {TEXT("MM_RelayTapHighSnap"), ENeonStrike::HighSnap, 1.36f, .49f},
        {TEXT("MM_RelayTapHighWheel"), ENeonStrike::HighWheel, 1.67f, .57f},
        {TEXT("MM_RelayTapLowBackfist"), ENeonStrike::Backfist, 1.60f, .48f},
        {TEXT("MM_RelayTapHeelCheck"), ENeonStrike::HeelCheck, 1.43f, .57f},
        {TEXT("MM_RelayTapDrive"), ENeonStrike::DrivingStraight, 1.50f, .47f},
        {TEXT("MM_AcademySideKick"), ENeonStrike::SideKickFinish, 1.55f, .58f},
        {TEXT("MM_RelayGuardReturn"), ENeonStrike::GuardReturn, 1.25f, .40f},
    };
    static_assert(UE_ARRAY_COUNT(NeonTapMoves) == static_cast<int32>(ENeonTapPose::GuardReturn) + 1);

    void SkyPlay(USkeletalMeshComponent& Mesh, UAnimSequence* Sequence, bool bLoop, float Rate = 1.f)
    {
        if (Sequence)
        {
            Mesh.PlayAnimation(Sequence, bLoop);
            Mesh.SetPlayRate(Rate);
        }
    }

    FVector SkyTrimHand(const FVector& Previous, const FVector& Current, float Before, float Seconds, float Bound)
    {
        const double Alpha = FMath::Clamp((Bound - Before) / FMath::Max(0.0001f, Seconds), 0.f, 1.f);
        return FMath::Lerp(Previous, Current, Alpha);
    }
}

ARiverlightSkyRival::ARiverlightSkyRival()
{
    Body = CreateDefaultSubobject<UCapsuleComponent>(TEXT("SkyRivalCapsule"));
    Body->InitCapsuleSize(36.f, 94.f);
    Body->SetCollisionProfileName(TEXT("Pawn"));
    Body->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    Body->SetGenerateOverlapEvents(false);
    SetRootComponent(Body);

    static ConstructorHelpers::FObjectFinder<USkeletalMesh> SkyManny(
        TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
    Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("SkyRivalRig"));
    Mesh->SetupAttachment(Body);
    Mesh->SetSkeletalMesh(SkyManny.Object);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetRelativeLocation(FVector(0.0, 0.0, -94.0));
    Mesh->SetRelativeRotation(FRotator(0.0, -90.0, 0.0));
    Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
}

void ARiverlightSkyRival::BeginPlay()
{
    Super::BeginPlay();
    if (UMaterialInstanceDynamic* Tint = Mesh->CreateDynamicMaterialInstance(0))
    {
        Tint->SetVectorParameterValue(TEXT("Paint Tint"), FLinearColor(0.84f, 0.155f, 0.044f));
    }
}

ARiverlightSkyCombat::ARiverlightSkyCombat()
{
    RivalOrigin = SkyRivalOrigin;
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("SkyCombatVisualRoot"));
    RootComponent->SetMobility(EComponentMobility::Movable);

    static ConstructorHelpers::FObjectFinder<UAnimSequence> SkyHover(
        TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Jump/MM_Fall_Loop.MM_Fall_Loop"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> SkyPunch(
        TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_01.MM_Attack_01"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> SkyGuard(
        TEXT("/Game/Characters/Mannequins/Anims/Rifle/MF_Rifle_Idle_ADS.MF_Rifle_Idle_ADS"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> SkyRecoil(
        TEXT("/Game/Characters/Mannequins/Anims/Rifle/HitReact/MM_HitReact_Front_Lgt_01.MM_HitReact_Front_Lgt_01"));
    HoverPose = SkyHover.Object;
    PunchPose = SkyPunch.Object;
    GuardPose = SkyGuard.Object;
    ReceivePose = SkyRecoil.Object;

}

ARiverlightNeonBattleCity* ARiverlightSkyCombat::GetNeonCity() const
{
    return NeonCity.Get();
}

void ARiverlightSkyCombat::SetRealmTravelSuspended(bool bSuspended)
{
    if (NeonBattle)
    {
        if (bSuspended) { RestoreGroundStrikeFacing(); }
        SetActorTickEnabled(!bSuspended);
        NeonBattle->SetActorTickEnabled(!bSuspended);
    }
}

void ARiverlightSkyCombat::ConfigureNeonBattle(ARiverlightNeonBattleCity& City)
{
    NeonCity = &City;
    NeonBattle = GetWorld()->SpawnActor<ARiverlightNeonBattleDirector>();
    if (NeonBattle)
    {
        NeonBattle->Configure(City);
        LoadNeonWeaponPoses();
        NeonSmashPose = LoadObject<UAnimSequence>(nullptr,
            TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_RelayTapHighHammer.MM_RelayTapHighHammer"));
        NeonGroundGuardPose = LoadObject<UAnimSequence>(nullptr,
            TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_AcademyUnarmedGuard.MM_AcademyUnarmedGuard"));
        NeonTapPoses.Reset(UE_ARRAY_COUNT(NeonTapMoves));
        for (const auto& Move : NeonTapMoves)
        {
            const FString Path = FString::Printf(
                TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/%s.%s"), Move.Clip, Move.Clip);
            NeonTapPoses.Add(LoadObject<UAnimSequence>(nullptr, *Path));
        }
        NeonDriveKick = LoadObject<UAnimSequence>(nullptr,
            TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_RelayTapRunningKick.MM_RelayTapRunningKick"));
        NeonBoostKick = LoadObject<UAnimSequence>(nullptr,
            TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_NeonBoostKick.MM_NeonBoostKick"));
        NeonWallRunKick = LoadObject<UAnimSequence>(nullptr,
            TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_NeonWallRunKick.MM_NeonWallRunKick"));
        NeonRailBurst = LoadObject<UAnimSequence>(nullptr,
            TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_NeonRailBurst.MM_NeonRailBurst"));
        NeonThrowPose = LoadObject<UAnimSequence>(nullptr,
            TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_RelaySideThrow.MM_RelaySideThrow"));
        NeonAirRehitPose = LoadObject<UAnimSequence>(nullptr,
            TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_RelayDescendingPalm.MM_RelayDescendingPalm"));
        NeonAirSlamPose = LoadObject<UAnimSequence>(nullptr,
            TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_RelayHeelDrop.MM_RelayHeelDrop"));
        NeonChiTapPose = LoadObject<UAnimSequence>(nullptr,
            TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_NeonChiTap.MM_NeonChiTap"));
        NeonChiHoldPose = LoadObject<UAnimSequence>(nullptr,
            TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_NeonChiChargeHold.MM_NeonChiChargeHold"));
        NeonChiChargedPose = LoadObject<UAnimSequence>(nullptr,
            TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_NeonChiCharged.MM_NeonChiCharged"));
    }
}

int32 ARiverlightSkyCombat::GetNeonHostileCount() const
{
    return NeonBattle ? NeonBattle->GetEnemyCount() : 0;
}

bool ARiverlightSkyCombat::TryNeonPursuit()
{
    if (!NeonBattle || !FlightPilot || bGuard || bPlayingWeaponPose || IsNeonChiCharging()
        || !FlightPilot->TryBeginNeonPursuit(FlightPilot->IsNeonXRActive()
            ? ERiverlightNeonWeapon::Unarmed : NeonWeapon))
    {
        return false;
    }
    StopDojoPilotPose();
    NeonInputs.Reset();
    QueuedWeaponMoves.Reset();
    NeonPoseSeconds = 0.f;
    bNeonPursuitWasActive = true;
    return true;
}

bool ARiverlightSkyCombat::CanBeginNeonTraversal() const
{
    return NeonBattle && !bGuard && !IsNeonChiCharging() && !NeonTraversalStrike && NeonInputs.IsEmpty()
        && NeonPoseSeconds <= 0.f && NeonBattle->CanBeginTraversal();
}

void ARiverlightSkyCombat::ResolveNeonTraversal(bool bLanded)
{
    const TOptional<ENeonAttack> FollowUp = NeonTraversalStrike;
    NeonTraversalStrike.Reset();
    NeonChainBeat = 0;
    NeonChainLinkSeconds = 0.f;
    if (bLanded && FollowUp && Pilot && !bGuard && NeonBattle && NeonBattle->CanBeginAttack())
    {
        CommitNeonStrike(FollowUp.GetValue());
    }
}

FString ARiverlightSkyCombat::TryNeonDriveKick()
{
    return BeginNeonStrike(ENeonAttack::DriveKick);
}

FString ARiverlightSkyCombat::TryNeonRailBurst()
{
    if (!NeonBattle || !NeonRailBurst)
    {
        return TEXT("Rail Burst unavailable");
    }
    if (NeonBattle->GetRailCharge() < 100)
    {
        return TEXT("Charge Rail Burst with hits and guards");
    }
    return BeginNeonStrike(ENeonAttack::RailBurst);
}

bool ARiverlightSkyCombat::CanContinueNeonChi(bool bTracked) const
{
    return NeonBattle && FlightPilot && !bGuard && !HasNeonWeapon() && !bPlayingWeaponPose
        && NeonInputs.IsEmpty() && !NeonTraversalStrike && FlightPilot->IsNeonXRActive() == bTracked
        && !FlightPilot->IsNeonBattleLaunched() && !FlightPilot->IsNeonPursuing()
        && !FlightPilot->IsNeonWallRunning() && !FlightPilot->IsNeonVaulting() && !FlightPilot->IsNeonLedgeTraversing()
        && (NeonBattle->CanBeginAttack() || (!bTracked && NeonBattle->CanBufferNeonChiTap()));
}

bool ARiverlightSkyCombat::IsNeonChiIntentCurrent() const
{
    return NeonBattle && ChiIntentDamageSerial == NeonBattle->GetDamageInterruptSerial()
        && bChiIntentInDojo == NeonBattle->IsDojoTraining();
}

bool ARiverlightSkyCombat::BeginNeonChi(const FTransform* TrackedHand)
{
    const bool bTracked = TrackedHand != nullptr;
    if (!CanContinueNeonChi(bTracked) || IsNeonChiCharging() || BufferedChiTap
        || (NeonPoseSeconds > 0.f && (bTracked || !NeonBattle->CanBufferNeonChiTap()))
        || !NeonChiTapPose || !NeonChiHoldPose || !NeonChiChargedPose)
    {
        return false;
    }
    ChiChargeStartedAt = GetWorld()->GetTimeSeconds();
    ChiIntentDamageSerial = NeonBattle->GetDamageInterruptSerial();
    bChiIntentInDojo = NeonBattle->IsDojoTraining();
    NeonBattle->CancelWeaponCounter();
    bChiNeedsTrackedHand = bTracked;
    if (TrackedHand)
    {
        UpdateNeonChiHand(*TrackedHand);
    }
    return true;
}

float ARiverlightSkyCombat::GetNeonChiCharge() const
{
    return IsNeonChiCharging() ? static_cast<float>(FMath::Clamp(
        (GetWorld()->GetTimeSeconds() - ChiChargeStartedAt) / NeonChiFullChargeSeconds, 0.0, 1.0)) : 0.f;
}

void ARiverlightSkyCombat::UpdateNeonChiHand(const FTransform& TrackedHand)
{
    if (IsNeonChiCharging() && bChiNeedsTrackedHand && NeonBattle)
    {
        const FVector Muzzle = TrackedHand.GetLocation() + TrackedHand.GetUnitAxis(EAxis::X) * 16.0;
        NeonBattle->SetNeonChiPreview(Muzzle, GetNeonChiCharge());
    }
}

void ARiverlightSkyCombat::EndNeonChiHold()
{
    ChiChargeStartedAt = -1.0;
    bChiNeedsTrackedHand = false;
    if (NeonBattle)
    {
        NeonBattle->ClearNeonChiPreview();
    }
    if (bChiHoldPose)
    {
        bChiHoldPose = false;
        if (IsPilotInFlight())
        {
            PlayNeonPose(HoverPose.Get(), 1.f, true);
        }
        else
        {
            StopDojoPilotPose();
        }
    }
}

void ARiverlightSkyCombat::CancelNeonChi()
{
    if (IsNeonChiCharging() || BufferedChiTap)
    {
        UE_LOG(LogRiverlightSky, Display, TEXT("Neon chi intent cancelled held=%d buffered=%d."),
            IsNeonChiCharging(), BufferedChiTap.IsSet());
    }
    BufferedChiTap.Reset();
    EndNeonChiHold();
    if (NeonBattle)
    {
        NeonBattle->CancelNeonChiCast();
    }
}

FString ARiverlightSkyCombat::ReleaseNeonChi(const FTransform* TrackedHand)
{
    if (!IsNeonChiCharging())
    {
        return {};
    }
    const bool bTracked = TrackedHand != nullptr;
    const bool bEligible = bChiNeedsTrackedHand == bTracked && IsNeonChiIntentCurrent()
        && CanContinueNeonChi(bTracked);
    const double Now = GetWorld()->GetTimeSeconds();
    const float Charge = Now - ChiChargeStartedAt >= NeonChiChargedReleaseSeconds ? GetNeonChiCharge() : 0.f;
    EndNeonChiHold();
    if (!bEligible)
    {
        return {};
    }
    const FVector Aim = FlightPilot->GetNeonCombatAim();
    if (NeonPoseSeconds <= 0.f && NeonBattle->CanBeginAttack())
    {
        return CommitNeonChiRelease(Aim, TrackedHand, Charge);
    }
    if (!bTracked && Charge == 0.f && NeonBattle->CanBufferNeonChiTap() && !BufferedChiTap)
    {
        BufferedChiTap.Emplace(FBufferedChiTap{Aim, Now + NeonChiTapBufferSeconds});
        UE_LOG(LogRiverlightSky, Display, TEXT("Neon chi tap buffered window=%.2f."), NeonChiTapBufferSeconds);
    }
    return {};
}

FString ARiverlightSkyCombat::CommitNeonChiRelease(const FVector& Aim, const FTransform* TrackedHand, float Charge)
{
    if (!NeonBattle->TryCastNeonChi(Aim, TrackedHand, Charge))
    {
        return {};
    }
    const bool bCharged = Charge > 0.f;
    NeonChainLinkSeconds = 0.f;
    NeonChainBeat = 0;
    NeonPoseSeconds = bCharged ? .70f : .25f;
    NeonMoveCue = bCharged ? TEXT("Charged chi") : TEXT("Chi bolt");
    if (!TrackedHand)
    {
        if (Aim.SizeSquared2D() > .01)
        {
            FlightPilot->SetActorRotation(FRotator(0, Aim.Rotation().Yaw, 0));
        }
        PlayNeonPose(bCharged ? NeonChiChargedPose.Get() : NeonChiTapPose.Get(), bCharged ? 1.f : 1.45f, false);
        FlightPilot->PulseNeonBattleCamera(bCharged ? 3.0f : .6f);
    }
    return NeonMoveCue;
}

void ARiverlightSkyCombat::TickNeonChiCharge()
{
    if (!IsNeonChiCharging() && !BufferedChiTap)
    {
        return;
    }
    if (!IsNeonChiIntentCurrent() || !CanContinueNeonChi(bChiNeedsTrackedHand))
    {
        CancelNeonChi();
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (BufferedChiTap)
    {
        if (BufferedChiTap->ExpiresAt < Now)
        {
            BufferedChiTap.Reset();
            UE_LOG(LogRiverlightSky, Display, TEXT("Neon chi buffered tap expired."));
        }
        else if (NeonPoseSeconds <= 0.f && NeonBattle->CanBeginAttack())
        {
            const FVector Aim = BufferedChiTap->Aim;
            BufferedChiTap.Reset();
            const FString Result = CommitNeonChiRelease(Aim, nullptr, 0.f);
            UE_LOG(LogRiverlightSky, Display, TEXT("Neon chi buffered tap committed=%d."), !Result.IsEmpty());
        }
        return;
    }
    if (bChiNeedsTrackedHand || NeonPoseSeconds > 0.f || !NeonBattle->CanBeginAttack())
    {
        return;
    }

    if (!bChiHoldPose && Now - ChiChargeStartedAt >= .16)
    {
        bChiHoldPose = true;
        PlayNeonPose(NeonChiHoldPose.Get(), 1.f, true);
    }
    if (auto* Mesh = FlightPilot->GetMesh(); Mesh && Mesh->DoesSocketExist(TEXT("hand_r")))
    {
        const FVector At = Mesh->GetSocketLocation(TEXT("hand_r")) + FlightPilot->GetNeonCombatAim() * 16.0;
        NeonBattle->SetNeonChiPreview(At, GetNeonChiCharge());
    }
}

FString ARiverlightSkyCombat::TryNeonTap(ERelayTap Tap)
{
    if (HasNeonWeapon() && FlightPilot && !FlightPilot->IsNeonXRActive())
    {
        using EMove = ERiverlightNeonWeaponMove;
        if (Tap == ERelayTap::LP) { return RequestNeonWeaponMove(EMove::Open); }
        if (Tap == ERelayTap::HP) { return RequestNeonWeaponMove(EMove::Power); }
        if (Tap == ERelayTap::HK) { return RequestNeonWeaponMove(EMove::Lift); }
    }
    switch (Tap)
    {
        case ERelayTap::LP: return BeginNeonStrike(ENeonAttack::Jab);
        case ERelayTap::HP: return BeginNeonStrike(ENeonAttack::HighPunch);
        case ERelayTap::LK: return BeginNeonStrike(ENeonAttack::LowKick);
        case ERelayTap::HK: return BeginNeonStrike(ENeonAttack::ArcKick);
    }
    return GetCombatStatus();
}

bool ARiverlightSkyCombat::HasNeonGrab() const
{
    return NeonBattle && NeonBattle->HasGrabbedHostile();
}

void ARiverlightSkyCombat::CancelNeonGrab()
{
    if (NeonBattle)
    {
        NeonBattle->CancelGrab();
    }
}

FString ARiverlightSkyCombat::TryNeonGrab(const FVector* ContactPoint)
{
    if (!NeonBattle || !FlightPilot)
    {
        return {};
    }
    if (FlightPilot->IsNeonVaulting() || FlightPilot->IsNeonLedgeTraversing())
    {
        return TEXT("Land to grab");
    }
    if (IsNeonChiCharging() || BufferedChiTap)
    {
        CancelNeonChi();
    }
    const bool bHeldBefore = HasNeonGrab();
    const FVector Aim = FlightPilot->GetNeonCombatAim();
    const FString Result = NeonBattle->TryGrabOrThrow(Aim, ContactPoint);
    const bool bHeldAfter = HasNeonGrab();
    if (bHeldBefore != bHeldAfter)
    {
        NeonInputs.Reset();
        NeonChainBeat = 0;
        NeonChainLinkSeconds = 0.f;
        NeonPoseSeconds = bHeldAfter ? .36f : .47f;
        NeonMoveCue = Result;
        if (!FlightPilot->IsNeonXRActive())
        {
            Pilot->SetActorRotation(FRotator(0, Aim.Rotation().Yaw, 0));
            PlayNeonPose(bHeldAfter ? PunchPose.Get() : NeonThrowPose.Get(), bHeldAfter ? 1.9f : 2.45f, false);
            FlightPilot->PulseNeonBattleCamera(bHeldAfter ? 2.f : 7.f);
        }
    }
    return Result;
}

void ARiverlightSkyCombat::BeginPlay()
{
    Super::BeginPlay();
    if (GetNetMode() == NM_DedicatedServer || NeonBattle)
    {
        return;
    }
    auto* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    auto* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Sphere || !Material)
    {
        UE_LOG(LogRiverlightSky, Error, TEXT("Sky Court could not load its flight effects."));
        return;
    }
    const auto MakeEffect = [this, Sphere, Material](const TCHAR* Name, const FLinearColor& Color)
    {
        auto* Shape = NewObject<UStaticMeshComponent>(this, FName(Name));
        AddInstanceComponent(Shape);
        Shape->SetupAttachment(GetRootComponent());
        Shape->SetMobility(EComponentMobility::Movable);
        Shape->SetStaticMesh(Sphere);
        Shape->SetCollisionProfileName(TEXT("NoCollision"));
        Shape->SetGenerateOverlapEvents(false);
        Shape->SetCanEverAffectNavigation(false);
        Shape->SetCastShadow(false);
        Shape->SetHiddenInGame(true);
        auto* Tint = UMaterialInstanceDynamic::Create(Material, Shape);
        Tint->SetVectorParameterValue(TEXT("Color"), Color);
        Shape->SetMaterial(0, Tint);
        Shape->RegisterComponent();
        return Shape;
    };
    PulseCore = MakeEffect(TEXT("SkyPulseCore"), FLinearColor(1.0f, 0.61f, 0.085f));
    PulseWake = MakeEffect(TEXT("SkyPulseWake"), FLinearColor(1.0f, 0.25f, 0.032f));
    RivalCue = MakeEffect(TEXT("SkyRivalWarning"), FLinearColor(1.0f, 0.42f, 0.053f));
    GuardRing = MakeEffect(TEXT("SkyGuardLight"), FLinearColor(0.06f, 0.78f, 0.95f));
    ContactFlash = MakeEffect(TEXT("SkyContactFlash"), FLinearColor(1.0f, 0.73f, 0.22f));
}

void ARiverlightSkyCombat::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    RestoreGroundStrikeFacing();
    if (!PursuitWaypoints.IsEmpty() && EndPlayReason == EEndPlayReason::Destroyed && IsValid(Rival.Get()))
    {
        Rival->Destroy();
    }
    Super::EndPlay(EndPlayReason);
}

void ARiverlightSkyCombat::BindPilot(ARiverlightFlightSurveyor& NewPilot)
{
    if (NeonBattle)
    {
        Pilot = &NewPilot;
        FlightPilot = &NewPilot;
        AddTickPrerequisiteActor(&NewPilot);
        AddTickPrerequisiteComponent(NewPilot.GetMesh());
        NewPilot.UseNeonBattleFlight(*NeonBattle, *this);
        NeonBattle->BindPilot(NewPilot);
        return;
    }
    bLunarCombat = false;
    PursuitWaypoints.Reset();
    FlightPilot = &NewPilot;
    DojoPilot = nullptr;
    DojoFlight = nullptr;
    RivalOrigin = SkyRivalOrigin;
    BindPilotActor(NewPilot);
}

void ARiverlightSkyCombat::BindDojoPilot(ARiverlightDojoFighter& NewPilot, URiverlightDojoFlight& NewFlight)
{
    bLunarCombat = false;
    PursuitWaypoints.Reset();
    BindDojoPilotAt(NewPilot, NewFlight, AcademyRivalOrigin);
}

void ARiverlightSkyCombat::BindLunarPilot(ARiverlightDojoFighter& NewPilot, URiverlightDojoFlight& NewFlight,
    const FVector& CourtOrigin, const FVector& RivalOffset)
{
    bLunarCombat = true;
    LunarCourtOrigin = CourtOrigin;
    NewFlight.ConfigureLunarFlight(CourtOrigin);
    BindDojoPilotAt(NewPilot, NewFlight, PursuitWaypoints.IsEmpty() ? CourtOrigin + RivalOffset : PursuitWaypoints[0]);
}

void ARiverlightSkyCombat::ConfigureLunarPursuit(const TArray<FVector>& WorldWaypoints)
{
    if (!Pilot && WorldWaypoints.Num() > 1)
    {
        PursuitWaypoints = WorldWaypoints;
    }
}

void ARiverlightSkyCombat::BindDojoPilotAt(ARiverlightDojoFighter& NewPilot, URiverlightDojoFlight& NewFlight,
    const FVector& NewRivalOrigin)
{
    FlightPilot = nullptr;
    DojoPilot = &NewPilot;
    DojoFlight = &NewFlight;
    RivalOrigin = NewRivalOrigin;
    PilotHealth = NewPilot.GetHealth();
    BindPilotActor(NewPilot);
}

void ARiverlightSkyCombat::BindPilotActor(ACharacter& NewPilot)
{
    if (Pilot && Pilot != &NewPilot)
    {
        StopDojoPilotPose();
        RemoveTickPrerequisiteActor(Pilot);
        RemoveTickPrerequisiteComponent(Pilot->GetMesh());
    }
    Pilot = &NewPilot;
    AddTickPrerequisiteActor(Pilot);
    AddTickPrerequisiteComponent(Pilot->GetMesh());
    if (!Rival)
    {
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
        Rival = GetWorld()->SpawnActor<ARiverlightSkyRival>(RivalOrigin, FRotator(0.0, 180.0, 0.0), Spawn);
        if (Rival)
        {
            AddTickPrerequisiteComponent(Rival->GetMesh());
            SkyPlay(*Rival->GetMesh(), HoverPose, true);
        }
    }
    if (DojoFlight)
    {
        ShowDojoRival(bWasFlying);
    }
    Feedback = TEXT("Take off to begin air sparring.");
    LogSky(TEXT("ready"), FString::Printf(TEXT("rival_present=%d"), HasRival()));
}

FVector ARiverlightSkyCombat::GetRivalPosition() const
{
    return Rival ? Rival->GetActorLocation() : RivalOrigin;
}

uint32 ARiverlightSkyCombat::GetRivalUniqueId() const
{
    return IsValid(Rival.Get()) ? Rival->GetUniqueID() : 0;
}

bool ARiverlightSkyCombat::IsPursuitRouteComplete() const
{
    return !PursuitWaypoints.IsEmpty() && PursuitWaypoint == PursuitWaypoints.Num();
}

int32 ARiverlightSkyCombat::GetPursuitWaypoint() const
{
    return FMath::Min(PursuitWaypoint, PursuitWaypoints.Num() - 1);
}

int32 ARiverlightSkyCombat::GetPilotHealth() const
{
    return NeonBattle ? NeonBattle->GetPilotHealth() : (DojoPilot ? DojoPilot->GetHealth() : PilotHealth);
}

bool ARiverlightSkyCombat::IsPilotInFlight() const
{
    if (DojoFlight)
    {
        return DojoFlight->IsInFlight() && !DojoFlight->IsTakingOff() && !DojoFlight->IsLanding();
    }
    return FlightPilot && FlightPilot->IsInFlight();
}

double ARiverlightSkyCombat::GetPilotAirspeedMps() const
{
    return DojoFlight ? DojoFlight->GetAirspeedMps() : FlightPilot->GetAirspeedMps();
}

void ARiverlightSkyCombat::PlayPilotPose(UAnimSequence* Sequence, bool bLoop, float Rate)
{
    if (!Pilot || !Sequence)
    {
        return;
    }
    if (!DojoPilot)
    {
        SkyPlay(*Pilot->GetMesh(), Sequence, bLoop, Rate);
        return;
    }

    // The Academy uses the same animation blueprint and retarget source on both sides of takeoff.
    StopDojoPilotPose();
    if (UAnimInstance* Animation = Pilot->GetMesh()->GetAnimInstance())
    {
        DojoPilotMontage = Animation->PlaySlotAnimationAsDynamicMontage(Sequence, TEXT("DefaultSlot"),
            0.085f, 0.12f, Rate, bLoop ? 500 : 1);
    }
}

void ARiverlightSkyCombat::StopDojoPilotPose()
{
    if (Pilot && DojoPilotMontage)
    {
        if (UAnimInstance* Animation = Pilot->GetMesh()->GetAnimInstance())
        {
            Animation->Montage_Stop(0.10f, DojoPilotMontage);
        }
    }
    DojoPilotMontage = nullptr;
}

void ARiverlightSkyCombat::ShowDojoRival(bool bVisible)
{
    if (Rival)
    {
        const bool bShown = bVisible || !PursuitWaypoints.IsEmpty();
        Rival->SetActorHiddenInGame(!bShown);
        Rival->SetActorEnableCollision(bVisible && RivalHealth > 0);
        Rival->GetMesh()->SetComponentTickEnabled(bShown);
    }
}

bool ARiverlightSkyCombat::IsPulseVisible() const
{
    return bPulseMoving || PilotAction == EPilotAction::Charging;
}

bool ARiverlightSkyCombat::TryReadNeonDiveCue(FVector& Direction, float& TimeToContact) const
{
    return IsValid(NeonBattle.Get()) && NeonBattle->TryReadNeonDiveCue(Direction, TimeToContact);
}

FString ARiverlightSkyCombat::GetCombatStatus() const
{
    if (NeonBattle)
    {
        return NeonBattle->GetStatus();
    }
    return Feedback;
}

const TCHAR* ARiverlightSkyCombat::GetNeonGroundCombatCue() const
{
    return NeonBattle ? NeonBattle->GetGroundCombatCue() : nullptr;
}

FVector ARiverlightSkyCombat::CurrentAim() const
{
    if (!Pilot)
    {
        return FVector::ForwardVector;
    }
    const AController* PilotView = Pilot->GetController();
    return PilotView ? PilotView->GetControlRotation().Vector() : Pilot->GetActorForwardVector();
}

FVector ARiverlightSkyCombat::Hand(const USkeletalMeshComponent& Mesh) const
{
    return Mesh.GetSocketLocation(TEXT("hand_r"));
}

bool ARiverlightSkyCombat::CheckHandSweep(AActor& Striker, AActor& Receiver, UCapsuleComponent& Body,
    const FVector& Previous, const FVector& Current, FVector& Contact) const
{
    const FVector Center = Body.GetComponentLocation();
    const double Radius = Body.GetScaledCapsuleRadius();
    const FVector Axis = FVector::UpVector * (Body.GetScaledCapsuleHalfHeight() - Radius);
    FVector ClosestBody;
    FMath::SegmentDistToSegmentSafe(Previous, Current, Center - Axis, Center + Axis, Contact, ClosestBody);
    if (FVector::DistSquared(Contact, ClosestBody) > FMath::Square(Radius + SkyHandRadius))
    {
        return false;
    }

    FCollisionQueryParams Query(SCENE_QUERY_STAT(RiverlightSkyHand), false, &Striker);
    Query.AddIgnoredActor(&Receiver);
    FHitResult Cover;
    return !GetWorld()->SweepSingleByChannel(Cover, Previous, Contact, FQuat::Identity, ECC_Visibility,
        FCollisionShape::MakeSphere(SkyHandRadius), Query);
}

FString ARiverlightSkyCombat::Reject(const TCHAR* Event, const TCHAR* Reason, const TCHAR* Message)
{
    Feedback = Message;
    LogSky(Event, FString::Printf(TEXT("reason=%s"), Reason));
    return Feedback;
}

bool ARiverlightSkyCombat::CanBeginPilotAttack() const
{
    return IsPilotInFlight() && PilotHealth > 0 && PilotAction == EPilotAction::Idle && !bGuard && !bPulseMoving
        && (!DojoPilot || !DojoPilot->IsProjectedAttackActive());
}

FString ARiverlightSkyCombat::TryMelee()
{
    if (NeonBattle)
    {
        return TryNeonTap(ERelayTap::LP);
    }
    const TCHAR* Rejection = TEXT("melee_rejected");
    if (!IsPilotInFlight())
    {
        return Reject(Rejection, TEXT("grounded"), TEXT("Take off before trying an air strike."));
    }
    if (!Rival || PilotHealth <= 0 || RivalHealth <= 0)
    {
        return Reject(Rejection, TEXT("unavailable"), TEXT("Reset the bout to resume sparring."));
    }
    if (!CanBeginPilotAttack())
    {
        return Reject(Rejection, TEXT("busy"), TEXT("Finish the current action before striking."));
    }
    const FVector Toward = GetRivalPosition() - Pilot->GetActorLocation();
    if (Toward.SizeSquared() > FMath::Square(SkyInputMeleeRange))
    {
        return Reject(Rejection, TEXT("out_of_range"), TEXT("Close the distance before striking."));
    }
    if (FVector::DotProduct(CurrentAim().GetSafeNormal2D(), Toward.GetSafeNormal2D()) < 0.38)
    {
        return Reject(Rejection, TEXT("out_of_cone"), TEXT("Turn toward the sparring partner."));
    }
    if (!PunchPose || Pilot->GetMesh()->GetBoneIndex(TEXT("hand_r")) == INDEX_NONE)
    {
        return Reject(Rejection, TEXT("missing_rig"), TEXT("The strike rig is unavailable."));
    }

    PilotAction = EPilotAction::Melee;
    PilotActionId = ++ActionCounter;
    PilotPhaseAge = 0.f;
    bPilotHandContact = false;
    MeleeHeading = FRotator(0.0, (bAimAssisted ? Toward : CurrentAim()).Rotation().Yaw, 0.0);
    if (GetPilotAirspeedMps() < 4.0)
    {
        Pilot->SetActorRotation(MeleeHeading);
    }
    PilotPriorHand = Hand(*Pilot->GetMesh());
    bPilotHadVisibleHand = DojoPilot && DojoPilot->GetAcademyVisibleHand(PilotPriorVisibleHand);
    PlayPilotPose(PunchPose, false, 1.6f);
    Feedback = TEXT("Committed air strike");
    LogSky(TEXT("melee_begin"), FString::Printf(TEXT("action_id=%d limb=hand_r clip=%s"), PilotActionId, *PunchPose->GetName()));
    return Feedback;
}

FString ARiverlightSkyCombat::TryPulse()
{
    if (NeonBattle)
    {
        using EMove = ERiverlightNeonWeaponMove;
        if (HasNeonWeapon() && FlightPilot && !FlightPilot->IsNeonXRActive() && !NeonBattle->IsDojoTraining())
        {
            const bool bQueuedAirRehit = !QueuedWeaponMoves.IsEmpty()
                && QueuedWeaponMoves[0].Move == EMove::Open && QueuedWeaponMoves[0].bAirLinkOnly;
            const FVector Aim = FlightPilot->GetNeonCombatAim();
            if (NeonBattle->CanBufferWeaponAirLink(NeonWeapon, EMove::Power) || bQueuedAirRehit)
            {
                const bool bForward = Aim.Z > -.45 && !Aim.GetSafeNormal2D().IsNearlyZero();
                return RequestNeonWeaponMove(EMove::Power, bForward ? Aim : FVector::ZeroVector);
            }
        }
        return BeginNeonStrike(ENeonAttack::Smash);
    }
    const TCHAR* Rejection = TEXT("pulse_rejected");
    if (!IsPilotInFlight())
    {
        return Reject(Rejection, TEXT("grounded"), TEXT("Take off before releasing a pulse."));
    }
    if (!Rival || PilotHealth <= 0 || RivalHealth <= 0)
    {
        return Reject(Rejection, TEXT("unavailable"), TEXT("Reset the bout to resume sparring."));
    }
    if (!CanBeginPilotAttack())
    {
        return Reject(Rejection, TEXT("busy"), TEXT("Finish the current action before charging."));
    }
    HeldAim = CurrentAim().GetSafeNormal();
    bPulseAssisted = bAimAssisted;
    if (bPulseAssisted && !PursuitWaypoints.IsEmpty() && !CanSeePursuitRivalFrom(Pilot->GetPawnViewLocation()))
    {
        return Reject(Rejection, TEXT("occluded"), TEXT("Climb or circle to clear the ridge."));
    }
    if (bPulseAssisted && FVector::DotProduct(HeldAim, (GetRivalPosition() - Pilot->GetActorLocation()).GetSafeNormal())
        < FMath::Cos(FMath::DegreesToRadians(SkyAssistConeDegrees)))
    {
        return Reject(Rejection, TEXT("out_of_cone"), TEXT("Bring the partner inside your aim cone."));
    }

    PilotAction = EPilotAction::Charging;
    PilotActionId = ++ActionCounter;
    PilotPhaseAge = 0.f;
    PlayPilotPose(GuardPose, true);
    Feedback = TEXT("Charging pulse");
    LogSky(TEXT("pulse_charge"), FString::Printf(TEXT("action_id=%d assisted=%d charge_ms=%.1f"), PilotActionId, bPulseAssisted, SkyPulseChargeDuration * 1000.0));
    return Feedback;
}

FString ARiverlightSkyCombat::ToggleAimAssist()
{
    bAimAssisted = !bAimAssisted;
    Feedback = bAimAssisted ? TEXT("Aim assist on") : TEXT("Aim assist off");
    LogSky(TEXT("aim"), FString::Printf(TEXT("enabled=%d cone_deg=%.1f"), bAimAssisted, SkyAssistConeDegrees));
    if (!PursuitWaypoints.IsEmpty())
    {
        UpdatePursuitSighting();
        if (bAimAssisted)
        {
            Feedback = bPursuitTargetLocked ? TEXT("Rival locked") : TEXT("Aim assist scanning");
        }
    }
    return Feedback;
}

FString ARiverlightSkyCombat::TogglePressure()
{
    bPressure = !bPressure;
    NextRivalCue = SimSeconds + 0.30;
    Feedback = bPressure ? TEXT("Partner pressure enabled") : TEXT("Partner cruising");
    if (!bPressure && RivalAction == ERivalAction::Cue)
    {
        LogSky(TEXT("rival_cancelled"), FString::Printf(TEXT("action_id=%d reason=pressure_disabled"), RivalActionId));
        FinishRivalAction();
    }
    LogSky(TEXT("pressure"), FString::Printf(TEXT("enabled=%d"), bPressure));
    return Feedback;
}

void ARiverlightSkyCombat::SetGuard(bool bHeld)
{
    if (NeonBattle)
    {
        if (FlightPilot && FlightPilot->TrySetNeonRoofLandingGuard(bHeld))
        {
            return;
        }
        const bool bQueuedBrace = bGuard && NeonWeapon == ERiverlightNeonWeapon::Greatsword
            && !QueuedWeaponMoves.IsEmpty() && QueuedWeaponMoves[0].CounterSpawn != 0;
        if (!bHeld && bQueuedBrace)
        {
            if (NeonGuardReleaseAt < 0.0)
            {
                NeonGuardReleaseAt = GetWorld()->GetTimeSeconds() + .05;
            }
            return;
        }
        NeonGuardReleaseAt = -1.0;
        ApplyNeonGuard(bHeld);
        return;
    }
    const bool bNew = bHeld && IsPilotInFlight() && PilotHealth > 0;
    if (bNew != bGuard)
    {
        bGuard = bNew;
        if (bGuard && PilotAction == EPilotAction::Charging)
        {
            PilotAction = EPilotAction::Idle;
            LogSky(TEXT("pulse_cancelled"), FString::Printf(TEXT("action_id=%d reason=guard"), PilotActionId));
        }
        if (PilotAction == EPilotAction::Idle)
        {
            RefreshPilotStance();
        }
        LogSky(TEXT("guard"), FString::Printf(TEXT("held=%d"), bGuard));
    }
}

void ARiverlightSkyCombat::ApplyNeonGuard(bool bHeld)
{
    const bool bLaunched = FlightPilot && FlightPilot->IsNeonBattleLaunched();
    const bool bWasGuarding = bGuard;
    bGuard = bHeld && GetPilotHealth() > 0 && !bLaunched;
    if (bGuard && bWasGuarding)
    {
        return;
    }
    if (bGuard) { CancelNeonWeaponAction(TEXT("guard_raised")); }
    if (bGuard && FlightPilot)
    {
        CancelNeonChi();
        FlightPilot->CancelNeonTraversal();
        FlightPilot->CancelNeonPursuit();
    }
    const bool bHasGrip = !FlightPilot || !FlightPilot->IsNeonXRActive()
        || (TrackedWeaponPose.IsSet() && bTrackedWeaponSupportReady);
    NeonBattle->SetGuard(bGuard, bHasGrip ? NeonWeapon : ERiverlightNeonWeapon::Unarmed);
    if (bLaunched)
    {
        return;
    }
    if (bGuard)
    {
        NeonInputs.Reset();
        NeonPoseSeconds = NeonChainLinkSeconds = 0.f;
        NeonChainBeat = 0;
        const int32 GuardIndex = static_cast<int32>(NeonWeapon) - 1;
        auto* WeaponGuard = NeonWeaponGuardPoses.IsValidIndex(GuardIndex)
            ? NeonWeaponGuardPoses[GuardIndex].Get() : nullptr;
        const bool bGroundGuard = Pilot && !IsPilotInFlight() && !HasNeonWeapon()
            && (!FlightPilot || !FlightPilot->IsNeonXRActive())
            && Pilot->GetCharacterMovement()->IsMovingOnGround();
        if (bGroundGuard)
        {
            RestoreGroundStrikeFacing();
            PendingGroundTapUntil = -1.;
            Pilot->SetActorRotation(FRotator(0., CurrentAim().Rotation().Yaw, 0.));
        }
        PlayNeonPose(WeaponGuard ? WeaponGuard : (bGroundGuard && NeonGroundGuardPose)
            ? NeonGroundGuardPose.Get() : GuardPose.Get(), 1.f, true);
    }
    else if (IsPilotInFlight())
    {
        PlayNeonPose(HoverPose.Get(), 1.f, true);
    }
    else
    {
        StopDojoPilotPose();
    }
}

void ARiverlightSkyCombat::RefreshPilotStance()
{
    if (IsPilotInFlight())
    {
        PlayPilotPose(bGuard ? GuardPose.Get() : HoverPose.Get(), true);
    }
}

void ARiverlightSkyCombat::ResetCombat()
{
    if (NeonBattle)
    {
        bGuard = false;
        NeonGuardReleaseAt = -1.0;
        bNeonPursuitWasActive = false;
        CancelNeonChi();
        CancelNeonWeaponAction();
        NeonWeapon = ERiverlightNeonWeapon::Unarmed;
        ClearTrackedNeonWeapon();
        RebuildNeonWeaponVisual();
        NeonInputs.Reset();
        NeonTraversalStrike.Reset();
        if (FlightPilot)
        {
            FlightPilot->CancelNeonTraversal();
        }
        NeonPoseSeconds = NeonChainLinkSeconds = 0.f;
        NeonChainBeat = 0;
        StopDojoPilotPose();
        NeonBattle->ResetBattle();
        return;
    }
    PilotHealth = DojoPilot ? DojoPilot->GetHealth() : 100;
    RivalHealth = 100;
    PilotAction = EPilotAction::Idle;
    RivalAction = ERivalAction::Idle;
    PilotPhaseAge = RivalPhaseAge = FlashRemaining = 0.f;
    bAimAssisted = bPulseAssisted = bPulseMoving = bPressure = bGuard = false;
    bWasProjectedAttackActive = false;
    bPilotHandContact = bRivalHandContact = bPulseProved = bMeleeProved = bCounterProved = bTrained = false;
    RivalVelocity = FVector::ZeroVector;
    PursuitWaypoint = 0;
    bPursuitSightingSampled = bPursuitLineOfSight = bPursuitTargetLocked = bPursuitFinishContact = false;
    if (Rival)
    {
        Rival->SetActorLocationAndRotation(RivalOrigin, FRotator(0, 180, 0), false, nullptr, ETeleportType::TeleportPhysics);
        SkyPlay(*Rival->GetMesh(), HoverPose, true);
    }
    if (DojoFlight)
    {
        ShowDojoRival(IsPilotInFlight());
    }
    RefreshPilotStance();
    Feedback = TEXT("Air sparring reset");
    LogSky(TEXT("reset"));
}

void ARiverlightSkyCombat::OfferNeonGroundDirection(const FVector2D& Direction)
{
    PendingGroundTapDirection = Direction;
    PendingGroundTapUntil = GetWorld()->GetTimeSeconds() + .18;
}

FVector ARiverlightSkyCombat::CaptureNeonGroundDirection()
{
    const AController* Controller = Pilot->GetController();
    FVector2D Input = Controller ? FVector2D(Controller->GetInputAxisValue(TEXT("Forward")),
        Controller->GetInputAxisValue(TEXT("Right"))) : FVector2D::ZeroVector;
    if (Input.SizeSquared() < FMath::Square(.56))
    {
        Input = GetWorld()->GetTimeSeconds() <= PendingGroundTapUntil
            ? PendingGroundTapDirection : FVector2D::ZeroVector;
    }
    PendingGroundTapUntil = -1.;
    const FRotationMatrix ViewYaw(FRotator(0., CurrentAim().Rotation().Yaw, 0.));
    return (ViewYaw.GetUnitAxis(EAxis::X) * Input.X + ViewYaw.GetUnitAxis(EAxis::Y) * Input.Y).GetSafeNormal2D();
}

bool ARiverlightSkyCombat::IsNewGroundBearing(const FVector& GroundDirection) const
{
    return NeonChainBeat > 0 && NeonChainLinkSeconds > 0.f && !GroundDirection.IsNearlyZero()
        && FVector::DotProduct(NeonChainBearing.GetSafeNormal2D(), GroundDirection) < .56;
}

void ARiverlightSkyCombat::RestoreGroundStrikeFacing()
{
    if (OrientToMovementBeforeStrike && IsValid(Pilot.Get()))
    {
        Pilot->GetCharacterMovement()->bOrientRotationToMovement = *OrientToMovementBeforeStrike;
    }
    OrientToMovementBeforeStrike.Reset();
}

FString ARiverlightSkyCombat::BeginNeonStrike(ENeonAttack Move)
{
    if (!Pilot || !NeonBattle || bGuard || GetPilotHealth() <= 0
        || (FlightPilot && FlightPilot->IsNeonBattleLaunched()))
    {
        return GetCombatStatus();
    }
    if (IsNeonChiCharging() || BufferedChiTap)
    {
        CancelNeonChi();
    }
    if (FlightPilot && FlightPilot->IsNeonWallRunning())
    {
        if (Move != ENeonAttack::DriveKick || !NeonWallRunKick || NeonWallRunKick->HasRootMotion())
        {
            return TEXT("Wall run  |  Drive Kick or jump");
        }
        if (!NeonInputs.IsEmpty() || NeonPoseSeconds > 0.f || !NeonBattle->CanBeginAttack())
        {
            return TEXT("Recovering");
        }
        FVector Aim;
        if (!FlightPilot->TryExitNeonWallRunWithKick(FlightPilot->GetNeonCombatAim(), Aim))
        {
            return TEXT("Aim along the wall or toward a clear exit");
        }
        constexpr float Rate = 1.35f;
        NeonMoveCue = NeonBattle->BeginPilotStrike(ENeonStrike::WallRunKick, Aim);
        NeonChainBeat = 0;
        NeonChainLinkSeconds = 0.f;
        NeonPoseSeconds = NeonWallRunKick->GetPlayLength() / Rate;
        PlayNeonPose(NeonWallRunKick.Get(), Rate, false);
        return NeonMoveCue;
    }
    if (FlightPilot && (FlightPilot->IsNeonVaulting() || FlightPilot->IsNeonLedgeTraversing()))
    {
        if (FlightPilot->CanQueueNeonTraversalStrike() && !NeonTraversalStrike
            && Move != ENeonAttack::RailBurst && Move != ENeonAttack::Smash)
        {
            NeonTraversalStrike = Move;
        }
        return NeonTraversalStrike ? TEXT("Strike queued for landing") : TEXT("Traversing");
    }
    if (HasNeonGrab())
    {
        return Move == ENeonAttack::Smash ? TryNeonGrab() : TEXT("Grab or smash to throw");
    }
    const bool bFinisher = Move == ENeonAttack::Smash;
    const bool bAirRehit = Move == ENeonAttack::Jab || Move == ENeonAttack::DriveKick;
    const bool bQueuedRehit = bFinisher && NeonInputs.ContainsByPredicate([](const FNeonAttackInput& Input)
    {
        return Input.bJuggleOnly && (Input.Move == ENeonAttack::Jab || Input.Move == ENeonAttack::DriveKick);
    });
    const bool bJuggleOnly = bQueuedRehit || ((bFinisher || bAirRehit) && NeonBattle->CanBufferJuggleFollowUp(bFinisher));
    const bool bGroundTap = !bJuggleOnly && !IsPilotInFlight()
        && Pilot->GetCharacterMovement()->IsMovingOnGround()
        && (Move == ENeonAttack::Jab || Move == ENeonAttack::HighPunch
            || Move == ENeonAttack::LowKick || Move == ENeonAttack::ArcKick);
    const FVector GroundDirection = bGroundTap && (!FlightPilot || !FlightPilot->IsNeonXRActive())
        ? CaptureNeonGroundDirection() : FVector::ZeroVector;
    if (IsNewGroundBearing(GroundDirection))
    {
        NeonInputs.RemoveAll([](const FNeonAttackInput& Input) { return Input.RequiredChain != 0; });
        NeonChainBeat = 0;
        NeonChainLinkSeconds = 0.f;
    }
    if ((FlightPilot && FlightPilot->IsNeonPursuing()) || !NeonInputs.IsEmpty()
        || !NeonBattle->CanBeginAttack() || NeonPoseSeconds > 0.f)
    {
        if (NeonInputs.Num() < 2)
        {
            const double Window = bJuggleOnly ? (NeonBattle->IsDojoTraining() ? .58 : .96) : 1.18;
            const uint32 RequiredChain = bGroundTap && NeonChainBeat > 0
                && NeonChainLinkSeconds > 0.f ? NeonChainSequence : 0;
            NeonInputs.Add({GetWorld()->GetTimeSeconds() + Window, Move, bJuggleOnly, RequiredChain, GroundDirection});
        }
        return GetCombatStatus();
    }

    return CommitNeonStrike(Move, bJuggleOnly, 0, GroundDirection);
}

int32 ARiverlightSkyCombat::FindNeonChainLink(ENeonAttack Move) const
{
    using EInput = ENeonAttack;
    using EPose = ENeonTapPose;
    struct FRoute
    {
        EInput First;
        EInput Second;
        EInput Third;
        EPose Link;
        EPose Finish;
    };
    static constexpr FRoute Routes[] = {
        {EInput::Jab, EInput::Jab, EInput::Jab, EPose::Cross, EPose::JabFinish},
        {EInput::Jab, EInput::HighPunch, EInput::Jab, EPose::HighHand, EPose::Backfist},
        {EInput::Jab, EInput::LowKick, EInput::HighPunch, EPose::LowLeg, EPose::DrivingStraight},
        {EInput::LowKick, EInput::LowKick, EInput::LowKick, EPose::Shin, EPose::LowSweep},
        {EInput::LowKick, EInput::ArcKick, EInput::LowKick, EPose::Arc, EPose::HeelCheck},
        {EInput::LowKick, EInput::Jab, EInput::ArcKick, EPose::LowHand, EPose::SideKickFinish},
        {EInput::HighPunch, EInput::HighPunch, EInput::HighPunch, EPose::HighHook, EPose::Uppercut},
        {EInput::ArcKick, EInput::ArcKick, EInput::ArcKick, EPose::HighSnap, EPose::HighWheel},
    };
    if (NeonChainBeat == 0 || NeonChainLinkSeconds <= 0.f)
    {
        return INDEX_NONE;
    }
    const bool bFinish = NeonChainBeat == 2;
    for (const FRoute& Route : Routes)
    {
        if (Route.First == NeonChainStart && (bFinish ? Route.Second == NeonChainLast && Route.Third == Move : Route.Second == Move))
        {
            return static_cast<int32>(bFinish ? Route.Finish : Route.Link);
        }
    }
    return INDEX_NONE;
}

int32 ARiverlightSkyCombat::FindNeonChainOpener(ENeonAttack Move)
{
    using EPose = ENeonTapPose;
    switch (Move)
    {
        case ENeonAttack::Jab: return static_cast<int32>(EPose::LowHand);
        case ENeonAttack::HighPunch: return static_cast<int32>(EPose::HighHand);
        case ENeonAttack::LowKick: return static_cast<int32>(EPose::LowLeg);
        case ENeonAttack::ArcKick: return static_cast<int32>(EPose::Arc);
        default: return INDEX_NONE;
    }
}

void ARiverlightSkyCombat::SetNeonChainBeat(ENeonAttack Move, ARiverlightNeonBattleDirector::ETapBeat Beat)
{
    using ETapBeat = ARiverlightNeonBattleDirector::ETapBeat;
    if (Beat == ETapBeat::Open)
    {
        ++NeonChainSequence;
        NeonChainStart = Move;
    }
    NeonChainLast = Move;
    NeonChainBeat = Beat == ETapBeat::Open ? 1 : Beat == ETapBeat::Link ? 2 : 0;
    NeonChainLinkSeconds = NeonChainBeat > 0 ? .70f : 0.f;
}

int32 ARiverlightSkyCombat::AdvanceNeonChain(ENeonAttack Move, const FVector& Aim, bool bGrounded, uint32 RequiredChain)
{
    using ETapBeat = ARiverlightNeonBattleDirector::ETapBeat;
    if (RequiredChain && (RequiredChain != NeonChainSequence || NeonChainBeat == 0))
    {
        return INDEX_NONE;
    }
    const int32 Link = bGrounded ? FindNeonChainLink(Move) : INDEX_NONE;
    if (Link != INDEX_NONE && NeonBattle->CanContinueTap(NeonTapMoves[Link].Strike, Aim))
    {
        SetNeonChainBeat(Move, NeonChainBeat == 2 ? ETapBeat::Finish : ETapBeat::Link);
        return Link;
    }
    SetNeonChainBeat(Move, ETapBeat::None);
    if (RequiredChain)
    {
        NeonBattle->ReportSpentGroundInput();
        UE_LOG(LogRiverlightSky, Display, TEXT("Neon grounded combo buffer spent before next contact."));
        return INDEX_NONE;
    }
    const int32 Opener = FindNeonChainOpener(Move);
    if (bGrounded && Opener != INDEX_NONE)
    {
        SetNeonChainBeat(Move, ETapBeat::Open);
    }
    return Opener;
}

TOptional<ARiverlightSkyCombat::FTrackedGroundChoice> ARiverlightSkyCombat::ChooseTrackedGroundContact(
    bool bHigh, bool bHasLiveLead, bool bLeadMatches) const
{
    using ETapBeat = ARiverlightNeonBattleDirector::ETapBeat;
    const ENeonAttack Move = bHigh ? ENeonAttack::HighPunch : ENeonAttack::Jab;
    const int32 Link = bHasLiveLead ? FindNeonChainLink(Move) : INDEX_NONE;
    if (Link != INDEX_NONE)
    {
        if (!bLeadMatches)
        {
            return {};
        }
        return FTrackedGroundChoice{NeonTapMoves[Link].Strike, NeonChainBeat == 2 ? ETapBeat::Finish : ETapBeat::Link};
    }
    return FTrackedGroundChoice{NeonTapMoves[FindNeonChainOpener(Move)].Strike, ETapBeat::Open};
}

void ARiverlightSkyCombat::ConfirmTrackedGroundContact(bool bHigh, ARiverlightNeonBattleDirector::ETapBeat Beat, const FVector& Aim)
{
    CancelNeonChi();
    NeonInputs.Reset();
    bTrackedGroundChain = true;
    bMovementAimedChain = false;
    NeonChainBearing = Aim;
    SetNeonChainBeat(bHigh ? ENeonAttack::HighPunch : ENeonAttack::Jab, Beat);
}

uint64 ARiverlightSkyCombat::GetTrackedGroundChainToken() const
{
    return bTrackedGroundChain && NeonChainBeat > 0 && NeonChainLinkSeconds > 0.f
        ? (static_cast<uint64>(NeonChainSequence) << 2) | static_cast<uint64>(NeonChainBeat) : 0;
}

void ARiverlightSkyCombat::CancelTrackedGroundChain(uint64 ExpectedToken)
{
    if (ExpectedToken && GetTrackedGroundChainToken() != ExpectedToken)
    {
        return;
    }
    if (GetTrackedGroundChainToken())
    {
        UE_LOG(LogRiverlightSky, Display, TEXT("Neon tracked grounded chain cancelled beat=%d."), NeonChainBeat);
    }
    NeonInputs.Reset();
    NeonChainBeat = 0;
    NeonChainLinkSeconds = 0.f;
    bTrackedGroundChain = false;
    if (NeonBattle && NeonBattle->CancelTrackedGroundTap())
    {
        NeonPoseSeconds = 0.f;
        StopDojoPilotPose();
        RestoreGroundStrikeFacing();
    }
}

FString ARiverlightSkyCombat::CommitNeonStrike(ENeonAttack Move, bool bJuggleOnly, uint32 RequiredChain,
    const FVector& GroundDirection)
{
    const FVector View = FlightPilot ? FlightPilot->GetNeonCombatAim() : CurrentAim();
    const bool bFinisher = Move == ENeonAttack::Smash;
    if (!RequiredChain && (bFinisher || Move == ENeonAttack::Jab || Move == ENeonAttack::DriveKick))
    {
        if (const auto Strike = NeonBattle->TryBeginJuggleFollowUp(bFinisher, View))
        {
            const bool bDrive = *Strike == ENeonStrike::JuggleDrive;
            UAnimSequence* Sequence = bDrive ? NeonBoostKick.Get() : bFinisher ? NeonAirSlamPose.Get() : NeonAirRehitPose.Get();
            NeonChainBeat = 0;
            NeonChainLinkSeconds = 0.f;
            NeonMoveCue = bDrive ? TEXT("Air drive") : bFinisher ? TEXT("Heel-drop slam") : TEXT("Air re-hit");
            NeonPoseSeconds = bFinisher ? .47f : .19f;
            PlayNeonPose(Sequence ? Sequence : PunchPose.Get(), bDrive ? 1.6f : bFinisher ? 1.62f : 2.25f, false);
            if (FlightPilot) { FlightPilot->PulseNeonBattleCamera(bFinisher ? 7.f : 2.8f); }
            return NeonMoveCue;
        }
    }
    if (bJuggleOnly)
    {
        return TEXT("Air link lost");
    }
    FVector Aim = NeonBattle->GetPursuitFollowUpAim(View.GetSafeNormal());
    if (Move == ENeonAttack::RailBurst && (NeonBattle->GetRailCharge() < 100 || NeonBattle->IsDojoTraining()))
    {
        return NeonBattle->IsDojoTraining() ? TEXT("Rail Burst is reserved for city combat")
            : TEXT("Charge Rail Burst with hits and guards");
    }
    const bool bGrounded = !IsPilotInFlight() && Pilot->GetCharacterMovement()->IsMovingOnGround();
    const bool bSteered = bGrounded && !GroundDirection.IsNearlyZero();
    if (bGrounded && !bSteered && !RequiredChain && Move == ENeonAttack::HighPunch && !HasNeonWeapon()
        && NeonBattle->TryBeginGuardReturn(Aim))
    {
        const int32 Pose = static_cast<int32>(ENeonTapPose::GuardReturn);
        NeonChainBeat = 0;
        NeonChainLinkSeconds = 0.f;
        NeonInputs.Reset();
        NeonMoveCue = TEXT("Guard return");
        NeonPoseSeconds = NeonTapMoves[Pose].Hold;
        Pilot->SetActorRotation(FRotator(0, Aim.Rotation().Yaw, 0));
        PlayNeonPose(NeonTapPoses[Pose] ? NeonTapPoses[Pose].Get() : PunchPose.Get(), NeonTapMoves[Pose].Rate, false);
        return NeonMoveCue;
    }
    if (!RequiredChain && bSteered && IsNewGroundBearing(GroundDirection))
    {
        NeonChainBeat = 0;
        NeonChainLinkSeconds = 0.f;
    }
    const bool bInheritMovementAim = bGrounded && NeonChainBeat > 0 && NeonChainLinkSeconds > 0.f
        && bMovementAimedChain;
    const FVector FreshAim = bSteered ? GroundDirection : Aim;
    const FVector LinkAim = bInheritMovementAim ? NeonChainBearing : FreshAim;
    const int32 ChainPose = AdvanceNeonChain(Move, LinkAim, bGrounded, RequiredChain);
    if (RequiredChain && ChainPose == INDEX_NONE)
    {
        return TEXT("Ground combo ended");
    }
    if (Move == ENeonAttack::RailBurst)
    {
        NeonMoveCue = NeonBattle->BeginPilotStrike(ENeonStrike::RailBurst, Aim);
        NeonPoseSeconds = .62f;
        if (!IsPilotInFlight() && (!FlightPilot || !FlightPilot->IsNeonXRActive()))
        {
            Pilot->SetActorRotation(FRotator(0, Aim.Rotation().Yaw, 0));
        }
        PlayNeonPose(NeonRailBurst.Get(), 1.4f, false);
        if (FlightPilot) { FlightPilot->PulseNeonBattleCamera(8.f); }
        return NeonMoveCue;
    }
    if (Move == ENeonAttack::DriveKick && NeonBoostKick && FlightPilot && FlightPilot->CanUseNeonBoostKick(Aim))
    {
        NeonMoveCue = NeonBattle->BeginPilotStrike(ENeonStrike::BoostKick, Aim.GetSafeNormal2D());
        NeonPoseSeconds = .44f;
        PlayNeonPose(NeonBoostKick.Get(), 1.6f, false);
        FlightPilot->PulseNeonBattleCamera(8.f);
        return NeonMoveCue;
    }
    const bool bPower = Move == ENeonAttack::Smash;
    const FNeonTapMove* Tap = ChainPose == INDEX_NONE ? nullptr : &NeonTapMoves[ChainPose];
    const ENeonStrike Strike = Tap ? Tap->Strike : bPower ? ENeonStrike::Smash : ENeonStrike::DriveKick;
    using ETapBeat = ARiverlightNeonBattleDirector::ETapBeat;
    const ETapBeat Beat = !Tap || !bGrounded ? ETapBeat::None : NeonChainBeat == 1 ? ETapBeat::Open
        : NeonChainBeat == 2 ? ETapBeat::Link : ETapBeat::Finish;
    bool bMovementAim = false;
    if (Beat == ETapBeat::Open)
    {
        Aim = FreshAim;
        NeonChainBearing = Aim;
        bMovementAimedChain = bSteered;
        bMovementAim = bSteered;
    }
    else if (Beat != ETapBeat::None)
    {
        Aim = LinkAim;
        bMovementAim = bInheritMovementAim || bSteered;
    }
    bTrackedGroundChain = Beat != ETapBeat::None && FlightPilot && FlightPilot->IsNeonXRActive();
    NeonMoveCue = NeonBattle->BeginPilotStrike(Strike, Aim, Beat, bMovementAim, bTrackedGroundChain);
    if (NeonBattle->HoldsGroundStrikeFacing())
    {
        auto* Movement = Pilot->GetCharacterMovement();
        if (!OrientToMovementBeforeStrike)
        {
            OrientToMovementBeforeStrike = Movement->bOrientRotationToMovement != 0;
        }
        Movement->bOrientRotationToMovement = false;
    }
    NeonPoseSeconds = Tap ? Tap->Hold : bPower ? .56f : .41f;
    if (!IsPilotInFlight() || GetPilotAirspeedMps() < 4.)
    {
        Pilot->SetActorRotation(FRotator(0, Aim.Rotation().Yaw, 0));
    }
    UAnimSequence* Pose = Tap ? NeonTapPoses[ChainPose].Get() : bPower ? NeonSmashPose.Get() : NeonDriveKick.Get();
    PlayNeonPose(Pose ? Pose : PunchPose.Get(), Tap ? Tap->Rate : bPower ? 1.25f : 1.86f, false);
    if (NeonBattle->UsesMixedFinisherPose())
    {
        NeonBattle->BindMixedFinisherPose(Pose, DojoPilotMontage);
    }
    if (FlightPilot)
    {
        FlightPilot->PulseNeonBattleCamera(bPower ? 6.f : Move == ENeonAttack::Jab ? 2.f : 4.f);
    }
    return NeonMoveCue;
}

void ARiverlightSkyCombat::PlayNeonPose(UAnimSequence* Sequence, float Rate, bool bLoop)
{
    if (!Pilot || !Sequence)
    {
        return;
    }
    StopDojoPilotPose();
    if (IsPilotInFlight())
    {
        PlayPilotPose(Sequence, bLoop, Rate);
    }
    else if (auto* Mesh = Pilot->GetMesh())
    {
        if (auto* Animation = Mesh->GetAnimInstance())
        {
            DojoPilotMontage = Animation->PlaySlotAnimationAsDynamicMontage(Sequence, TEXT("DefaultSlot"),
                .05f, .11f, Rate, bLoop ? 500 : 1);
        }
    }
}

void ARiverlightSkyCombat::TickNeonBattle(float DeltaSeconds)
{
    if (NeonGuardReleaseAt >= 0.0 && GetWorld()->GetTimeSeconds() >= NeonGuardReleaseAt)
    {
        // Only a settled release spends the brace. A new guard press leaves it raised.
        NeonGuardReleaseAt = -1.0;
        ApplyNeonGuard(false);
    }
    // The flight pawn checks tracking before the tracked kick or mixed finisher can resolve.
    NeonBattle->ResolveReadyTrackedGroundTap();
    NeonBattle->AdvanceMixedFinisherPose();
    if (OrientToMovementBeforeStrike && !NeonBattle->HoldsGroundStrikeFacing())
    {
        RestoreGroundStrikeFacing();
    }
    const uint32 DamageInterruptSerial = NeonBattle->GetDamageInterruptSerial();
    if (LastDamageInterruptSerial != DamageInterruptSerial)
    {
        LastDamageInterruptSerial = DamageInterruptSerial;
        CancelNeonChi();
        CancelNeonWeaponAction(TEXT("damage_interrupt"));
        NeonInputs.Reset();
        NeonTraversalStrike.Reset();
        NeonChainBeat = 0;
        NeonChainLinkSeconds = 0.f;
        NeonPoseSeconds = 0.f;
        if (Pilot && !bGuard && !IsPilotInFlight() && !FlightPilot->IsNeonBattleLaunched())
        {
            NeonMoveCue.Reset();
            NeonPoseSeconds = .24f;
            PlayNeonPose(ReceivePose.Get(), 1.4f, false);
        }
    }
    if (FlightPilot && FlightPilot->IsNeonBattleLaunched())
    {
        CancelNeonChi();
        CancelNeonWeaponAction();
        TickNeonWeapon(DeltaSeconds);
        NeonInputs.Reset();
        NeonPoseSeconds = NeonChainLinkSeconds = 0.f;
        NeonChainBeat = 0;
        bNeonPursuitWasActive = false;
        return;
    }
    if (FlightPilot && FlightPilot->IsNeonPursuing())
    {
        CancelNeonChi();
        TickNeonWeapon(DeltaSeconds);
        return;
    }
    if (bNeonPursuitWasActive)
    {
        bNeonPursuitWasActive = false;
        if (FlightPilot && FlightPilot->ReachedNeonPursuitRange())
        {
            if (NeonChainBeat > 0)
            {
                NeonChainLinkSeconds = FMath::Max(NeonChainLinkSeconds, .42f);
            }
        }
        else
        {
            NeonInputs.Reset();
            QueuedWeaponMoves.Reset();
            NeonChainLinkSeconds = 0.f;
            NeonChainBeat = 0;
        }
    }
    TickNeonWeapon(DeltaSeconds);
    NeonChainLinkSeconds -= DeltaSeconds;
    if (NeonPoseSeconds > 0.f)
    {
        NeonPoseSeconds -= DeltaSeconds;
        if (NeonPoseSeconds <= 0.f && Pilot && !bGuard && !bChiHoldPose)
        {
            bPlayingWeaponPose = false;
            if (IsPilotInFlight())
            {
                PlayNeonPose(HoverPose.Get(), 1.f, true);
            }
            else
            {
                StopDojoPilotPose();
            }
        }
    }
    TickNeonChiCharge();
    if (!NeonInputs.IsEmpty())
    {
        const double Now = GetWorld()->GetTimeSeconds();
        NeonInputs.RemoveAll([Now](const FNeonAttackInput& Input) { return Input.ExpiresAt < Now; });
        if (!NeonInputs.IsEmpty() && Pilot && !bGuard && NeonPoseSeconds <= 0.f && NeonBattle->CanBeginAttack())
        {
            const FNeonAttackInput Input = NeonInputs[0];
            NeonInputs.RemoveAt(0, EAllowShrinking::No);
            CommitNeonStrike(Input.Move, Input.bJuggleOnly, Input.RequiredChain, Input.GroundDirection);
        }
    }
}

void ARiverlightSkyCombat::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (NeonBattle)
    {
        TickNeonBattle(DeltaSeconds);
        return;
    }
    if (!IsValid(Pilot.Get()) || !IsValid(Rival.Get()))
    {
        return;
    }
    const bool bInFlight = IsPilotInFlight();
    if (DojoFlight && !bInFlight && !bWasFlying)
    {
        return;
    }
    SimSeconds += DeltaSeconds;
    if (bInFlight != bWasFlying)
    {
        bWasFlying = bInFlight;
        if (!bInFlight)
        {
            SetGuard(false);
            if (PilotAction == EPilotAction::Melee || PilotAction == EPilotAction::Charging)
            {
                LogSky(TEXT("action_cancelled"), FString::Printf(TEXT("action_id=%d reason=landed"), PilotActionId));
            }
            PilotAction = bPulseMoving ? EPilotAction::Pulse : EPilotAction::Idle;
        }
        if (DojoFlight)
        {
            ShowDojoRival(bInFlight);
            if (bInFlight)
            {
                PilotHealth = DojoPilot->GetHealth();
                RefreshPilotStance();
                Feedback = RivalHealth > 0 ? TEXT("Air sparring ready.") : TEXT("Partner down. Land to reset the round.");
            }
            else
            {
                StopDojoPilotPose();
                if (RivalAction == ERivalAction::Cue || RivalAction == ERivalAction::Swing)
                {
                    LogSky(TEXT("rival_cancelled"), FString::Printf(TEXT("action_id=%d reason=landing"), RivalActionId));
                    FinishRivalAction();
                }
                if (bPulseMoving)
                {
                    EndPulse(TEXT("pulse_cancelled"), TEXT("landing"));
                }
                RivalVelocity = FVector::ZeroVector;
                FlashRemaining = 0.f;
                Feedback = TEXT("Air exchange paused. Take off to return.");
                if (!PursuitWaypoints.IsEmpty())
                {
                    UpdatePursuitSighting();
                }
                UpdatePresentation(0.f);
            }
        }
        LogSky(bInFlight ? TEXT("flight_enter") : TEXT("flight_exit"));
    }
    if (DojoFlight && !bInFlight)
    {
        bWasProjectedAttackActive = false;
        return;
    }
    const bool bSlashActive = DojoPilot && DojoPilot->IsProjectedAttackActive();
    if (bWasProjectedAttackActive && !bSlashActive && PilotAction == EPilotAction::Idle)
    {
        RefreshPilotStance();
    }
    bWasProjectedAttackActive = bSlashActive;
    UpdateRival(DeltaSeconds);
    if (bInFlight)
    {
        UpdatePilot(DeltaSeconds);
    }
    if (bPulseMoving)
    {
        UpdatePulse(DeltaSeconds);
    }
    UpdatePresentation(DeltaSeconds);
}

void ARiverlightSkyCombat::UpdatePilot(float Seconds)
{
    const float Before = PilotPhaseAge;
    PilotPhaseAge += Seconds;
    if (PilotAction == EPilotAction::Charging && PilotPhaseAge >= SkyPulseChargeDuration)
    {
        ReleasePulse();
    }
    else if (PilotAction == EPilotAction::Melee)
    {
        if (GetPilotAirspeedMps() < 4.0)
        {
            Pilot->SetActorRotation(MeleeHeading);
        }
        const FVector Current = Hand(*Pilot->GetMesh());
        FVector VisibleHand = FVector::ZeroVector;
        const bool bHasVisibleHand = DojoPilot && DojoPilot->GetAcademyVisibleHand(VisibleHand);
        if (!bPilotHandContact && RivalHealth > 0 && PilotPhaseAge >= SkyHandStartup && Before <= SkyHandClosing)
        {
            FVector Contact;
            const FVector First = SkyTrimHand(PilotPriorHand, Current, Before, Seconds, SkyHandStartup);
            const FVector Last = SkyTrimHand(PilotPriorHand, Current, Before, Seconds, SkyHandClosing);
            if (CheckHandSweep(*Pilot, *Rival, *Rival->GetBody(), First, Last, Contact))
            {
                bPilotHandContact = bMeleeProved = true;
                RivalHealth = FMath::Max(0, RivalHealth - 16);
                RivalAction = ERivalAction::Recovering;
                RivalPhaseAge = 0.f;
                SkyPlay(*Rival->GetMesh(), ReceivePose, false, 1.6f);
                FlashAt(Contact, false);
                Feedback = TEXT("Air strike connected");
                FString Details = FString::Printf(TEXT("action_id=%d limb=hand_r contact_ms=%.3f damage=16 hit_x_cm=%.3f hit_y_cm=%.3f hit_z_cm=%.3f"),
                    PilotActionId, PilotPhaseAge * 1000.0, Contact.X, Contact.Y, Contact.Z);
                if (bHasVisibleHand && bPilotHadVisibleHand)
                {
                    const FVector Segment = Current - PilotPriorHand;
                    const double SegmentLengthSq = Segment.SizeSquared();
                    const double ContactAlpha = SegmentLengthSq > UE_SMALL_NUMBER
                        ? FMath::Clamp(FVector::DotProduct(Contact - PilotPriorHand, Segment) / SegmentLengthSq, 0.0, 1.0)
                        : 1.0;
                    const FVector VisibleAtContact = FMath::Lerp(PilotPriorVisibleHand, VisibleHand, ContactAlpha);
                    Details += FString::Printf(TEXT(" visual_hand_error_cm=%.3f visual_hand_radius_cm=%.3f"),
                        FVector::Distance(VisibleAtContact, Contact), SkyHandRadius);
                }
                LogSky(TEXT("melee_hit"), Details);
                RegisterPursuitContact();
                CheckTraining();
            }
        }
        PilotPriorHand = Current;
        PilotPriorVisibleHand = VisibleHand;
        bPilotHadVisibleHand = bHasVisibleHand;
        if (PilotPhaseAge >= SkyMeleeDuration)
        {
            PilotAction = EPilotAction::Idle;
            if (!bPilotHandContact)
            {
                Feedback = TEXT("Air strike missed");
                LogSky(TEXT("melee_miss"), FString::Printf(TEXT("action_id=%d reason=no_hand_contact"), PilotActionId));
            }
            RefreshPilotStance();
            LogSky(TEXT("melee_ready"), FString::Printf(TEXT("action_id=%d"), PilotActionId));
        }
    }
    else if (PilotAction == EPilotAction::Recovering && PilotPhaseAge >= (bLastCounterBlocked ? 0.23f : 0.41f))
    {
        PilotAction = bPulseMoving ? EPilotAction::Pulse : EPilotAction::Idle;
        RefreshPilotStance();
        LogSky(TEXT("pilot_ready"), FString::Printf(TEXT("cause=%s recovery_ms=%.3f"),
            bLastCounterBlocked ? TEXT("block") : TEXT("hit"), PilotPhaseAge * 1000.0));
    }
}

void ARiverlightSkyCombat::ReleasePulse()
{
    PulseLocation = Hand(*Pilot->GetMesh()) + HeldAim * 34.0;
    if (bPulseAssisted)
    {
        if (!PursuitWaypoints.IsEmpty() && !CanSeePursuitRivalFrom(PulseLocation))
        {
            PilotAction = EPilotAction::Idle;
            RefreshPilotStance();
            LogSky(TEXT("pulse_rejected"), FString::Printf(TEXT("action_id=%d reason=occluded"), PilotActionId));
            Feedback = TEXT("The ridge broke your firing line.");
            return;
        }
        const FVector Toward = GetRivalPosition() - PulseLocation;
        if (FVector::DotProduct(HeldAim, Toward.GetSafeNormal()) < FMath::Cos(FMath::DegreesToRadians(SkyAssistConeDegrees + 2.0)))
        {
            PilotAction = EPilotAction::Idle;
            RefreshPilotStance();
            LogSky(TEXT("pulse_rejected"), FString::Printf(TEXT("action_id=%d reason=out_of_cone"), PilotActionId));
            Feedback = TEXT("The partner moved outside your aim cone.");
            return;
        }
        double LeadSeconds = FMath::Min(Toward.Size() / SkyPulseSpeed, 1.15);
        if (!PursuitWaypoints.IsEmpty())
        {
            const double RelativeSpeedSquared = FMath::Square(SkyPulseSpeed) - RivalVelocity.SizeSquared();
            if (RelativeSpeedSquared > 0.0)
            {
                const double AlongTravel = FVector::DotProduct(Toward, RivalVelocity);
                LeadSeconds = (AlongTravel + FMath::Sqrt(FMath::Square(AlongTravel)
                    + RelativeSpeedSquared * Toward.SizeSquared())) / RelativeSpeedSquared;
            }
        }
        const FVector Lead = Toward + RivalVelocity * LeadSeconds;
        PulseDirection = Lead.GetSafeNormal();
    }
    else
    {
        PulseDirection = HeldAim;
    }
    PulseStart = PulseLocation;
    PulseAge = PulseTravel = 0.0;
    NextPulseSample = 0.07;
    bPulseMoving = true;
    PilotAction = EPilotAction::Pulse;
    RefreshPilotStance();
    Feedback = TEXT("Pulse in flight");
    LogPulse(TEXT("pulse_launch"), FString::Printf(TEXT("assisted=%d dir_x=%.6f dir_y=%.6f dir_z=%.6f"),
        bPulseAssisted, PulseDirection.X, PulseDirection.Y, PulseDirection.Z));
}

void ARiverlightSkyCombat::UpdatePulse(float Seconds)
{
    const double Step = FMath::Min(static_cast<double>(Seconds) * SkyPulseSpeed, SkyPulseMaximumTravel - PulseTravel);
    const FVector Destination = PulseLocation + PulseDirection * Step;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RiverlightSkyPulse), false, this);
    Query.AddIgnoredActor(Pilot);
    FHitResult Hit;
    if (GetWorld()->SweepSingleByChannel(Hit, PulseLocation, Destination, FQuat::Identity, ECC_Visibility,
        FCollisionShape::MakeSphere(SkyPulseRadius), Query))
    {
        PulseAge += Step * Hit.Time / SkyPulseSpeed;
        PulseTravel += Step * Hit.Time;
        PulseLocation = Hit.Location;
        if (Hit.GetActor() == Rival && !Hit.bStartPenetrating && RivalHealth > 0)
        {
            RivalHealth = FMath::Max(0, RivalHealth - 24);
            bPulseProved = true;
            RivalAction = ERivalAction::Recovering;
            RivalPhaseAge = 0.f;
            SkyPlay(*Rival->GetMesh(), ReceivePose, false, 1.5f);
            FlashAt(Hit.ImpactPoint, false);
            Feedback = TEXT("Air pulse connected");
            EndPulse(TEXT("pulse_hit"), TEXT("rival"), &Hit);
            RegisterPursuitContact();
            CheckTraining();
        }
        else
        {
            Feedback = TEXT("The pulse struck cover");
            EndPulse(TEXT("pulse_miss"), TEXT("occluded"), &Hit);
        }
        return;
    }

    PulseLocation = Destination;
    PulseAge += Step / SkyPulseSpeed;
    PulseTravel += Step;
    if (PulseAge >= NextPulseSample)
    {
        NextPulseSample += 0.07;
        LogPulse(TEXT("pulse_sample"));
    }
    if (PulseTravel >= SkyPulseMaximumTravel - 0.01)
    {
        Feedback = TEXT("Pulse passed without contact");
        EndPulse(TEXT("pulse_miss"), TEXT("expired"));
    }
}

void ARiverlightSkyCombat::EndPulse(const TCHAR* Event, const TCHAR* Reason, const FHitResult* Hit)
{
    bPulseMoving = false;
    if (PilotAction == EPilotAction::Pulse)
    {
        PilotAction = EPilotAction::Idle;
    }
    const bool bRivalHit = Hit && Hit->GetActor() == Rival && !Hit->bStartPenetrating && FCString::Strcmp(Reason, TEXT("rival")) == 0;
    LogPulse(Event, FString::Printf(TEXT("reason=%s target=%s collision=%s damage=%d"), Reason,
        bRivalHit ? TEXT("rival") : (Hit ? TEXT("scene") : TEXT("none")), *GetNameSafe(Hit ? Hit->GetActor() : nullptr), bRivalHit ? 24 : 0));
}

void ARiverlightSkyCombat::StartRivalCue()
{
    RivalAction = ERivalAction::Cue;
    RivalPhaseAge = 0.f;
    RivalActionId = ++ActionCounter;
    bRivalHandContact = false;
    SkyPlay(*Rival->GetMesh(), GuardPose, true);
    LogSky(TEXT("rival_cue"), FString::Printf(TEXT("action_id=%d cue_ms=%.1f"), RivalActionId, SkyRivalCueDuration * 1000.0));
}

void ARiverlightSkyCombat::StartRivalSwing()
{
    RivalAction = ERivalAction::Swing;
    RivalPhaseAge = 0.f;
    const FVector Toward = Pilot->GetActorLocation() - Rival->GetActorLocation();
    Rival->SetActorRotation(FRotator(0.0, Toward.Rotation().Yaw, 0.0));
    RivalPriorHand = Hand(*Rival->GetMesh());
    SkyPlay(*Rival->GetMesh(), PunchPose, false, 1.6f);
    LogSky(TEXT("rival_swing"), FString::Printf(TEXT("action_id=%d limb=hand_r"), RivalActionId));
}

void ARiverlightSkyCombat::FinishRivalAction()
{
    if (DojoFlight && RivalHealth <= 0)
    {
        RivalAction = ERivalAction::Down;
        Rival->SetActorEnableCollision(false);
        if (!PursuitWaypoints.IsEmpty() && !IsPursuitRouteComplete())
        {
            Feedback = TEXT("Rival down. Return to the ridge start to restart the chase.");
        }
        LogSky(TEXT("rival_down"), FString::Printf(TEXT("action_id=%d"), RivalActionId));
        return;
    }
    RivalAction = ERivalAction::Idle;
    RivalPhaseAge = 0.f;
    NextRivalCue = SimSeconds + 0.70;
    SkyPlay(*Rival->GetMesh(), HoverPose, true);
    LogSky(TEXT("rival_ready"), FString::Printf(TEXT("action_id=%d contacted=%d"), RivalActionId, bRivalHandContact));
}

void ARiverlightSkyCombat::AdvancePursuitWaypoint(const FVector& PilotPosition)
{
    if (IsPursuitRouteComplete() || RivalAction != ERivalAction::Idle || !bPulseProved)
    {
        return;
    }
    const FVector& Waypoint = PursuitWaypoints[PursuitWaypoint];
    const FVector Before = GetRivalPosition();
    if (FVector::DistSquared(Before, Waypoint) > FMath::Square(PursuitWaypointToleranceCm))
    {
        return;
    }
    const bool bFinal = PursuitWaypoint == PursuitWaypoints.Num() - 1;
    if (PursuitWaypoint > 0 && !bFinal && FVector::DistSquared2D(PilotPosition, Waypoint) > FMath::Square(PursuitHandoffDistanceCm))
    {
        const FVector RouteForward = (PursuitWaypoints.Last() - PursuitWaypoints[0]).GetSafeNormal2D();
        if (FVector::DotProduct(PilotPosition - Waypoint, RouteForward) < 0.0)
        {
            return;
        }
    }
    const FString Details = FString::Printf(TEXT("waypoint=%d"), PursuitWaypoint);
    LogSky(TEXT("pursuit_waypoint"), Details);
    if (PursuitWaypoint == 0)
    {
        LogSky(TEXT("pursuit_depart"), Details);
        Feedback = TEXT("Rival moving into the ridge. Follow the next mark.");
    }
    ++PursuitWaypoint;
    if (bFinal)
    {
        LogSky(TEXT("pursuit_arrive"), Details);
        Feedback = TEXT("Rival at the recovery shelf. Land another hit.");
    }
}

bool ARiverlightSkyCombat::CanSeePursuitRivalFrom(const FVector& Origin) const
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RiverlightPursuitSight), false, Pilot.Get());
    Query.AddIgnoredActor(Rival.Get());
    return !GetWorld()->LineTraceTestByChannel(Origin, GetRivalPosition(), ECC_Visibility, Query);
}

void ARiverlightSkyCombat::UpdatePursuitSighting()
{
    const FVector PilotView = Pilot->GetPawnViewLocation();
    const FVector Toward = GetRivalPosition() - PilotView;
    const bool bVisible = RivalHealth > 0 && Toward.SizeSquared() <= FMath::Square(PursuitLockDistanceCm)
        && CanSeePursuitRivalFrom(PilotView);
    const bool bLocked = bAimAssisted && IsPilotInFlight() && bVisible
        && FVector::DotProduct(CurrentAim().GetSafeNormal(), Toward.GetSafeNormal()) >= FMath::Cos(FMath::DegreesToRadians(PursuitLockConeDegrees));
    const bool bLogSight = !bPursuitSightingSampled || bVisible != bPursuitLineOfSight;
    const bool bLogLock = !bPursuitSightingSampled || bLocked != bPursuitTargetLocked;
    bPursuitSightingSampled = true;
    bPursuitLineOfSight = bVisible;
    bPursuitTargetLocked = bLocked;
    if (bLogSight)
    {
        LogSky(TEXT("pursuit_los"));
    }
    if (bLogLock)
    {
        LogSky(TEXT("pursuit_lock"));
    }
}

void ARiverlightSkyCombat::RegisterPursuitContact()
{
    if (IsPursuitRouteComplete() && !bPursuitFinishContact)
    {
        bPursuitFinishContact = true;
        LogSky(TEXT("pursuit_finish_contact"), FString::Printf(TEXT("waypoint=%d"), GetPursuitWaypoint()));
    }
}

void ARiverlightSkyCombat::UpdateRival(float Seconds)
{
    if (RivalAction == ERivalAction::Down)
    {
        return;
    }
    const float BeforePhase = RivalPhaseAge;
    RivalPhaseAge += Seconds;
    const FVector Before = GetRivalPosition();
    const FVector PilotPosition = Pilot->GetActorLocation();
    const FVector TowardPilot = PilotPosition - Before;
    const bool bPursuit = !PursuitWaypoints.IsEmpty();
    if (bPursuit)
    {
        AdvancePursuitWaypoint(PilotPosition);
    }
    const bool bTravel = bPursuit && !IsPursuitRouteComplete();
    const bool bHunting = !bTravel && bPressure && IsPilotInFlight() && PilotHealth > 0 && RivalHealth > 0
        && (!bPursuit || bPursuitLineOfSight);
    const FVector Patrol = bPursuit ? PursuitWaypoints[GetPursuitWaypoint()]
        : RivalOrigin + FVector(0, 160.0 * FMath::Sin(SimSeconds * 1.27), 50.0 * FMath::Sin(SimSeconds * 1.33 + 0.25));
    FVector Target = Patrol;
    double Limit = 380.0;
    if (bTravel && PursuitWaypoint > 0)
    {
        const FVector ToWaypoint = Target - Before;
        const FVector LookAhead = Before + ToWaypoint.GetSafeNormal2D() * FMath::Min(750.0, ToWaypoint.Size2D());
        FCollisionQueryParams Query(SCENE_QUERY_STAT(RiverlightPursuitClearance), false, Rival.Get());
        Query.AddIgnoredActor(Pilot.Get());
        FHitResult Floor;
        if (GetWorld()->LineTraceSingleByChannel(Floor, LookAhead + FVector::UpVector * 2200.0,
            LookAhead - FVector::UpVector * 2200.0, ECC_Visibility, Query))
        {
            Target.Z = FMath::Max(Target.Z, Floor.ImpactPoint.Z + 240.0);
        }
        Limit = FMath::Min(PursuitSpeedCmPerSecond, ToWaypoint.Size() * 1.25 + 65.0);
    }
    else if (bHunting)
    {
        const FVector Away = TowardPilot.IsNearlyZero() ? FVector::ForwardVector : -TowardPilot.GetSafeNormal2D();
        Target = PilotPosition + Away * (RivalAction == ERivalAction::Swing ? 87.0 : 113.0);
        const double CourtFloor = bLunarCombat ? LunarCourtOrigin.Z : 0.0;
        Target.Z = bPursuit ? FMath::Clamp(PilotPosition.Z, Patrol.Z - 185.0, Patrol.Z + 1320.0)
            : FMath::Clamp(PilotPosition.Z, CourtFloor + 230.0, CourtFloor + 1600.0);
        Limit = RivalAction == ERivalAction::Swing ? 625.0 : 430.0;
    }
    FVector Desired = ((Target - Before) * (bHunting ? 5.0 : 4.0)).GetClampedToMaxSize(Limit);
    if (RivalAction == ERivalAction::Recovering || RivalHealth <= 0)
    {
        Desired = FVector::ZeroVector;
    }
    const FVector Requested = FMath::VInterpTo(RivalVelocity, Desired, Seconds, 8.0f);
    FHitResult Contact;
    Rival->SetActorLocation(Before + Requested * Seconds, true, &Contact);
    RivalVelocity = (GetRivalPosition() - Before) / FMath::Max(0.0001f, Seconds);
    if (bPursuit)
    {
        UpdatePursuitSighting();
    }
    const FVector Facing = bTravel && RivalVelocity.SizeSquared2D() > FMath::Square(125.0) ? RivalVelocity : TowardPilot;
    if (RivalAction != ERivalAction::Swing && !Facing.IsNearlyZero())
    {
        Rival->SetActorRotation(FMath::RInterpTo(Rival->GetActorRotation(), FRotator(0.0, Facing.Rotation().Yaw, 0.0), Seconds, 7.5f));
    }
    if (SimSeconds >= NextRivalSample)
    {
        NextRivalSample = SimSeconds + 0.25;
        LogSky(TEXT("rival_motion"), FString::Printf(TEXT("vx_cm_s=%.3f vy_cm_s=%.3f vz_cm_s=%.3f motion=%s"),
            RivalVelocity.X, RivalVelocity.Y, RivalVelocity.Z, bTravel ? TEXT("pursuit") : (bHunting ? TEXT("pressure") : TEXT("patrol"))));
    }

    if (RivalAction == ERivalAction::Idle && bHunting && SimSeconds >= NextRivalCue
        && FVector::DistSquared(PilotPosition, GetRivalPosition()) <= FMath::Square(252.0))
    {
        StartRivalCue();
    }
    else if (RivalAction == ERivalAction::Cue && RivalPhaseAge >= SkyRivalCueDuration)
    {
        if (bHunting)
        {
            StartRivalSwing();
        }
        else
        {
            FinishRivalAction();
        }
    }
    else if (RivalAction == ERivalAction::Swing)
    {
        const FVector Current = Hand(*Rival->GetMesh());
        if (!bRivalHandContact && IsPilotInFlight() && PilotHealth > 0 && RivalPhaseAge >= SkyHandStartup && BeforePhase <= SkyHandClosing)
        {
            const FVector First = SkyTrimHand(RivalPriorHand, Current, BeforePhase, Seconds, SkyHandStartup);
            const FVector Last = SkyTrimHand(RivalPriorHand, Current, BeforePhase, Seconds, SkyHandClosing);
            FVector HandContact;
            if (CheckHandSweep(*Rival, *Pilot, *Pilot->GetCapsuleComponent(), First, Last, HandContact))
            {
                bRivalHandContact = bCounterProved = true;
                const FVector Incoming = (Rival->GetActorLocation() - PilotPosition).GetSafeNormal2D();
                const bool bGuardAble = bGuard && (PilotAction == EPilotAction::Idle || PilotAction == EPilotAction::Recovering || PilotAction == EPilotAction::Pulse);
                bLastCounterBlocked = bGuardAble && FVector::DotProduct(CurrentAim().GetSafeNormal2D(), Incoming) >= 0.42;
                const int32 Damage = bLastCounterBlocked ? 0 : 12;
                PilotHealth = FMath::Max(0, PilotHealth - Damage);
                if (DojoPilot && Damage > 0)
                {
                    DojoPilot->SetAcademyAirHealth(PilotHealth);
                }
                if (PilotAction == EPilotAction::Melee || PilotAction == EPilotAction::Charging)
                {
                    LogSky(TEXT("action_cancelled"), FString::Printf(TEXT("action_id=%d reason=rival_contact"), PilotActionId));
                }
                PilotAction = EPilotAction::Recovering;
                PilotPhaseAge = 0.f;
                PlayPilotPose(bLastCounterBlocked ? GuardPose.Get() : ReceivePose.Get(), bLastCounterBlocked, bLastCounterBlocked ? 1.f : 1.4f);
                FlashAt(HandContact, bLastCounterBlocked);
                Feedback = bLastCounterBlocked ? TEXT("Air guard blocked the strike") : TEXT("Partner strike connected");
                LogSky(TEXT("rival_contact"), FString::Printf(TEXT("action_id=%d outcome=%s limb=hand_r damage=%d contact_ms=%.3f hit_x_cm=%.3f hit_y_cm=%.3f hit_z_cm=%.3f"),
                    RivalActionId, bLastCounterBlocked ? TEXT("block") : TEXT("hit"), Damage, RivalPhaseAge * 1000.0,
                    HandContact.X, HandContact.Y, HandContact.Z));
                URiverlightVRoidAppearance::ApplyKeelguardImpact(*Pilot, TEXT("air"), Damage, PilotHealth);
                CheckTraining();
            }
        }
        RivalPriorHand = Current;
        if (RivalPhaseAge >= SkyMeleeDuration)
        {
            if (!bRivalHandContact)
            {
                LogSky(TEXT("rival_miss"), FString::Printf(TEXT("action_id=%d reason=no_hand_contact"), RivalActionId));
            }
            FinishRivalAction();
        }
    }
    else if (RivalAction == ERivalAction::Recovering && RivalPhaseAge >= 0.43f)
    {
        FinishRivalAction();
    }
}

void ARiverlightSkyCombat::CheckTraining()
{
    if (!bTrained && bPulseProved && bMeleeProved && bCounterProved)
    {
        bTrained = true;
        LogSky(TEXT("training_complete"), TEXT("pulse=1 melee=1 counter=1"));
    }
}

void ARiverlightSkyCombat::FlashAt(const FVector& Position, bool bBlocked)
{
    FlashPosition = Position;
    FlashRemaining = 0.22f;
    bFlashGuarded = bBlocked;
}

void ARiverlightSkyCombat::UpdatePresentation(float Seconds)
{
    if (!PulseCore)
    {
        return;
    }
    const bool bCharging = PilotAction == EPilotAction::Charging;
    PulseCore->SetHiddenInGame(!IsPulseVisible());
    PulseWake->SetHiddenInGame(!bPulseMoving);
    if (bCharging || bPulseMoving)
    {
        const FVector Core = bCharging ? Hand(*Pilot->GetMesh()) + HeldAim * 28.0 : PulseLocation;
        const double Radius = bCharging ? 0.21 + 0.36 * FMath::Clamp(PilotPhaseAge / SkyPulseChargeDuration, 0.f, 1.f) : 0.66;
        PulseCore->SetWorldLocation(Core);
        PulseCore->SetWorldScale3D(FVector(Radius));
        if (bPulseMoving)
        {
            const double Tail = FMath::Min(PulseTravel * 0.62, 142.0);
            PulseWake->SetWorldLocationAndRotation(Core - PulseDirection * (Tail * 0.5 + 12.0), PulseDirection.Rotation());
            PulseWake->SetWorldScale3D(FVector(FMath::Max(0.14, Tail / 100.0), 0.31, 0.31));
        }
    }
    RivalCue->SetHiddenInGame(RivalAction != ERivalAction::Cue);
    if (RivalAction == ERivalAction::Cue)
    {
        const double CueScale = 0.32 + 0.19 * (1.0 + FMath::Sin(RivalPhaseAge * 21.0));
        RivalCue->SetWorldLocation(GetRivalPosition() + FVector(0.0, 0.0, 120.0));
        RivalCue->SetWorldScale3D(FVector(0.23, CueScale, CueScale));
    }
    const bool bDrawGuard = bGuard && IsPilotInFlight() && PilotHealth > 0;
    GuardRing->SetHiddenInGame(!bDrawGuard);
    if (bDrawGuard)
    {
        const FVector Direction = CurrentAim().GetSafeNormal2D();
        GuardRing->SetWorldLocationAndRotation(Pilot->GetActorLocation() + Direction * 76.0 + FVector(0.0, 0.0, 24.0), Direction.Rotation());
        GuardRing->SetWorldScale3D(FVector(0.08, 0.38, 0.56));
    }
    FlashRemaining = FMath::Max(0.f, FlashRemaining - Seconds);
    ContactFlash->SetHiddenInGame(FlashRemaining <= 0.f);
    if (FlashRemaining > 0.f)
    {
        const double Fade = FlashRemaining / 0.22;
        const double Scale = DojoFlight ? (bFlashGuarded ? 0.25 : 0.29) : (bFlashGuarded ? 0.48 : 0.78);
        ContactFlash->SetWorldLocation(FlashPosition);
        ContactFlash->SetWorldScale3D(FVector(Scale * Fade));
    }
}

void ARiverlightSkyCombat::LogPulse(const TCHAR* Event, const FString& Details) const
{
    LogSky(Event, FString::Printf(TEXT("action_id=%d elapsed_ms=%.3f travel_cm=%.3f speed_cm_s=%.1f pulse_x_cm=%.3f pulse_y_cm=%.3f pulse_z_cm=%.3f %s"),
        PilotActionId, PulseAge * 1000.0, PulseTravel, SkyPulseSpeed, PulseLocation.X, PulseLocation.Y, PulseLocation.Z, *Details));
}

void ARiverlightSkyCombat::LogSky(const TCHAR* Event, const FString& Details) const
{
    const FVector Position = Pilot ? Pilot->GetActorLocation() : FVector::ZeroVector;
    const FVector Partner = GetRivalPosition();
    FString ContextDetails = Details;
    if (bLunarCombat)
    {
        const FVector Local = Position - LunarCourtOrigin;
        const bool bPursuit = !PursuitWaypoints.IsEmpty();
        const FString EventDetails = bPursuit
            ? FString::Printf(TEXT("waypoint_index=%d clear=%d locked=%d %s"),
                GetPursuitWaypoint(), bPursuitLineOfSight, bPursuitTargetLocked, *Details)
            : Details;
        ContextDetails = FString::Printf(TEXT("context=%s pawn=%s pawn_id=%u rival_actor=%s rival_id=%u rival_visible=%d ")
            TEXT("local_x_cm=%.3f local_y_cm=%.3f local_z_cm=%.3f %s"),
            bPursuit ? TEXT("lunar_pursuit") : TEXT("lunar"),
            *GetNameSafe(Pilot.Get()), Pilot ? Pilot->GetUniqueID() : 0, *GetNameSafe(Rival.Get()), GetRivalUniqueId(),
            Rival && !Rival->IsHidden(), Local.X, Local.Y, Local.Z, *EventDetails);
    }
    else if (DojoPilot)
    {
        ContextDetails = FString::Printf(TEXT("context=academy_ascent pawn=%s rival_actor=%s rival_visible=%d %s"),
            *GetNameSafe(Pilot.Get()), *GetNameSafe(Rival.Get()), Rival && !Rival->IsHidden(), *Details);
    }
    UE_LOG(LogRiverlightSky, Display,
        TEXT("Riverlight sky event=%s sim_s=%.6f airborne=%d x_cm=%.3f y_cm=%.3f z_cm=%.3f rival_x_cm=%.3f rival_y_cm=%.3f rival_z_cm=%.3f range_cm=%.3f pilot_hp=%d rival_hp=%d guard=%d aim=%d pressure=%d trained=%d %s"),
        Event, SimSeconds, IsPilotInFlight(), Position.X, Position.Y, Position.Z, Partner.X, Partner.Y, Partner.Z,
        FVector::Distance(Position, Partner), GetPilotHealth(), RivalHealth, bGuard, bAimAssisted, bPressure, bTrained, *ContextDetails);
}
