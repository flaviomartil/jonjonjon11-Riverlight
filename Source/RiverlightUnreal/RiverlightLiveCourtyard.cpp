#include "RiverlightLiveCourtyard.h"
#include "Algo/Find.h"
#include "RiverlightCyberspace.h"
#include "RiverlightCollegeMorning.h"
#include "RiverlightCourtyardCombo.h"
#include "Algo/AnyOf.h"

#include "Engine/World.h"
#include "Components/CapsuleComponent.h"
#include "Math/RotationMatrix.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "RiverlightDojoFighter.h"
#include "RiverlightDojoFlight.h"
#include "RiverlightAcademyView.h"
#include "RiverlightKineticTraversal.h"
#include "RiverlightPracticeGate.h"
#include "RiverlightVRoidAppearance.h"
#include "RiverlightWaterfrontProp.h"

const FVector ARiverlightLiveCourtyard::RelayWallRivalPost(-800, 270, 96.4);
const FName ARiverlightLiveCourtyard::RelayWallRivalTag(TEXT("RiverlightRelayWallRival"));
const FVector ARiverlightLiveCourtyard::RelayVaultRivalPost(-484, 350, 96.4);
const FName ARiverlightLiveCourtyard::RelayVaultRivalTag(TEXT("RiverlightRelayVaultRival"));

namespace
{
using EAvatar = ERiverlightVRoidCharacter;

constexpr double WalkInRangeCm = 155.0;
constexpr double StrikeTargetAlignment = 0.82;
constexpr double ComboHitWindowSeconds = 0.56;
constexpr double RetreatBoundaryCm = 235.0;
constexpr double ReturnRadiusCm = 150.0;
const FVector WaterfrontApproach[] = {{-750, -118, 0}, {-1937, -118, 0}, {-2450, -90, 0}, {-2688, 745, 0}};

struct FBoutLayout
{
    EAvatar Cast[2];
    FVector Starts[2];
    FVector Screen;
    double OpeningDelay;
    bool bLowBarrier;
    double OpeningThrowDelay;
};

bool CanAct(const ARiverlightDojoFighter& Fighter)
{
    return Fighter.AllowsMovement() && Fighter.GetCharacterMovement()->IsMovingOnGround();
}

bool HasRivalFooting(const ARiverlightDojoFighter& Fighter)
{
    const auto* Movement = Fighter.GetCharacterMovement();
    return Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor();
}

bool HasRivalStepRoom(const ARiverlightDojoFighter& Rival, const FVector& Direction)
{
    const auto* Movement = Rival.GetCharacterMovement();
    const auto* Capsule = Rival.GetCapsuleComponent();
    const FVector Origin = Capsule->GetComponentLocation();
    const FVector End = Origin + Direction * 36.0;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(SelectedRivalStep), false, &Rival);
    FCollisionResponseParams Responses;
    Capsule->InitSweepCollisionParams(Query, Responses);
    if (Rival.GetWorld()->SweepTestByChannel(Origin, End, Capsule->GetComponentQuat(),
        Capsule->GetCollisionObjectType(), Capsule->GetCollisionShape(), Query, Responses))
    {
        return false;
    }
    FFindFloorResult Floor;
    Movement->FindFloor(End, Floor, false);
    return Floor.IsWalkableFloor() && !Floor.HitResult.bStartPenetrating
        && FMath::Abs(Floor.HitResult.ImpactPoint.Z - Movement->CurrentFloor.HitResult.ImpactPoint.Z) <= 12.0;
}

FVector PlayerAttackDirection(const ARiverlightDojoFighter& Fighter, bool bUseMovement)
{
    const auto* Controller = Fighter.GetController();
    if (!Controller)
    {
        return Fighter.GetActorForwardVector().GetSafeNormal2D();
    }

    const FVector FocusBearing = Fighter.GetCourtyardFocusBearing();
    const FVector Forward = FocusBearing.IsNearlyZero()
        ? FRotator(0, Controller->GetControlRotation().Yaw, 0).Vector() : FocusBearing;
    const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
    if (bUseMovement)
    {
        const FVector Input = Forward * Controller->GetInputAxisValue(TEXT("Forward"))
            + Right * Controller->GetInputAxisValue(TEXT("Right"));
        if (Input.SizeSquared() >= FMath::Square(0.25))
        {
            return Input.GetSafeNormal2D();
        }
    }
    return Forward;
}
}

ARiverlightLiveCourtyard::ARiverlightLiveCourtyard()
{
    PrimaryActorTick.bCanEverTick = true;
}

bool ARiverlightLiveCourtyard::IsNearLiveCombatCamera(const ARiverlightDojoFighter& Fighter) const
{
    return !Bouts.IsEmpty()
        && FVector::DistSquared2D(Fighter.GetActorLocation(), Bouts[0].Center) <= FMath::Square(720.0);
}

void ARiverlightLiveCourtyard::SetWaterfrontProps(FRiverlightWaterfrontFightProps Props)
{
    Waterfront = MoveTemp(Props);
}

void ARiverlightLiveCourtyard::BeginPlay()
{
    Super::BeginPlay();
    UWorld& World = *GetWorld();
    const double Now = World.GetTimeSeconds();
    NextMovementReport = Now + 3.0;
    const FBoutLayout Layouts[] = {
        {{EAvatar::Ironreed, EAvatar::NeriPike}, {{-150, -112, 100}, {-138, 132, 100}}, {68, 8, 0}, 1.3, false, 1.3},
        {{EAvatar::Sunforge, EAvatar::CasualTeal}, {{-195, -300, 100}, {103, -300, 100}}, {275, -300, 0}, 0.45, true, 0},
        {{EAvatar::AnyaSedge, EAvatar::Nightcurrent}, {{50.6, 326, 100}, {138, 326, 100}}, {247, 326, 0}, 2.7, true, 2.7},
        {{EAvatar::Jadeguard, EAvatar::CasualBlack}, {{385, -170, 100}, {440, 142, 100}}, {489, 248, 0}, 1.1, true, 0},
    };
    for (const FBoutLayout& Layout : Layouts)
    {
        FBout& Bout = Bouts.AddDefaulted_GetRef();
        Bout.Center = (Layout.Starts[0] + Layout.Starts[1]) * 0.5;
        Bout.OpeningThrowDelay = Layout.OpeningThrowDelay;
        Bout.bSpillover = Layout.Cast[0] == EAvatar::Sunforge && Waterfront.Bench.IsValid() && Waterfront.Railing.IsValid();
        if (!Layout.Screen.IsZero())
        {
            const bool bCrossways = &Layout == &Layouts[UE_ARRAY_COUNT(Layouts) - 1];
            const FRotator Facing(0, bCrossways ? 80.0 : 0.0, 0);
            const FVector Scale = Layout.bLowBarrier ? FVector(1.0, 0.66, 0.61) : FVector::OneVector;
            const FTransform Pose(Facing, Layout.Screen, Scale);
            if (auto* Screen = World.SpawnActorDeferred<ARiverlightPracticeGate>(
                ARiverlightPracticeGate::StaticClass(), Pose, this, nullptr,
                ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
            {
                Screen->SetCourtyardProp(Layout.bLowBarrier);
                Screen->FinishSpawning(Pose);
                Bout.Screen = Screen;
            }
        }
        for (int32 Index = 0; Index < 2; ++Index)
        {
            const EAvatar Avatar = Layout.Cast[Index];
            const bool bVaultRival = bOrdinarySoloPractice && Avatar == EAvatar::CasualBlack;
            const bool bWallRival = bOrdinarySoloPractice && Avatar == EAvatar::CasualTeal;
            Bout.Starts[Index] = bVaultRival ? RelayVaultRivalPost
                : bWallRival ? RelayWallRivalPost : Layout.Starts[Index];
            const FName Id(URiverlightVRoidAppearance::GetAppearanceSlug(Avatar));
            const FRotator Facing = bVaultRival ? FRotator(0, 90, 0)
                : (Layout.Starts[1 - Index] - Layout.Starts[Index]).Rotation();
            FActorSpawnParameters Spawn;
            Spawn.Name = Id;
            Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            auto* Bot = World.SpawnActor<ARiverlightDojoFighter>(Bout.Starts[Index], Facing, Spawn);
            Bout.Fighters[Index] = Bot;
            if (!Bot)
            {
                UE_LOG(LogTemp, Error, TEXT("[RiverlightLiveCourtyard] event=spawn_failed avatar=%s"), *Id.ToString());
                continue;
            }
            Bot->GetCharacterMovement()->bRunPhysicsWithNoController = true;
            if (bVaultRival)
            {
                Bot->Tags.Add(RelayVaultRivalTag);
            }
            if (bWallRival)
            {
                Bot->Tags.Add(RelayWallRivalTag);
            }
            Bot->SetGroundSparId(Id);
            Bot->EnableLiveCourtyardCombat();
            Bot->SetPracticeGate(Bout.Screen.Get());
            auto* Appearance = URiverlightVRoidAppearance::AttachTo(*Bot, Avatar);
            Roster.Add(Appearance);
            UE_LOG(LogTemp, Display, TEXT("[RiverlightLiveCourtyard] event=spawn avatar=%s pawn_id=%u appearance=%d"),
                *Id.ToString(), Bot->GetUniqueID(), IsValid(Appearance));
        }
        ResetBout(Bout, Now, true);
        Bout.NextAction = Now + Layout.OpeningDelay;
        Bout.JumpAt = Now + 1.55 - Layout.OpeningDelay;
    }
}

void ARiverlightLiveCourtyard::BindPlayer(ARiverlightDojoFighter& Fighter)
{
    TideLampMantlePilot.Reset();
    if (Player.Get() != &Fighter)
    {
        if (SelectedRival.Pawn.IsValid() || JadeguardDefense.Rival.IsValid())
        {
            ReleasePlayerTarget();
        }
        EndTideLampRound(false);
    }
    Player = &Fighter;
    bPlayerInitialized = false;
    PreviousMorningGround.Reset();
    bMorningDoorCrossed = bMorningWalkway = bMorningArrived = false;
}

void ARiverlightLiveCourtyard::InitializePlayer(ARiverlightDojoFighter& Fighter)
{
    Fighter.SetGroundSparId(FName(TEXT("Player")));
    Fighter.EnableLiveCourtyardCombat();
    if (bOrdinarySoloPractice)
    {
        bHeavyRobot = false;
        RiverlightCyberspace::FitRobot(Fighter, bHeavyRobot);
        Fighter.EnableKineticTraversal(false);
    }
    else
    {
        LoadCollegeWardrobe(Fighter);
    }
    if (auto* Screen = Waterfront.ShorePracticeScreen.Get())
    {
        Screen->BindPilot(Fighter);
    }
    ResetPlayer(Fighter);
    bPlayerInitialized = true;
    if (bCollegeMorning)
    {
        UE_LOG(LogTemp, Display, TEXT("[RiverlightMorning] event=residence_start pawn=%s transform=%s"),
            *Fighter.GetName(), *Fighter.GetActorTransform().ToHumanReadableString());
    }
}

bool ARiverlightLiveCourtyard::TryCycleRobot(ARiverlightDojoFighter& Fighter, FString& Message)
{
    const FVector Location = Fighter.GetActorLocation();
    if (!bOrdinarySoloPractice || !bPlayerInitialized || Player.Get() != &Fighter
        || FMath::Abs(Location.X) > 620.0 || FMath::Abs(Location.Y) > 410.0)
    {
        return false;
    }
    if (!Fighter.IsCounterReady() || Fighter.IsClinchBusy() || Fighter.HasCourtyardFocus()
        || Fighter.GetVelocity().SizeSquared2D() > FMath::Square(20.0)
        || IsGuidedSparActive() || bChallengeLive)
    {
        Message = TEXT("Stand still and release focus to switch armor.");
        return true;
    }
    if (RiverlightCyberspace::FitRobot(Fighter, !bHeavyRobot))
    {
        bHeavyRobot = !bHeavyRobot;
        Message = FString::Printf(TEXT("%s armor equipped"), GetRobotName());
    }
    else
    {
        Message = TEXT("Armor fitting unavailable.");
    }
    return true;
}

void ARiverlightLiveCourtyard::ResetPlayer(ARiverlightDojoFighter& Fighter)
{
    ResetTideLampRound(Fighter);
    EndRelayGroup();
    ClearJadeguardDefense();
    bResetParkedRelayVaultRival = ParkedRelayVaultRival.IsValid();
    ResetRelayWeight();
    RelayGroupResult.Reset();
    StopGuidedSpar(TEXT("reset"));
    if (bOrdinarySoloPractice)
    {
        // Reset cancels both sides, including a committed sweep or paired grip.
        for (FBout& Bout : Bouts)
        {
            for (int32 Index = 0; Index < 2; ++Index)
            {
                if (auto* Rival = Bout.Fighters[Index].Get();
                    Rival && ParkedRelayVaultRival.Get() != Rival
                    && (Rival == PlayerTarget.Get() || Rival->GetHealth() <= 0
                        || Rival->ActorHasTag(RelayVaultRivalTag) || Rival->ActorHasTag(RelayWallRivalTag)))
                {
                    const FRotator Facing = Rival->ActorHasTag(RelayVaultRivalTag) ? FRotator(0, 90, 0)
                        : (Bout.Starts[1 - Index] - Bout.Starts[Index]).Rotation();
                    Rival->ResetDrill(Bout.Starts[Index], Facing);
                    Rival->SetClinchPractice(true);
                }
            }
        }
        ChallengeEnd.Reset();
    }
    BufferedStrike.Reset();
    ReleasePlayerTarget();
    const bool bMorningStart = bCollegeMorning && !bPlayerInitialized;
    const bool bResetInResidence = bPlayerInitialized && IsInResidence(Fighter);
    const FVector PlayerStart = bMorningStart ? RiverlightCollegeMorning::ResidenceSpawn
        : bResetInResidence ? Fighter.GetActorLocation() : FVector(-355, -112, 100);
    FRotator Facing = FRotator::ZeroRotator;
    if (!Bouts.IsEmpty())
    {
        FBout& OpeningBout = Bouts[0];
        ResetBout(OpeningBout, GetWorld()->GetTimeSeconds(), false);
        Facing = (OpeningBout.Starts[0] - PlayerStart).GetSafeNormal2D().Rotation();
    }
    if (bMorningStart || bResetInResidence)
    {
        Facing = bResetInResidence ? Fighter.GetActorRotation() : FRotator::ZeroRotator;
    }
    PreviousMorningGround.Reset();
    Fighter.ResetDrill(PlayerStart, Facing);
    if (auto* Screen = Waterfront.ShorePracticeScreen.Get(); Screen && Screen->GetIntegrity() < Screen->GetFullIntegrity())
    {
        Screen->ResetGate();
    }
    Fighter.SetFreeTraversal(true);
    Fighter.SetClinchPractice(true);
    if (auto* Controller = Cast<APlayerController>(Fighter.GetController()); Controller && !bResetInResidence)
    {
        const FRotator View(-24, Facing.Yaw, 0);
        Controller->SetControlRotation(View);
        Controller->ClientSetRotation(View);
    }
    UE_LOG(LogTemp, Display, TEXT("[RiverlightLiveCourtyard] event=player_reset health=%d position=%s"),
        Fighter.GetHealth(), *Fighter.GetActorLocation().ToCompactString());
}

int32 ARiverlightLiveCourtyard::GetVisibleRosterCount() const
{
    int32 Count = 0;
    for (const auto& Entry : Roster)
    {
        if (const auto* Appearance = Entry.Get(); Appearance && Appearance->IsShowing())
        {
            ++Count;
        }
    }
    return Count;
}

const ARiverlightDojoFighter* ARiverlightLiveCourtyard::GetPlayerTarget() const
{
    return PlayerTarget.Get();
}

void ARiverlightLiveCourtyard::InvalidateFreeStrikeInput(const ARiverlightDojoFighter& Fighter)
{
    if (Player.Get() != &Fighter || IsGuidedSparActive())
    {
        return;
    }
    BufferedStrike.Reset();
    BufferedBranchRequest.Reset();
    ConfirmedBranchAttackId = 0;
    InvalidatedBranchAttackId = Fighter.GetGroundSparAttackId();
    SelectedTaps = {};
}

void ARiverlightLiveCourtyard::RecordFighterHit(ARiverlightDojoFighter& Attacker,
    ARiverlightDojoFighter& Receiver, ERiverlightDojoStrike Strike)
{
    if (&Receiver == Player.Get())
    {
        InvalidateFreeStrikeInput(Receiver);
        BufferedStrike.Reset();
        BufferedBranchRequest.Reset();
        ConfirmedBranchAttackId = 0;
        ConfirmedStrike.Reset();
        return;
    }
    if ((Strike == ERelayStrike::RelayGroupSweep || Strike == ERelayStrike::RelayTapGroupCrossPalm)
        && &Attacker == Player.Get())
    {
        return;
    }
    if (&Attacker == Player.Get() && (&Receiver != PlayerTarget.Get() || Receiver.GetHealth() <= 0))
    {
        InvalidateFreeStrikeInput(Attacker);
    }
    if (&Attacker == Player.Get() && &Receiver == PlayerTarget.Get() && Receiver.GetHealth() > 0)
    {
        ConfirmedStrike = Strike;
        ConfirmedReceiver = &Receiver;
        ConfirmedStrikeUntil = GetWorld()->GetTimeSeconds() + ComboHitWindowSeconds;
        if (IsGuidedSparActive() && &Receiver == GuidedRival.Get())
        {
            ObserveGuidedHit(Strike);
        }
        else if (!IsGuidedSparActive() && Attacker.GetGroundSparAttackId() != InvalidatedBranchAttackId)
        {
            ERiverlightDojoStrike Previous = Strike;
            bool bCanCancel = false;
            const bool bSelectedTap = SelectedTaps.AttackId == Attacker.GetGroundSparAttackId()
                && SelectedTaps.Beat > 0 && SelectedTaps.Receiver.Get() == &Receiver && UsesSelectedRelayTaps(Attacker);
            if (Attacker.GetCourtyardBranchSource(Receiver, Previous, bCanCancel)
                && Previous == Strike && (bSelectedTap || Algo::AnyOf(CourtyardHitBranches, [Strike](const auto& Branch)
                {
                    return Branch.Previous == Strike;
                })))
            {
                ConfirmedBranchAttackId = Attacker.GetGroundSparAttackId();
                UE_LOG(LogTemp, Display, TEXT("[RiverlightAcademyBranch] event=confirmed move=%s receiver=%s attack_id=%u"),
                    CourtyardBranchMoveName(Strike), *Receiver.GetGroundSparId().ToString(), ConfirmedBranchAttackId);
            }
        }
    }
}

bool ARiverlightLiveCourtyard::IsAcademyClinchShovePractice(const ARiverlightDojoFighter& Fighter) const
{
    return bOrdinarySoloPractice && HasAuthority() && GetNetMode() == NM_Standalone
        && Player.Get() == &Fighter && !IsGuidedSparActive() && !bGuidedFormsSavePending;
}

bool ARiverlightLiveCourtyard::IsSelectedSoloClinchPair(const ARiverlightDojoFighter& Fighter) const
{
    const auto* Rival = PlayerTarget.Get();
    const auto* View = Fighter.GetAcademyView();
    return Rival && Fighter.HasAuthority() && Fighter.IsLocallyControlled()
        && (!View || (!View->IsStandingXR() && !View->IsSimulatedXR()))
        && !Fighter.bNetworkSparring && !Rival->bNetworkSparring
        && !IsTideLampEncounter(Fighter) && !IsTideLampCombatant(*Rival)
        && bChallengeLive && ChallengeEnd.IsEmpty() && IsSelectedRivalPair(*Rival, Fighter);
}

bool ARiverlightLiveCourtyard::UsesSelectedRelayTaps(const ARiverlightDojoFighter& Fighter, bool bAllowVault) const
{
    const auto* Receiver = PlayerTarget.Get();
    if (!Receiver || !Fighter.CanUseRelayTapStance(bAllowVault && bOrdinarySoloPractice && !bRelayGroupRound))
    {
        return false;
    }
    if (bRelayGroupRound)
    {
        return AllowsRelayGroupPlayerTap(Fighter, *Receiver);
    }
    return IsAcademyClinchShovePractice(Fighter) && !IsTideLampEncounter(Fighter)
        && bChallengeLive && ChallengeEnd.IsEmpty() && Receiver->GetHealth() > 0 && !Receiver->IsClinchBusy()
        && Fighter.GetSparringOpponent() == Receiver && IsLiveChallengeRival(*Receiver);
}

bool ARiverlightLiveCourtyard::IsOrdinaryPursuitPair(const ARiverlightDojoFighter& Fighter,
    const ARiverlightDojoFighter& Rival) const
{
    const auto* View = Fighter.GetAcademyView();
    return Fighter.HasAuthority() && Rival.HasAuthority() && Fighter.IsLocallyControlled()
        && !Fighter.bRival && Rival.bRival
        && Fighter.GetHealth() > 0 && Rival.GetHealth() > 0
        && !Fighter.IsClinchBusy() && !Rival.IsClinchBusy()
        && !Fighter.bSparringSuspended && !Rival.bSparringSuspended
        && (!View || (!View->IsStandingXR() && !View->IsSimulatedXR()))
        && !IsTideLampEncounter(Fighter) && !IsTideLampCombatant(Rival)
        && IsSelectedRivalPair(Rival, Fighter) && Fighter.HasCourtyardPursuit()
        && Fighter.bKineticAirCombat && Rival.bKineticAirCombat && Fighter.DojoFlight;
}

bool ARiverlightLiveCourtyard::AllowsLeverUppercut(const ARiverlightDojoFighter& Fighter,
    const ARiverlightDojoFighter& Rival) const
{
    if (!IsOrdinaryPursuitPair(Fighter, Rival) || !UsesSelectedRelayTaps(Fighter)
        || !Fighter.HasCourtyardFocus() || !Rival.IsKineticGuardResponseGrounded() || Rival.bRisingReaction)
    {
        return false;
    }
    const auto& AttackerFloor = Fighter.GetCharacterMovement()->CurrentFloor;
    const auto& RivalFloor = Rival.GetCharacterMovement()->CurrentFloor;
    return !AttackerFloor.bLineTrace && !RivalFloor.bLineTrace
        && !AttackerFloor.HitResult.bStartPenetrating && !RivalFloor.HitResult.bStartPenetrating
        && FMath::Abs(AttackerFloor.HitResult.ImpactPoint.Z - RivalFloor.HitResult.ImpactPoint.Z) <= 14.0
        && FMath::Abs(Fighter.GetActorLocation().Z - Rival.GetActorLocation().Z) <= 14.0;
}

bool ARiverlightLiveCourtyard::AllowsStandardDefense(const ARiverlightDojoFighter& Fighter,
    const ARiverlightDojoFighter& Rival) const
{
    return !bRelayGroupRound && !Fighter.bRival && Rival.bRival && UsesSelectedRelayTaps(Fighter)
        && IsSelectedRivalPair(Rival, Fighter) && HasRivalFooting(Rival);
}

void ARiverlightLiveCourtyard::StartStandardGuardReturn(ARiverlightDojoFighter& Fighter,
    const ARiverlightDojoFighter& Rival)
{
    if (CanAct(Fighter) && AllowsStandardDefense(Fighter, Rival))
    {
        RequestRelayTap(Fighter, ERelayTap::HP, (Rival.GetActorLocation() - Fighter.GetActorLocation()).GetSafeNormal2D(), true);
    }
}

bool ARiverlightLiveCourtyard::IsStandardLandingPair(const ARiverlightDojoFighter& Fighter,
    const ARiverlightDojoFighter* Receiver) const
{
    const auto IsClear = [](const ARiverlightDojoFighter& Pawn)
    {
        return Pawn.Health > 0 && !Pawn.bSparringSuspended && !Pawn.IsClinchBusy()
            && !Pawn.bGuardHeld && !Pawn.IsGuarding() && !Pawn.bEquipmentReady
            && !Pawn.HasRelayBlade() && !Pawn.HasRelayWeight()
            && !Pawn.bDojoCrouchHeld && !Pawn.IsCrouched() && Pawn.DojoCrouchAlpha <= .01f
            && !Pawn.bRisingReaction && (!Pawn.DojoFlight || !Pawn.DojoFlight->IsInFlight())
            && (!Pawn.KineticTraversal || !Pawn.KineticTraversal->OwnsMotion());
    };
    return IsValid(Receiver) && Receiver == PlayerTarget.Get() && Fighter.Opponent.Get() == Receiver
        && Receiver->Opponent.Get() == &Fighter && Receiver->HasAuthority()
        && IsSelectedSoloClinchPair(Fighter) && Fighter.IsInRelayCombatArea()
        && Fighter.RelayForm == ARiverlightDojoFighter::ERelayForm::Standard
        && !Fighter.IsProjectedAttackActive() && !Fighter.IsKineticStyleComparisonEnabled()
        && Fighter.KineticTraversal && !Fighter.KineticTraversal->UsedSurfaceThisJump()
        && IsClear(Fighter) && IsClear(*Receiver) && Receiver->IsKineticGuardResponseGrounded();
}

bool ARiverlightLiveCourtyard::RoutesStandardLandingPalm(const ARiverlightDojoFighter& Fighter) const
{
    return Player.Get() == &Fighter && Fighter.bStandardLandingPalm
        && Fighter.IsRelayJumpStrikeActive() && Fighter.ActiveStrike == ERelayStrike::RelayPalm;
}

bool ARiverlightLiveCourtyard::CanChooseStandardLandingTap(const ARiverlightDojoFighter& Fighter) const
{
    return RoutesStandardLandingPalm(Fighter) && !Fighter.bStandardLandingClosed && !Fighter.bLastBlocked
        && Fighter.GroundSparAttackId != 0
        && Fighter.bRelayNaturalJump && Fighter.GetCharacterMovement()->IsFalling()
        && Fighter.RelayLandedAt < 0
        && IsStandardLandingPair(Fighter, Fighter.GroundSparStrikeTarget.Get());
}

FString ARiverlightLiveCourtyard::GetStandardLandingPalmCue(const ARiverlightDojoFighter& Fighter) const
{
    if (CanChooseStandardLandingTap(Fighter))
    {
        return Fighter.RelayLandingBuffer ? TEXT("Landing opener queued  |  Clean Palm and grounded support required")
            : TEXT("PALM LANDING  |  J/X/Square, 5/RT/R2, 7/LB/L1 or K/RB/R1");
    }
    if (Fighter.IsCounterStrikeActive() && Fighter.GetActiveStrike() == ERelayStrike::RelayTapLandingHighPalm
        && UsesSelectedRelayTaps(Fighter))
    {
        return TEXT("LANDING HIGH PALM  |  Clean hit: HP High Hook, then HP Hammer or LK Heel Check");
    }
    return {};
}

void ARiverlightLiveCourtyard::StartSelectedRelayTap(ARiverlightDojoFighter& Fighter, ERelayTap Tap,
    ERelayStrike Move, const FVector& Direction)
{
    InvalidateFreeStrikeInput(Fighter);
    const uint32 Before = Fighter.GetGroundSparAttackId();
    ExecutePlayerStrike(Fighter, Move, Direction, true);
    const uint32 Started = Fighter.GetGroundSparAttackId();
    if (Started && Started != Before && IsRelayTapOpener(Tap, Fighter.GetActiveStrike()))
    {
        SelectedTaps.Receiver = Fighter.GroundSparStrikeTarget;
        SelectedTaps.AttackId = Started;
        SelectedTaps.Beat = 1;
        SelectedTaps.First = Tap;
        SelectedTaps.Deadline = GetWorld()->GetTimeSeconds() + 1.20;
    }
}

void ARiverlightLiveCourtyard::RequestRelayTap(ARiverlightDojoFighter& Fighter, ERelayTap Tap,
    const FVector& Direction, bool bGuardReturn, int32 StepSide)
{
    if (!UsesSelectedRelayTaps(Fighter))
    {
        return;
    }
    if (CanAct(Fighter))
    {
        auto Move = RelayTapOpeners[static_cast<uint8>(Tap)];
        const auto* Receiver = PlayerTarget.Get();
        const FVector Offset = Receiver->GetActorLocation() - Fighter.GetActorLocation();
        const FVector Bearing = Offset.GetSafeNormal2D();
        const FVector Velocity = FVector::VectorPlaneProject(Fighter.GetVelocity(), FVector::UpVector);
        const double ApproachSpeed = FVector::DotProduct(Velocity, Bearing);
        const double Gap = Offset.Size2D();
        if (bGuardReturn)
        {
            Move = ERelayStrike::RelayTapGuardReturn;
        }
        else if (Tap == ERelayTap::HP && StepSide)
        {
            Move = StepSide < 0 ? ERelayStrike::RelayTapStepHighLeft : ERelayStrike::RelayTapStepHighRight;
        }
        else if (Tap == ERelayTap::HP && Gap >= 78.0 && Gap <= 104.0 && FMath::Abs(Offset.Z) <= 20.0
            && ApproachSpeed >= 120.0 && ApproachSpeed >= .85 * Velocity.Size())
        {
            Move = ERelayStrike::RelayTapApproach;
        }
        else if (Tap == ERelayTap::HK)
        {
            // The fighter resolves the running variant against its actual movement and capsule path.
            Move = ERelayStrike::RelayTapRunningKick;
        }
        StartSelectedRelayTap(Fighter, Tap, Move,
            bRelayGroupRound || Move == ERelayStrike::RelayTapApproach ? Bearing : Direction);
    }
    else if (SelectedTaps.Beat && SelectedTaps.AttackId == Fighter.GetGroundSparAttackId()
        && (SelectedTaps.Pending.Num() < 3 - SelectedTaps.Beat
            || (!bRelayGroupRound && AllowsFourthRelayEdge(SelectedTaps.Beat, SelectedTaps.First,
                SelectedTaps.Second, SelectedTaps.Third, SelectedTaps.Pending.GetData(), SelectedTaps.Pending.Num(), Tap))))
    {
        SelectedTaps.Pending.Add(Tap);
        UpdateRelayTapChain(Fighter);
    }
}

void ARiverlightLiveCourtyard::UpdateRelayTapChain(ARiverlightDojoFighter& Fighter)
{
    if (!SelectedTaps.Beat)
    {
        return;
    }
    auto* Receiver = SelectedTaps.Receiver.Get();
    auto Previous = Fighter.GetActiveStrike();
    bool bCanCancel = false;
    if (!UsesSelectedRelayTaps(Fighter) || !Receiver || Receiver != PlayerTarget.Get()
        || SelectedTaps.AttackId != Fighter.GetGroundSparAttackId()
        || GetWorld()->GetTimeSeconds() > SelectedTaps.Deadline
        || !Fighter.GetCourtyardBranchSource(*Receiver, Previous, bCanCancel)
        || (Fighter.DidCounterStrikeLand() && ConfirmedBranchAttackId != SelectedTaps.AttackId))
    {
        InvalidateFreeStrikeInput(Fighter);
        return;
    }
    if (!bCanCancel)
    {
        return;
    }
    if (ConfirmedBranchAttackId != SelectedTaps.AttackId || ConfirmedReceiver.Get() != Receiver)
    {
        InvalidateFreeStrikeInput(Fighter);
        return;
    }
    if (SelectedTaps.Pending.IsEmpty())
    {
        return;
    }
    if (Receiver->GetGroundHitReactionRemaining() <= 0.f)
    {
        InvalidateFreeStrikeInput(Fighter);
        return;
    }
    const auto Tap = SelectedTaps.Pending[0];
    const auto* String = Algo::FindByPredicate(RelayTapStrings, [this, Tap](const FRelayTapString& Route)
    {
        if ((Route.bSoloOnly && bRelayGroupRound) || (Route.bGroupOnly && !bRelayGroupRound)
            || Route.Opener != SelectedTaps.First)
        {
            return false;
        }
        if (SelectedTaps.Beat == 1)
        {
            return Route.Second == Tap;
        }
        return Route.Second == SelectedTaps.Second && (SelectedTaps.Beat == 2
            ? Route.Third == Tap
            : Route.HasFourth() && Route.Third == SelectedTaps.Third && Route.Fourth == Tap);
    });
    const uint8 Beat = SelectedTaps.Beat;
    if (!String || (Beat == 1 ? !IsRelayTapOpener(String->Opener, Previous)
        : Previous != (Beat == 2 ? String->Link : String->ThirdMove)))
    {
        InvalidateFreeStrikeInput(Fighter);
        return;
    }

    const bool bTerminal = Beat == 3 || (Beat == 2 && !String->HasFourth());
    const uint32 Before = SelectedTaps.AttackId;
    const auto Move = Beat == 1 ? String->Link : Beat == 2 ? String->ThirdMove : String->FourthMove;
    if (Move == ERelayStrike::RelayTapLeverUppercut && !AllowsLeverUppercut(Fighter, *Receiver))
    {
        InvalidateFreeStrikeInput(Fighter);
        return;
    }
    const FVector Bearing = (Receiver->GetActorLocation() - Fighter.GetActorLocation()).GetSafeNormal2D();
    ConfirmedBranchAttackId = 0;
    Fighter.TryStrike(Move, Bearing, Receiver);
    const uint32 Started = Fighter.GetGroundSparAttackId();
    if (!Started || Started == Before || Fighter.GetActiveStrike() != Move
        || Fighter.GroundSparStrikeTarget.Get() != Receiver)
    {
        InvalidateFreeStrikeInput(Fighter);
        return;
    }
    SelectedTaps.Pending.RemoveAt(0);
    if (bTerminal)
    {
        InvalidateFreeStrikeInput(Fighter);
        return;
    }
    if (Beat == 1)
    {
        SelectedTaps.Second = Tap;
    }
    else
    {
        SelectedTaps.Third = Tap;
    }
    SelectedTaps.Beat = Beat + 1;
    SelectedTaps.AttackId = Started;
}

bool ARiverlightLiveCourtyard::IsWallKickoffPair(const ARiverlightDojoFighter& Fighter,
    const ARiverlightDojoFighter& Rival) const
{
    const auto* View = Fighter.GetAcademyView();
    return Fighter.HasAuthority() && Rival.HasAuthority() && Fighter.IsSoloRelayPractice()
        && (!View || !View->IsSimulatedXR()) && !bRelayGroupRound && !IsTideLampEncounter(Fighter)
        && Fighter.RelayForm == ARiverlightDojoFighter::ERelayForm::Standard && !Fighter.HasRelayBlade() && !Fighter.HasRelayWeight()
        && !Fighter.bEquipmentReady && Fighter.Health > 0 && Fighter.AllowsMovement() && !Fighter.IsClinchBusy()
        && IsLiveChallengeRival(Rival) && Fighter.GetSparringOpponent() == &Rival
        && Rival.ActorHasTag(RelayWallRivalTag) && Rival.Health > 0 && !Rival.IsClinchBusy()
        && HasRivalFooting(Rival)
        && FVector::DistSquared2D(Rival.GetActorLocation(), RelayWallRivalPost) <= FMath::Square(12.0);
}

void ARiverlightLiveCourtyard::RequestPlayerStrike(ARiverlightDojoFighter& Fighter, ERiverlightDojoStrike Move)
{
    if (Fighter.bStandardRetreat && Fighter.RequestRelayStepAttack(Move))
    {
        return;
    }
    const bool bDirectTap = Move == ERelayStrike::Jab || Move == ERelayStrike::ChargedPunch
        || Move == ERelayStrike::FrontKick || Move == ERelayStrike::RoundKick;
    if (bDirectTap && Fighter.IsRelayJumpStrikeActive() && Fighter.ActiveStrike == ERelayStrike::RelayHeel
        && Fighter.RelayForm == ARiverlightDojoFighter::ERelayForm::Standard && IsSelectedSoloClinchPair(Fighter))
    {
        return;
    }
    if (bDirectTap && RoutesStandardLandingPalm(Fighter))
    {
        if (!Fighter.RelayLandingBuffer && CanChooseStandardLandingTap(Fighter))
        {
            Fighter.RelayLandingBuffer = Move;
            Fighter.RelayLandingAttackId = Fighter.GroundSparAttackId;
            Fighter.RelayLandingReceiver = Fighter.GroundSparStrikeTarget;
            Fighter.RelayBufferUntil = GetWorld()->GetTimeSeconds() + .45;
        }
        return;
    }
    if (Move == ERelayStrike::ChargedPunch && Fighter.HasClinchHold() && IsSelectedSoloClinchPair(Fighter))
    {
        InvalidateFreeStrikeInput(Fighter);
        Fighter.TryRelaySideThrow(-1);
        return;
    }
    if (Fighter.KineticTraversal)
    {
        Fighter.KineticTraversal->CancelWallKickoff();
        if (Move == ERelayStrike::RoundKick && Fighter.KineticTraversal->IsOnWallRun()
            && Fighter.KineticTraversal->IsWallKickoffApproach(Fighter))
        {
            if (auto* Rival = PlayerTarget.Get(); Rival && IsWallKickoffPair(Fighter, *Rival)
                && Fighter.KineticTraversal->TryWallKickoff(Fighter, *Rival))
            {
                InvalidateFreeStrikeInput(Fighter);
            }
            return;
        }
    }
    if (Fighter.HandleStandardDefenseStrike(Move))
    {
        return;
    }
    if ((IsTideLampEncounter(Fighter) && !IsTideLampCombatant(Fighter))
        || Fighter.HasRelayWeight() || (bRelayGroupRound && !RelayGroupResult.IsEmpty() && !Fighter.IsClinchBusy()))
    {
        return;
    }
    if (Move == ERiverlightDojoStrike::Jab && Fighter.IsSoloRelayPractice() && Fighter.IsClinchBusy())
    {
        InvalidateFreeStrikeInput(Fighter);
        Fighter.TryRelaySideThrow();
        return;
    }
    if ((Move == ERiverlightDojoStrike::FrontKick || Move == ERiverlightDojoStrike::SideKick)
        && (!IsAcademyClinchShovePractice(Fighter) || Fighter.IsClinchBusy()))
    {
        return;
    }
    if (!ChallengeEnd.IsEmpty() && bChallengeLive && !Fighter.HasClinchHold())
    {
        return;
    }
    if (Move == ERiverlightDojoStrike::RoundKick && IsAcademyClinchShovePractice(Fighter) && Fighter.HasClinchHold())
    {
        InvalidateFreeStrikeInput(Fighter);
        Fighter.TryAcademyClinchShove();
        return;
    }
    if (Fighter.HasCourtyardPursuit() && Fighter.GetDojoFlight()->IsInFlight())
    {
        const auto* Receiver = Fighter.CourtyardLaunchReceiver.Get();
        if (Move == ERiverlightDojoStrike::Hook || (Move == ERiverlightDojoStrike::Jab
            && Receiver && IsOrdinaryPursuitPair(Fighter, *Receiver) && Fighter.CanKineticFollowup(ERelayStrike::AirHand)))
        {
            Fighter.TryStrike(ERiverlightDojoStrike::AirHand);
        }
        else if (Move == ERiverlightDojoStrike::RoundKick)
        {
            Fighter.TryKineticAirFinisher();
        }
        return;
    }
    if (Fighter.RequestRelayVaultAttack(Move) || Fighter.RequestRelayStepAttack(Move))
    {
        return;
    }
    const FVector Direction = PlayerAttackDirection(Fighter, true);
    if (IsAcademyClinchShovePractice(Fighter)
        && (Move == ERiverlightDojoStrike::Jab || Move == ERiverlightDojoStrike::RoundKick)
        && (Fighter.CanUseRelayJumpStrike() || Fighter.IsRelayJumpStrikeActive()))
    {
        if (!Fighter.IsRelayJumpStrikeActive())
        {
            PreparePlayerAttack(Fighter, Direction, StrikeTargetAlignment);
        }
        Fighter.RequestRelayJumpStrike(Move, Direction);
        return;
    }
    if (Fighter.HasRelayBlade() && Fighter.CanShowRelayBladeControls()
        && Fighter.GetCharacterMovement()->IsMovingOnGround()
        && (Move == ERelayStrike::Jab || Move == ERelayStrike::RoundKick || Move == ERelayStrike::ChargedPunch))
    {
        if (CanAct(Fighter))
        {
            InvalidateFreeStrikeInput(Fighter);
            PreparePlayerAttack(Fighter, Direction, StrikeTargetAlignment);
        }
        Fighter.RequestRelayBladeStrike(Move, Direction);
        return;
    }
    if (Fighter.UsesRelayForm() && (Move == ERiverlightDojoStrike::Jab || Move == ERiverlightDojoStrike::RoundKick))
    {
        if (Move == ERiverlightDojoStrike::Jab && Fighter.TryRelayGuardReturnInput())
        {
            InvalidateFreeStrikeInput(Fighter);
            return;
        }
        if (CanAct(Fighter))
        {
            InvalidateFreeStrikeInput(Fighter);
            PreparePlayerAttack(Fighter, Direction, StrikeTargetAlignment);
        }
        Fighter.RequestRelayFormStrike(Move, Direction);
        return;
    }
    if (bDirectTap && bRelayGroupRound && Fighter.CanUseRelayTapStance())
    {
        // The focused group receiver owns this press even if the move or link cannot start.
        const ERelayTap Tap = Move == ERelayStrike::Jab ? ERelayTap::LP
            : Move == ERelayStrike::ChargedPunch ? ERelayTap::HP
            : Move == ERelayStrike::FrontKick ? ERelayTap::LK : ERelayTap::HK;
        RequestRelayTap(Fighter, Tap, Direction);
        return;
    }
    if (bDirectTap && UsesSelectedRelayTaps(Fighter))
    {
        const auto* Receiver = PlayerTarget.Get();
        auto Previous = Fighter.GetActiveStrike();
        bool bCanCancel = false;
        const bool bTapTransition = SelectedTaps.Beat && SelectedTaps.Receiver.Get() == Receiver
            && SelectedTaps.AttackId == Fighter.GetGroundSparAttackId()
            && Fighter.GetCourtyardBranchSource(*Receiver, Previous, bCanCancel);
        if (!CanAct(Fighter) && !bTapTransition && IsRelayTapStrike(Previous) && Fighter.IsCounterStrikeActive())
        {
            return;
        }
        if (CanAct(Fighter) || bTapTransition)
        {
            switch (Move)
            {
                case ERiverlightDojoStrike::Jab: RequestRelayTap(Fighter, ERelayTap::LP, Direction); return;
                case ERiverlightDojoStrike::ChargedPunch: RequestRelayTap(Fighter, ERelayTap::HP, Direction); return;
                case ERiverlightDojoStrike::FrontKick: RequestRelayTap(Fighter, ERelayTap::LK, Direction); return;
                case ERiverlightDojoStrike::RoundKick: RequestRelayTap(Fighter, ERelayTap::HK, Direction); return;
                default: break;
            }
        }
    }
    if (CanAct(Fighter))
    {
        ExecutePlayerStrike(Fighter, Move, Direction);
    }
    else if (!IsGuidedSparActive())
    {
        if (!Fighter.IsCounterStrikeActive())
        {
            return;
        }
        const uint32 AttackId = Fighter.GetGroundSparAttackId();
        const auto* Edge = FindCourtyardHitBranch(Fighter.GetActiveStrike(), Move,
            ECourtyardBranchOutcome::FighterHit, bOrdinarySoloPractice);
        if (Edge)
        {
            // Classify the request before testing the receiver or cancel window.
            // A failed edge cannot become a neutral strike after recovery.
            auto* Receiver = PlayerTarget.Get();
            ERiverlightDojoStrike Previous = Edge->Previous;
            bool bCanCancel = false;
            if (!BufferedBranchRequest && AttackId != InvalidatedBranchAttackId && Receiver
                && Fighter.GetCourtyardBranchSource(*Receiver, Previous, bCanCancel, Edge->Action)
                && (ConfirmedBranchAttackId == AttackId || (!bCanCancel && !Fighter.DidCounterStrikeLand())))
            {
                BufferedStrike.Reset();
                BufferedBranchRequest = Move;
                BufferedBranchAttackId = AttackId;
                UE_LOG(LogTemp, Display, TEXT("[RiverlightAcademyBranch] event=buffered previous=%s request=%s receiver=%s attack_id=%u"),
                    CourtyardBranchMoveName(Previous), CourtyardBranchMoveName(Move),
                    *Receiver->GetGroundSparId().ToString(), BufferedBranchAttackId);
                UpdateHitBranch(Fighter);
            }
        }
        else if (!BufferedBranchRequest && Fighter.CanBufferCourtyardNeutralStrike())
        {
            BufferedStrike = Move;
            BufferedStrikeDirection = Direction;
            BufferedStrikeExpires = GetWorld()->GetTimeSeconds() + 0.30;
            UE_LOG(LogTemp, Display, TEXT("[RiverlightLiveCourtyard] event=player_strike_buffered"));
        }
    }
    else if (Fighter.IsCounterStrikeActive())
    {
        BufferedStrike = Move;
        BufferedStrikeDirection = Direction;
        const bool bGuidedLink = Move == ERiverlightDojoStrike::Jab
            && (GuidedStep == EGuidedSpar::LeftPunch || GuidedStep == EGuidedSpar::RoundKick)
            && ConfirmedStrike.IsSet() && ConfirmedReceiver == GuidedRival;
        BufferedStrikeExpires = bGuidedLink ? ConfirmedStrikeUntil : GetWorld()->GetTimeSeconds() + 0.30;
        UE_LOG(LogTemp, Display, TEXT("[RiverlightLiveCourtyard] event=player_strike_buffered"));
    }
}

void ARiverlightLiveCourtyard::UpdateHitBranch(ARiverlightDojoFighter& Fighter)
{
    if (!BufferedBranchRequest)
    {
        return;
    }
    auto* Receiver = PlayerTarget.Get();
    ERiverlightDojoStrike Previous = Fighter.GetActiveStrike();
    const auto* Edge = FindCourtyardHitBranch(Previous, *BufferedBranchRequest,
        ECourtyardBranchOutcome::FighterHit, bOrdinarySoloPractice);
    bool bCanCancel = false;
    if (IsGuidedSparActive() || !Receiver || !Edge || BufferedBranchAttackId != Fighter.GetGroundSparAttackId()
        || !Fighter.GetCourtyardBranchSource(*Receiver, Previous, bCanCancel, Edge->Action))
    {
        InvalidateFreeStrikeInput(Fighter);
        return;
    }
    if (!bCanCancel)
    {
        return;
    }
    const auto* Branch = FindCourtyardHitBranch(Previous, *BufferedBranchRequest,
        ConfirmedBranchAttackId == BufferedBranchAttackId && ConfirmedReceiver.Get() == Receiver
            ? ECourtyardBranchOutcome::FighterHit : ECourtyardBranchOutcome::Miss, bOrdinarySoloPractice);
    BufferedBranchRequest.Reset();
    ConfirmedBranchAttackId = 0;
    if (Branch)
    {
        const FVector Direction = (Receiver->GetActorLocation() - Fighter.GetActorLocation()).GetSafeNormal2D();
        Fighter.TryStrike(Branch->Action, Direction, Receiver);
    }
}

FString ARiverlightLiveCourtyard::GetHitBranchPrompt(const ARiverlightDojoFighter& Fighter) const
{
    const auto* Receiver = PlayerTarget.Get();
    ERiverlightDojoStrike Previous = ERiverlightDojoStrike::Jab;
    bool bCanCancel = false;
    if (IsGuidedSparActive() || !Receiver || ConfirmedReceiver.Get() != Receiver || BufferedBranchRequest
        || ConfirmedBranchAttackId == 0 || ConfirmedBranchAttackId != Fighter.GetGroundSparAttackId()
        || !Fighter.GetCourtyardBranchSource(*Receiver, Previous, bCanCancel))
    {
        return {};
    }
    FString Choices;
    for (const auto& Branch : CourtyardHitBranches)
    {
        if (Branch.Previous == Previous && Branch.RequiredOutcome == ECourtyardBranchOutcome::FighterHit
            && (!Branch.bOrdinarySoloOnly || bOrdinarySoloPractice) && *Branch.Choice)
        {
            if (Branch.bOrdinarySoloOnly
                && !Fighter.GetCourtyardBranchSource(*Receiver, Previous, bCanCancel, Branch.Action))
            {
                continue;
            }
            if (!Choices.IsEmpty())
            {
                Choices += TEXT("   |   ");
            }
            Choices += bOrdinarySoloPractice && Branch.Previous == ERiverlightDojoStrike::Jab
                && Branch.Request == ERiverlightDojoStrike::Jab ? TEXT("J / 4: Left punch") : Branch.Choice;
        }
    }
    return Choices;
}

void ARiverlightLiveCourtyard::TryVaultLandingStrike(ARiverlightDojoFighter& Fighter,
    ARiverlightDojoFighter& Receiver, ERiverlightDojoStrike Move, bool bSelectedTap)
{
    if (PlayerTarget.Get() == &Receiver && CanAct(Fighter) && Fighter.CanKeepRelayStepAttack(&Receiver)
        && (!bChallengeLive || ChallengeEnd.IsEmpty()))
    {
        const FVector Bearing = (Receiver.GetActorLocation() - Fighter.GetActorLocation()).GetSafeNormal2D();
        if (!bRelayGroupRound && UsesSelectedRelayTaps(Fighter))
        {
            switch (Move)
            {
                case ERelayStrike::Jab: RequestRelayTap(Fighter, ERelayTap::LP, Bearing); return;
                case ERelayStrike::ChargedPunch: RequestRelayTap(Fighter, ERelayTap::HP, Bearing); return;
                case ERelayStrike::FrontKick: RequestRelayTap(Fighter, ERelayTap::LK, Bearing); return;
                case ERelayStrike::RoundKick: RequestRelayTap(Fighter, ERelayTap::HK, Bearing); return;
                default: return;
            }
        }
        if (!bSelectedTap && (Move == ERelayStrike::Jab || Move == ERelayStrike::RoundKick))
        {
            ExecutePlayerStrike(Fighter, Move, Bearing, true);
        }
    }
}

void ARiverlightLiveCourtyard::ExecutePlayerStrike(ARiverlightDojoFighter& Fighter, ERiverlightDojoStrike Move,
    const FVector& Direction, bool bKeepTarget)
{
    BufferedStrike.Reset();
    const auto* PreviousTarget = PlayerTarget.Get();
    if (bKeepTarget)
    {
        PlayerEngagedUntil = GetWorld()->GetTimeSeconds() + 4.5;
    }
    else
    {
        PreparePlayerAttack(Fighter, Direction, StrikeTargetAlignment);
    }
    if (Move == ERiverlightDojoStrike::RisingHand && Fighter.HasCourtyardPursuit()
        && PlayerTarget.IsValid() && PreviousTarget != PlayerTarget.Get())
    {
        // A newly engaged partner needs time to recognize the opener. Existing guard still resolves at contact.
        for (FBout& Bout : Bouts)
        {
            if (Bout.Fighters[0] == PlayerTarget || Bout.Fighters[1] == PlayerTarget)
            {
                Bout.NextAction = FMath::Max(Bout.NextAction, GetWorld()->GetTimeSeconds() + 0.38);
                break;
            }
        }
    }
    BufferedBranchRequest.Reset();
    ConfirmedBranchAttackId = 0;
    const ERiverlightDojoStrike Followup = IsGuidedSparActive() && ConfirmedStrike.IsSet()
        ? ResolveRiverlightGuidedFollowup(ConfirmedStrike.GetValue(), Move,
            ConfirmedReceiver.IsValid() && ConfirmedReceiver == PlayerTarget
                && GetWorld()->GetTimeSeconds() <= ConfirmedStrikeUntil)
        : Move;
    if (Followup != Move)
    {
        UE_LOG(LogTemp, Display, TEXT("[RiverlightLiveCourtyard] event=combo_followup move=%s receiver=%s"),
            Followup == ERiverlightDojoStrike::LeftPunch ? TEXT("left_punch") : TEXT("round_kick"),
            *ConfirmedReceiver->GetGroundSparId().ToString());
    }
    bGuidedComboLink = IsGuidedSparActive() && Followup != Move;
    if (bGuidedComboLink)
    {
        GuidedLinkDeadline = GetWorld()->GetTimeSeconds() + 0.50;
    }
    ConfirmedStrike.Reset();
    Fighter.TryStrike(Followup, Direction);
}

void ARiverlightLiveCourtyard::PreparePlayerAttack(ARiverlightDojoFighter& Fighter)
{
    PreparePlayerAttack(Fighter, PlayerAttackDirection(Fighter, false), 0.25);
}

void ARiverlightLiveCourtyard::PreparePlayerAttack(ARiverlightDojoFighter& Fighter,
    const FVector& Direction, double MinimumAlignment)
{
    if (Fighter.IsClinchBusy() || !Fighter.AllowsMovement())
    {
        return;
    }

    if (bRelayGroupRound || IsGuidedSparActive() || bChallengeLive || Fighter.HasCourtyardFocus())
    {
        PlayerEngagedUntil = GetWorld()->GetTimeSeconds() + 4.5;
        return;
    }

    const FVector Origin = Fighter.GetActorLocation();
    double ClosestScreen = 220.0;
    auto* Target = FindPracticeTarget(Fighter, Direction, MinimumAlignment, false);
    ARiverlightPracticeGate* Screen = nullptr;
    const auto ConsiderScreen = [&](ARiverlightPracticeGate* Panel)
    {
        if (Panel && !Panel->IsOpen())
        {
            const FVector Offset = Panel->GetActorLocation() - Origin;
            const double Local = Offset.Size2D();
            if (Local < ClosestScreen && FVector::DotProduct(Direction, Offset.GetSafeNormal2D()) > 0.35)
            {
                ClosestScreen = Local;
                Screen = Panel;
            }
        }
    };
    for (FBout& Bout : Bouts)
    {
        ConsiderScreen(Bout.Screen.Get());
    }
    ConsiderScreen(Waterfront.ShorePracticeScreen.Get());

    if (Target != PlayerTarget.Get())
    {
        ReleasePlayerTarget();
        PlayerTarget = Target;
        if (Target)
        {
            Target->SetOpponent(&Fighter, true);
            Target->SetGuard(false);
            Fighter.SetOpponent(Target, false);
            UE_LOG(LogTemp, Display, TEXT("[RiverlightLiveCourtyard] event=player_engage avatar=%s separation_cm=%.1f"),
                *Target->GetGroundSparId().ToString(), FVector::Dist2D(Origin, Target->GetActorLocation()));
        }
    }
    PlayerEngagedUntil = GetWorld()->GetTimeSeconds() + 4.5;
    Fighter.SetPracticeGate(Screen);
}

ARiverlightDojoFighter* ARiverlightLiveCourtyard::FindPracticeTarget(const ARiverlightDojoFighter& Fighter,
    const FVector& Direction, double MinimumAlignment, bool bChallenge) const
{
    const FVector Origin = Fighter.GetActorLocation();
    const bool bNorthVaultChallenge = bChallenge && bOrdinarySoloPractice && !bRelayGroupRound
        && FMath::Abs(Origin.X - RelayVaultRivalPost.X) <= 38.0 && Origin.Y >= 602.0 && Origin.Y <= 672.0;
    const bool bEastWallChallenge = bChallenge && bOrdinarySoloPractice && !bRelayGroupRound && HasAuthority()
        && Origin.X >= -850.0 && Origin.X <= -670.0 && Origin.Y >= 415.0 && Origin.Y <= 545.0;
    double BestScore = TNumericLimits<double>::Max();
    ARiverlightDojoFighter* Target = nullptr;
    for (const FBout& Bout : Bouts)
    {
        for (const auto& Entry : Bout.Fighters)
        {
            auto* Bot = Entry.Get();
            if (!Bot || Bot->GetHealth() <= 0 || Bot->IsClinchBusy()
                || (bChallenge && (!CanAct(*Bot) || !Bot->GetCharacterMovement()->CurrentFloor.IsWalkableFloor())))
            {
                continue;
            }
            const FVector Offset = Bot->GetActorLocation() - Origin;
            const double Alignment = FVector::DotProduct(Direction, Offset.GetSafeNormal2D());
            const double Score = Offset.Size2D() + (1.0 - Alignment) * 85.0;
            const bool bPostedVaultRival = bNorthVaultChallenge && Alignment >= .80
                && Bot->ActorHasTag(RelayVaultRivalTag)
                && FVector::DistSquared2D(Bot->GetActorLocation(), RelayVaultRivalPost) <= FMath::Square(12.0);
            const bool bPostedWallRival = bEastWallChallenge && Alignment >= .80
                && Bot->ActorHasTag(RelayWallRivalTag)
                && FVector::DistSquared2D(Bot->GetActorLocation(), RelayWallRivalPost) <= FMath::Square(12.0);
            const double ScoreCap = bPostedVaultRival ? 335.0 : bPostedWallRival ? 330.0 : 260.0;
            if (FMath::Abs(Offset.Z) < 90.0 && Alignment > MinimumAlignment && Score < FMath::Min(ScoreCap, BestScore))
            {
                BestScore = Score;
                Target = Bot;
            }
        }
    }
    return Target;
}

bool ARiverlightLiveCourtyard::HandleChallengeFocus(ARiverlightDojoFighter& Fighter)
{
    if (!bOrdinarySoloPractice || IsGuidedSparActive())
    {
        return false;
    }
    if (bRelayGroupRound)
    {
        return CycleRelayGroupFocus(Fighter);
    }
    RelayGroupResult.Reset();
    const double Now = GetWorld()->GetTimeSeconds();
    if (bChallengeLive)
    {
        if (ChallengeEnd.IsEmpty())
        {
            ChallengeEnd = TEXT("Round ended");
            InvalidateFreeStrikeInput(Fighter);
        }
        UpdateChallenge(Fighter, Now);
        return true;
    }
    if (!CanAct(Fighter) || !Fighter.GetCharacterMovement()->CurrentFloor.IsWalkableFloor()
        || FVector::DistSquared2D(Fighter.GetActorLocation(), FVector(-150, -112, 100)) > FMath::Square(850.0))
    {
        return true;
    }
    auto* Rival = FindPracticeTarget(Fighter, PlayerAttackDirection(Fighter, false), 0.25, true);
    if (!Rival)
    {
        ChallengeEnd = TEXT("Face a nearby resident to challenge");
        return true;
    }

    ReleasePlayerTarget();
    PlayerTarget = Rival;
    Rival->SetOpponent(&Fighter, true);
    Fighter.SetOpponent(Rival, false);
    Fighter.SetPracticeGate(nullptr);
    Fighter.ToggleCourtyardFocus();
    bChallengeLive = true;
    ChallengeEnd.Reset();
    NextChallengeAction = Now + 2.0;
    UE_LOG(LogTemp, Display, TEXT("[RiverlightAcademyMatch] event=start opponent=%s player_id=%u rival_id=%u time=%.3f"),
        *Rival->GetGroundSparId().ToString(), Fighter.GetUniqueID(), Rival->GetUniqueID(), Now);
    return true;
}

bool ARiverlightLiveCourtyard::IsLiveChallengeRival(const ARiverlightDojoFighter& Fighter) const
{
    if (bRelayGroupRound)
    {
        return RelayGroupResult.IsEmpty() && RelayAttacker.Get() == &Fighter
            && Player.IsValid() && Fighter.GetSparringOpponent() == Player.Get();
    }
    if (TideLampState == ETideLampState::Engaged && (!Player.IsValid() || !IsTideLampCombatant(*Player)))
    {
        return false;
    }
    return bChallengeLive && ChallengeEnd.IsEmpty() && PlayerTarget.Get() == &Fighter
        && Player.IsValid() && Fighter.GetSparringOpponent() == Player.Get();
}

bool ARiverlightLiveCourtyard::IsSelectedRivalPair(const ARiverlightDojoFighter& Rival,
    const ARiverlightDojoFighter& Student) const
{
    const auto* Driver = Cast<ARiverlightPlayerController>(Student.GetController());
    return IsAcademyClinchShovePractice(Student) && Driver && Driver->IsLocalController() && !Driver->IsStandingAcademyXR()
        && !bRelayGroupRound && TideLampState != ETideLampState::Engaged
        && IsLiveChallengeRival(Rival) && Student.GetSparringOpponent() == &Rival;
}

bool ARiverlightLiveCourtyard::AllowsSelectedRivalStrike(const ARiverlightDojoFighter& Rival,
    const ARiverlightDojoFighter* Receiver, ERiverlightDojoStrike Strike) const
{
    if (Strike == ERiverlightDojoStrike::IronreedLowStepKick)
    {
        return AllowsIronreedLink(Rival, Receiver, false);
    }
    if (!IsValid(Receiver) || SelectedRival.Pawn.Get() != &Rival || !IsSelectedRivalPair(Rival, *Receiver)
        || Rival.GetHealth() <= 0 || Receiver->GetHealth() <= 0 || Rival.IsClinchBusy() || Receiver->IsClinchBusy()
        || !HasRivalFooting(Rival) || !HasRivalFooting(*Receiver))
    {
        return false;
    }
    const FName Id = Rival.GetGroundSparId();
    return (Strike == ERiverlightDojoStrike::NeriRangeCheck && Id == FName(URiverlightVRoidAppearance::GetAppearanceSlug(EAvatar::NeriPike)))
        || (Strike == ERiverlightDojoStrike::IronreedPlantedHand && Id == FName(URiverlightVRoidAppearance::GetAppearanceSlug(EAvatar::Ironreed)));
}

bool ARiverlightLiveCourtyard::AllowsIronreedLink(const ARiverlightDojoFighter& Rival,
    const ARiverlightDojoFighter* Student, bool bStarting) const
{
    const auto& State = SelectedRival;
    if (!IsValid(Student) || State.IronreedStudent.Get() != Student || !State.IronreedOpener
        || !IsSelectedSoloClinchPair(*Student)
        || !AllowsSelectedRivalStrike(Rival, Student, ERiverlightDojoStrike::IronreedPlantedHand)
        || Rival.GroundSparStrikeTarget.Get() != Student || Rival.Phase != ARiverlightDojoFighter::EPhase::Striking
        || Student->GroundSparLastAttackerId != Rival.GroundSparId
        || Student->GroundSparReceivedAttackId != State.IronreedOpener
        || Student->HasRelayBlade() || Student->HasRelayWeight() || Rival.HasRelayBlade() || Rival.HasRelayWeight()
        || Student->bSparringSuspended || Rival.bSparringSuspended)
    {
        return false;
    }
    const FVector Offset = Student->GetActorLocation() - Rival.GetActorLocation();
    const double Gap = Offset.Size2D();
    if (FMath::Abs(Offset.Z) > 22.0 || Gap < 74.0 || Gap > 128.0
        || FVector::DotProduct(Offset.GetSafeNormal2D(), Rival.GetActorForwardVector()) < .978)
    {
        return false;
    }
    if (bStarting)
    {
        if (State.IronreedKick || Rival.ActiveStrike != ERiverlightDojoStrike::IronreedPlantedHand
            || Rival.GroundSparAttackId != State.IronreedOpener || !Rival.bStrikeLanded || Rival.bLastBlocked
            || Rival.PhaseSeconds < .465f || Rival.PhaseSeconds > .515f
            || Student->GetGroundHitReactionRemaining() <= 0.f)
        {
            return false;
        }
        FCollisionQueryParams Query(SCENE_QUERY_STAT(IronreedLinkLane), false, &Rival);
        Query.AddIgnoredActor(Student);
        return !GetWorld()->LineTraceTestByChannel(Rival.GetActorLocation(), Student->GetActorLocation(), ECC_Visibility, Query)
            && !GetWorld()->SweepTestByObjectType(Rival.GetActorLocation(), Student->GetActorLocation(), FQuat::Identity,
                FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(14.f), Query);
    }
    // The student can recover and defend before contact. Keep the same native hit identity.
    return State.IronreedKick != 0 && Rival.ActiveStrike == ERiverlightDojoStrike::IronreedLowStepKick
        && Rival.GroundSparAttackId == State.IronreedKick
        && Rival.CourtyardBranchPreviousAttackId == State.IronreedOpener;
}

bool ARiverlightLiveCourtyard::IsJadeguardBladePair(const ARiverlightDojoFighter& Rival,
    const ARiverlightDojoFighter& Student) const
{
    return Rival.GetGroundSparId() == FName(URiverlightVRoidAppearance::GetAppearanceSlug(EAvatar::Jadeguard))
        && Player.Get() == &Student && PlayerTarget.Get() == &Rival
        && Student.HasAuthority() && Rival.HasAuthority() && IsSelectedRivalPair(Rival, Student)
        && Student.CanShowRelayBladeControls() && Student.IsInRelayCombatArea()
        && Student.HasRelayBlade() && !Rival.HasRelayBlade()
        && !Student.bNetworkSparring && !Rival.bNetworkSparring
        && !IsTideLampEncounter(Student) && !IsTideLampCombatant(Rival)
        && Student.GetHealth() > 0 && Rival.GetHealth() > 0
        && !Student.IsClinchBusy() && !Rival.IsClinchBusy()
        && !Student.bSparringSuspended && !Rival.bSparringSuspended
        && (!Student.GetDojoFlight() || !Student.GetDojoFlight()->IsInFlight())
        && (!Rival.GetDojoFlight() || !Rival.GetDojoFlight()->IsInFlight())
        && HasRivalFooting(Student) && HasRivalFooting(Rival)
        && FMath::Abs(Student.GetActorLocation().Z - Rival.GetActorLocation().Z) <= 22.0;
}

bool ARiverlightLiveCourtyard::OwnsJadeguardGuard(const ARiverlightDojoFighter& Rival) const
{
    return JadeguardDefense.Rival.Get() == &Rival && JadeguardDefense.GuardRevision.IsSet()
        && JadeguardDefense.GuardRevision.GetValue() == Rival.GuardRevision && Rival.bGuardHeld;
}

void ARiverlightLiveCourtyard::DropJadeguardGuard()
{
    if (auto* Rival = JadeguardDefense.Rival.Get(); Rival && OwnsJadeguardGuard(*Rival))
    {
        Rival->SetGuard(false);
        if (OwnsJadeguardGuard(*Rival))
        {
            // Flight and suspension can reject SetGuard. Release the input latch without touching their pose.
            Rival->bGuardHeld = false;
            ++Rival->GuardRevision;
        }
    }
    JadeguardDefense.GuardRevision.Reset();
}

void ARiverlightLiveCourtyard::ClearJadeguardDefense()
{
    DropJadeguardGuard();
    JadeguardDefense = {};
}

void ARiverlightLiveCourtyard::ObserveJadeguardContact(const ARiverlightDojoFighter& Striker,
    ARiverlightDojoFighter& Receiver, ERiverlightDojoStrike Strike, bool bBlocked)
{
    auto& Defense = JadeguardDefense;
    if (Defense.Rival.Get() != &Receiver || Defense.Beat == EJadeguardBeat::Idle)
    {
        return;
    }
    if (Defense.Beat == EJadeguardBeat::Guard && bBlocked && Defense.Student.Get() == &Striker
        && OwnsJadeguardGuard(Receiver) && IsJadeguardBladePair(Receiver, Striker))
    {
        if (Strike == ERiverlightDojoStrike::RelayBladeOverhead && Receiver.bRelayOverheadGuardRecoil)
        {
            DropJadeguardGuard();
            Defense.Beat = EJadeguardBeat::Recover;
            return;
        }
        if (Strike == ERiverlightDojoStrike::RelayBladeQuick || Strike == ERiverlightDojoStrike::RelayBladeReturn)
        {
            return;
        }
    }
    // Clean hits and unrelated contacts interrupt the beat without changing the native response.
    const double NextPlantAt = Defense.NextPlantAt;
    ClearJadeguardDefense();
    Defense.NextPlantAt = NextPlantAt;
}

bool ARiverlightLiveCourtyard::UpdateJadeguardDefense(ARiverlightDojoFighter& Rival,
    const ARiverlightDojoFighter& Student, const FVector& Bearing, double Gap, double Now)
{
    using EPhase = ARiverlightDojoFighter::EPhase;
    auto& Defense = JadeguardDefense;
    if (!IsJadeguardBladePair(Rival, Student)
        || (Defense.Beat != EJadeguardBeat::Idle && (Defense.Rival.Get() != &Rival || Defense.Student.Get() != &Student
            || (Student.Phase != EPhase::Ready && Student.Phase != EPhase::Striking))))
    {
        ClearJadeguardDefense();
        return false;
    }

    if (Defense.Beat == EJadeguardBeat::Idle)
    {
        if (Now < NextChallengeAction || Now < Defense.NextPlantAt || Gap < 102.0 || Gap > 118.0
            || !CanAct(Rival) || !CanAct(Student))
        {
            return false;
        }
        Defense.Rival = &Rival;
        Defense.Student = &Student;
        Defense.Beat = EJadeguardBeat::Plant;
        Defense.BeatUntil = Now + .20;
        Defense.NextPlantAt = Now + 3.2;
        Rival.ConsumeMovementInputVector();
        Rival.GetCharacterMovement()->StopMovementImmediately();
    }
    if (Defense.Beat == EJadeguardBeat::Plant)
    {
        if (!CanAct(Rival))
        {
            ClearJadeguardDefense();
            return false;
        }
        Rival.ConsumeMovementInputVector();
        if (Now < Defense.BeatUntil)
        {
            return true;
        }
        Rival.SetActorRotation(Bearing.Rotation());
        Rival.SetGuard(true);
        if (!Rival.IsGuarding())
        {
            ClearJadeguardDefense();
            return false;
        }
        Defense.GuardRevision = Rival.GuardRevision;
        Defense.Beat = EJadeguardBeat::Guard;
        Defense.BeatUntil = Now + .80;
    }
    if (Defense.Beat == EJadeguardBeat::Guard)
    {
        const bool bGuardReaction = Rival.Phase == EPhase::Reacting
            && Rival.ResponseKind == ARiverlightDojoFighter::EResponseKind::Guard;
        if (!OwnsJadeguardGuard(Rival) || (!Rival.IsGuarding() && !bGuardReaction))
        {
            ClearJadeguardDefense();
            return false;
        }
        Rival.ConsumeMovementInputVector();
        if (Now < Defense.BeatUntil)
        {
            return true;
        }
        DropJadeguardGuard();
        Defense.Beat = EJadeguardBeat::Recover;
    }
    if (Defense.Beat == EJadeguardBeat::Recover)
    {
        if (Rival.Phase == EPhase::Reacting && Rival.ResponseKind == ARiverlightDojoFighter::EResponseKind::Guard)
        {
            return true;
        }
        if (!CanAct(Rival))
        {
            ClearJadeguardDefense();
            return false;
        }
        Defense.Beat = EJadeguardBeat::Open;
        Defense.BeatUntil = Now + .40;
    }
    if (CanAct(Rival) && Now < Defense.BeatUntil)
    {
        return true;
    }
    ClearJadeguardDefense();
    Defense.NextPlantAt = Now + 3.2;
    return false;
}

FString ARiverlightLiveCourtyard::GetChallengeStatus() const
{
    if (!bOrdinarySoloPractice || IsGuidedSparActive())
    {
        return {};
    }
    if (bRelayGroupRound || (!RelayGroupResult.IsEmpty()
        && (GetWorld()->GetTimeSeconds() < RelayResultUntil || (Player.IsValid() && Player->GetHealth() <= 0))))
    {
        return GetRelayGroupStatus();
    }
    const auto* Rival = PlayerTarget.Get();
    if (!bChallengeLive || !Rival)
    {
        return ChallengeEnd.IsEmpty() ? TEXT("Free practice") : ChallengeEnd;
    }
    const TCHAR* StrikeCue = Rival->GetGroundStrikePhaseCue();
    const TCHAR* State = !ChallengeEnd.IsEmpty() ? TEXT("Finishing")
        : Rival->IsClinchBusy() ? TEXT("Clinch")
        : StrikeCue ? StrikeCue
        : !CanAct(*Rival) ? TEXT("Recovering")
        : GetWorld()->GetTimeSeconds() < NextChallengeAction ? TEXT("Your opening") : TEXT("Live");
    const TCHAR* Style = TEXT("");
    if (SelectedRival.Pawn.Get() == Rival && ChallengeEnd.IsEmpty())
    {
        const double Now = GetWorld()->GetTimeSeconds();
        const bool bNeri = Rival->GetGroundSparId() == FName(URiverlightVRoidAppearance::GetAppearanceSlug(EAvatar::NeriPike));
        Style = bNeri ? TEXT("Kick check  |  ") : TEXT("Close pressure  |  ");
        if (CanAct(*Rival) && Player.IsValid() && !Player->IsClinchBusy())
        {
            if (SelectedRival.PunishAt > 0)
            {
                State = TEXT("Planting");
            }
            else if (Now < SelectedRival.RetreatUntil)
            {
                State = TEXT("Backing out");
            }
            else if (Now < SelectedRival.AngleUntil)
            {
                State = TEXT("Angled entry");
            }
        }
    }
    return FString::Printf(TEXT("%s  %d HP  |  %s%s"),
        *FName::NameToDisplayString(Rival->GetGroundSparId().ToString(), false), Rival->GetHealth(), Style, State);
}

const TCHAR* ARiverlightLiveCourtyard::GetJadeguardDefenseCue() const
{
    const auto* Rival = JadeguardDefense.Rival.Get();
    const auto* Student = JadeguardDefense.Student.Get();
    if (!Rival || !Student || !IsJadeguardBladePair(*Rival, *Student))
    {
        return nullptr;
    }
    switch (JadeguardDefense.Beat)
    {
    case EJadeguardBeat::Plant: return TEXT("Jadeguard planting");
    case EJadeguardBeat::Guard: return Rival->IsGuarding() ? TEXT("Jadeguard guarding") : TEXT("Jadeguard block recoil");
    case EJadeguardBeat::Recover: return TEXT("Jadeguard guard released");
    case EJadeguardBeat::Open: return TEXT("Jadeguard exposed");
    default: return nullptr;
    }
}

void ARiverlightLiveCourtyard::UpdateChallenge(ARiverlightDojoFighter& Student, double Now)
{
    const bool bService = IsTideLampEncounter(Student);
    if (bService && !CheckTideLampRound(Student))
    {
        return;
    }
    auto* Rival = PlayerTarget.Get();
    if (!Rival)
    {
        ChallengeEnd = TEXT("Round ended");
        ReleasePlayerTarget();
        return;
    }
    const FName Id = Rival->GetGroundSparId();
    const bool bNeri = Id == FName(URiverlightVRoidAppearance::GetAppearanceSlug(EAvatar::NeriPike));
    const auto* Driver = Cast<ARiverlightPlayerController>(Student.GetController());
    bool bStyled = !bService && (bNeri || Id == FName(URiverlightVRoidAppearance::GetAppearanceSlug(EAvatar::Ironreed)));
    if (bStyled && Driver && Driver->IsStandingAcademyXR() && !SelectedRival.Pawn.IsValid())
    {
        // Standing XR retains the general challenge policy.
        bStyled = false;
    }
    if (bStyled && ChallengeEnd.IsEmpty() && !IsSelectedRivalPair(*Rival, Student))
    {
        ChallengeEnd = TEXT("Round ended");
        ReleasePlayerTarget();
        return;
    }
    const FVector Offset = Student.GetActorLocation() - Rival->GetActorLocation();
    const double Gap = Offset.Size2D();
    if (!bService && ChallengeEnd.IsEmpty())
    {
        if (Student.GetHealth() <= 0 || Rival->GetHealth() <= 0)
        {
            ChallengeEnd = Student.GetHealth() <= 0 ? TEXT("Round lost  |  R Reset") : TEXT("Round won");
        }
        else if (Gap > 360.0 || FMath::Abs(Offset.Z) > 260.0)
        {
            ChallengeEnd = TEXT("Left the round");
        }
    }
    if (!ChallengeEnd.IsEmpty())
    {
        ClearJadeguardDefense();
        ClearSelectedRival();
        InvalidateFreeStrikeInput(Student);
        Student.CourtyardLaunchReceiver.Reset();
        Student.BufferedKineticAirStrike.Reset();
        if (!Student.IsCounterStrikeActive() && !Rival->IsCounterStrikeActive()
            && !Student.IsClinchBusy() && !Rival->IsClinchBusy()
            && (!Student.GetDojoFlight() || !Student.GetDojoFlight()->IsInFlight()))
        {
            UE_LOG(LogTemp, Display, TEXT("[RiverlightAcademyMatch] event=end opponent=%s result=\"%s\" time=%.3f"),
                *Rival->GetGroundSparId().ToString(), *ChallengeEnd, Now);
            ReleasePlayerTarget();
        }
        return;
    }

    if (UpdateJadeguardDefense(*Rival, Student, Offset.GetSafeNormal2D(), Gap, Now))
    {
        return;
    }
    if (bService)
    {
        if (bTideLampGuard && Now >= NextChallengeAction - 0.25)
        {
            Rival->SetGuard(false);
            bTideLampGuard = false;
        }
        // Stay on the service apron. The console and through route stay outside the machine's reach.
        if (!IsTideLampCombatant(Student))
        {
            Rival->ConsumeMovementInputVector();
            Rival->GetCharacterMovement()->StopMovementImmediately();
            return;
        }
    }
    // Leave the hurdle lane open while the student lines up and crosses. Resume normal challenge AI on the mat.
    const FVector StudentPosition = Student.GetActorLocation();
    const bool bWallLineup = StudentPosition.X >= -920.0 && StudentPosition.X <= -670.0
        && StudentPosition.Y >= 415.0 && StudentPosition.Y <= 590.0
        && (HasRivalFooting(Student) || (Student.KineticTraversal
            && Student.KineticTraversal->IsWallKickoffApproach(Student)));
    if (IsWallKickoffPair(Student, *Rival) && (bWallLineup || (Student.KineticTraversal
        && Student.KineticTraversal->HasWallKickoffFor(*Rival))))
    {
        NextChallengeAction = FMath::Max(NextChallengeAction, Now + .42);
        Rival->ConsumeMovementInputVector();
        Rival->GetCharacterMovement()->StopMovementImmediately();
        Rival->SetActorRotation(Offset.GetSafeNormal2D().Rotation());
        return;
    }
    if (!bService && Rival->ActorHasTag(RelayVaultRivalTag)
        && FVector::DistSquared2D(Rival->GetActorLocation(), RelayVaultRivalPost) <= FMath::Square(12.0)
        && FMath::Abs(StudentPosition.X - RelayVaultRivalPost.X) <= 52.0
        && (StudentPosition.Y >= 567.0 || (Student.KineticTraversal && Student.KineticTraversal->IsVaulting())))
    {
        NextChallengeAction = FMath::Max(NextChallengeAction, Now + .40);
        if (CanAct(*Rival))
        {
            Rival->SetActorRotation(Offset.GetSafeNormal2D().Rotation());
        }
        return;
    }
    if (bStyled)
    {
        if (Rival->IsClinchBusy() || Student.IsClinchBusy())
        {
            ClearSelectedRival();
            NextChallengeAction = Now + .25;
            return;
        }
        if (SelectedRival.Pawn.Get() != Rival)
        {
            ClearSelectedRival();
            SelectedRival.Pawn = Rival;
        }
        if (HasRivalFooting(*Rival) && HasRivalFooting(Student) && FMath::Abs(Offset.Z) <= 22.0)
        {
            UpdateSelectedRival(*Rival, Student, Offset.GetSafeNormal2D(), Gap, Now, bNeri);
        }
        else
        {
            ClearSelectedRival();
        }
        return;
    }
    if (Now < NextChallengeAction || !CanAct(*Rival) || Student.IsClinchBusy()
        || !Student.GetCharacterMovement()->IsMovingOnGround()
        || !Rival->GetCharacterMovement()->CurrentFloor.IsWalkableFloor()
        || FMath::Abs(Offset.Z) > 45.0)
    {
        return;
    }
    const FVector Bearing = Offset.GetSafeNormal2D();
    const double ApproachGap = IsJadeguardBladePair(*Rival, Student)
        && Now >= JadeguardDefense.NextPlantAt && CanAct(Student) ? 118.0 : 122.0;
    if (Gap > ApproachGap)
    {
        FVector Approach = Bearing;
        if (bService)
        {
            const FVector Goal(FMath::Clamp(Student.GetActorLocation().X, -3400., -3120.),
                FMath::Clamp(Student.GetActorLocation().Y, 625., 910.), Rival->GetActorLocation().Z);
            Approach = (Goal - Rival->GetActorLocation()).GetClampedToMaxSize(50.0) / 50.0;
        }
        Rival->AddMovementInput(Approach, 0.43f, true);
        return;
    }

    // A ready rival checks a retreating player with the longer strike even at hand range.
    const bool bCheckRetreat = !bService && UsesSelectedRelayTaps(Student) && Gap >= 80.0
        && FVector::DotProduct(Student.GetVelocity(), Bearing) > 90.0;
    const auto Move = Gap <= 92.0 && !bCheckRetreat ? ERiverlightDojoStrike::LeftPunch : ERiverlightDojoStrike::RoundKick;
    Rival->SetActorRotation(Bearing.Rotation());
    if (bService && Student.IsCounterStrikeActive() && Gap <= 109.0)
    {
        Rival->SetGuard(true);
        bTideLampGuard = true;
        NextChallengeAction = Now + 0.65;
        return;
    }
    const uint32 Before = Rival->GetGroundSparAttackId();
    Rival->TryStrike(Move);
    if (Rival->GetGroundSparAttackId() != Before)
    {
        NextChallengeAction = Now + (Move == ERiverlightDojoStrike::LeftPunch ? 1.30 : 1.65);
        UE_LOG(LogTemp, Display, TEXT("[RiverlightAcademyMatch] event=decision opponent=%s target=%s move=%s gap_cm=%.1f time=%.3f"),
            *Rival->GetGroundSparId().ToString(), *Student.GetGroundSparId().ToString(), CourtyardBranchMoveName(Move), Gap, Now);
    }
}

void ARiverlightLiveCourtyard::UpdateSelectedRival(ARiverlightDojoFighter& Rival, ARiverlightDojoFighter& Student,
    const FVector& Bearing, double Gap, double Now, bool bNeri)
{
    auto& State = SelectedRival;
    auto* Movement = Rival.GetCharacterMovement();
    if (State.IronreedOpener)
    {
        const bool bOpener = Rival.ActiveStrike == ERiverlightDojoStrike::IronreedPlantedHand
            && Rival.GroundSparAttackId == State.IronreedOpener
            && Rival.Phase == ARiverlightDojoFighter::EPhase::Striking;
        if (bOpener && Rival.PhaseSeconds >= .465f && AllowsIronreedLink(Rival, &Student, true))
        {
            Rival.TryStrike(ERiverlightDojoStrike::IronreedLowStepKick, FVector::ZeroVector, &Student);
            if (Rival.GroundSparAttackId != State.IronreedOpener
                && Rival.ActiveStrike == ERiverlightDojoStrike::IronreedLowStepKick)
            {
                State.IronreedKick = Rival.GroundSparAttackId;
                NextChallengeAction = Now + 1.23;
                return;
            }
        }

        if (State.IronreedKick ? !AllowsIronreedLink(Rival, &Student, false)
            : (!bOpener || Rival.PhaseSeconds >= .465f
                || Rival.bLastBlocked || State.IronreedStudent.Get() != &Student
                || !IsSelectedSoloClinchPair(Student) || Student.HasRelayBlade() || Student.HasRelayWeight()
                || Rival.HasRelayBlade() || Rival.HasRelayWeight() || Student.bSparringSuspended || Rival.bSparringSuspended
                || FVector::DotProduct(Bearing, Rival.GetActorForwardVector()) < .978 || Gap < 74.0 || Gap > 128.0))
        {
            State.IronreedStudent.Reset();
            State.IronreedOpener = State.IronreedKick = 0;
        }
    }
    if (!CanAct(Rival))
    {
        State.AdvanceSince = -1;
        State.PunishAt = 0;
        State.RetreatUntil = 0;
        return;
    }

    const FVector Origin = Rival.GetActorLocation();
    ERiverlightDojoStrike Move = ERiverlightDojoStrike::LeftPunch;
    if (bNeri)
    {
        if (State.KickAttackId != 0)
        {
            if (Rival.CompletedNeriCheckMissed(State.KickAttackId, Student))
            {
                State.RetreatOrigin = Origin;
                State.RetreatDirection = -Bearing;
                State.RetreatUntil = Now + .22;
                NextChallengeAction = Now + .42;
            }
            State.KickAttackId = 0;
            State.AngleUntil = -1;
        }
        if (Now < State.RetreatUntil)
        {
            if (FVector::DistSquared2D(Origin, State.RetreatOrigin) < FMath::Square(34.0)
                && HasRivalStepRoom(Rival, State.RetreatDirection))
            {
                Rival.AddMovementInput(State.RetreatDirection, .56f, true);
                return;
            }
            State.RetreatUntil = 0;
            Movement->StopMovementImmediately();
        }
        if (Now < NextChallengeAction)
        {
            Movement->StopMovementImmediately();
            return;
        }
        if (Gap > 116.0)
        {
            if (State.AngleUntil < 0 && Gap <= 200.0)
            {
                State.AngleOrigin = Origin;
                State.AngleSide = FVector::CrossProduct(FVector::UpVector, Bearing);
                if (!Bouts.IsEmpty() && FVector::DotProduct(State.AngleSide, Bouts[0].Center - Origin) < 0)
                {
                    State.AngleSide *= -1;
                }
                State.AngleUntil = Now + .33;
            }
            FVector Approach = Bearing;
            if (Now < State.AngleUntil)
            {
                const FVector Angled = (Bearing + .58 * State.AngleSide).GetSafeNormal2D();
                if (FVector::DotProduct(Origin - State.AngleOrigin, State.AngleSide) < 28.0
                    && FVector::DotProduct(Bearing, Angled) >= .72 && HasRivalStepRoom(Rival, Angled))
                {
                    Approach = Angled;
                }
                else
                {
                    State.AngleUntil = 0;
                }
            }
            Rival.AddMovementInput(Approach, .55f, true);
            return;
        }
        State.AngleUntil = 0;
        Move = ERiverlightDojoStrike::NeriRangeCheck;
    }
    else
    {
        if (Now < NextChallengeAction)
        {
            return;
        }
        if (State.PunishAt > 0)
        {
            if (Now < State.PunishAt)
            {
                return;
            }
            if (Now <= State.PunishAt + .15 && Gap <= 107.0
                && FVector::DotProduct(Bearing, Rival.GetActorForwardVector()) >= .85
                && Student.GetGroundHitReactionRemaining() <= 0.f)
            {
                Move = ERiverlightDojoStrike::IronreedPlantedHand;
            }
            State.PunishAt = 0;
            State.AdvanceSince = -1;
            if (Move != ERiverlightDojoStrike::IronreedPlantedHand)
            {
                NextChallengeAction = Now + .24;
                return;
            }
        }
        else
        {
            const bool bClosing = Gap <= 138.0 && FVector::DotProduct(Student.GetVelocity(), -Bearing) >= 95.0
                && Student.GetGroundHitReactionRemaining() <= 0.f;
            State.AdvanceSince = bClosing ? (State.AdvanceSince < 0 ? Now : State.AdvanceSince) : -1;
            if (Gap <= 106.0 && State.AdvanceSince >= 0 && Now - State.AdvanceSince >= .12)
            {
                State.PunishAt = Now + .23;
                Rival.ConsumeMovementInputVector();
                Movement->StopMovementImmediately();
                Rival.SetActorRotation(Bearing.Rotation());
                return;
            }
            if (Gap > 92.0)
            {
                Rival.AddMovementInput(Bearing, .72f, true);
                return;
            }
            if (bClosing)
            {
                Movement->StopMovementImmediately();
                return;
            }
        }
    }

    const uint32 Before = Rival.GetGroundSparAttackId();
    Rival.TryStrike(Move);
    const uint32 Started = Rival.GetGroundSparAttackId();
    if (Started == Before)
    {
        NextChallengeAction = Now + .25;
        return;
    }
    if (bNeri)
    {
        State.KickAttackId = Started;
        NextChallengeAction = Now + .96;
    }
    else
    {
        if (Move == ERiverlightDojoStrike::IronreedPlantedHand)
        {
            State.IronreedStudent = &Student;
            State.IronreedOpener = Started;
            State.IronreedKick = 0;
        }
        NextChallengeAction = Now + (Move == ERiverlightDojoStrike::IronreedPlantedHand ? 1.24 : 1.03);
    }
    UE_LOG(LogTemp, Display, TEXT("[RiverlightAcademyMatch] event=rival_move opponent=%s move=%s attack_id=%u gap_cm=%.1f"),
        *Rival.GetGroundSparId().ToString(), bNeri ? TEXT("kick_check")
        : Move == ERiverlightDojoStrike::IronreedPlantedHand ? TEXT("planted_hand") : TEXT("left_punch"), Started, Gap);
}

void ARiverlightLiveCourtyard::ClearSelectedRival()
{
    if (auto* Rival = SelectedRival.Pawn.Get())
    {
        Rival->ConsumeMovementInputVector();
        if (CanAct(*Rival))
        {
            Rival->GetCharacterMovement()->StopMovementImmediately();
        }
    }
    SelectedRival = {};
}

void ARiverlightLiveCourtyard::ReleasePlayerTarget()
{
    ClearJadeguardDefense();
    if (TideLampState == ETideLampState::Engaged)
    {
        EndTideLampRound(false);
        return;
    }
    ClearSelectedRival();
    const bool bWasChallenge = bChallengeLive;
    if (bWasChallenge)
    {
        RelayWeightReceiver.Reset();
    }
    bChallengeLive = false;
    if (auto* Target = PlayerTarget.Get())
    {
        if (bOrdinarySoloPractice)
        {
            if (!bWasChallenge || Target->GetSparringOpponent() == Player.Get())
            {
                Target->SetGuard(false);
                if (bWasChallenge && CanAct(*Target))
                {
                    Target->ConsumeMovementInputVector();
                    Target->GetCharacterMovement()->StopMovementImmediately();
                }
                Target->SetOpponent(nullptr, true);
            }
        }
        else
        {
            for (const FBout& Bout : Bouts)
            {
                if (Bout.Fighters[0].Get() == Target)
                {
                    Target->SetOpponent(Bout.Fighters[1].Get(), true);
                    break;
                }
                if (Bout.Fighters[1].Get() == Target)
                {
                    Target->SetOpponent(Bout.Fighters[0].Get(), true);
                    break;
                }
            }
        }
    }
    if (auto* Fighter = Player.Get())
    {
        InvalidateFreeStrikeInput(*Fighter);
        if (!bWasChallenge || Fighter->GetSparringOpponent() == PlayerTarget.Get())
        {
            Fighter->SetOpponent(nullptr, false);
        }
    }
    PlayerTarget.Reset();
    BufferedBranchRequest.Reset();
    ConfirmedBranchAttackId = 0;
    ConfirmedStrike.Reset();
    ConfirmedReceiver.Reset();
}

void ARiverlightLiveCourtyard::ResetBout(FBout& Bout, double Now, bool bInitial)
{
    for (int32 Index = 0; Index < 2; ++Index)
    {
        if (auto* Bot = Bout.Fighters[Index].Get(); Bot && ParkedRelayVaultRival.Get() != Bot)
        {
            const FRotator Facing = Bot->ActorHasTag(RelayVaultRivalTag) ? FRotator(0, 90, 0)
                : (Bout.Starts[1 - Index] - Bout.Starts[Index]).Rotation();
            Bot->ResetDrill(Bout.Starts[Index], Facing);
            Bot->SetOpponent(bOrdinarySoloPractice ? nullptr : Bout.Fighters[1 - Index].Get(), true);
            Bot->SetClinchPractice(true);
        }
    }
    Bout.Center = (Bout.Starts[0] + Bout.Starts[1]) * 0.5;
    Bout.Retreating = INDEX_NONE;
    Bout.Waypoints[0] = Bout.Waypoints[1] = 0;
    Bout.NextAction = Now + 0.6;
    Bout.GuardUntil = Bout.ResetAt = 0.0;
    Bout.bGripping = Bout.bReturning = false;
    Bout.ThrowAt = Now + (Bout.OpeningThrowDelay > 0.0 ? Bout.OpeningThrowDelay : 6.0);
    if (Bout.OpeningThrowDelay > 0.0)
    {
        Bout.Lead = 0;
        Bout.NextAction = Bout.ThrowAt;
    }
    if (!bInitial)
    {
        if (auto* Screen = Bout.Screen.Get(); Screen && Screen->GetActorEnableCollision() && Screen->GetIntegrity() < Screen->GetFullIntegrity()
            && (!Player.IsValid() || FVector::Dist2D(Player->GetActorLocation(), Screen->GetActorLocation()) > 240.0))
        {
            Screen->ResetGate();
        }
        UE_LOG(LogTemp, Display, TEXT("[RiverlightLiveCourtyard] event=bout_restart time=%.2f"), Now);
    }
}

void ARiverlightLiveCourtyard::UpdateBout(FBout& Bout, double Now)
{
    auto* First = Bout.Fighters[0].Get();
    auto* Second = Bout.Fighters[1].Get();
    if (!First || !Second)
    {
        return;
    }

    const bool bPlayerInBout = PlayerTarget.Get() == First || PlayerTarget.Get() == Second;
    const bool bOutsideCourt = Bout.Retreating == INDEX_NONE
        && (FVector::DistSquared2D(Bout.Center, First->GetActorLocation()) > FMath::Square(520.0)
            || FVector::DistSquared2D(Bout.Center, Second->GetActorLocation()) > FMath::Square(520.0));
    if (!bPlayerInBout && (First->GetHealth() <= 0 || Second->GetHealth() <= 0 || bOutsideCourt
        || First->GetActorLocation().Z < -110.0 || Second->GetActorLocation().Z < -110.0))
    {
        if (Bout.ResetAt == 0.0)
        {
            Bout.ResetAt = Now + 2.0;
        }
        if (Now >= Bout.ResetAt)
        {
            const auto* Fighter = Player.Get();
            if (!Fighter || (FVector::Dist2D(Fighter->GetActorLocation(), Bout.Starts[0]) > 100.0
                && FVector::Dist2D(Fighter->GetActorLocation(), Bout.Starts[1]) > 100.0))
            {
                ResetBout(Bout, Now, false);
            }
        }
        return;
    }

    if (Bout.GuardUntil > 0.0 && Now >= Bout.GuardUntil)
    {
        First->SetGuard(false);
        Second->SetGuard(false);
        Bout.GuardUntil = 0.0;
    }

    ARiverlightDojoFighter* Grip = First->HasClinchHold() ? First : Second->HasClinchHold() ? Second : nullptr;
    if (Grip)
    {
        if (!Bout.bGripping)
        {
            Bout.bGripping = true;
            Bout.NextAction = Now + 0.42;
        }
        else if (Now >= Bout.NextAction && Grip->TryClinchThrow())
        {
            Bout.NextAction = Now + 1.4;
            Bout.ThrowAt = Now + 9.0;
            Bout.bGripping = false;
        }
        return;
    }
    Bout.bGripping = false;
    if (First->IsClinchBusy() || Second->IsClinchBusy())
    {
        return;
    }

    if (&Bout == &Bouts[0] && !bPlayerInBout)
    {
        auto* Student = Player.Get();
        const FVector FromOpening = Student ? Student->GetActorLocation() - Bout.Starts[0] : FVector::ZeroVector;
        const bool bAtOpening = Student && Student->GetHealth() > 0
            && FMath::Abs(FromOpening.Z) < 90.0 && FromOpening.SizeSquared2D() < FMath::Square(400.0);
        if (bAtOpening)
        {
            if (First->GetSparringOpponent() != Student && CanAct(*First) && CanAct(*Second))
            {
                First->SetOpponent(Student, true);
                UE_LOG(LogTemp, Display, TEXT("[RiverlightLiveCourtyard] event=opening_partner_ready avatar=%s"),
                    *First->GetGroundSparId().ToString());
            }
            return;
        }
        if (Student && First->GetSparringOpponent() == Student)
        {
            First->SetOpponent(Second, true);
            Bout.NextAction = Now + 0.6;
        }
    }

    if (Bout.bSpillover && !bPlayerInBout && UpdateWaterfrontBout(Bout, Now))
    {
        return;
    }

    if (!bPlayerInBout)
    {
        const double FirstOffset = FVector::DistSquared2D(Bout.Center, First->GetActorLocation());
        const double SecondOffset = FVector::DistSquared2D(Bout.Center, Second->GetActorLocation());
        const double Boundary = Bout.bReturning ? ReturnRadiusCm : RetreatBoundaryCm;
        const bool bReturn = FMath::Max(FirstOffset, SecondOffset) > FMath::Square(Boundary);
        if (bReturn != Bout.bReturning)
        {
            Bout.bReturning = bReturn;
            UE_LOG(LogTemp, Display, TEXT("[RiverlightLiveCourtyard] event=bout_return active=%d first=%s second=%s"),
                bReturn, *First->GetGroundSparId().ToString(), *Second->GetGroundSparId().ToString());
        }
        if (bReturn)
        {
            for (const int32 Index : {0, 1})
            {
                auto& Fighter = *(Index == 0 ? First : Second);
                if (CanAct(Fighter)
                    && FVector::DistSquared2D(Bout.Center, Fighter.GetActorLocation()) > FMath::Square(ReturnRadiusCm))
                {
                    const FVector ReturnPoint = Bout.Retreating == INDEX_NONE
                        ? FMath::Lerp(Bout.Center, Bout.Starts[Index], 0.55) : Bout.Center;
                    Fighter.AddMovementInput((ReturnPoint - Fighter.GetActorLocation()).GetSafeNormal2D(), 1.f, true);
                }
            }
            return;
        }
    }

    const int32 LeadIndex = bPlayerInBout ? (PlayerTarget.Get() == First ? 0 : 1) : Bout.Lead;
    ARiverlightDojoFighter& Lead = *(LeadIndex == 0 ? First : Second);
    ARiverlightDojoFighter* Target = bPlayerInBout ? Player.Get() : (LeadIndex == 0 ? Second : First);
    if (!Target || Target->GetHealth() <= 0 || !CanAct(Lead) || Now < Bout.NextAction)
    {
        return;
    }

    const FVector Location = Lead.GetActorLocation();
    const FVector Offset = Target->GetActorLocation() - Location;
    const FVector Bearing = Offset.GetSafeNormal2D();
    const double Gap = Offset.Size2D();
    if (bPlayerInBout && &Bout == &Bouts[0] && Gap <= 130.0 && Target->IsClinchBusy())
    {
        // Give the student's reach time to make contact. An attack already underway still finishes normally.
        return;
    }
    if (bPlayerInBout && Gap < 145.0 && Target->IsCounterStrikeActive())
    {
        Lead.SetActorRotation(Bearing.Rotation());
        Lead.SetGuard(true);
        Bout.GuardUntil = Now + 0.30;
        Bout.NextAction = Now + 0.46;
        return;
    }
    const bool bWantsThrow = Now >= Bout.ThrowAt && Target->GetCharacterMovement()->IsMovingOnGround()
        && (bPlayerInBout ? Target->IsGuarding() && Gap <= 125.0 : Target->AllowsMovement());
    if (!bWantsThrow && Now >= Bout.JumpAt && Target != Player.Get())
    {
        FVector Direction = Bearing;
        if (Gap < 185.0)
        {
            const FVector Side = FVector::CrossProduct(FVector::UpVector, Bearing);
            Direction = FVector::DotProduct(Side, Bout.Center - Location) >= 0.0 ? Side : -Side;
        }
        Lead.AddMovementInput(Direction, 1.f, true);
        Lead.Jump();
        Bout.JumpAt = Now + 4.8 + (Bout.Exchanges % 3);
    }
    else if (Gap > (bWantsThrow ? 90.0 : WalkInRangeCm))
    {
        const float Effort = bWantsThrow && Gap < 135.0 ? 0.30f : Gap > 210.0 ? 1.f : 0.52f;
        Lead.AddMovementInput(Bearing, Effort, true);
    }
    else if (bWantsThrow && Gap >= 76.0)
    {
        Lead.SetActorRotation(Bearing.Rotation());
        if (Lead.TryClinchReach())
        {
            Bout.ThrowAt = Now + 4.0;
            Bout.NextAction = Now + 0.95;
        }
    }
    else
    {
        const bool bKick = bPlayerInBout ? Gap > 103.0 : (Bout.Exchanges % 3) != 0;
        if (Gap > 103.0 && !bKick)
        {
            Lead.AddMovementInput(Bearing, 0.45f, true);
            return;
        }
        if (Target != Player.Get() && CanAct(*Target) && Bout.Exchanges % 4 == 2)
        {
            Target->SetGuard(true);
            Bout.GuardUntil = Now + 0.95;
        }
        Lead.TryStrike(bKick ? ERiverlightDojoStrike::RoundKick : ERiverlightDojoStrike::Jab);
        ++Bout.Exchanges;
        Bout.Lead = 1 - Bout.Lead;
        Bout.NextAction = Now + (bKick ? 1.13 : 0.86);
    }
}

bool ARiverlightLiveCourtyard::UpdateWaterfrontBout(FBout& Bout, double Now)
{
    auto* Bench = Waterfront.Bench.Get();
    auto* Railing = Waterfront.Railing.Get();
    if (!Bench || !Railing)
    {
        return false;
    }

    if (Bout.Retreating == INDEX_NONE)
    {
        const int32 FirstHealth = Bout.Fighters[0]->GetHealth();
        const int32 SecondHealth = Bout.Fighters[1]->GetHealth();
        if (FMath::Min(FirstHealth, SecondHealth) > 76)
        {
            return false;
        }
        Bout.Retreating = FirstHealth <= SecondHealth ? 0 : 1;
        UE_LOG(LogTemp, Display, TEXT("[RiverlightWaterfrontFight] event=retreat fighter=%s hp=%d opponent=%s position=%s"),
            *Bout.Fighters[Bout.Retreating]->GetGroundSparId().ToString(), FMath::Min(FirstHealth, SecondHealth),
            *Bout.Fighters[1 - Bout.Retreating]->GetGroundSparId().ToString(),
            *Bout.Fighters[Bout.Retreating]->GetActorLocation().ToCompactString());
    }

    const int32 Pursuer = 1 - Bout.Retreating;
    auto& Runner = *Bout.Fighters[Bout.Retreating].Get();
    auto& Hunter = *Bout.Fighters[Pursuer].Get();
    constexpr int32 Last = UE_ARRAY_COUNT(WaterfrontApproach);
    if (Bout.Waypoints[Bout.Retreating] < Last || Bout.Waypoints[Pursuer] < Last)
    {
        for (const int32 Index : {Bout.Retreating, Pursuer})
        {
            auto& Fighter = *Bout.Fighters[Index].Get();
            int32& Step = Bout.Waypoints[Index];
            if (Step >= Last || !CanAct(Fighter))
            {
                continue;
            }
            const FVector Position = Fighter.GetActorLocation();
            const FVector PursuitOffset(0, Index == Pursuer && Step == Last - 1 ? -140.0 : 0.0, 0);
            const FVector Offset = WaterfrontApproach[Step] + PursuitOffset - Position;
            if (Offset.SizeSquared2D() < FMath::Square(30.0))
            {
                ++Step;
                if (Step == 2)
                {
                    UE_LOG(LogTemp, Display,
                        TEXT("[RiverlightWaterfrontFight] event=bridge_crossed fighter=%s position=%s grounded=1"),
                        *Fighter.GetGroundSparId().ToString(), *Position.ToCompactString());
                }
                continue;
            }
            // Once the runner arrives, the hunter must be free to finish its offset waypoint.
            const bool bFinishingPursuit = Step == Last - 1 && Bout.Waypoints[Bout.Retreating] == Last;
            if (Index == Bout.Retreating || bFinishingPursuit
                || FVector::DistSquared2D(Position, Runner.GetActorLocation()) > FMath::Square(98.0))
            {
                Fighter.AddMovementInput(Offset.GetSafeNormal2D(), Index == Bout.Retreating ? 0.73f : 1.0f, true);
            }
        }
        const bool bStillOnRoute = Bout.Waypoints[Bout.Retreating] < Last || Bout.Waypoints[Pursuer] < Last;
        if (!bStillOnRoute)
        {
            Bout.Center = FVector(WaterfrontApproach[Last - 1].X, 905, 0);
            UE_LOG(LogTemp, Display, TEXT("[RiverlightWaterfrontFight] event=commons_arrival first=%s second=%s"),
                *Runner.GetActorLocation().ToCompactString(), *Hunter.GetActorLocation().ToCompactString());
        }
        return true;
    }

    // The retreating fighter backs up to the nearest cover. The pursuer closes until a normal grab is in range.
    const ARiverlightWaterfrontProp* Cover = !Bench->IsBroken() ? Bench : !Railing->IsBroken() ? Railing : nullptr;
    if (!Cover)
    {
        if (!bWaterfrontReported)
        {
            bWaterfrontReported = true;
            int32 CourtyardFighters = 0;
            for (const FBout& Other : Bouts)
            {
                if (!Other.bSpillover)
                {
                    for (const auto& Fighter : Other.Fighters)
                    {
                        CourtyardFighters += Fighter.IsValid() && Fighter->GetActorLocation().X > -1115.0;
                    }
                }
            }
            UE_LOG(LogTemp, Display,
                TEXT("[RiverlightWaterfrontFight] event=aftermath bench_broken=1 railing_broken=1 opposite_bench_intact=%d courtyard_fighters=%d"),
                Waterfront.IsControlBenchIntact(), CourtyardFighters);
        }
        return false;
    }

    if (!CanAct(Runner) || !CanAct(Hunter))
    {
        return true;
    }
    const FVector TowardCover = FVector::RightVector;
    const FVector CoverEdge(WaterfrontApproach[Last - 1].X, Cover->GetActorLocation().Y, 0);
    const double CoverClearance = Cover == Bench ? 92.0 : 77.0;
    const FVector CoverPosition = CoverEdge - TowardCover * CoverClearance;
    const FVector RunnerLocation = Runner.GetActorLocation();
    const FVector HunterLocation = Hunter.GetActorLocation();
    const FVector Footing = CoverPosition - RunnerLocation;
    const bool bInCover = Footing.SizeSquared2D() <= FMath::Square(10.0);
    if (!bInCover)
    {
        Runner.AddMovementInput(Footing.GetSafeNormal2D(), Footing.SizeSquared2D() > FMath::Square(55.0) ? 0.62f : 0.24f, true);
    }

    const FVector AttackPosition = RunnerLocation - TowardCover * 86.0;
    const FVector Close = AttackPosition - HunterLocation;
    const FVector Bearing = (RunnerLocation - HunterLocation).GetSafeNormal2D();
    if (Close.SizeSquared2D() > FMath::Square(9.0))
    {
        Hunter.AddMovementInput(Close.GetSafeNormal2D(), Close.SizeSquared2D() > FMath::Square(65.0) ? 0.86f : 0.28f, true);
    }
    else if (bInCover && Now >= Bout.NextAction && FVector::DotProduct(Bearing, TowardCover) >= 0.93)
    {
        Hunter.SetActorRotation(Bearing.Rotation());
        if (Hunter.TryClinchReach())
        {
            Bout.NextAction = Now + 0.95;
        }
    }
    return true;
}

void ARiverlightLiveCourtyard::NoteMovement()
{
    int32 Moving = 0;
    int32 Airborne = 0;
    for (const FBout& Bout : Bouts)
    {
        for (const auto& Entry : Bout.Fighters)
        {
            if (const auto* Bot = Entry.Get())
            {
                Moving += Bot->GetVelocity().SizeSquared2D() > FMath::Square(80.0) ? 1 : 0;
                Airborne += Bot->GetCharacterMovement()->IsFalling() ? 1 : 0;
            }
        }
    }
    UE_LOG(LogTemp, Display, TEXT("[RiverlightLiveCourtyard] event=activity time=%.2f moving=%d airborne=%d"),
        GetWorld()->GetTimeSeconds(), Moving, Airborne);
}

void ARiverlightLiveCourtyard::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    Waterfront.ElementBench.Tick(DeltaSeconds, Player.Get());
    if (auto* Fighter = Player.Get(); !bPlayerInitialized && Fighter && Fighter->HasActorBegunPlay())
    {
        // ResetDrill uses the neutral mesh transform captured by the fighter's BeginPlay.
        InitializePlayer(*Fighter);
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (const int32 Count = GetVisibleRosterCount(); Count != ReportedRosterCount)
    {
        ReportedRosterCount = Count;
        UE_LOG(LogTemp, Display, TEXT("[RiverlightLiveCourtyard] event=roster_visible count=%d expected=%d"),
            Count, Bouts.Num() * 2);
    }
    UpdateGuidedSpar(Now);
    if (GuidedStep < EGuidedSpar::AirPursuit || GuidedStep > EGuidedSpar::AirGround)
    {
        GuidedStowedScreens.RemoveAll([](const TWeakObjectPtr<ARiverlightPracticeGate>& Entry)
        {
            auto* Screen = Entry.Get();
            return !Screen || Screen->RestoreWhenGuidedAirLaneClear();
        });
    }
    if (auto* Fighter = Player.Get(); bRelayGroupRound && Fighter)
    {
        UpdateRelayGroup(*Fighter, Now);
    }
    const auto* Student = Player.Get();
    UpdateTideLampReturn(Student);
    if (TideLampMantlePilot.IsValid()
        && (!Student || TideLampMantlePilot.Get() != Student || !HasTideLampDeckSupport(*Student)))
    {
        TideLampMantlePilot.Reset();
    }
    if (bCollegeMorning && Student && bPlayerInitialized)
    {
        ObserveCollegeMorning(*Student);
    }
    const bool bPursuing = Student && Student->HasCourtyardPursuit() && Student->GetDojoFlight()->IsInFlight();
    if (!IsValid(Player.Get()))
    {
        if (bRelayGroupRound)
        {
            RelayGroupResult = TEXT("Round ended");
            EndRelayGroup();
        }
        EndTideLampRound(false);
        if (bChallengeLive && bOrdinarySoloPractice)
        {
            ReleasePlayerTarget();
        }
    }
    if (auto* Fighter = Player.Get(); bChallengeLive && Fighter)
    {
        UpdateChallenge(*Fighter, Now);
    }
    UpdateRelayVaultRivalReturn(Now);
    TickRelayWeight(DeltaSeconds);
    if (const auto* Target = PlayerTarget.Get(); Target && Player.IsValid() && !bRelayGroupRound && !bChallengeLive && !bPursuing && !IsGuidedSparActive()
        && !Target->IsClinchBusy() && !Player->IsClinchBusy()
        && (!bOrdinarySoloPractice || (!Target->IsCounterStrikeActive() && !Player->IsCounterStrikeActive()))
        && ((Now >= PlayerEngagedUntil && !Player->HasCourtyardFocus()) || Target->GetHealth() <= 0 || Player->GetHealth() <= 0
            || FVector::DistSquared2D(Target->GetActorLocation(), Player->GetActorLocation()) > FMath::Square(360.0)))
    {
        ReleasePlayerTarget();
    }
    if (auto* Fighter = Player.Get())
    {
        UpdateRelayTapChain(*Fighter);
        UpdateHitBranch(*Fighter);
    }
    if (BufferedStrike.IsSet())
    {
        auto* Fighter = Player.Get();
        if (Now > BufferedStrikeExpires || !Fighter
            || (!IsGuidedSparActive() && !CanAct(*Fighter) && !Fighter->CanBufferCourtyardNeutralStrike()))
        {
            BufferedStrike.Reset();
        }
        else if (CanAct(*Fighter))
        {
            const ERiverlightDojoStrike Move = BufferedStrike.GetValue();
            ExecutePlayerStrike(*Fighter, Move, BufferedStrikeDirection);
            UE_LOG(LogTemp, Display, TEXT("[RiverlightLiveCourtyard] event=player_strike_buffer_consumed"));
        }
    }
    for (FBout& Bout : Bouts)
    {
        if (!bOrdinarySoloPractice && (!IsGuidedSparActive() || &Bout != &Bouts[0]))
        {
            UpdateBout(Bout, Now);
        }
    }
    if (Now >= NextMovementReport)
    {
        NoteMovement();
        NextMovementReport = Now + 2.0;
    }
}
