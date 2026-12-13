#include "RiverlightSimulatedXR.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
constexpr float HandResponsePerSecond = 11.0f;

void AddControllerPart(AActor& Owner, USceneComponent& Grip, UStaticMesh& Asset, UMaterialInterface& Material,
    const FLinearColor& Color, const FTransform& LocalTransform)
{
    auto* Part = NewObject<UStaticMeshComponent>(&Owner, NAME_None, RF_Transient);
    Owner.AddInstanceComponent(Part);
    Part->SetupAttachment(&Grip);
    Part->SetRelativeTransform(LocalTransform);
    Part->SetStaticMesh(&Asset);
    Part->SetCollisionProfileName(TEXT("NoCollision"));
    Part->SetGenerateOverlapEvents(false);
    Part->SetCanEverAffectNavigation(false);
    Part->SetCastShadow(false);
    Part->SetVisibility(false);
    if (auto* Tint = UMaterialInstanceDynamic::Create(&Material, Part))
    {
        Tint->SetVectorParameterValue(TEXT("Color"), Color);
        Tint->SetScalarParameterValue(TEXT("Roughness"), 0.70f);
        Part->SetMaterial(0, Tint);
    }
    Part->RegisterComponent();
}

USceneComponent* AddController(AActor& Owner, USceneComponent& TrackingRoot, UStaticMesh& Cylinder, UStaticMesh& Sphere,
    UMaterialInterface& Material, bool bRight)
{
    auto* Grip = NewObject<USceneComponent>(&Owner, NAME_None, RF_Transient);
    Owner.AddInstanceComponent(Grip);
    Grip->SetupAttachment(&TrackingRoot);
    Grip->SetVisibility(false);
    Grip->RegisterComponent();

    const FLinearColor Housing = FLinearColor::FromSRGBColor(FColor(43, 53, 61));
    const FLinearColor Accent = FLinearColor::FromSRGBColor(bRight ? FColor(224, 165, 78) : FColor(84, 196, 207));
    const FLinearColor ThumbPad = FLinearColor::FromSRGBColor(FColor(100, 109, 118));
    AddControllerPart(Owner, *Grip, Cylinder, Material, Housing,
        FTransform(FRotator(24, 0, 0), FVector(-0.9, 0, -1.5), FVector(0.039, 0.044, 0.109)));
    AddControllerPart(Owner, *Grip, Sphere, Material, Accent,
        FTransform(FRotator::ZeroRotator, FVector(1.8, 0, 3.5), FVector(0.088, 0.068, 0.046)));
    AddControllerPart(Owner, *Grip, Cylinder, Material, ThumbPad,
        FTransform(FRotator(12, 0, 0), FVector(0.6, 0, 5.4), FVector(0.038, 0.041, 0.012)));
    return Grip;
}

void PoseGrip(USceneComponent& Grip, double Side, double Extension)
{
    // Keep the modeled grip near the lower corners of the head view at 16:9.
    const FVector Rest(52, Side * 23, -17);
    const FVector Extended(74, Side * 28, -13);
    const FRotator RestRotation(0, Side * 8, Side * 5);
    const FRotator ExtendedRotation(8, Side * 16, Side * 14);
    Grip.SetRelativeLocationAndRotation(FMath::Lerp(Rest, Extended, Extension),
        FMath::Lerp(RestRotation, ExtendedRotation, Extension));
}

void DestroyController(USceneComponent* Grip)
{
    if (IsValid(Grip))
    {
        const auto Parts = Grip->GetAttachChildren();
        for (USceneComponent* Part : Parts)
        {
            if (IsValid(Part))
            {
                Part->DestroyComponent();
            }
        }
        Grip->DestroyComponent();
    }
}
}

URiverlightSimulatedXR::URiverlightSimulatedXR()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

bool URiverlightSimulatedXR::Initialize(USceneComponent& TrackingRoot)
{
    AActor* Owner = GetOwner();
    if (!IsValid(Owner) || TrackingRoot.GetOwner() != Owner || !TrackingRoot.IsRegistered())
    {
        return false;
    }
    if (LeftGrip || RightGrip)
    {
        return IsValid(LeftGrip) && IsValid(RightGrip)
            && LeftGrip->GetAttachParent() == &TrackingRoot && RightGrip->GetAttachParent() == &TrackingRoot;
    }

    auto* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    auto* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    auto* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Cylinder || !Sphere || !Material)
    {
        return false;
    }

    LeftGrip = AddController(*Owner, TrackingRoot, *Cylinder, *Sphere, *Material, false);
    RightGrip = AddController(*Owner, TrackingRoot, *Cylinder, *Sphere, *Material, true);
    ApplyHandPoses();
    return true;
}

void URiverlightSimulatedXR::SetRigVisible(bool bVisible)
{
    if (!IsValid(LeftGrip) || !IsValid(RightGrip))
    {
        return;
    }
    bRigVisible = bVisible;
    LeftGrip->SetVisibility(bVisible, true);
    RightGrip->SetVisibility(bVisible, true);
    if (!bVisible)
    {
        bLeftHeld = false;
        bRightHeld = false;
        LeftExtension = 0.0f;
        RightExtension = 0.0f;
        ApplyHandPoses();
    }
    SetComponentTickEnabled(bVisible);
}

void URiverlightSimulatedXR::SetHandHeld(bool bRight, bool bHeld)
{
    if (bRigVisible)
    {
        bool& bHandHeld = bRight ? bRightHeld : bLeftHeld;
        bHandHeld = bHeld;
    }
}

bool URiverlightSimulatedXR::TryGetHandTransform(bool bRight, FTransform& OutWorldTransform) const
{
    const auto* Grip = bRight ? RightGrip.Get() : LeftGrip.Get();
    if (!IsValid(Grip) || !Grip->IsRegistered())
    {
        return false;
    }
    OutWorldTransform = Grip->GetComponentTransform();
    return true;
}

void URiverlightSimulatedXR::TickComponent(float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaSeconds, TickType, TickFunction);
    LeftExtension = FMath::FInterpTo(LeftExtension, bLeftHeld ? 1.0f : 0.0f, DeltaSeconds, HandResponsePerSecond);
    RightExtension = FMath::FInterpTo(RightExtension, bRightHeld ? 1.0f : 0.0f, DeltaSeconds, HandResponsePerSecond);
    ApplyHandPoses();
}

void URiverlightSimulatedXR::ApplyHandPoses()
{
    if (IsValid(LeftGrip) && IsValid(RightGrip))
    {
        PoseGrip(*LeftGrip, -1.0, LeftExtension);
        PoseGrip(*RightGrip, 1.0, RightExtension);
    }
}

void URiverlightSimulatedXR::OnComponentDestroyed(bool bDestroyingHierarchy)
{
    if (!bDestroyingHierarchy)
    {
        DestroyController(LeftGrip);
        DestroyController(RightGrip);
    }
    LeftGrip = nullptr;
    RightGrip = nullptr;
    Super::OnComponentDestroyed(bDestroyingHierarchy);
}
