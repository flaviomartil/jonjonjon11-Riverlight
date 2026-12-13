#include "RiverlightKineticLedgePose.h"

#include "Animation/AnimInstanceProxy.h"
#include "BoneContainer.h"
#include "BonePose.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Math/RotationMatrix.h"
#include "RiverlightDojoFighter.h"
#include "TwoBoneIK.h"

namespace
{
    struct FHandBoneNames
    {
        FName Upper;
        FName Lower;
        FName Hand;
        FName Index;
        FName Middle;
        FName Ring;
    };

    const FHandBoneNames& GetHandBoneNames(ERiverlightLedgeRig Rig, int32 Side)
    {
        static const FHandBoneNames Manny[] = {
            {TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), TEXT("index_01_l"), TEXT("middle_01_l"), TEXT("ring_01_l")},
            {TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), TEXT("index_01_r"), TEXT("middle_01_r"), TEXT("ring_01_r")},
        };
        static const FHandBoneNames VRoid[] = {
            {TEXT("J_Bip_L_UpperArm"), TEXT("J_Bip_L_LowerArm"), TEXT("J_Bip_L_Hand"),
                TEXT("J_Bip_L_Index1"), TEXT("J_Bip_L_Middle1"), TEXT("J_Bip_L_Ring1")},
            {TEXT("J_Bip_R_UpperArm"), TEXT("J_Bip_R_LowerArm"), TEXT("J_Bip_R_Hand"),
                TEXT("J_Bip_R_Index1"), TEXT("J_Bip_R_Middle1"), TEXT("J_Bip_R_Ring1")},
        };
        return Rig == ERiverlightLedgeRig::Manny ? Manny[Side] : VRoid[Side];
    }

    FVector KnuckleCenter(const FVector& Index, const FVector& Middle, const FVector& Ring)
    {
        return (Index + Middle + Ring) / 3.0;
    }

    FVector PalmMarker(const FVector& Wrist, const FVector& Center)
    {
        // A marker on the hand's anatomical centerline between wrist and first knuckles.
        return FMath::Lerp(Wrist, Center, 0.68);
    }

    bool ReadRenderedPalm(const USkeletalMeshComponent& Mesh, const FHandBoneNames& Names, FVector& OutPalm)
    {
        const int32 Hand = Mesh.GetBoneIndex(Names.Hand);
        const int32 Index = Mesh.GetBoneIndex(Names.Index);
        const int32 Middle = Mesh.GetBoneIndex(Names.Middle);
        const int32 Ring = Mesh.GetBoneIndex(Names.Ring);
        if (Hand == INDEX_NONE || Index == INDEX_NONE || Middle == INDEX_NONE || Ring == INDEX_NONE)
        {
            return false;
        }
        const FVector Center = KnuckleCenter(Mesh.GetBoneTransform(Index).GetLocation(), Mesh.GetBoneTransform(Middle).GetLocation(),
            Mesh.GetBoneTransform(Ring).GetLocation());
        OutPalm = PalmMarker(Mesh.GetBoneTransform(Hand).GetLocation(), Center);
        return !OutPalm.ContainsNaN();
    }

    class FRiverlightKineticLedgeAnimProxy final : public FAnimInstanceProxy
    {
    public:
        explicit FRiverlightKineticLedgeAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

    protected:
        virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override
        {
            FAnimInstanceProxy::PreUpdate(Instance, DeltaSeconds);
            const auto* Mesh = GetSkelMeshComponent();
            const auto* Fighter = Mesh ? Cast<ARiverlightDojoFighter>(Mesh->GetOwner()) : nullptr;
            FRiverlightLedgePlantTargets Targets;
            if (Fighter && !Fighter->GetKineticLedgePlant(Targets))
            {
                Targets.Weight = 0.f;
            }
            Solver.PreUpdate(Mesh, Targets, ERiverlightLedgeRig::Manny);
        }

        virtual bool Evaluate(FPoseContext& Output) override
        {
            EvaluateAnimationNode(Output);
            Solver.Apply(Output.Pose);
            return true;
        }

    private:
        FRiverlightLedgePoseSolver Solver;
    };
}

void FRiverlightLedgePoseSolver::PreUpdate(const USkeletalMeshComponent* Mesh,
    const FRiverlightLedgePlantTargets& WorldTargets, ERiverlightLedgeRig Rig)
{
    check(IsInGameThread());
    Weight = 0.f;
    if (!Mesh || !Mesh->GetSkeletalMeshAsset())
    {
        CachedMesh.Reset();
        CachedBoneContainer = nullptr;
        return;
    }
    if (CachedMesh.Get() != Mesh->GetSkeletalMeshAsset() || CachedRig != Rig)
    {
        CachedMesh = Mesh->GetSkeletalMeshAsset();
        CachedRig = Rig;
        CachedBoneContainer = nullptr;
        for (int32 Side = 0; Side < 2; ++Side)
        {
            const auto& Names = GetHandBoneNames(Rig, Side);
            auto& Arm = Arms[Side];
            Arm.Mesh[UpperArm] = Mesh->GetBoneIndex(Names.Upper);
            Arm.Mesh[LowerArm] = Mesh->GetBoneIndex(Names.Lower);
            Arm.Mesh[Hand] = Mesh->GetBoneIndex(Names.Hand);
            Arm.Mesh[Index] = Mesh->GetBoneIndex(Names.Index);
            Arm.Mesh[Middle] = Mesh->GetBoneIndex(Names.Middle);
            Arm.Mesh[Ring] = Mesh->GetBoneIndex(Names.Ring);
        }
    }
    const bool bLeft = WorldTargets.Hands != ERiverlightLedgeHands::Right;
    const bool bRight = WorldTargets.Hands != ERiverlightLedgeHands::Left;
    const FVector Fingers = WorldTargets.FingerDirection.IsNearlyZero() ? WorldTargets.IntoWall : WorldTargets.FingerDirection;
    if (!FMath::IsFinite(WorldTargets.Weight) || WorldTargets.Weight <= UE_SMALL_NUMBER
        || (bLeft && WorldTargets.LeftPalm.ContainsNaN()) || (bRight && WorldTargets.RightPalm.ContainsNaN())
        || Fingers.ContainsNaN() || WorldTargets.PalmDorsalNormal.ContainsNaN())
    {
        return;
    }

    const FTransform& Component = Mesh->GetComponentTransform();
    DorsalInComponent = Component.InverseTransformVectorNoScale(WorldTargets.PalmDorsalNormal).GetSafeNormal();
    FingersInComponent = FVector::VectorPlaneProject(Component.InverseTransformVectorNoScale(Fingers), DorsalInComponent).GetSafeNormal();
    if (DorsalInComponent.IsNearlyZero() || FingersInComponent.IsNearlyZero())
    {
        return;
    }
    if (bLeft)
    {
        LeftPalm = Component.InverseTransformPosition(WorldTargets.LeftPalm);
    }
    if (bRight)
    {
        RightPalm = Component.InverseTransformPosition(WorldTargets.RightPalm);
    }
    ActiveHands = WorldTargets.Hands;
    Weight = FMath::Clamp(WorldTargets.Weight, 0.f, 1.f);
}

void FRiverlightLedgePoseSolver::CacheCompactIndices(const FBoneContainer& Bones)
{
    if (CachedBoneContainer == &Bones && CachedBoneSerial == Bones.GetSerialNumber())
    {
        return;
    }
    CachedBoneContainer = &Bones;
    CachedBoneSerial = Bones.GetSerialNumber();
    for (FArmIndices& Arm : Arms)
    {
        for (int32 Bone = 0; Bone < BoneCount; ++Bone)
        {
            Arm.Compact[Bone] = Arm.Mesh[Bone] == INDEX_NONE ? INDEX_NONE
                : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Arm.Mesh[Bone])).GetInt();
        }
    }
}

void FRiverlightLedgePoseSolver::Apply(FCompactPose& Pose)
{
    if (Weight <= UE_SMALL_NUMBER)
    {
        return;
    }
    CacheCompactIndices(Pose.GetBoneContainer());
    if (ActiveHands != ERiverlightLedgeHands::Right)
    {
        ApplyArm(Pose, Arms[0], LeftPalm, true);
    }
    if (ActiveHands != ERiverlightLedgeHands::Left)
    {
        ApplyArm(Pose, Arms[1], RightPalm, false);
    }
}

void FRiverlightLedgePoseSolver::ApplyArm(FCompactPose& Pose, const FArmIndices& Arm, const FVector& PalmTarget, bool bLeft) const
{
    for (const int32 Bone : Arm.Compact)
    {
        if (Bone == INDEX_NONE)
        {
            return;
        }
    }
    const FCompactPoseBoneIndex UpperIndex(Arm.Compact[UpperArm]);
    const FCompactPoseBoneIndex LowerIndex(Arm.Compact[LowerArm]);
    const FCompactPoseBoneIndex WristIndex(Arm.Compact[Hand]);
    const FCompactPoseBoneIndex UpperParent = Pose.GetParentBoneIndex(UpperIndex);
    if (UpperParent.GetInt() == INDEX_NONE || Pose.GetParentBoneIndex(WristIndex) != LowerIndex
        || Pose.GetParentBoneIndex(LowerIndex) != UpperIndex)
    {
        return;
    }

    FCSPose<FCompactPose> ComponentPose;
    ComponentPose.InitPose(Pose);
    FTransform Upper = ComponentPose.GetComponentSpaceTransform(UpperIndex);
    FTransform Lower = ComponentPose.GetComponentSpaceTransform(LowerIndex);
    FTransform Wrist = ComponentPose.GetComponentSpaceTransform(WristIndex);
    const FVector IndexPoint = ComponentPose.GetComponentSpaceTransform(FCompactPoseBoneIndex(Arm.Compact[Index])).GetLocation();
    const FVector MiddlePoint = ComponentPose.GetComponentSpaceTransform(FCompactPoseBoneIndex(Arm.Compact[Middle])).GetLocation();
    const FVector RingPoint = ComponentPose.GetComponentSpaceTransform(FCompactPoseBoneIndex(Arm.Compact[Ring])).GetLocation();
    const FVector Center = KnuckleCenter(IndexPoint, MiddlePoint, RingPoint);
    const FVector CurrentPalm = PalmMarker(Wrist.GetLocation(), Center);
    const FVector Fingers = (Center - Wrist.GetLocation()).GetSafeNormal();
    // The ordering of the index and ring markers relative to the back of the hand is mirrored.
    const FVector Dorsal = FVector::CrossProduct(Fingers, IndexPoint - RingPoint).GetSafeNormal() * (bLeft ? 1.0 : -1.0);
    if (Fingers.IsNearlyZero() || Dorsal.IsNearlyZero())
    {
        return;
    }

    const FQuat CurrentFrame = FRotationMatrix::MakeFromXZ(Fingers, Dorsal).ToQuat();
    const FQuat PlantFrame = FRotationMatrix::MakeFromXZ(FingersInComponent, DorsalInComponent).ToQuat();
    const FQuat CurrentWrist = Wrist.GetRotation();
    const FQuat PlantWrist = (PlantFrame * CurrentFrame.Inverse() * CurrentWrist).GetNormalized();
    const FQuat BlendedWrist = FQuat::Slerp(CurrentWrist, PlantWrist, Weight).GetNormalized();
    const FVector LocalPalmOffset = CurrentWrist.UnrotateVector(CurrentPalm - Wrist.GetLocation());
    const FVector WristTarget = FMath::Lerp(CurrentPalm, PalmTarget, Weight) - BlendedWrist.RotateVector(LocalPalmOffset);

    AnimationCore::SolveTwoBoneIK(Upper, Lower, Wrist, Lower.GetLocation(), WristTarget, false, 1.0, 1.0);
    Wrist.SetRotation(BlendedWrist);
    Pose[UpperIndex] = Upper.GetRelativeTransform(ComponentPose.GetComponentSpaceTransform(UpperParent));
    Pose[LowerIndex] = Lower.GetRelativeTransform(Upper);
    Pose[WristIndex] = Wrist.GetRelativeTransform(Lower);
}

bool TryGetRiverlightRenderedLedgePalm(const USkeletalMeshComponent& Mesh, ERiverlightLedgeRig Rig,
    bool bLeft, FVector& Palm)
{
    check(IsInGameThread());
    return ReadRenderedPalm(Mesh, GetHandBoneNames(Rig, bLeft ? 0 : 1), Palm);
}

bool TryGetRiverlightRenderedLedgePalms(const USkeletalMeshComponent& Mesh, ERiverlightLedgeRig Rig,
    FVector& LeftPalm, FVector& RightPalm)
{
    check(IsInGameThread());
    return ReadRenderedPalm(Mesh, GetHandBoneNames(Rig, 0), LeftPalm)
        && ReadRenderedPalm(Mesh, GetHandBoneNames(Rig, 1), RightPalm);
}

FAnimInstanceProxy* URiverlightKineticLedgeAnimInstance::CreateAnimInstanceProxy()
{
    return new FRiverlightKineticLedgeAnimProxy(this);
}

void URiverlightKineticLedgeAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy)
{
    delete static_cast<FRiverlightKineticLedgeAnimProxy*>(Proxy);
}
