#include "RiverlightNeonBattleDirector.h"

#include "CollisionQueryParams.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "RiverlightFlightSurveyor.h"
#include "RiverlightNeonBattleCity.h"
#include "Sound/SoundBase.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightChi, Log, All);

namespace
{
    double ChiRadius(float Charge)
    {
        return Charge > 0.f ? FMath::Lerp(27.0, 49.0, static_cast<double>(Charge)) : 13.0;
    }

    double ChiSpeed(float Charge)
    {
        return Charge > 0.f ? FMath::Lerp(5750.0, 6550.0, static_cast<double>(Charge)) : 4700.0;
    }
}

void ARiverlightNeonBattleDirector::SetNeonChiPreview(const FVector& Hand, float Charge)
{
    if (!Hand.ContainsNaN() && FMath::IsFinite(Charge) && IsValid(Pilot.Get())
        && FVector::DistSquared(Hand, Pilot->GetActorLocation()) < FMath::Square(280.0))
    {
        ChiPreviewHand = Hand;
        ChiPreviewCharge = FMath::Clamp(Charge, 0.f, 1.f);
    }
    else
    {
        ClearNeonChiPreview();
    }
}

void ARiverlightNeonBattleDirector::ClearNeonChiPreview()
{
    ChiPreviewCharge = 0.f;
}

void ARiverlightNeonBattleDirector::CancelNeonChiCast()
{
    PendingChiCast.Reset();
    ChiTapRecoveryUntil = -1.f;
    ClearNeonChiPreview();
}

bool ARiverlightNeonBattleDirector::CanBufferNeonChiTap() const
{
    return HasAuthority() && Elapsed <= ChiTapRecoveryUntil && IsValid(Pilot.Get())
        && PilotHealth > 0 && !bGuard && !bRequestedAttack && !PendingGuardReturn && !ActiveWeapon
        && !HasGrabbedHostile() && !IsPilotInSpectrumSanctuary()
        && PilotCooldown <= GetStrikeProfile(EStrike::ChiTap).Cooldown
        && (!PendingChiCast || PendingChiCast->Charge == 0.f);
}

bool ARiverlightNeonBattleDirector::TryCastNeonChi(const FVector& Aim, const FTransform* TrackedHand, float Charge)
{
    if (!HasAuthority() || !CanBeginAttack() || Pilot->IsNeonBattleLaunched() || Pilot->IsNeonVaulting()
        || Pilot->IsNeonLedgeTraversing() || Pilot->IsNeonWallRunning() || Pilot->IsNeonPursuing()
        || Aim.ContainsNaN() || !FMath::IsFinite(Charge))
    {
        return false;
    }

    const FVector Direction = (TrackedHand ? TrackedHand->GetUnitAxis(EAxis::X) : Aim).GetSafeNormal();
    if (Direction.IsNearlyZero() || Direction.ContainsNaN())
    {
        return false;
    }
    const float Strength = FMath::Clamp(Charge, 0.f, 1.f);
    const FStrikeProfile& Profile = GetStrikeProfile(Strength > 0.f ? EStrike::ChiCharged : EStrike::ChiTap);
    if (TrackedHand)
    {
        if (!EmitChiShot(TrackedHand->GetLocation(), Direction, Strength))
        {
            return false;
        }
    }
    else
    {
        const float Delay = Strength > 0.f ? Profile.Startup : .10f;
        PendingChiCast.Emplace(FChiCast{Direction, Strength, Delay, DamageInterruptSerial, IsDojoTraining()});
    }
    CancelJuggle();
    PilotCooldown = Profile.Cooldown;
    // The authored desktop tap pose lasts a little longer than the shared attack cooldown.
    ChiTapRecoveryUntil = !TrackedHand && Strength == 0.f ? Elapsed + .28f : -1.f;
    UE_LOG(LogRiverlightChi, Display, TEXT("Neon chi release accepted charge=%.3f tracked=%d."), Strength, TrackedHand != nullptr);
    return true;
}

bool ARiverlightNeonBattleDirector::EmitChiShot(const FVector& Hand, const FVector& Direction, float Charge)
{
    if (!IsValid(Pilot.Get()) || Hand.ContainsNaN() || FVector::DistSquared(Hand, Pilot->GetActorLocation()) > FMath::Square(280.0))
    {
        return false;
    }
    FChiShot* Free = nullptr;
    for (FChiShot& Shot : ChiShots)
    {
        if (Shot.Remaining <= 0.f)
        {
            Free = &Shot;
            break;
        }
    }
    if (!Free)
    {
        return false;
    }

    BeginSiege(TEXT("chi_release"));
    const double Radius = ChiRadius(Charge);
    const double MuzzleOffset = Radius + 9.0;
    const FVector Muzzle = Hand + Direction * MuzzleOffset;
    FCollisionObjectQueryParams Geometry(ECC_WorldStatic);
    Geometry.AddObjectTypesToQuery(ECC_WorldDynamic);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NeonChiMuzzle), false, this);
    Query.AddIgnoredActor(Pilot.Get());
    const FVector Body = Pilot->GetActorLocation() + FVector(0, 0, 23.0);
    const auto Sweep = [&](FHitResult& Hit, const FVector& Start, const FVector& End, float ProbeRadius)
    {
        return GetWorld()->SweepSingleByObjectType(Hit, Start, End, FQuat::Identity, Geometry,
            FCollisionShape::MakeSphere(ProbeRadius), Query);
    };
    FHitResult Wall;
    if (Sweep(Wall, Body, Hand, 11.f))
    {
        if (!Wall.bStartPenetrating)
        {
            AddFlash(Wall.ImpactPoint, Direction, 21.f, 51.f, EFlashStyle::Contact);
        }
        SetGroundCombatCue(TEXT("Chi muzzle blocked"));
        UE_LOG(LogRiverlightChi, Display, TEXT("Neon chi muzzle blocked charge=%.3f collider=%s instance=%d."),
            Charge, *GetNameSafe(Wall.GetComponent()), Wall.Item);
        return true;
    }

    FVector Start = Hand;
    const bool bMuzzleContact = Sweep(Wall, Start, Muzzle, static_cast<float>(Radius));
    if (bMuzzleContact && Wall.bStartPenetrating)
    {
        // An overlap has no reliable impact point. Recover the same face only from a clear point along the cast axis.
        const double Backoff = FMath::Clamp(FVector::DotProduct(Hand - Body, Direction), 0.0, MuzzleOffset);
        const FVector Rewind = Hand - Direction * Backoff;
        FHitResult HandObstruction;
        FHitResult Entry;
        if (Backoff <= 1.0 || Sweep(HandObstruction, Body, Rewind, 11.f)
            || !Sweep(Entry, Rewind, Muzzle, static_cast<float>(Radius)) || Entry.bStartPenetrating
            || Entry.GetComponent() != Wall.GetComponent() || Entry.Item != Wall.Item
            || FVector::DotProduct(Entry.ImpactNormal, Direction) >= -.1)
        {
            SetGroundCombatCue(TEXT("Chi muzzle blocked"));
            UE_LOG(LogRiverlightChi, Display, TEXT("Neon chi muzzle blocked charge=%.3f collider=%s instance=%d overlap=1."),
                Charge, *GetNameSafe(Wall.GetComponent()), Wall.Item);
            return true;
        }
        Start = Rewind;
    }

    *Free = {bMuzzleContact ? Start : Muzzle, Direction, Charge, Charge > 0.f ? 1.25f : .92f, IsDojoTraining()};
    UE_LOG(LogRiverlightChi, Display, TEXT("Neon chi bolt emitted charge=%.3f muzzle=%s direction=%s dojo=%d."),
        Charge, *Free->Position.ToCompactString(), *Direction.ToCompactString(), Free->bDojoShot);
    if (bMuzzleContact)
    {
        // Resolve one real projectile segment in contact order, including any eligible rival before the surface.
        AdvanceChiShot(*Free, static_cast<float>((FVector::Dist(Start, Muzzle) + .01) / ChiSpeed(Charge)));
        if (Free->Remaining > 0.f)
        {
            Free->Remaining = 0.f;
            SetGroundCombatCue(TEXT("Chi muzzle blocked"));
            UE_LOG(LogRiverlightChi, Display, TEXT("Neon chi muzzle contact lost charge=%.3f collider=%s instance=%d."),
                Charge, *GetNameSafe(Wall.GetComponent()), Wall.Item);
        }
        return true;
    }
    AddFlash(Muzzle, Direction, Charge > 0.f ? 40.f : 18.f, Charge > 0.f ? 119.f : 55.f, EFlashStyle::Contact);
    if (USoundBase* Release = Charge > 0.f ? SmashImpact.Get() : CityImpact.Get())
    {
        UGameplayStatics::PlaySoundAtLocation(this, Release, Muzzle, Charge > 0.f ? .77f : .53f, Charge > 0.f ? 1.08f : 1.46f);
    }
    return true;
}

void ARiverlightNeonBattleDirector::AdvanceChi(float Seconds)
{
    // Advance existing projectiles before creating the next one so it starts at the palm for its first frame.
    for (FChiShot& Shot : ChiShots)
    {
        if (Shot.Remaining > 0.f)
        {
            AdvanceChiShot(Shot, Seconds);
        }
    }
    if (!PendingChiCast)
    {
        return;
    }
    if (!IsValid(Pilot.Get()) || PilotHealth <= 0 || DamageInterruptSerial != PendingChiCast->DamageSerialAtRelease
        || bGuard || HasGrabbedHostile()
        || PendingChiCast->bDojoRelease != IsDojoTraining()
        || Pilot->IsNeonBattleLaunched() || Pilot->IsNeonWallRunning()
        || Pilot->IsNeonVaulting() || Pilot->IsNeonLedgeTraversing() || Pilot->IsNeonPursuing())
    {
        CancelNeonChiCast();
        return;
    }
    PendingChiCast->Remaining -= Seconds;
    if (PendingChiCast->Remaining <= 0.f)
    {
        const FChiCast Cast = PendingChiCast.GetValue();
        PendingChiCast.Reset();
        if (USkeletalMeshComponent* Mesh = Pilot->GetMesh(); Mesh && Mesh->DoesSocketExist(TEXT("hand_r")))
        {
            EmitChiShot(Mesh->GetSocketLocation(TEXT("hand_r")), Cast.Direction, Cast.Charge);
        }
    }
}

void ARiverlightNeonBattleDirector::AdvanceChiShot(FChiShot& Shot, float Seconds)
{
    const float Step = FMath::Min(Seconds, Shot.Remaining);
    const bool bCharged = Shot.Charge > 0.f;
    const EStrike Strike = bCharged ? EStrike::ChiCharged : EStrike::ChiTap;
    const double Speed = ChiSpeed(Shot.Charge);
    const double Distance = Speed * Step;
    const double Radius = ChiRadius(Shot.Charge);
    const FVector Start = Shot.Position;
    const FVector End = Start + Shot.Direction * Distance;
    if (CrossesSpectrumSanctuary(Start, End, Radius))
    {
        Shot.Remaining = 0.f;
        return;
    }
    FCollisionObjectQueryParams Geometry(ECC_WorldStatic);
    Geometry.AddObjectTypesToQuery(ECC_WorldDynamic);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NeonChiPath), false, this);
    Query.AddIgnoredActor(Pilot.Get());
    FHitResult Wall;
    const bool bHitWall = GetWorld()->SweepSingleByObjectType(Wall, Start, End, FQuat::Identity,
        Geometry, FCollisionShape::MakeSphere(static_cast<float>(Radius)), Query);
    if (bHitWall && Wall.bStartPenetrating)
    {
        Shot.Remaining = 0.f;
        return;
    }

    double BestDistance = bHitWall ? Wall.Distance : Distance;
    FUnit* Best = nullptr;
    for (int32 Slot = 0; Slot < Units.Num(); ++Slot)
    {
        auto& Unit = Units[Slot];
        if (!CanPilotContact(Slot) || IsPracticeUnit(Unit) != Shot.bDojoShot)
        {
            continue;
        }
        const double CollisionRadius = Radius + (Unit.Role == ERole::Bulwark ? 64.0 : 49.0);
        const FVector Offset = Unit.Location - Start;
        const double Along = FVector::DotProduct(Offset, Shot.Direction);
        if (Along < -CollisionRadius || Along - CollisionRadius > BestDistance)
        {
            continue;
        }
        const double InRadius = FMath::Square(CollisionRadius) - (Offset - Shot.Direction * Along).SizeSquared();
        if (InRadius < 0.0)
        {
            continue;
        }
        const double Entry = FMath::Max(0.0, Along - FMath::Sqrt(InRadius));
        if (Entry < BestDistance && HasClearStrike(Start + Shot.Direction * Entry, Unit.Location))
        {
            Best = &Unit;
            BestDistance = Entry;
        }
    }

    if (!Best && !bHitWall)
    {
        Shot.Position = End;
        Shot.Remaining -= Step;
        return;
    }

    const FStrikeProfile& Tap = GetStrikeProfile(EStrike::ChiTap);
    const FStrikeProfile& Full = GetStrikeProfile(EStrike::ChiCharged);
    const float CityStrength = FMath::Lerp(Tap.CityStrength, Full.CityStrength, Shot.Charge);
    if (Best)
    {
        const bool bBlocked = TryBraceAgainst(*Best, Start, Strike);
        const int32 Damage = bBlocked ? 0 : FMath::RoundToInt(FMath::Lerp(
            static_cast<float>(Tap.Damage), static_cast<float>(Full.Damage), Shot.Charge));
        if (!bBlocked)
        {
            ApplyPilotHit(*Best, Start, Shot.Direction, Strike, false, false, false, false, Damage);
            if (bCharged)
            {
                Best->Velocity *= FMath::Lerp(.74, 1.0, static_cast<double>(Shot.Charge));
                Best->StructureImpulse *= CityStrength / Full.CityStrength;
            }
            LastHostileImpactPercent = Best->ImpactPercent;
            if (!Shot.bDojoShot) { ChargeRailBurst(FMath::RoundToInt(FMath::Lerp(2.f, 9.f, Shot.Charge))); }
        }
        UE_LOG(LogRiverlightChi, Display, TEXT("Neon chi rival contact charge=%.3f spawn=%llu blocked=%d damage=%d."),
            Shot.Charge, Best->SpawnSerial, bBlocked, Damage);
        AddFlash(Start + Shot.Direction * BestDistance, Shot.Direction, bCharged ? 58.f : 29.f,
            bCharged ? 192.f : 89.f, bCharged ? EFlashStyle::Smash : EFlashStyle::Contact);
    }
    else
    {
        const bool bBroke = !Shot.bDojoShot && !IsDojoCourtPosition(Start) && !IsPilotInSpectrumSanctuary()
            && IsValid(City.Get()) && City->BreakContact(Wall, Shot.Direction, CityStrength);
        SetGroundCombatCue(bBroke ? TEXT("Chi breached exterior") : TEXT("Chi struck a surface"));
        if (CityImpact)
        {
            UGameplayStatics::PlaySoundAtLocation(this, CityImpact.Get(), Wall.ImpactPoint, bBroke ? .74f : .42f);
        }
        UE_LOG(LogRiverlightChi, Display,
            TEXT("Neon chi surface contact charge=%.3f strength=%.1f collider=%s instance=%d broke=%d at=%s."),
            Shot.Charge, CityStrength, *GetNameSafe(Wall.GetComponent()), Wall.Item, bBroke, *Wall.ImpactPoint.ToCompactString());
        AddFlash(Wall.ImpactPoint, Shot.Direction, bCharged ? 47.f : 22.f,
            bCharged ? 156.f : 68.f, bCharged ? EFlashStyle::Smash : EFlashStyle::Contact);
    }
    Shot.Remaining = 0.f;
}

