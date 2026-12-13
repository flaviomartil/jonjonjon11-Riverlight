#include "RiverlightClinchLesson.h"

#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "RiverlightCounterCourt.h"
#include "RiverlightDojoFighter.h"
#include "RiverlightEquipmentDrill.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightClinchLesson, Log, All);

namespace
{
    const FVector StudentStart(-118.0, 0.0, 100.0);
    const FVector RivalStart(118.0, 0.0, 100.0);
    const FVector GripMark(0.0, 0.0, 0.0);

    bool OnMat(const ARiverlightDojoFighter& Fighter)
    {
        const auto& Movement = *Fighter.GetCharacterMovement();
        const FVector Position = Fighter.GetActorLocation();
        return Movement.IsMovingOnGround() && Movement.CurrentFloor.IsWalkableFloor()
            && FMath::Abs(Position.X) <= 560.0 && FMath::Abs(Position.Y) <= 380.0
            && FMath::Abs(Movement.CurrentFloor.HitResult.ImpactPoint.Z) < 4.0;
    }
}

ARiverlightClinchLesson::ARiverlightClinchLesson()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
}

void ARiverlightClinchLesson::Bind(ARiverlightDojoFighter& Trainee, ARiverlightDojoFighter& Partner,
    ARiverlightEquipmentDrill* Journal, ARiverlightCounterCourt* Court)
{
    if (Student == &Trainee && Rival == &Partner && RecordKeeper == Journal && Markers == Court)
    {
        return;
    }

    ResetLesson();
    if (IsValid(Student)) { RemoveTickPrerequisiteActor(Student); }
    if (IsValid(Rival)) { RemoveTickPrerequisiteActor(Rival); }
    Student = &Trainee;
    Rival = &Partner;
    RecordKeeper = Journal;
    Markers = Court;
    AddTickPrerequisiteActor(Student);
    AddTickPrerequisiteActor(Rival);
}

FString ARiverlightClinchLesson::RequestTrial(ARiverlightDojoFighter& Trainee)
{
    if (!HasAuthority() || GetNetMode() != NM_Standalone || !IsValid(Rival) || Student != &Trainee || !OnMat(Trainee))
    {
        return TEXT("Stand on the Academy mat to start clinch practice.");
    }
    if (RecordKeeper && RecordKeeper->IsEquipmentEquipped())
    {
        return TEXT("Press 0 to put away your equipment first.");
    }
    if (Stage == EStage::Practice)
    {
        return TEXT("Clinch practice is active. R returns to free practice.");
    }
    if (!Trainee.IsCounterReady() || !Rival->IsCounterReady() || Trainee.IsCrouched())
    {
        return TEXT("Wait for both fighters to return to stance.");
    }

    ResetLesson();
    BeginTrial();
    return FString();
}

void ARiverlightClinchLesson::BeginTrial()
{
    ++Attempt;
    TrialStartedAt = GetWorld()->GetTimeSeconds();
    Student->ResetDrill(StudentStart, FRotator::ZeroRotator);
    Rival->ResetDrill(RivalStart, FRotator(0, 180, 0));
    Student->SetClinchPractice(true);
    Rival->SetClinchPractice(true);
    if (auto* Controller = Student->GetController())
    {
        Controller->SetControlRotation(FRotator::ZeroRotator);
    }
    if (Markers)
    {
        Markers->SetStanceAnchors(GripMark, RivalStart);
        Markers->SetTelegraph(FVector::ZeroVector, FVector::ZeroVector, false);
        Markers->SetLessonVisible(true);
    }

    Stage = EStage::Practice;
    SetActorTickEnabled(true);
    const FVector PlayerPosition = Student->GetActorLocation();
    const FVector PartnerPosition = Rival->GetActorLocation();
    Log(TEXT("trial"), FString::Printf(
        TEXT("separation_cm=%.3f student_x_cm=%.3f student_y_cm=%.3f rival_x_cm=%.3f rival_y_cm=%.3f"),
        FVector::Dist2D(PlayerPosition, PartnerPosition), PlayerPosition.X, PlayerPosition.Y, PartnerPosition.X, PartnerPosition.Y));
}

bool ARiverlightClinchLesson::RouteClinch(ARiverlightDojoFighter& Trainee)
{
    if (Student != &Trainee || !IsEngaged() || !IsValid(Rival))
    {
        return false;
    }
    if (Stage == EStage::JournalPending)
    {
        FileLesson();
        return true;
    }
    if (Stage != EStage::Practice)
    {
        return true;
    }

    const bool bThrow = Trainee.HasClinchHold() || Trainee.IsClinchBusy();
    const bool bAccepted = bThrow ? Trainee.TryClinchThrow() : Trainee.TryClinchReach();
    Log(TEXT("lesson_input"), FString::Printf(TEXT("action=%s accepted=%d separation_cm=%.3f"),
        bThrow ? TEXT("throw") : TEXT("reach"), bAccepted,
        FVector::Dist2D(Trainee.GetActorLocation(), Rival->GetActorLocation())));
    return true;
}

void ARiverlightClinchLesson::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);

    if (!IsValid(Student) || !IsValid(Rival))
    {
        ResetLesson();
        return;
    }
    if (!Student->DidClinchThrowRecover())
    {
        return;
    }

    if (!OnMat(*Student) || !OnMat(*Rival) || !Student->IsCounterReady() || !Rival->IsCounterReady())
    {
        Stage = EStage::Retry;
        Log(TEXT("lesson_retry"), TEXT("reason=both_fighters_must_recover_on_mat"));
        SetActorTickEnabled(false);
        return;
    }

    Stage = EStage::JournalPending;
    FileLesson();
    SetActorTickEnabled(false);
}

void ARiverlightClinchLesson::FileLesson()
{
    const bool bSaved = RecordKeeper && RecordKeeper->RecordClinchLesson();
    if (bSaved)
    {
        Stage = EStage::Complete;
        Log(TEXT("lesson_complete"), FString::Printf(TEXT("student_ready=1 rival_ready=1 saved=1 slot=%s"),
            *URiverlightAcademyRecord::GetSlotName()));
    }
    else
    {
        Log(TEXT("lesson_save_failed"), FString::Printf(TEXT("slot=%s"), *URiverlightAcademyRecord::GetSlotName()));
    }
}

void ARiverlightClinchLesson::ResetLesson()
{
    if (IsEngaged())
    {
        if (IsValid(Student)) { Student->SetClinchPractice(false); }
        if (IsValid(Rival)) { Rival->SetClinchPractice(false); }
        if (Markers) { Markers->SetLessonVisible(false); }
        Log(TEXT("reset"), FString::Printf(TEXT("state=%d"), static_cast<int32>(Stage)));
    }
    Stage = EStage::Idle;
    SetActorTickEnabled(false);
}

bool ARiverlightClinchLesson::IsEngaged() const
{
    return Stage != EStage::Idle;
}

FString ARiverlightClinchLesson::GetPrompt() const
{
    switch (Stage)
    {
    case EStage::Practice:
        return Student ? Student->GetClinchPrompt() : FString();
    case EStage::Retry:
        return TEXT("Both must recover on the mat. N to retry.");
    case EStage::JournalPending:
        return TEXT("Throw complete. U retries the journal.");
    case EStage::Complete:
        return TEXT("Clinch lesson recorded. R ends practice.");
    default:
        return FString();
    }
}

void ARiverlightClinchLesson::Log(const TCHAR* Event, const FString& Details) const
{
    UE_LOG(LogRiverlightClinchLesson, Display, TEXT("[RiverlightClinch] event=%s attempt=%d elapsed_ms=%.3f %s"),
        Event, Attempt, (GetWorld()->GetTimeSeconds() - TrialStartedAt) * 1000.0, *Details);
}
