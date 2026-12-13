#include "RiverlightLiveCourtyard.h"

#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "RiverlightDojoFighter.h"
#include "RiverlightDojoFlight.h"
#include "RiverlightEquipmentDrill.h"
#include "RiverlightPracticeGate.h"

namespace
{
constexpr double GuidedSessionSeconds = 90.0;
constexpr double GuidedArcDegrees = 25.0;
constexpr double AirMatRadiusCm = 420.0;
constexpr double LandingSeconds = 12.0;
constexpr double GroundFollowSeconds = 20.0;
constexpr double GuidedFloorToleranceCm = 12.0;

bool IsCourtFloorHit(const FHitResult& Hit, double FloorZ)
{
    return Hit.IsValidBlockingHit() && !Cast<ARiverlightPracticeGate>(Hit.GetActor())
        && FMath::Abs(Hit.ImpactPoint.Z - FloorZ) <= GuidedFloorToleranceCm;
}
}

void ARiverlightLiveCourtyard::SetGuidedSparJournal(ARiverlightEquipmentDrill& Journal)
{
    GuidedJournal = &Journal;
    UE_LOG(LogTemp, Display, TEXT("[RiverlightGuidedSpar] event=journal_restored forms=%d guided_spar=%d"),
        Journal.HasFormsLesson(), Journal.HasGuidedSparLesson());
}

bool ARiverlightLiveCourtyard::IsGuidedSparActive() const
{
    return GuidedStep >= EGuidedSpar::CircleLeft && GuidedStep <= EGuidedSpar::AirRetry;
}

bool ARiverlightLiveCourtyard::IsGuidedAirActive() const
{
    return GuidedStep >= EGuidedSpar::AirRise && GuidedStep <= EGuidedSpar::AirRetry;
}

bool ARiverlightLiveCourtyard::IsNearGuidedSparFloor(const ARiverlightDojoFighter& Fighter) const
{
    if (Bouts.IsEmpty())
    {
        return false;
    }
    const FVector FromMat = Fighter.GetActorLocation() - Bouts[0].Starts[0];
    return FromMat.SizeSquared2D() <= FMath::Square(330.0) && FMath::Abs(FromMat.Z) <= 100.0;
}

void ARiverlightLiveCourtyard::SetGuidedSparStep(EGuidedSpar Step, const TCHAR* Cause)
{
    GuidedStep = Step;
    const TCHAR* const Names[] = {TEXT("idle"), TEXT("circle_left"), TEXT("circle_right"), TEXT("jab"),
        TEXT("left_punch"), TEXT("round_kick"), TEXT("clinch"), TEXT("air_rise"), TEXT("air_pursuit"),
        TEXT("air_hook"), TEXT("air_spike"), TEXT("air_land"), TEXT("air_ground"), TEXT("air_retry"),
        TEXT("save_pending"), TEXT("complete"), TEXT("air_complete")};
    UE_LOG(LogTemp, Display, TEXT("[RiverlightGuidedSpar] event=step step=%s cause=%s rival=%s arc_deg=%.1f"),
        Names[static_cast<uint8>(Step)], Cause, *GetNameSafe(GuidedRival.Get()), GuidedTurnDegrees);
    if (IsGuidedAirActive())
    {
        const auto* Student = Player.Get();
        const auto* Rival = GuidedRival.Get();
        UE_LOG(LogTemp, Display, TEXT("[RiverlightGuidedAir] event=%s cause=%s pawn_id=%u rival_id=%u attack_id=%u sim_s=%.4f"),
            Names[static_cast<uint8>(Step)], Cause, Student ? Student->GetUniqueID() : 0,
            Rival ? Rival->GetUniqueID() : 0, Student ? Student->GetGroundSparAttackId() : 0,
            GetWorld()->GetTimeSeconds());
    }
}

bool ARiverlightLiveCourtyard::ToggleGuidedSpar(ARiverlightDojoFighter& Fighter)
{
    if (GetNetMode() != NM_Standalone || !GuidedJournal.IsValid() || Player.Get() != &Fighter)
    {
        return false;
    }
    if (bRelayGroupRound)
    {
        RelayGroupResult = TEXT("Round ended");
        UpdateRelayGroup(Fighter, GetWorld()->GetTimeSeconds());
        if (bRelayGroupRound)
        {
            return true;
        }
    }
    if (IsGuidedSparActive())
    {
        StopGuidedSpar(TEXT("student_exit"));
        return true;
    }
    if (!IsNearGuidedSparFloor(Fighter))
    {
        return false;
    }
    if (GuidedStep == EGuidedSpar::SavePending)
    {
        SaveGuidedSpar();
        return true;
    }

    const auto* CurrentRival = PlayerTarget.Get();
    if (bChallengeLive && CurrentRival && (CurrentRival->IsCounterStrikeActive() || CurrentRival->IsClinchBusy()))
    {
        return true;
    }

    auto* Rival = Bouts[0].Fighters[0].Get();
    if (!Rival || !Fighter.AllowsMovement() || !Rival->AllowsMovement()
        || Fighter.GetHealth() <= 0 || Rival->GetHealth() <= 0
        || !Fighter.GetCharacterMovement()->IsMovingOnGround()
        || !Rival->GetCharacterMovement()->IsMovingOnGround()
        || FVector::DistSquared2D(Fighter.GetActorLocation(), Rival->GetActorLocation()) > FMath::Square(320.0))
    {
        return true;
    }

    const FHitResult& EntryFloor = Fighter.GetCharacterMovement()->CurrentFloor.HitResult;
    GuidedFloorZ = EntryFloor.ImpactPoint.Z;
    if (!IsOnGuidedFloor(Fighter) || !IsOnGuidedFloor(*Rival))
    {
        bGuidedFloorRetry = true;
        return true;
    }

    bGuidedFloorRetry = false;
    UE_LOG(LogTemp, Display, TEXT("[RiverlightGuidedAir] event=floor_reference floor_z_cm=%.3f pawn_id=%u rival_id=%u"),
        GuidedFloorZ, Fighter.GetUniqueID(), Rival->GetUniqueID());
    ResetRelayWeight();
    BufferedStrike.Reset();
    ReleasePlayerTarget();
    GuidedRival = Rival;
    PlayerTarget = Rival;
    Rival->SetOpponent(&Fighter, true);
    Rival->SetGuard(false);
    Fighter.SetOpponent(Rival, false);
    Fighter.SetPracticeGate(nullptr);
    PreviousGuidedPosition = Fighter.GetActorLocation();
    GuidedTurnDegrees = 0;
    GuidedDeadline = GetWorld()->GetTimeSeconds() + GuidedSessionSeconds;
    GuidedLinkDeadline = 0;
    bGuidedComboLink = false;
    SetGuidedSparStep(EGuidedSpar::CircleLeft, TEXT("student_enrolled"));
    if (bCollegeMorning)
    {
        UE_LOG(LogTemp, Display, TEXT("[RiverlightMorning] event=guided_forms_enrolled pawn=%s position=%s door=%d walkway=%d arrived=%d jacket=%u shoes=%u"),
            *Fighter.GetName(), *Fighter.GetActorLocation().ToCompactString(),
            bMorningDoorCrossed, bMorningWalkway, bMorningArrived, JacketStyle, ShoeStyle);
    }
    return true;
}

void ARiverlightLiveCourtyard::StopGuidedSpar(const TCHAR* Cause)
{
    if (!IsGuidedSparActive())
    {
        return;
    }
    if (IsGuidedAirActive() && Player.IsValid())
    {
        Player->BufferedKineticAirStrike.Reset();
    }
    SetGuidedSparStep(bGuidedFormsSavePending ? EGuidedSpar::SavePending : EGuidedSpar::Idle, Cause);
    GuidedRival.Reset();
    bGuidedFloorRetry = false;
    BufferedStrike.Reset();
    ConfirmedStrike.Reset();
    bGuidedComboLink = false;
    PlayerEngagedUntil = GetWorld()->GetTimeSeconds();
    if (Player.IsValid() && !Player->IsClinchBusy() && PlayerTarget.IsValid() && !PlayerTarget->IsClinchBusy()
        && (!Player->GetDojoFlight() || !Player->GetDojoFlight()->IsInFlight()))
    {
        ReleasePlayerTarget();
    }
}

void ARiverlightLiveCourtyard::UpdateGuidedSpar(double Now)
{
    if (!IsGuidedSparActive())
    {
        return;
    }
    auto* Student = Player.Get();
    auto* Rival = GuidedRival.Get();
    if (!Student || !Rival || PlayerTarget.Get() != Rival || Student->GetHealth() <= 0 || Rival->GetHealth() <= 0)
    {
        StopGuidedSpar(TEXT("partner_unavailable"));
        return;
    }
    const FVector Position = Student->GetActorLocation();
    const FVector Radial = Position - Rival->GetActorLocation();
    const bool bAir = IsGuidedAirActive();
    const FVector FromMat = Position - Bouts[0].Starts[0];
    const bool bNearMat = bAir
        ? FromMat.SizeSquared2D() <= FMath::Square(AirMatRadiusCm)
            && (Student->GetDojoFlight()->IsInFlight() || FMath::Abs(FromMat.Z) <= 350.0)
        : IsNearGuidedSparFloor(*Student);
    if (Now >= GuidedDeadline || !bNearMat || Radial.SizeSquared2D() > FMath::Square(bAir ? AirMatRadiusCm : 350.0))
    {
        StopGuidedSpar(Now >= GuidedDeadline ? TEXT("lesson_timeout") : TEXT("left_floor"));
        return;
    }
    PlayerEngagedUntil = Now + 1.0;
    if (bAir)
    {
        UpdateGuidedAir(Now, *Student, *Rival);
    }

    if (GuidedStep == EGuidedSpar::LeftPunch || GuidedStep == EGuidedSpar::RoundKick)
    {
        if (Now > GuidedLinkDeadline)
        {
            BufferedStrike.Reset();
            ConfirmedStrike.Reset();
            SetGuidedSparStep(EGuidedSpar::Jab, TEXT("combo_window_expired"));
        }
    }

    // Ironreed holds the inside of the circle, faces the student and walks back into practice range.
    // His normal hit reaction and clinch phases own movement until they recover.
    const bool bFootwork = GuidedStep == EGuidedSpar::CircleLeft || GuidedStep == EGuidedSpar::CircleRight;
    if (Rival->AllowsMovement() && Rival->GetCharacterMovement()->IsMovingOnGround())
    {
        const FVector Toward = Radial.GetSafeNormal2D();
        if (!Toward.IsNearlyZero())
        {
            Rival->SetActorRotation(Toward.Rotation());
            if (!bFootwork && (GuidedStep == EGuidedSpar::Jab || GuidedStep == EGuidedSpar::Clinch)
                && !Student->IsClinchBusy() && Radial.SizeSquared2D() > FMath::Square(200.0))
            {
                Rival->AddMovementInput(Toward, 0.35f, true);
            }
        }
    }

    if (bFootwork)
    {
        const auto* Controller = Cast<APlayerController>(Student->GetController());
        const double Side = GuidedStep == EGuidedSpar::CircleLeft ? -1.0 : 1.0;
        const FVector Before = (PreviousGuidedPosition - Rival->GetActorLocation()).GetSafeNormal2D();
        const FVector After = Radial.GetSafeNormal2D();
        const double SignedArc = FMath::RadiansToDegrees(FMath::Atan2(FVector::CrossProduct(Before, After).Z,
            FVector::DotProduct(Before, After)));
        if (Controller && Controller->GetInputAxisValue(TEXT("Right")) * Side > 0.25
            && Student->HasCourtyardFocus() && Student->AllowsMovement()
            && Student->GetCharacterMovement()->IsMovingOnGround()
            && FVector::DotProduct(Student->GetActorForwardVector(), -After) > 0.80
            && Radial.SizeSquared2D() >= FMath::Square(75.0) && Radial.SizeSquared2D() <= FMath::Square(310.0))
        {
            GuidedTurnDegrees += FMath::Clamp(-Side * SignedArc, 0.0, 8.0);
            if (GuidedTurnDegrees >= GuidedArcDegrees)
            {
                SetGuidedSparStep(Side < 0 ? EGuidedSpar::CircleRight : EGuidedSpar::Jab,
                    Side < 0 ? TEXT("left_arc_confirmed") : TEXT("right_arc_confirmed"));
                GuidedTurnDegrees = 0;
                ConfirmedStrike.Reset();
            }
        }
    }
    PreviousGuidedPosition = Position;
}

bool ARiverlightLiveCourtyard::IsGuidedSpikeStep(const ARiverlightDojoFighter& Student) const
{
    return GuidedStep == EGuidedSpar::AirSpike && Player.Get() == &Student
        && GuidedRival.IsValid() && Student.CourtyardLaunchReceiver == GuidedRival;
}

void ARiverlightLiveCourtyard::ObserveGuidedManualLanding(const ARiverlightDojoFighter& Student)
{
    if (GuidedStep == EGuidedSpar::AirLand && Player.Get() == &Student
        && GuidedRival.IsValid() && Student.CourtyardLaunchReceiver == GuidedRival)
    {
        bGuidedManualLanding = true;
        UE_LOG(LogTemp, Display, TEXT("[RiverlightGuidedAir] event=manual_landing_accepted pawn_id=%u rival_id=%u attack_id=%u"),
            Student.GetUniqueID(), GuidedRival->GetUniqueID(), GuidedAirAttackId);
    }
}

bool ARiverlightLiveCourtyard::IsOnGuidedFloor(const ARiverlightDojoFighter& Fighter) const
{
    const auto* Movement = Fighter.GetCharacterMovement();
    return Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor()
        && IsCourtFloorHit(Movement->CurrentFloor.HitResult, GuidedFloorZ);
}

void ARiverlightLiveCourtyard::RetryGuidedFloor(const ARiverlightDojoFighter& Student,
    const ARiverlightDojoFighter& Rival)
{
    bGuidedFloorRetry = true;
    UE_LOG(LogTemp, Display, TEXT("[RiverlightGuidedAir] event=floor_rejected reference_z_cm=%.3f player_floor_z_cm=%.3f rival_floor_z_cm=%.3f player_valid=%d rival_valid=%d"),
        GuidedFloorZ, Student.GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z,
        Rival.GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z, IsOnGuidedFloor(Student), IsOnGuidedFloor(Rival));
    SetGuidedSparStep(EGuidedSpar::AirRetry, TEXT("return_to_court_floor"));
}

void ARiverlightLiveCourtyard::ObserveGuidedAirTouchdown(const ARiverlightDojoFighter& Fighter, const FHitResult& Hit)
{
    if (GuidedStep == EGuidedSpar::AirLand && Player.IsValid() && GuidedRival.IsValid()
        && (&Fighter == Player.Get() || &Fighter == GuidedRival.Get())
        && (!IsCourtFloorHit(Hit, GuidedFloorZ) || !Fighter.GetCharacterMovement()->IsWalkable(Hit)))
    {
        UE_LOG(LogTemp, Display, TEXT("[RiverlightGuidedAir] event=touchdown_rejected fighter_id=%u floor_z_cm=%.3f component=%s"),
            Fighter.GetUniqueID(), Hit.ImpactPoint.Z, *GetNameSafe(Hit.GetComponent()));
        RetryGuidedFloor(*Player.Get(), *GuidedRival.Get());
    }
}

bool ARiverlightLiveCourtyard::AcceptsGuidedGroundFollow(const ARiverlightDojoFighter& Student,
    const ARiverlightDojoFighter& Rival)
{
    if (!IsGuidedAirActive() || &Student != Player.Get())
    {
        return true;
    }
    if (GuidedStep != EGuidedSpar::AirGround || &Rival != GuidedRival.Get()
        || GetWorld()->GetTimeSeconds() > GuidedAirDeadline)
    {
        return false;
    }
    if (!IsOnGuidedFloor(Student) || !IsOnGuidedFloor(Rival))
    {
        RetryGuidedFloor(Student, Rival);
        return false;
    }
    return true;
}

void ARiverlightLiveCourtyard::UpdateGuidedAir(double Now, const ARiverlightDojoFighter& Student,
    ARiverlightDojoFighter& Rival)
{
    const auto& Flight = *Student.GetDojoFlight();
    const bool bBothOnCourtFloor = IsOnGuidedFloor(Student) && IsOnGuidedFloor(Rival);
    const bool bBothReadyOnFloor = Student.AllowsMovement() && Rival.AllowsMovement() && bBothOnCourtFloor
        && !Student.IsCrouched() && !Rival.IsCrouched();
    switch (GuidedStep)
    {
    case EGuidedSpar::AirPursuit:
        if (Flight.IsInFlight() && Student.bKineticPursuitSpent && Student.CourtyardLaunchReceiver.Get() == &Rival)
        {
            SetGuidedSparStep(EGuidedSpar::AirHook, TEXT("confirmed_pursuit"));
        }
        else if (Now > GuidedAirDeadline || Rival.bRisingLanded || Student.CourtyardLaunchReceiver.Get() != &Rival)
        {
            SetGuidedSparStep(EGuidedSpar::AirRetry, TEXT("missed_pursuit"));
        }
        break;
    case EGuidedSpar::AirHook:
    case EGuidedSpar::AirSpike:
        if (!Flight.IsInFlight() || Flight.IsLanding() || !Rival.HasKineticAirWindow()
            || Student.CourtyardLaunchReceiver.Get() != &Rival)
        {
            SetGuidedSparStep(EGuidedSpar::AirRetry, TEXT("air_link_lost"));
        }
        break;
    case EGuidedSpar::AirLand:
        if ((Student.bPursuitTouchdown && !IsOnGuidedFloor(Student))
            || (Rival.bRisingLanded && !IsOnGuidedFloor(Rival)))
        {
            RetryGuidedFloor(Student, Rival);
        }
        else if (Student.bPursuitTouchdown && !bGuidedManualLanding)
        {
            bGuidedAssistedLandingRetry = true;
            SetGuidedSparStep(EGuidedSpar::AirRetry, TEXT("assisted_landing_requires_manual_g"));
        }
        else if (bBothReadyOnFloor && Student.bPursuitTouchdown && Rival.bRisingLanded)
        {
            BufferedStrike.Reset();
            ConfirmedStrike.Reset();
            GuidedAirAttackId = Student.GetGroundSparAttackId();
            GuidedAirDeadline = Now + GroundFollowSeconds;
            UE_LOG(LogTemp, Display, TEXT("[RiverlightGuidedAir] event=common_floor_ready reference_z_cm=%.3f player_floor_z_cm=%.3f rival_floor_z_cm=%.3f"),
                GuidedFloorZ, Student.GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z,
                Rival.GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z);
            SetGuidedSparStep(EGuidedSpar::AirGround, TEXT("both_grounded_and_ready"));
        }
        else if (Now > GuidedAirDeadline)
        {
            SetGuidedSparStep(EGuidedSpar::AirRetry, TEXT("landing_window_expired"));
        }
        break;
    case EGuidedSpar::AirGround:
        if (Now > GuidedAirDeadline || Flight.IsInFlight())
        {
            SetGuidedSparStep(EGuidedSpar::AirRetry, TEXT("ground_followup_expired"));
        }
        else if (!bBothOnCourtFloor)
        {
            RetryGuidedFloor(Student, Rival);
        }
        break;
    case EGuidedSpar::AirRetry:
        if (bBothReadyOnFloor)
        {
            BufferedStrike.Reset();
            ConfirmedStrike.Reset();
            GuidedAirAttackId = Student.GetGroundSparAttackId();
            const int32 Before = Rival.GetHealth();
            if (Before < GuidedAirPracticeHealth)
            {
                Rival.SetGroundSparPracticeHealth(GuidedAirPracticeHealth);
                UE_LOG(LogTemp, Display, TEXT("[RiverlightGuidedAir] event=retry_health rival_id=%u before=%d after=%d checkpoint=%d"),
                    Rival.GetUniqueID(), Before, Rival.GetHealth(), GuidedAirPracticeHealth);
            }
            bGuidedFloorRetry = false;
            SetGuidedSparStep(EGuidedSpar::AirRise, TEXT("ready_to_retry"));
        }
        else if (bGuidedFloorRetry && Rival.AllowsMovement() && Rival.IsClinchGrounded()
            && !IsOnGuidedFloor(Rival))
        {
            const FVector TowardCourt = (Bouts[0].Starts[0] - Rival.GetActorLocation()).GetSafeNormal2D();
            Rival.AddMovementInput(TowardCourt, 0.45f, true);
        }
        break;
    default:
        break;
    }
}

void ARiverlightLiveCourtyard::ObserveGuidedAirContact(ARiverlightDojoFighter& Attacker,
    ARiverlightDojoFighter& Receiver, ERiverlightDojoStrike Strike, bool bBlocked, bool bLift,
    bool bAirFollow, bool bGroundFollow)
{
    if (!IsGuidedAirActive())
    {
        return;
    }
    if (&Receiver == Player.Get() && !bBlocked)
    {
        SetGuidedSparStep(EGuidedSpar::AirRetry, TEXT("student_interrupted"));
        return;
    }
    if (&Attacker != Player.Get() || Attacker.GetGroundSparAttackId() <= GuidedAirAttackId)
    {
        return;
    }
    if (&Receiver != GuidedRival.Get() || &Receiver != PlayerTarget.Get()
        || Attacker.GroundSparStrikeTarget.Get() != &Receiver)
    {
        SetGuidedSparStep(EGuidedSpar::AirRetry, TEXT("wrong_receiver"));
        return;
    }
    if (Receiver.GetHealth() <= 0)
    {
        return; // The ordinary partner-unavailable check ends the lesson on KO.
    }

    const double Now = GetWorld()->GetTimeSeconds();
    if (GuidedStep == EGuidedSpar::AirRise && Strike == ERiverlightDojoStrike::RisingHand && bLift
        && Attacker.CourtyardLaunchReceiver.Get() == &Receiver)
    {
        GuidedAirAttackId = Attacker.GetGroundSparAttackId();
        GuidedAirDeadline = Now + 2.45; // Upper bound. The launch token and actual rival landing can end it earlier.
        bGuidedAssistedLandingRetry = false;
        if (!IsOnGuidedFloor(Attacker) || !IsOnGuidedFloor(Receiver))
        {
            RetryGuidedFloor(Attacker, Receiver);
            return;
        }
        for (const FBout& Bout : Bouts)
        {
            if (auto* Screen = Bout.Screen.Get(); Screen
                && Screen->BlocksGuidedAirLane(Receiver.GetActorLocation(), Attacker.GetActorLocation(), GuidedFloorZ))
            {
                Screen->StowForGuidedAir();
                GuidedStowedScreens.AddUnique(Bout.Screen);
            }
        }
        SetGuidedSparStep(EGuidedSpar::AirPursuit, TEXT("rising_launch"));
    }
    else if (GuidedStep == EGuidedSpar::AirHook && Strike == ERiverlightDojoStrike::AirHand && bAirFollow
        && Attacker.bKineticPursuitSpent && Receiver.KineticAirLinks == 1)
    {
        GuidedAirAttackId = Attacker.GetGroundSparAttackId();
        SetGuidedSparStep(EGuidedSpar::AirSpike, TEXT("authored_hook_hit"));
    }
    else if (GuidedStep == EGuidedSpar::AirSpike && Strike == ERiverlightDojoStrike::AirFinisher && bAirFollow
        && Receiver.bKineticFinisherLanded)
    {
        GuidedAirAttackId = Attacker.GetGroundSparAttackId();
        GuidedAirDeadline = Now + LandingSeconds;
        bGuidedManualLanding = false;
        SetGuidedSparStep(EGuidedSpar::AirLand, TEXT("spike_hit"));
    }
    else if (GuidedStep == EGuidedSpar::AirGround && bGroundFollow && Now <= GuidedAirDeadline
        && Attacker.IsClinchGrounded() && Receiver.IsClinchGrounded())
    {
        UE_LOG(LogTemp, Display, TEXT("[RiverlightGuidedAir] event=complete cause=fresh_ground_jab pawn_id=%u rival_id=%u attack_id=%u sim_s=%.4f"),
            Attacker.GetUniqueID(), Receiver.GetUniqueID(), Attacker.GetGroundSparAttackId(), Now);
        StopGuidedSpar(TEXT("air_followup_complete"));
        if (!bGuidedFormsSavePending)
        {
            SetGuidedSparStep(EGuidedSpar::AirComplete, TEXT("air_followup_complete"));
        }
    }
    else if (bBlocked && (GuidedStep == EGuidedSpar::AirHook || GuidedStep == EGuidedSpar::AirSpike))
    {
        SetGuidedSparStep(EGuidedSpar::AirRetry, TEXT("air_strike_blocked"));
    }
}

void ARiverlightLiveCourtyard::ObserveGuidedHit(ERiverlightDojoStrike Strike)
{
    if (GuidedStep >= EGuidedSpar::Jab && GuidedStep <= EGuidedSpar::RoundKick)
    {
        const double Now = GetWorld()->GetTimeSeconds();
        if (GuidedStep == EGuidedSpar::RoundKick && bGuidedComboLink && Strike == ERiverlightDojoStrike::RoundKick
            && Now <= GuidedLinkDeadline)
        {
            SetGuidedSparStep(EGuidedSpar::Clinch, TEXT("round_kick_hit"));
        }
        else if (GuidedStep == EGuidedSpar::LeftPunch && bGuidedComboLink && Strike == ERiverlightDojoStrike::LeftPunch
            && Now <= GuidedLinkDeadline)
        {
            SetGuidedSparStep(EGuidedSpar::RoundKick, TEXT("left_punch_hit"));
            GuidedLinkDeadline = ConfirmedStrikeUntil;
        }
        else if (Strike == ERiverlightDojoStrike::Jab)
        {
            SetGuidedSparStep(EGuidedSpar::LeftPunch, TEXT("jab_hit"));
            GuidedLinkDeadline = ConfirmedStrikeUntil;
        }
        else
        {
            ConfirmedStrike.Reset();
            SetGuidedSparStep(EGuidedSpar::Jab, TEXT("different_move_hit"));
        }
    }
}

void ARiverlightLiveCourtyard::ObserveGuidedThrowRecovery(const ARiverlightDojoFighter& Student,
    const ARiverlightDojoFighter& Receiver)
{
    if (GuidedStep != EGuidedSpar::Clinch || &Student != Player.Get() || &Receiver != GuidedRival.Get()
        || Student.GetSparringOpponent() != &Receiver || !Student.DidClinchThrowRecover())
    {
        return;
    }
    bGuidedFormsSavePending = true;
    if (!Student.HasCourtyardPursuit() || Receiver.GetHealth() <= 0 || Student.GetHealth() <= 0)
    {
        StopGuidedSpar(TEXT("clinch_throw_landed_recovered"));
        SaveGuidedSpar();
        return;
    }

    BufferedStrike.Reset();
    ConfirmedStrike.Reset();
    GuidedAirAttackId = Student.GetGroundSparAttackId();
    GuidedAirPracticeHealth = Receiver.GetHealth();
    bGuidedManualLanding = bGuidedAssistedLandingRetry = false;
    UE_LOG(LogTemp, Display, TEXT("[RiverlightGuidedAir] event=health_checkpoint rival_id=%u hp=%d"),
        Receiver.GetUniqueID(), GuidedAirPracticeHealth);
    GuidedDeadline = GetWorld()->GetTimeSeconds() + GuidedSessionSeconds;
    SetGuidedSparStep(EGuidedSpar::AirRise, TEXT("clinch_throw_landed_recovered"));
    if (!IsOnGuidedFloor(Student) || !IsOnGuidedFloor(Receiver))
    {
        RetryGuidedFloor(Student, Receiver);
    }
    SaveGuidedSpar();
}

void ARiverlightLiveCourtyard::SaveGuidedSpar()
{
    if (auto* Journal = GuidedJournal.Get(); Journal && Journal->RecordGuidedSparLesson())
    {
        bGuidedFormsSavePending = false;
        UE_LOG(LogTemp, Display, TEXT("[RiverlightGuidedSpar] event=journal_confirmed forms=1 guided_spar=1"));
        if (!IsGuidedAirActive())
        {
            SetGuidedSparStep(EGuidedSpar::Complete, TEXT("journal_confirmed"));
        }
    }
}

FString ARiverlightLiveCourtyard::GetGuidedSparPrompt(const ARiverlightDojoFighter& Fighter) const
{
    const auto* Journal = GuidedJournal.Get();
    if (!Journal || (!IsGuidedSparActive() && !IsNearGuidedSparFloor(Fighter)))
    {
        return {};
    }
    if (GuidedStep >= EGuidedSpar::CircleLeft && GuidedStep <= EGuidedSpar::RoundKick
        && !Fighter.HasCourtyardFocus())
    {
        return TEXT("Tab / R3  Face Ironreed    |    T  Leave lesson");
    }
    const auto* Rival = GuidedRival.Get();
    const int32 Gap = Rival ? FMath::RoundToInt(static_cast<float>(
        FVector::Dist2D(Fighter.GetActorLocation(), Rival->GetActorLocation()))) : 0;
    switch (GuidedStep)
    {
    case EGuidedSpar::CircleLeft: return TEXT("1/3  A  Circle left while facing Ironreed    |    T  Leave");
    case EGuidedSpar::CircleRight: return TEXT("1/3  Left arc confirmed. D  Circle right    |    T  Leave");
    case EGuidedSpar::Jab:
        return FString::Printf(TEXT("2/3  Footwork complete. Close to 100 cm, stop, then J  Jab  (%d cm)"), Gap);
    case EGuidedSpar::LeftPunch: return TEXT("2/3  Jab landed. Tap J now  Left punch");
    case EGuidedSpar::RoundKick: return TEXT("2/3  Left punch landed. Tap J now  Round kick");
    case EGuidedSpar::Clinch:
        return Fighter.HasClinchHold() ? TEXT("3/3  Grip secured. Tap U now  Throw")
            : Fighter.IsClinchBusy() ? TEXT("3/3  Let the clinch motion finish")
            : !Fighter.HasCourtyardFocus() ? TEXT("3/3  Combo complete. Tab / R3  Face Ironreed")
            : FString::Printf(TEXT("3/3  Combo complete. Close to 80 cm, stop, then U  Grab  (%d cm)"), Gap);
    case EGuidedSpar::AirRise:
        if (Fighter.Phase == ARiverlightDojoFighter::EPhase::Striking
            && Fighter.ActiveStrike == ERiverlightDojoStrike::RisingHand && !Fighter.bStrikeLanded)
        {
            return TEXT("Watch the hand connect. G on launch    |    T Leave");
        }
        if (!Fighter.AllowsMovement() || (Rival && !Rival->AllowsMovement()))
        {
            return TEXT("Recover on the mat, then retry I / LB    |    T Leave");
        }
        if (!Fighter.HasCourtyardFocus())
        {
            return TEXT("Throw complete. Tab / R3 Face Ironreed for the air lesson    |    T Leave");
        }
        return bGuidedAssistedLandingRetry
            ? TEXT("Safe landing. Retry I / LB and press G after Spike    |    T Leave")
            : FString::Printf(TEXT("Close to 100 cm (%d cm). Stop, I / LB Rise    |    T Leave"), Gap);
    case EGuidedSpar::AirPursuit: return TEXT("Rise confirmed. G Follow now    |    T Leave");
    case EGuidedSpar::AirHook: return TEXT("6 Air hook as you rise    |    G Land to retry    |    T Leave");
    case EGuidedSpar::AirSpike: return TEXT("Hook hit. K / RB Spike now    |    T Leave");
    case EGuidedSpar::AirLand:
        return Fighter.GetDojoFlight()->IsLanding() || !Fighter.GetDojoFlight()->IsInFlight()
            ? (bGuidedManualLanding ? TEXT("Let both fighters land and recover    |    T Leave")
                : TEXT("Landing assist. On retry, press G after Spike    |    T Leave"))
            : TEXT("Spike hit. G Land    |    T Leave");
    case EGuidedSpar::AirGround:
        return !Fighter.HasCourtyardFocus() ? TEXT("Both grounded. Tab / R3 Face Ironreed    |    T Leave")
            : FString::Printf(TEXT("Close to 100 cm (%d cm). Stop, J / X Jab    |    T Leave"), Gap);
    case EGuidedSpar::AirRetry:
        if (bGuidedFloorRetry)
        {
            return TEXT("Return to the court floor. G to land if airborne    |    T Leave");
        }
        if (bGuidedAssistedLandingRetry)
        {
            return TEXT("Recover on the mat. On retry, press G after Spike    |    T Leave");
        }
        return Fighter.GetDojoFlight()->IsInFlight() && !Fighter.GetDojoFlight()->IsLanding()
            ? TEXT("Link missed. G Land, then retry I / LB    |    T Leave")
            : TEXT("Recover on the mat, then retry I / LB    |    T Leave");
    case EGuidedSpar::SavePending: return TEXT("Throw complete. T  Retry saving the Academy journal");
    case EGuidedSpar::Complete: return TEXT("Forms filed. Cross the bridge to Mira    |    T  Replay");
    case EGuidedSpar::AirComplete: return TEXT("Air follow-up complete. Cross the bridge to Mira    |    T Replay");
    default:
        if (bGuidedFloorRetry)
        {
            return TEXT("Meet Ironreed on the court floor, then press T");
        }
        return Journal->HasGuidedSparLesson() ? TEXT("Forms filed. T  Replay with Ironreed or cross the bridge to Mira")
            : TEXT("T  Join Ironreed for footwork, a confirmed combo and a throw");
    }
}
