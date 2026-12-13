#include "RiverlightVRoidAppearance.h"

#include "AnimNodes/AnimNode_RetargetPoseFromMesh.h"
#include "Animation/AnimInstanceProxy.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "ProceduralMeshComponent.h"
#include "Retargeter/IKRetargetProcessor.h"
#include "Retargeter/IKRetargeter.h"
#include "RiverlightDojoFighter.h"
#include "RiverlightDojoWardrobe.h"
#include "RiverlightEarthSurveyGame.h"
#include "RiverlightJacketCloth.h"
#include "RiverlightKeelguard.h"
#include "RiverlightKineticLedgePose.h"
#include "TwoBoneIK.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightVRoid, Log, All);

namespace
{
const FName IronreedAppearanceRightHand(TEXT("J_Bip_R_Hand"));
const FName IronreedAppearanceLeftToe(TEXT("J_Bip_L_ToeBase"));
const FName IronreedAppearanceRightToe(TEXT("J_Bip_R_ToeBase"));

class FRiverlightVRoidAnimProxy final : public FAnimInstanceProxy
{
public:
    explicit FRiverlightVRoidAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

    FAnimNode_RetargetPoseFromMesh Retarget;
    bool bEvaluatedMotion = false;
    bool bFitKickToe = true;

protected:
    virtual FAnimNode_Base* GetCustomRootNode() override { return &Retarget; }

    virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override
    {
        FAnimInstanceProxy::PreUpdate(Instance, DeltaSeconds);
        const auto* Part = GetSkelMeshComponent();
        const auto* Fighter = bFitKickToe && Part ? Cast<ARiverlightDojoFighter>(Part->GetOwner()) : nullptr;
        FVector WorldTarget;
        KickWeight = Fighter ? Fighter->SampleKickContactPose(DeltaSeconds, WorldTarget) : 0.0f;
        if (KickWeight > UE_SMALL_NUMBER)
        {
            KickToeTarget = Part->GetComponentTransform().InverseTransformPosition(WorldTarget);
            KickToeMeshIndex = Part->GetBoneIndex(IronreedAppearanceRightToe);
        }
        FRiverlightLedgePlantTargets Plant;
        const bool bHasPlant = Fighter && Fighter->GetKineticLedgePlant(Plant);
        LedgePose.PreUpdate(bHasPlant ? Part : nullptr, Plant, ERiverlightLedgeRig::VRoid);
    }

    virtual void GetCustomNodes(TArray<FAnimNode_Base*>& OutNodes) override
    {
        OutNodes.Add(&Retarget);
    }

    virtual bool Evaluate(FPoseContext& Output) override
    {
        Retarget.Evaluate_AnyThread(Output);
        if (KickWeight > UE_SMALL_NUMBER && KickToeMeshIndex != INDEX_NONE)
        {
            FitKickToe(Output.Pose);
        }
        LedgePose.Apply(Output.Pose);
        if (const auto* Processor = Retarget.GetRetargetProcessor(); !bEvaluatedMotion && Processor && Processor->IsInitialized())
        {
            const FBoneContainer& Bones = GetRequiredBones();
            for (const FCompactPoseBoneIndex Index : Output.Pose.ForEachBoneIndex())
            {
                if (!Output.Pose[Index].Equals(Bones.GetRefPoseTransform(Index), 0.01))
                {
                    bEvaluatedMotion = true;
                    break;
                }
            }
        }
        return true;
    }

private:
    void FitKickToe(FCompactPose& Pose) const
    {
        const auto ToeIndex = Pose.GetBoneContainer().MakeCompactPoseIndex(FMeshPoseBoneIndex(KickToeMeshIndex));
        if (ToeIndex.GetInt() == INDEX_NONE)
        {
            return;
        }
        // ToeBase follows the ankle, calf and thigh on this rig. Only pose rotations
        // and the resulting leg positions change. The sweep stays on the source rig.
        const auto AnkleIndex = Pose.GetParentBoneIndex(ToeIndex);
        const auto CalfIndex = Pose.GetParentBoneIndex(AnkleIndex);
        const auto ThighIndex = Pose.GetParentBoneIndex(CalfIndex);
        const auto HipIndex = Pose.GetParentBoneIndex(ThighIndex);
        if (HipIndex.GetInt() == INDEX_NONE)
        {
            return;
        }
        FCSPose<FCompactPose> ComponentPose;
        ComponentPose.InitPose(Pose);
        FTransform Thigh = ComponentPose.GetComponentSpaceTransform(ThighIndex);
        FTransform Calf = ComponentPose.GetComponentSpaceTransform(CalfIndex);
        FTransform Ankle = ComponentPose.GetComponentSpaceTransform(AnkleIndex);
        const FVector Toe = ComponentPose.GetComponentSpaceTransform(ToeIndex).GetLocation();
        constexpr double MaxOffsetCm = 22.0;
        const FVector Adjustment = (KickToeTarget - Toe).GetClampedToMaxSize(MaxOffsetCm) * KickWeight;
        AnimationCore::SolveTwoBoneIK(Thigh, Calf, Ankle, Calf.GetLocation(), Ankle.GetLocation() + Adjustment,
            false, 1.0, 1.0);
        Pose[ThighIndex] = Thigh.GetRelativeTransform(ComponentPose.GetComponentSpaceTransform(HipIndex));
        Pose[CalfIndex] = Calf.GetRelativeTransform(Thigh);
        Pose[AnkleIndex] = Ankle.GetRelativeTransform(Calf);
    }

    FVector KickToeTarget = FVector::ZeroVector;
    FRiverlightLedgePoseSolver LedgePose;
    float KickWeight = 0.0f;
    int32 KickToeMeshIndex = INDEX_NONE;
};

bool CanFollowBody(const USkeletalMesh& Follower, const USkeletalMesh& Body)
{
    if (Follower.GetSkeleton() != Body.GetSkeleton())
    {
        return false;
    }
    const FReferenceSkeleton& FollowerBones = Follower.GetRefSkeleton();
    const FReferenceSkeleton& BodyBones = Body.GetRefSkeleton();
    for (int32 Index = 0; Index < FollowerBones.GetNum(); ++Index)
    {
        if (BodyBones.FindBoneIndex(FollowerBones.GetBoneName(Index)) == INDEX_NONE)
        {
            return false;
        }
    }
    return true;
}

bool LoadGameplayMaterials(const USkeletalMesh& Mesh, const TCHAR* Slug, const TCHAR* Marker, const TCHAR* Part,
    TArray<UMaterialInterface*>& Materials)
{
    const int32 SlotCount = Mesh.GetMaterials().Num();
    if (SlotCount == 0)
    {
        UE_LOG(LogRiverlightVRoid, Warning, TEXT("[%s] event=unavailable reason=no_material_slots part=%s"), Marker, Part);
        return false;
    }

    Materials.Reserve(SlotCount);
    for (int32 Slot = 0; Slot < SlotCount; ++Slot)
    {
        const FString Name = FString::Printf(TEXT("MI_%s_%d"), Part, Slot);
        const FString Path = FString::Printf(TEXT("/Game/Characters/VRoidRoster/%s/GameplayMaterials/%s.%s"), Slug, *Name, *Name);
        auto* Material = LoadObject<UMaterialInterface>(nullptr, *Path);
        if (!Material)
        {
            UE_LOG(LogRiverlightVRoid, Warning, TEXT("[%s] event=unavailable reason=missing_gameplay_material part=%s slot=%d"),
                Marker, Part, Slot);
            return false;
        }
        Materials.Add(Material);
    }
    return true;
}
}

URiverlightVRoidAnimInstance::URiverlightVRoidAnimInstance()
{
    // Readiness is sampled in the same tick as the cosmetic evaluation.
    bUseMultiThreadedAnimationUpdate = false;
}

FAnimInstanceProxy* URiverlightVRoidAnimInstance::CreateAnimInstanceProxy()
{
    return new FRiverlightVRoidAnimProxy(this);
}

void URiverlightVRoidAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
    delete static_cast<FRiverlightVRoidAnimProxy*>(InProxy);
}

void URiverlightVRoidAnimInstance::NativeInitializeAnimation()
{
    Super::NativeInitializeAnimation();
    const AActor* Owner = GetOwningActor();
    if (const auto* Appearance = Owner ? Owner->FindComponentByClass<URiverlightVRoidAppearance>() : nullptr)
    {
        auto& Proxy = GetProxyOnGameThread<FRiverlightVRoidAnimProxy>();
        Proxy.bEvaluatedMotion = false;
        Proxy.bFitKickToe = Appearance->Variant == ERiverlightVRoidCharacter::Ironreed;
        auto& Retarget = Proxy.Retarget;
        Retarget.RetargetFrom = ERetargetSourceMode::CustomSkeletalMeshComponent;
        Retarget.SourceMeshComponent = Appearance->SourceMesh.Get();
        Retarget.IKRetargeterAsset = Appearance->Retargeter;
    }
}

bool URiverlightVRoidAnimInstance::HasEvaluatedMotion()
{
    return GetProxyOnGameThread<FRiverlightVRoidAnimProxy>().bEvaluatedMotion;
}

URiverlightVRoidAppearance::URiverlightVRoidAppearance()
    : SavedSourceTickOption(EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones)
{
    PrimaryComponentTick.bCanEverTick = true;
}

URiverlightVRoidAppearance* URiverlightVRoidAppearance::AttachTo(ACharacter& Character, ERiverlightVRoidCharacter AppearanceVariant)
{
    if (auto* Existing = Character.FindComponentByClass<URiverlightVRoidAppearance>(); IsValid(Existing))
    {
        return Existing;
    }
    auto* Appearance = NewObject<URiverlightVRoidAppearance>(&Character, NAME_None, RF_Transient);
    Appearance->Variant = AppearanceVariant;
    Character.AddInstanceComponent(Appearance);
    Appearance->RegisterComponent();
    if (!Appearance->InitializeAppearance(Character))
    {
        Appearance->Detach();
        return nullptr;
    }
    return Appearance;
}

bool URiverlightVRoidAppearance::ApplyCourtyardUniform(uint8 JacketStyle, uint8 ShoeStyle)
{
    static const FLinearColor Jackets[] = {
        {0.67f, 0.22f, 0.10f}, {0.08f, 0.53f, 0.50f}, {0.26f, 0.23f, 0.72f}
    };
    static const FLinearColor Shoes[] = {
        {0.82f, 0.55f, 0.29f}, {0.25f, 0.39f, 0.57f}, {0.91f, 0.86f, 0.70f}
    };
    if (!Body || Variant != ERiverlightVRoidCharacter::Ironreed
        || JacketStyle >= UE_ARRAY_COUNT(Jackets) || ShoeStyle >= UE_ARRAY_COUNT(Shoes))
    {
        return false;
    }
    // These are the existing Ironreed lit gameplay Jacket and Shoes slots.
    auto* Jacket = Body->CreateDynamicMaterialInstance(3);
    auto* ShoeMaterial = Body->CreateDynamicMaterialInstance(2);
    static const FName Dye(TEXT("BaseColorFactor"));
    const FMaterialParameterInfo Parameter(Dye);
    FLinearColor LiveJacket;
    FLinearColor LiveShoes;
    if (!Jacket || !ShoeMaterial || !Jacket->GetVectorParameterValue(Parameter, LiveJacket)
        || !ShoeMaterial->GetVectorParameterValue(Parameter, LiveShoes))
    {
        return false;
    }
    Jacket->SetVectorParameterValue(Dye, Jackets[JacketStyle]);
    ShoeMaterial->SetVectorParameterValue(Dye, Shoes[ShoeStyle]);
    const bool bVerified = Jacket->GetVectorParameterValue(Parameter, LiveJacket)
        && ShoeMaterial->GetVectorParameterValue(Parameter, LiveShoes)
        && LiveJacket.Equals(Jackets[JacketStyle]) && LiveShoes.Equals(Shoes[ShoeStyle])
        && Body->GetMaterial(3) == Jacket && Body->GetMaterial(2) == ShoeMaterial;
    UE_LOG(LogTemp, Display, TEXT("[RiverlightMorning] event=material_readback pawn=%s jacket=%s shoes=%s verified=%d"),
        *GetNameSafe(GetOwner()), *LiveJacket.ToString(), *LiveShoes.ToString(), bVerified);
    return bVerified;
}

bool URiverlightVRoidAppearance::IsKeelguardEnabled(const UWorld& World)
{
    static const bool bEnabled = FParse::Param(FCommandLine::Get(), TEXT("RiverlightKeelguard"));
    return bEnabled && World.IsNetMode(NM_Standalone);
}

void URiverlightVRoidAppearance::ApplyKeelguardImpact(ACharacter& Character, const TCHAR* Source, int32 Damage, int32 Health)
{
    if (Damage <= 0 || !IsKeelguardEnabled(*Character.GetWorld()))
    {
        return;
    }
    auto* Armor = Character.FindComponentByClass<URiverlightKeelguard>();
    if (!Armor || !Armor->IsShowing() || Armor->IsWorn())
    {
        return;
    }
    Armor->SetWorn(true);
    auto* Journey = Character.GetGameInstance()->GetSubsystem<URiverlightEarthJourney>();
    Journey->SetKeelguardWorn(true);
    const auto* Movement = Character.GetCharacterMovement();
    UE_LOG(LogRiverlightVRoid, Display, TEXT("[RiverlightKeelguard] event=wear pawn_id=%u map=%s worn=1 grounded=%d source=%s damage=%d hp=%d"),
        Character.GetUniqueID(), *Character.GetWorld()->GetMapName(), Movement->IsMovingOnGround(), Source, Damage, Health);
}

const TCHAR* URiverlightVRoidAppearance::LogMarker() const
{
    switch (Variant)
    {
    case ERiverlightVRoidCharacter::AnyaSedge: return TEXT("RiverlightAnya");
    case ERiverlightVRoidCharacter::NeriPike: return TEXT("RiverlightNeri");
    case ERiverlightVRoidCharacter::Ironreed: return TEXT("RiverlightIronreed");
    default: return GetAppearanceSlug(Variant);
    }
}

const TCHAR* URiverlightVRoidAppearance::GetAppearanceSlug(ERiverlightVRoidCharacter Appearance)
{
    switch (Appearance)
    {
    case ERiverlightVRoidCharacter::AnyaSedge: return TEXT("AnyaSedge");
    case ERiverlightVRoidCharacter::NeriPike: return TEXT("NeriPike");
    case ERiverlightVRoidCharacter::CasualBlack: return TEXT("CasualBlack");
    case ERiverlightVRoidCharacter::CasualTeal: return TEXT("CasualTeal");
    case ERiverlightVRoidCharacter::Sunforge: return TEXT("Sunforge");
    case ERiverlightVRoidCharacter::Nightcurrent: return TEXT("Nightcurrent");
    case ERiverlightVRoidCharacter::Jadeguard: return TEXT("Jadeguard");
    default: return TEXT("Ironreed");
    }
}

bool URiverlightVRoidAppearance::InitializeAppearance(ACharacter& Character)
{
    const TCHAR* Slug = GetAppearanceSlug(Variant);
    const FString MeshDir = FString::Printf(TEXT("/Game/Characters/VRoidRoster/%s/%s/SkeletalMeshes"), Slug, Slug);
    auto LoadPart = [&MeshDir](const TCHAR* Part)
    {
        return LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("%s/%s.%s"), *MeshDir, Part, Part));
    };
    auto* BodyAsset = LoadPart(TEXT("Body"));
    auto* FaceAsset = LoadPart(TEXT("Face"));
    auto* HairAsset = LoadPart(TEXT("Hair"));
    Retargeter = LoadObject<UIKRetargeter>(nullptr,
        *FString::Printf(TEXT("/Game/Characters/VRoidRoster/Retarget/RTG_Manny_%s.RTG_Manny_%s"), Slug, Slug));
    USkeletalMeshComponent* Manny = Character.GetMesh();
    if (!BodyAsset || !FaceAsset || !HairAsset || !Retargeter || !Manny || !Manny->GetSkeletalMeshAsset())
    {
        UE_LOG(LogRiverlightVRoid, Warning, TEXT("[%s] event=unavailable reason=missing_assets"), LogMarker());
        return false;
    }
    const FReferenceSkeleton& Bones = BodyAsset->GetRefSkeleton();
    if (!CanFollowBody(*FaceAsset, *BodyAsset) || !CanFollowBody(*HairAsset, *BodyAsset)
        || Bones.FindBoneIndex(IronreedAppearanceRightHand) == INDEX_NONE
        || Bones.FindBoneIndex(IronreedAppearanceLeftToe) == INDEX_NONE
        || Bones.FindBoneIndex(IronreedAppearanceRightToe) == INDEX_NONE)
    {
        UE_LOG(LogRiverlightVRoid, Warning, TEXT("[%s] event=unavailable reason=incompatible_meshes"), LogMarker());
        return false;
    }

    TArray<UMaterialInterface*> BodyMaterials;
    TArray<UMaterialInterface*> FaceMaterials;
    TArray<UMaterialInterface*> HairMaterials;
    if (!LoadGameplayMaterials(*BodyAsset, Slug, LogMarker(), TEXT("Body"), BodyMaterials)
        || !LoadGameplayMaterials(*FaceAsset, Slug, LogMarker(), TEXT("Face"), FaceMaterials)
        || !LoadGameplayMaterials(*HairAsset, Slug, LogMarker(), TEXT("Hair"), HairMaterials))
    {
        return false;
    }

    auto CreateSkinPart = [&Character](USkeletalMesh& Asset, USceneComponent& Parent, const TArray<UMaterialInterface*>& Materials)
    {
        auto* Part = NewObject<USkeletalMeshComponent>(&Character, NAME_None, RF_Transient);
        Character.AddInstanceComponent(Part);
        Part->SetSkeletalMesh(&Asset);
        for (int32 Slot = 0; Slot < Materials.Num(); ++Slot)
        {
            Part->SetMaterial(Slot, Materials[Slot]);
        }
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
        Part->SetVisibility(false);
        Part->SetupAttachment(&Parent);
        return Part;
    };

    SourceMesh = Manny;
    SavedSourceTickOption = SourceMesh->VisibilityBasedAnimTickOption;
    SourceMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Body = CreateSkinPart(*BodyAsset, *SourceMesh, BodyMaterials);
    Face = CreateSkinPart(*FaceAsset, *Body, FaceMaterials);
    Hair = CreateSkinPart(*HairAsset, *Body, HairMaterials);
    // The retargeter aligns the two native facing axes. The cosmetic mesh inherits the gameplay lean.
    const double GroundOffset = FMath::Min3(BodyAsset->GetBounds().GetBox().Min.Z, FaceAsset->GetBounds().GetBox().Min.Z,
        HairAsset->GetBounds().GetBox().Min.Z);
    Body->SetRelativeLocation(FVector(0, 0, -GroundOffset));
    Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Body->SetAnimInstanceClass(URiverlightVRoidAnimInstance::StaticClass());
    Body->RegisterComponent();
    Body->AddTickPrerequisiteComponent(SourceMesh);
    Face->RegisterComponent();
    Hair->RegisterComponent();
    Face->SetLeaderPoseComponent(Body);
    Hair->SetLeaderPoseComponent(Body);
    AddTickPrerequisiteComponent(Body);
    Character.AddTickPrerequisiteComponent(this);
    Character.AddTickPrerequisiteComponent(Body);
    StartedAt = GetWorld()->GetTimeSeconds();
    return true;
}

void URiverlightVRoidAppearance::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaTime, TickType, TickFunction);
    if (bShowing)
    {
        const auto* Fighter = Cast<ARiverlightDojoFighter>(GetOwner());
        RecordPose(!IsAnya() && Fighter ? Fighter->GetSparringPhase() : TEXT("npc"));
        return;
    }

    auto* Motion = Cast<URiverlightVRoidAnimInstance>(Body->GetAnimInstance());
    if (!Motion || !Motion->HasEvaluatedMotion())
    {
        if (GetWorld()->GetTimeSeconds() - StartedAt > 2.0)
        {
            UE_LOG(LogRiverlightVRoid, Warning, TEXT("[%s] event=unavailable reason=no_retargeted_pose"), LogMarker());
            Detach();
        }
        return;
    }

    auto& Character = *CastChecked<ACharacter>(GetOwner());
    if (IsAnya())
    {
        if (auto* Instructor = Cast<ARiverlightDojoFighter>(&Character))
        {
            RefitRiverlightAnyaHem(*Instructor, *Body, true);
        }
    }
    bSourceWasVisible = SourceMesh->IsVisible();
    SourceMesh->SetVisibility(false, false);
    for (USceneComponent* Child : SourceMesh->GetAttachChildren())
    {
        if (Child->IsA<UProceduralMeshComponent>() && Child->GetOwner() == &Character && Child->IsVisible()
            && (!IsAnya() || !Child->IsA<URiverlightJacketCloth>()))
        {
            HiddenWardrobe.Add(Child);
            Child->SetVisibility(false);
        }
    }
    Body->SetVisibility(true, true);
    bShowing = true;
    if (Variant == ERiverlightVRoidCharacter::Ironreed && Character.IsPlayerControlled() && IsKeelguardEnabled(*GetWorld()))
    {
        const auto* Journey = Character.GetGameInstance()->GetSubsystem<URiverlightEarthJourney>();
        Keelguard = URiverlightKeelguard::AttachTo(Character, *Body, Journey->IsKeelguardWorn());
        if (Keelguard)
        {
            Keelguard->SetLocalViewPresentation(Face->bOwnerNoSee, Body->bOwnerNoSee);
        }
    }
    SetComponentTickEnabled(Variant != ERiverlightVRoidCharacter::Ironreed
        && FParse::Param(FCommandLine::Get(), TEXT("RiverlightVRoidTrace")));

    const auto* Capsule = Character.GetCapsuleComponent();
    const auto* Fighter = Cast<ARiverlightDojoFighter>(&Character);
    const FName FighterId = Fighter ? Fighter->GetGroundSparId() : NAME_None;
    UE_LOG(LogRiverlightVRoid, Display,
        TEXT("[%s] event=ready role=%s rig=ik_retarget body=%s face=%s hair=%s source=%s retarget=%s ")
        TEXT("body_visible=%d face_visible=%d hair_visible=%d source_hidden=%d capsule_radius_cm=%.3f capsule_half_cm=%.3f ")
        TEXT("materials=gameplay_lit body_material_slots=%d face_material_slots=%d hair_material_slots=%d pawn=%s pawn_id=%u map=%s visual_z_offset_cm=%.3f fighter_id=%s"),
        LogMarker(), IsAnya() ? TEXT("instructor") : TEXT("student"),
        *Body->GetSkeletalMeshAsset()->GetPathName(), *Face->GetSkeletalMeshAsset()->GetPathName(),
        *Hair->GetSkeletalMeshAsset()->GetPathName(), *SourceMesh->GetSkeletalMeshAsset()->GetPathName(),
        *Retargeter->GetPathName(), Body->IsVisible(), Face->IsVisible(), Hair->IsVisible(),
        !SourceMesh->IsVisible(), Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight(),
        Body->GetNumMaterials(), Face->GetNumMaterials(), Hair->GetNumMaterials(),
        *Character.GetName(), Character.GetUniqueID(), *GetWorld()->GetMapName(), Body->GetRelativeLocation().Z, *FighterId.ToString());
}

void URiverlightVRoidAppearance::SetLocalViewPresentation(bool bHideHead, bool bHideBody)
{
    Body->SetOwnerNoSee(bHideBody);
    Face->SetOwnerNoSee(bHideHead);
    Hair->SetOwnerNoSee(bHideHead);
    if (Keelguard)
    {
        Keelguard->SetLocalViewPresentation(bHideHead, bHideBody);
    }
}

bool URiverlightVRoidAppearance::IsShowing() const
{
    return bShowing && IsValid(Body);
}

bool URiverlightVRoidAppearance::TryGetBoneLocation(FName Bone, FVector& Out) const
{
    if (!IsShowing())
    {
        return false;
    }
    Out = Body->GetBoneLocation(Bone);
    return true;
}

bool URiverlightVRoidAppearance::TryGetLedgePalms(FVector& Left, FVector& Right) const
{
    return Variant == ERiverlightVRoidCharacter::Ironreed && IsShowing()
        && TryGetRiverlightRenderedLedgePalms(*Body, ERiverlightLedgeRig::VRoid, Left, Right);
}

bool URiverlightVRoidAppearance::TryGetLedgePalm(bool bLeft, FVector& Palm) const
{
    return Variant == ERiverlightVRoidCharacter::Ironreed && IsShowing()
        && TryGetRiverlightRenderedLedgePalm(*Body, ERiverlightLedgeRig::VRoid, bLeft, Palm);
}

void URiverlightVRoidAppearance::RecordPose(const TCHAR* Phase)
{
    if (!IsShowing())
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now < NextPoseSample)
    {
        return;
    }
    NextPoseSample = Now + 0.1;
    const auto& Character = *CastChecked<ACharacter>(GetOwner());
    const auto* Movement = Character.GetCharacterMovement();
    const bool bGrounded = Movement->IsMovingOnGround();
    const double FloorZ = bGrounded && Movement->CurrentFloor.IsWalkableFloor() ? Movement->CurrentFloor.HitResult.ImpactPoint.Z
        : Character.GetActorLocation().Z - Character.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const FVector Hand = Body->GetBoneLocation(IronreedAppearanceRightHand);
    const auto* Fighter = Cast<ARiverlightDojoFighter>(&Character);
    const FName FighterId = Fighter ? Fighter->GetGroundSparId() : NAME_None;
    UE_LOG(LogRiverlightVRoid, Display,
        TEXT("[%s] event=pose phase=%s speed_cm_s=%.3f grounded=%d source_revision=%u visual_revision=%u right_hand_x_cm=%.3f right_hand_y_cm=%.3f right_hand_z_cm=%.3f left_toe_floor_cm=%.3f right_toe_floor_cm=%.3f pawn_id=%u fighter_id=%s"),
        LogMarker(), Phase, Character.GetVelocity().Size2D(), bGrounded, SourceMesh->GetBoneTransformRevisionNumber(),
        Body->GetBoneTransformRevisionNumber(), Hand.X, Hand.Y, Hand.Z,
        Body->GetBoneLocation(IronreedAppearanceLeftToe).Z - FloorZ, Body->GetBoneLocation(IronreedAppearanceRightToe).Z - FloorZ,
        Character.GetUniqueID(), *FighterId.ToString());
}

void URiverlightVRoidAppearance::Detach()
{
    AActor& Character = *GetOwner();
    if (Keelguard)
    {
        Keelguard->Detach();
        Keelguard = nullptr;
    }
    if (SourceMesh)
    {
        if (IsAnya() && bShowing)
        {
            if (auto* Instructor = Cast<ARiverlightDojoFighter>(&Character))
            {
                RefitRiverlightAnyaHem(*Instructor, *SourceMesh, false);
            }
        }
        SourceMesh->VisibilityBasedAnimTickOption = SavedSourceTickOption;
        if (bShowing)
        {
            SourceMesh->SetVisibility(bSourceWasVisible);
            for (const auto& Hidden : HiddenWardrobe)
            {
                if (USceneComponent* Wardrobe = Hidden.Get())
                {
                    Wardrobe->SetVisibility(true);
                }
            }
        }
    }
    bShowing = false;
    Character.RemoveTickPrerequisiteComponent(this);
    if (Body)
    {
        Character.RemoveTickPrerequisiteComponent(Body);
    }
    for (USkeletalMeshComponent* Part : {Hair.Get(), Face.Get(), Body.Get()})
    {
        if (Part)
        {
            Character.RemoveInstanceComponent(Part);
            Part->DestroyComponent();
        }
    }
    Character.RemoveInstanceComponent(this);
    DestroyComponent();
}
