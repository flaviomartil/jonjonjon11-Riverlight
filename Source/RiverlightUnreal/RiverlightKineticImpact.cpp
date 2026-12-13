#include "RiverlightKineticImpact.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/PhysicsConstraintTemplate.h"
#include "PhysicsEngine/SkeletalBodySetup.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightKineticImpact, Log, All);

namespace
{
const FName UpperArm(TEXT("upperarm_r"));
const FName LowerArm(TEXT("lowerarm_r"));
const FName Hand(TEXT("hand_r"));
const FName ArmBodies[] = {UpperArm, LowerArm, Hand};
constexpr float ReactionDuration = 0.16f;
constexpr float PeakBlend = 0.34f;
constexpr float SamplePeriod = 0.026f;

bool HasFittedMannyArm(const USkeletalMeshComponent& Mesh, const UPhysicsAsset& Asset)
{
    if (Asset.GetPathName() != TEXT("/Game/Characters/Mannequins/Rigs/PA_Mannequin.PA_Mannequin")
        || !Mesh.BoneIsChildOf(LowerArm, UpperArm) || !Mesh.BoneIsChildOf(Hand, LowerArm))
    {
        return false;
    }

    for (const FName Bone : ArmBodies)
    {
        const int32 BodyIndex = Asset.FindBodyIndex(Bone);
        if (!Asset.SkeletalBodySetups.IsValidIndex(BodyIndex) || !Asset.SkeletalBodySetups[BodyIndex]
            || Asset.SkeletalBodySetups[BodyIndex]->AggGeom.GetElementCount() == 0)
        {
            return false;
        }
    }

    // The rest of the body stays animated. Require an upper-arm constraint to an animated ancestor.
    return Asset.ConstraintSetup.ContainsByPredicate([&Asset, &Mesh](const UPhysicsConstraintTemplate* Constraint)
    {
        if (!Constraint)
        {
            return false;
        }
        const FConstraintInstance& Joint = Constraint->DefaultInstance;
        const FName Other = Joint.GetChildBoneName() == UpperArm ? Joint.GetParentBoneName()
            : Joint.GetParentBoneName() == UpperArm ? Joint.GetChildBoneName() : NAME_None;
        return Asset.FindBodyIndex(Other) != INDEX_NONE && Mesh.BoneIsChildOf(UpperArm, Other);
    });
}
}

URiverlightKineticImpact::URiverlightKineticImpact(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    PrimaryComponentTick.bStartWithTickEnabled = false;
    PrimaryComponentTick.bTickEvenWhenPaused = false;
}

void URiverlightKineticImpact::PlayFinisherReaction(USkeletalMeshComponent& Mesh, const FVector& Away)
{
    const AActor* Owner = GetOwner();
    if (!Owner || !Owner->HasAuthority() || GetWorld()->GetNetMode() != NM_Standalone)
    {
        return;
    }
    ClearReaction(TEXT("replaced"));
    const UPhysicsAsset* Asset = Mesh.GetPhysicsAsset();
    const FName Profile = Mesh.GetCollisionProfileName();
    if (!Mesh.IsVisible() || Mesh.GetBodyInstance() || Mesh.GetCollisionEnabled() != ECollisionEnabled::NoCollision
        || (Profile != UCollisionProfile::CustomCollisionProfileName && Profile != TEXT("NoCollision"))
        || !Asset || !HasFittedMannyArm(Mesh, *Asset) || Away.IsNearlyZero())
    {
        LogSkipped(TEXT("mesh_or_arm_fit"));
        return;
    }

    ActiveMesh = &Mesh;
    PreviousResponses = Mesh.GetCollisionResponseToChannels();
    PreviousProfile = Profile;
    bPreviousOverlap = Mesh.GetGenerateOverlapEvents();
    StartedAt = GetWorld()->GetTimeSeconds();
    NextSampleAt = StartedAt + SamplePeriod;
    PeakDisplacementCm = 0.0;

    // Every shape inherits the component's Ignore responses. PhysicsOnly also excludes query hits.
    Mesh.SetGenerateOverlapEvents(false);
    Mesh.SetCollisionResponseToAllChannels(ECR_Ignore);
    Mesh.SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);

    const FBodyInstance* Root = Mesh.GetBodyInstance();
    for (const USkeletalBodySetup* Setup : Asset->SkeletalBodySetups)
    {
        if (Setup && Mesh.IsSimulatingPhysics(Setup->BoneName))
        {
            LogSkipped(TEXT("unexpected_simulated_body"));
            ClearReaction(TEXT("fallback"));
            return;
        }
    }
    for (const FName Bone : ArmBodies)
    {
        const FBodyInstance* Body = Mesh.GetBodyInstance(Bone, false);
        if (!Body || Body == Root || !Body->IsValidBodyInstance() || !FMath::IsFinite(Body->GetBodyMass()) || Body->GetBodyMass() <= 0.0f)
        {
            LogSkipped(TEXT("invalid_arm_body"));
            ClearReaction(TEXT("fallback"));
            return;
        }
    }

    FPhysicalAnimationData Drive;
    Drive.OrientationStrength = 1200.0f;
    Drive.AngularVelocityStrength = 85.0f;
    Drive.MaxAngularForce = 12000.0f;
    SetSkeletalMeshComponent(&Mesh);
    for (const FName Bone : ArmBodies)
    {
        ApplyPhysicalAnimationSettings(Bone, Drive);
        Mesh.SetBodySimulatePhysics(Bone, true);
        if (!Mesh.IsSimulatingPhysics(Bone) || Mesh.IsSimulatingPhysics())
        {
            LogSkipped(TEXT("arm_simulation_refused"));
            ClearReaction(TEXT("fallback"));
            return;
        }
    }
    Mesh.SetAllBodiesBelowPhysicsBlendWeight(UpperArm, 0.0f);

    FBodyInstance* Forearm = Mesh.GetBodyInstance(LowerArm, false);
    const FVector Impulse = (Away.GetSafeNormal2D() * 155.0 + FVector(0.0, 0.0, -135.0)) * Forearm->GetBodyMass();
    Forearm->AddImpulseAtPosition(Impulse, Mesh.GetBoneLocation(Hand));
    SetComponentTickEnabled(true);
    UE_LOG(LogRiverlightKineticImpact, Display,
        TEXT("[RiverlightKineticImpact] event=start pawn_id=%u arm_bodies=%d lowerarm_sim=1 root_sim=0 isolated=1 mass_kg=%.3f impulse_kg_cm_s=%.3f"),
        Owner->GetUniqueID(), static_cast<int32>(UE_ARRAY_COUNT(ArmBodies)), Forearm->GetBodyMass(), Impulse.Size());
}

void URiverlightKineticImpact::TickComponent(float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaSeconds, TickType, TickFunction);
    USkeletalMeshComponent* Mesh = ActiveMesh.Get();
    if (!Mesh || Mesh->IsSimulatingPhysics())
    {
        ClearReaction(Mesh ? TEXT("unexpected_root_simulation") : TEXT("mesh_lost"));
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    const float Age = static_cast<float>(Now - StartedAt);
    if (Age >= ReactionDuration)
    {
        ClearReaction(TEXT("blended_out"));
        return;
    }
    const float Blend = PeakBlend * FMath::SmoothStep(0.0f, 0.035f, Age)
        * (1.0f - FMath::SmoothStep(0.085f, ReactionDuration, Age));
    Mesh->SetAllBodiesBelowPhysicsBlendWeight(UpperArm, Blend);
    if (Now >= NextSampleAt)
    {
        const FBodyInstance* Forearm = Mesh->GetBodyInstance(LowerArm, false);
        if (!Forearm || !Mesh->IsSimulatingPhysics(LowerArm))
        {
            ClearReaction(TEXT("arm_state_lost"));
            return;
        }
        const FTransform Simulated = Forearm->GetUnrealWorldTransform();
        const FTransform Target = GetBodyTargetTransform(LowerArm);
        const double Distance = FVector::Distance(Simulated.GetLocation(), Target.GetLocation());
        const double Turn = FMath::RadiansToDegrees(Simulated.GetRotation().AngularDistance(Target.GetRotation()));
        if (!FMath::IsFinite(Distance) || !FMath::IsFinite(Turn) || Distance > 80.0)
        {
            ClearReaction(TEXT("arm_fit_limit"));
            return;
        }
        PeakDisplacementCm = FMath::Max(PeakDisplacementCm, Distance);
        NextSampleAt = Now + SamplePeriod;
        UE_LOG(LogRiverlightKineticImpact, Display,
            TEXT("[RiverlightKineticImpact] event=sample pawn_id=%u age_ms=%.3f blend=%.3f lowerarm_sim=1 root_sim=%d body_delta_cm=%.3f body_delta_deg=%.3f"),
            GetOwner()->GetUniqueID(), Age * 1000.0, Blend, Mesh->IsSimulatingPhysics(), Distance, Turn);
    }
}

void URiverlightKineticImpact::ClearReaction(const TCHAR* Reason)
{
    SetComponentTickEnabled(false);
    USkeletalMeshComponent* Mesh = ActiveMesh.Get();
    ActiveMesh.Reset();
    if (GetSkeletalMesh())
    {
        PrimaryComponentTick.RemovePrerequisite(GetSkeletalMesh(), GetSkeletalMesh()->PrimaryComponentTick);
        SetSkeletalMeshComponent(nullptr);
    }
    if (!Mesh)
    {
        return;
    }
    Mesh->SetAllBodiesBelowPhysicsBlendWeight(UpperArm, 0.0f);
    for (const FName Bone : ArmBodies)
    {
        Mesh->SetBodySimulatePhysics(Bone, false);
    }
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetCollisionResponseToChannels(PreviousResponses);
    if (PreviousProfile != UCollisionProfile::CustomCollisionProfileName)
    {
        Mesh->SetCollisionProfileName(PreviousProfile, false);
    }
    Mesh->SetGenerateOverlapEvents(bPreviousOverlap);
    const AActor* Owner = GetOwner();
    UE_LOG(LogRiverlightKineticImpact, Display,
        TEXT("[RiverlightKineticImpact] event=stop pawn_id=%u reason=%s mesh_collision=%d lowerarm_sim=%d root_sim=%d peak_body_delta_cm=%.3f"),
        Owner ? Owner->GetUniqueID() : 0u, Reason, static_cast<int32>(Mesh->GetCollisionEnabled()),
        Mesh->IsSimulatingPhysics(LowerArm), Mesh->IsSimulatingPhysics(), PeakDisplacementCm);
}

void URiverlightKineticImpact::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    ClearReaction(TEXT("end_play"));
    Super::EndPlay(EndPlayReason);
}

void URiverlightKineticImpact::LogSkipped(const TCHAR* Reason) const
{
    UE_LOG(LogRiverlightKineticImpact, Display,
        TEXT("[RiverlightKineticImpact] event=skipped pawn_id=%u reason=%s"), GetOwner()->GetUniqueID(), Reason);
}
