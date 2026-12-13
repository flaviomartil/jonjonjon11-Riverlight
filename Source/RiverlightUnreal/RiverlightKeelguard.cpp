#include "RiverlightKeelguard.h"
#include "RiverlightArmorMount.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "ProceduralMeshComponent.h"
#include "ReferenceSkeleton.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightKeelguard, Log, All);

namespace
{
#include "RiverlightKeelguardGeometry.inl"

struct FFitBasis
{
    FVector X = FVector::ForwardVector;
    FVector Y = FVector::RightVector;
    FVector Z = FVector::UpVector;

    FVector Project(const FVector& Point) const
    {
        return FVector(FVector::DotProduct(Point, X), FVector::DotProduct(Point, Y), FVector::DotProduct(Point, Z));
    }

    FVector Expand(const FVector& Point) const
    {
        return X * Point.X + Y * Point.Y + Z * Point.Z;
    }
};

FFitBasis LimbBasis(const FVector& Segment, const FVector& Forward)
{
    const FVector Along = Segment.GetSafeNormal();
    const FVector AcrossFront = FVector::VectorPlaneProject(Forward, Along).GetSafeNormal();
    return {Along, AcrossFront, FVector::CrossProduct(Along, AcrossFront)};
}

struct FPlateFit
{
    FName Bone;
    FTransform BoneReference;
    FVector Origin;
    FFitBasis Source;
    FFitBasis Target;
    FVector Scale = FVector::OneVector;
};

bool BuildReferenceFits(const FReferenceSkeleton& Skeleton, TArray<FPlateFit>& Fits)
{
    const TArray<FTransform>& Local = Skeleton.GetRefBonePose();
    TArray<FTransform> Reference;
    Reference.Reserve(Local.Num());
    for (int32 Index = 0; Index != Local.Num(); ++Index)
    {
        const int32 Parent = Skeleton.GetParentIndex(Index);
        Reference.Add(Parent == INDEX_NONE ? Local[Index] : Local[Index] * Reference[Parent]);
    }

    const int32 Left = Skeleton.FindBoneIndex(TEXT("J_Bip_L_UpperArm"));
    const int32 Right = Skeleton.FindBoneIndex(TEXT("J_Bip_R_UpperArm"));
    if (Left == INDEX_NONE || Right == INDEX_NONE)
    {
        return false;
    }
    const FVector AcrossShoulders = Reference[Right].GetTranslation() - Reference[Left].GetTranslation();
    const FVector Side = AcrossShoulders.GetSafeNormal2D();
    if (Side.IsNearlyZero())
    {
        return false;
    }
    const FVector Forward = FVector::CrossProduct(Side, FVector::UpVector);
    const FFitBasis BodyBasis{Forward, Side, FVector::UpVector};
    const double BodyWidthScale = FMath::Clamp(AcrossShoulders.Size2D() / 37.4, 0.85, 1.20);

    Fits.Reserve(UE_ARRAY_COUNT(KeelguardGroups));
    for (const FKeelguardSourceGroup& Group : KeelguardGroups)
    {
        const FName Bone(Group.Bone);
        const int32 Index = Skeleton.FindBoneIndex(Bone);
        if (Index == INDEX_NONE)
        {
            return false;
        }
        FPlateFit Fit{Bone, Reference[Index], FVector(Group.OriginX, Group.OriginY, Group.OriginZ), {}, BodyBasis};
        const FStringView Name(Group.Name);
        if (Group.FitEndBone)
        {
            const int32 End = Skeleton.FindBoneIndex(FName(Group.FitEndBone));
            if (End == INDEX_NONE)
            {
                return false;
            }
            const FVector SourceSegment = FVector(Group.EndX, Group.EndY, Group.EndZ) - Fit.Origin;
            const FVector TargetSegment = Reference[End].GetTranslation() - Fit.BoneReference.GetTranslation();
            Fit.Source = LimbBasis(SourceSegment, FVector::ForwardVector);
            Fit.Target = LimbBasis(TargetSegment, Forward);
            if (Fit.Source.Z.IsNearlyZero() || Fit.Target.Z.IsNearlyZero())
            {
                return false;
            }
            Fit.Scale.X = TargetSegment.Size() / SourceSegment.Size();
            if (Name.EndsWith(TEXT("Shin")))
            {
                // Leave room for the wide Academy trouser cuffs and keep the knee pivot clear.
                Fit.Scale.Y = 1.14;
                Fit.Scale.Z = 1.36;
            }
        }
        else if (Name.EndsWith(TEXT("Boot")))
        {
            // Extend the foot shell over the existing shoe without lowering its sole.
            Fit.Scale.X = 1.20;
        }
        else if (Name == TEXT("Waist"))
        {
            // The practice coat is deeper and wider at the hips than the study liner.
            Fit.Scale.X = 1.55;
            Fit.Scale.Y = 1.28;
        }
        else
        {
            Fit.Scale.Y = BodyWidthScale;
        }
        Fits.Add(Fit);
    }
    return true;
}
}

URiverlightKeelguard::URiverlightKeelguard()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

URiverlightKeelguard* URiverlightKeelguard::AttachTo(ACharacter& Character, USkeletalMeshComponent& Body, bool bInitiallyWorn)
{
    if (Body.GetOwner() != &Character || !Body.IsRegistered() || !Body.IsVisible())
    {
        return nullptr;
    }
    if (auto* Existing = Character.FindComponentByClass<URiverlightKeelguard>())
    {
        if (Existing->Skin.Get() == &Body && Existing->IsShowing())
        {
            return Existing;
        }
        Existing->Detach();
    }
    auto* Armor = NewObject<URiverlightKeelguard>(&Character, NAME_None, RF_Transient);
    Character.AddInstanceComponent(Armor);
    Armor->bWorn = bInitiallyWorn;
    if (!Armor->BuildPlates(Character, Body))
    {
        UE_LOG(LogRiverlightKeelguard, Warning, TEXT("[RiverlightKeelguard] event=fit_failed pawn_id=%u map=%s"),
            Character.GetUniqueID(), *Character.GetWorld()->GetMapName());
        Armor->Detach();
        return nullptr;
    }
    Armor->RegisterComponent();
    Armor->AddTickPrerequisiteComponent(&Body);
    Armor->SetComponentTickEnabled(FParse::Param(FCommandLine::Get(), TEXT("RiverlightKeelguardTrace")));
    return Armor;
}

bool URiverlightKeelguard::BuildPlates(ACharacter& Character, USkeletalMeshComponent& Body)
{
    const USkeletalMesh* Mesh = Body.GetSkeletalMeshAsset();
    auto* BaseMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    TArray<FPlateFit> Fits;
    if (!Mesh || !BaseMaterial || !BuildReferenceFits(Mesh->GetRefSkeleton(), Fits))
    {
        return false;
    }

    UMaterialInstanceDynamic* Materials[UE_ARRAY_COUNT(KeelguardMaterials)];
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(KeelguardMaterials); ++Index)
    {
        const FKeelguardSourceMaterial& Palette = KeelguardMaterials[Index];
        auto* Material = UMaterialInstanceDynamic::Create(BaseMaterial, this);
        Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(Palette.Red, Palette.Green, Palette.Blue));
        Material->SetScalarParameterValue(TEXT("Roughness"), Palette.Roughness);
        Materials[Index] = Material;
    }

    Skin = &Body;
    TArray<FString> BoneNames;
    FBox BindBounds(ForceInit);
    for (int32 GroupIndex = 0; GroupIndex < UE_ARRAY_COUNT(KeelguardGroups); ++GroupIndex)
    {
        const FKeelguardSourceGroup& Group = KeelguardGroups[GroupIndex];
        const FPlateFit& Fit = Fits[GroupIndex];
        const FName Name(Group.Name);
        auto* Plate = &MountRiverlightArmorPanel(Character, Body, Name, Fit.Bone);
        Plates.Add(Plate);
        BoneNames.AddUnique(Fit.Bone.ToString());

        for (int32 Part = 0; Part < Group.NumSections; ++Part)
        {
            const FKeelguardSourceSection& Section = KeelguardSections[Group.FirstSection + Part];
            TArray<FVector> Positions, Normals;
            Positions.Reserve(Section.NumVertices);
            Normals.Reserve(Section.NumVertices);
            for (int32 Index = 0; Index < Section.NumVertices; ++Index)
            {
                const FKeelguardSourceVertex& Vertex = KeelguardVertices[Section.FirstVertex + Index];
                const FVector Offset = FVector(Vertex.X, Vertex.Y, Vertex.Z) - Fit.Origin;
                const FVector BindPoint = Fit.BoneReference.GetTranslation() + Fit.Target.Expand(Fit.Source.Project(Offset) * Fit.Scale);
                BindBounds += BindPoint;
                Positions.Add(Fit.BoneReference.InverseTransformPosition(BindPoint));
                const FVector SourceNormal(Vertex.NX, Vertex.NY, Vertex.NZ);
                const FVector BindNormal = Fit.Target.Expand(Fit.Source.Project(SourceNormal) / Fit.Scale);
                Normals.Add(Fit.BoneReference.InverseTransformVectorNoScale(BindNormal).GetSafeNormal());
            }
            TArray<int32> Triangles;
            Triangles.Reserve(Section.NumIndices);
            for (int32 Index = 0; Index < Section.NumIndices; ++Index)
            {
                Triangles.Add(KeelguardIndices[Section.FirstIndex + Index]);
            }
            Plate->CreateMeshSection_LinearColor(Part, Positions, Triangles, Normals, {}, {}, {}, false);
            Plate->SetMaterial(Part, Materials[Section.MaterialIndex]);
        }
        if (Name == TEXT("RightBreastplate"))
        {
            WearPanel = Plate;
            ApplyPanelVisibility();
        }
        else if (Name == TEXT("RightGauntlet"))
        {
            RightGauntlet = Plate;
        }
        else if (Name == TEXT("RightBoot"))
        {
            RightBoot = Plate;
        }
        Plate->RegisterComponent();
    }

    const FVector Size = BindBounds.GetSize();
    UE_LOG(LogRiverlightKeelguard, Display,
        TEXT("[RiverlightKeelguard] event=fit_ready pawn_id=%u map=%s worn=%d parts=%d visible_parts=%d panel_visible=%d ")
        TEXT("bones=%d vertices=%d triangles=%d sections=%d collision=none bounds_size_x_cm=%.3f bounds_size_y_cm=%.3f ")
        TEXT("bounds_size_z_cm=%.3f bone_names=%s"),
        Character.GetUniqueID(), *Character.GetWorld()->GetMapName(), bWorn, Plates.Num(), CountVisibleParts(),
        WearPanel && WearPanel->IsVisible(), BoneNames.Num(), UE_ARRAY_COUNT(KeelguardVertices),
        UE_ARRAY_COUNT(KeelguardIndices) / 3, UE_ARRAY_COUNT(KeelguardSections),
        Size.X, Size.Y, Size.Z, *FString::Join(BoneNames, TEXT(",")));
    return true;
}

void URiverlightKeelguard::Detach()
{
    if (AActor* Character = GetOwner())
    {
        if (Skin)
        {
            RemoveTickPrerequisiteComponent(Skin);
        }
        for (UProceduralMeshComponent* Plate : Plates)
        {
            if (IsValid(Plate))
            {
                Character->RemoveInstanceComponent(Plate);
                Plate->DestroyComponent();
            }
        }
        Plates.Reset();
        Skin = nullptr;
        WearPanel = RightGauntlet = RightBoot = nullptr;
        Character->RemoveInstanceComponent(this);
    }
    DestroyComponent();
}

void URiverlightKeelguard::SetWorn(bool bInWorn)
{
    if (bWorn == bInWorn)
    {
        return;
    }
    bWorn = bInWorn;
    ApplyPanelVisibility();
    UE_LOG(LogRiverlightKeelguard, Display, TEXT("[RiverlightKeelguard] event=state pawn_id=%u map=%s worn=%d panel_visible=%d"),
        GetOwner()->GetUniqueID(), *GetWorld()->GetMapName(), bWorn, WearPanel && WearPanel->IsVisible());
}

void URiverlightKeelguard::ApplyPanelVisibility()
{
    if (IsValid(WearPanel))
    {
        WearPanel->SetVisibility(!bWorn);
    }
}

bool URiverlightKeelguard::IsShowing() const
{
    // Seat transfer hides the whole actor while leaving its fitted equipment attached.
    return IsValid(Skin) && Skin->IsVisible() && Plates.Num() == UE_ARRAY_COUNT(KeelguardGroups);
}

void URiverlightKeelguard::SetLocalViewPresentation(bool bHideHead, bool bHideBody)
{
    for (int32 Index = 0; Index < Plates.Num(); ++Index)
    {
        Plates[Index]->SetOwnerNoSee((bHideHead || bHideBody) && !KeelguardGroups[Index].bVisibleInCloseView);
    }
}

int32 URiverlightKeelguard::CountVisibleParts() const
{
    int32 Count = 0;
    for (const UProceduralMeshComponent* Plate : Plates)
    {
        Count += static_cast<int32>(IsValid(Plate) && Plate->IsVisible() && !Plate->bOwnerNoSee);
    }
    return Count;
}

void URiverlightKeelguard::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    auto* Character = Cast<ACharacter>(GetOwner());
    if (!Character || Character->IsHidden() || !IsShowing() || !RightGauntlet || !RightBoot)
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now < NextPoseAt)
    {
        return;
    }
    NextPoseAt = Now + 0.20;
    double MaxError = 0.0;
    for (const UProceduralMeshComponent* Plate : Plates)
    {
        MaxError = FMath::Max(MaxError, FVector::Distance(Plate->GetComponentLocation(),
            Skin->GetSocketLocation(Plate->GetAttachSocketName())));
    }
    const FVector Arm = RightGauntlet->GetComponentLocation();
    const FVector Boot = RightBoot->GetComponentLocation();
    UE_LOG(LogRiverlightKeelguard, Display,
        TEXT("[RiverlightKeelguard] event=pose pawn_id=%u map=%s worn=%d grounded=%d visible_parts=%d ")
        TEXT("max_socket_error_cm=%.3f right_forearm_x_cm=%.3f right_forearm_y_cm=%.3f right_forearm_z_cm=%.3f ")
        TEXT("right_boot_x_cm=%.3f right_boot_y_cm=%.3f right_boot_z_cm=%.3f"),
        Character->GetUniqueID(), *GetWorld()->GetMapName(), bWorn, Character->GetCharacterMovement()->IsMovingOnGround(),
        CountVisibleParts(), MaxError, Arm.X, Arm.Y, Arm.Z, Boot.X, Boot.Y, Boot.Z);
}
