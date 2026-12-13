#include "RiverlightLiveCourtyard.h"

#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RiverlightDojoFighter.h"
#include "RiverlightGameMode.h"

namespace
{
const FVector WeightHome(-700, -325, 0);
constexpr double WeightRadius = 15;
constexpr double PickupRange = 105;
constexpr double ThrowRate = 1.65;
constexpr double ThrowRelease = (10.0 / 30.0) / ThrowRate;

bool InWeightCourt(const FVector& Location)
{
    return Location.X >= -900 && Location.X <= 610
        && FMath::Abs(Location.Y) <= 420 && Location.Z >= -30 && Location.Z <= 410;
}
}

void ARiverlightLiveCourtyard::CreateRelayWeight()
{
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    auto* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    auto* Tint = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    auto* Signal = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Riverlight/Art/RelayWaterfront/M_DistrictSignal.M_DistrictSignal"));
    if (!Cube || !Cylinder || !Sphere || !Tint || !Signal)
    {
        return;
    }
    const auto AddRoot = [&]()
    {
        auto* Component = NewObject<USceneComponent>(this);
        Component->RegisterComponent();
        return Component;
    };
    RelayWeightVisual = AddRoot();
    RelayWeightDock = AddRoot();
    RelayWeightDock->SetWorldLocation(WeightHome);
    const auto AddPart = [&](USceneComponent* Parent, UStaticMesh* Mesh, const FVector& Location,
        const FVector& Size, const FRotator& Rotation, UMaterialInterface* Material, FLinearColor Color)
    {
        auto* Part = NewObject<UStaticMeshComponent>(this);
        Part->SetupAttachment(Parent);
        Part->SetStaticMesh(Mesh);
        Part->SetRelativeTransform(FTransform(Rotation, Location, Size / 100.0));
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
        Part->SetCastShadow(false);
        if (Material == Tint)
        {
            auto* Instance = UMaterialInstanceDynamic::Create(Tint, Part);
            Instance->SetVectorParameterValue(TEXT("Color"), Color);
            Material = Instance;
        }
        Part->SetMaterial(0, Material);
        Part->RegisterComponent();
    };
    const FLinearColor Graphite(.035f, .055f, .075f);
    const FLinearColor Brass(.62f, .36f, .12f);
    AddPart(RelayWeightDock, Cylinder, {0, 0, 1.5}, {42, 42, 3}, {}, Tint, Graphite);
    for (const double Side : {-1., 1.})
    {
        AddPart(RelayWeightDock, Cube, {Side * 15, 0, 3.2}, {3, 20, .6}, {}, Signal, FLinearColor::White);
        AddPart(RelayWeightVisual, Cylinder, {Side * 9, 0, 0}, {18, 18, 5}, {90, 0, 0}, Tint, Brass);
        AddPart(RelayWeightVisual, Sphere, {Side * 11, 0, 0}, {6, 14, 14}, {}, Signal, FLinearColor::White);
    }
    AddPart(RelayWeightVisual, Cylinder, {}, {10, 10, 20}, {90, 0, 0}, Tint, Graphite);
    ResetRelayWeight();
}

void ARiverlightLiveCourtyard::ResetRelayWeight()
{
    if (auto* Holder = RelayWeightHolder.Get())
    {
        Holder->bRelayWeightHeld = false;
        if (Holder->Phase == ARiverlightDojoFighter::EPhase::RelayWeightThrow)
        {
            Holder->StopPose(.1f);
            Holder->Phase = ARiverlightDojoFighter::EPhase::Ready;
            Holder->PhaseSeconds = 0;
        }
    }
    RelayWeightHolder.Reset();
    RelayWeightReceiver.Reset();
    RelayWeightPoseEndsAt = 0;
    RelayWeightReturnsAt = 0;
    RelayWeightVelocity = FVector::ZeroVector;
    RelayWeightState = ERelayWeight::Resting;
    if (RelayWeightVisual)
    {
        RelayWeightVisual->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
        RelayWeightVisual->SetWorldLocationAndRotation(WeightHome + FVector(0, 0, WeightRadius),
            FRotator::ZeroRotator);
    }
}

bool ARiverlightLiveCourtyard::CanUseRelayWeight(const ARiverlightDojoFighter& Fighter) const
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    return Mode && !Mode->GetSlashCourse() && Fighter.CanShowRelayBladeControls() && !Fighter.IsKineticStyleComparisonEnabled()
        && Fighter.GetHealth() > 0 && InWeightCourt(Fighter.GetActorLocation());
}

bool ARiverlightLiveCourtyard::SweepRelayWeight(const FVector& Start, const FVector& End, FHitResult& Hit) const
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RelayWeightSweep), false, this);
    if (const auto* Student = Player.Get())
    {
        Query.AddIgnoredActor(Student);
    }
    FCollisionObjectQueryParams Objects;
    for (const auto Channel : {ECC_WorldStatic, ECC_WorldDynamic, ECC_Pawn, ECC_PhysicsBody, ECC_Vehicle})
    {
        Objects.AddObjectTypesToQuery(Channel);
    }
    return GetWorld()->SweepSingleByObjectType(Hit, Start, End, FQuat::Identity, Objects,
        FCollisionShape::MakeSphere(WeightRadius), Query);
}

bool ARiverlightLiveCourtyard::FacesRelayWeight(const ARiverlightDojoFighter& Fighter, const FVector& Aim) const
{
    const FVector Position = RelayWeightVisual->GetComponentLocation();
    const FVector Offset = Position - Fighter.GetActorLocation();
    if (Offset.SizeSquared2D() > FMath::Square(PickupRange) || FMath::Abs(Offset.Z) > 100
        || FVector::DotProduct(Offset.GetSafeNormal2D(), Aim.GetSafeNormal2D()) < .60)
    {
        return false;
    }
    FHitResult Occlusion;
    return !SweepRelayWeight(Fighter.GetActorLocation(), Position + FVector(0, 0, 4), Occlusion);
}

FString ARiverlightLiveCourtyard::GetRelayWeightCue(const ARiverlightDojoFighter& Fighter) const
{
    if (!RelayWeightVisual || !CanUseRelayWeight(Fighter))
    {
        return {};
    }
    if (Fighter.HasRelayWeight())
    {
        return RelayWeightState == ERelayWeight::Windup
            ? TEXT("Relay weight  |  Releasing") : TEXT("Relay weight  |  Aim camera   E / D-pad Right  Throw");
    }
    if (RelayWeightState == ERelayWeight::Resting
        && FVector::DistSquared2D(Fighter.GetActorLocation(), RelayWeightVisual->GetComponentLocation()) <= FMath::Square(135.))
    {
        return TEXT("Face relay weight   E / D-pad Right  Pick up");
    }
    return {};
}

bool ARiverlightLiveCourtyard::TryRelayWeightAction(ARiverlightDojoFighter& Fighter, const FVector& Aim, FString& Feedback)
{
    if (!RelayWeightVisual || !CanUseRelayWeight(Fighter))
    {
        return false;
    }
    const bool bCarrying = Fighter.HasRelayWeight();
    if (!bCarrying && (RelayWeightState != ERelayWeight::Resting || !FacesRelayWeight(Fighter, Aim)))
    {
        return false;
    }
    if (!Fighter.AllowsMovement() || !Fighter.IsKineticGuardResponseGrounded() || Fighter.HasRelayRoundMotion()
        || Fighter.HasRelayBlade() || Fighter.HasRelayRoundQueuedTarget()
        || BufferedStrike.IsSet() || BufferedBranchRequest.IsSet())
    {
        Feedback = Fighter.HasRelayBlade() ? TEXT("Lower the blade to pick up the relay weight.")
            : TEXT("Finish the current action with both feet on the floor.");
        return true;
    }
    if (!bCarrying)
    {
        if (Fighter.GetMesh()->GetBoneIndex(TEXT("hand_r")) == INDEX_NONE)
        {
            return false;
        }
        RelayWeightHolder = &Fighter;
        Fighter.bRelayWeightHeld = true;
        RelayWeightState = ERelayWeight::Carried;
        RelayWeightVisual->AttachToComponent(Fighter.GetMesh(),
            FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("hand_r"));
        RelayWeightVisual->SetRelativeLocationAndRotation(FVector(4, 3, 0), FRotator(0, 90, 0));
        Feedback = TEXT("Relay weight picked up.");
        return true;
    }
    if (!Fighter.RelaySideThrowPose || !Fighter.GetMesh()->GetAnimInstance())
    {
        Feedback = TEXT("Throw pose unavailable.");
        return true;
    }

    const FRotator AimRotation = Aim.Rotation();
    RelayWeightAim = FRotator(FMath::ClampAngle(AimRotation.Pitch, -22., 28.), AimRotation.Yaw, 0).Vector();
    Fighter.SetActorRotation(FRotator(0, AimRotation.Yaw, 0));
    Fighter.ConsumeMovementInputVector();
    Fighter.GetCharacterMovement()->StopMovementImmediately();
    Fighter.Phase = ARiverlightDojoFighter::EPhase::RelayWeightThrow;
    Fighter.PhaseSeconds = 0;
    Fighter.SetFootworkLean(0, 0);
    Fighter.PlayPose(Fighter.RelaySideThrowPose, ThrowRate, .045f, .10f);
    RelayWeightState = ERelayWeight::Windup;
    const double Now = GetWorld()->GetTimeSeconds();
    RelayWeightReleaseAt = Now + ThrowRelease;
    RelayWeightPoseEndsAt = Now + Fighter.RelaySideThrowPose->GetPlayLength() / ThrowRate;
    Feedback = TEXT("Relay weight throw.");
    return true;
}

bool ARiverlightLiveCourtyard::CanHitWithRelayWeight(const ARiverlightDojoFighter& Fighter) const
{
    if (Fighter.GetHealth() <= 0 || Fighter.IsPlayerControlled())
    {
        return false;
    }
    if (!bRelayWeightGroupRelease)
    {
        return IsLiveChallengeRival(Fighter);
    }
    if (bRelayGroupRound && RelayGroupResult.IsEmpty())
    {
        for (const auto& Rival : RelayRivals)
        {
            if (Rival.Get() == &Fighter)
            {
                return true;
            }
        }
    }
    return false;
}

void ARiverlightLiveCourtyard::TickRelayWeight(float DeltaSeconds)
{
    auto* Student = Player.Get();
    const bool bEligible = Student && CanUseRelayWeight(*Student);
    if (!RelayWeightVisual)
    {
        if (bEligible)
        {
            CreateRelayWeight();
        }
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    RelayWeightVisual->SetVisibility(bEligible, true);
    RelayWeightDock->SetVisibility(bEligible, true);
    if (!bEligible)
    {
        ResetRelayWeight();
        return;
    }

    if (auto* Holder = RelayWeightHolder.Get())
    {
        using EPhase = ARiverlightDojoFighter::EPhase;
        if (Holder != Student || (Holder->HasRelayWeight() && (Holder->IsClinchBusy()
            || Holder->Phase == EPhase::Reacting
            || (RelayWeightState == ERelayWeight::Windup
                && (Holder->Phase != EPhase::RelayWeightThrow || !Holder->IsKineticGuardResponseGrounded())))))
        {
            ResetRelayWeight();
            return;
        }
        if (RelayWeightPoseEndsAt > 0 && Now >= RelayWeightPoseEndsAt)
        {
            if (Holder->Phase == EPhase::RelayWeightThrow)
            {
                Holder->Phase = EPhase::Ready;
                Holder->PhaseSeconds = 0;
            }
            RelayWeightHolder.Reset();
            RelayWeightPoseEndsAt = 0;
        }
    }

    if (RelayWeightState == ERelayWeight::Windup && Now >= RelayWeightReleaseAt)
    {
        // Validate the path from the body to the rendered hand before the ballistic sweep.
        // A wall intersecting the release pose becomes the first impact.
        const FVector Hand = RelayWeightVisual->GetComponentLocation();
        const FVector Start(Student->GetActorLocation().X, Student->GetActorLocation().Y,
            FMath::Max(Hand.Z, Student->GetActorLocation().Z));
        RelayWeightVisual->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
        RelayWeightVisual->SetWorldLocation(Start);
        Student->bRelayWeightHeld = false;
        RelayWeightState = ERelayWeight::Flying;
        bRelayWeightGroupRelease = bRelayGroupRound;
        if (const auto* Target = PlayerTarget.Get(); Target && CanHitWithRelayWeight(*Target))
        {
            RelayWeightReceiver = PlayerTarget;
        }
        // Keep outward throws over the court floor. Shorten release speed along
        // the same aim ray when its full-speed flight would leave the recovery area.
        const FVector FullSpeed = RelayWeightAim * 860;
        const double Gravity = FMath::Max(1., -static_cast<double>(GetWorld()->GetGravityZ()));
        const double UpSpeed = FMath::Max(0., FullSpeed.Z);
        const double FallHeight = FMath::Max(0., Hand.Z - WeightRadius);
        const double FlightTime = (UpSpeed + FMath::Sqrt(FMath::Square(UpSpeed) + 2 * Gravity * FallHeight)) / Gravity;
        const auto SpeedLimit = [FlightTime](double Origin, double Speed, double Min, double Max)
        {
            const double Travel = Speed * FlightTime;
            return FMath::Abs(Travel) <= 1. ? 1. : (Travel < 0 ? Min - Origin : Max - Origin) / Travel;
        };
        const double Scale = FMath::Clamp(FMath::Min(SpeedLimit(Hand.X, FullSpeed.X, -980., 735.),
            SpeedLimit(Hand.Y, FullSpeed.Y, -535., 535.)), 0., 1.);
        RelayWeightVelocity = FullSpeed * Scale;
        RelayWeightReturnsAt = Now + 3.0;
        FHitResult ReleaseHit;
        if (SweepRelayWeight(Start, Hand, ReleaseHit))
        {
            ResolveRelayWeightContact(ReleaseHit, (Hand - Start).GetSafeNormal(), Now);
        }
        else
        {
            RelayWeightVisual->SetWorldLocation(Hand);
        }
        return;
    }

    if (RelayWeightReturnsAt > 0 && Now >= RelayWeightReturnsAt)
    {
        ResetRelayWeight();
        return;
    }
    if (RelayWeightState != ERelayWeight::Flying && RelayWeightState != ERelayWeight::Settling)
    {
        return;
    }

    const FVector Gravity(0, 0, GetWorld()->GetGravityZ());
    for (double Remaining = FMath::Min<double>(DeltaSeconds, .10); Remaining > UE_SMALL_NUMBER;)
    {
        const double Step = FMath::Min(Remaining, 1.0 / 120.0);
        Remaining -= Step;
        const FVector Start = RelayWeightVisual->GetComponentLocation();
        const FVector End = Start + RelayWeightVelocity * Step + Gravity * (.5 * Step * Step);
        RelayWeightVelocity += Gravity * Step;
        FHitResult Hit;
        if (!SweepRelayWeight(Start, End, Hit))
        {
            RelayWeightVisual->SetWorldLocation(End);
            RelayWeightVisual->AddWorldRotation(FRotator(480 * Step, 220 * Step, 0));
            continue;
        }

        ResolveRelayWeightContact(Hit, RelayWeightVelocity.GetSafeNormal(), Now);
        if (RelayWeightState == ERelayWeight::Resting)
        {
            return;
        }
    }
}

void ARiverlightLiveCourtyard::ResolveRelayWeightContact(const FHitResult& Hit, const FVector& Direction, double Now)
{
    if (!Hit.bStartPenetrating)
    {
        RelayWeightVisual->SetWorldLocation(Hit.Location + Hit.Normal * .2);
    }
    auto* Receiver = RelayWeightReceiver.Get();
    if (RelayWeightState == ERelayWeight::Flying && Receiver && Hit.GetActor() == Receiver
        && !Hit.bStartPenetrating && InWeightCourt(Hit.ImpactPoint) && CanHitWithRelayWeight(*Receiver))
    {
        Receiver->ReceiveRelayWeightImpact(Direction);
    }
    RelayWeightReceiver.Reset();
    RelayWeightState = ERelayWeight::Settling;
    if (Hit.ImpactNormal.Z >= .65 && !Cast<APawn>(Hit.GetActor()) && !Hit.bStartPenetrating)
    {
        RelayWeightState = ERelayWeight::Resting;
        RelayWeightVelocity = FVector::ZeroVector;
        RelayWeightReturnsAt = Now + 1.4;
        return;
    }

    // Lose the throw's forward momentum on the first obstruction. Small recoil
    // clears the contact surface while gravity still has to bring the weight down.
    const double IntoSurface = FVector::DotProduct(RelayWeightVelocity, Hit.Normal);
    RelayWeightVelocity = Hit.Normal * FMath::Clamp(-IntoSurface * .18, 0., 140.)
        + FVector(0, 0, FMath::Min(RelayWeightVelocity.Z, 0.));
    if (Cast<APawn>(Hit.GetActor()) && Hit.Normal.Z > .65)
    {
        RelayWeightVelocity += RelayWeightAim.GetSafeNormal2D() * 120;
    }
}

void ARiverlightDojoFighter::ReceiveRelayWeightImpact(const FVector& TravelDirection)
{
    // The court already resolved physical contact and round ownership. This path only
    // changes the receiver and never publishes a melee confirmation on the thrower.
    const FVector Bearing = TravelDirection.GetSafeNormal2D();
    const double Facing = FVector::DotProduct(-Bearing, GetActorForwardVector());
    const bool bBlocked = IsGuarding() && Facing > .52;
    CancelClinch(TEXT("relay_weight"));
    ClearKineticGuardResponse(TEXT("incoming_contact"));
    ClearRelayBladeLink();
    GroundSparStrikeTarget.Reset();
    RelayLandingBuffer.Reset();
    bRelayNaturalJump = false;
    if (Phase == EPhase::CounterSlip)
    {
        FinishCounterSlip(TEXT("relay_weight"));
    }
    SetLocomotionFootIK(!bRisingReaction);
    Health = FMath::Max(0, Health - (bBlocked ? 0 : 8));
    Phase = EPhase::Reacting;
    PhaseSeconds = 0;
    ReactionDuration = bBlocked ? .19f : .32f;
    ResponseKind = bBlocked ? EResponseKind::Guard : EResponseKind::Light;
    ResponseDirection = Bearing;
    ResponseStart = GetActorLocation();
    ResponseTravel = bBlocked ? 4 : 13;
    ResponseSpeed = ResponsePeakSpeed = 0;
    NextResponseSample = .03f;
    bCounterReactionLean = false;
    if (GetCharacterMovement()->IsMovingOnGround())
    {
        GetCharacterMovement()->StopMovementImmediately();
    }
    if (auto* Pose = Facing < -.3 ? BackResponse.Get() : LightResponse.Get())
    {
        PlayPose(Pose, FMath::Clamp(Pose->GetPlayLength() / (ReactionDuration + .13f), 1.f, 3.25f), .045f, .10f);
    }
}
