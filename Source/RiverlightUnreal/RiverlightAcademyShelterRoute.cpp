#include "RiverlightAcademyShelterRoute.h"

#include "Algo/Count.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "RiverlightDojoFighter.h"
#include "RiverlightWaterfrontResident.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightShelterRoute, Log, All);

namespace RiverlightShelterRoute
{
    constexpr int32 ThreatCount = 3;
    const FVector BriefPoint(-420, -165, 0);
    const FVector ReleasePoint(532, -260, 0);
    const FVector ResidentStart(507, -276, 100);
    const FVector ShelterPoint(670, -260, 0);
    const FVector GateCenter(588, -260, 130);
    const FVector GateHalfSize(8, 99, 130);
    constexpr double ReleaseReachCm = 105.0;
    constexpr double BriefReachCm = 125.0;
    constexpr double ShelterReachCm = 18.0;
    constexpr double MinResidentWalkCm = 105.0;
    constexpr float GateRaiseDuration = 0.64f;
    constexpr double GateRaiseHeight = 270.0;

    bool HasCourtFloor(const ACharacter& Character)
    {
        const UCharacterMovementComponent* Movement = Character.GetCharacterMovement();
        return Movement && Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor()
            && FMath::Abs(Movement->CurrentFloor.HitResult.ImpactPoint.Z) <= 8.0;
    }

    bool IsWalkingStep(const ACharacter& Character, const FVector& Prior, float DeltaSeconds)
    {
        const double Distance = FVector::Dist2D(Prior, Character.GetActorLocation());
        const double MaximumStep = Character.GetCharacterMovement()->GetMaxSpeed() * DeltaSeconds + 5.0;
        return HasCourtFloor(Character) && Distance <= FMath::Min(MaximumStep, 95.0);
    }
}

ARiverlightAcademyShelterRoute::ARiverlightAcademyShelterRoute()
{
    using namespace RiverlightShelterRoute;

    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PrePhysics;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("ShelterRouteRoot")));

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Paint(
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Stone(
        TEXT("/Game/Riverlight/Art/Academy/Materials/M_AcademyStone.M_AcademyStone"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Guide(
        TEXT("/Game/Riverlight/Art/Academy/Materials/M_AcademyGuide.M_AcademyGuide"));

    const auto AddShape = [this](FName Name, const FVector& Position, const FVector& Size,
        UMaterialInterface* Material, bool bBlocks)
    {
        auto* Shape = CreateDefaultSubobject<UStaticMeshComponent>(Name);
        Shape->SetupAttachment(GetRootComponent());
        Shape->SetStaticMesh(Cube.Object.Get());
        Shape->SetRelativeLocation(Position);
        Shape->SetRelativeScale3D(Size / 100.0);
        Shape->SetMaterial(0, Material ? Material : Paint.Object.Get());
        Shape->SetCollisionProfileName(bBlocks ? TEXT("BlockAll") : TEXT("NoCollision"));
        Shape->SetGenerateOverlapEvents(false);
        return Shape;
    };

    GateMesh = AddShape(TEXT("ShelterGatePanel"), GateCenter, GateHalfSize * 2.0, Stone.Object, false);
    GateMesh->SetMobility(EComponentMobility::Movable);
    GateBlocker = CreateDefaultSubobject<UBoxComponent>(TEXT("ShelterGatePawnBlocker"));
    GateBlocker->SetupAttachment(GetRootComponent());
    GateBlocker->SetRelativeLocation(GateCenter);
    GateBlocker->InitBoxExtent(GateHalfSize);
    GateBlocker->SetCollisionObjectType(ECC_WorldStatic);
    GateBlocker->SetCollisionResponseToAllChannels(ECR_Ignore);
    GateBlocker->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
    GateBlocker->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    GateBlocker->SetGenerateOverlapEvents(false);

    AddShape(TEXT("ShelterGuideNorth"), FVector(580, -156, 42), FVector(200, 10, 84), Stone.Object, true);
    AddShape(TEXT("ShelterGuideSouth"), FVector(580, -364, 42), FVector(200, 10, 84), Stone.Object, true);
    AddShape(TEXT("ShelterGuideNorthInlay"), FVector(580, -156, 84.75), FVector(184, 4, 1), Guide.Object, false);
    AddShape(TEXT("ShelterGuideSouthInlay"), FVector(580, -364, 84.75), FVector(184, 4, 1), Guide.Object, false);
    for (const double Y : {-373.0, -147.0})
    {
        const bool bSouth = Y < GateCenter.Y;
        AddShape(FName(bSouth ? TEXT("ShelterGateSouthPost") : TEXT("ShelterGateNorthPost")), FVector(588, Y, 270),
            FVector(25, 22, 540), Stone.Object, false);
        AddShape(FName(bSouth ? TEXT("ShelterGateSouthInset") : TEXT("ShelterGateNorthInset")), FVector(574.5, Y, 270),
            FVector(3, 6, 470), Guide.Object, false);
    }
    AddShape(TEXT("ShelterGateLintel"), FVector(588, -260, 545), FVector(30, 250, 26), Stone.Object, false);
    AddShape(TEXT("ShelterBriefMark"), BriefPoint + FVector(0, 0, 3.5), FVector(84, 62, 1), Guide.Object, false);
    AddShape(TEXT("ShelterReleaseMark"), ReleasePoint + FVector(0, 0, 3.5), FVector(54, 58, 1), Guide.Object, false);
    AddShape(TEXT("ShelterArrivalMark"), ShelterPoint + FVector(0, 0, 3.5), FVector(56, 76, 1), Guide.Object, false);
    GateSignal = AddShape(TEXT("ShelterGateSignal"), FVector(576, -156, 105), FVector(20, 20, 34), Paint.Object, false);
}

void ARiverlightAcademyShelterRoute::BeginPlay()
{
    Super::BeginPlay();
    if (!HasAuthority() || GetNetMode() != NM_Standalone)
    {
        GateBlocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        SetActorTickEnabled(false);
        return;
    }

    using namespace RiverlightShelterRoute;
    GateSignalPaint = GateSignal->CreateDynamicMaterialInstance(0);
    FActorSpawnParameters Spawn;
    Spawn.Owner = this;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
    Resident = GetWorld()->SpawnActor<ARiverlightWaterfrontResident>(ResidentStart, FRotator::ZeroRotator, Spawn);
    if (!Resident)
    {
        Phase = EPhase::Halted;
        LogRoute(TEXT("unavailable"), TEXT("reason=resident_spawn_blocked"));
        return;
    }
    Resident->SetWaterfrontRole(false);
    // This instance belongs to the encounter. Its movement and skeletal mesh
    // components still tick, while the ordinary waterfront patrol stays idle.
    Resident->SetActorTickEnabled(false);
    Resident->GetCharacterMovement()->AddTickPrerequisiteActor(this);
    ResetRoute();
}

void ARiverlightAcademyShelterRoute::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (EndPlayReason == EEndPlayReason::Destroyed && IsValid(Resident))
    {
        Resident->Destroy();
    }
    Super::EndPlay(EndPlayReason);
}

bool ARiverlightAcademyShelterRoute::BindParticipants(ARiverlightDojoFighter& InPilot,
    TArrayView<ARiverlightDojoFighter* const> Opponents)
{
    using namespace RiverlightShelterRoute;
    if (!HasAuthority() || GetNetMode() != NM_Standalone || InPilot.GetWorld() != GetWorld() || Opponents.Num() != ThreatCount)
    {
        return false;
    }
    TSet<FName> Ids;
    TArray<FParticipant> Pending;
    Pending.Reserve(ThreatCount);
    for (ARiverlightDojoFighter* Opponent : Opponents)
    {
        if (!IsValid(Opponent) || Opponent == &InPilot || Opponent->GetWorld() != GetWorld())
        {
            return false;
        }
        const FName Id = Opponent->GetGroundSparId();
        if (Id.IsNone() || Ids.Contains(Id))
        {
            return false;
        }
        Ids.Add(Id);
        FParticipant& Participant = Pending.AddDefaulted_GetRef();
        Participant.Fighter = Opponent;
        Participant.Id = Id;
        Participant.ActorId = Opponent->GetUniqueID();
    }

    if (Participants.Num() != 0)
    {
        if (Pilot.Get() != &InPilot)
        {
            return false;
        }
        for (int32 Index = 0; Index < ThreatCount; ++Index)
        {
            if (Participants[Index].Fighter.Get() != Pending[Index].Fighter.Get()
                || Participants[Index].Id != Pending[Index].Id || Participants[Index].ActorId != Pending[Index].ActorId)
            {
                return false;
            }
        }
        return true;
    }
    Pilot = &InPilot;
    Participants = MoveTemp(Pending);
    for (const FParticipant& Participant : Participants)
    {
        LogRoute(TEXT("participant_bound"), FString::Printf(TEXT("id=%s actor_id=%u"),
            *Participant.Id.ToString(), Participant.ActorId));
    }
    return true;
}

bool ARiverlightAcademyShelterRoute::TryInteract(ARiverlightDojoFighter& Interactor, FString& Feedback)
{
    using namespace RiverlightShelterRoute;
    if (!HasAuthority() || Pilot.Get() != &Interactor)
    {
        return false;
    }
    const FVector Position = Interactor.GetActorLocation();
    const bool bAtRelease = FVector::DistSquared2D(Position, ReleasePoint) <= FMath::Square(ReleaseReachCm);
    const bool bAtBrief = FVector::DistSquared2D(Position, BriefPoint) <= FMath::Square(BriefReachCm);
    if (!bAtRelease && !bAtBrief)
    {
        return false;
    }
    if (!HasCourtFloor(Interactor) || Interactor.GetHealth() <= 0)
    {
        Feedback = TEXT("Stand on the courtyard floor to use the controls.");
        LogRoute(TEXT("input_denied"), TEXT("reason=player_floor"));
        return true;
    }
    if (bAtRelease && (Phase == EPhase::Waiting || Phase == EPhase::Fighting))
    {
        Feedback = FString::Printf(TEXT("Shelter gate is held. %d threats remain."), GetUnresolvedCount());
        LogRoute(TEXT("release_denied"), FString::Printf(TEXT("reason=threats_remaining remaining=%d pawn_blocked=%d"),
            GetUnresolvedCount(), GateBlocker->K2_IsQueryCollisionEnabled()));
        return true;
    }
    if (bAtBrief && Phase == EPhase::Waiting)
    {
        const bool bResidentReady = IsValid(Resident) && HasCourtFloor(*Resident);
        if (!bResidentReady || Participants.Num() != ThreatCount)
        {
            Feedback = TEXT("The practice route is not ready. Try the briefing again.");
            return true;
        }
        for (const FParticipant& Participant : Participants)
        {
            const ARiverlightDojoFighter* Fighter = Participant.Fighter.Get();
            if (!Fighter || Fighter->GetHealth() <= 0 || Fighter->GetGroundSparId() != Participant.Id)
            {
                Feedback = TEXT("Press R to restore the three training constructs.");
                LogRoute(TEXT("brief_denied"), TEXT("reason=invalid_start_roster"));
                return true;
            }
        }
        Phase = EPhase::Fighting;
        Feedback = TEXT("Tavi is holding at the gate. Clear the three training constructs.");
        LogRoute(TEXT("briefed"), TEXT("remaining=3 resident_held=1"));
        return true;
    }
    if (bAtRelease && Phase == EPhase::AwaitingRelease)
    {
        ReadOpponents();
        if (Phase != EPhase::AwaitingRelease)
        {
            Feedback = GetRoutePrompt();
            LogRoute(TEXT("release_denied"), TEXT("reason=roster_changed"));
            return true;
        }
        if (!IsValid(Resident) || !HasCourtFloor(*Resident)
            || Position.X > GateCenter.X - GateHalfSize.X - 8.0)
        {
            Feedback = TEXT("Use the release from the courtyard side while Tavi is at the hold mark.");
            LogRoute(TEXT("release_denied"), TEXT("reason=release_side_or_resident_floor"));
            return true;
        }
        BeginGateOpening();
        Feedback = GetRoutePrompt();
        return true;
    }
    Feedback = GetRoutePrompt();
    return true;
}

void ARiverlightAcademyShelterRoute::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (IsValid(Resident) && Pilot.IsValid())
    {
        if (auto* NameSign = Resident->FindComponentByClass<UTextRenderComponent>())
        {
            const FVector ToPilot = Pilot->GetActorLocation() - Resident->GetActorLocation();
            if (ToPilot.SizeSquared2D() > 1.0)
            {
                NameSign->SetWorldRotation(FRotator(0, ToPilot.Rotation().Yaw, 0));
            }
        }
    }
    if (Phase == EPhase::Fighting)
    {
        if (!Pilot.IsValid() || Pilot->GetHealth() <= 0)
        {
            Phase = EPhase::Halted;
            LogRoute(TEXT("halted"), TEXT("reason=pilot_down_or_missing"));
            return;
        }
        ReadOpponents();
    }
    else if (Phase == EPhase::OpeningGate)
    {
        RaiseGate(DeltaSeconds);
    }
    else if (Phase == EPhase::Escorting)
    {
        AdvanceEscort(DeltaSeconds);
    }
}

void ARiverlightAcademyShelterRoute::ReadOpponents()
{
    for (FParticipant& Participant : Participants)
    {
        const ARiverlightDojoFighter* Fighter = Participant.Fighter.Get();
        if (!Fighter || Fighter->GetUniqueID() != Participant.ActorId || Fighter->GetGroundSparId() != Participant.Id
            || (Participant.bResolved && Fighter->GetHealth() > 0))
        {
            Phase = EPhase::Halted;
            LogRoute(TEXT("halted"), FString::Printf(TEXT("reason=roster_changed id=%s"), *Participant.Id.ToString()));
            return;
        }
        if (Fighter->GetHealth() <= 0 && !Participant.bResolved)
        {
            Participant.bResolved = true;
            LogRoute(TEXT("threat_resolved"), FString::Printf(TEXT("id=%s actor_id=%u hp=%d remaining=%d"),
                *Participant.Id.ToString(), Participant.ActorId, Fighter->GetHealth(), GetUnresolvedCount()));
        }
    }
    if (Phase == EPhase::Fighting && GetUnresolvedCount() == 0)
    {
        Phase = EPhase::AwaitingRelease;
        const FVector Position = Pilot->GetActorLocation();
        const auto* Controller = Pilot->GetController();
        LogRoute(TEXT("threats_clear"), FString::Printf(TEXT("remaining=0 resident_held=1 player_x_cm=%.2f player_y_cm=%.2f view_yaw_deg=%.2f"),
            Position.X, Position.Y, Controller ? Controller->GetControlRotation().Yaw : Pilot->GetActorRotation().Yaw));
    }
}

void ARiverlightAcademyShelterRoute::BeginGateOpening()
{
    Phase = EPhase::OpeningGate;
    GateRaiseSeconds = 0.f;
    LogRoute(TEXT("gate_raising"), TEXT("pawn_blocked=1"));
}

void ARiverlightAcademyShelterRoute::RaiseGate(float DeltaSeconds)
{
    using namespace RiverlightShelterRoute;
    if (!Pilot.IsValid() || !IsValid(Resident))
    {
        Phase = EPhase::Halted;
        SetGateOpen(false);
        LogRoute(TEXT("halted"), TEXT("reason=gate_participant_missing"));
        return;
    }
    GateRaiseSeconds += DeltaSeconds;
    const double Lift = GateRaiseHeight * FMath::SmoothStep(0.f, GateRaiseDuration, GateRaiseSeconds);
    GateMesh->SetRelativeLocation(GateCenter + FVector(0, 0, Lift));
    if (GateRaiseSeconds >= GateRaiseDuration)
    {
        Phase = EPhase::Escorting;
        PriorPilot = Pilot->GetActorLocation();
        PriorResident = Resident->GetActorLocation();
        SetGateOpen(true);
        LogRoute(TEXT("resident_depart"), TEXT("grounded=1 shelter_x_cm=670 shelter_y_cm=-260"));
    }
}

bool ARiverlightAcademyShelterRoute::ObserveCrossing(const ACharacter& Walker, const FVector& Previous,
    float DeltaSeconds, const TCHAR* Event) const
{
    using namespace RiverlightShelterRoute;
    const FVector Position = Walker.GetActorLocation();
    const double Radius = Walker.GetCapsuleComponent()->GetScaledCapsuleRadius();
    const double Line = GateCenter.X + GateHalfSize.X + Radius + 2.0;
    if (!bGateOpen || GateBlocker->K2_IsQueryCollisionEnabled()
        || Previous.X >= Line || Position.X < Line || FMath::Abs(Position.Y - GateCenter.Y) + Radius > GateHalfSize.Y
        || !IsWalkingStep(Walker, Previous, DeltaSeconds))
    {
        return false;
    }
    LogRoute(Event, FString::Printf(TEXT("actor_id=%u x_cm=%.2f y_cm=%.2f line_x_cm=%.2f grounded=1 pawn_blocked=%d"),
        Walker.GetUniqueID(), Position.X, Position.Y, Line, GateBlocker->K2_IsQueryCollisionEnabled()));
    return true;
}

void ARiverlightAcademyShelterRoute::AdvanceEscort(float DeltaSeconds)
{
    using namespace RiverlightShelterRoute;
    ARiverlightDojoFighter* Player = Pilot.Get();
    if (!Player || !IsValid(Resident))
    {
        Phase = EPhase::Halted;
        LogRoute(TEXT("halted"), TEXT("reason=escort_participant_missing"));
        return;
    }
    EscortSeconds += DeltaSeconds;
    const FVector Position = Resident->GetActorLocation();
    if (!bPlayerCrossed)
    {
        bPlayerCrossed = ObserveCrossing(*Player, PriorPilot, DeltaSeconds, TEXT("player_crossed"));
    }
    PriorPilot = Player->GetActorLocation();
    if (!bResidentArrived && IsWalkingStep(*Resident, PriorResident, DeltaSeconds))
    {
        ResidentWalkCm += FVector::Dist2D(PriorResident, Position);
        if (!bResidentCrossed)
        {
            bResidentCrossed = ObserveCrossing(*Resident, PriorResident, DeltaSeconds, TEXT("resident_crossed"));
        }
        const FVector ToShelter = ShelterPoint - Position;
        if (ToShelter.SizeSquared2D() <= FMath::Square(ShelterReachCm))
        {
            Resident->GetCharacterMovement()->StopMovementImmediately();
            bResidentArrived = bResidentCrossed && ResidentWalkCm >= MinResidentWalkCm;
            if (bResidentArrived)
            {
                LogRoute(TEXT("resident_arrived"), FString::Printf(
                    TEXT("actor_id=%u x_cm=%.2f y_cm=%.2f floor_z_cm=%.2f walked_cm=%.2f grounded=1"),
                    Resident->GetUniqueID(), Position.X, Position.Y,
                    Resident->GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z, ResidentWalkCm));
            }
        }
        else
        {
            const float Throttle = static_cast<float>(FMath::Clamp(ToShelter.Size2D() / 58.0, 0.25, 1.0));
            Resident->AddMovementInput(ToShelter.GetSafeNormal2D(), Throttle, true);
        }
    }
    PriorResident = Position;
    if (bResidentArrived && bPlayerCrossed)
    {
        Phase = EPhase::Complete;
        LogRoute(TEXT("complete"), TEXT("remaining=0 gate_open=1 player_crossed=1 resident_arrived=1"));
    }
    else if (!bResidentArrived && EscortSeconds > 8.0f)
    {
        Resident->GetCharacterMovement()->StopMovementImmediately();
        Phase = EPhase::Halted;
        LogRoute(TEXT("halted"), FString::Printf(TEXT("reason=resident_no_arrival walked_cm=%.2f crossed=%d"),
            ResidentWalkCm, bResidentCrossed));
    }
}

void ARiverlightAcademyShelterRoute::SetGateOpen(bool bOpen)
{
    using namespace RiverlightShelterRoute;
    bGateOpen = bOpen;
    GateBlocker->SetCollisionEnabled(bOpen ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryOnly);
    GateMesh->SetRelativeLocation(GateCenter + FVector(0, 0, bOpen ? GateRaiseHeight : 0.0));
    if (GateSignalPaint)
    {
        GateSignalPaint->SetVectorParameterValue(TEXT("Color"),
            FLinearColor::FromSRGBColor(FColor::FromHex(bOpen ? TEXT("74F4E7") : TEXT("FCAC4D"))));
    }
    LogRoute(TEXT("gate"), FString::Printf(TEXT("open=%d pawn_blocked=%d visual_center_z_cm=%.2f"),
        bOpen, GateBlocker->K2_IsQueryCollisionEnabled() && GateBlocker->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block,
        GateMesh->GetComponentLocation().Z));
}

void ARiverlightAcademyShelterRoute::ResetRoute()
{
    using namespace RiverlightShelterRoute;
    if (!HasAuthority() || GetNetMode() != NM_Standalone || !IsValid(Resident))
    {
        return;
    }
    ++Trial;
    Phase = EPhase::Waiting;
    for (FParticipant& Participant : Participants)
    {
        Participant.bResolved = false;
    }
    EscortSeconds = 0.f;
    GateRaiseSeconds = 0.f;
    ResidentWalkCm = 0.0;
    bPlayerCrossed = bResidentCrossed = bResidentArrived = false;
    Resident->GetCharacterMovement()->StopMovementImmediately();
    Resident->GetCharacterMovement()->ClearAccumulatedForces();
    Resident->ConsumeMovementInputVector();
    Resident->SetActorLocationAndRotation(ResidentStart, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
    Resident->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    PriorResident = Resident->GetActorLocation();
    SetGateOpen(false);
    LogRoute(TEXT("reset"), FString::Printf(TEXT("remaining=%d resident_x_cm=%.2f resident_y_cm=%.2f resident_walk_cm=0"),
        GetUnresolvedCount(), PriorResident.X, PriorResident.Y));
}

bool ARiverlightAcademyShelterRoute::WantsPressure() const
{
    return Phase == EPhase::Fighting;
}

bool ARiverlightAcademyShelterRoute::IsComplete() const
{
    return Phase == EPhase::Complete;
}

int32 ARiverlightAcademyShelterRoute::GetUnresolvedCount() const
{
    const auto Resolved = Algo::CountIf(Participants,
        [](const FParticipant& Participant) { return Participant.bResolved; });
    return RiverlightShelterRoute::ThreatCount - static_cast<int32>(Resolved);
}

FString ARiverlightAcademyShelterRoute::GetRoutePrompt() const
{
    switch (Phase)
    {
        case EPhase::Waiting: return TEXT("Shelter route. Press E at the briefing relay.");
        case EPhase::Fighting: return FString::Printf(TEXT("Clear the lane. %d remaining."), GetUnresolvedCount());
        case EPhase::AwaitingRelease: return TEXT("Lane clear. Press E at the shelter gate control.");
        case EPhase::OpeningGate: return TEXT("The shelter gate is lifting.");
        case EPhase::Escorting: return bResidentArrived ? TEXT("Tavi is sheltered. Walk through the open gate.")
            : TEXT("Walk with Tavi to the shelter mark.");
        case EPhase::Complete: return TEXT("Shelter route open. Tavi arrived safely.");
        default: return TEXT("Shelter exercise halted. Press R to reset.");
    }
}

void ARiverlightAcademyShelterRoute::LogRoute(const TCHAR* Event, const FString& Details) const
{
    UE_LOG(LogRiverlightShelterRoute, Display, TEXT("Riverlight shelter route event=%s trial=%u %s"), Event, Trial, *Details);
}
