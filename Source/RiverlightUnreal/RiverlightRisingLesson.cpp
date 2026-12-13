#include "RiverlightRisingLesson.h"

#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "RiverlightCounterCourt.h"
#include "RiverlightDojoFighter.h"
#include "RiverlightEquipmentDrill.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightRisingLesson, Log, All);

namespace
{
    const FVector StudentStart(-61.5, 0.0, 100.0);
    const FVector RivalStart(61.5, 0.0, 100.0);
    constexpr double ReadyTime = 0.52;
    constexpr double StanceDriftCm = 14.0;
    constexpr double HighLimbRadiusCm = 13.0;
    constexpr double HighCueCm = 133.0;
    constexpr double LowCapsuleHalfCm = 60.0;
    constexpr double MaxRecoverySeconds = 2.0;

    bool OnMat(const ARiverlightDojoFighter& Fighter)
    {
        const auto* Movement = Fighter.GetCharacterMovement();
        const FVector Location = Fighter.GetActorLocation();
        return Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor()
            && FMath::Abs(Location.X) <= 560.0 && FMath::Abs(Location.Y) <= 380.0
            && FMath::Abs(Movement->CurrentFloor.HitResult.ImpactPoint.Z) < 4.0;
    }

    bool InStudentStance(const ARiverlightDojoFighter& Fighter)
    {
        return OnMat(Fighter) && FVector::DistSquared2D(Fighter.GetActorLocation(), StudentStart) <= FMath::Square(StanceDriftCm);
    }

    FString BodyState(const ARiverlightDojoFighter& Fighter)
    {
        const auto* Movement = Fighter.GetCharacterMovement();
        const auto* Capsule = Fighter.GetCapsuleComponent();
        const FVector Place = Capsule->GetComponentLocation();
        const double HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
        return FString::Printf(
            TEXT("x_cm=%.3f y_cm=%.3f z_cm=%.3f vz_cm_s=%.3f floor_z_cm=%.3f grounded=%d walkable=%d crouched=%d capsule_half_cm=%.3f capsule_top_cm=%.3f"),
            Place.X, Place.Y, Place.Z, Movement->Velocity.Z, Movement->CurrentFloor.HitResult.ImpactPoint.Z,
            Movement->IsMovingOnGround(), Movement->CurrentFloor.IsWalkableFloor(), Fighter.IsCrouched(), HalfHeight, Place.Z + HalfHeight);
    }
}

ARiverlightRisingLesson::ARiverlightRisingLesson()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
}

void ARiverlightRisingLesson::Bind(ARiverlightDojoFighter& Trainee, ARiverlightDojoFighter& Partner,
    ARiverlightEquipmentDrill* Journal, ARiverlightCounterCourt* Court)
{
    if (Student == &Trainee && Rival == &Partner)
    {
        return;
    }
    ResetLesson();
    if (Student) { RemoveTickPrerequisiteActor(Student); }
    if (Rival) { RemoveTickPrerequisiteActor(Rival); }
    Student = &Trainee;
    Rival = &Partner;
    RecordKeeper = Journal;
    Markers = Court;
    AddTickPrerequisiteActor(Student);
    AddTickPrerequisiteActor(Rival);
}

FString ARiverlightRisingLesson::RequestTrial(ARiverlightDojoFighter& Trainee)
{
    if (!HasAuthority() || GetNetMode() != NM_Standalone || !Rival || Student != &Trainee || !OnMat(Trainee))
    {
        return TEXT("Stand on the Academy mat to start rising practice.");
    }
    if (RecordKeeper && RecordKeeper->IsEquipmentEquipped())
    {
        return TEXT("Press 0 to put away your equipment before rising practice.");
    }
    if (Stage != EStage::Idle && Stage != EStage::Retry && Stage != EStage::Complete)
    {
        return FString();
    }
    if (!Trainee.IsCounterReady() || Trainee.IsCrouched())
    {
        return TEXT("Return to your standing stance before starting the next trial.");
    }
    if (Stage == EStage::Complete)
    {
        bStandingReference = false;
    }
    BeginTrial();
    return FString();
}

void ARiverlightRisingLesson::BeginTrial()
{
    ++Attempt;
    bComparisonTrial = bStandingReference;
    RetryPrompt.Reset();
    LowFrames = 0;
    MaxLowTopCm = 0.0;
    bLowThroughout = true;
    bCrouchHeld = bReleaseAfterSweep = false;
    bAirborne = bLanded = bRivalRecovered = false;
    Student->ResetDrill(StudentStart, FRotator::ZeroRotator);
    Rival->ResetDrill(RivalStart, FRotator(0, 180, 0));
    Student->SetRisingPractice(true);
    Rival->SetRisingPractice(true);
    if (auto* Controller = Student->GetController())
    {
        Controller->SetControlRotation(FRotator::ZeroRotator);
    }
    if (Markers)
    {
        Markers->SetStanceAnchors(StudentStart, RivalStart);
        Markers->SetTelegraph(FVector::ZeroVector, FVector::ZeroVector, false);
        Markers->SetLessonVisible(true);
    }
    Stage = EStage::Settle;
    StageAt = GetWorld()->GetTimeSeconds();
    SetActorTickEnabled(true);
    Log(TEXT("trial"), FString::Printf(TEXT("separation_cm=%.3f student_x_cm=%.3f student_y_cm=%.3f rival_x_cm=%.3f rival_y_cm=%.3f"),
        FVector::Dist2D(Student->GetActorLocation(), Rival->GetActorLocation()), Student->GetActorLocation().X,
        Student->GetActorLocation().Y, Rival->GetActorLocation().X, Rival->GetActorLocation().Y));
}

void ARiverlightRisingLesson::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!IsValid(Student) || !IsValid(Rival))
    {
        ResetLesson();
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    switch (Stage)
    {
    case EStage::Settle:
        if (Now - StageAt >= ReadyTime)
        {
            if (!InStudentStance(*Student) || !Rival->StartRisingHighSweep())
            {
                Retry(TEXT("setup"), TEXT("Settle inside the stance marks, then press L to retry."));
                break;
            }
            Stage = EStage::Threat;
            ThreatAt = Now;
            const FVector Origin = Rival->GetActorLocation();
            const FVector Bearing = Rival->GetActorForwardVector().GetSafeNormal2D();
            if (Markers)
            {
                Markers->SetTelegraph(Origin, Origin + Bearing * 178.0, true, HighCueCm);
            }
            Log(TEXT("threat"), FString::Printf(TEXT("yaw_deg=%.3f rival_x_cm=%.3f rival_y_cm=%.3f armed_ms=%.3f %s"),
                Bearing.Rotation().Yaw, Origin.X, Origin.Y, (Now - StageAt) * 1000.0, *BodyState(*Student)));
        }
        break;
    case EStage::Threat:
        TickThreat(Now);
        break;
    case EStage::Opening:
        if (!InStudentStance(*Student) || !Rival->IsRisingHighWindowOpen())
        {
            Retry(TEXT("opening_expired"), TEXT("Stay in place, release C and press I during recovery. L to retry."));
        }
        break;
    case EStage::Strike:
        if (!Student->IsCounterStrikeActive())
        {
            Retry(TEXT("rising_missed"), TEXT("Keep facing the partner for the rising contact. L to retry."));
        }
        break;
    case EStage::Recover:
        TickRecovery(Now);
        break;
    default:
        break;
    }
}

void ARiverlightRisingLesson::TickThreat(double Now)
{
    if (!InStudentStance(*Student))
    {
        Retry(TEXT("left_stance"), TEXT("Keep both feet in the stance marks. Press L to retry."));
        return;
    }
    const auto* Capsule = Student->GetCapsuleComponent();
    const double HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
    if (Rival->IsRisingHighContactWindowActive())
    {
        const double Top = Capsule->GetComponentLocation().Z + HalfHeight;
        MaxLowTopCm = FMath::Max(MaxLowTopCm, Top);
        bLowThroughout &= bCrouchHeld && Student->IsCrouched() && HalfHeight <= LowCapsuleHalfCm;
        ++LowFrames;
    }
    if (!Rival->IsRisingHighSweepActive())
    {
        Retry(TEXT("high_window_closed"), TEXT("Wait for the high sweep before trying again. Press L to retry."));
        return;
    }
    if (!Rival->IsRisingHighWindowOpen())
    {
        return;
    }
    const double Clearance = Rival->GetRisingHighClearanceCm();
    if (!bComparisonTrial || !bLowThroughout || LowFrames == 0 || !Student->IsCrouched()
        || !FMath::IsFinite(Clearance) || Clearance <= HighLimbRadiusCm || Clearance > 200.0)
    {
        Retry(TEXT("comparison_unproven"), TEXT("Hold C through the entire high sweep with both feet planted. L to retry."));
        return;
    }
    if (Markers)
    {
        Markers->SetTelegraph(FVector::ZeroVector, FVector::ZeroVector, false);
    }
    Stage = EStage::Opening;
    Log(TEXT("opening"), FString::Printf(
        TEXT("contact=0 hp=%d active_samples=%d active_max_top_cm=%.3f clearance_cm=%.3f elapsed_ms=%.3f %s"),
        Student->GetHealth(), LowFrames, MaxLowTopCm, Clearance, (Now - ThreatAt) * 1000.0, *BodyState(*Student)));
}

bool ARiverlightRisingLesson::RouteCrouch(ARiverlightDojoFighter& Trainee, bool bHeld)
{
    if (Student != &Trainee || !IsEngaged())
    {
        return false;
    }
    const bool bAllowed = bComparisonTrial && (Stage == EStage::Settle || Stage == EStage::Threat || Stage == EStage::Opening);
    const bool bAccepted = bAllowed && Trainee.SetDojoCrouch(bHeld);
    if (bAccepted)
    {
        bCrouchHeld = bHeld;
        bReleaseAfterSweep = !bHeld && Stage == EStage::Opening;
    }
    Log(TEXT("crouch_input"), FString::Printf(TEXT("held=%d accepted=%d elapsed_ms=%.3f %s"),
        bHeld, bAccepted, (GetWorld()->GetTimeSeconds() - StageAt) * 1000.0, *BodyState(Trainee)));
    return true;
}

bool ARiverlightRisingLesson::RouteRisingStrike(ARiverlightDojoFighter& Trainee)
{
    if (Student != &Trainee || !IsEngaged())
    {
        return false;
    }
    const TCHAR* Reason = TEXT("window_closed");
    bool bAccepted = false;
    if (Stage == EStage::Opening && Rival->IsRisingHighWindowOpen())
    {
        Reason = TEXT("release_crouch");
        if (bReleaseAfterSweep && !bCrouchHeld && !Trainee.IsCrouched() && InStudentStance(Trainee))
        {
            bAccepted = Trainee.TryRisingHandStrike();
            Reason = bAccepted ? TEXT("recovery_window") : TEXT("strike_unavailable");
        }
    }
    if (bAccepted)
    {
        Stage = EStage::Strike;
    }
    Log(TEXT("counter_input"), FString::Printf(TEXT("accepted=%d reason=%s separation_cm=%.3f %s"),
        bAccepted, Reason, FVector::Dist2D(Trainee.GetActorLocation(), Rival->GetActorLocation()), *BodyState(Trainee)));
    return true;
}

void ARiverlightRisingLesson::ObserveContact(ARiverlightDojoFighter& Striker, ARiverlightDojoFighter& Target,
    ERiverlightDojoStrike Move, bool bBlocked)
{
    if (Stage == EStage::Threat && &Striker == Rival && &Target == Student && Move == ERiverlightDojoStrike::HighSweep)
    {
        if (!bComparisonTrial && !bBlocked && !Student->IsCrouched() && InStudentStance(*Student))
        {
            bStandingReference = true;
            Log(TEXT("standing_contact"), FString::Printf(TEXT("hp=%d elapsed_ms=%.3f %s"),
                Student->GetHealth(), (GetWorld()->GetTimeSeconds() - ThreatAt) * 1000.0, *BodyState(*Student)));
            Retry(TEXT("standing_reference"), TEXT("That sweep reached your standing stance. Press L to compare it with a crouch."));
        }
        else
        {
            Retry(bBlocked ? TEXT("guarded") : TEXT("caught"), bComparisonTrial
                ? TEXT("Lower under the high sweep with C. L to retry.")
                : TEXT("Stand in the marks without guarding for the comparison. L to retry."));
        }
        return;
    }
    if (Stage != EStage::Strike || &Striker != Student || &Target != Rival || Move != ERiverlightDojoStrike::RisingHand)
    {
        return;
    }
    if (bBlocked)
    {
        Retry(TEXT("rising_blocked"), TEXT("The rising strike was guarded. L to retry."));
        return;
    }
    Stage = EStage::Recover;
    StageAt = GetWorld()->GetTimeSeconds();
    RivalContactLocation = Target.GetActorLocation();
    PeakRivalZ = RivalContactLocation.Z;
    Log(TEXT("counter_contact"), FString::Printf(TEXT("rival_hp=%d elapsed_ms=%.3f %s"),
        Rival->GetHealth(), (StageAt - ThreatAt) * 1000.0, *BodyState(*Rival)));
}

void ARiverlightRisingLesson::TickRecovery(double Now)
{
    const FVector Place = Rival->GetActorLocation();
    PeakRivalZ = FMath::Max(PeakRivalZ, Place.Z);
    if (Rival->IsRisingAirborneReaction())
    {
        if (!bAirborne)
        {
            bAirborne = true;
            AirborneAt = NextAirSampleAt = Now;
            Log(TEXT("airborne"), BodyState(*Rival));
        }
        if (Now >= NextAirSampleAt)
        {
            Log(TEXT("air_sample"), FString::Printf(TEXT("air_ms=%.3f rise_cm=%.3f %s"),
                (Now - AirborneAt) * 1000.0, Place.Z - RivalContactLocation.Z, *BodyState(*Rival)));
            NextAirSampleAt = Now + 0.07;
        }
    }
    else if (bAirborne && !bLanded && OnMat(*Rival))
    {
        bLanded = true;
        Log(TEXT("landing"), FString::Printf(TEXT("air_ms=%.3f apex_rise_cm=%.3f travel_cm=%.3f %s"),
            (Now - AirborneAt) * 1000.0, PeakRivalZ - RivalContactLocation.Z,
            FVector::Dist2D(Place, RivalContactLocation), *BodyState(*Rival)));
    }
    if (bLanded && bRivalRecovered && PeakRivalZ - RivalContactLocation.Z >= 16.0
        && OnMat(*Student) && OnMat(*Rival) && Student->IsCounterReady() && Rival->IsCounterReady())
    {
        Log(TEXT("settled"), FString::Printf(TEXT("student_ready=1 rival_ready=1 student_hp=%d rival_hp=%d recovery_ms=%.3f"),
            Student->GetHealth(), Rival->GetHealth(), (Now - StageAt) * 1000.0));
        Stage = EStage::Complete;
        const bool bSaved = RecordKeeper && RecordKeeper->RecordRisingLesson();
        Log(bSaved ? TEXT("award") : TEXT("save_failed"), FString::Printf(TEXT("slot=%s"), *URiverlightAcademyRecord::GetSlotName()));
        SetActorTickEnabled(false);
        return;
    }
    if (Now - StageAt >= MaxRecoverySeconds)
    {
        Retry(TEXT("landing_unproven"), TEXT("Wait until both fighters land and recover. L to retry."));
    }
}

void ARiverlightRisingLesson::ObserveRecovery(ARiverlightDojoFighter& Fighter)
{
    if (Stage == EStage::Recover && &Fighter == Rival)
    {
        bRivalRecovered = true;
        Log(TEXT("partner_recovered"), FString::Printf(TEXT("recovery_ms=%.3f %s"),
            (GetWorld()->GetTimeSeconds() - StageAt) * 1000.0, *BodyState(Fighter)));
    }
}

void ARiverlightRisingLesson::Retry(const TCHAR* Reason, const TCHAR* Prompt)
{
    Log(TEXT("retry"), FString::Printf(TEXT("reason=%s student_hp=%d"), Reason, Student->GetHealth()));
    if (Markers)
    {
        Markers->SetTelegraph(FVector::ZeroVector, FVector::ZeroVector, false);
    }
    if (bCrouchHeld)
    {
        Student->SetDojoCrouch(false);
        bCrouchHeld = false;
    }
    RetryPrompt = Prompt;
    Stage = EStage::Retry;
    SetActorTickEnabled(false);
}

void ARiverlightRisingLesson::ResetLesson()
{
    if (IsEngaged())
    {
        if (IsValid(Student))
        {
            Student->SetDojoCrouch(false);
            Student->SetRisingPractice(false);
        }
        if (IsValid(Rival)) { Rival->SetRisingPractice(false); }
        if (Markers) { Markers->SetLessonVisible(false); }
    }
    Stage = EStage::Idle;
    bStandingReference = false;
    SetActorTickEnabled(false);
}

bool ARiverlightRisingLesson::IsEngaged() const
{
    return Stage != EStage::Idle;
}

FString ARiverlightRisingLesson::GetPrompt() const
{
    switch (Stage)
    {
    case EStage::Settle:
        return bComparisonTrial ? TEXT("Keep your feet in the marks. Hold C when the high sweep appears.")
            : TEXT("First comparison. Stay upright and watch where the high sweep lands.");
    case EStage::Threat:
        return bComparisonTrial ? TEXT("High sweep. Hold C and stay in the marks.") : TEXT("High sweep. Stay upright for this comparison.");
    case EStage::Opening:
        return bReleaseAfterSweep ? TEXT("Opening. Press I for a rising hand strike.") : TEXT("The sweep passed overhead. Release C, then press I.");
    case EStage::Strike:
    case EStage::Recover:
        return TEXT("Watch the partner land. Wait for both fighters to recover.");
    case EStage::Retry:
        return RetryPrompt;
    case EStage::Complete:
        return RecordKeeper && RecordKeeper->HasRisingLesson()
            ? TEXT("Rising lesson recorded. Press R for free practice.") : TEXT("Practice complete. Journal unavailable. Press L to replay.");
    default:
        return FString();
    }
}

void ARiverlightRisingLesson::Log(const TCHAR* Event, const FString& Details) const
{
    UE_LOG(LogRiverlightRisingLesson, Display, TEXT("Riverlight rising_lesson event=%s attempt=%d comparison=%s %s"),
        Event, Attempt, bComparisonTrial ? TEXT("crouched") : TEXT("standing"), *Details);
}
