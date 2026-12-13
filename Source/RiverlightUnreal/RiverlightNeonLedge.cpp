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
    constexpr double RiseFraction = 18.0 / 28.0;
    constexpr double HangingTimeout = 2.8;
}

bool ARiverlightFlightSurveyor::IsNeonMantling() const
{
    return NeonLedge && NeonLedge->Phase == FNeonLedge::EPhase::Mantling;
}

bool ARiverlightFlightSurveyor::TryCatchNeonLedge(const FVector& Intent)
{
    auto* Combat = NeonCombat.Get();
    const auto* Director = NeonBattleDirector.Get();
    auto* Movement = GetCharacterMovement();
    auto* Anim = GetMesh()->GetAnimInstance();
    const bool bRecoveringGrip = GetWorld()->GetTimeSeconds() <= NeonRecoveryGripUntil;
    if (bUsedNeonLedge || bBrakeHeld || !Combat || !Director || !Anim || !NeonLedgeHangPose
        || !NeonMantlePose || !Movement->IsFalling() || Movement->Velocity.Z < (bRecoveringGrip ? -690.0 : -260.0)
        || Intent.SizeSquared2D() < FMath::Square(.42) || !Combat->CanBeginNeonTraversal()
        || NeonLedgeHangPose->HasRootMotion() || NeonMantlePose->HasRootMotion()
        || Movement->HasAnimRootMotion() || Movement->CurrentRootMotion.HasActiveRootMotionSources())
    {
        return false;
    }

    const auto* Body = GetCapsuleComponent();
    const double Radius = Body->GetScaledCapsuleRadius();
    const double HalfHeight = Body->GetScaledCapsuleHalfHeight();
    const FVector Origin = GetActorLocation();
    const FVector Bearing = Intent.GetSafeNormal2D();
    const ECollisionChannel Channel = Body->GetCollisionObjectType();
    FCollisionQueryParams Params(SCENE_QUERY_STAT(NeonLedge), false, this);
    FCollisionResponseParams Responses;
    Body->InitSweepCollisionParams(Params, Responses);
    const auto Trace = [&](const FVector& From, const FVector& To, FHitResult& Hit)
    {
        return GetWorld()->LineTraceSingleByChannel(Hit, From, To, Channel, Params, Responses)
            && !Hit.bStartPenetrating;
    };

    FHitResult Face;
    if (!Trace(Origin, Origin + Bearing * (Radius + 31.0), Face) || FMath::Abs(Face.ImpactNormal.Z) > .10)
    {
        return false;
    }
    const auto* City = Cast<ARiverlightNeonBattleCity>(Face.GetActor());
    const FVector Outward = Face.ImpactNormal.GetSafeNormal2D();
    const bool bDestructible = City && City->IsDestructibleLedge(Face);
    if (!City || (!bDestructible && !City->IsClimbTerrace(Face))
        || !City->IsTraversalSurfaceIntact(Face.GetComponent(), Face.Item)
        || FVector::DotProduct(Bearing, -Outward) < .78)
    {
        return false;
    }

    const auto IsSupport = [&](const FHitResult& Hit)
    {
        if (bDestructible)
        {
            return Hit.GetComponent() == Face.GetComponent() && Hit.Item == Face.Item;
        }
        return City->IsClimbTerrace(Hit);
    };
    const FVector Across = FVector::CrossProduct(FVector::UpVector, Outward);
    const FVector Inset = Face.ImpactPoint - Outward * (Radius + 26.0);
    FHitResult Top;
    const double MinimumRise = bDestructible ? 8.0 : 33.0;
    const double MaximumRise = bDestructible ? 90.0 : 75.0;
    if (!Trace(Inset + FVector(0, 0, MaximumRise), Inset + FVector(0, 0, MinimumRise), Top)
        || !IsSupport(Top) || !Movement->IsWalkable(Top))
    {
        return false;
    }
    for (const double Direction : {-1.0, 1.0})
    {
        const FVector Edge = Top.ImpactPoint + Across * (Radius + 6.0) * Direction;
        FHitResult EdgeHit;
        if (!Trace(Edge + FVector(0, 0, 9), Edge - FVector(0, 0, 9), EdgeHit)
            || !IsSupport(EdgeHit) || !Movement->IsWalkable(EdgeHit))
        {
            return false;
        }
    }

    const FVector Outside = Face.ImpactPoint + Outward * (Radius + 9.0);
    FNeonLedge Ledge;
    Ledge.Start = Origin;
    Ledge.Hang = FVector(Outside.X, Outside.Y, Top.ImpactPoint.Z - 52.0);
    Ledge.Rise = FVector(Outside.X, Outside.Y, Top.ImpactPoint.Z + HalfHeight + 2.5);
    Ledge.Stand = FVector(Inset.X, Inset.Y, Ledge.Rise.Z);
    Ledge.Terrace = Top.GetComponent();
    Ledge.TerraceItem = Top.Item;
    Ledge.Face = Face.GetComponent();
    Ledge.FaceItem = Face.Item;
    Ledge.EntryHealth = Director->GetPilotHealth();
    const auto Clear = [&](const FVector& From, const FVector& To)
    {
        return !GetWorld()->SweepTestByChannel(From, To, Body->GetComponentQuat(),
            Channel, Body->GetCollisionShape(), Params, Responses);
    };
    if (!Clear(Ledge.Start, Ledge.Hang) || !Clear(Ledge.Hang, Ledge.Rise) || !Clear(Ledge.Rise, Ledge.Stand))
    {
        return false;
    }

    Ledge.Montage = Anim->PlaySlotAnimationAsDynamicMontage(NeonLedgeHangPose.Get(), TEXT("DefaultSlot"), .075f, .10f, 1.f, 8);
    if (!Ledge.Montage.IsValid())
    {
        return false;
    }

    StopJumping();
    ConsumeMovementInputVector();
    Movement->StopMovementImmediately();
    Movement->SetMovementMode(MOVE_None);
    if (!IsNeonXRActive())
    {
        SetActorRotation(FRotator(0, (-Outward).Rotation().Yaw, 0));
    }
    NeonLedge.Emplace(MoveTemp(Ledge));
    bUsedNeonLedge = true;
    NeonRecoveryGripUntil = -1.0;
    LogFlightEvent(TEXT("neon_ledge_caught"), 0.0, bDestructible ? TEXT("support=destructible") : TEXT("support=fixed"));
    return true;
}

bool ARiverlightFlightSurveyor::ReleaseBrokenNeonLedge()
{
    if (!NeonLedge || (!IsNeonSupportGone(NeonLedge->Terrace.Get(), NeonLedge->TerraceItem)
        && !IsNeonSupportGone(NeonLedge->Face.Get(), NeonLedge->FaceItem)))
    {
        return false;
    }

    const FVector Outward = (NeonLedge->Hang - NeonLedge->Stand).GetSafeNormal2D();
    FinishNeonLedge(false);
    BeginNeonSupportRecovery(Outward);
    return true;
}

void ARiverlightFlightSurveyor::StartNeonMantle()
{
    if (!NeonLedge || ReleaseBrokenNeonLedge())
    {
        return;
    }
    FNeonLedge& Ledge = NeonLedge.GetValue();
    if (Ledge.Phase == FNeonLedge::EPhase::Catching)
    {
        Ledge.bMantleRequested = true;
        return;
    }
    if (Ledge.Phase != FNeonLedge::EPhase::Hanging)
    {
        return;
    }

    auto* Anim = GetMesh()->GetAnimInstance();
    if (!Anim)
    {
        FinishNeonLedge(false);
        return;
    }
    if (Ledge.Montage.IsValid())
    {
        Anim->Montage_Stop(.09f, Ledge.Montage.Get());
    }
    const float Rate = IsNeonXRActive() ? .82f : 1.f;
    Ledge.Montage = Anim->PlaySlotAnimationAsDynamicMontage(NeonMantlePose.Get(), TEXT("DefaultSlot"), .06f, .09f, Rate);
    if (!Ledge.Montage.IsValid())
    {
        FinishNeonLedge(false);
        return;
    }
    Ledge.Phase = FNeonLedge::EPhase::Mantling;
    Ledge.Elapsed = 0.;
    LogFlightEvent(TEXT("neon_mantle_begin"), 0.0);
}

void ARiverlightFlightSurveyor::TickNeonLedge(float DeltaSeconds)
{
    if (ReleaseBrokenNeonLedge())
    {
        return;
    }
    FNeonLedge& Ledge = NeonLedge.GetValue();
    const auto* Director = NeonBattleDirector.Get();
    if (!Director || Director->GetPilotHealth() < Ledge.EntryHealth || !Ledge.Terrace.IsValid()
        || GetCharacterMovement()->MovementMode != MOVE_None)
    {
        FinishNeonLedge(false);
        return;
    }

    const double Step = FMath::Min(static_cast<double>(DeltaSeconds), .25);
    if (Ledge.Phase == FNeonLedge::EPhase::Hanging)
    {
        Ledge.Elapsed += Step;
        if (Ledge.Elapsed >= HangingTimeout)
        {
            FinishNeonLedge(false);
        }
        return;
    }

    const auto Move = [this](const FVector& Position)
    {
        FHitResult Hit;
        SetActorLocation(Position, true, &Hit, ETeleportType::None);
        return !Hit.bBlockingHit && !Hit.bStartPenetrating;
    };
    if (Ledge.Phase == FNeonLedge::EPhase::Catching)
    {
        const double CatchDuration = IsNeonXRActive() ? .23 : .16;
        Ledge.Elapsed += Step;
        const FVector Position = FMath::Lerp(Ledge.Start, Ledge.Hang, FMath::SmoothStep(0.0, CatchDuration, Ledge.Elapsed));
        if (!Move(Position))
        {
            FinishNeonLedge(false);
        }
        else if (Ledge.Elapsed >= CatchDuration)
        {
            Ledge.Phase = FNeonLedge::EPhase::Hanging;
            Ledge.Elapsed = 0.;
            if (Ledge.bMantleRequested)
            {
                StartNeonMantle();
            }
        }
        return;
    }

    const double Rate = IsNeonXRActive() ? .82 : 1.0;
    const double End = FMath::Min(1.0, Ledge.Elapsed + Step * Rate / NeonMantlePose->GetPlayLength());
    while (Ledge.Elapsed < End)
    {
        // Keep the capsule outside the face until it has cleared the lip.
        const double Next = FMath::Min(End, Ledge.Elapsed < RiseFraction ? RiseFraction : 1.0);
        const FVector Position = Next <= RiseFraction
            ? FMath::Lerp(Ledge.Hang, Ledge.Rise, FMath::SmoothStep(0.0, RiseFraction, Next))
            : FMath::Lerp(Ledge.Rise, Ledge.Stand, FMath::SmoothStep(RiseFraction, 1.0, Next));
        if (!Move(Position))
        {
            FinishNeonLedge(false);
            return;
        }
        Ledge.Elapsed = Next;
    }
    if (Ledge.Elapsed >= 1.0)
    {
        FinishNeonLedge(true);
    }
}

void ARiverlightFlightSurveyor::FinishNeonLedge(bool bCompleted)
{
    const FNeonLedge Ledge = MoveTemp(NeonLedge.GetValue());
    NeonLedge.Reset();
    if (auto* Anim = GetMesh()->GetAnimInstance(); Anim && Ledge.Montage.IsValid())
    {
        Anim->Montage_Stop(.09f, Ledge.Montage.Get());
    }

    auto* Movement = GetCharacterMovement();
    const bool bLanded = bCompleted && TryRestoreNeonWalkingOn(Ledge.Terrace.Get(), Ledge.TerraceItem);
    if (bLanded)
    {
        bUsedNeonLedge = bUsedNeonWallRun = bUsedNeonWallRebound = bUsedNeonRecoveryGrip = false;
        NeonRecoveryGripUntil = -1.0;
    }
    else if (Movement->MovementMode == MOVE_None)
    {
        Movement->SetMovementMode(MOVE_Falling);
    }
    if (auto* Combat = NeonCombat.Get())
    {
        Combat->ResolveNeonTraversal(bLanded);
    }
    LogFlightEvent(bLanded ? TEXT("neon_mantle_landed") : TEXT("neon_ledge_released"), 0.0);
}


bool ARiverlightFlightSurveyor::IsNeonSupportGone(const UPrimitiveComponent* Surface, int32 Item)
{
    if (!IsValid(Surface) || !Surface->IsQueryCollisionEnabled())
    {
        return true;
    }
    if (const auto* City = Cast<ARiverlightNeonBattleCity>(Surface->GetOwner()))
    {
        return !City->IsTraversalSurfaceIntact(Surface, Item);
    }
    return false;
}

void ARiverlightFlightSurveyor::BeginNeonSupportRecovery(const FVector& Outward)
{
    if (auto* Movement = GetCharacterMovement(); Movement->IsFalling())
    {
        Movement->Velocity += Outward.GetSafeNormal2D() * (IsNeonXRActive() ? 90.0 : 155.0);
    }
    if (!bUsedNeonRecoveryGrip)
    {
        bUsedNeonRecoveryGrip = true;
        bUsedNeonLedge = false;
        const double Now = GetWorld()->GetTimeSeconds();
        NeonRecoveryGripUntil = Now + .56;
        NextNeonLedgeProbe = Now + .09;
    }
    if (auto* Player = Cast<ARiverlightPlayerController>(GetController()))
    {
        Player->SetTimedFeedback(TEXT("Support gave way. Move toward an intact ledge."));
    }
    LogFlightEvent(TEXT("neon_support_lost"), GetVelocity().Size() * .01);
}

void ARiverlightFlightSurveyor::RefreshNeonGroundSupport()
{
    auto* Movement = GetCharacterMovement();
    if (!Movement->IsMovingOnGround() || !Movement->CurrentFloor.IsWalkableFloor())
    {
        return;
    }
    const FHitResult& Standing = Movement->CurrentFloor.HitResult;
    if (!Standing.GetActor() || !Standing.GetActor()->IsA<ARiverlightNeonBattleCity>()
        || !IsNeonSupportGone(Standing.GetComponent(), Standing.Item))
    {
        return;
    }
    FFindFloorResult Fresh;
    Movement->FindFloor(GetActorLocation(), Fresh, false);
    if (Fresh.IsWalkableFloor() && !IsNeonSupportGone(Fresh.HitResult.GetComponent(), Fresh.HitResult.Item))
    {
        Movement->CurrentFloor = Fresh;
        Movement->SetBaseFromFloor(Fresh);
        return;
    }
    Movement->SetMovementMode(MOVE_Falling);
    BeginNeonSupportRecovery(FVector::ZeroVector);
}
