#include "RiverlightDojoFighter.h"
#include "RiverlightAcademyView.h"
#include "RiverlightSparringGame.h"
#include "RiverlightGameMode.h"
#include "RiverlightLiveCourtyard.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/ScopedMovementUpdate.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightClinch, Log, All);

namespace
{
constexpr float ReachActiveFrom = 0.29f;
constexpr float ReachActiveUntil = 0.58f;
constexpr float ReachRecovery = 0.90f;
constexpr float ReachRate = 0.94f;
constexpr double GripReachCm = 15.0;
constexpr double GripSeparationCm = 148.0;
constexpr double GripHeightDeltaCm = 14.0;
constexpr float HoldBeforeCommit = 0.35f;
constexpr float BreakawayTime = 2.0f;
constexpr float GripStepSeconds = 0.24f;
constexpr float GripStepBufferSeconds = 0.09f;
constexpr double GripStepDistance = 26.0;
constexpr double GripStepIncrement = 4.0;
constexpr double GripStepPositionTolerance = 0.001;
constexpr TCHAR GripStepTimedOut[] = TEXT("Grip expired | Regrip to step and queue a finish");
constexpr TCHAR GripStepInterrupted[] = TEXT("Step interrupted | Settle and regrip");
constexpr float UnwindTime = 0.30f;
constexpr double ShoveDistanceCm = 38.0;
constexpr float ShoveTravelSeconds = 0.25f;
constexpr float ShoveRecoverySeconds = 0.36f;
constexpr double ShoveFloorToleranceCm = 2.0;
constexpr float ThrowWindupTime = 0.26f;
constexpr float LandRecoveryTime = 0.34f;
constexpr float SideThrowWindupTime = 10.f / 30.f;
constexpr float SideThrowLandingPoseTime = 24.f / 30.f;
constexpr double SideThrowSpeed = 290.0;
constexpr double SideThrowLift = 225.0;
constexpr double ThrowForwardCmS = 225.0;
constexpr double ThrowUpCmS = 315.0;
constexpr int32 SparringThrowDamage = 16;
const FName GripHand(TEXT("hand_r"));
constexpr TCHAR CourtyardGrabMissed[] = TEXT("Grab missed");
constexpr TCHAR CourtyardGrabUnavailable[] = TEXT("Grab unavailable right now");
constexpr TCHAR CourtyardGrabGuardHeld[] = TEXT("Release RMB to grab");
constexpr TCHAR CourtyardGrabOutOfReach[] = TEXT("Move closer and face a rival to grab");
constexpr TCHAR CourtyardGrabInterrupted[] = TEXT("Grab interrupted");

bool GripStepLaneClear(const ARiverlightDojoFighter& Fighter, const FVector& Start, const FVector& End)
{
    const auto* Capsule = Fighter.GetCapsuleComponent();
    const auto Shape = Capsule->GetCollisionShape();
    const auto Channel = Capsule->GetCollisionObjectType();
    const FCollisionResponseParams Response(Capsule->GetCollisionResponseToChannels());
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(GripStepCapsule), false, &Fighter);
    const FCollisionObjectQueryParams Pawns(ECC_Pawn);
    const auto* World = Fighter.GetWorld();
    return !World->SweepTestByChannel(Start, End, Capsule->GetComponentQuat(), Channel, Shape, Query, Response)
        && !World->SweepTestByObjectType(Start, End, Capsule->GetComponentQuat(), Pawns, Shape, Query)
        && !World->OverlapBlockingTestByChannel(End, Capsule->GetComponentQuat(), Channel, Shape, Query, Response)
        && !World->OverlapAnyTestByObjectType(End, Capsule->GetComponentQuat(), Pawns, Shape, Query);
}

bool GripStepSupport(const ARiverlightDojoFighter& Fighter, const FVector& Position, double FloorZ, FFindFloorResult& Floor)
{
    const auto* Movement = Fighter.GetCharacterMovement();
    Movement->FindFloor(Position, Floor, false);
    if (!Floor.IsWalkableFloor() || FMath::Abs(Floor.HitResult.ImpactPoint.Z - FloorZ) > ShoveFloorToleranceCm)
    {
        return false;
    }

    const auto* Capsule = Fighter.GetCapsuleComponent();
    const double Radius = Capsule->GetScaledCapsuleRadius() * 0.65;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(GripStepFootprint), false, &Fighter);
    const FCollisionResponseParams Response(Capsule->GetCollisionResponseToChannels());
    for (const FVector& Axis : {Fighter.GetActorForwardVector(), Fighter.GetActorRightVector()})
    {
        for (const double Side : {-1.0, 1.0})
        {
            const FVector Surface = FVector(Position.X, Position.Y, FloorZ) + Axis.GetSafeNormal2D() * (Side * Radius);
            FHitResult Support;
            if (!Fighter.GetWorld()->LineTraceSingleByChannel(Support, Surface + FVector::UpVector * 5.0,
                    Surface - FVector::UpVector * 5.0, Capsule->GetCollisionObjectType(), Query, Response)
                || !Movement->IsWalkable(Support) || FMath::Abs(Support.ImpactPoint.Z - FloorZ) > ShoveFloorToleranceCm)
            {
                return false;
            }
        }
    }
    return true;
}
}

void ARiverlightDojoFighter::SetClinchPractice(bool bEnabled)
{
    if (!HasAuthority() || bNetworkSparring || GetNetMode() != NM_Standalone)
    {
        return;
    }
    bClinchPractice = bEnabled;
    bClinchThrowRecovered = false;
    if (bEnabled)
    {
        bPressure = false;
        return;
    }
    if (IsClinchBusy())
    {
        FinishClinchAction();
    }
    if (IsValid(Opponent) && Opponent->IsClinchBusy())
    {
        Opponent->FinishClinchAction();
    }
}

void ARiverlightDojoFighter::SetSparringClinchEnabled(bool bEnabled)
{
    if (!HasAuthority() || !bNetworkSparring)
    {
        return;
    }
    if (!bEnabled)
    {
        CancelSparringClinch(TEXT("disabled"));
    }
    bSparringClinchEnabled = bEnabled;
}

bool ARiverlightDojoFighter::IsSparringClinchAvailable() const
{
    return HasAuthority() && bNetworkSparring && bSparringClinchEnabled && !bSparringSuspended && Health > 0
        && IsValid(Opponent) && Opponent->Opponent == this && Opponent->bNetworkSparring && Opponent->bSparringClinchEnabled
        && !Opponent->bSparringSuspended && Opponent->Health > 0;
}

bool ARiverlightDojoFighter::TrySparringClinchAction()
{
    if (!IsSparringClinchAvailable())
    {
        return false;
    }
    if (Phase == EPhase::ClinchHeld && !bClinchInitiator && Opponent->HasClinchHold()
        && IsClinchGrounded() && Opponent->IsClinchGrounded())
    {
        const double HeldSeconds = SparringTime() - SparringSnapshot.ClinchPhaseStartedAt;
        LogClinch(TEXT("escape"), FString::Printf(TEXT("reason=input held_ms=%.3f"), HeldSeconds * 1000.0));
        Opponent->ReleaseClinchHold(true);
        return true;
    }
    if (bClinchInitiator && (Phase == EPhase::ClinchHeld || Phase == EPhase::ClinchReach))
    {
        return TryClinchThrow();
    }
    return Phase == EPhase::Ready && TryClinchReach();
}

bool ARiverlightDojoFighter::CanCommitSparringClinch() const
{
    if (!bNetworkSparring || bSparringSuspended || !HasClinchHold())
    {
        return false;
    }
    const double HeldSeconds = SparringTime() - SparringSnapshot.ClinchPhaseStartedAt;
    return HeldSeconds >= HoldBeforeCommit && HeldSeconds < BreakawayTime;
}

bool ARiverlightDojoFighter::IsClinchBusy() const
{
    return Phase >= EPhase::ClinchReach && Phase <= EPhase::ClinchUnwind;
}

bool ARiverlightDojoFighter::HasClinchHold() const
{
    return Phase == EPhase::ClinchHeld && bClinchInitiator;
}

bool ARiverlightDojoFighter::IsClinchReceiverAirborne() const
{
    return Phase == EPhase::ClinchAir && GetCharacterMovement()->IsFalling();
}

bool ARiverlightDojoFighter::IsClinchGrounded() const
{
    const auto* Movement = GetCharacterMovement();
    return Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor() && !IsCrouched();
}

bool ARiverlightDojoFighter::HasClinchFacingAndRange() const
{
    if (!IsValid(Opponent) || !IsClinchGrounded() || !Opponent->IsClinchGrounded())
    {
        return false;
    }
    const FVector Offset = Opponent->GetActorLocation() - GetActorLocation();
    return Offset.SizeSquared2D() <= FMath::Square(GripSeparationCm) && FMath::Abs(Offset.Z) <= GripHeightDeltaCm
        && FVector::DotProduct(GetActorForwardVector(), Offset.GetSafeNormal2D()) >= 0.65;
}

void ARiverlightDojoFighter::FreezeClinchRootMotion()
{
    if (auto* Animation = GetMesh()->GetAnimInstance(); Animation && !bClinchRootMotionOverridden)
    {
        ClinchPreviousRootMotion = static_cast<uint8>(Animation->RootMotionMode.GetValue());
        Animation->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
        bClinchRootMotionOverridden = true;
    }
    GetCharacterMovement()->StopMovementImmediately();
    ClearDojoMovement();
}

bool ARiverlightDojoFighter::TryClinchReach()
{
    StandardDefense = {};
    const bool bCourtyardPlayer = IsLiveCourtyardPlayer();
    const bool bHasTarget = IsValid(Opponent);
    const bool bAllowed = bNetworkSparring ? IsSparringClinchAvailable()
        : (!bRival || bLiveCourtyardCombat) && bClinchPractice
            && (bHasTarget ? Opponent->bClinchPractice : bCourtyardPlayer);
    if (HasRelayWeight() || !HasAuthority() || !bAllowed
        || !AllowsMovement() || !IsClinchGrounded() || !JabPose
        || GetMesh()->GetBoneIndex(GripHand) == INDEX_NONE || !GetMesh()->GetAnimInstance())
    {
        if (bCourtyardPlayer && HasAuthority())
        {
            Record(bGuardHeld ? CourtyardGrabGuardHeld : CourtyardGrabUnavailable);
        }
        return false;
    }
    if (bCourtyardPlayer && GetController())
    {
        const FVector Offset = bHasTarget ? Opponent->GetActorLocation() - GetActorLocation() : FVector::ZeroVector;
        if (!bHasTarget || Offset.SizeSquared2D() > FMath::Square(GripSeparationCm) || FMath::Abs(Offset.Z) > GripHeightDeltaCm)
        {
            Record(CourtyardGrabOutOfReach);
            UE_LOG(LogRiverlightClinch, Display, TEXT("[RiverlightClinch] event=reach_denied fighter=student reason=%s separation_cm=%.3f"),
                bHasTarget ? TEXT("out_of_reach") : TEXT("no_target"), bHasTarget ? Offset.Size2D() : -1.0);
            return false;
        }
        SetActorRotation(FRotator(0, GetController()->GetControlRotation().Yaw, 0));
    }
    ClinchAction = ++NextClinchAction;
    ClinchStartedAt = GetWorld()->GetTimeSeconds();
    ClinchOrigin = GetActorLocation();
    ClinchPreviousHand = GetMesh()->GetBoneLocation(GripHand);
    ClinchClosestHand = ClinchPreviousHand;
    ClinchClosestBody = bHasTarget ? Opponent->GetActorLocation() : FVector::ZeroVector;
    ClinchBestClearance = TNumericLimits<double>::Max();
    bClinchThrowRecovered = false;
    bClinchInitiator = true;
    Phase = EPhase::ClinchReach;
    PhaseSeconds = 0.f;
    FreezeClinchRootMotion();
    PlayPose(JabPose, ReachRate, 0.10f, 0.12f);
    if (!CurrentPose)
    {
        FinishClinchAction();
        if (bCourtyardPlayer)
        {
            Record(CourtyardGrabUnavailable);
        }
        return false;
    }
    if (bNetworkSparring)
    {
        bContactFeedback = bLastBlocked = false;
        PublishClinchPhase(TEXT("clinch_reach"));
    }
    const FString Target = bHasTarget
        ? FString::Printf(TEXT("separation_cm=%.3f"), FVector::Dist2D(GetActorLocation(), Opponent->GetActorLocation()))
        : TEXT("target=none");
    LogClinch(TEXT("reach"), FString::Printf(
        TEXT("%s active_start_ms=%.0f active_end_ms=%.0f limb_radius_cm=%.3f clip=%s"),
        *Target, ReachActiveFrom * 1000.f, ReachActiveUntil * 1000.f, GripReachCm, *JabPose->GetName()));
    return true;
}

bool ARiverlightDojoFighter::TryClinchThrow()
{
    if (BufferClinchStepFinish(EClinchStepFinish::Forward))
    {
        return true;
    }
    if (!HasAuthority() || (bNetworkSparring ? !IsSparringClinchAvailable() : (bRival && !bLiveCourtyardCombat) || !bClinchPractice))
    {
        return false;
    }
    const double HeldSeconds = bNetworkSparring
        ? FMath::Max(0.0, SparringTime() - SparringSnapshot.ClinchPhaseStartedAt) : PhaseSeconds;
    const TCHAR* Failure = nullptr;
    const bool bNeedsBrace = bNetworkSparring || !IsLiveCourtyardPlayer();
    if (Phase == EPhase::ClinchReach || (HasClinchHold() && bNeedsBrace && HeldSeconds < HoldBeforeCommit))
    {
        Failure = TEXT("early");
    }
    else if (!HasClinchHold() || !IsValid(Opponent) || Opponent->Phase != EPhase::ClinchHeld)
    {
        Failure = TEXT("no_grip");
    }
    else if (HeldSeconds >= BreakawayTime)
    {
        Failure = TEXT("expired");
    }
    else if (!HasClinchFacingAndRange())
    {
        Failure = TEXT("lost_grip");
    }
    if (Failure)
    {
        LogClinch(TEXT("throw_denied"), FString::Printf(TEXT("reason=%s held_ms=%.3f"), Failure,
            HasClinchHold() ? HeldSeconds * 1000.0 : 0.0));
        return false;
    }
    LogClinch(TEXT("windup"), FString::Printf(TEXT("held_ms=%.3f windup_ms=%.0f"), HeldSeconds * 1000.0, ThrowWindupTime * 1000.f));
    Phase = Opponent->Phase = EPhase::ClinchWindup;
    PhaseSeconds = Opponent->PhaseSeconds = 0.f;
    PublishClinchPhase(TEXT("clinch_windup"));
    Opponent->PublishClinchPhase(TEXT("clinch_windup"));
    return true;
}

void ARiverlightDojoFighter::TickClinchReach(float PriorSeconds, float DeltaSeconds)
{
    const FVector Hand = GetMesh()->GetBoneLocation(GripHand);
    const FVector PreviousHand = ClinchPreviousHand;
    ClinchPreviousHand = Hand;
    ApplyClinchLean(PhaseSeconds, ClinchOrigin.Z);

    if (IsValid(Opponent) && PhaseSeconds >= ReachActiveFrom && PriorSeconds <= ReachActiveUntil)
    {
        const UCapsuleComponent* Body = Opponent->GetCapsuleComponent();
        const FVector Center = Body->GetComponentLocation();
        const double Radius = Body->GetScaledCapsuleRadius();
        const FVector Axis = FVector::UpVector * (Body->GetScaledCapsuleHalfHeight() - Radius);
        const double Span = FMath::Max(static_cast<double>(DeltaSeconds), UE_SMALL_NUMBER);
        const FVector First = FMath::Lerp(PreviousHand, Hand, FMath::Clamp((ReachActiveFrom - PriorSeconds) / Span, 0.0, 1.0));
        const FVector Last = FMath::Lerp(PreviousHand, Hand, FMath::Clamp((ReachActiveUntil - PriorSeconds) / Span, 0.0, 1.0));
        FVector OnHand;
        FVector OnBody;
        FMath::SegmentDistToSegmentSafe(First, Last, Center - Axis, Center + Axis, OnHand, OnBody);
        const double Clearance = FVector::Distance(OnHand, OnBody) - Radius;
        if (Clearance < ClinchBestClearance)
        {
            ClinchBestClearance = Clearance;
            ClinchClosestHand = OnHand;
            ClinchClosestBody = OnBody;
        }
        const double FloorZ = GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z;
        if (Clearance <= GripReachCm && OnHand.Z >= FloorZ + 82.0 && OnHand.Z <= FloorZ + 165.0
            && Opponent->Phase == EPhase::Ready && HasClinchFacingAndRange())
        {
            FHitResult Between;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(ClinchReach), false, this);
            Query.AddIgnoredActor(Opponent);
            if (!GetWorld()->LineTraceSingleByChannel(Between, OnHand, OnBody, ECC_Visibility, Query))
            {
                auto& Target = *Opponent;
                Phase = Target.Phase = EPhase::ClinchHeld;
                PhaseSeconds = Target.PhaseSeconds = 0.f;
                Target.ClinchStartedAt = ClinchStartedAt;
                Target.ClinchAction = ClinchAction;
                Target.bClinchInitiator = false;
                Target.ClinchOrigin = Target.GetActorLocation();
                Target.FreezeClinchRootMotion();
                if (auto* Animation = GetMesh()->GetAnimInstance())
                {
                    const float ClipPosition = Animation->Montage_GetPosition(CurrentPose);
                    Animation->Montage_Pause(CurrentPose);
                    TrackSparringPose(ESparringPose::ClinchGrip, ReachRate, ClipPosition);
                }
                if (Target.IsLiveCourtyardPlayer())
                {
                    Target.StopPose(0.10f);
                }
                else
                {
                    Target.PlayPose(Target.GuardPose, 0.9f, 0.10f, 0.12f, true);
                }
                ContactPoint = OnHand;
                ClinchClosestHand = OnHand;
                ClinchClosestBody = OnBody;
                ClinchBestClearance = Clearance;
                Record(TEXT("Grip secured"));
                PublishClinchPhase(TEXT("clinch_grip"));
                Target.PublishClinchPhase(TEXT("clinch_grip"));
                LogClinch(TEXT("grip"), DescribeClinchContact());
                return;
            }
        }
    }
    if (PriorSeconds < ReachActiveUntil && PhaseSeconds >= ReachActiveUntil)
    {
        Record(IsLiveCourtyardPlayer() ? CourtyardGrabMissed : TEXT("Reach missed"));
        LogClinch(TEXT("whiff"), IsValid(Opponent) ? DescribeClinchContact() : TEXT("reason=no_target"));
    }
    if (PhaseSeconds >= ReachRecovery)
    {
        FinishClinchAction();
        LogClinch(TEXT("reach_ready"));
    }
}

void ARiverlightDojoFighter::ReleaseClinchHold(bool bEscaped)
{
    const bool bMovingStep = RelayClinchStep.Action != 0;
    ClearRelayClinchStep();
    const double HeldSeconds = bNetworkSparring
        ? FMath::Max(0.0, SparringTime() - SparringSnapshot.ClinchPhaseStartedAt) : PhaseSeconds;
    FString Details = FString::Printf(TEXT("held_ms=%.3f separation_cm=%.3f rival_x_cm=%.3f rival_y_cm=%.3f"),
        HeldSeconds * 1000.0, FVector::Dist2D(GetActorLocation(), Opponent->GetActorLocation()),
        Opponent->GetActorLocation().X, Opponent->GetActorLocation().Y);
    if (bNetworkSparring)
    {
        Details += bEscaped ? TEXT(" reason=input") : TEXT(" reason=timeout");
    }
    LogClinch(TEXT("breakaway"), Details);
    Phase = Opponent->Phase = EPhase::ClinchUnwind;
    PhaseSeconds = Opponent->PhaseSeconds = 0.f;
    BlockedClinchThrowSide = 0;
    if (ClinchThrowSide)
    {
        ClinchThrowSide = Opponent->ClinchThrowSide = 0;
        PlayPose(GuardPose, 1.f, 0.08f, 0.12f, true);
    }
    else
    {
        ResumeClinchPose();
    }
    Opponent->PlayPose(Opponent->LightResponse, 1.25f, 0.07f, 0.12f);
    Record(bMovingStep ? (HeldSeconds >= BreakawayTime ? GripStepTimedOut : GripStepInterrupted)
        : TEXT("Partner broke the hold"));
    PublishClinchPhase(TEXT("clinch_breakaway"));
    Opponent->PublishClinchPhase(TEXT("clinch_breakaway"));
}

bool ARiverlightDojoFighter::IsAcademyClinchShovePractice() const
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
    return Court && Court->IsAcademyClinchShovePractice(*this);
}

bool ARiverlightDojoFighter::HasMatchingClinchReceiver(EPhase ExpectedPhase) const
{
    return HasAuthority() && IsValid(Opponent) && Opponent->HasAuthority()
        && bClinchInitiator && Health > 0 && Opponent->Health > 0
        && !bGuardHeld && !Opponent->bGuardHeld && Opponent->Opponent == this
        && !Opponent->bClinchInitiator && Opponent->Phase == ExpectedPhase
        && ClinchAction != 0 && Opponent->ClinchAction == ClinchAction;
}

bool ARiverlightDojoFighter::OwnsRelayClinchStepInput() const
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
    return HasClinchHold() && (RelayClinchStep.Action != 0 || (Court && Court->IsSelectedSoloClinchPair(*this)));
}

bool ARiverlightDojoFighter::CanMoveRelayClinchPair() const
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
    return HasClinchHold() && Court && Court->IsSelectedSoloClinchPair(*this)
        && HasMatchingClinchReceiver(EPhase::ClinchHeld) && HasClinchFacingAndRange()
        && !bSparringSuspended && !Opponent->bSparringSuspended
        && !bDojoCrouchHeld && !Opponent->bDojoCrouchHeld
        && !bEquipmentReady && !Opponent->bEquipmentReady && !HasRelayWeight() && !Opponent->HasRelayWeight();
}

bool ARiverlightDojoFighter::TryRelayClinchStep(int32 Side)
{
    if (!OwnsRelayClinchStepInput())
    {
        return false;
    }
    if (RelayClinchStep.Action != 0)
    {
        return true;
    }
    if (Side == 0)
    {
        ClinchStepFeedback = TEXT("Tilt left or right, then click L3");
    }
    else if (PhaseSeconds < HoldBeforeCommit)
    {
        ClinchStepFeedback = TEXT("Let the grip settle, then tap again");
    }
    else if (PhaseSeconds + GripStepSeconds >= BreakawayTime)
    {
        ClinchStepFeedback = TEXT("Too late to step | Finish the grip now");
    }
    else if (CanMoveRelayClinchPair())
    {
        const FVector Start = GetActorLocation();
        const FVector ReceiverStart = Opponent->GetActorLocation();
        const FVector Bearing = (ReceiverStart - Start).GetSafeNormal2D();
        const FVector Direction = FVector(-Bearing.Y, Bearing.X, 0.0) * Side;
        const double FloorZ = GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z;
        const double ReceiverFloorZ = Opponent->GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z;
        const FVector Delta = Direction * GripStepDistance;
        constexpr int32 Segments = 7;
        static_assert(GripStepDistance / Segments <= GripStepIncrement);
        for (int32 Index = 0; Index <= Segments; ++Index)
        {
            const FVector Offset = Delta * (static_cast<double>(Index) / Segments);
            FFindFloorResult Floor, ReceiverFloor;
            if (!GripStepSupport(*this, Start + Offset, FloorZ, Floor)
                || !GripStepSupport(*Opponent, ReceiverStart + Offset, ReceiverFloorZ, ReceiverFloor))
            {
                ClinchStepFeedback = TEXT("Step needs level footing for both | Try the other side or finish");
                LogClinch(TEXT("grip_step_rejected"), TEXT("floor"));
                return true;
            }
        }
        if (!GripStepLaneClear(*this, Start, Start + Delta) || !GripStepLaneClear(*Opponent, ReceiverStart, ReceiverStart + Delta))
        {
            ClinchStepFeedback = TEXT("Step lane blocked | Try the other side or finish");
            LogClinch(TEXT("grip_step_rejected"), TEXT("capsule"));
            return true;
        }

        ClinchStepFeedback = nullptr;
        RelayClinchStep.Receiver = Opponent.Get();
        RelayClinchStep.Direction = Direction;
        RelayClinchStep.Start = Start;
        RelayClinchStep.ReceiverStart = ReceiverStart;
        RelayClinchStep.FloorZ = FloorZ;
        RelayClinchStep.ReceiverFloorZ = ReceiverFloorZ;
        RelayClinchStep.EndSeconds = PhaseSeconds + GripStepSeconds;
        RelayClinchStep.Action = ClinchAction;
        SetLocomotionFootIK(true);
        Opponent->SetLocomotionFootIK(true);
        LogClinch(TEXT("grip_step_start"));
    }
    else
    {
        ClinchStepFeedback = TEXT("Step unavailable | Keep both feet planted and face your rival");
    }
    return true;
}

bool ARiverlightDojoFighter::BufferClinchStepFinish(EClinchStepFinish Finish)
{
    if (RelayClinchStep.Action == 0)
    {
        return false;
    }
    if (CanMoveRelayClinchPair() && RelayClinchStep.Action == ClinchAction && RelayClinchStep.Receiver.Get() == Opponent.Get()
        && PhaseSeconds < BreakawayTime && PhaseSeconds >= RelayClinchStep.EndSeconds - GripStepBufferSeconds
        && RelayClinchStep.Finish == EClinchStepFinish::None)
    {
        RelayClinchStep.Finish = Finish;
        LogClinch(TEXT("grip_step_finish_queued"));
    }
    return true;
}

void ARiverlightDojoFighter::ClearRelayClinchStep()
{
    ClinchStepFeedback = nullptr;
    if (RelayClinchStep.Action == 0)
    {
        return;
    }
    const auto ReceiverHandle = RelayClinchStep.Receiver;
    const uint32 Action = RelayClinchStep.Action;
    RelayClinchStep = {};
    if (auto* Receiver = ReceiverHandle.Get();
        Receiver && Receiver->ClinchAction == Action && Receiver->Phase == EPhase::ClinchHeld)
    {
        Receiver->GetCharacterMovement()->StopMovementImmediately();
        Receiver->ApplyClinchLean(Receiver->PhaseSeconds, Receiver->ClinchOrigin.Z);
    }
    GetCharacterMovement()->StopMovementImmediately();
    ApplyClinchLean(PhaseSeconds, ClinchOrigin.Z);
}

void ARiverlightDojoFighter::TickRelayClinchStep()
{
    auto& Step = RelayClinchStep;
    const auto UnwindStep = [this](const TCHAR* Reason)
    {
        LogClinch(TEXT("grip_step_interrupted"), Reason);
        if (RelayClinchStep.Receiver.Get() == Opponent.Get() && RelayClinchStep.Action == ClinchAction
            && HasMatchingClinchReceiver(EPhase::ClinchHeld))
        {
            ReleaseClinchHold();
        }
        else
        {
            CancelClinch(Reason);
            Record(GripStepInterrupted);
        }
    };
    if (Step.Receiver.Get() != Opponent.Get() || Step.Action != ClinchAction || !CanMoveRelayClinchPair())
    {
        UnwindStep(TEXT("grip_step_pair_lost"));
        return;
    }

    auto& Receiver = *Opponent;
    auto* Movement = GetCharacterMovement();
    auto* ReceiverMovement = Receiver.GetCharacterMovement();
    const double Alpha = FMath::Clamp(1.0 - (static_cast<double>(Step.EndSeconds) - PhaseSeconds) / GripStepSeconds,
        0.0, 1.0);
    const double Desired = GripStepDistance * FMath::SmoothStep(0.0, 1.0, Alpha);
    while (Step.Travel < Desired)
    {
        const FVector Offset = Step.Direction * Step.Travel;
        const FVector Start = GetActorLocation();
        const FVector ReceiverStart = Receiver.GetActorLocation();
        if (!Start.Equals(Step.Start + Offset, GripStepPositionTolerance)
            || !ReceiverStart.Equals(Step.ReceiverStart + Offset, GripStepPositionTolerance))
        {
            UnwindStep(TEXT("grip_step_displaced"));
            return;
        }

        const double Next = FMath::Min(Desired, Step.Travel + GripStepIncrement);
        const FVector Delta = Step.Direction * (Next - Step.Travel);
        const FVector End = Start + Delta;
        const FVector ReceiverEnd = ReceiverStart + Delta;
        FFindFloorResult Floor, ReceiverFloor;
        bool bComplete = GripStepLaneClear(*this, Start, End) && GripStepLaneClear(Receiver, ReceiverStart, ReceiverEnd)
            && GripStepSupport(*this, End, Step.FloorZ, Floor)
            && GripStepSupport(Receiver, ReceiverEnd, Step.ReceiverFloorZ, ReceiverFloor);
        if (bComplete)
        {
            FScopedMovementUpdate InitiatorMove(GetCapsuleComponent(), EScopedUpdate::DeferredUpdates);
            FScopedMovementUpdate ReceiverMove(Receiver.GetCapsuleComponent(), EScopedUpdate::DeferredUpdates);
            FHitResult Hit, ReceiverHit;
            Movement->MoveUpdatedComponent(Delta, GetActorQuat(), true, &Hit);
            ReceiverMovement->MoveUpdatedComponent(Delta, Receiver.GetActorQuat(), true, &ReceiverHit);
            bComplete = !Hit.bBlockingHit && !ReceiverHit.bBlockingHit && !Hit.bStartPenetrating && !ReceiverHit.bStartPenetrating
                && GetActorLocation().Equals(End, GripStepPositionTolerance)
                && Receiver.GetActorLocation().Equals(ReceiverEnd, GripStepPositionTolerance)
                && GripStepSupport(*this, GetActorLocation(), Step.FloorZ, Floor)
                && GripStepSupport(Receiver, Receiver.GetActorLocation(), Step.ReceiverFloorZ, ReceiverFloor);
            if (!bComplete)
            {
                ReceiverMove.RevertMove();
                InitiatorMove.RevertMove();
            }
            else
            {
                Movement->CurrentFloor = Floor;
                ReceiverMovement->CurrentFloor = ReceiverFloor;
                Step.Travel = Next;
            }
        }
        // Deferred overlap dispatch can end the grip as the move scopes close.
        if (Step.Action == 0)
        {
            return;
        }
        if (!CanMoveRelayClinchPair())
        {
            UnwindStep(TEXT("grip_step_pair_lost"));
            return;
        }
        if (!bComplete)
        {
            const bool bHadFinish = Step.Finish != EClinchStepFinish::None;
            LogClinch(TEXT("grip_step_blocked"), FString::Printf(TEXT("travel_cm=%.3f"), Step.Travel));
            const bool bStillSupported = GripStepSupport(*this, Start, Step.FloorZ, Floor)
                && GripStepSupport(Receiver, ReceiverStart, Step.ReceiverFloorZ, ReceiverFloor)
                && GripStepLaneClear(*this, Start, Start) && GripStepLaneClear(Receiver, ReceiverStart, ReceiverStart);
            if (!bStillSupported)
            {
                UnwindStep(TEXT("grip_step_endpoint_lost"));
                return;
            }
            ClearRelayClinchStep();
            ClinchStepFeedback = bHadFinish ? TEXT("Step blocked, finish dropped | Tap a finish again or step the other way")
                : TEXT("Step blocked | Try the other side or finish");
            return;
        }
    }

    if (PhaseSeconds < Step.EndSeconds || Step.Travel < GripStepDistance)
    {
        ApplyClinchLean(PhaseSeconds, ClinchOrigin.Z);
        Receiver.ApplyClinchLean(Receiver.PhaseSeconds, Receiver.ClinchOrigin.Z);
        const float Weight = FMath::Sin(UE_PI * Step.Travel / GripStepDistance);
        const FVector Direction = Step.Direction;
        const float Roll = 7.f * Weight;
        SetFootworkLean(LeanPitch - 3.f * Weight, LeanRoll + Roll * FVector::DotProduct(Direction, GetActorRightVector()));
        return;
    }

    const EClinchStepFinish Finish = Step.Finish;
    ClearRelayClinchStep();
    BlockedClinchThrowSide = 0;
    LogClinch(TEXT("grip_step_planted"));
    switch (Finish)
    {
    case EClinchStepFinish::Forward: TryClinchThrow(); break;
    case EClinchStepFinish::Right: TryRelaySideThrow(1); break;
    case EClinchStepFinish::Left: TryRelaySideThrow(-1); break;
    case EClinchStepFinish::Shove: TryAcademyClinchShove(); break;
    default: break;
    }
    if (Finish != EClinchStepFinish::None && HasClinchHold())
    {
        ClinchStepFeedback = TEXT("Queued finish unavailable | Choose another finish");
    }
}

const TCHAR* ARiverlightDojoFighter::GetClinchStepCue() const
{
    if (!OwnsRelayClinchStepInput())
    {
        return nullptr;
    }
    if (RelayClinchStep.Action != 0)
    {
        if (RelayClinchStep.Finish != EClinchStepFinish::None)
        {
            return TEXT("Finish queued | Plant both fighters");
        }
        return PhaseSeconds >= RelayClinchStep.EndSeconds - GripStepBufferSeconds
            ? TEXT("Tap one finish now to queue it") : TEXT("Stepping | Wait for the finish cue");
    }
    if (ClinchStepFeedback)
    {
        return ClinchStepFeedback;
    }
    return PhaseSeconds >= HoldBeforeCommit && PhaseSeconds + GripStepSeconds < BreakawayTime
        ? TEXT("Grip step  Z / X or tilt left / right + L3") : nullptr;
}

bool ARiverlightDojoFighter::CanStartAcademyClinchShove() const
{
    if (!HasClinchHold() || !IsAcademyClinchShovePractice() || PhaseSeconds < HoldBeforeCommit
        || PhaseSeconds >= BreakawayTime || !HasMatchingClinchReceiver(EPhase::ClinchHeld)
        || !HasClinchFacingAndRange())
    {
        return false;
    }

    const auto* Court = GetWorld()->GetAuthGameMode<ARiverlightGameMode>()->GetLiveCourtyard();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(AcademyClinchShove), false, this);
    Query.AddIgnoredActor(Opponent);
    return Court->GetPlayerTarget() == Opponent.Get()
        && !GetWorld()->LineTraceTestByChannel(GetActorLocation(), Opponent->GetActorLocation(), ECC_Visibility, Query);
}

bool ARiverlightDojoFighter::CanUseRelaySideThrow(EPhase ReceiverPhase, int8 Side) const
{
    if (!IsSoloRelayPractice() || !HasMatchingClinchReceiver(ReceiverPhase) || !HasClinchFacingAndRange())
    {
        return false;
    }
    const auto* Court = GetWorld()->GetAuthGameMode<ARiverlightGameMode>()->GetLiveCourtyard();
    return Court->GetPlayerTarget() == Opponent.Get()
        && (Side < 0 ? Court->IsSelectedSoloClinchPair(*this) && RelaySideThrowLeftPose && Opponent->RelaySideFallLeftPose
                     : RelaySideThrowPose && Opponent->RelaySideFallPose)
        && GetMesh()->GetAnimInstance() && Opponent->GetMesh()->GetAnimInstance();
}

bool ARiverlightDojoFighter::FindRelaySideThrowLaunch(int8 Side, FVector& Launch) const
{
    const auto& Receiver = *Opponent;
    const auto* Movement = Receiver.GetCharacterMovement();
    const auto* Capsule = Receiver.GetCapsuleComponent();
    const FVector Start = Receiver.GetActorLocation();
    const FVector Forward = (Start - GetActorLocation()).GetSafeNormal2D();
    const FVector Right(-Forward.Y, Forward.X, 0.0);
    const FVector SideVelocity = (Right * Side + Forward * 0.18).GetSafeNormal2D() * SideThrowSpeed;
    const double Gravity = -Movement->GetGravityZ();
    if (Gravity < 850.0 || Gravity > 1100.0)
    {
        return false;
    }
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RelaySideThrow), false, &Receiver);
    FCollisionQueryParams PairQuery(SCENE_QUERY_STAT(RelayPairContact), false, this);
    PairQuery.AddIgnoredActor(&Receiver);
    if (GetWorld()->SweepTestByChannel(GetActorLocation(), Start, FQuat::Identity, ECC_Visibility,
            FCollisionShape::MakeSphere(5.f), PairQuery))
    {
        return false;
    }

    const auto Shape = Capsule->GetCollisionShape();
    const FCollisionResponseParams Response(Capsule->GetCollisionResponseToChannels());
    const auto Pawns = FCollisionObjectQueryParams(ECC_Pawn);
    const double FloorZ = Movement->CurrentFloor.HitResult.ImpactPoint.Z;
    const double Flight = 2.0 * SideThrowLift / Gravity;
    // Include floor-height and movement integration margin at the far end of the lane.
    const FVector End = Start + SideVelocity * (Flight + 0.065);
    const int32 Steps = FMath::CeilToInt(FVector::Dist2D(Start, End) / 10.0);
    FVector Previous = Start;
    for (int32 Index = 1; Index <= Steps; ++Index)
    {
        const double Time = (Flight + 0.065) * Index / Steps;
        const FVector Ground = Start + SideVelocity * Time;
        const FVector Arc = Ground + FVector::UpVector * FMath::Max(0.0, Time * (SideThrowLift - 0.5 * Gravity * Time));
        FFindFloorResult Floor;
        Movement->FindFloor(Ground, Floor, false);
        if (!Floor.IsWalkableFloor() || FMath::Abs(Floor.HitResult.ImpactPoint.Z - FloorZ) > ShoveFloorToleranceCm
            || GetWorld()->SweepTestByChannel(Previous, Arc, FQuat::Identity, Capsule->GetCollisionObjectType(), Shape, Query, Response)
            || GetWorld()->SweepTestByObjectType(Previous, Arc, FQuat::Identity, Pawns, Shape, Query)
            || GetWorld()->SweepTestByChannel(Previous, Arc, FQuat::Identity, ECC_Visibility,
                Shape, Query))
        {
            return false;
        }
        for (const double EdgeSign : {-1.0, 1.0})
        {
            const FVector Edge = Ground + Forward * (EdgeSign * Capsule->GetScaledCapsuleRadius() * 0.65);
            const FVector Surface(Edge.X, Edge.Y, FloorZ);
            FHitResult Support;
            if (!GetWorld()->LineTraceSingleByChannel(Support, Surface + FVector::UpVector * 5.0,
                    Surface - FVector::UpVector * 5.0, Capsule->GetCollisionObjectType(), Query, Response)
                || !Movement->IsWalkable(Support) || FMath::Abs(Support.ImpactPoint.Z - FloorZ) > ShoveFloorToleranceCm)
            {
                return false;
            }
        }
        Previous = Arc;
    }
    Launch = SideVelocity + FVector::UpVector * SideThrowLift;
    return true;
}

void ARiverlightDojoFighter::TryRelaySideThrow(int8 Side)
{
    if (BufferClinchStepFinish(Side < 0 ? EClinchStepFinish::Left : EClinchStepFinish::Right))
    {
        return;
    }
    if (!HasClinchHold() || PhaseSeconds < HoldBeforeCommit || PhaseSeconds >= BreakawayTime
        || !CanUseRelaySideThrow(EPhase::ClinchHeld, Side))
    {
        return;
    }
    FVector Launch;
    if (!FindRelaySideThrowLaunch(Side, Launch))
    {
        const auto* Court = GetWorld()->GetAuthGameMode<ARiverlightGameMode>()->GetLiveCourtyard();
        if (Court->IsSelectedSoloClinchPair(*this))
        {
            if (BlockedClinchThrowSide != Side)
            {
                LogClinch(TEXT("side_throw_blocked"), Side < 0 ? TEXT("left_before_windup") : TEXT("right_before_windup"));
            }
            BlockedClinchThrowSide = Side;
        }
        else
        {
            ReleaseClinchHold();
            LogClinch(TEXT("side_throw_blocked"), TEXT("before_windup"));
        }
        return;
    }
    auto& Receiver = *Opponent;
    SetActorRotation(FRotator(0, (Receiver.GetActorLocation() - GetActorLocation()).Rotation().Yaw, 0));
    Receiver.SetActorRotation(FRotator(0, (GetActorLocation() - Receiver.GetActorLocation()).Rotation().Yaw, 0));
    BlockedClinchThrowSide = 0;
    ClinchThrowSide = Receiver.ClinchThrowSide = Side;
    Phase = Receiver.Phase = EPhase::ClinchWindup;
    PhaseSeconds = Receiver.PhaseSeconds = 0.f;
    SetFootworkLean(0.f, 0.f);
    Receiver.SetFootworkLean(0.f, 0.f);
    PlayPose(Side < 0 ? RelaySideThrowLeftPose : RelaySideThrowPose, 1.f, 0.055f, 0.10f);
    Receiver.PlayPose(Side < 0 ? Receiver.RelaySideFallLeftPose : Receiver.RelaySideFallPose, 1.f, 0.055f, 0.10f);
    LogClinch(TEXT("side_throw_windup"), Side < 0 ? TEXT("left") : TEXT("right"));
}

void ARiverlightDojoFighter::TryAcademyClinchShove()
{
    if (BufferClinchStepFinish(EClinchStepFinish::Shove))
    {
        return;
    }
    if (!CanStartAcademyClinchShove())
    {
        LogClinch(TEXT("shove_denied"), FString::Printf(TEXT("held_ms=%.3f"), PhaseSeconds * 1000.f));
        return;
    }

    auto& Receiver = *Opponent;
    ClinchShoveDirection = (Receiver.GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
    Receiver.ClinchOrigin = Receiver.GetActorLocation();
    Receiver.ClinchFloorZ = Receiver.GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z;
    Phase = Receiver.Phase = EPhase::ClinchUnwind;
    PhaseSeconds = Receiver.PhaseSeconds = 0.f;
    ResumeClinchPose();
    Receiver.PlayPose(Receiver.LightResponse, 1.25f, 0.07f, 0.12f);
    LogAcademyClinchShove(TEXT("shove_start"));
}

void ARiverlightDojoFighter::LogAcademyClinchShove(const TCHAR* Event) const
{
    const auto& Receiver = *Opponent;
    const auto& Floor = Receiver.GetCharacterMovement()->CurrentFloor;
    const FVector Position = Receiver.GetActorLocation();
    const double Travel = FVector::Dist2D(Position, Receiver.ClinchOrigin);
    LogClinch(Event, FString::Printf(
        TEXT("initiator_id=%u receiver_id=%u receiver=%s receiver_x_cm=%.3f receiver_y_cm=%.3f receiver_z_cm=%.3f travel_cm=%.3f remaining_cm=%.3f floor_walkable=%d floor_z_cm=%.3f grounded_receiver=%d blockage=%s"),
        GetUniqueID(), Receiver.GetUniqueID(), *Receiver.GetGroundSparId().ToString(),
        Position.X, Position.Y, Position.Z, Travel,
        FMath::Max(0.0, ShoveDistanceCm - Travel), Floor.IsWalkableFloor(), Floor.HitResult.ImpactPoint.Z,
        Receiver.IsClinchGrounded(), ClinchShoveStop ? ClinchShoveStop : TEXT("none")));
}

void ARiverlightDojoFighter::TickAcademyClinchShove()
{
    if (!IsAcademyClinchShovePractice() || !HasMatchingClinchReceiver(EPhase::ClinchUnwind)
        || !IsClinchGrounded() || !Opponent->IsClinchGrounded())
    {
        CancelClinch(TEXT("shove_pair_lost"));
        return;
    }

    auto& Receiver = *Opponent;
    auto* Movement = Receiver.GetCharacterMovement();
    const bool bWasMoving = !ClinchShoveStop;
    const FVector Start = Receiver.GetActorLocation();
    const double Travel = FVector::DotProduct(Start - Receiver.ClinchOrigin, ClinchShoveDirection);
    const double Desired = ShoveDistanceCm * FMath::SmoothStep(0.f, ShoveTravelSeconds, PhaseSeconds);
    const double Step = FMath::Clamp(Desired - Travel, 0.0, 4.0);
    if (!ClinchShoveStop && Step > UE_KINDA_SMALL_NUMBER)
    {
        const FVector Delta = ClinchShoveDirection * Step;
        FFindFloorResult Floor;
        const auto IsSupported = [&Receiver](const FFindFloorResult& Result)
        {
            return Result.IsWalkableFloor()
                && FMath::Abs(Result.HitResult.ImpactPoint.Z - Receiver.ClinchFloorZ) <= ShoveFloorToleranceCm;
        };
        Movement->FindFloor(Start + Delta, Floor, false);
        if (!IsSupported(Floor))
        {
            ClinchShoveStop = TEXT("floor_ahead");
        }
        else
        {
            FScopedMovementUpdate ScopedMove(Receiver.GetCapsuleComponent(), EScopedUpdate::DeferredUpdates);
            FHitResult Hit;
            // Sweep without penetration adjustment or sliding, and retain only supported movement.
            Movement->MoveUpdatedComponent(Delta, Receiver.GetActorQuat(), true, &Hit);
            Movement->FindFloor(Receiver.GetActorLocation(), Floor, false);
            if (Hit.bStartPenetrating || !IsSupported(Floor))
            {
                ScopedMove.RevertMove();
                ClinchShoveStop = Hit.bStartPenetrating ? TEXT("penetrating") : TEXT("floor_after_sweep");
            }
            else
            {
                Movement->CurrentFloor = Floor;
                if (Hit.bBlockingHit)
                {
                    ClinchShoveStop = TEXT("sweep_blocked");
                }
            }
        }
    }

    const double FinalTravel = FVector::Dist2D(Receiver.GetActorLocation(), Receiver.ClinchOrigin);
    if (!ClinchShoveStop && (FinalTravel >= ShoveDistanceCm - 0.01 || PhaseSeconds >= ShoveRecoverySeconds))
    {
        ClinchShoveStop = FinalTravel >= ShoveDistanceCm - 0.01 ? TEXT("none") : TEXT("time_limit");
    }
    if (ClinchShoveStop && bWasMoving)
    {
        LogAcademyClinchShove(FinalTravel > 0.01 ? TEXT("shove_commit") : TEXT("shove_blocked"));
    }
    if (PhaseSeconds >= ShoveRecoverySeconds)
    {
        Receiver.FinishClinchAction();
        const TCHAR* FinalBlockage = ClinchShoveStop;
        FinishClinchAction();
        ClinchShoveStop = FinalBlockage;
        LogAcademyClinchShove(TEXT("shove_recovered"));
        ClinchShoveStop = nullptr;
    }
}

void ARiverlightDojoFighter::ResumeClinchPose()
{
    if (auto* Animation = GetMesh()->GetAnimInstance())
    {
        const float ClipPosition = Animation->Montage_GetPosition(CurrentPose);
        Animation->Montage_Resume(CurrentPose);
        TrackSparringPose(ESparringPose::ClinchRelease, ReachRate, ClipPosition);
    }
}

void ARiverlightDojoFighter::LaunchClinchReceiver()
{
    if (ClinchThrowSide && (!CanUseRelaySideThrow(EPhase::ClinchWindup, ClinchThrowSide)
        || Opponent->ClinchThrowSide != ClinchThrowSide))
    {
        CancelClinch(TEXT("side_throw_lost_pair"));
        return;
    }
    if (Opponent->Phase != EPhase::ClinchWindup || !HasClinchFacingAndRange())
    {
        LogClinch(TEXT("throw_denied"), TEXT("reason=lost_grip"));
        FinishClinchAction();
        if (Opponent->IsClinchBusy())
        {
            Opponent->FinishClinchAction();
        }
        return;
    }

    auto& Target = *Opponent;
    const FVector Forward = (Target.GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
    const FVector Side(-Forward.Y, Forward.X, 0.0);
    const FVector Direction = (Forward + Side * 0.18).GetSafeNormal2D();
    FVector Launch = Direction * ThrowForwardCmS + FVector::UpVector * ThrowUpCmS;
    if (ClinchThrowSide && (FVector::DotProduct(Target.GetActorForwardVector(), -Forward) < 0.85
        || !FindRelaySideThrowLaunch(ClinchThrowSide, Launch)))
    {
        ReleaseClinchHold();
        LogClinch(TEXT("side_throw_blocked"), TEXT("at_release"));
        return;
    }
    Phase = EPhase::ClinchReleased;
    PhaseSeconds = 0.f;
    ClinchReleasedAt = Target.ClinchReleasedAt = GetWorld()->GetTimeSeconds();
    Target.Phase = EPhase::ClinchAir;
    Target.PhaseSeconds = 0.f;
    Target.ClinchOrigin = Target.GetActorLocation();
    Target.ClinchFloorZ = Target.GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z;
    Target.ClinchPeakZ = Target.ClinchOrigin.Z;
    Target.ClinchNextAirSample = 0.f;
    Target.bClinchSawAirborne = false;
    Target.SetLocomotionFootIK(false);
    if (!ClinchThrowSide)
    {
        Target.PlayPose(Target.HeavyResponse, 1.18f, 0.05f, 0.12f);
        ResumeClinchPose();
    }
    Target.ClinchLaunchVelocity = Launch;
    Target.LaunchCharacter(Launch, true, true);
    Record(ClinchThrowSide ? TEXT("Side throw released") : TEXT("Clinch throw released"));
    PublishClinchPhase(TEXT("clinch_release"));
    Target.PublishClinchPhase(TEXT("clinch_air"));
    LogClinch(TEXT("throw"), FString::Printf(
        TEXT("launch_x_cm_s=%.3f launch_y_cm_s=%.3f launch_up_cm_s=%.3f launch_away_cm_s=%.3f rival_x_cm=%.3f rival_y_cm=%.3f rival_z_cm=%.3f"),
        Launch.X, Launch.Y, Launch.Z, Launch.Size2D(), Target.ClinchOrigin.X, Target.ClinchOrigin.Y, Target.ClinchOrigin.Z));
}

void ARiverlightDojoFighter::ObserveClinchLanding(const FHitResult& Hit)
{
    if (!bClinchSawAirborne || !GetCharacterMovement()->IsWalkable(Hit))
    {
        return;
    }
    ClinchFloorZ = Hit.ImpactPoint.Z;
    Phase = EPhase::ClinchLand;
    PhaseSeconds = 0.f;
    if (ClinchThrowSide)
    {
        if (auto* Animation = GetMesh()->GetAnimInstance(); Animation && CurrentPose)
        {
            Animation->Montage_SetPosition(CurrentPose, SideThrowLandingPoseTime);
        }
    }
    else
    {
        SetLocomotionFootIK(true);
        PlayPose(LandPose, 1.1f, 0.04f, 0.11f);
    }
    FString Details = FString::Printf(TEXT("walkable=1 %s"), *DescribeClinchFlight());
    if (bNetworkSparring && IsSparringClinchAvailable() && Opponent->Phase == EPhase::ClinchReleased)
    {
        const int32 Before = Health;
        Health = FMath::Max(0, Before - SparringThrowDamage);
        Opponent->ContactPoint = Hit.ImpactPoint;
        Opponent->bContactFeedback = true;
        Opponent->bLastBlocked = false;
        Opponent->Record(FString::Printf(TEXT("Clinch throw landed   -%d"), Before - Health));
        Opponent->PublishSparring(TEXT("clinch_impact"));
        Details += FString::Printf(TEXT(" damage=%d hp_before=%d hp=%d"), Before - Health, Before, Health);
        PublishClinchPhase(TEXT("clinch_land"));
        LogClinch(TEXT("landed"), Details);
        if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightSparringGameMode>())
        {
            Mode->NotifyClinchLanded(*Opponent, *this, Hit.ImpactPoint);
        }
        return;
    }
    PublishClinchPhase(TEXT("clinch_land"));
    LogClinch(TEXT("landed"), Details);
}

void ARiverlightDojoFighter::TickClinch(float DeltaSeconds)
{
    if (!IsValid(Opponent) && !(Phase == EPhase::ClinchReach && IsLiveCourtyardPlayer()))
    {
        FinishClinchAction();
        return;
    }
    const float Before = PhaseSeconds;
    PhaseSeconds = bNetworkSparring
        ? static_cast<float>(FMath::Max(0.0, SparringTime() - SparringSnapshot.ClinchPhaseStartedAt))
        : PhaseSeconds + DeltaSeconds;
    if (!ClinchThrowSide && Phase != EPhase::ClinchReach && (Phase != EPhase::ClinchAir || GetCharacterMovement()->IsFalling()))
    {
        ApplyClinchLean(PhaseSeconds, ClinchOrigin.Z);
    }
    switch (Phase)
    {
    case EPhase::ClinchReach:
        TickClinchReach(Before, DeltaSeconds);
        break;
    case EPhase::ClinchHeld:
        if (bClinchInitiator && PhaseSeconds >= BreakawayTime)
        {
            ReleaseClinchHold();
        }
        else if (bClinchInitiator && RelayClinchStep.Action != 0)
        {
            TickRelayClinchStep();
        }
        break;
    case EPhase::ClinchWindup:
        if (bClinchInitiator && PhaseSeconds >= (ClinchThrowSide ? SideThrowWindupTime : ThrowWindupTime))
        {
            LaunchClinchReceiver();
        }
        break;
    case EPhase::ClinchAir:
        if (GetCharacterMovement()->IsFalling())
        {
            const bool bFirstAir = !bClinchSawAirborne;
            bClinchSawAirborne = true;
            ClinchPeakZ = FMath::Max(ClinchPeakZ, GetActorLocation().Z);
            if (PhaseSeconds >= ClinchNextAirSample)
            {
                ClinchNextAirSample = PhaseSeconds + 0.043f;
                LogClinch(bFirstAir ? TEXT("airborne") : TEXT("air_sample"), DescribeClinchFlight());
            }
        }
        else if (PhaseSeconds > 0.95f)
        {
            LogClinch(TEXT("launch_refused"), DescribeClinchFlight());
            FinishClinchAction();
            if (Opponent->Phase == EPhase::ClinchReleased)
            {
                Opponent->FinishClinchAction();
            }
        }
        break;
    case EPhase::ClinchLand:
        if (PhaseSeconds >= LandRecoveryTime && IsClinchGrounded() && Opponent->IsClinchGrounded()
            && Opponent->Phase == EPhase::ClinchReleased)
        {
            const float Recovery = PhaseSeconds;
            FinishClinchAction();
            Opponent->FinishClinchAction();
            Opponent->bClinchThrowRecovered = true;
            const bool bInitiatorReady = Opponent->Phase == EPhase::Ready;
            const bool bReceiverReady = Phase == EPhase::Ready;
            const bool bStudentCanMove = (bRival ? Opponent.Get() : this)->AllowsMovement();
            const bool bRivalCanMove = (bRival ? this : Opponent.Get())->AllowsMovement();
            FString Details = FString::Printf(TEXT("recovery_ms=%.3f student_ready=%d rival_ready=%d %s"),
                Recovery * 1000.f, bStudentCanMove, bRivalCanMove, *DescribeClinchFlight());
            if (bNetworkSparring)
            {
                Details += FString::Printf(TEXT(" initiator_ready=%d receiver_ready=%d hp=%d"),
                    bInitiatorReady, bReceiverReady, Health);
                if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightSparringGameMode>())
                {
                    Mode->NotifyFighterRecovered(*this);
                }
            }
            LogClinch(TEXT("recovered"), Details);
            if (const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>())
            {
                if (auto* Courtyard = Mode->GetLiveCourtyard())
                {
                    Courtyard->ObserveGuidedThrowRecovery(*Opponent, *this);
                }
            }
        }
        break;
    case EPhase::ClinchUnwind:
        if (!ClinchShoveDirection.IsNearlyZero())
        {
            TickAcademyClinchShove();
        }
        else if (!bClinchInitiator && IsValid(Opponent) && Opponent->Opponent == this
            && Opponent->ClinchAction == ClinchAction && !Opponent->ClinchShoveDirection.IsNearlyZero())
        {
            // The initiator owns recoil and pair recovery.
        }
        else if (PhaseSeconds >= UnwindTime)
        {
            FinishClinchAction();
            LogClinch(TEXT("breakaway_ready"));
        }
        break;
    default:
        break;
    }
}

void ARiverlightDojoFighter::ApplyClinchLean(float Seconds, double OriginZ)
{
    const float BracePitch = bClinchInitiator ? -5.f : 8.f;
    const float BraceRoll = bClinchInitiator ? 6.f : -8.f;
    switch (Phase)
    {
    case EPhase::ClinchReach:
    {
        const double Weight = FMath::Sin(UE_PI * FMath::Clamp(static_cast<double>(Seconds / ReachRecovery), 0.0, 1.0));
        SetFootworkLean(static_cast<float>(-5.5 * Weight), static_cast<float>(2.0 * Weight));
        break;
    }
    case EPhase::ClinchHeld:
    {
        const float Weight = FMath::SmoothStep(0.f, 0.21f, Seconds);
        SetFootworkLean(BracePitch * Weight, BraceRoll * Weight);
        if (!bClinchInitiator && IsValid(Opponent) && Opponent->RelayClinchStep.Receiver.Get() == this
            && Opponent->RelayClinchStep.Action == ClinchAction && ClinchAction != 0)
        {
            const auto& Step = Opponent->RelayClinchStep;
            const double Shift = FMath::Sin(UE_PI * Step.Travel / GripStepDistance);
            SetFootworkLean(LeanPitch - 3.f * Shift,
                LeanRoll + 7.f * Shift * FVector::DotProduct(Step.Direction, GetActorRightVector()));
        }
        break;
    }
    case EPhase::ClinchWindup:
    {
        const float Load = FMath::SmoothStep(0.f, ThrowWindupTime, Seconds);
        SetFootworkLean(BracePitch + (bClinchInitiator ? -11.f : 15.f) * Load,
            BraceRoll + (bClinchInitiator ? 17.f : -18.f) * Load);
        break;
    }
    case EPhase::ClinchReleased:
    {
        const float Weight = 1.f - FMath::SmoothStep(0.f, 0.45f, Seconds);
        SetFootworkLean(-16.f * Weight, 23.f * Weight);
        break;
    }
    case EPhase::ClinchAir:
    {
        const float Lift = FMath::Clamp(static_cast<float>((GetActorLocation().Z - OriginZ) / 48.0), 0.f, 1.f);
        SetFootworkLean(18.f + 13.f * Lift, -22.f - 14.f * Lift);
        break;
    }
    case EPhase::ClinchLand:
    {
        const float Weight = 1.f - FMath::SmoothStep(0.f, LandRecoveryTime, Seconds);
        SetFootworkLean(-9.f * Weight, -11.f * Weight);
        break;
    }
    case EPhase::ClinchUnwind:
    {
        const float Weight = 1.f - FMath::SmoothStep(0.f, UnwindTime, Seconds);
        SetFootworkLean(BracePitch * Weight, BraceRoll * Weight);
        break;
    }
    default:
        break;
    }
}

void ARiverlightDojoFighter::TickReplicaClinchPose()
{
    const bool bActive = bNetworkSparring && IsClinchBusy() && !bSparringSuspended;
    if (bActive)
    {
        const float Seconds = static_cast<float>(FMath::Max(0.0, SparringTime() - SparringSnapshot.ClinchPhaseStartedAt));
        ApplyClinchLean(Seconds, SparringSnapshot.ClinchOriginZ);
    }
    else if (bReplicaClinchLeanActive)
    {
        SetFootworkLean(0.f, 0.f);
    }
    bReplicaClinchLeanActive = bActive;
}

void ARiverlightDojoFighter::PublishClinchPhase(const TCHAR* Reason)
{
    if (!bNetworkSparring)
    {
        return;
    }
    SparringSnapshot.ClinchPhaseStartedAt = SparringTime();
    SparringSnapshot.ClinchOriginZ = ClinchOrigin.Z;
    PublishSparring(Reason);
}

void ARiverlightDojoFighter::CancelSparringClinch(const TCHAR* Reason)
{
    if (bNetworkSparring)
    {
        CancelClinch(Reason);
    }
}

void ARiverlightDojoFighter::CancelClinch(const TCHAR* Reason)
{
    if (!HasAuthority() || !IsClinchBusy() || (!bNetworkSparring && GetNetMode() != NM_Standalone))
    {
        return;
    }
    const bool bStepInterrupted = RelayClinchStep.Action != 0;
    const FString Details = FString::Printf(TEXT("reason=%s phase=%s"), Reason, PhaseName());
    LogClinch(TEXT("cancelled"), Details);
    if (Phase != EPhase::ClinchReach && IsValid(Opponent) && (bNetworkSparring || Opponent->Opponent.Get() == this)
        && Opponent->IsClinchBusy()
        && Opponent->Phase != EPhase::ClinchReach && Opponent->ClinchAction == ClinchAction
        && Opponent->bClinchInitiator != bClinchInitiator)
    {
        Opponent->LogClinch(TEXT("cancelled"), FString::Printf(TEXT("reason=%s phase=%s"), Reason, Opponent->PhaseName()));
        Opponent->FinishClinchAction();
        if (Opponent->IsLiveCourtyardPlayer())
        {
            Opponent->Record(CourtyardGrabInterrupted);
        }
    }
    FinishClinchAction();
    if (IsLiveCourtyardPlayer())
    {
        Record(bStepInterrupted ? GripStepInterrupted : CourtyardGrabInterrupted);
    }
}

void ARiverlightDojoFighter::FinishClinchAction()
{
    ClearRelayClinchStep();
    if (auto* Animation = GetMesh()->GetAnimInstance(); Animation && bClinchRootMotionOverridden)
    {
        Animation->Montage_Resume(CurrentPose);
        Animation->SetRootMotionMode(static_cast<ERootMotionMode::Type>(ClinchPreviousRootMotion));
    }
    bClinchRootMotionOverridden = false;
    ClinchThrowSide = 0;
    BlockedClinchThrowSide = 0;
    ClinchShoveDirection = FVector::ZeroVector;
    ClinchShoveStop = nullptr;
    SetLocomotionFootIK(true);
    GetCharacterMovement()->ClearAccumulatedForces();
    GetCharacterMovement()->StopMovementImmediately();
    SetFootworkLean(0.f, 0.f);
    Phase = bNetworkSparring && Health <= 0 ? EPhase::Down : EPhase::Ready;
    PhaseSeconds = 0.f;
    if (Phase == EPhase::Down)
    {
        StopPose(0.12f);
    }
    else
    {
        RefreshGuardPose();
    }
    PublishClinchPhase(TEXT("clinch_ready"));
}

FString ARiverlightDojoFighter::GetClinchPrompt() const
{
    switch (Phase)
    {
    case EPhase::ClinchReach: return TEXT("Reaching. Wait for the grip.");
    case EPhase::ClinchHeld:
        return PhaseSeconds < HoldBeforeCommit ? TEXT("Grip secured. Brace before releasing.")
            : TEXT("Press U to throw before the hold breaks.");
    case EPhase::ClinchWindup: return TEXT("Throw committed. Both fighters are braced.");
    case EPhase::ClinchReleased: return TEXT("Give your partner time to land and recover.");
    case EPhase::ClinchUnwind: return TEXT("Hold broke. Settle back into stance.");
    default: return TEXT("Walk to the teal mark and press U to reach.");
    }
}

const TCHAR* ARiverlightDojoFighter::GetCourtyardClinchCue() const
{
    const auto* View = GetAcademyView();
    const bool bRelayPad = IsSoloRelayPractice() && (!View || !View->IsSimulatedXR());
    switch (Phase)
    {
    case EPhase::ClinchReach: return PhaseSeconds < ReachActiveUntil ? TEXT("Reaching for a grip") : CourtyardGrabMissed;
    case EPhase::ClinchHeld:
        if (!bClinchInitiator)
        {
            return TEXT("Held by a rival");
        }
        if (PhaseSeconds >= HoldBeforeCommit && PhaseSeconds < BreakawayTime
            && CanUseRelaySideThrow(EPhase::ClinchHeld, -1))
        {
            if (BlockedClinchThrowSide < 0)
            {
                return TEXT("Left blocked | J / X or Square Right | K / RB or R1 Shove | U / D-pad Down Forward");
            }
            if (BlockedClinchThrowSide > 0)
            {
                return TEXT("Right blocked | 5 / RT or R2 Left | K / RB or R1 Shove | U / D-pad Down Forward");
            }
            return TEXT("5 / RT or R2 Left | J / X or Square Right | K / RB or R1 Shove | U / D-pad Down Forward");
        }
        if (CanStartAcademyClinchShove())
        {
            return CanUseRelaySideThrow(EPhase::ClinchHeld)
                ? (bRelayPad ? TEXT("U / D-pad Down Forward | J / X or Square Side | K / RB or R1 Shove")
                    : TEXT("U Forward | J / X Side | K / RB Shove"))
                : (bRelayPad ? TEXT("U / D-pad Down Throw | K / RB or R1 Shove") : TEXT("U Throw | K / RB Shove"));
        }
        return bRelayPad ? TEXT("Grip secured   U / D-pad Down Throw after hold settles")
                         : TEXT("Grip secured   U Throw");
    case EPhase::ClinchWindup:
        return ClinchThrowSide < 0 ? TEXT("Left throw committed")
            : ClinchThrowSide > 0 ? TEXT("Right throw committed") : TEXT("Throw committed");
    case EPhase::ClinchUnwind:
        return Feedback == GripStepTimedOut || Feedback == GripStepInterrupted ? *Feedback
            : ClinchShoveDirection.IsNearlyZero() ? TEXT("Hold broke") : TEXT("Shove");
    default:
        return (Feedback == CourtyardGrabMissed || Feedback == CourtyardGrabUnavailable || Feedback == CourtyardGrabGuardHeld
            || Feedback == CourtyardGrabOutOfReach || Feedback == CourtyardGrabInterrupted || Feedback == GripStepInterrupted)
            && GetWorld()->GetTimeSeconds() - FeedbackTime < 1.25 ? *Feedback : nullptr;
    }
}

FString ARiverlightDojoFighter::DescribeClinchContact() const
{
    return FString::Printf(
        TEXT("clearance_cm=%.3f limb_radius_cm=%.3f hand_x_cm=%.3f hand_y_cm=%.3f hand_z_cm=%.3f axis_x_cm=%.3f axis_y_cm=%.3f axis_z_cm=%.3f capsule_radius_cm=%.3f separation_cm=%.3f rival_x_cm=%.3f rival_y_cm=%.3f rival_z_cm=%.3f"),
        ClinchBestClearance, GripReachCm, ClinchClosestHand.X, ClinchClosestHand.Y, ClinchClosestHand.Z,
        ClinchClosestBody.X, ClinchClosestBody.Y, ClinchClosestBody.Z, Opponent->GetCapsuleComponent()->GetScaledCapsuleRadius(),
        FVector::Dist2D(GetActorLocation(), Opponent->GetActorLocation()), Opponent->GetActorLocation().X,
        Opponent->GetActorLocation().Y, Opponent->GetActorLocation().Z);
}

FString ARiverlightDojoFighter::DescribeClinchFlight() const
{
    const FVector Velocity = GetVelocity();
    return FString::Printf(
        TEXT("flight_ms=%.3f rise_cm=%.3f peak_rise_cm=%.3f travel_cm=%.3f floor_z_cm=%.3f vx_cm_s=%.3f vy_cm_s=%.3f vz_cm_s=%.3f"),
        (GetWorld()->GetTimeSeconds() - ClinchReleasedAt) * 1000.0, GetActorLocation().Z - ClinchOrigin.Z,
        ClinchPeakZ - ClinchOrigin.Z, FVector::Dist2D(GetActorLocation(), ClinchOrigin),
        ClinchFloorZ, Velocity.X, Velocity.Y, Velocity.Z);
}

void ARiverlightDojoFighter::LogClinch(const TCHAR* Event, const FString& Details) const
{
    const FVector Position = GetActorLocation();
    const FString Network = bNetworkSparring
        ? FString::Printf(TEXT(" network=1 seat=%d initiator=%d initiator_seat=%d"), bRival, bClinchInitiator,
            bClinchInitiator ? bRival : !bRival) : FString();
    UE_LOG(LogRiverlightClinch, Display,
        TEXT("[RiverlightClinch] event=%s fighter=%s action=%u elapsed_ms=%.3f x_cm=%.3f y_cm=%.3f z_cm=%.3f grounded=%d %s%s"),
        Event, bRival ? TEXT("rival") : TEXT("student"), ClinchAction,
        (GetWorld()->GetTimeSeconds() - ClinchStartedAt) * 1000.0,
        Position.X, Position.Y, Position.Z, IsClinchGrounded() || Phase == EPhase::ClinchLand, *Details, *Network);
}
