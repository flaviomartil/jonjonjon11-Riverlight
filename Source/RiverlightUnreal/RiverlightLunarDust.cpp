#include "RiverlightLunarDust.h"

#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInterface.h"
#include "RiverlightDojoFighter.h"
#include "RiverlightDojoFlight.h"
#include "RiverlightLunarScene.h"

namespace
{
const FName SurfaceTag(TEXT("RiverlightLunarSurface"));
const FName RegolithTag(TEXT("RiverlightLunarDustTerrain"));
constexpr double LunarAcceleration = 162.0;
constexpr double MaxSurfaceDistanceCm = 1750.0;

FTransform HiddenGrain()
{
    return FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector);
}
}

URiverlightLunarDust::URiverlightLunarDust()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    PrimaryComponentTick.TickGroup = TG_PostPhysics;
    PrimaryComponentTick.TickInterval = 1.f / 30.f;
}

void URiverlightLunarDust::SetPilot(ACharacter* Character)
{
    if (Pilot.Get() == Character)
    {
        return;
    }
    if (ACharacter* Previous = Pilot.Get())
    {
        Previous->LandedDelegate.RemoveDynamic(this, &URiverlightLunarDust::OnLanded);
        Previous->OnCharacterMovementUpdated.RemoveDynamic(this, &URiverlightLunarDust::OnMovement);
    }
    Pilot.Reset();
    Clear();
    if (Character && IsValid(Character) && GetWorld()->GetNetMode() == NM_Standalone)
    {
        Pilot = Character;
        PreviousLocation = Character->GetActorLocation();
        ReadyAt = GetWorld()->GetTimeSeconds() + 0.18;
        NextImpactAt = ReadyAt;
        Character->LandedDelegate.AddUniqueDynamic(this, &URiverlightLunarDust::OnLanded);
        Character->OnCharacterMovementUpdated.AddUniqueDynamic(this, &URiverlightLunarDust::OnMovement);
    }
}

void URiverlightLunarDust::EndPlay(const EEndPlayReason::Type Reason)
{
    SetPilot(nullptr);
    Super::EndPlay(Reason);
}

bool URiverlightLunarDust::CanEmit() const
{
    const ACharacter* Character = Pilot.Get();
    if (!Character || Character->IsHidden() || !Character->IsPlayerControlled()
        || !Character->IsLocallyControlled() || GetWorld()->IsPaused()
        || GetWorld()->GetTimeSeconds() < ReadyAt)
    {
        return false;
    }
    const auto* Fighter = Cast<ARiverlightDojoFighter>(Character);
    return !Fighter || !Fighter->GetDojoFlight() || !Fighter->GetDojoFlight()->IsInFlight();
}

bool URiverlightLunarDust::IsRegolith(const FHitResult& Hit) const
{
    return Hit.IsValidBlockingHit() && Hit.GetActor() == GetOwner()
        && GetOwner()->ActorHasTag(SurfaceTag) && Hit.GetComponent()
        && Hit.GetComponent()->ComponentHasTag(RegolithTag);
}

bool URiverlightLunarDust::TraceSurface(const FVector& Start, const FVector& End, FHitResult& Hit) const
{
    const ACharacter* Character = Pilot.Get();
    if (!Character)
    {
        return false;
    }
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(LunarDustSurface), true, Character);
    return GetWorld()->LineTraceSingleByChannel(Hit, Start, End,
        Character->GetCapsuleComponent()->GetCollisionObjectType(), Query) && IsRegolith(Hit);
}

void URiverlightLunarDust::OnMovement(float DeltaTime, FVector OldLocation, FVector OldVelocity)
{
    const ACharacter* Character = Pilot.Get();
    if (!Character)
    {
        return;
    }
    const auto* Movement = Character->GetCharacterMovement();
    const FVector Travel = Character->GetActorLocation() - OldLocation;
    const double Distance = Travel.Size2D();
    const double PlausibleTravel = FMath::Max(42.0, OldVelocity.Size() * DeltaTime + 35.0);
    const bool bDiscontinuous = FVector::DistSquared(PreviousLocation, OldLocation) > FMath::Square(35.0);
    PreviousLocation = Character->GetActorLocation();
    if (bDiscontinuous || Movement->bJustTeleported || Travel.SizeSquared() > FMath::Square(PlausibleTravel))
    {
        Clear();
        ReadyAt = GetWorld()->GetTimeSeconds() + 0.18;
        return;
    }

    const FFindFloorResult& Floor = Movement->CurrentFloor;
    const bool bGrounded = CanEmit() && Movement->MovementMode == MOVE_Walking
        && Floor.IsWalkableFloor() && IsRegolith(Floor.HitResult);
    const bool bContinuing = bGroundedLastUpdate && bGrounded;
    bGroundedLastUpdate = bGrounded;
    if (!bContinuing)
    {
        WalkedCm = 0.0;
        return;
    }
    if (Distance < 0.1 || Movement->Velocity.SizeSquared2D() < FMath::Square(24.0))
    {
        return;
    }
    WalkedCm += Distance;
    if (WalkedCm < StepSpacingCm)
    {
        return;
    }
    WalkedCm = FMath::Fmod(WalkedCm, StepSpacingCm);
    const FVector Forward = Travel.GetSafeNormal2D();
    const FVector Side = FVector::CrossProduct(FVector::UpVector, Forward);
    const FVector Foot = Floor.HitResult.ImpactPoint + Side * (bLeftStep ? -13.0 : 13.0) + Forward * 6.0;
    bLeftStep = !bLeftStep;
    FHitResult Hit;
    if (TraceSurface(Foot + FVector(0, 0, 22), Foot - FVector(0, 0, 24), Hit)
        && Movement->IsWalkable(Hit))
    {
        Emit(Hit.ImpactPoint, -Forward, ESpray::Step, 0.55f);
    }
}

void URiverlightLunarDust::OnLanded(const FHitResult& Hit)
{
    if (!CanEmit() || !IsRegolith(Hit))
    {
        return;
    }
    const auto* Movement = Pilot->GetCharacterMovement();
    const FVector ImpactVelocity = Movement->Velocity;
    const double LandingFrameTravel = FMath::Max(42.0, ImpactVelocity.Size() * GetWorld()->GetDeltaSeconds() + 35.0);
    if (Movement->IsFalling() && !Movement->bJustTeleported && Movement->IsWalkable(Hit)
        && ImpactVelocity.Z < -48.0
        && FVector::DistSquared(PreviousLocation, Pilot->GetActorLocation()) <= FMath::Square(LandingFrameTravel))
    {
        const float Strength = FMath::GetMappedRangeValueClamped(
            FVector2D(48, 410), FVector2D(0.42, 1.28), -ImpactVelocity.Z);
        Emit(Hit.ImpactPoint, ImpactVelocity.GetSafeNormal2D(), ESpray::Landing, Strength);
        WalkedCm = 0.0;
    }
}

void URiverlightLunarDust::GroundImpact(ACharacter& LocalPilot, const FVector& Direction, bool bHeavy)
{
    if (Pilot.Get() != &LocalPilot || !CanEmit() || GetWorld()->GetTimeSeconds() < NextImpactAt)
    {
        return;
    }
    const auto* Move = LocalPilot.GetCharacterMovement();
    const auto& Floor = Move->CurrentFloor;
    if (Move->MovementMode == MOVE_Walking && !Move->bJustTeleported
        && Floor.IsWalkableFloor() && IsRegolith(Floor.HitResult))
    {
        NextImpactAt = GetWorld()->GetTimeSeconds() + 0.10;
        Emit(Floor.HitResult.ImpactPoint, Direction.GetSafeNormal2D(), ESpray::Strike, bHeavy ? 0.95f : 0.63f);
    }
}

void URiverlightLunarDust::Emit(const FVector& WorldPoint, const FVector& Direction, ESpray Kind, float Strength)
{
    using namespace RiverlightLunarScene;
    const FVector LocalPoint = GetOwner()->GetActorTransform().InverseTransformPosition(WorldPoint);
    // The metal plates are visual meshes over the terrain collision.
    if (LocalPoint.SizeSquared2D() <= FMath::Square(LandingPadDiameterCm * 0.5)
        || FVector::DistSquared2D(LocalPoint, SurveyPlateCenter) <= FMath::Square(SurveyPlateDiameterCm * 0.5))
    {
        return;
    }
    const double Distance = FVector::Distance(Pilot->GetPawnViewLocation(), WorldPoint);
    if (Distance > MaxSurfaceDistanceCm)
    {
        return;
    }
    if (!Batch)
    {
        auto* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
        auto* Material = LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/Riverlight/Art/Lunar/Materials/M_LunarDustSpray.M_LunarDustSpray"));
        if (!Plane || !Material)
        {
            SetPilot(nullptr);
            return;
        }
        Batch = NewObject<UInstancedStaticMeshComponent>(GetOwner(), TEXT("LunarDustBatch"));
        GetOwner()->AddInstanceComponent(Batch);
        Batch->SetupAttachment(GetOwner()->GetRootComponent());
        Batch->SetMobility(EComponentMobility::Movable);
        Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Batch->SetCanEverAffectNavigation(false);
        Batch->SetCastShadow(false);
        Batch->SetStaticMesh(Plane);
        Batch->SetMaterial(0, Material);
        Batch->NumCustomDataFloats = 1;
        Batch->RegisterComponent();
        for (int32 Index = 0; Index < Capacity; ++Index)
        {
            Batch->AddInstance(HiddenGrain());
        }
    }

    const float RangeScale = FMath::GetMappedRangeValueClamped(
        FVector2D(140, MaxSurfaceDistanceCm), FVector2D(0.85, 1.16), Distance);
    const int32 Wisps = Kind == ESpray::Step ? 3 : Kind == ESpray::Landing ? 5 : 4;
    const int32 Flecks = Kind == ESpray::Step ? 2 : 4;
    const FTransform Frame = Batch->GetComponentTransform();
    const FVector Origin = Frame.InverseTransformPosition(WorldPoint);
    for (int32 Index = 0, Added = 0; Index < Capacity && Added < Wisps + Flecks; ++Index)
    {
        FGrain& Grain = Grains[Index];
        if (Grain.Life > 0.f)
        {
            continue;
        }
        const bool bFleck = Added++ >= Wisps;
        const double Angle = FMath::FRandRange(0.0, UE_DOUBLE_TWO_PI);
        const FVector Radial(FMath::Cos(Angle), FMath::Sin(Angle), 0);
        const FVector Spread = (Radial + Direction * (Kind == ESpray::Step ? 1.65 : 0.65)).GetSafeNormal2D();
        Grain = FGrain{};
        Grain.bFleck = bFleck;
        Grain.Position = Origin + Frame.InverseTransformVectorNoScale(FVector(0, 0, 2.2));
        Grain.Velocity = Frame.InverseTransformVectorNoScale(
            Strength * (Spread * FMath::FRandRange(24.0, bFleck ? 123.0 : 83.0)
                + FVector(0, 0, FMath::FRandRange(17.0, bFleck ? 68.0 : 44.0))));
        Grain.Rotation = FRotator(FMath::FRandRange(28.f, 79.f), FMath::FRandRange(-180.f, 180.f), 0);
        Grain.Size = RangeScale * Strength * (bFleck ? FMath::FRandRange(1.2f, 3.1f) : FMath::FRandRange(13.f, 25.f));
        Grain.Life = RangeScale * FMath::FRandRange(0.35f, bFleck ? 0.80f : 0.61f);
        Grain.Alpha = bFleck ? 0.80f : FMath::Clamp(0.17f * Strength, 0.06f, 0.24f);
    }
    Batch->SetVisibility(true);
    SetComponentTickEnabled(true);
}

void URiverlightLunarDust::Clear()
{
    WalkedCm = 0.0;
    bGroundedLastUpdate = false;
    bLeftStep = false;
    for (FGrain& Grain : Grains)
    {
        Grain.Life = 0.f;
    }
    if (Batch)
    {
        Batch->SetVisibility(false);
        for (int32 Index = 0; Index < Capacity; ++Index)
        {
            Batch->UpdateInstanceTransform(Index, HiddenGrain(), false, Index == Capacity - 1);
        }
    }
    SetComponentTickEnabled(false);
}

void URiverlightLunarDust::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* Tick)
{
    Super::TickComponent(DeltaTime, TickType, Tick);
    if (!CanEmit())
    {
        Clear();
        return;
    }
    bool bAlive = false;
    const FTransform Frame = Batch->GetComponentTransform();
    const FVector Gravity = Frame.InverseTransformVectorNoScale(FVector(0, 0, -LunarAcceleration));
    for (int32 Index = 0; Index < Capacity; ++Index)
    {
        FGrain& Grain = Grains[Index];
        if (Grain.Life <= 0.f)
        {
            continue;
        }
        Grain.Age += DeltaTime;
        if (Grain.Age >= Grain.Life)
        {
            Grain.Life = 0.f;
            Batch->UpdateInstanceTransform(Index, HiddenGrain(), false, false);
            continue;
        }
        if (!Grain.bSettled)
        {
            const FVector Next = Grain.Position + Grain.Velocity * DeltaTime + Gravity * (0.5 * FMath::Square(DeltaTime));
            FHitResult Ground;
            if (TraceSurface(Frame.TransformPosition(Grain.Position), Frame.TransformPosition(Next), Ground))
            {
                Grain.Position = Frame.InverseTransformPosition(Ground.ImpactPoint + Ground.ImpactNormal * 1.2);
                Grain.Rotation = FRotationMatrix::MakeFromZ(Frame.InverseTransformVectorNoScale(Ground.ImpactNormal)).Rotator();
                Grain.bSettled = true;
                Grain.Life = FMath::Min(Grain.Life, Grain.Age + (Grain.bFleck ? 0.12f : 0.16f));
            }
            else
            {
                Grain.Position = Next;
                Grain.Velocity += Gravity * DeltaTime;
            }
        }
        const float Phase = Grain.Age / Grain.Life;
        const float Fade = (1.f - Phase) * (1.f - Phase);
        const float Size = Grain.Size * (Grain.bFleck ? 1.f : 0.60f + 0.65f * Phase) / 100.f;
        Batch->UpdateInstanceTransform(Index, FTransform(Grain.Rotation, Grain.Position,
            FVector(Size * (Grain.bFleck ? 1.1 : 1.7), Size, Size)), false, false);
        Batch->SetCustomDataValue(Index, 0, Grain.Alpha * Fade, false);
        bAlive = true;
    }
    Batch->MarkRenderStateDirty();
    if (!bAlive)
    {
        Batch->SetVisibility(false);
        SetComponentTickEnabled(false);
    }
}
