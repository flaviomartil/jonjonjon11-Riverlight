#include "RiverlightNeonWeapons.h"

#include "RiverlightFlightSurveyor.h"
#include "RiverlightNeonBattleDirector.h"
#include "RiverlightNeonBattleCity.h"
#include "RiverlightNeonWeaponStyle.inl"
#include "RiverlightSkyCombat.h"
#include "Animation/AnimSequence.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Sound/SoundBase.h"

namespace
{
    using EWeapon = ERiverlightNeonWeapon;
    using EMove = ERiverlightNeonWeaponMove;
    using EStrike = ARiverlightNeonBattleDirector::EStrike;

    struct FMove
    {
        const TCHAR* Clip;
        int32 Frames;
        int32 ContactStart;
        int32 ContactEnd;
    };

    constexpr FMove Moves[] = {
        {TEXT("MM_NeonStaffSweep"), 14, 5, 8},
        {TEXT("MM_NeonStaffThrust"), 13, 4, 6},
        {TEXT("MM_NeonStaffLift"), 16, 6, 9},
        {TEXT("MM_NeonStaffWheel"), 19, 7, 12},
        {TEXT("MM_NeonSwordCut"), 13, 4, 7},
        {TEXT("MM_NeonSwordReturn"), 14, 5, 8},
        {TEXT("MM_NeonSwordRise"), 16, 6, 9},
        {TEXT("MM_NeonSwordBreak"), 19, 8, 11},
        {TEXT("MM_NeonGreatSweep"), 18, 7, 11},
        {TEXT("MM_NeonGreatReturn"), 19, 8, 12},
        {TEXT("MM_NeonGreatRise"), 21, 9, 13},
        {TEXT("MM_NeonGreatOverhead"), 24, 11, 14},
    };
    struct FWeaponAirTuning
    {
        double CatchDistance;
        double RehitSpacing;
        double FinishSpacing;
        int32 RehitDamage;
        double RehitAdvance;
        double RehitLift;
        double FinishAdvance;
        double FinishDrop;
        float FinishWindow;
        const TCHAR* RehitName;
        const TCHAR* FinishName;
        const TCHAR* DriveName;
    };

    constexpr FWeaponAirTuning AirTuning[] = {
        {148, 113, 113, 18, 440, 860, 1240, 2580, .88f, TEXT("Air sweep"), TEXT("Falling wheel"), TEXT("Driving wheel")},
        {167, 149, 149, 22, 630, 920, 920, 3340, .93f, TEXT("Air cut"), TEXT("Descending breaker"), TEXT("Forward breaker")},
        {210, 192, 144, 28, 320, 1050, 410, 4200, 1.06f, TEXT("Air cleave"), TEXT("Overhead drop"), TEXT("Overhead drive")},
    };
    static_assert(UE_ARRAY_COUNT(AirTuning) == static_cast<int32>(EWeapon::Count) - 1);

    const FWeaponAirTuning& AirOf(EWeapon Weapon)
    {
        return AirTuning[static_cast<int32>(Weapon) - 1];
    }

    struct FWeaponGroundTuning
    {
        double Range;
        double MinimumDot;
        double OpeningPush;
        double ReturnPush;
        double Lift;
        float RecoilTime;
        float LinkTime;
    };

    constexpr FWeaponGroundTuning GroundTuning[] = {
        {232.0, .33, 92.0, 92.0, 115.0, .55f, .86f},
        {214.0, .46, 172.0, 240.0, 125.0, .50f, .77f},
        {257.0, .38, 225.0, 315.0, 132.0, .61f, .92f},
    };
    static_assert(UE_ARRAY_COUNT(GroundTuning) == static_cast<int32>(EWeapon::Count) - 1);

    const FWeaponGroundTuning& GroundOf(EWeapon Weapon)
    {
        return GroundTuning[static_cast<int32>(Weapon) - 1];
    }

    constexpr float FrameSeconds = 1.f / 30.f;
    constexpr float GreatBraceOpeningSeconds = 1.15f;
    constexpr float GreatBraceSetupSeconds = .18f;
    constexpr float GreatBraceAirCueGapSeconds = .86f;
    constexpr double GreatBraceAimDot = .30;
    const TCHAR* const GuardClips[] = {
        TEXT("MM_NeonStaffGuard"), TEXT("MM_NeonSwordGuard"), TEXT("MM_NeonGreatGuard")
    };
    static_assert(UE_ARRAY_COUNT(Moves) == (static_cast<int32>(EWeapon::Count) - 1) * RiverlightNeonWeapons::MoveCount);
    static_assert(UE_ARRAY_COUNT(GuardClips) == static_cast<int32>(EWeapon::Count) - 1);
    static_assert(static_cast<int32>(EStrike::GreatOverhead) - static_cast<int32>(EStrike::StaffSweep) + 1
        == UE_ARRAY_COUNT(Moves));

    EStrike StrikeOf(EWeapon Weapon, EMove Move)
    {
        return static_cast<EStrike>(static_cast<int32>(EStrike::StaffSweep) + RiverlightNeonWeapons::MoveIndex(Weapon, Move));
    }

    const RiverlightNeonWeaponStyle::FKit& KitOf(EWeapon Weapon)
    {
        check(Weapon > EWeapon::Unarmed && Weapon < EWeapon::Count);
        return RiverlightNeonWeaponStyle::Kits[static_cast<int32>(Weapon) - 1];
    }

    FTransform MakeGrip(const FTransform& Right, const FVector& Forward)
    {
        return FTransform(FRotationMatrix::MakeFromXZ(Forward, Right.GetUnitAxis(EAxis::Z)).ToQuat(),
            Right.GetLocation());
    }
}

void ARiverlightNeonBattleDirector::RecordWeaponBlock(
    int32 AttackerSlot, double Facing, bool bHeavy, const FVector& Contact)
{
    if (GuardWeapon == EWeapon::Unarmed || bWeaponGuardSpent || !CanPilotContact(AttackerSlot)
        || (Pilot->IsNeonXRActive() && FApp::UseVRFocus() && !FApp::HasVRFocus()))
    {
        return;
    }
    const float Held = Elapsed - GuardRaisedAt;
    const bool bStaff = GuardWeapon == EWeapon::Staff && !bHeavy;
    const bool bSword = GuardWeapon == EWeapon::Sword && Held <= .17f && Facing >= .54;
    const bool bGreat = GuardWeapon == EWeapon::Greatsword && bHeavy && Held >= .14f && Facing >= GreatBraceAimDot;
    if (!bStaff && !bSword && !bGreat)
    {
        return;
    }

    auto& Attacker = Units[AttackerSlot];
    const float Opening = bGreat ? GreatBraceOpeningSeconds : bSword ? .90f : .82f;
    bWeaponGuardSpent = true;
    WeaponCounter.Emplace(FWeaponCounter{GuardWeapon, AttackerSlot, Attacker.SpawnSerial, Elapsed + Opening});
    Attacker.AttackClock = FMath::Max(Attacker.AttackClock, Opening);
    const float StaggerSeconds = bGreat ? .62f : bSword ? .58f : .32f;
    Attacker.RecoveryPoseClock = FMath::Max(Attacker.RecoveryPoseClock, StaggerSeconds);
    if (bGreat && Attacker.Move == ERivalMove::Dive && !IsPracticeUnit(Attacker)
        && HasUpperAirPressure(Pilot->GetActorLocation()))
    {
        // Let the brace winner use the opening before the waiting Gliders take their turn.
        NextUpperAirCue = FMath::Max(NextUpperAirCue, Elapsed + GreatBraceAirCueGapSeconds);
        UE_LOG(LogTemp, Display, TEXT("Neon greatsword brace held the upper air lane spawn=%llu next_cue_in=%.2f."),
            Attacker.SpawnSerial, NextUpperAirCue - Elapsed);
    }
    PilotCooldown = FMath::Min(PilotCooldown, .12f);
    const FVector TowardAttacker = (Attacker.Location - Contact).GetSafeNormal();
    AddFlash(Contact, TowardAttacker, bGreat ? 65.f : 47.f, bSword ? 180.f : 115.f,
        bGreat ? EFlashStyle::Smash : EFlashStyle::Contact);
    if (JabImpact)
    {
        UGameplayStatics::PlaySoundAtLocation(this, JabImpact.Get(), Contact, .66f, bGreat ? .61f : bSword ? 1.30f : 1.05f);
    }
    UE_LOG(LogTemp, Display, TEXT("Neon weapon block weapon=%u attacker=%d spawn=%llu practice=%d."),
        static_cast<uint32>(GuardWeapon), AttackerSlot, Attacker.SpawnSerial, IsPracticeUnit(Attacker));
    if (bGreat)
    {
        const FVector Threat = (Attacker.Location - Pilot->GetActorLocation()).GetSafeNormal();
        UE_LOG(LogTemp, Display, TEXT("Neon greatsword brace aim spawn=%llu facing=%.2f threat=%s."),
            Attacker.SpawnSerial, Facing, *Threat.ToCompactString());
    }
}

TOptional<EMove> ARiverlightNeonBattleDirector::GetWeaponCounterMove(EWeapon Weapon, uint64* Spawn,
    FVector* AttackerAim) const
{
    if (!WeaponCounter || WeaponCounter->Weapon != Weapon || Elapsed > WeaponCounter->Until
        || !CanPilotContact(WeaponCounter->Slot) || Units[WeaponCounter->Slot].SpawnSerial != WeaponCounter->Spawn)
    {
        return {};
    }
    if (Spawn)
    {
        *Spawn = WeaponCounter->Spawn;
    }
    if (AttackerAim && IsValid(Pilot.Get()))
    {
        *AttackerAim = (Units[WeaponCounter->Slot].Location - Pilot->GetActorLocation()).GetSafeNormal();
    }
    return Weapon == EWeapon::Greatsword ? EMove::Power : EMove::Return;
}

const TCHAR* ARiverlightNeonBattleDirector::GetWeaponGuardCue(EWeapon Weapon) const
{
    const bool bCounter = GetWeaponCounterMove(Weapon).IsSet();
    if (!bCounter && (!bGuard || GuardWeapon != Weapon))
    {
        return nullptr;
    }
    switch (Weapon)
    {
        case EWeapon::Staff: return bCounter ? TEXT("Staff deflect  |  Thrust ready") : TEXT("Bo staff  |  Wide guard");
        case EWeapon::Sword: return bCounter ? TEXT("Sword parry  |  Return cut ready") : TEXT("Single sword  |  Timed parry");
        case EWeapon::Greatsword: return bCounter ? TEXT("Heavy blow braced  |  Overhead ready") : TEXT("Greatsword  |  Brace for heavy blow");
        default: return nullptr;
    }
}

double ARiverlightNeonBattleDirector::GetPursuitCatchDistance(bool bHeadset) const
{
    if (!IsJugglePursuit())
    {
        return 355.0;
    }
    if (!bHeadset && PursuitWeapon != EWeapon::Unarmed
        && (IsBreachPursuit() || Juggle->LoftWeapon == PursuitWeapon))
    {
        const double CatchDistance = AirOf(PursuitWeapon).CatchDistance;
        return IsBreachPursuit() ? CatchDistance : CatchDistance - 22.0;
    }
    return bHeadset ? 194.0 : 248.0;
}

bool ARiverlightNeonBattleDirector::ReadAirFollowVelocity(const FVector& From, FVector& Velocity) const
{
    if (!Juggle || bGuard || (Juggle->Phase != EJugglePhase::Rehit
        && Juggle->Phase != EJugglePhase::Slam) || !HasJuggleFlightClearance())
    {
        return false;
    }
    const auto* Target = ReadJuggleTarget(42.0);
    if (!Target || (IsPracticeUnit(*Target) && PursuitWeapon == EWeapon::Unarmed)
        || !HasPursuitCatchClearance(Target->Location))
    {
        return false;
    }
    const FVector Offset = Target->Location - From;
    const FVector ToTarget = Offset.GetSafeNormal2D();
    const bool bAimingFinisher = Juggle->Phase == EJugglePhase::Slam && PursuitWeapon == EWeapon::Unarmed;
    if (ToTarget.IsNearlyZero() || Offset.SizeSquared() > FMath::Square(430.0)
        || (!bAimingFinisher && FVector::DotProduct(Pilot->GetNeonCombatAim(), Offset.GetSafeNormal()) < .20))
    {
        return false;
    }
    double Spacing = 218.0;
    if (PursuitWeapon != EWeapon::Unarmed)
    {
        const auto& Air = AirOf(PursuitWeapon);
        // An overhead finish swings through a shorter lane than its rising air cleave.
        Spacing = Juggle->Phase == EJugglePhase::Slam ? Air.FinishSpacing : Air.RehitSpacing;
    }
    const FVector Correction = (Offset - ToTarget * Spacing).GetClampedToMaxSize(175.0) * 8.0;
    Velocity = (Target->Velocity + Correction).GetClampedToMaxSize(9200.0);
    return true;
}

bool ARiverlightNeonBattleDirector::CanLinkNeonWeapon(EWeapon Weapon, EMove Move, const FVector& Aim) const
{
    if (!WeaponGroundLink || WeaponGroundLink->Weapon != Weapon || Elapsed > WeaponGroundLink->Until || !IsValid(Pilot.Get())
        || !Pilot->GetCharacterMovement()->IsMovingOnGround() || !CanPilotContact(WeaponGroundLink->Slot))
    {
        return false;
    }
    const auto& Link = *WeaponGroundLink;
    const auto& Tuning = GroundOf(Weapon);
    const bool bMatchingMove = Link.bReturned ? Move == EMove::Lift || Move == EMove::Power : Move == EMove::Return;
    const FUnit& Unit = Units[Link.Slot];
    const FVector Offset = Unit.Location - Pilot->GetActorLocation();
    return bMatchingMove && Unit.SpawnSerial == Link.Spawn && Unit.PlayerLaunchSerial == Link.Launch
        && Offset.SizeSquared() <= FMath::Square(Tuning.Range)
        && FVector::DotProduct(Aim.GetSafeNormal2D(), Offset.GetSafeNormal2D()) >= Tuning.MinimumDot
        && HasClearStrike(Pilot->GetActorLocation(), Unit.Location);
}

bool ARiverlightNeonBattleDirector::CanBufferWeaponAirLink(EWeapon Weapon, EMove Move) const
{
    if (Weapon == EWeapon::Unarmed || Weapon != PursuitWeapon || !Juggle
        || (!Juggle->bThroughBreach && Juggle->LoftWeapon != Weapon) || !ReadJuggleTarget(3.0))
    {
        return false;
    }
    if (Move == EMove::Open)
    {
        return Juggle->Phase == EJugglePhase::Pursuit || Juggle->Phase == EJugglePhase::Rehit;
    }
    return Move == EMove::Power && (Juggle->Phase == EJugglePhase::Slam
        || (ActiveWeapon && ActiveWeapon->AirLink && !ActiveWeapon->AirLink->bFinisher));
}

const ARiverlightNeonBattleDirector::FUnit* ARiverlightNeonBattleDirector::ReadWeaponAirLink(const FWeaponAirLink& Link) const
{
    const auto Phase = Link.bFinisher ? EJugglePhase::Slam : EJugglePhase::Rehit;
    if (!Juggle || Juggle->Slot != Link.Slot || Juggle->SpawnSerial != Link.SpawnSerial
        || Juggle->LaunchSerial != Link.LaunchSerial || Juggle->Phase != Phase || !HasJuggleFlightClearance())
    {
        return nullptr;
    }
    const auto* Target = ReadJuggleTarget(42.0);
    return Target && HasPursuitCatchClearance(Target->Location) ? Target : nullptr;
}

bool ARiverlightNeonBattleDirector::BeginNeonWeapon(EWeapon Weapon, EMove Move,
    const FTransform& Pose, const FVector& Aim, bool bAirLinkOnly, uint64 CounterSpawn, const FVector& DriveAim)
{
    if (!HasAuthority() || !CanBeginAttack() || Pilot->IsNeonBattleLaunched() || Pilot->IsNeonWallRunning()
        || Pilot->IsNeonPursuing() || Pilot->IsNeonVaulting() || Pilot->IsNeonLedgeTraversing())
    {
        return false;
    }
    const auto& Profile = GetStrikeProfile(StrikeOf(Weapon, Move));
    if (bAirLinkOnly)
    {
        if (!CanBufferWeaponAirLink(Weapon, Move))
        {
            return false;
        }
        const FWeaponAirLink Link{Juggle->Slot, Juggle->SpawnSerial, Juggle->LaunchSerial, Move == EMove::Power, DriveAim};
        const auto* Target = ReadWeaponAirLink(Link);
        const auto& Timing = Moves[RiverlightNeonWeapons::MoveIndex(Weapon, Move)];
        if (!Target || Elapsed + Timing.ContactStart * FrameSeconds >= Juggle->Until
            || FVector::DistSquared(Pilot->GetActorLocation(), Target->Location) > FMath::Square(AirOf(Weapon).CatchDistance + 78.0)
            || FVector::DotProduct(Aim, (Target->Location - Pilot->GetActorLocation()).GetSafeNormal()) < .20)
        {
            return false;
        }
        ActiveWeapon.Emplace(FWeaponAction{Weapon, Move, Pose, Aim});
        ActiveWeapon->AirLink = Link;
        UE_LOG(LogTemp, Display, TEXT("Neon weapon air start weapon=%u spawn=%llu launch=%llu finish=%d."),
            static_cast<uint32>(Weapon), Link.SpawnSerial, Link.LaunchSerial, Link.bFinisher);
        CancelWeaponCounter();
        PilotCooldown = Profile.Cooldown;
        return true;
    }

    if (CounterSpawn != 0)
    {
        uint64 CurrentSpawn = 0;
        const auto Counter = GetWeaponCounterMove(Weapon, &CurrentSpawn);
        if (!Counter || Counter.GetValue() != Move || CurrentSpawn != CounterSpawn)
        {
            return false;
        }
    }
    const bool bGroundLink = CounterSpawn == 0 && CanLinkNeonWeapon(Weapon, Move, Aim);
    if (Move == EMove::Return && CounterSpawn == 0 && !bGroundLink)
    {
        return false;
    }
    BeginSiege(TEXT("weapon"));
    CancelJuggle();
    ActiveWeapon.Emplace(FWeaponAction{Weapon, Move, Pose, Aim});
    ActiveWeapon->CounterSpawn = CounterSpawn;
    if (CounterSpawn != 0)
    {
        const FUnit& Attacker = Units[WeaponCounter->Slot];
        const FVector Toward = Attacker.Location - Pilot->GetActorLocation();
        if (Weapon == EWeapon::Greatsword && !Pilot->IsNeonXRActive()
            && !IsPracticeUnit(Attacker) && FVector::DotProduct(Aim, Toward.GetSafeNormal()) >= GreatBraceAimDot
            && HasClearStrike(Pilot->GetActorLocation(), Attacker.Location))
        {
            if (Pilot->IsInFlight())
            {
                const double Advance = FMath::Clamp(Toward.Size2D() - 135.0, 0.0, 75.0);
                const double Rise = FMath::Clamp(Toward.Z - 65.0, 0.0, 90.0);
                ActiveWeapon->CounterSetupOffset = (Toward.GetSafeNormal2D() * Advance + FVector(0, 0, Rise))
                    .GetClampedToMaxSize(100.0);
            }
            else if (Pilot->GetCharacterMovement()->IsMovingOnGround())
            {
                const double Advance = FMath::Clamp(Toward.Size2D() - 125.0, 0.0, 44.0);
                ActiveWeapon->CounterSetupOffset = Toward.GetSafeNormal2D() * Advance;
            }
        }
        UE_LOG(LogTemp, Display, TEXT("Neon weapon counter start spawn=%llu weapon=%u move=%u."),
            CounterSpawn, static_cast<uint32>(Weapon), static_cast<uint32>(Move));
        if (Weapon == EWeapon::Greatsword)
        {
            UE_LOG(LogTemp, Display, TEXT("Neon greatsword return aim spawn=%llu from=%s target=%s aim=%s setup=%s."),
                CounterSpawn, *Pilot->GetActorLocation().ToCompactString(), *Attacker.Location.ToCompactString(), *Aim.ToCompactString(),
                *ActiveWeapon->CounterSetupOffset.ToCompactString());
        }
    }
    if (bGroundLink)
    {
        ActiveWeapon->GroundFollowUpSpawn = WeaponGroundLink->Spawn;
        ActiveWeapon->GroundFollowUpLaunch = WeaponGroundLink->Launch;
    }
    ClearWeaponGroundLink();
    CancelWeaponCounter();
    PilotCooldown = Profile.Cooldown;
    FinishPursuit(false);
    return true;
}

void ARiverlightNeonBattleDirector::CancelNeonWeapon(const TCHAR* Reason)
{
    if (Reason && ActiveWeapon && ActiveWeapon->CounterSpawn != 0)
    {
        UE_LOG(LogTemp, Display, TEXT("Neon weapon counter cleared spawn=%llu age=%.3f reason=%s."),
            ActiveWeapon->CounterSpawn, ActiveWeapon->Elapsed, Reason);
    }
    ActiveWeapon.Reset();
}

void ARiverlightNeonBattleDirector::ReportNeonWeaponPoseUnavailable(const TCHAR* Reason)
{
    if (ActiveWeapon && ActiveWeapon->CounterSpawn != 0 && !ActiveWeapon->bCounterPoseWarningLogged)
    {
        ActiveWeapon->bCounterPoseWarningLogged = true;
        UE_LOG(LogTemp, Display, TEXT("Neon weapon counter waiting for pose spawn=%llu age=%.3f reason=%s."),
            ActiveWeapon->CounterSpawn, ActiveWeapon->Elapsed, Reason);
    }
}

void ARiverlightNeonBattleDirector::AdvanceNeonWeapon(const FTransform& Pose, float DeltaSeconds)
{
    if (!ActiveWeapon)
    {
        return;
    }
    auto& Action = ActiveWeapon.GetValue();
    if (DeltaSeconds <= SMALL_NUMBER)
    {
        return;
    }
    const bool bValidPilot = IsValid(Pilot.Get()) && PilotHealth > 0;
    const bool bLaunched = bValidPilot && Pilot->IsNeonBattleLaunched();
    const double GripDelta = FVector::Dist(Action.Previous.GetLocation(), Pose.GetLocation());
    const bool bFirstCounterPose = Action.CounterSpawn != 0 && Action.Elapsed <= SMALL_NUMBER;
    if (bFirstCounterPose && bValidPilot && !bGuard && !bLaunched && !Pose.ContainsNaN())
    {
        // Guard and attack evaluate different montages. Seed the counter from the first
        // live attack pose before contact opens so the guard pose does not form a sweep.
        Action.Previous = Pose;
        UE_LOG(LogTemp, Display, TEXT("Neon weapon counter first pose spawn=%llu grip_transition_cm=%.2f."),
            Action.CounterSpawn, GripDelta);
    }
    if (!bValidPilot || bGuard || bLaunched || Pose.ContainsNaN() || (!bFirstCounterPose && GripDelta > 175.0))
    {
        if (Action.CounterSpawn != 0)
        {
            UE_LOG(LogTemp, Display,
                TEXT("Neon weapon counter interrupted spawn=%llu age=%.3f valid=%d guard=%d launched=%d grip_delta_cm=%.2f."),
                Action.CounterSpawn, Action.Elapsed, bValidPilot, bGuard, bLaunched, GripDelta);
        }
        CancelNeonWeapon();
        return;
    }

    const FMove& Move = Moves[RiverlightNeonWeapons::MoveIndex(Action.Weapon, Action.Move)];
    const float ContactStart = Move.ContactStart * FrameSeconds;
    const float ContactEnd = Move.ContactEnd * FrameSeconds;
    const float OldAge = Action.Elapsed;
    Action.Elapsed += DeltaSeconds;
    FTransform Current = Pose;
    if (OldAge < GreatBraceSetupSeconds && !Action.CounterSetupOffset.IsNearlyZero())
    {
        const float Fraction = (FMath::Min(Action.Elapsed, GreatBraceSetupSeconds) - OldAge) / GreatBraceSetupSeconds;
        const FVector From = Pilot->GetActorLocation();
        const FVector To = From + Action.CounterSetupOffset * Fraction;
        const bool bRoom = Pilot->IsInFlight() ? Pilot->HasNeonPursuitRoom(From, To)
            : Pilot->GetCharacterMovement()->IsMovingOnGround() && Pilot->HasNeonGroundStepSupport(To);
        if (CanAdvancePursuit(From, To) && bRoom)
        {
            FHitResult Hit;
            Pilot->SetActorLocation(To, true, &Hit, ETeleportType::None);
            const FVector At = Pilot->GetActorLocation();
            Current.AddToTranslation(At - From);
            if (Hit.bBlockingHit)
            {
                Action.CounterSetupOffset = FVector::ZeroVector;
                UE_LOG(LogTemp, Display, TEXT("Neon greatsword return setup blocked spawn=%llu at=%s surface=%s item=%d."),
                    Action.CounterSpawn, *At.ToCompactString(), *GetNameSafe(Hit.GetComponent()), Hit.Item);
            }
            else if (Action.Elapsed >= GreatBraceSetupSeconds)
            {
                UE_LOG(LogTemp, Display, TEXT("Neon greatsword return setup reached spawn=%llu at=%s."),
                    Action.CounterSpawn, *At.ToCompactString());
            }
        }
        else
        {
            Action.CounterSetupOffset = FVector::ZeroVector;
            UE_LOG(LogTemp, Display, TEXT("Neon greatsword return setup lacked clearance spawn=%llu at=%s."),
                Action.CounterSpawn, *From.ToCompactString());
        }
    }
    if (Action.Elapsed > ContactStart && OldAge < ContactEnd)
    {
        FTransform From, To;
        From.Blend(Action.Previous, Current, FMath::Clamp((ContactStart - OldAge) / DeltaSeconds, 0.f, 1.f));
        To.Blend(Action.Previous, Current, FMath::Clamp((ContactEnd - OldAge) / DeltaSeconds, 0.f, 1.f));
        SweepNeonWeapon(Action, From, To);
    }
    Action.Previous = Current;
    if (Action.Elapsed >= ContactEnd)
    {
        if (Action.CounterSpawn != 0 && Action.Contacts.IsEmpty())
        {
            const double Distance = Action.CounterBladeClosestCm < TNumericLimits<double>::Max()
                ? Action.CounterBladeClosestCm : -1.0;
            UE_LOG(LogTemp, Display, TEXT("Neon weapon counter miss spawn=%llu weapon=%u blade_nearest_cm=%.2f world_contact=%d."),
                Action.CounterSpawn, static_cast<uint32>(Action.Weapon), Distance, Action.bStoppedByWorld);
        }
        if (Action.AirLink && Action.Contacts.IsEmpty())
        {
            UE_LOG(LogTemp, Display, TEXT("Neon weapon air miss weapon=%u spawn=%llu launch=%llu finish=%d."),
                static_cast<uint32>(Action.Weapon), Action.AirLink->SpawnSerial, Action.AirLink->LaunchSerial, Action.AirLink->bFinisher);
            CancelJuggle();
            FinishPursuit(false);
        }
        CancelNeonWeapon();
    }
}

bool ARiverlightNeonBattleDirector::TryTrackedNeonWeapon(EWeapon Weapon, EMove Move,
    const FTransform& From, const FTransform& To, const FVector& Aim)
{
    if (!HasAuthority() || !CanBeginAttack() || Pilot->IsNeonBattleLaunched()
        || Pilot->IsNeonPursuing() || Pilot->IsNeonVaulting() || Pilot->IsNeonLedgeTraversing())
    {
        return false;
    }

    const auto Counter = GetWeaponCounterMove(Weapon);
    const EMove CommittedMove = Counter.Get(Move);
    const EStrike Strike = StrikeOf(Weapon, CommittedMove);
    FWeaponAction Action{Weapon, CommittedMove, From, Aim};
    if (Counter)
    {
        Action.CounterSpawn = WeaponCounter->Spawn;
    }
    if (!SweepNeonWeapon(Action, From, To))
    {
        return false;
    }
    CancelWeaponCounter();
    PilotCooldown = GetStrikeProfile(Strike).Cooldown;
    FinishPursuit(false);
    return true;
}

void ARiverlightNeonBattleDirector::ApplyWeaponAirLink(FWeaponAction& Action, EStrike Strike,
    const FVector& Contact, const FVector& Direction)
{
    const auto& Link = *Action.AirLink;
    auto& Unit = Units[Link.Slot];
    const auto& Air = AirOf(Action.Weapon);
    const FVector At = Unit.Location;
    ApplyPilotHit(Unit, At - Direction * 75.0, Direction, Strike, false, false, false, false,
        Link.bFinisher ? 0 : Air.RehitDamage);
    LastHostileImpactPercent = Unit.ImpactPercent;
    const bool bPractice = IsPracticeUnit(Unit);
    const bool bDrive = Link.bFinisher && !bPractice && !Link.DriveAim.GetSafeNormal2D().IsNearlyZero();
    if (Link.bFinisher)
    {
        if (bDrive)
        {
            // Retain the power strike's damage-scaled speed; the deliberate aim sets its city trajectory.
            Unit.Velocity = Link.DriveAim.GetSafeNormal2D() * Unit.Velocity.Size2D();
            Unit.Velocity.Z = 275.0 + FMath::Clamp(Link.DriveAim.Z, -.45, .66) * 590.0;
            AirDriveLaunchSerial = Unit.PlayerLaunchSerial;
            AirDriveWeapon = Action.Weapon;
            AirDriveBreachCueUntil = AirDriveCrossedCueUntil = -1.f;
            AirDriveOpening.Reset();
        }
        else
        {
            Unit.Velocity = Direction * (bPractice ? 320.0 : Air.FinishAdvance)
                - FVector(0, 0, bPractice ? 1730.0 : Air.FinishDrop);
        }
        Unit.LaunchClock = 2.9f;
        if (bPractice)
        {
            PracticeFinisherSerial = Unit.PlayerLaunchSerial;
        }
        else if (Action.Weapon == EWeapon::Staff)
        {
            Unit.StaffWheelLaunchSerial = Unit.PlayerLaunchSerial;
        }
        AddFlash(At, Unit.Velocity.GetSafeNormal(), 80.f, 480.f, EFlashStyle::Smash);
        ChargeRailBurst(12);
        CancelJuggle();
        FinishPursuit(false);
    }
    else
    {
        Unit.Velocity = Direction * Air.RehitAdvance + FVector(0, 0, Air.RehitLift);
        Unit.LaunchClock = 2.2f;
        Unit.bPursuedThisLaunch = true;
        if (Unit.Health > 0)
        {
            Juggle->LaunchSerial = Unit.PlayerLaunchSerial;
            Juggle->Phase = EJugglePhase::Slam;
            Juggle->Until = Elapsed + Air.FinishWindow;
            PursuitLaunchSerial = Unit.PlayerLaunchSerial;
            PursuitFollowUpUntil = Juggle->Until;
        }
        else
        {
            CancelJuggle();
            FinishPursuit(false);
        }
        AddFlash(At, Direction, 48.f, 228.f, EFlashStyle::Contact);
        ChargeRailBurst(5);
    }
    if (USoundBase* Sound = Link.bFinisher ? SmashImpact.Get() : JabImpact.Get())
    {
        UGameplayStatics::PlaySoundAtLocation(this, Sound, Contact, .86f, Link.bFinisher ? .72f : 1.04f);
    }
    UE_LOG(LogTemp, Display, TEXT("Neon weapon air contact weapon=%u spawn=%llu from_launch=%llu launch=%llu finish=%d practice=%d velocity=%s drive=%d."),
        static_cast<uint32>(Action.Weapon), Link.SpawnSerial, Link.LaunchSerial, Unit.PlayerLaunchSerial,
        Link.bFinisher, bPractice, *Unit.Velocity.ToCompactString(), bDrive);
}

bool ARiverlightNeonBattleDirector::SweepNeonWeapon(FWeaponAction& Action,
    const FTransform& From, const FTransform& To)
{
    const auto& Kit = KitOf(Action.Weapon);
    const EStrike Strike = StrikeOf(Action.Weapon, Action.Move);
    const auto& Profile = GetStrikeProfile(Strike);
    if (!GetWorld() || From.ContainsNaN() || To.ContainsNaN() || Action.bStoppedByWorld
        || (Action.AirLink && (!Action.Contacts.IsEmpty() || !ReadWeaponAirLink(*Action.AirLink))))
    {
        return false;
    }

    constexpr int32 Points = 17;
    const double Rear = Action.Weapon == EWeapon::Staff ? Kit.RearX : Kit.LeftGripX + 15.0;
    const double WeaponRadius = Action.Weapon == EWeapon::Greatsword ? 15.0 : 9.0;
    constexpr double BodyRadius = 46.0;
    const FVector Palm = To.GetLocation();
    const FVector Aim = Action.Aim.GetSafeNormal2D();
    FCollisionObjectQueryParams Geometry(ECC_WorldStatic);
    Geometry.AddObjectTypesToQuery(ECC_WorldDynamic);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NeonWeaponSweep), false, this);
    Query.AddIgnoredActor(Pilot.Get());

    struct FTrack
    {
        FVector Start;
        FVector Delta;
    };
    FTrack Tracks[Points];
    FHitResult FirstWorld;
    FVector WorldDirection = FVector::ZeroVector;
    double FirstWorldTime = 2.0;
    bool bHasSweep = false;
    for (int32 Index = 0; Index < Points; ++Index)
    {
        const FVector Local(FMath::Lerp(Rear, Kit.TipX, Index / double(Points - 1)), 0, 0);
        const FVector Start = From.TransformPositionNoScale(Local);
        const FVector End = To.TransformPositionNoScale(Local);
        Tracks[Index] = {Start, End - Start};
        bHasSweep |= !Start.Equals(End, 1.0);
        FHitResult Wall;
        if (GetWorld()->SweepSingleByObjectType(Wall, Start, End, FQuat::Identity, Geometry,
            FCollisionShape::MakeSphere(static_cast<float>(WeaponRadius)), Query)
            && Wall.Time < FirstWorldTime)
        {
            FirstWorldTime = Wall.Time;
            FirstWorld = Wall;
            WorldDirection = (End - Start).GetSafeNormal();
        }
    }
    if (bHasSweep)
    {
        BeginSiege(TEXT("weapon_sweep"));
    }

    struct FCandidate { int32 Slot; double Time; FVector Contact; FVector Sweep; };
    TArray<FCandidate, TInlineAllocator<12>> Targets;
    const double RadiusSquared = FMath::Square(WeaponRadius + BodyRadius);
    for (int32 Slot = 0; Slot < Units.Num(); ++Slot)
    {
        const FUnit& Unit = Units[Slot];
        if (Action.Contacts.Num() >= Profile.MaxHits || (Action.AirLink && Slot != Action.AirLink->Slot)
            || (Action.CounterSpawn != 0 && Unit.SpawnSerial != Action.CounterSpawn)
            || (Action.GroundFollowUpSpawn != 0 && (Unit.SpawnSerial != Action.GroundFollowUpSpawn
                || Unit.PlayerLaunchSerial != Action.GroundFollowUpLaunch))
            || !CanPilotContact(Slot) || Action.Contacts.Contains(Unit.SpawnSerial)
            || FVector::DistSquared(Palm, Unit.Location) > FMath::Square(370.0))
        {
            continue;
        }
        FCandidate Best{Slot, 2.0, FVector::ZeroVector, FVector::ZeroVector};
        for (const FTrack& Track : Tracks)
        {
            const double Length = Track.Delta.Size();
            if (Length < 1.0)
            {
                continue;
            }
            if (Action.CounterSpawn != 0)
            {
                const FVector Near = FMath::ClosestPointOnSegment(Unit.Location, Track.Start, Track.Start + Track.Delta);
                Action.CounterBladeClosestCm = FMath::Min(Action.CounterBladeClosestCm, FVector::Dist(Near, Unit.Location));
            }
            const FVector Direction = Track.Delta / Length;
            const FVector Offset = Unit.Location - Track.Start;
            const double Projection = FVector::DotProduct(Offset, Direction);
            const double ChordSquared = RadiusSquared - (Offset - Direction * Projection).SizeSquared();
            if (ChordSquared < 0.0)
            {
                continue;
            }
            const double HalfChord = FMath::Sqrt(ChordSquared);
            const double Time = FMath::Max(0.0, Projection - HalfChord) / Length;
            // Compare all points on the original time axis. A wall stops the entire weapon.
            if (Projection + HalfChord < 0.0 || Time > 1.0 || Time >= FirstWorldTime || Time >= Best.Time)
            {
                continue;
            }
            const FVector Contact = Track.Start + Track.Delta * Time;
            const FVector PalmAtContact = FMath::Lerp(From.GetLocation(), Palm, Time);
            if (HasClearStrike(PalmAtContact, Contact) && HasClearStrike(Contact, Unit.Location))
            {
                Best = {Slot, Time, Contact, Direction.GetSafeNormal2D()};
            }
        }
        if (Best.Time <= 1.0)
        {
            Targets.Add(Best);
        }
    }
    Targets.Sort([](const FCandidate& A, const FCandidate& B)
    {
        return A.Time == B.Time ? A.Slot < B.Slot : A.Time < B.Time;
    });

    int32 Hits = 0;
    for (const FCandidate& Target : Targets)
    {
        if (Action.Contacts.Num() >= Profile.MaxHits)
        {
            break;
        }
        FUnit& Unit = Units[Target.Slot];
        Action.Contacts.Add(Unit.SpawnSerial);
        if (!TryBraceAgainst(Unit, Palm, Strike))
        {
            const bool bStaff = Action.Weapon == EWeapon::Staff;
            const double AimWeight = bStaff && Action.Move == EMove::Power ? .68 : .36;
            const FVector Direction = (Target.Sweep * (1.0 - AimWeight) + Aim * AimWeight).GetSafeNormal2D();
            const FVector Push = Direction.IsNearlyZero() ? Aim : Direction;
            if (Action.AirLink)
            {
                ApplyWeaponAirLink(Action, Strike, Target.Contact, Push);
                return true;
            }
            if (Hits == 0 && TryTrackedJuggleRehit(Target.Slot, Target.Contact))
            {
                return true;
            }
            const bool bCounterHit = Action.CounterSpawn != 0 && Action.CounterSpawn == Unit.SpawnSerial;
            const bool bCanLead = !Action.bFoundLead && Pilot->GetCharacterMovement()->IsMovingOnGround()
                && Unit.Location.Z <= GetUnitGroundZ(Unit) + 35.0;
            const bool bGroundBeat = bCanLead && !Pilot->IsNeonXRActive() && (bStaff || !bCounterHit)
                && (Action.Move == EMove::Open || Action.Move == EMove::Return);
            const bool bDefeated = ApplyPilotHit(Unit, Unit.Location - Push * 75.0, Push, Strike, false, bGroundBeat,
                Action.Move == EMove::Lift && bCanLead, bCounterHit);
            if (bCanLead && !bDefeated)
            {
                Action.bFoundLead = true;
                if (bGroundBeat)
                {
                    // Keep a confirmed lead in reach without flattening each weapon's recoil.
                    const auto& Tuning = GroundOf(Action.Weapon);
                    const bool bReturn = Action.Move == EMove::Return;
                    Unit.Velocity = Push * (bReturn ? Tuning.ReturnPush : Tuning.OpeningPush) + FVector(0.0, 0.0, Tuning.Lift);
                    Unit.LaunchClock = Tuning.RecoilTime;
                    Unit.StructureImpulse = 0.f;
                    WeaponGroundLink.Emplace(FWeaponGroundLink{Action.Weapon, Target.Slot, Unit.SpawnSerial,
                        Unit.PlayerLaunchSerial, Elapsed + Tuning.LinkTime, bReturn});
                    if (bStaff)
                    {
                        UE_LOG(LogTemp, Display, TEXT("Neon staff ground contact move=%u spawn=%llu launch=%llu linked=%d counter=%d practice=%d."),
                            static_cast<uint32>(Action.Move), Unit.SpawnSerial, Unit.PlayerLaunchSerial,
                            Action.GroundFollowUpSpawn != 0, bCounterHit, IsPracticeUnit(Unit));
                    }
                    else
                    {
                        UE_LOG(LogTemp, Display, TEXT("Neon weapon ground contact weapon=%u move=%u spawn=%llu launch=%llu linked=%d practice=%d."),
                            static_cast<uint32>(Action.Weapon), static_cast<uint32>(Action.Move), Unit.SpawnSerial,
                            Unit.PlayerLaunchSerial, Action.GroundFollowUpSpawn != 0, IsPracticeUnit(Unit));
                    }
                }
                else if (Action.Move == EMove::Lift && Juggle && Juggle->Slot == Target.Slot
                    && Juggle->SpawnSerial == Unit.SpawnSerial && Juggle->LaunchSerial == Unit.PlayerLaunchSerial)
                {
                    Juggle->LoftWeapon = Action.Weapon;
                    if (bStaff)
                    {
                        UE_LOG(LogTemp, Display, TEXT("Neon staff lift spawn=%llu from_launch=%llu launch=%llu practice=%d."),
                            Unit.SpawnSerial, Action.GroundFollowUpLaunch, Unit.PlayerLaunchSerial, IsPracticeUnit(Unit));
                    }
                    else
                    {
                        UE_LOG(LogTemp, Display, TEXT("Neon weapon lift weapon=%u spawn=%llu launch=%llu practice=%d."),
                            static_cast<uint32>(Action.Weapon), Unit.SpawnSerial, Unit.PlayerLaunchSerial, IsPracticeUnit(Unit));
                    }
                }
            }
            if (bStaff && Action.Move == EMove::Power && !IsPracticeUnit(Unit))
            {
                Unit.StaffWheelLaunchSerial = Unit.PlayerLaunchSerial;
                UE_LOG(LogTemp, Display, TEXT("Neon staff wheel spawn=%llu launch=%llu at=%s velocity=%s."),
                    Unit.SpawnSerial, Unit.PlayerLaunchSerial, *Unit.Location.ToCompactString(), *Unit.Velocity.ToCompactString());
            }
            if (bCounterHit)
            {
                AddFlash(Target.Contact, Push, 51.f, 145.f, EFlashStyle::Contact);
                UE_LOG(LogTemp, Display, TEXT("Neon weapon counter hit spawn=%llu weapon=%u move=%u."),
                    Action.CounterSpawn, static_cast<uint32>(Action.Weapon), static_cast<uint32>(Action.Move));
            }
            LastHostileImpactPercent = Unit.ImpactPercent;
            if (Hits++ == 0)
            {
                USoundBase* Sound = Action.Move == EMove::Power ? SmashImpact.Get() : JabImpact.Get();
                if (Sound) { UGameplayStatics::PlaySoundAtLocation(this, Sound, Target.Contact); }
            }
        }
        else if (Action.AirLink)
        {
            CancelJuggle();
            FinishPursuit(false);
            return false;
        }
    }
    if (Hits > 0 && !IsDojoTraining())
    {
        ChargeRailBurst(FMath::Min(14, 3 + Hits * 3));
    }

    if (FirstWorldTime <= 1.0)
    {
        Action.bStoppedByWorld = true;
        bool bBrokeNow = false;
        if (!FirstWorld.bStartPenetrating)
        {
            const FVector PalmAtHit = FMath::Lerp(From.GetLocation(), Palm, FirstWorldTime);
            bBrokeNow = !Action.AirLink && !IsDojoTraining() && !IsPilotInSpectrumSanctuary()
                && !IsDojoCourtPosition(PalmAtHit) && !IsDojoCourtPosition(FirstWorld.ImpactPoint)
                && IsValid(City.Get())
                && HasClearStrike(PalmAtHit, FirstWorld.Location)
                && City->BreakContact(FirstWorld, WorldDirection, Profile.CityStrength);
            AddFlash(FirstWorld.ImpactPoint, WorldDirection, bBrokeNow ? 44.f : 23.f, bBrokeNow ? 116.f : 55.f);
            if (CityImpact)
            {
                UGameplayStatics::PlaySoundAtLocation(this, CityImpact.Get(), FirstWorld.ImpactPoint, bBrokeNow ? .72f : .42f);
            }
        }
        UE_LOG(LogTemp, Display, TEXT("Neon weapon surface stop weapon=%u move=%u collider=%s item=%d overlap=%d broke=%d hits_before=%d at=%s."),
            static_cast<uint32>(Action.Weapon), static_cast<uint32>(Action.Move), *GetNameSafe(FirstWorld.GetComponent()),
            FirstWorld.Item, FirstWorld.bStartPenetrating, bBrokeNow, Hits, *FirstWorld.ImpactPoint.ToCompactString());
        return true;
    }
    return !Targets.IsEmpty();
}

void ARiverlightSkyCombat::LoadNeonWeaponPoses()
{
    NeonWeaponPoses.Reset(UE_ARRAY_COUNT(Moves));
    for (const FMove& Move : Moves)
    {
        const FString Path = FString::Printf(
            TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/%s.%s"), Move.Clip, Move.Clip);
        NeonWeaponPoses.Add(LoadObject<UAnimSequence>(nullptr, *Path));
    }
    NeonWeaponGuardPoses.Reset(UE_ARRAY_COUNT(GuardClips));
    for (const TCHAR* Clip : GuardClips)
    {
        const FString Path = FString::Printf(
            TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/%s.%s"), Clip, Clip);
        NeonWeaponGuardPoses.Add(LoadObject<UAnimSequence>(nullptr, *Path));
    }
}

const TCHAR* ARiverlightSkyCombat::GetNeonWeaponGuardCue() const
{
    if (!NeonBattle || !HasNeonWeapon())
    {
        return nullptr;
    }
    if (bGuard && NeonWeapon == EWeapon::Greatsword && FlightPilot && !FlightPilot->IsNeonXRActive())
    {
        uint64 CounterSpawn = 0;
        if (NeonBattle->GetWeaponCounterMove(NeonWeapon, &CounterSpawn))
        {
            return !QueuedWeaponMoves.IsEmpty() && QueuedWeaponMoves[0].CounterSpawn == CounterSpawn
                ? TEXT("Overhead queued  |  Release guard")
                : TEXT("Heavy blow braced  |  Tap attack, then release guard");
        }
    }
    return NeonBattle->GetWeaponGuardCue(NeonWeapon);
}

const TCHAR* ARiverlightSkyCombat::GetNeonWeaponName() const
{
    switch (NeonWeapon)
    {
        case EWeapon::Staff: return TEXT("Bo staff");
        case EWeapon::Sword: return TEXT("Single sword");
        case EWeapon::Greatsword: return TEXT("Greatsword");
        default: return TEXT("Unarmed");
    }
}

FString ARiverlightSkyCombat::ChangeNeonWeapon(bool bStow)
{
    if (!NeonBattle || !Pilot || !FlightPilot || bGuard || IsNeonChiCharging() || HasBufferedNeonChi() || HasNeonGrab()
        || NeonPoseSeconds > 0.f || !NeonBattle->CanBeginAttack() || FlightPilot->IsNeonBattleLaunched()
        || FlightPilot->IsNeonVaulting() || FlightPilot->IsNeonLedgeTraversing() || FlightPilot->IsNeonPursuing())
    {
        return TEXT("Finish the current action to change weapon");
    }

    const EWeapon Next = bStow ? EWeapon::Unarmed : static_cast<EWeapon>(
        (static_cast<int32>(NeonWeapon) + 1) % static_cast<int32>(EWeapon::Count));
    if (Next != EWeapon::Unarmed)
    {
        const int32 Start = RiverlightNeonWeapons::MoveIndex(Next, EMove::Open);
        for (int32 Index = Start; Index < Start + RiverlightNeonWeapons::MoveCount; ++Index)
        {
            if (!NeonWeaponPoses.IsValidIndex(Index) || !NeonWeaponPoses[Index])
            {
                return TEXT("Weapon animations are unavailable");
            }
        }
    }
    NeonBattle->CancelJuggle();
    CancelNeonWeaponAction();
    NeonInputs.Reset();
    NeonChainLinkSeconds = 0.f;
    NeonChainBeat = 0;
    NeonWeapon = Next;
    RebuildNeonWeaponVisual();
    return GetNeonWeaponName();
}

void ARiverlightSkyCombat::CancelNeonWeaponAction(const TCHAR* Reason)
{
    QueuedWeaponMoves.Reset();
    TrackedWeaponLinkExpiry = 0.0;
    if (NeonBattle)
    {
        NeonBattle->CancelNeonWeapon(Reason);
        NeonBattle->ClearWeaponGroundLink();
        NeonBattle->CancelWeaponCounter();
    }
    if (bPlayingWeaponPose)
    {
        bPlayingWeaponPose = false;
        NeonPoseSeconds = 0.f;
        StopDojoPilotPose();
    }
}

void ARiverlightSkyCombat::RebuildNeonWeaponVisual()
{
    if (NeonWeaponRoot)
    {
        for (auto& Part : NeonWeaponParts)
        {
            Part->DestroyComponent();
        }
        NeonWeaponParts.Reset();
        NeonWeaponRoot->DestroyComponent();
        NeonWeaponRoot = nullptr;
    }
    if (!HasNeonWeapon())
    {
        return;
    }

    using namespace RiverlightNeonWeaponStyle;
    const auto& Kit = KitOf(NeonWeapon);
    const auto LoadSurface = [](const TCHAR* Path) { return LoadObject<UMaterialInterface>(nullptr, Path); };
    UMaterialInterface* Surfaces[] = {
        LoadSurface(TEXT("/Game/Riverlight/Art/Cyberspace/M_SectorAlloy.M_SectorAlloy")),
        LoadSurface(TEXT("/Game/Riverlight/Art/Cyberspace/M_SectorEmitter.M_SectorEmitter")),
    };

    NeonWeaponRoot = NewObject<USceneComponent>(this);
    AddInstanceComponent(NeonWeaponRoot);
    NeonWeaponRoot->SetupAttachment(GetRootComponent());
    NeonWeaponRoot->SetAbsolute(true, true, true);
    NeonWeaponRoot->SetHiddenInGame(true);
    NeonWeaponRoot->RegisterComponent();
    for (int32 Index = 0; Index < Kit.PartCount; ++Index)
    {
        const auto& Part = Kit.Parts[Index];
        auto* Mesh = LoadObject<UStaticMesh>(nullptr, PrimitiveAssets[static_cast<int32>(Part.Primitive)].Path);
        if (!Mesh)
        {
            continue;
        }
        const auto& Finish = Materials[static_cast<int32>(Part.Finish)];
        auto* Shape = NewObject<UStaticMeshComponent>(this);
        AddInstanceComponent(Shape);
        Shape->SetupAttachment(NeonWeaponRoot);
        Shape->SetCollisionProfileName(TEXT("NoCollision"));
        Shape->SetGenerateOverlapEvents(false);
        Shape->SetCanEverAffectNavigation(false);
        Shape->SetRelativeTransform(MakePartTransform(Part, Mesh->GetBounds().Origin, Mesh->GetBounds().BoxExtent * 2.0));
        Shape->SetStaticMesh(Mesh);
        if (auto* Surface = Surfaces[Finish.bEmissive ? 1 : 0])
        {
            auto* Paint = UMaterialInstanceDynamic::Create(Surface, Shape);
            Paint->SetVectorParameterValue(TEXT("Color"), FLinearColor(Finish.R, Finish.G, Finish.B));
            Paint->SetScalarParameterValue(TEXT("Metallic"), Finish.Metallic);
            Paint->SetScalarParameterValue(TEXT("Roughness"), Finish.Roughness);
            Shape->SetMaterial(0, Paint);
        }
        Shape->SetHiddenInGame(true);
        Shape->RegisterComponent();
        NeonWeaponParts.Add(Shape);
    }
}

bool ARiverlightSkyCombat::ReadNeonWeaponPose(FTransform& OutPose) const
{
    const auto* Mesh = Pilot ? Pilot->GetMesh() : nullptr;
    if (!Mesh || !Mesh->DoesSocketExist(TEXT("hand_r")))
    {
        return false;
    }
    const FTransform Right = Mesh->GetSocketTransform(TEXT("hand_r"));
    FVector Axis = Right.GetUnitAxis(EAxis::Y);
    if ((bPlayingWeaponPose || bGuard) && KitOf(NeonWeapon).bTwoHanded && Mesh->DoesSocketExist(TEXT("hand_l")))
    {
        const FVector TowardSupport = Mesh->GetSocketLocation(TEXT("hand_l")) - Right.GetLocation();
        if (TowardSupport.SizeSquared() >= FMath::Square(12.0))
        {
            Axis = TowardSupport.GetSafeNormal();
        }
    }
    OutPose = MakeGrip(Right, Axis);
    return true;
}

FString ARiverlightSkyCombat::RequestNeonWeaponMove(EMove Move, const FVector& DriveAim)
{
    const bool bHeldGreatBrace = bGuard && NeonWeapon == EWeapon::Greatsword;
    if (!NeonBattle || !FlightPilot || (bGuard && !bHeldGreatBrace) || HasNeonGrab() || GetPilotHealth() <= 0
        || FlightPilot->IsNeonXRActive() || FlightPilot->IsNeonWallRunning() || FlightPilot->IsNeonBattleLaunched()
        || FlightPilot->IsNeonVaulting() || FlightPilot->IsNeonLedgeTraversing())
    {
        return GetCombatStatus();
    }
    if (IsNeonChiCharging())
    {
        CancelNeonChi();
    }
    const bool bQueuedAirOpen = !QueuedWeaponMoves.IsEmpty()
        && QueuedWeaponMoves[0].Move == EMove::Open && QueuedWeaponMoves[0].bAirLinkOnly;
    const bool bAirLink = !bHeldGreatBrace && (NeonBattle->CanBufferWeaponAirLink(NeonWeapon, Move)
        || (Move == EMove::Power && bQueuedAirOpen));
    if (!DriveAim.IsNearlyZero() && !bAirLink)
    {
        return GetCombatStatus();
    }
    uint64 CounterSpawn = 0;
    if (!bAirLink)
    {
        uint64 OfferedSpawn = 0;
        const auto Counter = NeonBattle->GetWeaponCounterMove(NeonWeapon, &OfferedSpawn);
        if (Counter && (Move == EMove::Open || Move == Counter.GetValue()))
        {
            CounterSpawn = OfferedSpawn;
        }
    }
    const bool bQueuedGreatBrace = NeonWeapon == EWeapon::Greatsword && CounterSpawn != 0
        && !QueuedWeaponMoves.IsEmpty() && QueuedWeaponMoves[0].CounterSpawn == CounterSpawn;
    if ((bHeldGreatBrace && CounterSpawn == 0) || bQueuedGreatBrace)
    {
        return GetCombatStatus();
    }
    if (bHeldGreatBrace || NeonPoseSeconds > 0.f || !NeonBattle->CanBeginAttack() || FlightPilot->IsNeonPursuing())
    {
        if (QueuedWeaponMoves.IsEmpty()
            || (bAirLink && Move == EMove::Power && bQueuedAirOpen && QueuedWeaponMoves.Num() == 1))
        {
            const double Window = bHeldGreatBrace ? GreatBraceOpeningSeconds : (bAirLink ? 1.62 : .62);
            const bool bReturnOnly = !bAirLink && CounterSpawn == 0 && Move == EMove::Open
                && bPlayingWeaponPose && WeaponPoseMove == EMove::Open;
            QueuedWeaponMoves.Add({Move, GetWorld()->GetTimeSeconds() + Window, bAirLink, bReturnOnly, CounterSpawn, DriveAim});
        }
    }
    else
    {
        StartNeonWeaponMove(Move, bAirLink, false, CounterSpawn, DriveAim);
    }
    return GetCombatStatus();
}

void ARiverlightSkyCombat::StartNeonWeaponMove(EMove Move, bool bAirLinkOnly, bool bReturnOnly, uint64 CounterSpawn,
    const FVector& DriveAim)
{
    const FVector View = CurrentAim();
    FVector Aim = bAirLinkOnly ? NeonBattle->GetPursuitFollowUpAim(View) : View;
    if (CounterSpawn != 0)
    {
        uint64 CurrentSpawn = 0;
        FVector AttackerAim = FVector::ZeroVector;
        const auto Counter = NeonBattle->GetWeaponCounterMove(NeonWeapon, &CurrentSpawn, &AttackerAim);
        if (!Counter || CurrentSpawn != CounterSpawn)
        {
            NeonBattle->ReportSpentGroundInput();
            UE_LOG(LogTemp, Display, TEXT("Neon weapon buffered counter discarded weapon=%u spawn=%llu."),
                static_cast<uint32>(NeonWeapon), CounterSpawn);
            return;
        }
        Move = Counter.GetValue();
        if (NeonWeapon == EWeapon::Greatsword && FVector::DotProduct(View.GetSafeNormal(), AttackerAim) >= GreatBraceAimDot)
        {
            Aim = AttackerAim;
        }
    }
    else if (!bAirLinkOnly && Move == EMove::Open)
    {
        if (NeonBattle->CanLinkNeonWeapon(NeonWeapon, EMove::Return, Aim))
        {
            Move = EMove::Return;
        }
        else if (bReturnOnly)
        {
            NeonBattle->ReportSpentGroundInput();
            if (NeonWeapon == EWeapon::Staff)
            {
                UE_LOG(LogTemp, Display, TEXT("Neon staff buffered return discarded: no confirmed lead."));
            }
            else
            {
                UE_LOG(LogTemp, Display, TEXT("Neon weapon buffered return discarded weapon=%u: no confirmed lead."),
                    static_cast<uint32>(NeonWeapon));
            }
            return;
        }
    }
    const int32 Index = RiverlightNeonWeapons::MoveIndex(NeonWeapon, Move);
    if (!NeonWeaponPoses.IsValidIndex(Index) || !NeonWeaponPoses[Index])
    {
        return;
    }
    const bool bGreatAirFinish = bAirLinkOnly && NeonWeapon == EWeapon::Greatsword && Move == EMove::Power;
    const bool bFacesAim = Aim.SizeSquared2D() > .01
        && (NeonWeapon == EWeapon::Staff || CounterSpawn != 0 || Move == EMove::Return || bGreatAirFinish);
    const FRotator PreviousRotation = FlightPilot->GetActorRotation();
    if (bFacesAim)
    {
        FlightPilot->SetActorRotation(FRotator(0., Aim.Rotation().Yaw, 0.));
    }
    FTransform Pose;
    if (!ReadNeonWeaponPose(Pose) || !NeonBattle->BeginNeonWeapon(NeonWeapon, Move, Pose, Aim, bAirLinkOnly, CounterSpawn, DriveAim))
    {
        if (bFacesAim)
        {
            FlightPilot->SetActorRotation(PreviousRotation);
        }
        return;
    }

    const float Duration = Moves[Index].Frames * FrameSeconds;
    bPlayingWeaponPose = true;
    WeaponPoseAim = bFacesAim ? Aim : FVector::ZeroVector;
    WeaponPoseMove = Move;
    NeonInputs.Reset();
    NeonChainLinkSeconds = 0.f;
    NeonChainBeat = 0;
    NeonPoseSeconds = Duration;
    static const TCHAR* Labels[] = {TEXT("Opening strike"), TEXT("Linked return"), TEXT("Rising strike"), TEXT("Power finisher")};
    const TCHAR* Label = Labels[static_cast<int32>(Move)];
    if (bAirLinkOnly)
    {
        const auto& Air = AirOf(NeonWeapon);
        Label = !DriveAim.IsNearlyZero() ? Air.DriveName : Move == EMove::Power ? Air.FinishName : Air.RehitName;
    }
    else if (CounterSpawn != 0)
    {
        switch (NeonWeapon)
        {
            case EWeapon::Staff: Label = TEXT("Deflect thrust"); break;
            case EWeapon::Sword: Label = TEXT("Parry riposte"); break;
            case EWeapon::Greatsword: Label = TEXT("Brace overhead"); break;
            default: break;
        }
    }
    NeonMoveCue = FString::Printf(TEXT("%s  |  %s"), GetNeonWeaponName(), Label);
    PlayNeonPose(NeonWeaponPoses[Index], 1.f, false);
}

void ARiverlightSkyCombat::TickNeonWeapon(float DeltaSeconds)
{
    if (!NeonWeaponRoot || !HasNeonWeapon())
    {
        NeonBattle->ReportNeonWeaponPoseUnavailable(TEXT("weapon_presentation_unavailable"));
        return;
    }
    const bool bInXR = FlightPilot && FlightPilot->IsNeonXRActive();
    if (!bInXR && FlightPilot && bPlayingWeaponPose && WeaponPoseAim.SizeSquared2D() > .01)
    {
        FlightPilot->SetActorRotation(FRotator(0., WeaponPoseAim.Rotation().Yaw, 0.));
    }
    FTransform Pose;
    const bool bVisible = bInXR ? TrackedWeaponPose.IsSet() : ReadNeonWeaponPose(Pose);
    if (!bInXR && bVisible && bPlayingWeaponPose && FlightPilot)
    {
        const FVector Before = FlightPilot->GetActorLocation();
        NeonBattle->AdvanceNeonWeapon(Pose, DeltaSeconds);
        Pose.AddToTranslation(FlightPilot->GetActorLocation() - Before);
    }
    else if (!bInXR)
    {
        NeonBattle->ReportNeonWeaponPoseUnavailable(!FlightPilot ? TEXT("pilot_missing")
            : !bPlayingWeaponPose ? TEXT("pose_not_playing") : TEXT("hand_pose_unavailable"));
    }
    if (bVisible)
    {
        NeonWeaponRoot->SetWorldTransform(bInXR ? TrackedWeaponPose.GetValue() : Pose);
    }
    NeonWeaponRoot->SetHiddenInGame(!bVisible, true);

    const double Now = GetWorld()->GetTimeSeconds();
    QueuedWeaponMoves.RemoveAll([Now](const FQueuedNeonWeapon& Input) { return Input.Expires < Now; });
    if (!QueuedWeaponMoves.IsEmpty() && !bGuard && !bInXR && NeonPoseSeconds <= 0.f
        && NeonBattle->CanBeginAttack() && !IsNeonChiCharging() && !FlightPilot->IsNeonPursuing()
        && !FlightPilot->IsNeonWallRunning() && !FlightPilot->IsNeonVaulting() && !FlightPilot->IsNeonLedgeTraversing())
    {
        const auto Input = QueuedWeaponMoves[0];
        QueuedWeaponMoves.RemoveAt(0, 1, EAllowShrinking::No);
        StartNeonWeaponMove(Input.Move, Input.bAirLinkOnly, Input.bReturnOnly, Input.CounterSpawn, Input.DriveAim);
    }
}

void ARiverlightSkyCombat::ClearTrackedNeonWeapon()
{
    if (NeonBattle && HasNeonWeapon() && TrackedWeaponPose)
    {
        if (bGuard) { NeonBattle->SetGuard(true); }
        NeonBattle->CancelWeaponCounter();
    }
    TrackedWeaponPose.Reset();
    bTrackedWeaponSwingSpent = false;
    bTrackedWeaponSupportReady = false;
}

bool ARiverlightSkyCombat::UpdateTrackedNeonWeapon(const FTransform* RightHand, const FTransform* LeftHand, float DeltaSeconds)
{
    if (!HasNeonWeapon() || !RightHand || !NeonBattle || DeltaSeconds <= SMALL_NUMBER || DeltaSeconds > .10f)
    {
        ClearTrackedNeonWeapon();
        return false;
    }

    const auto& Kit = KitOf(NeonWeapon);
    FVector Axis = RightHand->GetUnitAxis(EAxis::X);
    if (Kit.bTwoHanded && LeftHand)
    {
        const FVector Support = LeftHand->GetLocation() - RightHand->GetLocation();
        const double Gap = Support.Size();
        if (Gap >= 14.0 && Gap <= 72.0)
        {
            Axis = Support / Gap;
        }
        else
        {
            LeftHand = nullptr;
        }
    }
    const FTransform Next = MakeGrip(*RightHand, Axis);
    const TOptional<FTransform> Previous = TrackedWeaponPose;
    TrackedWeaponPose = Next;
    const bool bHadSupport = bTrackedWeaponSupportReady;
    bTrackedWeaponSupportReady = !Kit.bTwoHanded || LeftHand != nullptr;
    if (bGuard)
    {
        NeonBattle->SetGuard(true, bTrackedWeaponSupportReady ? NeonWeapon : EWeapon::Unarmed);
    }
    else if (!bTrackedWeaponSupportReady)
    {
        NeonBattle->CancelWeaponCounter();
    }
    if (!Previous || !bHadSupport || !bTrackedWeaponSupportReady || !FlightPilot
        || IsNeonChiCharging() || bGuard || HasNeonGrab())
    {
        bTrackedWeaponSwingSpent = true;
        return false;
    }

    const FVector LocalTip(Kit.TipX, 0, 0);
    const FVector Travel = Next.TransformPositionNoScale(LocalTip) - Previous->TransformPositionNoScale(LocalTip);
    const double HandDelta = FVector::Dist(Next.GetLocation(), Previous->GetLocation());
    const double TipSpeed = Travel.Size() / DeltaSeconds;
    if (HandDelta > 32.0 || Travel.SizeSquared() > FMath::Square(90.0))
    {
        bTrackedWeaponSwingSpent = true;
        return false;
    }
    if (TipSpeed < 225.0)
    {
        bTrackedWeaponSwingSpent = false;
    }
    if (bTrackedWeaponSwingSpent || TipSpeed < 420.0)
    {
        return false;
    }

    const FVector Aim = CurrentAim();
    const double Now = GetWorld()->GetTimeSeconds();
    const EMove Move = Travel.Z > Travel.Size() * .68 ? EMove::Lift
        : TipSpeed > 1200.0 ? EMove::Power : Now < TrackedWeaponLinkExpiry ? EMove::Return : EMove::Open;
    if (!NeonBattle->TryTrackedNeonWeapon(NeonWeapon, Move, Previous.GetValue(), Next, Aim))
    {
        return false;
    }
    TrackedWeaponLinkExpiry = Move == EMove::Open ? Now + .85 : 0.0;
    bTrackedWeaponSwingSpent = true;
    return true;
}
