#include "RiverlightFormsInstructor.h"

#include "RiverlightDojoFighter.h"
#include "RiverlightEquipmentDrill.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightForms, Log, All);

namespace
{
constexpr double FormsJoinDistanceCm = 240.0;
constexpr float PracticeStepSpeedCmPerSecond = 125.0f;
constexpr float PracticePlayRate = 0.76f;
constexpr float PeerInitialPhase = 0.12f;
constexpr double PeerFootPlantPhase = 0.75;
constexpr float PeerFootworkRadius = 280.0f;
constexpr float PeerFootworkFalloff = 1130.0f;
constexpr float PeerFootworkVolume = 0.62f;
constexpr float PeerFootworkPitch = 0.83f;
constexpr float PeerTurnDegreesPerSecond = 660.0f;
constexpr double MinimumPeerLookSeconds = 0.25;
const FBox2D PracticeArea(FVector2D(-670.0, -455.0), FVector2D(670.0, 455.0));
const FVector PracticeRoomOffset(0.0, 95.0, 0.0);
const FRotator PracticeMeshRotation(0.0, -90.0, 0.0);
}

ARiverlightFormsInstructor::ARiverlightFormsInstructor()
{
    AutoPossessAI = EAutoPossessAI::Disabled;
    SetActorEnableCollision(false);
    Sign = CreateDefaultSubobject<UTextRenderComponent>(TEXT("FormsInstructorSign"));
    Sign->SetupAttachment(GetRootComponent());
    Sign->SetRelativeLocation(FVector(0, 0, 120));
    Sign->SetRelativeRotation(FRotator(0, 180, 0));
    Sign->SetHorizontalAlignment(EHTA_Center);
    Sign->SetWorldSize(17.0f);
    Sign->SetTextRenderColor(FColor(248, 232, 180));
    Sign->SetText(NSLOCTEXT("RiverlightForms", "InstructorSign", "Forms instructor"));

    static ConstructorHelpers::FObjectFinder<UAnimSequence> Hands(
        TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_01.MM_Attack_01"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Feet(
        TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_03.MM_Attack_03"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Right(
        TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Walk/MF_Unarmed_Walk_Right.MF_Unarmed_Walk_Right"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Left(
        TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Walk/MF_Unarmed_Walk_Left.MF_Unarmed_Walk_Left"));
    static ConstructorHelpers::FObjectFinder<USoundWave> Footwork(
        TEXT("/Game/Riverlight/Audio/KineticCourtyard/SW_KineticLight.SW_KineticLight"));
    PeerDrill = Hands.Object;
    PartnerDrill = Feet.Object;
    PeerStepRight = Right.Object;
    PeerStepLeft = Left.Object;
    PeerFootworkSound = Footwork.Object;
}

void ARiverlightFormsInstructor::BeginPlay()
{
    Super::BeginPlay();
    GetCharacterMovement()->DisableMovement();
    if (auto* Tint = GetMesh()->CreateDynamicMaterialInstance(0))
    {
        Tint->SetVectorParameterValue(TEXT("Paint Tint"), FLinearColor(0.87f, 0.66f, 0.30f));
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("RiverlightLivingClass")))
    {
        StartLivingClass();
    }
}

void ARiverlightFormsInstructor::StartLivingClass()
{
    USkeletalMesh* StationMesh = GetMesh()->GetSkeletalMeshAsset();
    if (!StationMesh || !PeerDrill || PeerDrill->GetPlayLength() <= 0.0f
        || !PartnerDrill || !PeerStepRight || !PeerStepLeft)
    {
        UE_LOG(LogRiverlightForms, Warning, TEXT("Living class practice assets are unavailable."));
        return;
    }

    // Keep both stations on the open side of the mat, clear of the sparring lane.
    PracticePeer = NewObject<USkeletalMeshComponent>(this, TEXT("FormsPracticePeer"));
    auto* Partner = NewObject<USkeletalMeshComponent>(this, TEXT("FormsPracticePartner"));
    const FVector Floor = GetActorLocation() + GetMesh()->GetRelativeLocation();
    PeerPracticePosition = Floor + FVector(85.0, 315.0, 0.0);
    const auto SetUpStation = [this, StationMesh](USkeletalMeshComponent& Station, const FVector& Location,
        const FRotator& Facing, UAnimSequence& Drill, const FLinearColor& Dye, float Phase)
    {
        Station.SetupAttachment(GetRootComponent());
        Station.SetSkeletalMesh(StationMesh);
        Station.SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Station.SetGenerateOverlapEvents(false);
        Station.VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPose;
        Station.RegisterComponent();
        Station.SetWorldLocationAndRotation(Location, Facing);
        if (auto* Tint = Station.CreateDynamicMaterialInstance(0))
        {
            Tint->SetVectorParameterValue(TEXT("Paint Tint"), Dye);
        }
        Station.PlayAnimation(&Drill, true);
        if (auto* Playback = Station.GetSingleNodeInstance())
        {
            Playback->SetPosition(Drill.GetPlayLength() * Phase, false);
            Playback->SetPlayRate(PracticePlayRate);
        }
    };

    PeerDrillPhase = PeerDrill->GetPlayLength() * PeerInitialPhase;
    SetUpStation(*PracticePeer, PeerPracticePosition, PracticeMeshRotation,
        *PeerDrill, FLinearColor(0.09f, 0.41f, 0.33f), PeerInitialPhase);
    SetUpStation(*Partner, Floor + FVector(315.0, 515.0, 0.0), FRotator(0.0, 55.0, 0.0),
        *PartnerDrill, FLinearColor(0.20f, 0.20f, 0.46f), 0.56f);
    if (PeerFootworkSound)
    {
        PeerFootworkAttenuation = NewObject<USoundAttenuation>(this);
        FSoundAttenuationSettings& Settings = PeerFootworkAttenuation->Attenuation;
        Settings.bAttenuate = true;
        Settings.bSpatialize = true;
        Settings.DistanceAlgorithm = EAttenuationDistanceModel::Linear;
        Settings.AttenuationShape = EAttenuationShape::Sphere;
        Settings.AttenuationShapeExtents = FVector(PeerFootworkRadius, 0.0, 0.0);
        Settings.FalloffDistance = PeerFootworkFalloff;
    }
    Record(TEXT("class_practicing"), *FString::Printf(
        TEXT("peers=2 loop_seconds=%.6f initial_phase=%.2f play_rate=%.2f"),
        PeerDrill->GetPlayLength(), PeerInitialPhase, PracticePlayRate));
}

void ARiverlightFormsInstructor::AdvancePeerDrill(float DeltaSeconds)
{
    const double LoopSeconds = PeerDrill->GetPlayLength();
    if (bPeerMoving)
    {
        // Keep the count going while the sidestep occupies the animation player.
        const double Advanced = PeerDrillPhase + DeltaSeconds * PracticePlayRate;
        PeerDrillCount += FMath::FloorToInt64(Advanced / LoopSeconds);
        PeerDrillPhase = FMath::Fmod(Advanced, LoopSeconds);
    }
    else if (const auto* Playback = PracticePeer->GetSingleNodeInstance())
    {
        const double VisiblePhase = Playback->GetCurrentTime();
        const double PlantTime = LoopSeconds * PeerFootPlantPhase;
        const bool bPlanted = PeerDrillPhase < PlantTime && VisiblePhase >= PlantTime;
        if (PeerDrillPhase - VisiblePhase > LoopSeconds * 0.5)
        {
            ++PeerDrillCount;
        }
        PeerDrillPhase = VisiblePhase;
        if (bPlanted && PeerFootworkAttenuation)
        {
            PlayPeerFootPlant();
        }
    }
}

void ARiverlightFormsInstructor::PlayPeerFootPlant() const
{
    // The station origin stays at floor level as the practice peer changes positions.
    const FVector Emitter = PracticePeer->GetComponentLocation() + FVector(0.0, 0.0, 5.0);
    UGameplayStatics::PlaySoundAtLocation(this, PeerFootworkSound, Emitter,
        PeerFootworkVolume, PeerFootworkPitch, 0.0f, PeerFootworkAttenuation);
    if (UE_LOG_ACTIVE(LogRiverlightForms, Verbose))
    {
        if (const APlayerController* LocalController = GetWorld()->GetFirstPlayerController())
        {
            FVector Listener, Front, Right;
            LocalController->GetAudioListenerPosition(Listener, Front, Right);
            UE_LOG(LogRiverlightForms, Verbose, TEXT(
                "Riverlight forms audio event=foot_plant cue=%s count=%lld phase=%.6f listener_cm=%.1f "
                "emitter_x_cm=%.1f emitter_y_cm=%.1f emitter_z_cm=%.1f volume=%.2f pitch=%.2f"),
                *PeerFootworkSound->GetName(), PeerDrillCount, PeerDrillPhase, FVector::Dist(Emitter, Listener),
                Emitter.X, Emitter.Y, Emitter.Z, PeerFootworkVolume, PeerFootworkPitch);
        }
    }
}

void ARiverlightFormsInstructor::ResumePeerDrill()
{
    PracticePeer->PlayAnimation(PeerDrill, true);
    if (auto* Playback = PracticePeer->GetSingleNodeInstance())
    {
        Playback->SetPosition(PeerDrillPhase, false);
        Playback->SetPlayRate(PracticePlayRate);
    }
}

void ARiverlightFormsInstructor::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!PracticePeer)
    {
        return;
    }

    AdvancePeerDrill(DeltaSeconds);
    // The lesson's sparring target is across the mat from the instructor.
    if (bPracticeJoined && (!IsValid(Student) ||
        !PracticeArea.IsInsideOrOn(FVector2D(Student->GetActorLocation()))))
    {
        SetPracticeParticipation(false);
    }
    const double DrillTime = PeerDrillCount * double(PeerDrill->GetPlayLength()) + PeerDrillPhase;
    if (PeerRoomCount.IsSet() && PeerDrillCount >= PeerRoomCount.GetValue())
    {
        PeerRoomCount.Reset();
        bPeerMoving = true;
        PracticePeer->PlayAnimation(PeerStepRight, true);
        Record(TEXT("peer_step_started"), *FString::Printf(
            TEXT("count=%lld phase_seconds=%.6f drill_seconds=%.6f clock_source=animation"),
            PeerDrillCount, PeerDrillPhase, DrillTime));
    }
    const bool bLookingAtLearner = bPracticeJoined
        && (PeerRoomCount.IsSet() || GetWorld()->GetTimeSeconds() < PeerInviteUntil);
    const FRotator Facing = bLookingAtLearner ? PeerInviteFacing : PracticeMeshRotation;
    const FRotator PreviousFacing = PracticePeer->GetComponentRotation();
    if (!PreviousFacing.Equals(Facing, 0.1f))
    {
        PracticePeer->SetWorldRotation(FMath::RInterpConstantTo(
            PreviousFacing, Facing, DeltaSeconds, PeerTurnDegreesPerSecond));
    }
    if (bPeerMoving)
    {
        const FVector Destination = bPracticeJoined ? PeerPracticePosition + PracticeRoomOffset : PeerPracticePosition;
        const FVector Position = FMath::VInterpConstantTo(PracticePeer->GetComponentLocation(), Destination,
            DeltaSeconds, PracticeStepSpeedCmPerSecond);
        PracticePeer->SetWorldLocation(Position);
        if (Position.Equals(Destination, 0.5))
        {
            PracticePeer->SetWorldLocation(Destination);
            ResumePeerDrill();
            bPeerMoving = false;
            Record(bPracticeJoined ? TEXT("peer_made_room") : TEXT("peer_resumed_practice"),
                *FString::Printf(TEXT("y_cm=%.1f count=%lld phase_seconds=%.6f drill_seconds=%.6f"),
                    Destination.Y, PeerDrillCount, PeerDrillPhase, DrillTime));
        }
    }
}

void ARiverlightFormsInstructor::SetPracticeParticipation(bool bJoined)
{
    bPracticeJoined = bJoined;
    const double DrillTime = PeerDrillCount * double(PeerDrill->GetPlayLength()) + PeerDrillPhase;
    if (bJoined)
    {
        // Allow the current count to finish before opening the lane.
        if (bPeerMoving)
        {
            ResumePeerDrill();
        }
        bPeerMoving = false;
        PeerRoomCount = PeerDrillCount + 1;
        PeerInviteUntil = GetWorld()->GetTimeSeconds() + MinimumPeerLookSeconds;

        const FVector LearnerPosition = Student->GetActorLocation();
        const FVector PeerPosition = PracticePeer->GetComponentLocation();
        const FVector PeerDirection = LearnerPosition - PeerPosition;
        PeerInviteFacing = FVector2D(PeerDirection).IsNearlyZero() ? PracticeMeshRotation
            : FRotator(0.0, FRotator::NormalizeAxis(PeerDirection.Rotation().Yaw + PracticeMeshRotation.Yaw), 0.0);
        const FVector InstructorDirection = LearnerPosition - GetActorLocation();
        if (!InstructorDirection.IsNearlyZero())
        {
            GetMesh()->SetWorldRotation(FRotator(0.0, InstructorDirection.Rotation().Yaw + PracticeMeshRotation.Yaw, 0.0));
        }
        Record(TEXT("class_joined"), *FString::Printf(TEXT(
            "player_x_cm=%.1f player_y_cm=%.1f peer_x_cm=%.1f peer_y_cm=%.1f peer_target_yaw=%.2f "
            "count=%lld next_count=%lld phase_seconds=%.6f drill_seconds=%.6f"),
            LearnerPosition.X, LearnerPosition.Y, PeerPosition.X, PeerPosition.Y, PeerInviteFacing.Yaw,
            PeerDrillCount, PeerRoomCount.GetValue(), PeerDrillPhase, DrillTime));
    }
    else
    {
        PeerRoomCount.Reset();
        bPeerMoving = !PracticePeer->GetComponentLocation().Equals(PeerPracticePosition, 0.5);
        if (bPeerMoving)
        {
            PracticePeer->PlayAnimation(PeerStepLeft, true);
        }
        GetMesh()->SetRelativeRotation(PracticeMeshRotation);
        Record(TEXT("class_left"), *FString::Printf(TEXT("count=%lld drill_seconds=%.6f"), PeerDrillCount, DrillTime));
    }
}

void ARiverlightFormsInstructor::BindStudent(ARiverlightDojoFighter& Learner, ARiverlightEquipmentDrill* AcademyRecord)
{
    if (Student == &Learner)
    {
        return;
    }
    Student = &Learner;
    RecordKeeper = AcademyRecord;
    bSaved = RecordKeeper && RecordKeeper->HasFormsLesson();
    Step = bSaved ? EStep::Complete : EStep::Idle;
    if (bPracticeJoined)
    {
        SetPracticeParticipation(false);
    }
    Record(TEXT("load"), bSaved ? TEXT("restored=1") : TEXT("restored=0"));
}

bool ARiverlightFormsInstructor::WithinReach(const ARiverlightDojoFighter& Learner) const
{
    const auto* Movement = Learner.GetCharacterMovement();
    return &Learner == Student && Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor()
        && FVector::DistSquared2D(GetActorLocation(), Learner.GetActorLocation()) <= FMath::Square(FormsJoinDistanceCm);
}

void ARiverlightFormsInstructor::Enroll(ARiverlightDojoFighter& Learner)
{
    if (!WithinReach(Learner) || !Learner.AllowsMovement())
    {
        Record(TEXT("enroll_rejected"), TEXT("reason=range_or_state"));
        return;
    }
    if (Step == EStep::Complete && bSaved)
    {
        Record(TEXT("already_recorded"));
        return;
    }
    if (Step == EStep::Idle || Step == EStep::Complete)
    {
        Step = EStep::Hands;
        Record(TEXT("enroll"), TEXT("step=hands grounded=1"));
    }
    if (PracticePeer && !bPracticeJoined)
    {
        SetPracticeParticipation(true);
    }
}

void ARiverlightFormsInstructor::ObserveContact(ARiverlightDojoFighter& Striker, ARiverlightDojoFighter& Receiver,
    ERiverlightDojoStrike Move, bool bBlocked)
{
    if (Step == EStep::Hands && &Striker == Student && !bBlocked && Move == ERiverlightDojoStrike::Jab)
    {
        Step = EStep::Feet;
        Record(TEXT("advance"), TEXT("from=hands to=feet cause=jab"));
    }
    else if (Step == EStep::Feet && &Striker == Student && !bBlocked && Move == ERiverlightDojoStrike::RoundKick)
    {
        Step = EStep::Guard;
        Record(TEXT("advance"), TEXT("from=feet to=guard cause=round_kick"));
    }
    else if (Step == EStep::Guard && &Receiver == Student && bBlocked)
    {
        Step = EStep::Recover;
        Record(TEXT("advance"), TEXT("from=guard to=recover cause=guarded_contact"));
    }
}

void ARiverlightFormsInstructor::ObserveRecovery(ARiverlightDojoFighter& Fighter)
{
    if (Step != EStep::Recover || &Fighter != Student)
    {
        return;
    }
    Step = EStep::Complete;
    bSaved = RecordKeeper && RecordKeeper->RecordFormsLesson();
    Record(TEXT("complete"), bSaved ? TEXT("cause=recovered saved=1") : TEXT("cause=recovered saved=0"));
}

void ARiverlightFormsInstructor::ResetPractice()
{
    if (Step != EStep::Idle && Step != EStep::Complete)
    {
        Step = EStep::Hands;
        Record(TEXT("restart"), TEXT("step=hands"));
    }
}

FString ARiverlightFormsInstructor::GetPrompt(const ARiverlightDojoFighter& Learner, bool bHarborIncident) const
{
    if (PracticePeer && !bPracticeJoined && Step != EStep::Complete)
    {
        if (!WithinReach(Learner))
        {
            return TEXT("Forms practice   |   Walk to the instructor to join");
        }
        return Step == EStep::Idle ? TEXT("T   Join the Forms lesson") : TEXT("T   Rejoin the Forms lesson");
    }
    switch (Step)
    {
    case EStep::Idle:
        return WithinReach(Learner) ? TEXT("T   Talk to the Forms instructor") : FString();
    case EStep::Hands:
        return TEXT("Land a jab   |   J");
    case EStep::Feet:
        return TEXT("Land a round kick   |   K");
    case EStep::Guard:
        return TEXT("Invite pressure with Q, then face and hold guard");
    case EStep::Recover:
        return TEXT("Hold your stance through the guard recovery");
    case EStep::Complete:
        if (!bSaved)
        {
            return TEXT("Form completed. The journal could not be saved.");
        }
        if (PracticePeer && RecordKeeper)
        {
            double Shallow = 0.0, Deep = 0.0;
            if (!RecordKeeper->GetWaterfrontReadings(Shallow, Deep))
            {
                return TEXT("Forms recorded   |   Cross the rear bridge and find Mira");
            }
            if (bHarborIncident && !RecordKeeper->HasTidegateLesson())
            {
                return TEXT("Forms and flume filed   |   Reopen the inspection walk");
            }
            return bHarborIncident ? TEXT("Academy morning   |   Tidegate proof recorded")
                : TEXT("Academy morning   |   Forms and flume recorded");
        }
        return TEXT("First form recorded");
    }
    return FString();
}

void ARiverlightFormsInstructor::Record(const TCHAR* Event, const TCHAR* Detail) const
{
    const FString Slot = URiverlightAcademyRecord::GetSlotName();
    UE_LOG(LogRiverlightForms, Display, TEXT("Riverlight forms lesson event=%s slot=%s %s"), Event, *Slot, Detail);
}
