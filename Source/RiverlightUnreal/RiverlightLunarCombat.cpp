#include "RiverlightLunarCombat.h"
#include "RiverlightLunarDust.h"

#include "RiverlightDojoFighter.h"
#include "RiverlightDojoFlight.h"
#include "RiverlightDojoWardrobe.h"
#include "RiverlightLunarPursuitTerrain.h"
#include "RiverlightLunarScene.h"
#include "RiverlightSkyCombat.h"
#include "RiverlightWatchGame.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightLunarCombat, Log, All);

namespace
{
const FVector PilotMark(-430.0, 0.0, 98.0);
const FVector GroundMark(95.0, 0.0, 98.0);
const FRotator GroundFacing(0, 180, 0);
constexpr double StartReachCm = 145.0;
constexpr double PressureLimitCm = 1250.0;
constexpr double PursuitStartReachCm = 145.0;
constexpr double PursuitFinishReachCm = 500.0;

bool HasWalkableFloor(const ARiverlightDojoFighter& Fighter)
{
    const auto* Movement = Fighter.GetCharacterMovement();
    return Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor();
}
}

ARiverlightLunarCombat::ARiverlightLunarCombat()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;
}

bool ARiverlightLunarCombat::IsEnabled(const UWorld& World)
{
    return World.IsNetMode(NM_Standalone) && World.GetMapName().EndsWith(TEXT("EarthSurvey"))
        && FParse::Param(FCommandLine::Get(), TEXT("RiverlightLunarRoute"))
        && FParse::Param(FCommandLine::Get(), TEXT("RiverlightLunarCombat"));
}

bool ARiverlightLunarCombat::IsPursuitEnabled(const UWorld& World)
{
    return IsEnabled(World) && FParse::Param(FCommandLine::Get(), TEXT("RiverlightLunarPursuit"));
}

void ARiverlightLunarCombat::BindCourt(const FVector& FloorOrigin, bool bPersonalPractice)
{
    CourtOrigin = FloorOrigin;
    bRegionalPursuit = IsPursuitEnabled(*GetWorld());
    bPersonalFlightPractice = bPersonalPractice;
    MoonOrigin = CourtOrigin - RiverlightLunarScene::CourtCenter;
}

void ARiverlightLunarCombat::BeginNewPursuitVisit()
{
    if (bRegionalPursuit)
    {
        bCompleted = false;
    }
}

void ARiverlightLunarCombat::SetSurfacePilot(ARiverlightDojoFighter& Fighter)
{
    Pilot = &Fighter;
    if (bPersonalFlightPractice)
    {
        if (auto* Flight = Fighter.GetDojoFlight())
        {
            Flight->ConfigureLunarPursuitFlight(MoonOrigin);
        }
    }
    if (bRegionalPursuit)
    {
        if (!PursuitTerrain)
        {
            PursuitTerrain = GetWorld()->SpawnActor<ARiverlightLunarPursuitTerrain>();
            if (PursuitTerrain)
            {
                PursuitTerrain->Initialize(MoonOrigin);
            }
        }
        if (PursuitTerrain)
        {
            PursuitTerrain->SetPilot(&Fighter);
            bActive = bCompleted;
        }
        return;
    }
    if (!GroundRival)
    {
        GroundRival = GetWorld()->SpawnActor<ARiverlightDojoFighter>(CourtOrigin + GroundMark, GroundFacing);
        if (GroundRival)
        {
            auto* Movement = GroundRival->GetCharacterMovement();
            Movement->bRunPhysicsWithNoController = true;
            Movement->GravityScale = Fighter.GetCharacterMovement()->GravityScale;
            GroundRival->SetOpponent(&Fighter, true);
            GroundRival->SetGroundSparId(FName(TEXT("lunar_ground")));
            DressRiverlightDojoFighter(*GroundRival, ERiverlightDojoUniform::Rival);
        }
    }
    UE_LOG(LogRiverlightLunarCombat, Display,
        TEXT("[RiverlightLunarCombat] event=walk_ready pawn_id=%u rival_id=%u gravity_mps2=%.3f ground_hp=%d pilot_hp=%d"),
        Fighter.GetUniqueID(), GroundRival ? GroundRival->GetUniqueID() : 0,
        -Fighter.GetCharacterMovement()->GetGravityZ() * 0.01, GroundRival ? GroundRival->GetHealth() : 0, Fighter.GetHealth());
}

bool ARiverlightLunarCombat::IsActiveFor(const ARiverlightWatchController& Player) const
{
    return bActive && Pilot && Player.GetPawn() == Pilot;
}

bool ARiverlightLunarCombat::CanFlyFromBase(const ARiverlightWatchController& Player) const
{
    return bPersonalFlightPractice && Pilot && Player.GetPawn() == Pilot;
}

void ARiverlightLunarCombat::Start(ARiverlightWatchController& Player)
{
    if (bRegionalPursuit)
    {
        StartPursuit(Player);
        return;
    }
    if (!Pilot || Player.GetPawn() != Pilot || !GroundRival)
    {
        return;
    }
    if (bCompleted)
    {
        Player.ShowLocalFeedback(TEXT("Lunar spar complete. Board at the berth, or press R here to practice again."));
        return;
    }
    if (bActive)
    {
        Player.ShowLocalFeedback(TEXT("Land after the aerial exchange to finish the drill."));
        return;
    }
    auto* Flight = Pilot->GetDojoFlight();
    const FVector Mark = CourtOrigin + PilotMark;
    if (!Flight || !HasWalkableFloor(*Pilot) || FVector::DistSquared2D(Pilot->GetActorLocation(), Mark) > FMath::Square(StartReachCm))
    {
        Player.ShowLocalFeedback(TEXT("Stand on the cyan lunar court mark to start sparring."));
        return;
    }
    if (!SkyCombat)
    {
        SkyCombat = GetWorld()->SpawnActor<ARiverlightSkyCombat>();
        if (!SkyCombat)
        {
            return;
        }
        SkyCombat->BindLunarPilot(*Pilot, *Flight, CourtOrigin);
    }
    ContactEffect.Prepare(*this, ERiverlightContactScene::Moon);
    if (!GuardCue)
    {
        GuardCue = LoadObject<USoundBase>(nullptr, TEXT("/Game/Riverlight/Audio/KineticCourtyard/SW_KineticGuard.SW_KineticGuard"));
        LightCue = LoadObject<USoundBase>(nullptr, TEXT("/Game/Riverlight/Audio/KineticCourtyard/SW_KineticLight.SW_KineticLight"));
        MediumCue = LoadObject<USoundBase>(nullptr, TEXT("/Game/Riverlight/Audio/KineticCourtyard/SW_KineticMedium.SW_KineticMedium"));
    }
    Pilot->SetGroundSparId(FName(TEXT("lunar_pilot")));
    Pilot->SetLunarCombatStance(GroundRival);
    Player.SetControlRotation(FRotator::ZeroRotator);
    bActive = true;
    SetActorTickEnabled(true);
    UE_LOG(LogRiverlightLunarCombat, Display,
        TEXT("[RiverlightLunarCombat] event=start pawn_id=%u rival_id=%u x_cm=%.3f y_cm=%.3f gravity_mps2=%.3f ground_hp=%d pilot_hp=%d"),
        Pilot->GetUniqueID(), GroundRival->GetUniqueID(), Pilot->GetActorLocation().X - CourtOrigin.X,
        Pilot->GetActorLocation().Y - CourtOrigin.Y, -Pilot->GetCharacterMovement()->GetGravityZ() * 0.01,
        GroundRival->GetHealth(), Pilot->GetHealth());
    Player.ShowLocalFeedback(TEXT("Land a jab and kick. Then lift, use a pulse and a close strike, and answer the partner's attack."));
}

void ARiverlightLunarCombat::Reset(ARiverlightWatchController& Player)
{
    if (bRegionalPursuit)
    {
        ResetPursuit(Player);
        return;
    }
    if (!Pilot || Player.GetPawn() != Pilot || !GroundRival)
    {
        return;
    }
    if (!bActive && FVector::DistSquared2D(Pilot->GetActorLocation(), CourtOrigin + PilotMark) > FMath::Square(StartReachCm))
    {
        Player.ShowLocalFeedback(TEXT("Return to the cyan court mark to reset practice."));
        return;
    }
    ContactEffect.Clear(TEXT("reset"));
    LeaveSurface();
    Pilot->ResetDrill(CourtOrigin + PilotMark, FRotator::ZeroRotator);
    GroundRival->ResetDrill(CourtOrigin + GroundMark, GroundFacing);
    if (SkyCombat)
    {
        SkyCombat->ResetCombat();
    }
    bLifted = bLanded = bCompleted = false;
    Player.SetControlRotation(FRotator::ZeroRotator);
    Player.ShowLocalFeedback(TEXT("Court reset. Press T to start again."));
}

void ARiverlightLunarCombat::NotifyGroundContact(ARiverlightDojoFighter& Striker, ARiverlightDojoFighter& Receiver,
    ERiverlightDojoStrike Move, const FVector& Point, const FVector& Direction, bool bBlocked)
{
    if (!bActive || bRegionalPursuit || !IsEnabled(*GetWorld()) || !Pilot || !GroundRival
        || !Pilot->IsLocallyControlled() || !Pilot->IsPlayerControlled() || !Pilot->GetDojoFlight()
        || Pilot->GetDojoFlight()->IsInFlight()
        || FVector::DistSquared2D(Pilot->GetActorLocation(), CourtOrigin) > FMath::Square(PressureLimitCm)
        || !((&Striker == Pilot && &Receiver == GroundRival) || (&Receiver == Pilot && &Striker == GroundRival)))
    {
        return;
    }
    ContactEffect.Play(Point, Direction, bBlocked, Striker.GetUniqueID(), Receiver.GetUniqueID(), Point);
    const bool bHeavy = Move == ERiverlightDojoStrike::RoundKick || Move == ERiverlightDojoStrike::RisingHand;
    if (!bBlocked && &Striker == Pilot)
    {
        if (AActor* Ground = Pilot->GetMovementBase() ? Pilot->GetMovementBase()->GetOwner() : nullptr)
        {
            if (auto* Dust = Ground->FindComponentByClass<URiverlightLunarDust>())
            {
                Dust->GroundImpact(*Pilot, Direction, bHeavy);
            }
        }
    }
    if (USoundBase* Cue = bBlocked ? GuardCue.Get() : bHeavy ? MediumCue.Get() : LightCue.Get())
    {
        UGameplayStatics::PlaySoundAtLocation(this, Cue, Point, 0.46f, bBlocked ? 1.22f : 1.12f);
        UE_LOG(LogRiverlightLunarCombat, Display,
            TEXT("[RiverlightContactFX] event=contact_cue scene=moon_ground cue=%s outcome=%s striker_id=%u receiver_id=%u x_cm=%.3f y_cm=%.3f z_cm=%.3f"),
            *Cue->GetName(), bBlocked ? TEXT("block") : TEXT("hit"), Striker.GetUniqueID(), Receiver.GetUniqueID(),
            Point.X, Point.Y, Point.Z);
    }
}

void ARiverlightLunarCombat::EndPlay(const EEndPlayReason::Type Reason)
{
    ContactEffect.Clear(TEXT("end_play"));
    Super::EndPlay(Reason);
}

void ARiverlightLunarCombat::LeaveSurface()
{
    ContactEffect.Clear(TEXT("leave_surface"));
    bActive = false;
    SetActorTickEnabled(false);
    if (PursuitTerrain)
    {
        PursuitTerrain->SetPilot(nullptr);
        if (SkyCombat)
        {
            SkyCombat->Destroy();
            SkyCombat = nullptr;
        }
    }
    if (GroundRival)
    {
        GroundRival->SetGroundSparRivalPressure(false, 0.f);
    }
    if (SkyCombat)
    {
        SkyCombat->SetGuard(false);
    }
    if (Pilot)
    {
        Pilot->SetGuard(false);
        Pilot->SetLunarCombatStance(nullptr);
    }
}

void ARiverlightLunarCombat::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    auto* Player = Pilot ? Cast<ARiverlightWatchController>(Pilot->GetController()) : nullptr;
    if (bRegionalPursuit)
    {
        if (Player && bActive && SkyCombat)
        {
            TickPursuit(*Player);
        }
        return;
    }
    if (!Player || !bActive || !GroundRival || !SkyCombat)
    {
        return;
    }
    const bool bFlying = Pilot->GetDojoFlight()->IsInFlight();
    bLifted |= bFlying;
    if (bFlying || FVector::DistSquared2D(Pilot->GetActorLocation(), CourtOrigin) > FMath::Square(PressureLimitCm))
    {
        GroundRival->SetGroundSparRivalPressure(false, 0.f);
        ContactEffect.Clear(bFlying ? TEXT("lift") : TEXT("area_exit"));
    }
    bLanded |= bLifted && !bFlying && HasWalkableFloor(*Pilot);
    if (bLanded && !bFlying && HasWalkableFloor(*Pilot) && GroundRival->GetHealth() <= 76 && SkyCombat->HasCompletedTraining())
    {
        bCompleted = true;
        UE_LOG(LogRiverlightLunarCombat, Display,
            TEXT("[RiverlightLunarCombat] event=complete pawn_id=%u rival_id=%u ground_hp=%d air_hp=%d pilot_hp=%d grounded=1 walkable=1"),
            Pilot->GetUniqueID(), GroundRival->GetUniqueID(), GroundRival->GetHealth(),
            SkyCombat->GetRivalHealth(), Pilot->GetHealth());
        LeaveSurface();
        Player->ShowLocalFeedback(TEXT("Lunar spar complete. Return to Kestrel to file it on Earth."));
    }
}

void ARiverlightLunarCombat::StartPursuit(ARiverlightWatchController& Player)
{
    if (!Pilot || Player.GetPawn() != Pilot || !PursuitTerrain)
    {
        return;
    }
    if (bCompleted || bActive)
    {
        Player.ShowLocalFeedback(bCompleted ? TEXT("Pursuit complete. Return west to the Kestrel.")
            : TEXT("Follow the rival across the ridge. Hit again and land at the recovery pad."));
        return;
    }
    auto* Flight = Pilot->GetDojoFlight();
    const FVector Local = Pilot->GetActorLocation() - MoonOrigin;
    if (!Flight || !HasWalkableFloor(*Pilot)
        || FVector::DistSquared2D(Local, RiverlightLunarPursuitTerrain::StartMark) > FMath::Square(PursuitStartReachCm))
    {
        Player.ShowLocalFeedback(TEXT("Stand at the marked ridge gate to start pursuit."));
        return;
    }
    SkyCombat = GetWorld()->SpawnActor<ARiverlightSkyCombat>();
    if (!SkyCombat)
    {
        return;
    }
    TArray<FVector> Waypoints;
    for (const FVector2D& Point : {FVector2D(4400, 350), FVector2D(7350, 350), FVector2D(11750, 1550),
        FVector2D(16300, -950), FVector2D(22350, 350)})
    {
        Waypoints.Add(MoonOrigin + FVector(Point.X, Point.Y, RiverlightLunarPursuitTerrain::HeightAt(Point.X, Point.Y) + 510.0));
    }
    SkyCombat->ConfigureLunarPursuit(Waypoints);
    SkyCombat->BindLunarPilot(*Pilot, *Flight, MoonOrigin);
    Flight->ConfigureLunarPursuitFlight(MoonOrigin);
    Pilot->SetLunarCombatStance(nullptr);
    Player.SetControlRotation(FRotator::ZeroRotator);
    bActive = true;
    SetActorTickEnabled(true);
    UE_LOG(LogRiverlightLunarCombat, Display,
        TEXT("[RiverlightLunarPursuit] event=start pawn_id=%u rival_id=%u x_cm=%.3f y_cm=%.3f z_cm=%.3f hp=%d rival_hp=%d grounded=1 walkable=1"),
        Pilot->GetUniqueID(), SkyCombat->GetRivalUniqueId(), Local.X, Local.Y, Local.Z, Pilot->GetHealth(), SkyCombat->GetRivalHealth());
    Player.ShowLocalFeedback(TEXT("G lift. Q track the rival, then E to tag it and start the chase."));
}

void ARiverlightLunarCombat::ResetPursuit(ARiverlightWatchController& Player)
{
    if (!Pilot || Player.GetPawn() != Pilot || !bActive)
    {
        return;
    }
    if (SkyCombat)
    {
        SkyCombat->Destroy();
        SkyCombat = nullptr;
    }
    bActive = bCompleted;
    SetActorTickEnabled(false);
    Pilot->ResetDrill(MoonOrigin + RiverlightLunarPursuitTerrain::StartMark + FVector(0, 0, 98), FRotator::ZeroRotator);
    Player.SetControlRotation(FRotator::ZeroRotator);
    UE_LOG(LogRiverlightLunarCombat, Display, TEXT("[RiverlightLunarPursuit] event=reset pawn_id=%u completed=%d"),
        Pilot->GetUniqueID(), bCompleted);
    Player.ShowLocalFeedback(bCompleted ? TEXT("Back at the ridge gate. Return west to the berth.")
        : TEXT("Back at the ridge gate. Press T to start pursuit."));
}

void ARiverlightLunarCombat::TickPursuit(ARiverlightWatchController& Player)
{
    if (!SkyCombat->HasPursuitFinishContact() || Pilot->GetDojoFlight()->IsInFlight() || !HasWalkableFloor(*Pilot))
    {
        return;
    }
    const FVector Local = Pilot->GetActorLocation() - MoonOrigin;
    if (FVector::DistSquared2D(Local, RiverlightLunarPursuitTerrain::Recovery) > FMath::Square(PursuitFinishReachCm))
    {
        return;
    }
    bCompleted = true;
    UE_LOG(LogRiverlightLunarCombat, Display,
        TEXT("[RiverlightLunarPursuit] event=complete pawn_id=%u rival_id=%u x_cm=%.3f y_cm=%.3f z_cm=%.3f hp=%d rival_hp=%d grounded=1 walkable=1"),
        Pilot->GetUniqueID(), SkyCombat->GetRivalUniqueId(), Local.X, Local.Y, Local.Z, Pilot->GetHealth(), SkyCombat->GetRivalHealth());
    SkyCombat->Destroy();
    SkyCombat = nullptr;
    SetActorTickEnabled(false);
    Player.ShowLocalFeedback(TEXT("Ridge pursuit complete. Walk or fly west to the Kestrel."));
}
