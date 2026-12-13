#include "RiverlightKineticTraversal.h"

#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "RiverlightDojoFighter.h"
#include "Animation/AnimMontage.h"
#include "GameFramework/Controller.h"
#include "RiverlightGameMode.h"
#include "RiverlightLiveCourtyard.h"
#include "RiverlightKineticLedgePose.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightTraversal, Log, All);

namespace
{
    const FName RunTag(TEXT("RiverlightWallRun"));
    const FName ClimbTag(TEXT("RiverlightWallClimb"));
    const FName VaultTag(TEXT("RiverlightRelayVault"));
    const FName RelayRunWallName(TEXT("RelayRunWall"));
    constexpr double KickoffMinY = 430.0;
    constexpr double KickoffMaxY = 510.0;
    constexpr double KickoffFlightSeconds = .50;
    constexpr double KickoffLandingRadius = 12.0;
    const FVector KickoffLandingXY(-733.0, 350.0, 0.0);
    constexpr float VaultDuration = 0.60f;
    constexpr uint8 TraversalCustomMode = 29;
    constexpr double WallReachBeyondCapsule = 56.0;
    constexpr double WallClearanceCm = 7.0;
    constexpr double WallRunSpeedCmS = 510.0;
    constexpr double ClimbSpeedCmS = 225.0;
    constexpr double MantleSpeedCmS = 340.0;
    constexpr double LedgeHangDepthCm = 54.0;
    constexpr double StandClearanceCm = 7.0;
    constexpr double WallRunDuration = 0.95;
    constexpr double WallClimbDuration = 1.35;
    constexpr double HangDuration = 4.0;
    constexpr float LedgeReachSeconds = 0.16f;
    constexpr float LedgePlantSeconds = 0.12f;
    constexpr float LedgeReleaseSeconds = 0.24f;
    constexpr float WallPalmBlendSeconds = 0.075f;

    void LogTraversal(const ARiverlightDojoFighter& Fighter, const TCHAR* Event, const FString& Details = FString())
    {
        const FVector P = Fighter.GetActorLocation();
        const FVector V = Fighter.GetVelocity();
        UE_LOG(LogRiverlightTraversal, Display,
            TEXT("Riverlight traversal event=%s pawn_id=%u sim_s=%.4f x_cm=%.3f y_cm=%.3f z_cm=%.3f vx_cm_s=%.3f vy_cm_s=%.3f vz_cm_s=%.3f %s"),
            Event, Fighter.GetUniqueID(), Fighter.GetWorld()->GetTimeSeconds(), P.X, P.Y, P.Z, V.X, V.Y, V.Z, *Details);
    }

    bool QueryLine(const ARiverlightDojoFighter& Fighter, const FVector& Start, const FVector& End, FHitResult& Hit)
    {
        const auto* Capsule = Fighter.GetCapsuleComponent();
        FCollisionQueryParams Params(SCENE_QUERY_STAT(KineticTraversalLine), false, &Fighter);
        FCollisionResponseParams Responses;
        Capsule->InitSweepCollisionParams(Params, Responses);
        return Fighter.GetWorld()->LineTraceSingleByChannel(Hit, Start, End, Capsule->GetCollisionObjectType(), Params, Responses);
    }

    bool ClearCapsule(const ARiverlightDojoFighter& Fighter, const FVector& Position)
    {
        const auto* Capsule = Fighter.GetCapsuleComponent();
        FCollisionQueryParams Params(SCENE_QUERY_STAT(KineticTraversalOccupy), false, &Fighter);
        FCollisionResponseParams Responses;
        Capsule->InitSweepCollisionParams(Params, Responses);
        return !Fighter.GetWorld()->OverlapBlockingTestByChannel(Position, Capsule->GetComponentQuat(),
            Capsule->GetCollisionObjectType(), Capsule->GetCollisionShape(), Params, Responses);
    }

    bool ClearSweep(const ARiverlightDojoFighter& Fighter, const FVector& Start, const FVector& End)
    {
        const auto* Capsule = Fighter.GetCapsuleComponent();
        FCollisionQueryParams Params(SCENE_QUERY_STAT(KineticTraversalSweep), false, &Fighter);
        FCollisionResponseParams Responses;
        Capsule->InitSweepCollisionParams(Params, Responses);
        return !Fighter.GetWorld()->SweepTestByChannel(Start, End, Capsule->GetComponentQuat(),
            Capsule->GetCollisionObjectType(), Capsule->GetCollisionShape(), Params, Responses);
    }

    bool MoveSwept(ARiverlightDojoFighter& Fighter, const FVector& Delta, const FVector& Facing, FHitResult& Hit)
    {
        Fighter.GetCharacterMovement()->SafeMoveUpdatedComponent(Delta, FRotator(0.0, Facing.Rotation().Yaw, 0.0),
            true, Hit);
        return !Hit.bBlockingHit && !Hit.bStartPenetrating;
    }
}

bool URiverlightKineticTraversal::PressJump(ARiverlightDojoFighter& Fighter)
{
    CancelWallKickoff();
    if (!OwnsMotion() && TryBeginVault(Fighter))
    {
        return true;
    }
    bJumpHeld = true;
    if (Phase == EPhase::Hanging)
    {
        if (bLedgePalmsFound && PhaseSeconds < LedgeReachSeconds + LedgePlantSeconds)
        {
            bMantleRequested = true;
        }
        else
        {
            BeginMantle(Fighter);
        }
        return true;
    }
    if (OwnsMotion() || bPendingMantleLanding)
    {
        return true;
    }
    if (Fighter.GetCharacterMovement()->IsFalling() && Fighter.JumpCurrentCount >= Fighter.JumpMaxCount)
    {
        LogTraversal(Fighter, TEXT("jump_exhausted"), FString::Printf(TEXT("count=%d"), Fighter.JumpCurrentCount));
        return true;
    }
    return false;
}

void URiverlightKineticTraversal::Jumped(const ARiverlightDojoFighter& Fighter)
{
    if (!bTrackedJump)
    {
        bTrackedJump = true;
        JumpOriginZ = JumpApexZ = Fighter.GetActorLocation().Z;
    }
    bDoubleJumped |= Fighter.JumpCurrentCount == 2;
    LogTraversal(Fighter, Fighter.JumpCurrentCount == 2 ? TEXT("double_jump") : TEXT("first_jump"),
        FString::Printf(TEXT("count=%d origin_z_cm=%.3f"), Fighter.JumpCurrentCount, JumpOriginZ));
}

bool URiverlightKineticTraversal::Landed(const ARiverlightDojoFighter& Fighter, const FHitResult& Hit,
    FVector& CompletedMantleNormal)
{
    CompletedMantleNormal = FVector::ZeroVector;
    bool bCompletedMantle = false;
    if (bTrackedJump || bUsedWallRun || bUsedClimb)
    {
        bReportGrounded = true;
        LogTraversal(Fighter, TEXT("landing_hit"),
            FString::Printf(TEXT("walkable=%d support=%s floor_z_cm=%.3f double_jump=%d apex_cm=%.3f"),
                Fighter.GetCharacterMovement()->IsWalkable(Hit), *GetNameSafe(Hit.GetComponent()), Hit.ImpactPoint.Z,
                bDoubleJumped, JumpApexZ - JumpOriginZ));
    }
    if (bPendingMantleLanding)
    {
        const double TopZ = MantleRise.Z - Fighter.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - StandClearanceCm;
        bCompletedMantle = Surface.Get() == Hit.GetComponent()
            && FMath::Abs(TopZ - Hit.ImpactPoint.Z) <= 4.0 && Fighter.GetCharacterMovement()->IsWalkable(Hit);
        if (bCompletedMantle)
        {
            CompletedMantleNormal = SurfaceNormal;
        }
        LogTraversal(Fighter, bCompletedMantle ? TEXT("mantle_land") : TEXT("mantle_missed"),
            FString::Printf(TEXT("support=%s floor_z_cm=%.3f expected_z_cm=%.3f"), *GetNameSafe(Hit.GetComponent()),
                Hit.ImpactPoint.Z, TopZ));
    }
    const bool bNeedsGrounded = bReportGrounded;
    TOptional<FWallKickoff> Permit;
    if (CanKeepWallKickoff(Fighter) && !WallKickoff->bLanded && MatchesWallKickoffLanding(Fighter, Hit))
    {
        Permit = WallKickoff;
        Permit->bLanded = true;
    }
    Reset();
    WallKickoff = MoveTemp(Permit);
    bReportGrounded = bNeedsGrounded;
    return bCompletedMantle;
}

void URiverlightKineticTraversal::Reset()
{
    Phase = EPhase::Air;
    Surface.Reset();
    VaultFloor.Reset();
    CancelWallKickoff();
    VaultMontage.Reset();
    VaultReceiver.Reset();
    VaultStrike.Reset();
    SurfaceNormal = SurfaceFacing = FVector::ZeroVector;
    PhaseSeconds = 0.f;
    PriorJumps = 0;
    bJumpHeld = bUsedWallRun = bUsedClimb = bLedgePalmsFound = bMantleRequested = bWallPalmFound = false;
    bTrackedJump = bDoubleJumped = bMovedUp = bPendingMantleLanding = bReportGrounded = false;
}


bool URiverlightKineticTraversal::IsWallKickoffApproach(const ARiverlightDojoFighter& Fighter) const
{
    if (Phase == EPhase::WallRun)
    {
        return bJumpHeld && Surface.IsValid() && Surface->GetFName() == RelayRunWallName
            && SurfaceNormal.X >= .99 && SurfaceFacing.Y <= -.99;
    }
    // Keep the selected post still during the ordinary jump into the east lane.
    const auto* Movement = Fighter.GetCharacterMovement();
    return Phase == EPhase::Air && bJumpHeld && !UsedSurfaceThisJump() && Movement->IsFalling()
        && FMath::Abs(Fighter.GetActorLocation().X + 889.0) <= 32.0;
}

bool URiverlightKineticTraversal::IsWallKickoffBand(const ARiverlightDojoFighter& Fighter) const
{
    const auto* Movement = Fighter.GetCharacterMovement();
    const FVector Origin = Fighter.GetActorLocation();
    return Phase == EPhase::WallRun && IsWallKickoffApproach(Fighter) && PhaseSeconds >= .055
        && Movement->MovementMode == MOVE_Custom && Movement->CustomMovementMode == TraversalCustomMode
        && Origin.Y >= KickoffMinY && Origin.Y <= KickoffMaxY && Origin.Z >= 125.0 && Origin.Z <= 205.0;
}

bool URiverlightKineticTraversal::TryWallKickoff(ARiverlightDojoFighter& Fighter, ARiverlightDojoFighter& Receiver)
{
    if (!IsWallKickoffBand(Fighter))
    {
        return false;
    }
    auto* Movement = Fighter.GetCharacterMovement();
    const auto* Capsule = Fighter.GetCapsuleComponent();
    const FVector Origin = Fighter.GetActorLocation();
    const double Radius = Capsule->GetScaledCapsuleRadius();
    FHitResult Contact;
    if (!FindWall(Fighter, -FVector::ForwardVector, RunTag, Contact) || Contact.GetComponent() != Surface.Get()
        || Contact.ImpactNormal.X < .99 || Contact.Distance < Radius - 1.0 || Contact.Distance > Radius + 16.0
        || Movement->Velocity.Y > -400.0 || Movement->HasAnimRootMotion()
        || Movement->CurrentRootMotion.HasActiveRootMotionSources())
    {
        return false;
    }

    FHitResult Floor;
    const FVector FloorProbeTop(KickoffLandingXY.X, KickoffLandingXY.Y, 35.0);
    if (!QueryLine(Fighter, FloorProbeTop, FloorProbeTop - FVector::UpVector * 55.0, Floor)
        || !Floor.GetComponent() || Floor.GetComponent()->GetCollisionObjectType() != ECC_WorldStatic
        || !Movement->IsWalkable(Floor) || FMath::Abs(Floor.ImpactPoint.Z) > 4.0)
    {
        return false;
    }
    for (const FVector& Axis : {FVector::ForwardVector, -FVector::ForwardVector, FVector::RightVector, -FVector::RightVector})
    {
        const FVector Probe = FloorProbeTop + Axis * Radius * .8;
        FHitResult Foot;
        if (!QueryLine(Fighter, Probe, Probe - FVector::UpVector * 55.0, Foot)
            || Foot.GetComponent() != Floor.GetComponent() || !Movement->IsWalkable(Foot)
            || FMath::Abs(Foot.ImpactPoint.Z - Floor.ImpactPoint.Z) > 2.0)
        {
            return false;
        }
    }

    const FVector Landing = Floor.ImpactPoint + FVector::UpVector * Capsule->GetScaledCapsuleHalfHeight();
    const FVector RivalOffset = Receiver.GetActorLocation() - Landing;
    const double Gap = RivalOffset.Size2D();
    if (Gap < 90.0 || Gap > 115.0 || FMath::Abs(RivalOffset.Z) > 12.0
        || !ClearCapsule(Fighter, Landing + FVector::UpVector * 2.4))
    {
        return false;
    }

    const double Gravity = Movement->GetGravityZ();
    const double Flight = KickoffFlightSeconds;
    const FVector GravityAcceleration = FVector::UpVector * Gravity;
    const FVector LaunchVelocity = (Landing - Origin) / Flight - GravityAcceleration * (.5 * Flight);
    if (Gravity >= 0.0 || LaunchVelocity.X < 260.0 || LaunchVelocity.X > 370.0
        || LaunchVelocity.Y < -330.0 || LaunchVelocity.Y > -150.0
        || LaunchVelocity.Z < 15.0 || LaunchVelocity.Z > 240.0)
    {
        return false;
    }
    FVector Previous = Origin;
    constexpr int32 Segments = 12;
    for (int32 Segment = 1; Segment <= Segments; ++Segment)
    {
        const double Time = Flight * Segment / Segments;
        FVector Next = Origin + LaunchVelocity * Time + GravityAcceleration * (.5 * Time * Time);
        if (Segment == Segments)
        {
            // Keep the last capsule sweep just above the separately verified support.
            Next.Z += .75;
        }
        if (!ClearSweep(Fighter, Previous, Next))
        {
            return false;
        }
        Previous = Next;
    }

    Fighter.ConsumeMovementInputVector();
    Leave(Fighter, TEXT("relay_wall_kickoff"), LaunchVelocity);
    if (!Movement->IsFalling())
    {
        return false;
    }
    WallKickoff.Emplace();
    WallKickoff->Floor = Floor.GetComponent();
    WallKickoff->Receiver = &Receiver;
    WallKickoff->ContactCenter = Landing;
    WallKickoff->Expires = Fighter.GetWorld()->GetTimeSeconds() + Flight + .18;
    WallKickoff->PlayerHealth = Fighter.Health;
    return true;
}

bool URiverlightKineticTraversal::HasWallKickoffFor(const ARiverlightDojoFighter& Receiver) const
{
    return WallKickoff && WallKickoff->Receiver.Get() == &Receiver
        && Receiver.GetWorld()->GetTimeSeconds() <= WallKickoff->Expires;
}

bool URiverlightKineticTraversal::CanKeepWallKickoff(const ARiverlightDojoFighter& Fighter) const
{
    const auto* Mode = Fighter.GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
    const auto* Movement = Fighter.GetCharacterMovement();
    const auto* Receiver = WallKickoff ? WallKickoff->Receiver.Get() : nullptr;
    return Court && Receiver && HasWallKickoffFor(*Receiver) && WallKickoff->Floor.IsValid()
        && Fighter.Health == WallKickoff->PlayerHealth && Court->IsWallKickoffPair(Fighter, *Receiver)
        && !Movement->HasAnimRootMotion() && !Movement->CurrentRootMotion.HasActiveRootMotionSources();
}

bool URiverlightKineticTraversal::MatchesWallKickoffLanding(const ARiverlightDojoFighter& Fighter,
    const FHitResult& Hit) const
{
    return WallKickoff && Hit.GetComponent() == WallKickoff->Floor.Get() && !Hit.bStartPenetrating
        && Fighter.GetCharacterMovement()->IsWalkable(Hit)
        && FMath::Abs(Hit.ImpactPoint.Z + Fighter.GetCapsuleComponent()->GetScaledCapsuleHalfHeight()
            - WallKickoff->ContactCenter.Z) <= 2.0
        && FMath::Abs(Fighter.GetActorLocation().Z - WallKickoff->ContactCenter.Z) <= 4.5
        && FVector::DistSquared2D(Fighter.GetActorLocation(), WallKickoff->ContactCenter)
            <= FMath::Square(KickoffLandingRadius);
}

void URiverlightKineticTraversal::CheckWallKickoffMode(const ARiverlightDojoFighter& Fighter)
{
    if (WallKickoff && Fighter.GetCharacterMovement()->MovementMode != (WallKickoff->bLanded ? MOVE_Walking : MOVE_Falling))
    {
        CancelWallKickoff();
    }
}

void URiverlightKineticTraversal::TickWallKickoff(ARiverlightDojoFighter& Fighter)
{
    CheckWallKickoffMode(Fighter);
    if (!WallKickoff)
    {
        return;
    }
    if (!CanKeepWallKickoff(Fighter))
    {
        CancelWallKickoff();
        return;
    }
    if (WallKickoff->bLanded)
    {
        const auto& Floor = Fighter.GetCharacterMovement()->CurrentFloor;
        auto* Receiver = WallKickoff->Receiver.Get();
        const bool bCanStrike = Floor.IsWalkableFloor() && MatchesWallKickoffLanding(Fighter, Floor.HitResult)
            && Fighter.CanKeepRelayStepAttack(Receiver);
        CancelWallKickoff();
        if (bCanStrike)
        {
            auto* Court = Fighter.GetWorld()->GetAuthGameMode<ARiverlightGameMode>()->GetLiveCourtyard();
            Court->TryVaultLandingStrike(Fighter, *Receiver, ERiverlightDojoStrike::RoundKick, true);
        }
    }
}

bool URiverlightKineticTraversal::FindVaultLanding(const ARiverlightDojoFighter& Fighter,
    const FVector& Position, const FVector& Crossing, const UPrimitiveComponent* Obstacle, FHitResult& Floor) const
{
    const auto* Capsule = Fighter.GetCapsuleComponent();
    const double Feet = Position.Z - Capsule->GetScaledCapsuleHalfHeight();
    const FVector AtFloor(Position.X, Position.Y, Feet);
    if (!QueryLine(Fighter, AtFloor + FVector(0, 0, 12), AtFloor - FVector(0, 0, 12), Floor)
        || !Fighter.GetCharacterMovement()->IsWalkable(Floor) || Cast<APawn>(Floor.GetActor())
        || Floor.GetComponent() == Obstacle || !ClearCapsule(Fighter, Position))
    {
        return false;
    }

    const double Radius = Capsule->GetScaledCapsuleRadius();
    const FVector Across = FVector::CrossProduct(FVector::UpVector, Crossing);
    for (const FVector& Offset : {Across * Radius, -Across * Radius, Crossing * (Radius + 28.0)})
    {
        FHitResult Edge;
        if (!QueryLine(Fighter, AtFloor + Offset + FVector(0, 0, 12), AtFloor + Offset - FVector(0, 0, 12), Edge)
            || Edge.GetComponent() != Floor.GetComponent()
            || !Fighter.GetCharacterMovement()->IsWalkable(Edge)
            || FMath::Abs(Edge.ImpactPoint.Z - Floor.ImpactPoint.Z) > 4.0)
        {
            return false;
        }
    }
    return ClearSweep(Fighter, Position, Position + Crossing * 28.0);
}

bool URiverlightKineticTraversal::TryBeginVault(ARiverlightDojoFighter& Fighter)
{
    auto* Movement = Fighter.GetCharacterMovement();
    const auto* Driver = Fighter.GetController();
    if (!Driver || !Fighter.RelayVaultPose || !Fighter.IsSoloRelayPractice() || !Fighter.AllowsMovement()
        || !Fighter.HasRelayVaultHint() || !Movement->IsMovingOnGround() || !Movement->CurrentFloor.IsWalkableFloor()
        || Movement->HasAnimRootMotion() || Movement->CurrentRootMotion.HasActiveRootMotionSources())
    {
        return false;
    }

    const FVector Focus = Fighter.GetCourtyardFocusBearing();
    const FVector Forward = Focus.IsNearlyZero() ? FRotator(0, Driver->GetControlRotation().Yaw, 0).Vector() : Focus;
    const FVector Intent = Forward * Fighter.ForwardIntent
        + FVector::CrossProduct(FVector::UpVector, Forward) * Fighter.RightIntent;
    const FVector Aim = Intent.GetSafeNormal2D();
    if (Intent.SizeSquared2D() < FMath::Square(.45))
    {
        return false;
    }

    const auto* Capsule = Fighter.GetCapsuleComponent();
    const double Radius = Capsule->GetScaledCapsuleRadius();
    const double HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
    const FVector Origin = Fighter.GetActorLocation();
    const FVector Foot = Origin - FVector(0, 0, HalfHeight);
    const FVector FrontProbe = Foot + FVector(0, 0, 27);
    const auto FindHurdle = [&](const FVector& Bearing) -> const UStaticMeshComponent*
    {
        FHitResult Sight;
        if (!QueryLine(Fighter, FrontProbe, FrontProbe + Bearing * (Radius + 68), Sight))
        {
            return nullptr;
        }
        const auto* Mesh = Cast<UStaticMeshComponent>(Sight.GetComponent());
        return Mesh && Mesh->GetStaticMesh() && Mesh->GetCollisionObjectType() == ECC_WorldStatic
            && Mesh->ComponentHasTag(VaultTag) ? Mesh : nullptr;
    };
    const auto* Hurdle = FindHurdle(Aim);
    if (!Hurdle)
    {
        // Preserve acquisition at the training hurdle when valid oblique input points past its end.
        Hurdle = FindHurdle(-FVector::RightVector);
    }
    if (!Hurdle)
    {
        return false;
    }
    const FTransform& Basis = Hurdle->GetComponentTransform();
    const FVector Crossing = Basis.TransformVectorNoScale(-FVector::RightVector).GetSafeNormal2D();
    FHitResult Front;
    if (FVector::DotProduct(Intent, Crossing) < .45 || FVector::DotProduct(Aim, Crossing) < .80
        || !QueryLine(Fighter, FrontProbe, FrontProbe + Crossing * (Radius + 68), Front)
        || Front.GetComponent() != Hurdle
        || FVector::DotProduct(Front.ImpactNormal, -Crossing) < .95 || Front.Distance < Radius - 1)
    {
        return false;
    }
    const FBoxSphereBounds Bounds = Hurdle->GetStaticMesh()->GetBounds();
    const double EdgeInset = (Bounds.BoxExtent.X
        - FMath::Abs(Basis.InverseTransformPosition(Front.ImpactPoint).X - Bounds.Origin.X))
        * FMath::Abs(Basis.GetScale3D().X);
    if (EdgeInset < 33.0)
    {
        return false;
    }
    FHitResult StartFloor, Top, Back;
    const FVector TopProbe = FVector(Front.ImpactPoint.X, Front.ImpactPoint.Y, Foot.Z) + Crossing * 10.0;
    const FVector BackProbe = Front.ImpactPoint + Crossing * 34;
    if (!QueryLine(Fighter, Foot + FVector(0, 0, 4), Foot - FVector(0, 0, 12), StartFloor)
        || !Movement->IsWalkable(StartFloor) || StartFloor.GetComponent() != Movement->CurrentFloor.HitResult.GetComponent()
        || !QueryLine(Fighter, TopProbe + FVector(0, 0, 68), TopProbe + FVector(0, 0, 34), Top)
        || Top.GetComponent() != Front.GetComponent() || !Movement->IsWalkable(Top)
        || !QueryLine(Fighter, BackProbe, BackProbe - Crossing * 24, Back)
        || Back.GetComponent() != Front.GetComponent() || FVector::DotProduct(Back.ImpactNormal, Crossing) < .95
        || FVector::DotProduct(Back.ImpactPoint - Top.ImpactPoint, Crossing) <= 0.0)
    {
        return false;
    }

    const FVector LandXY = FVector(Back.ImpactPoint.X, Back.ImpactPoint.Y, Foot.Z) + Crossing * (Radius + 33);
    FHitResult Landing;
    if (!QueryLine(Fighter, LandXY + FVector(0, 0, 16), LandXY - FVector(0, 0, 16), Landing)
        || Landing.GetComponent() != StartFloor.GetComponent() || !Movement->IsWalkable(Landing))
    {
        return false;
    }
    const FVector Destination(LandXY.X, LandXY.Y, Landing.ImpactPoint.Z + HalfHeight + 2.0);
    const double CrossHeight = Top.ImpactPoint.Z + HalfHeight + 6.0;
    const FVector CrossStart(Origin.X, Origin.Y, CrossHeight);
    const FVector CrossEnd(Destination.X, Destination.Y, CrossHeight);
    if (!FindVaultLanding(Fighter, Destination, Crossing, Hurdle, Landing) || !ClearSweep(Fighter, Origin, CrossStart)
        || !ClearSweep(Fighter, CrossStart, CrossEnd) || !ClearSweep(Fighter, CrossEnd, Destination))
    {
        return false;
    }

    Phase = EPhase::Vaulting;
    PhaseSeconds = 0.f;
    PhaseOrigin = Origin;
    Surface = Front.GetComponent();
    SurfaceFacing = Crossing;
    VaultCrossStart = CrossStart;
    VaultCrossEnd = CrossEnd;
    VaultLanding = Destination;
    VaultFloor = Landing.GetComponent();
    VaultInputForward = Forward;
    Movement->StopMovementImmediately();
    Movement->SetMovementMode(MOVE_Custom, TraversalCustomMode);
    Fighter.SetLocomotionFootIK(false);
    Fighter.PlayPose(Fighter.RelayVaultPose, 1.f, .045f, .08f);
    VaultMontage = Fighter.CurrentPose;
    LogTraversal(Fighter, TEXT("low_vault_begin"));
    return true;
}

bool URiverlightKineticTraversal::RequestVaultStrike(ARiverlightDojoFighter& Fighter, ERiverlightDojoStrike Strike)
{
    if (!IsVaulting())
    {
        return false;
    }
    const auto* Mode = Fighter.GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
    const bool bSelectedTap = Court && !Court->HasRelayGroupRound() && Court->UsesSelectedRelayTaps(Fighter, true);
    const bool bLegacyStrike = Strike == ERiverlightDojoStrike::Jab || Strike == ERiverlightDojoStrike::RoundKick;
    const bool bAdditionalTap = Strike == ERiverlightDojoStrike::ChargedPunch || Strike == ERiverlightDojoStrike::FrontKick;
    auto* Receiver = Fighter.Opponent.Get();
    if ((bLegacyStrike || (bSelectedTap && bAdditionalTap))
        && !VaultStrike && PhaseSeconds >= VaultDuration - .13f && Fighter.AllowsMovement()
        && IsValid(Receiver) && Receiver->Opponent.Get() == &Fighter && Receiver->Health > 0
        && Receiver->IsKineticGuardResponseGrounded() && !Receiver->IsClinchBusy()
        && FVector::DistSquared2D(VaultLanding, Receiver->GetActorLocation()) <= FMath::Square(145.0))
    {
        VaultReceiver = Receiver;
        VaultStrike = Strike;
        bVaultSelectedTap = bSelectedTap;
        LogTraversal(Fighter, TEXT("low_vault_strike_queued"));
    }
    return true;
}

void URiverlightKineticTraversal::CheckVaultInterruption(ARiverlightDojoFighter& Fighter)
{
    const auto* Movement = Fighter.GetCharacterMovement();
    if (IsVaulting() && (!Fighter.IsSoloRelayPractice() || !Fighter.AllowsMovement() || !Surface.IsValid()
        || Movement->MovementMode != MOVE_Custom || Movement->CustomMovementMode != TraversalCustomMode
        || Movement->HasAnimRootMotion() || Movement->CurrentRootMotion.HasActiveRootMotionSources()))
    {
        FinishVault(Fighter, nullptr, FVector::ZeroVector);
    }
}

void URiverlightKineticTraversal::MoveVault(ARiverlightDojoFighter& Fighter, float DeltaSeconds)
{
    FHitResult Floor;
    if (!FindVaultLanding(Fighter, VaultLanding, SurfaceFacing, Surface.Get(), Floor) || Floor.GetComponent() != VaultFloor.Get())
    {
        FinishVault(Fighter, nullptr, FVector::ZeroVector);
        return;
    }
    if (VaultStrike && (!VaultReceiver.IsValid() || VaultReceiver.Get() != Fighter.Opponent.Get()
        || VaultReceiver->Opponent.Get() != &Fighter || VaultReceiver->Health <= 0
        || !VaultReceiver->IsKineticGuardResponseGrounded() || VaultReceiver->IsClinchBusy()
        || FVector::DistSquared2D(VaultLanding, VaultReceiver->GetActorLocation()) > FMath::Square(145.0)))
    {
        VaultStrike.Reset();
    }

    const float EndTime = FMath::Min(PhaseSeconds + DeltaSeconds, VaultDuration);
    const float Boundaries[] = { .15f, .42f, VaultDuration };
    const FVector Waypoints[] = { PhaseOrigin, VaultCrossStart, VaultCrossEnd, VaultLanding };
    for (int32 Index = 0; Index < 3 && PhaseSeconds < EndTime; ++Index)
    {
        if (PhaseSeconds >= Boundaries[Index])
        {
            continue;
        }
        const float SegmentStart = Index == 0 ? 0.f : Boundaries[Index - 1];
        PhaseSeconds = FMath::Min(EndTime, Boundaries[Index]);
        const float Alpha = (PhaseSeconds - SegmentStart) / (Boundaries[Index] - SegmentStart);
        const FVector Next = FMath::Lerp(Waypoints[Index], Waypoints[Index + 1], Alpha);
        FHitResult Hit;
        if (!MoveSwept(Fighter, Next - Fighter.GetActorLocation(), SurfaceFacing, Hit)
            || !Fighter.GetActorLocation().Equals(Next, .75))
        {
            FinishVault(Fighter, nullptr, FVector::ZeroVector);
            return;
        }
    }
    if (PhaseSeconds >= VaultDuration)
    {
        const FVector VaultRight = FVector::CrossProduct(FVector::UpVector, VaultInputForward);
        const FVector Demand = (VaultInputForward * Fighter.ForwardIntent
            + VaultRight * Fighter.RightIntent).GetClampedToMaxSize(1.0);
        const double ExitDemand = FMath::Clamp(FVector::DotProduct(Demand, SurfaceFacing), 0.0, 1.0);
        FinishVault(Fighter, &Floor, SurfaceFacing * (ExitDemand * 220.0));
    }
}

void URiverlightKineticTraversal::FinishVault(ARiverlightDojoFighter& Fighter, const FHitResult* Floor, const FVector& Velocity)
{
    auto* Movement = Fighter.GetCharacterMovement();
    auto* Receiver = VaultReceiver.Get();
    const TOptional<ERiverlightDojoStrike> Strike = VaultStrike;
    const bool bSelectedTap = bVaultSelectedTap;
    if (VaultMontage.IsValid() && Fighter.CurrentPose == VaultMontage.Get())
    {
        Fighter.StopPose(.08f);
    }
    Fighter.SetLocomotionFootIK(true);
    Reset();
    if (Movement->MovementMode == MOVE_Custom && Movement->CustomMovementMode == TraversalCustomMode)
    {
        Movement->SetMovementMode(Floor ? MOVE_Walking : MOVE_Falling);
        Movement->Velocity = Floor ? Velocity : FVector::ZeroVector;
    }
    const bool bGrounded = Floor && Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor()
        && Movement->CurrentFloor.HitResult.GetComponent() == Floor->GetComponent();
    if (!bGrounded && Floor && Movement->IsMovingOnGround())
    {
        Movement->SetMovementMode(MOVE_Falling);
    }
    LogTraversal(Fighter, bGrounded ? TEXT("low_vault_landed") : TEXT("low_vault_interrupted"));
    if (bGrounded && Strike && IsValid(Receiver))
    {
        const auto* Mode = Fighter.GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
        if (auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr)
        {
            Court->TryVaultLandingStrike(Fighter, *Receiver, *Strike, bSelectedTap);
        }
    }
}

bool URiverlightKineticTraversal::FindWall(const ARiverlightDojoFighter& Fighter, const FVector& Direction,
    FName Tag, FHitResult& Hit) const
{
    if (Direction.IsNearlyZero())
    {
        return false;
    }
    const FVector Origin = Fighter.GetActorLocation();
    const double Reach = Fighter.GetCapsuleComponent()->GetScaledCapsuleRadius() + WallReachBeyondCapsule;
    if (!QueryLine(Fighter, Origin, Origin + Direction * Reach, Hit) || FMath::Abs(Hit.ImpactNormal.Z) > 0.15)
    {
        return false;
    }
    const UPrimitiveComponent* SurfaceHit = Hit.GetComponent();
    return SurfaceHit && SurfaceHit->GetCollisionObjectType() == ECC_WorldStatic && SurfaceHit->ComponentHasTag(Tag);
}

void URiverlightKineticTraversal::Attach(ARiverlightDojoFighter& Fighter, EPhase NewPhase, const FHitResult& Wall,
    const FVector& Facing)
{
    Phase = NewPhase;
    PhaseOrigin = Fighter.GetActorLocation();
    PhaseSeconds = 0.f;
    Surface = Wall.GetComponent();
    SurfaceNormal = Wall.ImpactNormal.GetSafeNormal2D();
    SurfaceFacing = Facing;
    PriorJumps = Fighter.JumpCurrentCount;
    Fighter.GetCharacterMovement()->SetMovementMode(MOVE_Custom, TraversalCustomMode);
    bUsedWallRun |= NewPhase == EPhase::WallRun;
    bUsedClimb |= NewPhase == EPhase::WallClimb;
    if (NewPhase == EPhase::WallRun && bWallRunPoseEnabled)
    {
        Fighter.SetKineticWallRunGait(true);
        TraceWallPalm(Fighter);
    }
    LogTraversal(Fighter, NewPhase == EPhase::WallRun ? TEXT("wallrun_start") : TEXT("climb_start"),
        FString::Printf(TEXT("surface=%s distance_cm=%.3f nx=%.3f ny=%.3f nz=%.3f"),
            *GetNameSafe(Surface.Get()), Wall.Distance, SurfaceNormal.X, SurfaceNormal.Y, Wall.ImpactNormal.Z));
}

void URiverlightKineticTraversal::Leave(ARiverlightDojoFighter& Fighter, const TCHAR* Reason, const FVector& ExitVelocity)
{
    if (Phase == EPhase::WallRun && bWallRunPoseEnabled)
    {
        Fighter.SetKineticWallRunGait(false);
        bWallPalmFound = false;
    }
    auto* Movement = Fighter.GetCharacterMovement();
    const FVector Travel = Fighter.GetActorLocation() - PhaseOrigin;
    const TCHAR* Event = Phase == EPhase::WallRun ? TEXT("wallrun_end")
        : Phase == EPhase::WallClimb ? TEXT("climb_end") : Phase == EPhase::Hanging ? TEXT("ledge_drop") : TEXT("mantle_end");
    LogTraversal(Fighter, Event, FString::Printf(TEXT("reason=%s travel_cm=%.3f rise_cm=%.3f elapsed_s=%.3f"),
        Reason, Travel.Size2D(), Travel.Z, PhaseSeconds));
    if (Movement->MovementMode == MOVE_Custom && Movement->CustomMovementMode == TraversalCustomMode)
    {
        Movement->SetMovementMode(MOVE_Falling);
        Movement->Velocity = ExitVelocity;
    }
    if (Movement->IsFalling())
    {
        Fighter.JumpCurrentCount = FMath::Max(Fighter.JumpCurrentCount, PriorJumps);
        Fighter.JumpCurrentCountPreJump = Fighter.JumpCurrentCount;
    }
    Phase = EPhase::Air;
    bLedgePalmsFound = bMantleRequested = false;
    if (!bPendingMantleLanding)
    {
        Surface.Reset();
    }
}

bool URiverlightKineticTraversal::Drive(ARiverlightDojoFighter& Fighter, const FVector& Demand, float DeltaSeconds)
{
    auto* Movement = Fighter.GetCharacterMovement();
    const FVector Origin = Fighter.GetActorLocation();
    if (WallKickoff)
    {
        TickWallKickoff(Fighter);
        if (WallKickoff)
        {
            // Native Falling integrates gravity and capsule collision. Withhold only locomotion input.
            Fighter.ConsumeMovementInputVector();
            return true;
        }
    }
    if (IsVaulting())
    {
        CheckVaultInterruption(Fighter);
        if (IsVaulting())
        {
            MoveVault(Fighter, DeltaSeconds);
        }
        return true;
    }
    if (bTrackedJump)
    {
        JumpApexZ = FMath::Max(JumpApexZ, Origin.Z);
    }
    if (Movement->IsMovingOnGround() && bReportGrounded)
    {
        bReportGrounded = false;
        const auto& Floor = Movement->CurrentFloor;
        LogTraversal(Fighter, TEXT("grounded"), FString::Printf(TEXT("walkable=%d support=%s floor_z_cm=%.3f"),
            Floor.IsWalkableFloor(), *GetNameSafe(Floor.HitResult.GetComponent()), Floor.HitResult.ImpactPoint.Z));
    }
    if (OwnsMotion() && (Movement->MovementMode != MOVE_Custom || Movement->CustomMovementMode != TraversalCustomMode
        || !Fighter.AllowsMovement()))
    {
        Leave(Fighter, TEXT("interrupted"), Movement->Velocity);
        return false;
    }
    if (Phase == EPhase::Mantling)
    {
        MoveMantle(Fighter, DeltaSeconds);
        return true;
    }
    PhaseSeconds += DeltaSeconds;
    if (Phase == EPhase::Hanging)
    {
        if (!Surface.IsValid() || PhaseSeconds > HangDuration || FVector::DotProduct(Demand, SurfaceNormal) > 0.5)
        {
            Leave(Fighter, TEXT("hang_release"), SurfaceNormal * 60.0 - FVector::UpVector * 60.0);
        }
        else if (bMantleRequested && PhaseSeconds >= LedgeReachSeconds + LedgePlantSeconds)
        {
            BeginMantle(Fighter);
        }
        return true;
    }
    const FVector Direction = Demand.GetSafeNormal2D();
    FHitResult Wall;
    if (Phase == EPhase::Air)
    {
        if (!Movement->IsFalling() || !bJumpHeld || Movement->Velocity.Z < -440.0 || bPendingMantleLanding
            || !Fighter.AllowsMovement())
        {
            return false;
        }
        if (!bUsedClimb && FindWall(Fighter, Direction, ClimbTag, Wall)
            && FVector::DotProduct(Direction, -Wall.ImpactNormal) >= 0.6)
        {
            Attach(Fighter, EPhase::WallClimb, Wall, -Wall.ImpactNormal.GetSafeNormal2D());
        }
        else if (!bUsedWallRun)
        {
            const FVector Side = FVector::CrossProduct(FVector::UpVector, Direction);
            if (FindWall(Fighter, Side, RunTag, Wall) || FindWall(Fighter, -Side, RunTag, Wall))
            {
                const FVector Normal = Wall.ImpactNormal.GetSafeNormal2D();
                const FVector Tangent = FVector::VectorPlaneProject(Direction, Normal).GetSafeNormal2D();
                if (FMath::Abs(FVector::DotProduct(Direction, Normal)) <= 0.35
                    && FVector::DotProduct(Tangent, Movement->Velocity) >= 120.0)
                {
                    Attach(Fighter, EPhase::WallRun, Wall, Tangent);
                }
            }
        }
        if (!OwnsMotion())
        {
            return false;
        }
    }

    const bool bRunning = Phase == EPhase::WallRun;
    if (!bJumpHeld || FVector::DotProduct(Direction, SurfaceFacing) < 0.45)
    {
        const FVector Exit = bRunning ? SurfaceFacing * 370.0 - FVector::UpVector * 75.0
            : SurfaceNormal * 50.0 - FVector::UpVector * 75.0;
        Leave(Fighter, TEXT("input_released"), Exit);
        return true;
    }
    if (PhaseSeconds >= (bRunning ? WallRunDuration : WallClimbDuration)
        || !FindWall(Fighter, -SurfaceNormal, bRunning ? RunTag : ClimbTag, Wall) || Wall.GetComponent() != Surface.Get())
    {
        const FVector Exit = bRunning ? SurfaceFacing * 370.0 - FVector::UpVector * 65.0
            : SurfaceNormal * 55.0 - FVector::UpVector * 85.0;
        Leave(Fighter, TEXT("surface_end"), Exit);
        return true;
    }
    if (!bRunning && CatchLedge(Fighter, Wall))
    {
        return true;
    }

    const double Radius = Fighter.GetCapsuleComponent()->GetScaledCapsuleRadius();
    const double GripRate = FMath::Clamp((Wall.Distance - Radius - WallClearanceCm) * 10.0, -120.0, 185.0);
    const FVector Follow = -SurfaceNormal * GripRate;
    const double VerticalSpeed = bRunning ? FMath::Lerp(52.0, -115.0, FMath::Clamp(PhaseSeconds / WallRunDuration, 0.0, 1.0))
        : ClimbSpeedCmS;
    const FVector Velocity = (bRunning ? SurfaceFacing * WallRunSpeedCmS : FVector::ZeroVector)
        + FVector::UpVector * VerticalSpeed + Follow;
    FHitResult Hit;
    if (!MoveSwept(Fighter, Velocity * FMath::Min(DeltaSeconds, 0.05f), SurfaceFacing, Hit))
    {
        Leave(Fighter, TEXT("forward_blocked"), SurfaceNormal * 72.0 - FVector::UpVector * 80.0);
        return true;
    }
    Movement->Velocity = Velocity;
    if (bRunning && bWallRunPoseEnabled)
    {
        TraceWallPalm(Fighter);
    }
    return true;
}

bool URiverlightKineticTraversal::CatchLedge(ARiverlightDojoFighter& Fighter, const FHitResult& Wall)
{
    const auto* Capsule = Fighter.GetCapsuleComponent();
    const FVector Current = Fighter.GetActorLocation();
    const double Radius = Capsule->GetScaledCapsuleRadius();
    if (Wall.Distance > Radius + WallClearanceCm + 12.0)
    {
        return false;
    }
    const FVector Inset = Wall.ImpactPoint - SurfaceNormal * (Radius + 24.0);
    FHitResult Top;
    if (!QueryLine(Fighter, FVector(Inset.X, Inset.Y, Current.Z + 76.0),
        FVector(Inset.X, Inset.Y, Current.Z + 35.0), Top)
        || Top.GetComponent() != Surface.Get() || !Fighter.GetCharacterMovement()->IsWalkable(Top))
    {
        return false;
    }
    const double TopZ = Top.ImpactPoint.Z;
    const FVector Outside = Wall.ImpactPoint + SurfaceNormal * (Radius + WallClearanceCm);
    const FVector Hang(Outside.X, Outside.Y, TopZ - LedgeHangDepthCm);
    const double StandZ = TopZ + Capsule->GetScaledCapsuleHalfHeight() + StandClearanceCm;
    const FVector Rise(Outside.X, Outside.Y, StandZ);
    const FVector Finish(Inset.X, Inset.Y, StandZ);
    if (!ClearCapsule(Fighter, Hang) || !ClearCapsule(Fighter, Finish)
        || !ClearSweep(Fighter, Current, Hang) || !ClearSweep(Fighter, Hang, Rise) || !ClearSweep(Fighter, Rise, Finish))
    {
        return false;
    }
    FHitResult HangMove;
    if (!MoveSwept(Fighter, Hang - Current, SurfaceFacing, HangMove))
    {
        return false;
    }
    LogTraversal(Fighter, TEXT("climb_end"), FString::Printf(TEXT("reason=ledge rise_cm=%.3f elapsed_s=%.3f"),
        Fighter.GetActorLocation().Z - PhaseOrigin.Z, PhaseSeconds));
    Phase = EPhase::Hanging;
    PhaseOrigin = Fighter.GetActorLocation();
    PhaseSeconds = 0.f;
    MantleRise = Rise;
    MantleFinish = Finish;
    bLedgePalmsFound = bLedgePlantEnabled && FindLedgePalms(Fighter, Wall.ImpactPoint, TopZ);
    Fighter.GetCharacterMovement()->Velocity = FVector::ZeroVector;
    LogTraversal(Fighter, TEXT("ledge_grab"), FString::Printf(TEXT("surface=%s top_z_cm=%.3f stand_z_cm=%.3f"),
        *GetNameSafe(Surface.Get()), TopZ, StandZ));
    return true;
}

bool URiverlightKineticTraversal::FindLedgePalms(const ARiverlightDojoFighter& Fighter, const FVector& Edge, double TopZ)
{
    const FVector Inward = -SurfaceNormal;
    const FVector Across = FVector::CrossProduct(FVector::UpVector, Inward);
    const FVector Center = FVector(Edge.X, Edge.Y, TopZ) + Inward * 5.0;
    auto TracePalm = [&](const FVector& Hint, FVector& Out)
    {
        FHitResult Top;
        if (!QueryLine(Fighter, Hint + FVector::UpVector * 9.0, Hint - FVector::UpVector * 6.0, Top)
            || Top.GetComponent() != Surface.Get() || !Fighter.GetCharacterMovement()->IsWalkable(Top)
            || FMath::Abs(Top.ImpactPoint.Z - TopZ) > 3.0)
        {
            return false;
        }
        Out = Top.ImpactPoint + FVector::UpVector * 2.5;
        return true;
    };
    return TracePalm(Center - Across * 18.0, LeftPalm) && TracePalm(Center + Across * 18.0, RightPalm);
}

bool URiverlightKineticTraversal::SampleLedgePlant(FRiverlightLedgePlantTargets& Targets) const
{
    if (!bLedgePalmsFound || !Surface.IsValid() || (Phase != EPhase::Hanging && Phase != EPhase::Mantling))
    {
        return false;
    }
    const float Weight = Phase == EPhase::Hanging ? FMath::SmoothStep(0.f, LedgeReachSeconds, PhaseSeconds)
        : 1.0f - FMath::SmoothStep(0.f, LedgeReleaseSeconds, PhaseSeconds);
    Targets = {LeftPalm, RightPalm, -SurfaceNormal, Weight};
    return Weight > UE_SMALL_NUMBER;
}

bool URiverlightKineticTraversal::NeedsClimbView() const
{
    return bLedgePlantEnabled && (Phase == EPhase::WallClimb || Phase == EPhase::Hanging || Phase == EPhase::Mantling);
}

bool URiverlightKineticTraversal::GetWallRunSide(bool& bLeft) const
{
    if (Phase != EPhase::WallRun || !bWallRunPoseEnabled || !Surface.IsValid())
    {
        return false;
    }
    const FVector TravelRight = FVector::CrossProduct(FVector::UpVector, SurfaceFacing);
    bLeft = FVector::DotProduct(SurfaceNormal, TravelRight) > 0.0;
    return true;
}

void URiverlightKineticTraversal::TraceWallPalm(const ARiverlightDojoFighter& Fighter)
{
    const FVector Start = Fighter.GetActorLocation() + SurfaceFacing * 24.0 + FVector::UpVector * 38.0;
    const double Reach = Fighter.GetCapsuleComponent()->GetScaledCapsuleRadius() + WallClearanceCm + 18.0;
    FHitResult Contact;
    bWallPalmFound = QueryLine(Fighter, Start, Start - SurfaceNormal * Reach, Contact)
        && Contact.GetComponent() == Surface.Get() && FVector::DotProduct(Contact.ImpactNormal, SurfaceNormal) > 0.94;
    if (bWallPalmFound)
    {
        WallPalm = Contact.ImpactPoint + SurfaceNormal * 2.5;
    }
}

bool URiverlightKineticTraversal::SampleWallPalm(FRiverlightLedgePlantTargets& Targets) const
{
    bool bLeft = false;
    if (!bWallPalmFound || !GetWallRunSide(bLeft))
    {
        return false;
    }
    const float Weight = FMath::SmoothStep(0.f, WallPalmBlendSeconds, PhaseSeconds);
    Targets = {WallPalm, WallPalm, -SurfaceNormal, Weight};
    Targets.Hands = bLeft ? ERiverlightLedgeHands::Left : ERiverlightLedgeHands::Right;
    Targets.FingerDirection = (SurfaceFacing * 0.42 + FVector::UpVector * 0.91).GetSafeNormal();
    Targets.PalmDorsalNormal = SurfaceNormal;
    return Weight > UE_SMALL_NUMBER;
}

void URiverlightKineticTraversal::BeginMantle(ARiverlightDojoFighter& Fighter)
{
    bMantleRequested = false;
    const FVector Position = Fighter.GetActorLocation();
    if (!Surface.IsValid() || !ClearCapsule(Fighter, MantleFinish) || !ClearSweep(Fighter, Position, MantleRise)
        || !ClearSweep(Fighter, MantleRise, MantleFinish))
    {
        LogTraversal(Fighter, TEXT("mantle_blocked"));
        return;
    }
    Phase = EPhase::Mantling;
    PhaseOrigin = Position;
    PhaseSeconds = 0.f;
    bMovedUp = false;
    LogTraversal(Fighter, TEXT("mantle_start"), FString::Printf(TEXT("stand_x_cm=%.3f stand_y_cm=%.3f stand_z_cm=%.3f"),
        MantleFinish.X, MantleFinish.Y, MantleFinish.Z));
}

void URiverlightKineticTraversal::MoveMantle(ARiverlightDojoFighter& Fighter, float DeltaSeconds)
{
    PhaseSeconds += DeltaSeconds;
    const FVector Target = bMovedUp ? MantleFinish : MantleRise;
    const FVector Delta = Target - Fighter.GetActorLocation();
    FHitResult Hit;
    if (!Surface.IsValid() || PhaseSeconds > 1.4
        || !MoveSwept(Fighter, Delta.GetClampedToMaxSize(MantleSpeedCmS * FMath::Min(DeltaSeconds, 0.05f)), SurfaceFacing, Hit))
    {
        Leave(Fighter, TEXT("mantle_blocked"), SurfaceNormal * 75.0 - FVector::UpVector * 95.0);
        return;
    }
    if (FVector::DistSquared(Fighter.GetActorLocation(), Target) <= 1.0)
    {
        if (bMovedUp)
        {
            bPendingMantleLanding = true;
            Leave(Fighter, TEXT("clear_top"), -FVector::UpVector * 80.0);
        }
        else
        {
            bMovedUp = true;
        }
    }
}

FString URiverlightKineticTraversal::Hint(const ARiverlightDojoFighter& Fighter, bool bRelay) const
{
    if (bRelay)
    {
        if (WallKickoff)
        {
            return TEXT("HK queued on landing  |  Tap Jump to cancel");
        }
        switch (Phase)
        {
            case EPhase::WallRun:
            {
                const auto* Mode = Fighter.GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
                const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
                const auto* Rival = Fighter.GetSparringOpponent();
                if (IsWallKickoffBand(Fighter) && Court && Rival && Court->IsWallKickoffPair(Fighter, *Rival))
                {
                    return TEXT("Kick off toward the mat: K / RB / R1");
                }
                return TEXT("Move along the wall and hold Space / A / Cross");
            }
            case EPhase::WallClimb: return TEXT("Keep moving into the deck and hold Space / A");
            case EPhase::Hanging: return TEXT("Ledge caught. Release, then tap Space / A to pull up");
            case EPhase::Mantling: return TEXT("Pulling up");
            case EPhase::Vaulting:
                return VaultStrike ? TEXT("Strike queued")
                    : TEXT("Hold forward. Tap a strike just before landing.");
            default:
                if (const FVector Position = Fighter.GetActorLocation();
                    Position.X >= -920.0 && Position.X <= -670.0 && Position.Y >= 415.0 && Position.Y <= 590.0)
                {
                    return TEXT("Wall kick: face Casual Teal from the east lane and Tab / R3. Run south along the wall and hold Jump.");
                }
                if (Fighter.HasRelayVaultHint())
                {
                    const FVector Position = Fighter.GetActorLocation();
                    if (FMath::Abs(Position.X + 484.0) < 139.0 && Position.Y >= 450.0 && Position.Y <= 725.0)
                    {
                        return TEXT("Cyan hurdle: face rival from center north lane. Tab / R3, then forward + Jump");
                    }
                    return TEXT("Move toward the landing and tap Space / A / Cross");
                }
                return TEXT("Deck: jump into face   |   Wall: run alongside   |   Hold Space / A");
        }
    }
    switch (Phase)
    {
        case EPhase::WallRun: return TEXT("Wall run   |   Hold Space and move along the wall");
        case EPhase::WallClimb: return TEXT("Wall climb   |   Hold Space and move into the wall");
        case EPhase::Hanging: return TEXT("Ledge caught   |   Release and tap Space to pull up");
        case EPhase::Mantling: return TEXT("Pulling up");
        default:
            return Fighter.GetCharacterMovement()->IsFalling() && Fighter.JumpCurrentCount >= Fighter.JumpMaxCount
                ? TEXT("Double jump spent   |   Land to regain it")
                : TEXT("Space twice to double jump   |   Hold Space near a marked wall");
    }
}

FRotator URiverlightKineticTraversal::GetLean(const ARiverlightDojoFighter& Fighter) const
{
    if (Phase == EPhase::WallRun)
    {
        // The planted arm supplies the contact. A smaller roll leaves room for the head at the wall.
        const double Roll = bWallRunPoseEnabled ? 8.5 : 19.0;
        const double Lean = FVector::DotProduct(SurfaceNormal, Fighter.GetActorRightVector()) < 0.0 ? Roll : -Roll;
        return FRotator(-8.0, 0.0, Lean);
    }
    if (IsVaulting())
    {
        return FRotator::ZeroRotator;
    }
    return FRotator(Phase == EPhase::Hanging ? -4.0 : -15.0, 0.0, 0.0);
}
