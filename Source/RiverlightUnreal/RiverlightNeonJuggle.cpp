#include "RiverlightNeonBattleDirector.h"

#include "RiverlightFlightSurveyor.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightNeonJuggle, Log, All);

namespace
{
    constexpr int32 PracticeHealth = 260;
    constexpr float LiftWindow = 1.00f;
    constexpr float SlamWindow = .65f;
    constexpr double MinimumFollowHeight = 42.0;
    constexpr double SlamAimZ = -.42;
    const FVector PracticeHome(-1080.0, 48.0, 0.0);
    const FBox DojoPursuitBounds(FVector(-1595.0, -414.0, -500.0), FVector(-502.0, 532.0, 1460.0));
}

bool ARiverlightNeonBattleDirector::IsDojoCourtPosition(const FVector& Position)
{
    return Position.X >= -1595.0 && Position.X <= -502.0 && Position.Y >= -414.0 && Position.Y <= 532.0
        && Position.Z <= 1460.0;
}

bool ARiverlightNeonBattleDirector::IsDojoTraining() const
{
    return IsValid(Pilot.Get()) && IsDojoCourtPosition(Pilot->GetActorLocation());
}

bool ARiverlightNeonBattleDirector::IsPracticeUnit(const FUnit& Unit) const
{
    return !Units.IsEmpty() && &Unit == &Units.Last();
}

bool ARiverlightNeonBattleDirector::CanPilotContact(int32 Slot) const
{
    if (IsAlly(Slot) || !Units.IsValidIndex(Slot))
    {
        return false;
    }
    const FUnit& Unit = Units[Slot];
    const bool bInTraining = IsDojoTraining();
    return Unit.bPresent && Unit.Health > 0 && (IsPracticeUnit(Unit) ? bInTraining
        : !bInTraining && !IsDojoCourtPosition(Unit.Location));
}

void ARiverlightNeonBattleDirector::TryArmDojoGuardDrill()
{
    if (Units.IsEmpty() || Pilot->IsInFlight() || Juggle)
    {
        return;
    }
    FUnit& Trainer = Units.Last();
    const FVector TowardTrainer = Trainer.Location - Pilot->GetActorLocation();
    if (!Trainer.bPresent || Trainer.Health <= 0 || Trainer.LaunchClock > 0.f
        || Trainer.CueClock > 0.f || Trainer.RecoveryPoseClock > 0.f
        || TowardTrainer.SizeSquared() > FMath::Square(196.)
        || FVector::DotProduct(Pilot->GetNeonCombatAim(), TowardTrainer.GetSafeNormal()) < .54
        || !HasClearStrike(Pilot->GetActorLocation(), Trainer.Location))
    {
        return;
    }
    switch (GuardWeapon)
    {
        case ERiverlightNeonWeapon::Sword: Trainer.Move = ERivalMove::Jab; break;
        case ERiverlightNeonWeapon::Greatsword: Trainer.Move = ERivalMove::Slam; break;
        default: Trainer.Move = ERivalMove::Bash; break;
    }
    Trainer.Facing = -TowardTrainer.GetSafeNormal2D();
    Trainer.StrikeDirection = -TowardTrainer.GetSafeNormal();
    Trainer.bTargetsPilot = true;
    Trainer.CueClock = GetRivalAttack(Trainer.Move).Windup;
    UE_LOG(LogRiverlightNeonJuggle, Display, TEXT("Neon trainer guard drill spawn=%llu weapon=%u move=%u windup=%.2f."),
        Trainer.SpawnSerial, static_cast<uint32>(GuardWeapon), static_cast<uint32>(Trainer.Move), Trainer.CueClock);
}

void ARiverlightNeonBattleDirector::UpdateDojoTarget(float Seconds)
{
    auto& Target = Units.Last();
    const FVector PilotAt = Pilot->GetActorLocation();
    PracticeCompletionRemaining = FMath::Max(0.f, PracticeCompletionRemaining - Seconds);
    if (PilotHealth <= 0 || !IsDojoTraining())
    {
        if (Target.bPresent)
        {
            Target = FUnit{};
        }
        PracticeResetRemaining = 0.f;
        return;
    }
    // A confirmed opening strike can move the trainer off its home mark without ending the drill.
    // Preserve that exact fighter through the return or lift windup.
    const bool bWeaponLink = (WeaponGroundLink && Elapsed <= WeaponGroundLink->Until
        && WeaponGroundLink->Spawn == Target.SpawnSerial && WeaponGroundLink->Launch == Target.PlayerLaunchSerial)
        || (ActiveWeapon && ActiveWeapon->GroundFollowUpSpawn == Target.SpawnSerial
            && ActiveWeapon->GroundFollowUpLaunch == Target.PlayerLaunchSerial && Target.SpawnSerial != 0);
    if (Target.bPresent && (Target.LaunchClock > 0.f || bWeaponLink || Target.Location.Equals(
        FVector(PracticeHome.X, PracticeHome.Y, GroundAnchorZ(PracticeHome)), 2.0)))
    {
        if (Target.LaunchClock <= 0.f || IsDojoCourtPosition(Target.Location))
        {
            if (Target.CueClock > 0.f)
            {
                Target.CueClock -= Seconds;
                if (Target.CueClock <= 0.f)
                {
                    ResolveSwing(Units.Num() - 1, PilotAt);
                }
            }
            else
            {
                Target.RecoveryPoseClock = FMath::Max(0.f, Target.RecoveryPoseClock - Seconds);
            }
            return;
        }
    }
    if (Target.bPresent)
    {
        Target = FUnit{};
        PracticeResetRemaining = .7f;
    }
    PracticeResetRemaining -= Seconds;
    if (PracticeResetRemaining > 0.f || FVector::DistSquared2D(PilotAt, PracticeHome) < FMath::Square(118.0))
    {
        return;
    }
    Target = FUnit{};
    Target.bPresent = true;
    Target.Location = FVector(PracticeHome.X, PracticeHome.Y, GroundAnchorZ(PracticeHome));
    Target.Facing = FVector::ForwardVector;
    Target.Role = ERole::Bulwark;
    Target.Health = PracticeHealth;
    Target.SpawnSerial = ++NextUnitSpawnSerial;
}

const TCHAR* ARiverlightNeonBattleDirector::GetDojoCue() const
{
    if (PracticeCompletionRemaining > 0.f)
    {
        return TEXT("Clean slam confirmed");
    }
    if (IsDojoTraining() && !Units.IsEmpty())
    {
        const auto& Trainer = Units.Last();
        if (Trainer.CueClock > 0.f)
        {
            if (Trainer.Move == ERivalMove::Slam)
            {
                return TEXT("Heavy trainer strike  |  Hold guard to brace");
            }
            if (Trainer.Move == ERivalMove::Jab)
            {
                return Trainer.CueClock <= .17f ? TEXT("Trainer jab  |  Press guard now to parry")
                    : TEXT("Trainer jab winding up  |  Release guard and press again late");
            }
            return Trainer.CueClock <= .22f ? TEXT("Trainer strike  |  Tap guard now")
                : TEXT("Trainer winding up  |  Guard as the strike arrives");
        }
        if (GetWeaponCounterMove(ERiverlightNeonWeapon::Sword))
        {
            return TEXT("Parry confirmed  |  Release guard and press J / X / Square to riposte");
        }
        if (GetWeaponCounterMove(ERiverlightNeonWeapon::Greatsword))
        {
            return TEXT("Brace confirmed  |  Release guard and press J / X / Square for overhead return");
        }
    }
    if (Juggle && ReadJuggleTarget(6.0))
    {
        if (PursuitWeapon != ERiverlightNeonWeapon::Unarmed
            && (Juggle->bThroughBreach || Juggle->LoftWeapon == PursuitWeapon))
        {
            if (Juggle->Phase == EJugglePhase::Slam)
            {
                return IsDojoTraining() ? TEXT("Weapon re-hit  |  I / RT / R2 to finish")
                    : TEXT("Weapon re-hit  |  I / RT / R2 Drop   K / RB / R1 Drive");
            }
            if (Juggle->bThroughBreach)
            {
                return TEXT("Armed breach  |  J / X / Square to re-hit");
            }
            switch (PursuitWeapon)
            {
                case ERiverlightNeonWeapon::Staff: return TEXT("Staff pursuit  |  J / X / Square to re-hit");
                case ERiverlightNeonWeapon::Sword: return TEXT("Sword pursuit  |  J / X / Square to re-hit");
                case ERiverlightNeonWeapon::Greatsword: return TEXT("Greatsword pursuit  |  J / X / Square to re-hit");
                default: break;
            }
        }
        if (Juggle->bThroughBreach)
        {
            switch (Juggle->Phase)
            {
                case EJugglePhase::Pursuit: return TEXT("BREACH PURSUIT   |   J / X / Square to queue re-hit");
                case EJugglePhase::Rehit: return TEXT("BREACH CONFIRMED   |   J / X / Square to re-hit");
                case EJugglePhase::Slam: break;
                case EJugglePhase::Loft: break;
            }
        }
        switch (Juggle->Phase)
        {
            case EJugglePhase::Loft: return TEXT("Launch confirmed   |   Q / D-pad Left / Left Y: pursue");
            case EJugglePhase::Pursuit: return TEXT("Closing on the same target");
            case EJugglePhase::Rehit: return TEXT("J / X / Square or 7 / R3: air re-hit");
            case EJugglePhase::Slam:
                return IsDojoTraining() ? TEXT("K / RB / R1 or PCVR right stick click: slam")
                    : TEXT("K / RB / R1 or PCVR right stick click: drive   |   Aim down to slam");
        }
    }
    return IsDojoTraining()
        ? TEXT("I / RT / R2: launch   |   Approach the trainer and press guard for defense practice")
        : TEXT("Unarmed I / RT / R2: launch   |   Armed: 8 / D-pad Right lift");
}

void ARiverlightNeonBattleDirector::CancelJuggle()
{
    Juggle.Reset();
    if (PendingStrike == EStrike::JuggleRehit || PendingStrike == EStrike::JuggleSlam || PendingStrike == EStrike::JuggleDrive)
    {
        bRequestedAttack = false;
    }
}

const ARiverlightNeonBattleDirector::FUnit* ARiverlightNeonBattleDirector::ReadJuggleTarget(double MinHeight) const
{
    if (!Juggle || Elapsed > Juggle->Until || !CanPilotContact(Juggle->Slot))
    {
        return nullptr;
    }
    const auto& Unit = Units[Juggle->Slot];
    const bool bPathStillValid = !Juggle->bThroughBreach || Juggle->Phase != EJugglePhase::Pursuit || Unit.Breach.bOpen;
    return Unit.SpawnSerial == Juggle->SpawnSerial && Unit.PlayerLaunchSerial == Juggle->LaunchSerial
        && bPathStillValid && Unit.LaunchClock > 0.f && Unit.Location.Z >= GetUnitGroundZ(Unit) + MinHeight ? &Unit : nullptr;
}

bool ARiverlightNeonBattleDirector::IsJugglePursuit() const
{
    return Juggle && Juggle->Phase == EJugglePhase::Pursuit && Juggle->Slot == PursuitSlot
        && Juggle->LaunchSerial == PursuitLaunchSerial;
}

bool ARiverlightNeonBattleDirector::IsBreachPursuit() const
{
    return IsJugglePursuit() && Juggle->bThroughBreach;
}

bool ARiverlightNeonBattleDirector::IsBreachReady(const FUnit& Unit) const
{
    return Unit.Breach.bOpen && Elapsed <= Unit.Breach.Until && Unit.PlayerLaunchSerial != 0
        && Unit.LaunchClock >= .12f && Unit.Location.Z >= GetUnitGroundZ(Unit) + MinimumFollowHeight;
}

const ARiverlightNeonBattleDirector::FUnit* ARiverlightNeonBattleDirector::ReadLastBreach() const
{
    if (!IsValid(Pilot.Get()) || PilotHealth <= 0 || bGuard || !CanPilotContact(LastBreachSlot))
    {
        return nullptr;
    }
    const auto& Unit = Units[LastBreachSlot];
    return !Unit.bPursuedThisLaunch && IsBreachReady(Unit)
        && FVector::DistSquared(Pilot->GetActorLocation(), Unit.Location) <= FMath::Square(6200.0) ? &Unit : nullptr;
}

bool ARiverlightNeonBattleDirector::CanAdvancePursuit(const FVector& From, const FVector& To) const
{
    const auto* Capsule = Pilot->GetCapsuleComponent();
    if (CrossesSpectrumSanctuary(From, To, Capsule->GetScaledCapsuleRadius()))
    {
        return false;
    }
    if (IsDojoCourtPosition(From))
    {
        return IsDojoCourtPosition(To);
    }
    const FBox ProtectedCourt = DojoPursuitBounds.ExpandBy(Capsule->GetScaledCapsuleRadius());
    return !FMath::LineBoxIntersection(ProtectedCourt, From, To, To - From);
}

bool ARiverlightNeonBattleDirector::HasPursuitCatchClearance(const FVector& TargetLocation) const
{
    return IsValid(Pilot.Get()) && CanAdvancePursuit(Pilot->GetActorLocation(), TargetLocation)
        && HasClearStrike(Pilot->GetActorLocation(), TargetLocation);
}

TOptional<FVector> ARiverlightNeonBattleDirector::ReadPursuitWaypoint(const FVector& From)
{
    if (PursuitWaypoint && FVector::DistSquared(From, *PursuitWaypoint) <= FMath::Square(65.0))
    {
        PursuitWaypoint.Reset();
    }
    return PursuitWaypoint;
}

bool ARiverlightNeonBattleDirector::FindBreachPursuitPath(const FUnit& Unit, const FVector& Start,
    TOptional<FVector>& Waypoint) const
{
    Waypoint.Reset();
    const auto Approach = [&](const FVector& From)
    {
        const FVector ToTarget = Unit.Location - From;
        const double Distance = ToTarget.Size();
        return From + ToTarget.GetSafeNormal() * FMath::Max(0.0, Distance - 220.0);
    };
    const auto ClearLeg = [&](const FVector& From, const FVector& To)
    {
        return CanAdvancePursuit(From, To) && Pilot->HasNeonPursuitRoom(From, To);
    };
    if (CanAdvancePursuit(Start, Unit.Location) && HasClearStrike(Start, Unit.Location) && ClearLeg(Start, Approach(Start)))
    {
        return true;
    }

    const FVector Side = FVector::CrossProduct(FVector::UpVector, Unit.Breach.Direction).GetSafeNormal2D() * 56.0;
    const FVector Exit = Unit.Breach.Exit;
    for (const FVector& Gate : {Exit, Exit + FVector(0, 0, 48), Exit + Side, Exit - Side})
    {
        if (FVector::DotProduct(Gate - Start, Unit.Breach.Direction) <= 70.0
            || !ClearLeg(Start, Gate) || !CanAdvancePursuit(Gate, Unit.Location)
            || !HasClearStrike(Gate, Unit.Location) || !ClearLeg(Gate, Approach(Gate)))
        {
            continue;
        }
        Waypoint = Gate;
        return true;
    }
    return false;
}

bool ARiverlightNeonBattleDirector::HasJuggleFlightClearance() const
{
    if (!IsValid(Pilot.Get()) || !Pilot->IsInFlight())
    {
        return false;
    }
    const double HalfHeight = Pilot->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const FVector Foot = Pilot->GetActorLocation() - FVector(0, 0, HalfHeight);
    return HasClearStrike(Foot + FVector(0, 0, 9), Foot - FVector(0, 0, 43));
}

bool ARiverlightNeonBattleDirector::CanBufferJuggleFollowUp(bool bFinisher) const
{
    if (!Juggle)
    {
        // Ordinary pursuits keep their speed and catch distance. Reserve the press for the locked rival.
        FVector Location;
        FVector Velocity;
        return !bFinisher && PursuitFollowUpUntil < 0.f && PursuitWeapon == ERiverlightNeonWeapon::Unarmed
            && ReadPursuit(Location, Velocity)
            && !IsPracticeUnit(Units[PursuitSlot]) && Location.Z >= GetUnitGroundZ(Units[PursuitSlot]) + 9.0;
    }
    if (!ReadJuggleTarget(3.0))
    {
        return false;
    }
    return bFinisher ? Juggle->Phase == EJugglePhase::Slam
            || (bRequestedAttack && PendingStrike == EStrike::JuggleRehit)
        : Juggle->Phase == EJugglePhase::Pursuit || Juggle->Phase == EJugglePhase::Rehit;
}

void ARiverlightNeonBattleDirector::SeedJuggle(FUnit& Unit, const FVector& Aim)
{
    if (Unit.Health <= 0)
    {
        return;
    }
    FVector Planar = Aim.GetSafeNormal2D();
    if (Planar.IsNearlyZero())
    {
        Planar = (Unit.Location - Pilot->GetActorLocation()).GetSafeNormal2D();
    }
    const bool bPractice = IsPracticeUnit(Unit);
    if (bPractice)
    {
        // Loft across the mat instead of sending the teaching partner into the gate or shelter.
        const FVector Inward = (FVector(-1190.0, 48.0, 0.0) - Unit.Location).GetSafeNormal2D();
        Planar = Inward.IsNearlyZero() ? -FVector::ForwardVector : Inward;
    }
    Unit.Velocity = Planar * (bPractice ? 330.0 : 735.0) + FVector(0, 0, bPractice ? 890.0 : 1020.0);
    Unit.LaunchClock = 1.55f;
    Unit.bPursuedThisLaunch = false;
    Juggle.Emplace(FJuggleWindow{
        static_cast<int32>(&Unit - Units.GetData()), Unit.SpawnSerial, Unit.PlayerLaunchSerial,
        EJugglePhase::Loft, Elapsed + LiftWindow});
    if (!bPractice)
    {
        UE_LOG(LogRiverlightNeonJuggle, Display, TEXT("Neon loft spawn=%llu launch=%llu at=%s."),
            Unit.SpawnSerial, Unit.PlayerLaunchSerial, *Unit.Location.ToCompactString());
    }
}

TOptional<ARiverlightNeonBattleDirector::EStrike> ARiverlightNeonBattleDirector::TryBeginJuggleFollowUp(
    bool bFinisher, const FVector& Aim)
{
    const auto Phase = bFinisher ? EJugglePhase::Slam : EJugglePhase::Rehit;
    if (!Juggle || Juggle->Phase != Phase || !CanBeginAttack() || !HasJuggleFlightClearance())
    {
        return {};
    }
    const auto* Unit = ReadJuggleTarget(MinimumFollowHeight);
    const FVector Origin = Pilot->GetActorLocation();
    if (!Unit)
    {
        CancelJuggle();
        return {};
    }
    const FVector View = Aim.GetSafeNormal();
    const FVector ToTarget = (Unit->Location - Origin).GetSafeNormal();
    const bool bCityFinisher = bFinisher && !IsPracticeUnit(*Unit);
    const bool bDrive = bCityFinisher && View.Z > SlamAimZ && !View.IsNearlyZero();
    if (FVector::DistSquared(Origin, Unit->Location) > FMath::Square(bCityFinisher ? 475.0 : bFinisher ? 555.0 : 465.0)
        || (!bCityFinisher && FVector::DotProduct(View, ToTarget) < .18)
        || !HasClearStrike(Origin, Unit->Location))
    {
        CancelJuggle();
        return {};
    }
    const EStrike Strike = bDrive ? EStrike::JuggleDrive : bFinisher ? EStrike::JuggleSlam : EStrike::JuggleRehit;
    const auto& Profile = GetStrikeProfile(Strike);
    if (Elapsed + Profile.Startup + .017f > Juggle->Until)
    {
        CancelJuggle();
        return {};
    }
    PendingStrike = Strike;
    PendingTapBeat = ETapBeat::None;
    bRequestedAttack = true;
    PendingAttackTime = Profile.Startup;
    PilotCooldown = Profile.Cooldown;
    AttackAim = bDrive ? View : ToTarget;
    return PendingStrike;
}

bool ARiverlightNeonBattleDirector::HitJuggleFollowUp(EStrike Strike, const FVector& Origin)
{
    const bool bDrive = Strike == EStrike::JuggleDrive;
    const bool bFinisher = bDrive || Strike == EStrike::JuggleSlam;
    const auto Phase = bFinisher ? EJugglePhase::Slam : EJugglePhase::Rehit;
    const auto* Candidate = ReadJuggleTarget(MinimumFollowHeight);
    const bool bCityFinisher = Candidate && bFinisher && !IsPracticeUnit(*Candidate);
    if (!Candidate || Juggle->Phase != Phase || !HasJuggleFlightClearance() || bGuard || Pilot->IsNeonBattleLaunched()
        || (!bCityFinisher && FVector::DotProduct(Pilot->GetNeonCombatAim(),
            (Candidate->Location - Pilot->GetActorLocation()).GetSafeNormal()) < -.04)
        || FVector::DistSquared(Candidate->Location, Origin) > FMath::Square(bCityFinisher ? 510.0 : bFinisher ? 610.0 : 525.0)
        || !HasClearStrike(Origin, Candidate->Location))
    {
        CancelJuggle();
        return false;
    }

    auto& Unit = Units[Juggle->Slot];
    const bool bPractice = IsPracticeUnit(Unit);
    const uint64 InputLaunchSerial = Unit.PlayerLaunchSerial;
    const FVector ToTarget = (Unit.Location - Origin).GetSafeNormal2D(UE_SMALL_NUMBER, Unit.Facing);
    const FVector Direction = bDrive ? AttackAim.GetSafeNormal2D(UE_SMALL_NUMBER, ToTarget) : ToTarget;
    const FVector At = Unit.Location;
    ApplyPilotHit(Unit, At - Direction * 80.0, Direction, Strike);
    LastHostileImpactPercent = Unit.ImpactPercent;
    if (bFinisher)
    {
        if (bDrive)
        {
            // Enough hang time to cross the street. The swept body still has to reach each surface.
            Unit.Velocity.Z = 275.0 + FMath::Clamp(AttackAim.Z, SlamAimZ, .66) * 590.0;
            AirDriveLaunchSerial = Unit.PlayerLaunchSerial;
            AirDriveWeapon = ERiverlightNeonWeapon::Unarmed;
            AirDriveBreachCueUntil = -1.f;
            AirDriveCrossedCueUntil = -1.f;
            AirDriveOpening.Reset();
        }
        else
        {
            Unit.Velocity.Z = bPractice ? -1720.0 : -3180.0;
            if (bPractice)
            {
                Unit.Velocity.X = Unit.Velocity.Y = 0.0;
                PracticeFinisherSerial = Unit.PlayerLaunchSerial;
            }
        }
        AddFlash(At, bDrive ? Unit.Velocity.GetSafeNormal() : FVector::DownVector, 80.f, 480.f, EFlashStyle::Smash);
        CancelJuggle();
        FinishPursuit(false);
    }
    else
    {
        Unit.Velocity.Z = 700.0;
        Unit.LaunchClock = 2.f;
        Unit.bPursuedThisLaunch = true;
        Juggle->LaunchSerial = Unit.PlayerLaunchSerial;
        Juggle->Phase = EJugglePhase::Slam;
        Juggle->Until = Elapsed + (bPractice ? SlamWindow : .78f);
        PursuitLaunchSerial = Unit.PlayerLaunchSerial;
        PursuitFollowUpUntil = Juggle->Until;
        if (Unit.Health <= 0)
        {
            CancelJuggle();
        }
        AddFlash(At, Direction, 48.f, 230.f, EFlashStyle::Contact);
    }
    if (!bPractice)
    {
        ChargeRailBurst(bFinisher ? 12 : 5);
        UE_LOG(LogRiverlightNeonJuggle, Display,
            TEXT("Neon %s spawn=%llu from_launch=%llu launch=%llu percent=%d at=%s speed=%s."),
            bDrive ? TEXT("air drive") : bFinisher ? TEXT("air slam") : TEXT("air re-hit"),
            Unit.SpawnSerial, InputLaunchSerial, Unit.PlayerLaunchSerial, Unit.ImpactPercent,
            *At.ToCompactString(), *Unit.Velocity.ToCompactString());
    }
    if (auto* Sound = bFinisher ? SmashImpact.Get() : JabImpact.Get())
    {
        UGameplayStatics::PlaySoundAtLocation(this, Sound, At, .91f, bFinisher ? .70f : .95f);
    }
    return true;
}

bool ARiverlightNeonBattleDirector::TryTrackedJuggleRehit(int32 Slot, const FVector& Contact)
{
    if (!Juggle || Juggle->Phase != EJugglePhase::Rehit || Juggle->Slot != Slot)
    {
        return false;
    }
    if (HitJuggleFollowUp(EStrike::JuggleRehit, Contact))
    {
        PilotCooldown = GetStrikeProfile(EStrike::JuggleRehit).Cooldown;
        return true;
    }
    return false;
}

void ARiverlightNeonBattleDirector::FinishPracticeLanding(const FUnit& Unit)
{
    if (IsPracticeUnit(Unit) && PracticeFinisherSerial != 0 && Unit.PlayerLaunchSerial == PracticeFinisherSerial)
    {
        ++PracticeCompletions;
        PracticeCompletionRemaining = 2.4f;
        PracticeFinisherSerial = 0;
    }
}
