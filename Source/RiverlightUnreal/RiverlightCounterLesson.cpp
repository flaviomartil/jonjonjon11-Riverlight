#include "RiverlightCounterLesson.h"

#include "GameFramework/CharacterMovementComponent.h"
#include "RiverlightCounterCourt.h"
#include "RiverlightDojoFighter.h"
#include "RiverlightEquipmentDrill.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightCounterLesson, Log, All);

namespace
{
    const FVector StudentStart(-61.5, 0.0, 100.0);
    const FVector RivalStart(61.5, 0.0, 100.0);
    constexpr double ReadyTime = 0.52;

    bool OnCourt(const ARiverlightDojoFighter& Trainee)
    {
        const auto* Movement = Trainee.GetCharacterMovement();
        const FVector Location = Trainee.GetActorLocation();
        return Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor()
            && FMath::Abs(Location.X) <= 560.0 && FMath::Abs(Location.Y) <= 380.0
            && FMath::Abs(Movement->CurrentFloor.HitResult.ImpactPoint.Z) < 4.0;
    }
}

ARiverlightCounterLesson::ARiverlightCounterLesson()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
}

void ARiverlightCounterLesson::Bind(ARiverlightDojoFighter& Trainee, ARiverlightDojoFighter& Partner,
    ARiverlightEquipmentDrill* Journal, ARiverlightCounterCourt* Court)
{
    if (Student && Rival)
    {
        ResetLesson();
        RemoveTickPrerequisiteActor(Student);
        RemoveTickPrerequisiteActor(Rival);
    }
    Student = &Trainee;
    Rival = &Partner;
    RecordKeeper = Journal;
    Markers = Court;
    AddTickPrerequisiteActor(Student);
    AddTickPrerequisiteActor(Rival);
    if (Markers)
    {
        Markers->SetStanceAnchors(StudentStart, RivalStart);
    }
}

FString ARiverlightCounterLesson::RequestTrial(ARiverlightDojoFighter& Trainee)
{
    if (!HasAuthority() || !Rival || Student != &Trainee || !OnCourt(Trainee))
    {
        return TEXT("Stand on the Academy mat to start counter practice.");
    }
    if (RecordKeeper && RecordKeeper->IsEquipmentEquipped())
    {
        return TEXT("Press 0 to put away your equipment before counter practice.");
    }
    switch (Stage)
    {
    case EStage::Settle:
    case EStage::Threat:
    case EStage::Counter:
    case EStage::Recover:
        return FString();
    case EStage::Complete:
        Passes = 0;
        break;
    default:
        break;
    }
    BeginTrial();
    return FString();
}

void ARiverlightCounterLesson::BeginTrial()
{
    ++Attempt;
    Side = Passes == 0 ? -1 : 1;
    bSlipped = bSlipSettled = bOpeningLogged = bRivalRecovered = false;
    Failure.Reset();
    Student->ResetDrill(StudentStart, FRotator::ZeroRotator);
    Rival->ResetDrill(RivalStart, FRotator(0.0, 180.0, 0.0));
    Student->SetCounterPractice(true);
    Rival->SetCounterPractice(true);
    if (auto* Controller = Student->GetController())
    {
        Controller->SetControlRotation(FRotator::ZeroRotator);
    }
    LaneOrigin = RivalStart;
    LaneEnd = StudentStart - FVector(55.0, 0.0, 0.0);
    if (Markers)
    {
        Markers->SetLessonVisible(true);
        Markers->SetTelegraph(LaneOrigin, LaneEnd, false);
    }
    Stage = EStage::Settle;
    StageTime = GetWorld()->GetTimeSeconds();
    SetActorTickEnabled(true);
    Log(TEXT("trial"), FString::Printf(TEXT("separation_cm=%.2f student_x_cm=%.2f rival_x_cm=%.2f"),
        FVector::Dist2D(StudentStart, RivalStart), StudentStart.X, RivalStart.X));
}

void ARiverlightCounterLesson::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!Student || !Rival)
    {
        ResetLesson();
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (Stage == EStage::Settle && Now - StageTime >= ReadyTime)
    {
        if (!Rival->StartCounterPressureStrike())
        {
            Fail(TEXT("partner_unready"));
            return;
        }
        Stage = EStage::Threat;
        ThreatAt = Now;
        LaneOrigin = Rival->GetActorLocation();
        LaneEnd = LaneOrigin + Rival->GetActorForwardVector().GetSafeNormal2D() * 178.0;
        if (Markers)
        {
            Markers->SetTelegraph(LaneOrigin, LaneEnd, true);
        }
        Log(TEXT("threat"), FString::Printf(TEXT("lane_yaw_deg=%.2f armed_ms=%.1f"), Rival->GetActorRotation().Yaw, (Now - StageTime) * 1000.0));
    }
    if (Stage == EStage::Threat)
    {
        if (bSlipped && !bSlipSettled && !Student->IsCounterSlipActive())
        {
            const double Travel = Student->GetCounterSlipTravelCm();
            bSlipSettled = Travel >= 55.0;
            if (!bSlipSettled)
            {
                Fail(TEXT("step_short"));
                return;
            }
            Log(TEXT("slip_settled"), FString::Printf(TEXT("travel_cm=%.2f x_cm=%.2f y_cm=%.2f elapsed_ms=%.1f"),
                Travel, Student->GetActorLocation().X, Student->GetActorLocation().Y, (Now - ThreatAt) * 1000.0));
        }
        if (!bOpeningLogged && Rival->IsCounterAttackWindowOpen())
        {
            bOpeningLogged = true;
            if (Markers)
            {
                Markers->SetTelegraph(LaneOrigin, LaneEnd, false);
            }
            Log(TEXT("opening"), FString::Printf(TEXT("contact=%d elapsed_ms=%.1f settled=%d"),
                Rival->DidCounterStrikeLand(), (Now - ThreatAt) * 1000.0, bSlipSettled));
        }
        if (!Rival->IsCounterStrikeActive())
        {
            Fail(TEXT("opening_expired"));
        }
    }
    if (Stage == EStage::Counter && !Student->IsCounterStrikeActive())
    {
        Fail(TEXT("counter_missed"));
    }
    if (Stage == EStage::Recover && bRivalRecovered && Student->IsCounterReady() && Rival->IsCounterReady())
    {
        ++Passes;
        Log(TEXT("settled"), FString::Printf(TEXT("student_hp=%d rival_hp=%d recovery_ms=%.1f"),
            Student->GetHealth(), Rival->GetHealth(), (Now - StageTime) * 1000.0));
        Stage = Passes == 2 ? EStage::Complete : EStage::Next;
        if (Stage == EStage::Complete)
        {
            const bool bSaved = RecordKeeper && RecordKeeper->RecordCounterLesson();
            Log(bSaved ? TEXT("award") : TEXT("save_failed"), FString::Printf(TEXT("slot=%s"), *URiverlightAcademyRecord::GetSlotName()));
        }
        SetActorTickEnabled(false);
    }
}

void ARiverlightCounterLesson::Slip(ARiverlightDojoFighter& Trainee, int32 RequestedSide)
{
    if (Student != &Trainee || Stage != EStage::Threat || bSlipped || Rival->IsCounterAttackWindowOpen()
        || RequestedSide != Side || !Trainee.TryCounterSlip(RequestedSide))
    {
        if (IsEngaged())
        {
            Log(TEXT("slip_denied"), FString::Printf(TEXT("input=%d"), RequestedSide));
        }
        return;
    }
    bSlipped = true;
    Log(TEXT("slip_accepted"), FString::Printf(TEXT("input=%d elapsed_ms=%.1f"), Side, (GetWorld()->GetTimeSeconds() - ThreatAt) * 1000.0));
}

bool ARiverlightCounterLesson::RouteStrike(ARiverlightDojoFighter& Trainee, ERiverlightDojoStrike Move)
{
    if (Student != &Trainee || !IsEngaged())
    {
        return false;
    }
    const auto Required = Side < 0 ? ERiverlightDojoStrike::Jab : ERiverlightDojoStrike::RoundKick;
    if (Stage == EStage::Threat && bSlipSettled && Move == Required && Rival->IsCounterAttackWindowOpen() && Trainee.IsCounterReady())
    {
        Trainee.TryStrike(Move);
        if (Trainee.IsCounterStrikeActive())
        {
            Stage = EStage::Counter;
            Log(TEXT("counter_accepted"), FString::Printf(TEXT("elapsed_ms=%.1f separation_cm=%.2f target_recovering=1"),
                (GetWorld()->GetTimeSeconds() - ThreatAt) * 1000.0, FVector::Dist2D(Trainee.GetActorLocation(), Rival->GetActorLocation())));
        }
    }
    else
    {
        Log(TEXT("counter_denied"), FString::Printf(TEXT("input=%s settled=%d target_recovering=%d"),
            Move == ERiverlightDojoStrike::Jab ? TEXT("jab") : TEXT("round_kick"), bSlipSettled, Rival->IsCounterAttackWindowOpen()));
    }
    return true;
}

void ARiverlightCounterLesson::ObserveContact(ARiverlightDojoFighter& Striker, ARiverlightDojoFighter& Target,
    ERiverlightDojoStrike Move, bool bBlocked)
{
    if ((Stage == EStage::Threat || Stage == EStage::Counter) && &Striker == Rival && &Target == Student)
    {
        Fail(bBlocked ? TEXT("guarded") : TEXT("caught"));
        return;
    }
    if (Stage != EStage::Counter || &Striker != Student || &Target != Rival)
    {
        return;
    }
    if (bBlocked || (Side < 0) != (Move == ERiverlightDojoStrike::Jab))
    {
        Fail(TEXT("counter_blocked"));
        return;
    }
    Stage = EStage::Recover;
    StageTime = GetWorld()->GetTimeSeconds();
    Log(TEXT("counter_contact"), FString::Printf(TEXT("rival_hp=%d elapsed_ms=%.1f"), Rival->GetHealth(), (StageTime - ThreatAt) * 1000.0));
}

void ARiverlightCounterLesson::ObserveRecovery(ARiverlightDojoFighter& Fighter)
{
    if (Stage == EStage::Recover && &Fighter == Rival)
    {
        bRivalRecovered = true;
        Log(TEXT("partner_recovered"), FString::Printf(TEXT("recovery_ms=%.1f"), (GetWorld()->GetTimeSeconds() - StageTime) * 1000.0));
    }
}

bool ARiverlightCounterLesson::IsEngaged() const
{
    return Stage != EStage::Idle;
}

void ARiverlightCounterLesson::ResetLesson()
{
    Stage = EStage::Idle;
    Passes = 0;
    if (Student) { Student->SetCounterPractice(false); }
    if (Rival) { Rival->SetCounterPractice(false); }
    if (Markers) { Markers->SetLessonVisible(false); }
    SetActorTickEnabled(false);
}

void ARiverlightCounterLesson::Fail(const TCHAR* Reason)
{
    Log(TEXT("retry"), FString::Printf(TEXT("reason=%s student_hp=%d"), Reason, Student->GetHealth()));
    if (Markers)
    {
        Markers->SetTelegraph(LaneOrigin, LaneEnd, false);
    }
    if (FCString::Strcmp(Reason, TEXT("guarded")) == 0)
    {
        Failure = bAnyaInstructor ? TEXT("Your guard held. Now make me miss. P to retry.")
            : TEXT("Guard held. Slip out of the lane next time. P to retry.");
    }
    else if (bAnyaInstructor && FCString::Strcmp(Reason, TEXT("counter_missed")) == 0)
    {
        Failure = TEXT("Your strike fell short. Step in before it. P to retry.");
    }
    else if (bAnyaInstructor && FCString::Strcmp(Reason, TEXT("opening_expired")) == 0)
    {
        Failure = TEXT("I recovered. Counter sooner after the miss. P to retry.");
    }
    else
    {
        Failure = TEXT("Wait for the lane, then step and counter. P to retry.");
    }
    Stage = EStage::Retry;
    SetActorTickEnabled(false);
}

FString ARiverlightCounterLesson::GetPrompt() const
{
    switch (Stage)
    {
    case EStage::Settle:
        return Side < 0 ? TEXT("Wait for the lane. Z slips left.") : TEXT("Wait for the lane. X slips right.");
    case EStage::Threat:
        if (bSlipSettled && Rival->IsCounterAttackWindowOpen())
        {
            return Side < 0 ? TEXT("Opening. Step inward with D, then press J.") : TEXT("Opening. Step inward with A, then press K.");
        }
        return bSlipped ? (bAnyaInstructor ? TEXT("Plant your foot. Wait for my hand to pass.")
                : TEXT("Plant your feet. Watch the partner's follow-through."))
            : Side < 0 ? TEXT("Incoming. Press Z to slip left.") : TEXT("Incoming. Press X to slip right.");
    case EStage::Counter:
    case EStage::Recover:
        return TEXT("Finish the exchange and return to stance.");
    case EStage::Retry:
        return Failure;
    case EStage::Next:
        return bAnyaInstructor ? TEXT("Clean jab. Press P to practise the kick on your right.")
            : TEXT("Left side passed. Press P for the right-side trial.");
    case EStage::Complete:
        return RecordKeeper && RecordKeeper->HasCounterLesson() ? TEXT("Both sides passed. Academy journal updated.")
            : TEXT("Both sides passed. Journal unavailable. P to replay.");
    default:
        return bAnyaInstructor ? TEXT("Watch where I step. Press P to practise with me.") : FString();
    }
}

const TCHAR* ARiverlightCounterLesson::SideName() const { return Side < 0 ? TEXT("left") : TEXT("right"); }
const TCHAR* ARiverlightCounterLesson::MoveName() const { return Side < 0 ? TEXT("jab") : TEXT("round_kick"); }

void ARiverlightCounterLesson::Log(const TCHAR* Event, const FString& Details) const
{
    UE_LOG(LogRiverlightCounterLesson, Display, TEXT("Riverlight counter event=%s attempt=%d passes=%d side=%s move=%s %s"),
        Event, Attempt, Passes, SideName(), MoveName(), *Details);
}
