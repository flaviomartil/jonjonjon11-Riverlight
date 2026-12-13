#include "RiverlightLiveCourtyard.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "RiverlightDojoFighter.h"

namespace
{
struct FRelayRole
{
    const TCHAR* Name;
    FVector Start;
    FLinearColor Paint;
    double OrbitRadius;
    double SidestepDegrees;
    float Pace;
    double Reach;
    double Preparation;
    double Recovery;
};

constexpr int32 VioletSlot = 2;
constexpr double VioletFeintSeconds = 8.0 / 30.0;
constexpr double VioletFollowupTellSeconds = .35;
constexpr double VioletFeintCooldownSeconds = 4.0;

const FRelayRole Roles[] = {
    {TEXT("Copper"), {-350, -236, 0}, {0.88f, 0.22f, 0.06f}, 160, 29, .37f, 96, .30, .42},
    {TEXT("Jade"), {-475, 18, 0}, {0.08f, 0.82f, 0.29f}, 199, -37, .41f, 118, .40, .53},
    {TEXT("Violet"), {-333, 186, 0}, {0.57f, 0.18f, 0.94f}, 231, 46, .33f, 112, .50, .65},
};

bool InsideRelayRound(const FVector& Point, double Inset = 0)
{
    return Point.X >= -604 + Inset && Point.X <= -237 - Inset
        && Point.Y >= -376 + Inset && Point.Y <= 363 - Inset;
}

bool RelayGround(const ARiverlightDojoFighter& Fighter)
{
    const auto* Move = Fighter.GetCharacterMovement();
    return Move->IsMovingOnGround() && Move->CurrentFloor.IsWalkableFloor();
}

bool ResolveRelayFloor(const UWorld& World, const ARiverlightDojoFighter& ShapeOwner,
    const FVector& XY, double FloorZ, FVector& CapsuleCenter)
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RelayRoundFloor), false, &ShapeOwner);
    FHitResult Hit;
    if (!World.LineTraceSingleByObjectType(Hit, FVector(XY.X, XY.Y, FloorZ + 42),
        FVector(XY.X, XY.Y, FloorZ - 23),
        FCollisionObjectQueryParams(ECC_WorldStatic), Query)
        || !ShapeOwner.GetCharacterMovement()->IsWalkable(Hit)
        || FMath::Abs(Hit.ImpactPoint.Z - FloorZ) > 14)
    {
        return false;
    }
    const auto* Capsule = ShapeOwner.GetCapsuleComponent();
    CapsuleCenter = Hit.ImpactPoint + FVector(0, 0, Capsule->GetScaledCapsuleHalfHeight() + 2.4);
    return true;
}

bool RelayLaneClear(const UWorld& World, const ARiverlightDojoFighter& Body, const FVector& From, const FVector& To)
{
    const auto* Capsule = Body.GetCapsuleComponent();
    const FCollisionShape Shape = FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius() + 6,
        Capsule->GetScaledCapsuleHalfHeight());
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RelayRoundLane), false, &Body);
    const FCollisionResponseParams Responses(Capsule->GetCollisionResponseToChannels());
    const auto Channel = Capsule->GetCollisionObjectType();
    return !World.OverlapBlockingTestByChannel(To, FQuat::Identity, Channel, Shape, Query, Responses)
        && (From.Equals(To, 0.01)
            || !World.SweepTestByChannel(From, To, FQuat::Identity, Channel, Shape, Query, Responses));
}

bool RelayFootSupport(const UWorld& World, const ARiverlightDojoFighter& Body, const FVector& Center,
    double FloorZ, const FVector& Bearing)
{
    const double HalfHeight = Body.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const double FootRadius = Body.GetCapsuleComponent()->GetScaledCapsuleRadius() * .85;
    const FVector Side(-Bearing.Y, Bearing.X, 0);
    for (const FVector& Offset : {Bearing * FootRadius, -Bearing * FootRadius, Side * FootRadius, -Side * FootRadius})
    {
        FVector Foot;
        if (!ResolveRelayFloor(World, Body, Center + Offset, FloorZ, Foot)
            || FMath::Abs(Foot.Z - Center.Z) > 5.0)
        {
            return false;
        }
    }
    return true;
}

void StopRelayMovement(ARiverlightDojoFighter& Rival)
{
    Rival.ConsumeMovementInputVector();
    Rival.GetCharacterMovement()->StopMovementImmediately();
}

bool PlaceRelayResident(const UWorld& World, ARiverlightDojoFighter& Rival, const FVector& Post, const FRotator& Facing)
{
    FVector Grounded;
    if (!ResolveRelayFloor(World, Rival, Post, 0, Grounded)
        || !RelayFootSupport(World, Rival, Grounded, 0, FVector::ForwardVector)
        || !RelayLaneClear(World, Rival, Grounded, Grounded)
        || !Rival.TeleportTo(Grounded, Facing, false, true))
    {
        return false;
    }
    StopRelayMovement(Rival);
    return true;
}

bool RelayStrikeLaneClear(const UWorld& World, const ARiverlightDojoFighter& Rival,
    const ARiverlightDojoFighter& Victim)
{
    const FVector Origin = Rival.GetActorLocation();
    const FVector Target = Victim.GetActorLocation();
    const double FloorZ = Rival.GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z;
    FVector FloorProbe;
    if (!ResolveRelayFloor(World, Rival, FMath::Lerp(Origin, Target, .33), FloorZ, FloorProbe)
        || !ResolveRelayFloor(World, Rival, FMath::Lerp(Origin, Target, .67), FloorZ, FloorProbe))
    {
        return false;
    }
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RelayRoundStrike), false, &Rival);
    Query.AddIgnoredActor(&Victim);
    return !World.LineTraceTestByChannel(Origin, Target, ECC_Visibility, Query)
        && !World.SweepTestByObjectType(Origin, Target, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
            FCollisionShape::MakeSphere(16.f), Query);
}

bool IsStandingRival(const ARiverlightDojoFighter* Rival)
{
    return IsValid(Rival) && Rival->GetHealth() > 0;
}
}

const FVector ARiverlightLiveCourtyard::RelayGroupMarker(-503, -215, 0);

bool ARiverlightLiveCourtyard::CanRelocateRelayVaultRival(const ARiverlightDojoFighter& Rival) const
{
    // A settled defeat can be parked without reviving the resident or clearing its state.
    return Rival.ActorHasTag(RelayVaultRivalTag) && PlayerTarget.Get() != &Rival
        && !Rival.GetSparringOpponent() && !Rival.HasRelayRoundMotion()
        && !Rival.HasRelayRoundQueuedTarget() && !Rival.bSparringSuspended && RelayGround(Rival)
        && (Rival.AllowsMovement() || Rival.Phase == ARiverlightDojoFighter::EPhase::Down);
}

bool ARiverlightLiveCourtyard::ParkRelayVaultRival()
{
    for (const FBout& Bout : Bouts)
    {
        for (const auto& Entry : Bout.Fighters)
        {
            auto* Rival = Entry.Get();
            if (!Rival || !Rival->ActorHasTag(RelayVaultRivalTag))
            {
                continue;
            }
            // The ordinary roster's original east-side station, outside the group envelope.
            const FVector Waiting(440, 142, 0);
            if (!CanRelocateRelayVaultRival(*Rival) || !PlaceRelayResident(*GetWorld(), *Rival, Waiting, Rival->GetActorRotation()))
            {
                return false;
            }
            ParkedRelayVaultRival = Rival;
            return true;
        }
    }
    return true;
}

void ARiverlightLiveCourtyard::UpdateRelayVaultRivalReturn(double Now)
{
    auto* Rival = ParkedRelayVaultRival.Get();
    if (!Rival || bRelayGroupRound || Now < RelayVaultReturnAt)
    {
        return;
    }
    RelayVaultReturnAt = Now + .35;
    if (!IsGuidedSparActive() && CanRelocateRelayVaultRival(*Rival)
        && PlaceRelayResident(*GetWorld(), *Rival, RelayVaultRivalPost, FRotator(0, 90, 0)))
    {
        if (bResetParkedRelayVaultRival)
        {
            Rival->ResetDrill(Rival->GetActorLocation(), Rival->GetActorRotation());
            Rival->SetClinchPractice(true);
            bResetParkedRelayVaultRival = false;
        }
        ParkedRelayVaultRival.Reset();
    }
}

void ARiverlightLiveCourtyard::SetRelayGroupApproach(int32 Slot)
{
    if (RelayApproaching != Slot)
    {
        RelayApproaching = Slot;
        RelayLeadBlockedSince = -1;
        bRelayLeadDetouring = false;
    }
}

bool ARiverlightLiveCourtyard::AllowsRelayStepStrike(const ARiverlightDojoFighter& Fighter,
    const ARiverlightDojoFighter& Receiver) const
{
    if (Player.Get() != &Fighter || PlayerTarget.Get() != &Receiver || !bOrdinarySoloPractice
        || IsGuidedSparActive() || Fighter.GetHealth() <= 0 || !IsStandingRival(&Receiver))
    {
        return false;
    }
    if (bRelayGroupRound)
    {
        const FVector Position = Fighter.GetActorLocation();
        if (!RelayGroupResult.IsEmpty() || !InsideRelayRound(Position)
            || FMath::Abs(Position.Z - RelayGroupMarker.Z) > 500)
        {
            return false;
        }
        for (const auto& Slot : RelayRivals)
        {
            if (Slot.Get() == &Receiver)
            {
                return true;
            }
        }
        return false;
    }
    return IsTideLampEncounter(Fighter) ? IsTideLampCombatant(Fighter) && IsLiveChallengeRival(Receiver)
        : !bChallengeLive || ChallengeEnd.IsEmpty();
}

bool ARiverlightLiveCourtyard::HasRelayGroupSweepScope(const ARiverlightDojoFighter& Fighter) const
{
    return bRelayGroupRound && RelayGroupResult.IsEmpty() && IsAcademyClinchShovePractice(Fighter)
        && Fighter.IsLocallyControlled() && Fighter.IsPlayerControlled() && Fighter.GetHealth() > 0
        && Fighter.CanUseRelayTapStance() && RelayGround(Fighter)
        && InsideRelayRound(Fighter.GetActorLocation())
        && FMath::Abs(Fighter.GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z - RelayGroupMarker.Z) <= 14;
}

bool ARiverlightLiveCourtyard::TryRelayGroupSweepInput(ARiverlightDojoFighter& Fighter)
{
    if (!HasRelayGroupSweepScope(Fighter))
    {
        return false;
    }
    auto& Charge = Fighter.RelayGuardSweepCharge;
    if (!Charge.IsLive(RelayGroupSerial, GetWorld()->GetTimeSeconds()))
    {
        Charge = {};
    }
    if (Charge.bQueued)
    {
        return true;
    }
    if (Charge.Round && !Fighter.bGuardHeld && Fighter.Phase == ARiverlightDojoFighter::EPhase::Reacting
        && Fighter.ResponseKind == ARiverlightDojoFighter::EResponseKind::Guard)
    {
        Charge.bQueued = true;
        return true;
    }

    const uint32 PriorAttack = Fighter.GetGroundSparAttackId();
    Fighter.TryStrike(ERiverlightDojoStrike::RelayGroupSweep, Fighter.GetActorForwardVector());
    if (Fighter.GetGroundSparAttackId() != PriorAttack)
    {
        InvalidateFreeStrikeInput(Fighter);
        ConfirmedStrike.Reset();
        ConfirmedReceiver.Reset();
    }
    return true;
}

bool ARiverlightLiveCourtyard::AcceptsRelayGuardSweepBlock(const ARiverlightDojoFighter& Fighter,
    const ARiverlightDojoFighter& Rival)
{
    if (RelayActiveSlot < 0 || RelayActiveSlot >= UE_ARRAY_COUNT(RelayRewardedAttacks)
        || RelayAttacker.Get() != &Rival || RelayRivals[RelayActiveSlot].Get() != &Rival
        || !RelayScheduledAttack || RelayScheduledAttack != Rival.GetGroundSparAttackId()
        || RelayRewardedAttacks[RelayActiveSlot] == RelayScheduledAttack
        || !AllowsRelayGroupSweepContact(Fighter, Rival))
    {
        return false;
    }
    RelayRewardedAttacks[RelayActiveSlot] = RelayScheduledAttack;
    return true;
}

float ARiverlightLiveCourtyard::LimitRelayGuardSweepRecoil(const ARiverlightDojoFighter& Rival, uint32 Round,
    const FVector& Direction, float Distance) const
{
    if (!bRelayGroupRound || !RelayGroupResult.IsEmpty() || !Round || Round != RelayGroupSerial
        || !IsRelayGroupRival(Rival) || Rival.GetHealth() <= 0 || !RelayGround(Rival) || Direction.IsNearlyZero())
    {
        return 0;
    }

    const auto* Capsule = Rival.GetCapsuleComponent();
    const FVector Origin = Capsule->GetComponentLocation();
    const double Radius = Capsule->GetScaledCapsuleRadius();
    const double FloorZ = Rival.GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z;
    const FVector Side(-Direction.Y, Direction.X, 0);
    const FVector Footprint[] = {FVector::ZeroVector, Direction * Radius * .85,
        -Direction * Radius * .85, Side * Radius * .85, -Side * Radius * .85};
    float Safe = 0;
    while (Safe < Distance)
    {
        const float Next = FMath::Min(Safe + 2.f, Distance);
        const FVector Center = Origin + Direction * Next;
        if (!InsideRelayRound(Center, Radius + 2.0))
        {
            break;
        }
        for (const FVector& Offset : Footprint)
        {
            FVector Support;
            if (!ResolveRelayFloor(*GetWorld(), Rival, Center + Offset, FloorZ, Support)
                || FMath::Abs(Support.Z - Origin.Z) > 5.0
                || FMath::Abs(Support.Z - Capsule->GetScaledCapsuleHalfHeight() - 2.4 - RelayGroupMarker.Z) > 14.0)
            {
                return Safe;
            }
        }
        Safe = Next;
    }
    return Safe;
}

bool ARiverlightLiveCourtyard::AllowsRelayGroupSweepContact(const ARiverlightDojoFighter& Fighter,
    const ARiverlightDojoFighter& Rival) const
{
    return HasRelayGroupSweepScope(Fighter) && IsRelayGroupRival(Rival)
        && Rival.GetHealth() > 0 && Rival.GetSparringOpponent() == &Fighter && !Rival.IsClinchBusy()
        && RelayGround(Rival) && InsideRelayRound(Rival.GetActorLocation())
        && FMath::Abs(Rival.GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z - RelayGroupMarker.Z) <= 14;
}

void ARiverlightLiveCourtyard::BeginRelayRegroup(const ARiverlightDojoFighter& Fighter,
    const ARiverlightDojoFighter& Rival, int32 Slot, uint32 Round, uint32 Attack, double RecoveryRemaining, double ActiveRemaining)
{
    const auto& Sweep = Fighter.RelayGroupSweep;
    if (!HasRelayGroupSweepScope(Fighter) || !Round || Round != RelayGroupSerial || Sweep.Round != Round
        || !Attack || Attack != Fighter.GetGroundSparAttackId() || Sweep.Attack != Attack || !Sweep.bCharged
        || Slot < 0 || Slot >= UE_ARRAY_COUNT(RelayRivals) || RelayRivals[Slot].Get() != &Rival
        || Sweep.Roster[Slot].Get() != &Rival || !(Sweep.Spent & (1 << Slot))
        || (RelayRegroup.Round == Round && RelayRegroup.Attack == Attack))
    {
        return;
    }

    RelayRegroup = {};
    RelayRegroup.Round = Round;
    RelayRegroup.Attack = Attack;
    const double Now = GetWorld()->GetTimeSeconds();
    RelayRegroup.Until = Now + FMath::Clamp(RecoveryRemaining, 0.0, .85) + .50;
    RelayRegroup.FallbackAt = Now + FMath::Clamp(ActiveRemaining, 0.0, .30);
    RelayRegroup.bReturnTell = true;
    // An uncommitted slot keeps its turn. A live strike keeps its existing owner and target.
    ClearRelayPreparation();
    if (RelayApproaching != INDEX_NONE)
    {
        if (auto* Lead = RelayRivals[RelayApproaching].Get(); Lead && Lead->AllowsMovement())
        {
            StopRelayMovement(*Lead);
        }
    }
    SetRelayGroupApproach(INDEX_NONE);
}

bool ARiverlightLiveCourtyard::IsRelayGroupRival(const ARiverlightDojoFighter& Rival) const
{
    if (bRelayGroupRound)
    {
        for (const auto& Slot : RelayRivals)
        {
            if (Slot.Get() == &Rival)
            {
                return true;
            }
        }
    }
    return false;
}

bool ARiverlightLiveCourtyard::AllowsRunningKickDestination(const ARiverlightDojoFighter& Fighter, const FVector& End) const
{
    return !bRelayGroupRound || (HasRelayGroupSweepScope(Fighter)
        && InsideRelayRound(End, Fighter.GetCapsuleComponent()->GetScaledCapsuleRadius()));
}

bool ARiverlightLiveCourtyard::AllowsRelayGroupPlayerTap(const ARiverlightDojoFighter& Fighter,
    const ARiverlightDojoFighter& Receiver) const
{
    return IsRelayGroupRival(Receiver) && IsAcademyClinchShovePractice(Fighter)
        && !IsTideLampEncounter(Fighter) && AllowsRelayStepStrike(Fighter, Receiver)
        && InsideRelayRound(Receiver.GetActorLocation()) && RelayGround(Fighter) && RelayGround(Receiver)
        && !Receiver.IsClinchBusy() && Fighter.GetSparringOpponent() == &Receiver
        && Receiver.GetSparringOpponent() == &Fighter;
}

bool ARiverlightLiveCourtyard::AllowsRelayGroupRivalContact(const ARiverlightDojoFighter& Rival,
    const ARiverlightDojoFighter* Receiver) const
{
    return IsRelayGroupRival(Rival) && IsLiveChallengeRival(Rival) && Rival.GetHealth() > 0
        && Receiver && Player.Get() == Receiver && Receiver->GetHealth() > 0
        && Receiver->CanShowRelayBladeControls()
        && InsideRelayRound(Rival.GetActorLocation()) && InsideRelayRound(Receiver->GetActorLocation())
        && RelayGround(Rival) && RelayGround(*Receiver) && !Rival.IsClinchBusy() && !Receiver->IsClinchBusy();
}

bool ARiverlightLiveCourtyard::CanLeaveRelayGroup(ARiverlightDojoFighter& Fighter)
{
    if (bRelayGroupRound)
    {
        UpdateRelayGroup(Fighter, GetWorld()->GetTimeSeconds());
    }
    return !bRelayGroupRound;
}

bool ARiverlightLiveCourtyard::IsNearRelayGroupMarker(const ARiverlightDojoFighter& Fighter) const
{
    return IsAcademyClinchShovePractice(Fighter) && !bChallengeLive
        && InsideRelayRound(Fighter.GetActorLocation()) && RelayGround(Fighter)
        && FMath::Abs(Fighter.GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z) <= 14
        && FVector::DistSquared2D(Fighter.GetActorLocation(), RelayGroupMarker) <= FMath::Square(85.);
}

bool ARiverlightLiveCourtyard::TryRelayGroupAction(ARiverlightDojoFighter& Fighter, FString& Feedback)
{
    if (bRelayGroupRound)
    {
        if (RelayGroupResult.IsEmpty())
        {
            RelayGroupResult = TEXT("Round cancelled");
        }
        UpdateRelayGroup(Fighter, GetWorld()->GetTimeSeconds());
        return true;
    }
    if (!IsNearRelayGroupMarker(Fighter))
    {
        return false;
    }
    if (!Fighter.AllowsMovement() || !CanChangeRelayGroupFocus(Fighter))
    {
        Feedback = TEXT("Finish the current exchange to start the round.");
        return true;
    }

    FVector Starts[UE_ARRAY_COUNT(Roles)];
    UWorld& World = *GetWorld();
    const auto& DefaultRival = *GetDefault<ARiverlightDojoFighter>();
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Roles); ++Index)
    {
        if (!ResolveRelayFloor(World, DefaultRival, Roles[Index].Start, RelayGroupMarker.Z, Starts[Index])
            || !RelayLaneClear(World, DefaultRival, Starts[Index], Starts[Index]))
        {
            Feedback = TEXT("The round needs clear mats.");
            return true;
        }
    }
    const auto RemoveSpawnedRivals = [&]()
    {
        for (auto& Entry : RelayRivals)
        {
            if (auto* Spawned = Entry.Get())
            {
                Spawned->Destroy();
            }
            Entry.Reset();
        }
    };
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Roles); ++Index)
    {
        FActorSpawnParameters Spawn;
        Spawn.Owner = this;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
        const FRotator Facing = (Fighter.GetActorLocation() - Starts[Index]).GetSafeNormal2D().Rotation();
        auto* Rival = World.SpawnActor<ARiverlightDojoFighter>(Starts[Index], Facing, Spawn);
        if (!Rival)
        {
            RemoveSpawnedRivals();
            Feedback = TEXT("The round needs clear mats.");
            return true;
        }
        RelayRivals[Index] = Rival;
        Rival->GetCharacterMovement()->bRunPhysicsWithNoController = true;
        Rival->SetGroundSparId(FName(Roles[Index].Name));
        Rival->EnableLiveCourtyardCombat();
        Rival->SetOpponent(&Fighter, true);
        Rival->SetClinchPractice(true);
        Rival->SetGroundSparPracticeHealth(46 + Index * 6);
        Rival->GetCharacterMovement()->MaxWalkSpeed = 245.f;
        if (auto* Paint = Rival->GetMesh()->CreateDynamicMaterialInstance(0))
        {
            Paint->SetVectorParameterValue(TEXT("Paint Tint"), Roles[Index].Paint);
        }
    }

    if (!ParkRelayVaultRival())
    {
        RemoveSpawnedRivals();
        Feedback = TEXT("The round needs a clear waiting spot for Casual Black.");
        return true;
    }
    ReleasePlayerTarget();
    Fighter.SetPracticeGate(nullptr);
    ++RelayGroupSerial;
    VioletFeintReadyAt = 0;
    RelayRegroup = {};
    SetRelayGroupApproach(INDEX_NONE);
    bRelayGroupRound = true;
    ChallengeEnd.Reset();
    RelayGroupResult.Reset();
    RelayNextAttacker = 0;
    RelayScheduledAttack = 0;
    for (auto& Attack : RelayRewardedAttacks)
    {
        Attack = 0;
    }
    RelayNextAttackTime = World.GetTimeSeconds() + 1.35;
    RelayLeadDeadline = RelayNextAttackTime + 2.15;
    CycleRelayGroupFocus(Fighter);
    UE_LOG(LogTemp, Display, TEXT("[RiverlightRelayRound] event=start rivals=3"));
    return true;
}

bool ARiverlightLiveCourtyard::CanChangeRelayGroupFocus(const ARiverlightDojoFighter& Fighter) const
{
    const auto* Target = PlayerTarget.Get();
    return Fighter.AllowsMovement() && RelayGround(Fighter) && !Fighter.HasRelayRoundMotion() && !Fighter.HasRelayRoundQueuedTarget()
        && (!IsStandingRival(Target) || !Target->IsClinchBusy()) && !SelectedTaps.Beat
        && !BufferedStrike.IsSet() && !BufferedBranchRequest.IsSet();
}

bool ARiverlightLiveCourtyard::CycleRelayGroupFocus(ARiverlightDojoFighter& Fighter)
{
    if (!IsAcademyClinchShovePractice(Fighter) || !RelayGroupResult.IsEmpty()
        || !InsideRelayRound(Fighter.GetActorLocation()))
    {
        return true;
    }
    if (!IsStandingRival(PlayerTarget.Get())
        || (BufferedStrike.IsSet() && GetWorld()->GetTimeSeconds() > BufferedStrikeExpires))
    {
        InvalidateFreeStrikeInput(Fighter);
    }
    if (!Fighter.IsCounterStrikeActive() && SelectedTaps.Beat)
    {
        InvalidateFreeStrikeInput(Fighter);
    }
    if (!CanChangeRelayGroupFocus(Fighter))
    {
        return true;
    }
    int32 Current = INDEX_NONE;
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Roles); ++Index)
    {
        if (RelayRivals[Index].IsValid() && RelayRivals[Index] == PlayerTarget)
        {
            Current = Index;
            break;
        }
    }
    for (int32 Step = 1; Step <= UE_ARRAY_COUNT(Roles); ++Step)
    {
        const int32 Index = (Current + Step) % UE_ARRAY_COUNT(Roles);
        if (auto* Rival = RelayRivals[Index].Get(); IsStandingRival(Rival))
        {
            if (PlayerTarget.Get() != Rival)
            {
                InvalidateFreeStrikeInput(Fighter);
                ConfirmedStrike.Reset();
                ConfirmedReceiver.Reset();
                PlayerTarget = Rival;
                Fighter.SetOpponent(Rival, false);
            }
            if (!Fighter.HasCourtyardFocus())
            {
                Fighter.ToggleCourtyardFocus();
            }
            break;
        }
    }
    return true;
}

FString ARiverlightLiveCourtyard::GetRelayGroupStatus() const
{
    if (!RelayGroupResult.IsEmpty())
    {
        return bRelayGroupRound ? RelayGroupResult + TEXT("  |  Settling") : RelayGroupResult;
    }
    int32 Remaining = 0;
    for (const auto& Entry : RelayRivals)
    {
        Remaining += IsStandingRival(Entry.Get()) ? 1 : 0;
    }
    const auto* Focus = PlayerTarget.Get();
    const auto* Attacker = RelayAttacker.Get();
    FString Cue = TEXT("Opening");
    if (Attacker && Attacker->IsCounterStrikeActive())
    {
        Cue = FString::Printf(TEXT("%s: %s"), *Attacker->GetGroundSparId().ToString(),
            Attacker->GetGroundStrikePhaseCue());
    }
    else if (GetWorld()->GetTimeSeconds() < RelayRegroup.Until)
    {
        Cue = TEXT("Rivals regrouping");
    }
    else if (RelayPreparation.Slot != INDEX_NONE && RelayRegroup.bReturnTell)
    {
        Cue = FString::Printf(TEXT("%s returning  |  Step or guard"), Roles[RelayPreparation.Slot].Name);
    }
    else if (RelayPreparation.FeintEndsAt > 0)
    {
        Cue = GetWorld()->GetTimeSeconds() < RelayPreparation.FeintEndsAt
            ? TEXT("Violet feint  |  Step off line")
            : TEXT("Violet kick next  |  Step or guard");
    }
    else if (RelayPreparation.Slot != INDEX_NONE)
    {
        Cue = FString::Printf(TEXT("%s preparing %s  |  Step or guard"), Roles[RelayPreparation.Slot].Name,
            RelayPreparation.Slot == 0 ? TEXT("a hand strike") : TEXT("a kick"));
    }
    else if (RelayRecovering != INDEX_NONE && GetWorld()->GetTimeSeconds() < RelayNextAttackTime)
    {
        Cue = FString::Printf(TEXT("%s recovering  |  Opening"), Roles[RelayRecovering].Name);
    }
    else if (RelayApproaching != INDEX_NONE)
    {
        Cue = FString::Printf(TEXT("%s %s"), Roles[RelayApproaching].Name,
            bRelayLeadDetouring ? TEXT("shifting lanes") : TEXT("closing in"));
    }
    return FString::Printf(TEXT("%d left  |  Focus %s  |  %s"), Remaining,
        Focus ? *Focus->GetGroundSparId().ToString() : TEXT("-"), *Cue);
}

void ARiverlightLiveCourtyard::StopRelayFeintMontage()
{
    if (auto* Montage = RelayPreparation.FeintMontage.Get())
    {
        if (auto* Rival = RelayPreparation.Rival.Get())
        {
            if (auto* Animation = Rival->GetMesh()->GetAnimInstance())
            {
                Animation->Montage_Stop(.045f, Montage);
            }
        }
    }
    RelayPreparation.FeintMontage.Reset();
}

void ARiverlightLiveCourtyard::ClearRelayPreparation()
{
    StopRelayFeintMontage();
    RelayPreparation = {};
}

void ARiverlightLiveCourtyard::EndRelayGroup()
{
    if (!bRelayGroupRound)
    {
        return;
    }
    // Reset and normal completion share cleanup. Break a pair before its receiver is destroyed.
    if (auto* Student = Player.Get())
    {
        if (Student->IsClinchBusy())
        {
            Student->SetClinchPractice(false);
            Student->SetClinchPractice(true);
        }
        Student->RevokeRelayGroupSweep();
        Student->RelayGuardSweepCharge = {};
        Student->RunningKick = {};
        Student->SetPracticeGate(nullptr);
    }
    ClearRelayPreparation();
    ReleasePlayerTarget();
    for (auto& Entry : RelayRivals)
    {
        if (auto* Rival = Entry.Get())
        {
            Rival->SetOpponent(nullptr, true);
            Rival->Destroy();
        }
        Entry.Reset();
    }
    RelayAttacker.Reset();
    RelayActiveSlot = RelayRecovering = INDEX_NONE;
    SetRelayGroupApproach(INDEX_NONE);
    RelayRegroup = {};
    bRelayGroupRound = false;
    RelayResultUntil = GetWorld()->GetTimeSeconds() + 6.0;
    RelayVaultReturnAt = 0;
    UE_LOG(LogTemp, Display, TEXT("[RiverlightRelayRound] event=end result=%s"), *RelayGroupResult);
}

void ARiverlightLiveCourtyard::FinishRelayGroupThreat(int32 Index, double Now)
{
    RelayScheduledAttack = 0;
    ClearRelayPreparation();
    RelayAttacker.Reset();
    RelayActiveSlot = INDEX_NONE;
    SetRelayGroupApproach(INDEX_NONE);
    RelayRecovering = Index;
    RelayNextAttacker = (Index + 1) % UE_ARRAY_COUNT(Roles);
    RelayNextAttackTime = Now + Roles[Index].Recovery;
    RelayLeadDeadline = RelayNextAttackTime + 2.15;
}

void ARiverlightLiveCourtyard::UpdateRelayGroup(ARiverlightDojoFighter& Fighter, double Now)
{
    const FVector Student = Fighter.GetActorLocation();
    bool bRivalMotion = false;
    bool bAnyStanding = false;
    for (const auto& Entry : RelayRivals)
    {
        if (const auto* Rival = Entry.Get())
        {
            bRivalMotion |= Rival->HasRelayRoundMotion();
            bAnyStanding |= IsStandingRival(Rival);
        }
    }
    if (RelayGroupResult.IsEmpty())
    {
        if (Fighter.GetHealth() <= 0)
        {
            RelayGroupResult = TEXT("Round lost  |  R Reset");
        }
        else if (!bAnyStanding)
        {
            RelayGroupResult = TEXT("Three-rival round won");
        }
        else if (!Fighter.CanShowRelayBladeControls())
        {
            RelayGroupResult = TEXT("Round ended");
        }
        else if (!InsideRelayRound(Student) || FMath::Abs(Student.Z - RelayGroupMarker.Z) > 500)
        {
            RelayGroupResult = TEXT("Left the three-rival round");
        }
    }
    if (!RelayGroupResult.IsEmpty())
    {
        RelayRegroup = {};
        ClearRelayPreparation();
        RelayAttacker.Reset();
        RelayActiveSlot = RelayRecovering = INDEX_NONE;
        SetRelayGroupApproach(INDEX_NONE);
        if (RelayWeightState == ERelayWeight::Carried || RelayWeightState == ERelayWeight::Windup)
        {
            ResetRelayWeight();
        }
        RelayWeightReceiver.Reset();
        Fighter.RevokeRelayGroupSweep();
        Fighter.RelayGuardSweepCharge = {};
        Fighter.RunningKick = {};
        InvalidateFreeStrikeInput(Fighter);
        for (const auto& Entry : RelayRivals)
        {
            if (auto* Rival = Entry.Get(); Rival && Rival->AllowsMovement())
            {
                Rival->ConsumeMovementInputVector();
                Rival->GetCharacterMovement()->StopMovementImmediately();
            }
        }
        if (!Fighter.HasRelayRoundMotion() && !bRivalMotion)
        {
            EndRelayGroup();
        }
        return;
    }

    if (!IsStandingRival(PlayerTarget.Get()))
    {
        CycleRelayGroupFocus(Fighter);
    }
    UWorld& World = *GetWorld();
    auto CanPrepare = [&](int32 Index, const ARiverlightDojoFighter* Rival)
    {
        if (!IsStandingRival(Rival) || !Rival->AllowsMovement() || !RelayGround(*Rival)
            || Rival->IsClinchBusy() || Rival->GetSparringOpponent() != &Fighter
            || Fighter.IsClinchBusy() || !RelayGround(Fighter) || !InsideRelayRound(Rival->GetActorLocation()))
        {
            return false;
        }
        const FVector Offset = Student - Rival->GetActorLocation();
        return FMath::Abs(Offset.Z) <= 24 && Offset.SizeSquared2D() >= FMath::Square(67.)
            && Offset.SizeSquared2D() <= FMath::Square(Roles[Index].Reach)
            && RelayStrikeLaneClear(World, *Rival, Fighter);
    };

    if (RelayActiveSlot != INDEX_NONE)
    {
        const auto* Attacker = RelayAttacker.Get();
        if (!Attacker || !Attacker->IsCounterStrikeActive() || !AllowsRelayGroupRivalContact(*Attacker, &Fighter))
        {
            FinishRelayGroupThreat(RelayActiveSlot, Now);
        }
    }
    const bool bRegrouping = Now < RelayRegroup.Until;
    if (bRegrouping)
    {
        ClearRelayPreparation();
    }
    else if (RelayPreparation.Slot != INDEX_NONE)
    {
        const int32 Index = RelayPreparation.Slot;
        auto* Rival = RelayRivals[Index].Get();
        const double CommitAt = RelayPreparation.CommitAt;
        const FVector Bearing = RelayPreparation.Bearing;
        if (RelayActiveSlot != INDEX_NONE || RelayPreparation.Victim.Get() != &Fighter
            || RelayPreparation.Rival.Get() != Rival || RelayPreparation.Round != RelayGroupSerial
            || Now > CommitAt + .18 || !CanPrepare(Index, Rival)
            || FVector::DotProduct(Bearing, (Student - Rival->GetActorLocation()).GetSafeNormal2D()) < .94
            || FVector::DotProduct(Bearing, Rival->GetActorForwardVector()) < .98)
        {
            FinishRelayGroupThreat(Index, Now);
        }
        else if (Now >= CommitAt)
        {
            ClearRelayPreparation();
            RelayAttacker = Rival;
            RelayActiveSlot = Index;
            const uint32 Before = Rival->GetGroundSparAttackId();
            Rival->TryStrike(Index == 0 ? ERiverlightDojoStrike::LeftPunch : ERiverlightDojoStrike::RoundKick, Bearing);
            RelayScheduledAttack = Rival->GetGroundSparAttackId();
            if (RelayScheduledAttack == Before || !Rival->IsCounterStrikeActive())
            {
                FinishRelayGroupThreat(Index, Now);
            }
            else
            {
                RelayRegroup.bReturnTell = false;
            }
        }
        else if (RelayPreparation.FeintEndsAt > 0 && Now >= RelayPreparation.FeintEndsAt)
        {
            StopRelayFeintMontage();
        }
    }

    // Peers keep their flanks through preparation, contact and the recovery pause.
    int32 Lead = INDEX_NONE;
    if (!bRegrouping && RelayActiveSlot == INDEX_NONE && RelayPreparation.Slot == INDEX_NONE && Now >= RelayNextAttackTime
        && !Fighter.IsClinchBusy() && RelayGround(Fighter))
    {
        if (RelayApproaching != INDEX_NONE && Now >= RelayLeadDeadline)
        {
            RelayNextAttacker = (RelayApproaching + 1) % UE_ARRAY_COUNT(Roles);
            SetRelayGroupApproach(INDEX_NONE);
        }
        for (int32 Step = 0; Step < UE_ARRAY_COUNT(Roles); ++Step)
        {
            const int32 Index = (RelayNextAttacker + Step) % UE_ARRAY_COUNT(Roles);
            if (auto* Rival = RelayRivals[Index].Get(); IsStandingRival(Rival) && Rival->AllowsMovement()
                && RelayGround(*Rival) && !Rival->IsClinchBusy() && Rival->GetSparringOpponent() == &Fighter
                && InsideRelayRound(Rival->GetActorLocation()))
            {
                Lead = Index;
                if (RelayApproaching != Lead)
                {
                    RelayLeadDeadline = Now + 2.15;
                }
                break;
            }
        }
    }
    SetRelayGroupApproach(Lead);

    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Roles); ++Index)
    {
        auto* Rival = RelayRivals[Index].Get();
        if (!IsStandingRival(Rival) || !Rival->AllowsMovement() || !RelayGround(*Rival)
            || Index == RelayPreparation.Slot || Index == RelayActiveSlot || Fighter.IsClinchBusy())
        {
            continue;
        }
        const FVector Origin = Rival->GetActorLocation();
        const FVector Offset = Student - Origin;
        const FVector Bearing = Offset.GetSafeNormal2D();
        if (Bearing.IsNearlyZero())
        {
            continue;
        }
        Rival->SetActorRotation(Bearing.Rotation());
        const FRelayRole& Tactics = Roles[Index];
        if (bRegrouping && Now >= RelayRegroup.FallbackAt)
        {
            auto& Fallback = RelayRegroup.Fallback[Index];
            auto* Move = Rival->GetCharacterMovement();
            const bool bSeekingLane = Fallback.Direction.IsNearlyZero();
            if (bSeekingLane)
            {
                Fallback.Origin = Origin;
                Rival->ConsumeMovementInputVector();
                Move->StopMovementImmediately();
            }
            const double Remaining = 38.0 - FVector::Dist2D(Origin, Fallback.Origin);
            const double Floor = Move->CurrentFloor.HitResult.ImpactPoint.Z;
            const double Inset = Rival->GetCapsuleComponent()->GetScaledCapsuleRadius() + 6;
            const auto CanRetreatAlong = [&](const FVector& Direction)
            {
                const FVector Probe = Origin + Direction * FMath::Min(22.0, Remaining);
                FVector Midpoint, Walkable;
                return Remaining > 6 && FVector::DotProduct(Direction, -Bearing) >= .5
                    && Rival->GetSparringOpponent() == &Fighter && !Rival->IsClinchBusy()
                    && InsideRelayRound(Probe, Inset)
                    && ResolveRelayFloor(World, *Rival, FMath::Lerp(Origin, Probe, .5), Floor, Midpoint)
                    && ResolveRelayFloor(World, *Rival, Probe, Floor, Walkable)
                    && FMath::Abs(Midpoint.Z - Origin.Z) <= 5 && FMath::Abs(Walkable.Z - Origin.Z) <= 5
                    && RelayLaneClear(World, *Rival, Origin + FVector(0, 0, 2), Walkable);
            };

            bool bCanRetreat = false;
            if (bSeekingLane)
            {
                const double PreferredTurn = Tactics.SidestepDegrees < 0 ? -55.0 : 55.0;
                for (const double Turn : {0.0, PreferredTurn, -PreferredTurn})
                {
                    const FVector Direction = (-Bearing).RotateAngleAxis(Turn, FVector::UpVector);
                    if (CanRetreatAlong(Direction))
                    {
                        Fallback.Direction = Direction;
                        bCanRetreat = true;
                        break;
                    }
                }
            }
            else
            {
                bCanRetreat = CanRetreatAlong(Fallback.Direction);
            }
            if (bCanRetreat)
            {
                Rival->AddMovementInput(Fallback.Direction, Tactics.Pace, true);
            }
            else
            {
                Rival->ConsumeMovementInputVector();
                Move->StopMovementImmediately();
            }
            continue;
        }
        if (Index == Lead && CanPrepare(Index, Rival))
        {
            StopRelayMovement(*Rival);
            const double Tell = RelayRegroup.bReturnTell ? FMath::Max(.55, Tactics.Preparation) : Tactics.Preparation;
            RelayPreparation = {Index, &Fighter, Bearing, Now + Tell, Rival, RelayGroupSerial};
            if (Index == VioletSlot && !RelayRegroup.bReturnTell && Now >= VioletFeintReadyAt
                && Fighter.IsGuarding() && FVector::DotProduct(Bearing, Rival->GetActorForwardVector()) >= .98)
            {
                if (auto* Animation = Rival->GetMesh()->GetAnimInstance();
                    Animation && (!Rival->CurrentPose || !Animation->Montage_IsActive(Rival->CurrentPose)))
                {
                    auto* Sequence = LoadObject<UAnimSequence>(nullptr,
                        TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_RelayVioletKickFeint.MM_RelayVioletKickFeint"));
                    if (Sequence)
                    {
                        RelayPreparation.FeintMontage = Animation->PlaySlotAnimationAsDynamicMontage(
                            Sequence, TEXT("DefaultSlot"), .035f, .045f, 1.f);
                        if (RelayPreparation.FeintMontage.IsValid())
                        {
                            VioletFeintReadyAt = Now + VioletFeintCooldownSeconds;
                            RelayPreparation.FeintEndsAt = Now + VioletFeintSeconds;
                            RelayPreparation.CommitAt = RelayPreparation.FeintEndsAt + VioletFollowupTellSeconds;
                        }
                    }
                }
            }
            SetRelayGroupApproach(INDEX_NONE);
            continue;
        }

        if (Index == Lead)
        {
            auto* Move = Rival->GetCharacterMovement();
            FVector Desired = Student - Bearing * (Tactics.Reach - 10);
            Desired.X = FMath::Clamp(Desired.X, -560., -279.);
            Desired.Y = FMath::Clamp(Desired.Y, -332., 319.);
            const FVector Direct = (Desired - Origin).GetSafeNormal2D();
            const double DirectDistance = FVector::Dist2D(Desired, Origin);
            const double Floor = Move->CurrentFloor.HitResult.ImpactPoint.Z;
            const double Inset = Rival->GetCapsuleComponent()->GetScaledCapsuleRadius() + 6;
            const auto CanAdvance = [&](const FVector& Direction, double Distance)
            {
                const FVector Probe = Origin + Direction * Distance;
                const FVector Middle = FMath::Lerp(Origin, Probe, .5);
                FVector Walkable, MidSupport;
                return InsideRelayRound(Probe, Inset)
                    && ResolveRelayFloor(World, *Rival, Middle, Floor, MidSupport)
                    && ResolveRelayFloor(World, *Rival, Probe, Floor, Walkable)
                    && FMath::Abs(MidSupport.Z - Origin.Z) <= 5.0 && FMath::Abs(Walkable.Z - Origin.Z) <= 5.0
                    && RelayFootSupport(World, *Rival, MidSupport, Floor, Direction)
                    && RelayFootSupport(World, *Rival, Walkable, Floor, Direction)
                    && RelayLaneClear(World, *Rival, Origin + FVector(0, 0, 2), Walkable);
            };

            FVector Lane = FVector::ZeroVector;
            bRelayLeadDetouring = false;
            if (DirectDistance >= 8 && CanAdvance(Direct, FMath::Min(44., DirectDistance)))
            {
                Lane = Direct;
            }
            else
            {
                // Near the strike pocket, probe around the student when range alone did not earn a tell.
                const bool bInPocket = Offset.SizeSquared2D() >= FMath::Square(67.)
                    && Offset.SizeSquared2D() <= FMath::Square(Tactics.Reach);
                const FVector Axis = bInPocket || Direct.IsNearlyZero() ? Bearing : Direct;
                const double Side = Tactics.SidestepDegrees < 0 ? -1.0 : 1.0;
                const double Shallow = bInPocket ? 72.0 : 32.0;
                const double Steep = bInPocket ? 88.0 : 62.0;
                const double Distance = bInPocket ? 22.0 : 32.0;
                for (const double Turn : {Side * Shallow, -Side * Shallow, Side * Steep, -Side * Steep})
                {
                    const FVector Candidate = Axis.RotateAngleAxis(Turn, FVector::UpVector);
                    if (CanAdvance(Candidate, Distance))
                    {
                        Lane = Candidate;
                        bRelayLeadDetouring = true;
                        break;
                    }
                }
            }

            if (!Lane.IsNearlyZero())
            {
                RelayLeadBlockedSince = -1;
                Rival->ConsumeMovementInputVector();
                // Keep forward momentum on the validated lane and drop carry from the preceding route.
                Move->Velocity = Lane * FMath::Max(0.0, FVector::DotProduct(Move->Velocity, Lane));
                Rival->AddMovementInput(Lane, .49f, true);
            }
            else
            {
                StopRelayMovement(*Rival);
                if (RelayLeadBlockedSince < 0)
                {
                    RelayLeadBlockedSince = Now;
                }
                else if (Now - RelayLeadBlockedSince >= .48)
                {
                    RelayNextAttacker = (Index + 1) % UE_ARRAY_COUNT(Roles);
                    RelayNextAttackTime = Now + .14;
                    RelayRecovering = INDEX_NONE;
                    SetRelayGroupApproach(INDEX_NONE);
                }
            }
            continue;
        }

        const double Radius = Tactics.OrbitRadius;
        const double Angle = Tactics.SidestepDegrees;
        bool bMoving = false;
        for (const double Turn : {Angle, -Tactics.SidestepDegrees, 0.0})
        {
            FVector Desired = Student - Bearing.RotateAngleAxis(Turn, FVector::UpVector) * Radius;
            Desired.X = FMath::Clamp(Desired.X, -560., -279.);
            Desired.Y = FMath::Clamp(Desired.Y, -332., 319.);
            const FVector Direction = (Desired - Origin).GetSafeNormal2D();
            if (FVector::DistSquared2D(Desired, Origin) < FMath::Square(16.))
            {
                break;
            }
            const double ProbeDistance = FMath::Min(44., FVector::Dist2D(Desired, Origin));
            const FVector Probe = Origin + Direction * ProbeDistance;
            FVector Walkable;
            const double Floor = Rival->GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z;
            if (InsideRelayRound(Probe, 27) && ResolveRelayFloor(World, *Rival, Probe, Floor, Walkable)
                && RelayLaneClear(World, *Rival, Origin + FVector(0, 0, 2), Walkable))
            {
                Rival->AddMovementInput(Direction, Tactics.Pace, true);
                bMoving = true;
                break;
            }
        }
        if (!bMoving)
        {
            StopRelayMovement(*Rival);
        }
    }
}
