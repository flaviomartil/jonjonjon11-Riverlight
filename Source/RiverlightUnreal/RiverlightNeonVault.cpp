#include "RiverlightFlightSurveyor.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "RiverlightNeonBattleCity.h"
#include "RiverlightNeonBattleDirector.h"
#include "RiverlightSkyCombat.h"

namespace
{
    constexpr double LiftEnd = .25;
    constexpr double CrossEnd = .70;
}

bool ARiverlightFlightSurveyor::CanQueueNeonTraversalStrike() const
{
    if (NeonVault)
    {
        return NeonVault->Progress >= CrossEnd;
    }
    return IsNeonMantling() && NeonLedge->Elapsed >= .75;
}

bool ARiverlightFlightSurveyor::TryBeginNeonVault(const FVector& Intent)
{
    auto* Combat = NeonCombat.Get();
    const auto* Director = NeonBattleDirector.Get();
    auto* Movement = GetCharacterMovement();
    auto* Anim = GetMesh()->GetAnimInstance();
    if (!Combat || !Director || !Anim || !NeonVaultPose || NeonVaultPose->HasRootMotion()
        || Intent.SizeSquared2D() < FMath::Square(.42)
        || !Combat->CanBeginNeonTraversal() || !Movement->CurrentFloor.IsWalkableFloor()
        || Movement->HasAnimRootMotion() || Movement->CurrentRootMotion.HasActiveRootMotionSources())
    {
        return false;
    }

    const auto* Body = GetCapsuleComponent();
    const double Radius = Body->GetScaledCapsuleRadius();
    const double HalfHeight = Body->GetScaledCapsuleHalfHeight();
    const FVector Origin = GetActorLocation();
    const FHitResult& StartFloor = Movement->CurrentFloor.HitResult;
    const double FloorZ = StartFloor.ImpactPoint.Z;
    const FVector Bearing = Intent.GetSafeNormal2D();
    const ECollisionChannel Channel = Body->GetCollisionObjectType();
    FCollisionQueryParams Params(SCENE_QUERY_STAT(NeonVault), false, this);
    FCollisionResponseParams Responses;
    Body->InitSweepCollisionParams(Params, Responses);
    const auto Trace = [&](const FVector& Start, const FVector& End, FHitResult& Hit)
    {
        return GetWorld()->LineTraceSingleByChannel(Hit, Start, End, Channel, Params, Responses)
            && !Hit.bStartPenetrating;
    };

    const FVector FrontProbe(Origin.X, Origin.Y, FloorZ + 27.0);
    FHitResult Front;
    if (!Trace(FrontProbe, FrontProbe + Bearing * (Radius + 65.0), Front))
    {
        return false;
    }
    const auto* City = Cast<ARiverlightNeonBattleCity>(Front.GetActor());
    if (!City || !City->IsVaultHurdle(Front) || !City->IsTraversalSurfaceIntact(Front.GetComponent(), Front.Item)
        || FMath::Abs(Front.ImpactNormal.Z) > .10)
    {
        return false;
    }

    const FVector Crossing = -Front.ImpactNormal.GetSafeNormal2D();
    const FVector Right = FVector::CrossProduct(FVector::UpVector, Crossing);
    if (FVector::DotProduct(Bearing, Crossing) < .83)
    {
        return false;
    }
    for (const double Side : {-1.0, 1.0})
    {
        const FVector Edge = FrontProbe + Right * (Radius + 7.0) * Side;
        FHitResult EdgeHit;
        if (!Trace(Edge, Edge + Crossing * (Radius + 65.0), EdgeHit) || !City->IsVaultHurdle(EdgeHit))
        {
            return false;
        }
    }

    FHitResult Top, Back;
    const FVector TopProbe = FVector(Front.ImpactPoint.X, Front.ImpactPoint.Y, FloorZ) + Crossing * 12.0;
    if (!Trace(TopProbe + FVector(0, 0, 65), TopProbe + FVector(0, 0, 37), Top)
        || !City->IsVaultHurdle(Top) || !Movement->IsWalkable(Top)
        || !Trace(Front.ImpactPoint + Crossing * 46.0, Front.ImpactPoint + Crossing * 14.0, Back)
        || !City->IsVaultHurdle(Back) || FVector::DotProduct(Back.ImpactNormal, Crossing) < .96)
    {
        return false;
    }

    // Preserve the original approach lane even if the aim trace hit the face at an angle.
    const double PastRear = FVector::DotProduct(Back.ImpactPoint - Origin, Crossing) + Radius + 32.0;
    const FVector LandingXY = Origin + Crossing * PastRear;
    const FVector LandingProbe(LandingXY.X, LandingXY.Y, FloorZ);
    FHitResult Floor;
    if (!Trace(LandingProbe + FVector(0, 0, 17), LandingProbe - FVector(0, 0, 17), Floor)
        || !Movement->IsWalkable(Floor) || Floor.GetComponent() != StartFloor.GetComponent()
        || Floor.Item != StartFloor.Item)
    {
        return false;
    }

    FNeonVault Vault;
    Vault.Start = Origin;
    Vault.Raised = FVector(Origin.X, Origin.Y, Top.ImpactPoint.Z + HalfHeight + 7.0);
    Vault.Landing = FVector(LandingXY.X, LandingXY.Y, Floor.ImpactPoint.Z + HalfHeight + 2.5);
    Vault.Across = FVector(Vault.Landing.X, Vault.Landing.Y, Vault.Raised.Z);
    Vault.Floor = Floor.GetComponent();
    Vault.FloorItem = Floor.Item;
    Vault.Hurdle = Front.GetComponent();
    Vault.HurdleItem = Front.Item;
    Vault.EntryHealth = Director->GetPilotHealth();
    Vault.Seconds = IsNeonXRActive() ? .72 : .60;
    const auto Clear = [&](const FVector& Start, const FVector& End)
    {
        return !GetWorld()->SweepTestByChannel(Start, End, Body->GetComponentQuat(),
            Channel, Body->GetCollisionShape(), Params, Responses);
    };
    if (!Clear(Vault.Start, Vault.Raised) || !Clear(Vault.Raised, Vault.Across) || !Clear(Vault.Across, Vault.Landing))
    {
        return false;
    }

    Vault.Montage = Anim->PlaySlotAnimationAsDynamicMontage(NeonVaultPose.Get(), TEXT("DefaultSlot"), .045f, .08f,
        static_cast<float>(NeonVaultPose->GetPlayLength() / Vault.Seconds));
    if (!Vault.Montage.IsValid())
    {
        return false;
    }

    StopJumping();
    ConsumeMovementInputVector();
    Movement->StopMovementImmediately();
    Movement->SetMovementMode(MOVE_None);
    if (!IsNeonXRActive())
    {
        SetActorRotation(FRotator(0, Crossing.Rotation().Yaw, 0));
    }
    NeonVault.Emplace(MoveTemp(Vault));
    LogFlightEvent(TEXT("neon_vault_begin"), 0.0);
    return true;
}

void ARiverlightFlightSurveyor::TickNeonVault(float DeltaSeconds)
{
    FNeonVault& Vault = NeonVault.GetValue();
    const auto* Director = NeonBattleDirector.Get();
    if (!Director || Director->GetPilotHealth() < Vault.EntryHealth
        || GetCharacterMovement()->MovementMode != MOVE_None)
    {
        FinishNeonVault(false);
        return;
    }

    if (IsNeonSupportGone(Vault.Floor.Get(), Vault.FloorItem)
        || (Vault.Progress < CrossEnd && IsNeonSupportGone(Vault.Hurdle.Get(), Vault.HurdleItem)))
    {
        FinishNeonVault(false);
        BeginNeonSupportRecovery(FVector::ZeroVector);
        return;
    }

    const double End = FMath::Min(1.0, Vault.Progress + FMath::Min(static_cast<double>(DeltaSeconds), .25) / Vault.Seconds);
    // Split a long frame at phase boundaries so the capsule never cuts diagonally through the hurdle.
    while (Vault.Progress < End)
    {
        const double Next = FMath::Min(End, Vault.Progress < LiftEnd ? LiftEnd : Vault.Progress < CrossEnd ? CrossEnd : 1.0);
        FVector Destination;
        if (Next <= LiftEnd)
        {
            Destination = FMath::Lerp(Vault.Start, Vault.Raised, FMath::SmoothStep(0.0, LiftEnd, Next));
        }
        else if (Next <= CrossEnd)
        {
            Destination = FMath::Lerp(Vault.Raised, Vault.Across, FMath::SmoothStep(LiftEnd, CrossEnd, Next));
        }
        else
        {
            Destination = FMath::Lerp(Vault.Across, Vault.Landing, FMath::SmoothStep(CrossEnd, 1.0, Next));
        }
        FHitResult Obstruction;
        SetActorLocation(Destination, true, &Obstruction, ETeleportType::None);
        if (Obstruction.bBlockingHit || Obstruction.bStartPenetrating)
        {
            FinishNeonVault(false);
            return;
        }
        Vault.Progress = Next;
    }

    if (Vault.Progress >= 1.0)
    {
        FinishNeonVault(true);
    }
}

void ARiverlightFlightSurveyor::CancelNeonTraversal()
{
    if (NeonVault)
    {
        FinishNeonVault(false);
    }
    if (NeonLedge)
    {
        FinishNeonLedge(false);
    }
}

bool ARiverlightFlightSurveyor::TryRestoreNeonWalkingOn(const UPrimitiveComponent* Surface, int32 Item)
{
    if (IsNeonSupportGone(Surface, Item))
    {
        return false;
    }
    auto* Movement = GetCharacterMovement();
    FFindFloorResult Floor;
    Movement->FindFloor(GetActorLocation(), Floor, false);
    if (!Floor.IsWalkableFloor() || Floor.HitResult.GetComponent() != Surface || Floor.HitResult.Item != Item)
    {
        return false;
    }
    Movement->SetMovementMode(MOVE_Walking);
    const FFindFloorResult& Current = Movement->CurrentFloor;
    return Movement->IsMovingOnGround() && Current.IsWalkableFloor()
        && Current.HitResult.GetComponent() == Surface && Current.HitResult.Item == Item;
}

void ARiverlightFlightSurveyor::FinishNeonVault(bool bCompleted)
{
    const FNeonVault Vault = MoveTemp(NeonVault.GetValue());
    NeonVault.Reset();
    if (auto* Anim = GetMesh()->GetAnimInstance(); Anim && Vault.Montage.IsValid())
    {
        Anim->Montage_Stop(.08f, Vault.Montage.Get());
    }

    auto* Movement = GetCharacterMovement();
    const bool bLanded = bCompleted && TryRestoreNeonWalkingOn(Vault.Floor.Get(), Vault.FloorItem);
    if (bLanded)
    {
        bUsedNeonWallRebound = false;
        bUsedNeonWallRun = bUsedNeonLedge = bUsedNeonRecoveryGrip = false;
        NeonRecoveryGripUntil = -1.0;
        const double ExitSpeed = IsNeonXRActive() ? 95.0 : 210.0;
        Movement->Velocity = (Vault.Across - Vault.Raised).GetSafeNormal2D() * ExitSpeed;
    }
    else if (Movement->MovementMode == MOVE_None)
    {
        Movement->SetMovementMode(MOVE_Falling);
    }
    if (auto* Combat = NeonCombat.Get())
    {
        Combat->ResolveNeonTraversal(bLanded);
    }
    LogFlightEvent(bLanded ? TEXT("neon_vault_landed") : TEXT("neon_vault_cancelled"), GetVelocity().Size() * .01);
}

