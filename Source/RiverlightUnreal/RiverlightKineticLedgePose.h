#pragma once

#include "Animation/AnimInstance.h"
#include "CoreMinimal.h"
#include "RiverlightKineticLedgePose.generated.h"

class USkeletalMesh;
class USkeletalMeshComponent;
struct FBoneContainer;
struct FCompactPose;

enum class ERiverlightLedgeHands : uint8
{
    Both,
    Left,
    Right,
};

struct FRiverlightLedgePlantTargets
{
    FVector LeftPalm = FVector::ZeroVector;
    FVector RightPalm = FVector::ZeroVector;
    FVector IntoWall = FVector::ZeroVector;
    float Weight = 0.f;
    ERiverlightLedgeHands Hands = ERiverlightLedgeHands::Both;
    // A zero finger direction preserves the original IntoWall direction.
    FVector FingerDirection = FVector::ZeroVector;
    FVector PalmDorsalNormal = FVector::UpVector;
};

enum class ERiverlightLedgeRig : uint8
{
    Manny,
    VRoid,
};

// Each animation proxy owns its own solver. PreUpdate snapshots game state; Apply uses pose data only.
class FRiverlightLedgePoseSolver
{
public:
    void PreUpdate(const USkeletalMeshComponent* Mesh, const FRiverlightLedgePlantTargets& WorldTargets, ERiverlightLedgeRig Rig);
    void Apply(FCompactPose& Pose);

private:
    enum EArmBone : uint8 { UpperArm, LowerArm, Hand, Index, Middle, Ring, BoneCount };

    struct FArmIndices
    {
        int32 Mesh[BoneCount] = { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE };
        int32 Compact[BoneCount] = { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE };
    };

    void CacheCompactIndices(const FBoneContainer& Bones);
    void ApplyArm(FCompactPose& Pose, const FArmIndices& Arm, const FVector& PalmTarget, bool bLeft) const;

    TWeakObjectPtr<USkeletalMesh> CachedMesh;
    ERiverlightLedgeRig CachedRig = ERiverlightLedgeRig::Manny;
    FArmIndices Arms[2];
    const FBoneContainer* CachedBoneContainer = nullptr;
    uint16 CachedBoneSerial = 0;
    FVector LeftPalm = FVector::ZeroVector;
    FVector RightPalm = FVector::ZeroVector;
    FVector FingersInComponent = FVector::ZeroVector;
    FVector DorsalInComponent = FVector::UpVector;
    ERiverlightLedgeHands ActiveHands = ERiverlightLedgeHands::Both;
    float Weight = 0.f;
};

// Read after animation evaluation on the game thread. Uses the same palm markers as the solver.
bool TryGetRiverlightRenderedLedgePalm(const USkeletalMeshComponent& Mesh, ERiverlightLedgeRig Rig,
    bool bLeft, FVector& Palm);
bool TryGetRiverlightRenderedLedgePalms(const USkeletalMeshComponent& Mesh, ERiverlightLedgeRig Rig,
    FVector& LeftPalm, FVector& RightPalm);

UCLASS(Blueprintable)
class URiverlightKineticLedgeAnimInstance : public UAnimInstance
{
    GENERATED_BODY()

protected:
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) override;
};
