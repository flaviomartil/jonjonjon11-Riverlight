#include "RiverlightAcademyView.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "RiverlightDojoFighter.h"
#include "RiverlightSimulatedXR.h"
#include "RiverlightTrackedXR.h"
#include "RiverlightVRoidAppearance.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightAcademyView, Log, All);

URiverlightAcademyView::URiverlightAcademyView()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void URiverlightAcademyView::Initialize(ARiverlightDojoFighter& Fighter, bool bEnableTrackedHands, bool bRequestHeadset)
{
    bTrackedHands = bEnableTrackedHands || bRequestHeadset;
    Head = NewObject<UCameraComponent>(&Fighter, TEXT("AcademyHeadCamera"), RF_Transient);
    Fighter.AddInstanceComponent(Head);
    Head->SetupAttachment(Fighter.GetRootComponent());
    Head->SetAutoActivate(false);
    Head->bUsePawnControlRotation = false;
    Head->bLockToHmd = false;
    Head->RegisterComponent();

    SimulatedRig = NewObject<URiverlightSimulatedXR>(&Fighter, TEXT("AcademySimulatedXR"), RF_Transient);
    Fighter.AddInstanceComponent(SimulatedRig);
    SimulatedRig->RegisterComponent();
    if (!SimulatedRig->Initialize(*Head))
    {
        SimulatedRig->DestroyComponent();
        SimulatedRig = nullptr;
    }
    if (SimulatedRig)
    {
        AddTickPrerequisiteComponent(SimulatedRig);
    }
    if (bRequestHeadset)
    {
        TrackedRig = NewObject<URiverlightTrackedXR>(&Fighter, TEXT("AcademyTrackedXR"), RF_Transient);
        Fighter.AddInstanceComponent(TrackedRig);
        TrackedRig->RegisterComponent();
        if (TrackedRig->Initialize())
        {
            AddTickPrerequisiteComponent(TrackedRig);
        }
        else
        {
            TrackedRig->DestroyComponent();
            TrackedRig = nullptr;
        }
    }
    PoseSampleUntil = GetWorld()->GetTimeSeconds() + 30.0;
    SetComponentTickEnabled(true);
    LogView(TEXT("mode"), FString::Printf(TEXT("simulator_available=%d tracked_hands=%d headset_requested=%d"),
        IsValid(SimulatedRig), bTrackedHands, bRequestHeadset));
}

void URiverlightAcademyView::CycleMode()
{
    if (IsStandingXR())
    {
        return;
    }
    Mode = Mode == EViewMode::Third ? EViewMode::First
        : Mode == EViewMode::First && SimulatedRig ? EViewMode::SimulatedXR : EViewMode::Third;
    ResetSimulatedInput();
    ApplyLocalViewPresentation();
    Head->SetFieldOfView(IsSimulatedXR() ? 88.f : 94.f);
    PoseSampleUntil = GetWorld()->GetTimeSeconds() + 30.0;
    SetComponentTickEnabled(true);
    NextPoseAt = 0.0;
    if (Mode != EViewMode::Third)
    {
        UpdateHeadTransform();
    }
    LogView(TEXT("mode"));
}

void URiverlightAcademyView::ApplyLocalViewPresentation()
{
    auto& Fighter = *CastChecked<ARiverlightDojoFighter>(GetOwner());
    const bool bClose = Mode != EViewMode::Third || IsStandingXR();
    if (SimulatedRig)
    {
        SimulatedRig->SetRigVisible(IsSimulatedXR());
    }
    Fighter.GetMesh()->SetOwnerNoSee(bClose);
    for (USceneComponent* Child : Fighter.GetMesh()->GetAttachChildren())
    {
        if (auto* Primitive = Cast<UPrimitiveComponent>(Child))
        {
            Primitive->SetOwnerNoSee(bClose);
        }
    }
    if (auto* Ironreed = Fighter.IronreedAppearance.Get())
    {
        Ironreed->SetLocalViewPresentation(bClose, IsSimulatedXR() || IsStandingXR());
    }
}

bool URiverlightAcademyView::TryGetCloseView(float DeltaSeconds, FMinimalViewInfo& OutView)
{
    if (TrackedRig && TrackedRig->TryGetCameraView(DeltaSeconds, OutView))
    {
        return true;
    }
    if (Mode == EViewMode::Third)
    {
        return false;
    }
    UpdateHeadTransform();
    Head->GetCameraView(DeltaSeconds, OutView);
    return true;
}

bool URiverlightAcademyView::ApplySimulatedLook(float Yaw, float Pitch)
{
    if (IsStandingXR())
    {
        return true;
    }
    if (!IsSimulatedXR())
    {
        return false;
    }
    SimulatedLook.Yaw = FMath::Clamp(SimulatedLook.Yaw + Yaw, -75.0, 75.0);
    SimulatedLook.Pitch = FMath::Clamp(SimulatedLook.Pitch + Pitch, -62.0, 62.0);
    return true;
}

void URiverlightAcademyView::SetSimulatedHand(bool bRight, bool bHeld)
{
    if (IsSimulatedXR() && SimulatedRig)
    {
        SimulatedRig->SetHandHeld(bRight, bHeld);
    }
}

void URiverlightAcademyView::ResetSimulatedInput()
{
    SimulatedLook = FRotator::ZeroRotator;
    ResetTrackedHands();
    if (SimulatedRig)
    {
        SimulatedRig->SetHandHeld(false, false);
        SimulatedRig->SetHandHeld(true, false);
    }
}

bool URiverlightAcademyView::IsSimulatedXR() const
{
    return Mode == EViewMode::SimulatedXR && !IsStandingXR();
}

bool URiverlightAcademyView::IsStandingXR() const
{
    return TrackedRig && (TrackedRig->IsActive() || TrackedRig->ShouldHoldStandingInput());
}

FString URiverlightAcademyView::GetHeadsetStatus() const
{
    return TrackedRig ? TrackedRig->GetStatus() : FString();
}

bool URiverlightAcademyView::StepIntoHandRange()
{
    if (!UsesSimulatedStrikeInput() && !(TrackedRig && TrackedRig->IsActive()))
    {
        return false;
    }
    if (CastChecked<ARiverlightDojoFighter>(GetOwner())->TryStepIntoTrackedHandRange())
    {
        ResetTrackedHands();
        return true;
    }
    return false;
}

const TCHAR* URiverlightAcademyView::GetModeTag() const
{
    if (IsStandingXR())
    {
        return TEXT("openxr");
    }
    switch (Mode)
    {
        case EViewMode::First: return TEXT("first");
        case EViewMode::SimulatedXR: return TEXT("simulated_xr");
        default: return TEXT("third");
    }
}

const TCHAR* URiverlightAcademyView::GetLabel() const
{
    if (IsStandingXR())
    {
        return TEXT("OpenXR standing");
    }
    switch (Mode)
    {
        case EViewMode::First: return TEXT("First person");
        case EViewMode::SimulatedXR: return TEXT("Simulated VR");
        default: return TEXT("Third person");
    }
}

void URiverlightAcademyView::UpdateHeadTransform()
{
    const auto& Fighter = *CastChecked<ARiverlightDojoFighter>(GetOwner());
    FRotator Control = Fighter.GetControlRotation();
    Control.Roll = 0.0;
    FRotator Look = Control;
    if (IsSimulatedXR())
    {
        Look.Yaw += SimulatedLook.Yaw;
        Look.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Control.Pitch) + SimulatedLook.Pitch, -78.0, 78.0);
    }
    const double EyeAboveCenter = Fighter.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 23.0;
    const FVector From = Fighter.GetActorLocation() + FVector::UpVector * EyeAboveCenter;
    const FVector Desired = From + FRotator(0.0, Control.Yaw, 0.0).Vector() * 16.0;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(AcademyHeadCamera), false, &Fighter);
    FHitResult Hit;
    Head->SetWorldLocationAndRotation(GetWorld()->SweepSingleByChannel(Hit, From, Desired, FQuat::Identity,
        ECC_Camera, FCollisionShape::MakeSphere(6.0), Query) ? Hit.Location : Desired, Look);
}

void URiverlightAcademyView::ResetTrackedHands()
{
    HandStrikes[0].Reset();
    HandStrikes[1].Reset();
}

void URiverlightAcademyView::SampleTrackedHands(float DeltaSeconds)
{
    if (!bTrackedHands)
    {
        return;
    }
    const bool bReal = TrackedRig && TrackedRig->IsActive();
    FTransform Frame;
    if (bReal)
    {
        if (!TrackedRig->TryGetTrackingOriginTransform(Frame))
        {
            ResetTrackedHands();
            return;
        }
    }
    else if (IsSimulatedXR() && SimulatedRig)
    {
        UpdateHeadTransform();
        Frame = Head->GetComponentTransform();
    }
    else
    {
        ResetTrackedHands();
        return;
    }

    auto& Fighter = *CastChecked<ARiverlightDojoFighter>(GetOwner());
    // Real grips use a common stationary floor frame. The simulated grips use their scripted head parent.
    const FVector Forward = bReal ? Frame.InverseTransformVectorNoScale(Fighter.GetActorForwardVector()) : FVector::ForwardVector;
    for (int32 Index = 0; Index < 2; ++Index)
    {
        const bool bRight = Index == 1;
        FTransform Grip;
        const bool bValid = bReal ? TrackedRig->TryGetHandTransform(bRight, Grip) : SimulatedRig->TryGetHandTransform(bRight, Grip);
        auto& Strike = HandStrikes[Index];
        if (!bValid)
        {
            Strike.Reset();
            continue;
        }

        FVector From;
        FVector To;
        double SpeedCmS = 0.0;
        if (Strike.Sample(Grip, Frame, DeltaSeconds, From, To, SpeedCmS, Forward)
            && Fighter.TryTrackedHandStrike(From, To, SpeedCmS, bRight, bReal ? TEXT("openxr") : TEXT("simulated")))
        {
            Strike.Consume();
        }
    }
}

void URiverlightAcademyView::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaTime, TickType, TickFunction);
    const bool bStanding = IsStandingXR();
    if (bAppliedStandingView != bStanding)
    {
        bAppliedStandingView = bStanding;
        ResetSimulatedInput();
        ApplyLocalViewPresentation();
        auto& Fighter = *CastChecked<ARiverlightDojoFighter>(GetOwner());
        Fighter.ClearDojoMovement();
        Fighter.GetCharacterMovement()->StopMovementImmediately();
        LogView(TEXT("mode"));
    }
    SampleTrackedHands(DeltaTime);
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now >= PoseSampleUntil)
    {
        if (!TrackedRig && !UsesSimulatedStrikeInput())
        {
            SetComponentTickEnabled(false);
        }
        return;
    }
    if (Now < NextPoseAt)
    {
        return;
    }

    NextPoseAt = Now + 0.075;
    const auto& Fighter = *CastChecked<ARiverlightDojoFighter>(GetOwner());
    const UCameraComponent* ActiveCamera = Fighter.Camera.Get();
    if (Mode != EViewMode::Third)
    {
        UpdateHeadTransform();
        ActiveCamera = Head.Get();
    }
    const FVector HeadPosition = ActiveCamera->GetComponentLocation();
    const FRotator Gaze = ActiveCamera->GetComponentRotation();
    const FRotator Control = Fighter.GetControlRotation();
    FTransform Left;
    FTransform Right;
    const bool bVisibleHands = IsSimulatedXR() && SimulatedRig
        && SimulatedRig->TryGetHandTransform(false, Left) && SimulatedRig->TryGetHandTransform(true, Right);
    const FVector LeftLocal = bVisibleHands ? Head->GetComponentTransform().InverseTransformPosition(Left.GetLocation()) : FVector::ZeroVector;
    const FVector RightLocal = bVisibleHands ? Head->GetComponentTransform().InverseTransformPosition(Right.GetLocation()) : FVector::ZeroVector;
    LogView(TEXT("pose"), FString::Printf(
        TEXT("head_x_cm=%.3f head_y_cm=%.3f head_z_cm=%.3f head_yaw_deg=%.3f head_pitch_deg=%.3f head_roll_deg=%.3f ")
        TEXT("control_yaw_deg=%.3f control_pitch_deg=%.3f actor_yaw_deg=%.3f hands=%d ")
        TEXT("left_forward_cm=%.3f left_side_cm=%.3f left_height_cm=%.3f right_forward_cm=%.3f right_side_cm=%.3f right_height_cm=%.3f"),
        HeadPosition.X, HeadPosition.Y, HeadPosition.Z, Gaze.Yaw, Gaze.Pitch, Gaze.Roll, Control.Yaw, Control.Pitch,
        Fighter.GetActorRotation().Yaw, bVisibleHands, LeftLocal.X, LeftLocal.Y, LeftLocal.Z, RightLocal.X, RightLocal.Y, RightLocal.Z));
}

void URiverlightAcademyView::LogContact(const TCHAR* Move, int32 Damage, bool bBlocked) const
{
    const FString MoveTag = FString(Move).Replace(TEXT(" "), TEXT("_"));
    LogView(TEXT("contact"), FString::Printf(TEXT("move=%s damage=%d blocked=%d"), *MoveTag, Damage, bBlocked));
}

void URiverlightAcademyView::LogView(const TCHAR* Event, const FString& Details) const
{
    const auto& Fighter = *CastChecked<ARiverlightDojoFighter>(GetOwner());
    const auto* Rival = Fighter.Opponent.Get();
    const auto* Capsule = Fighter.GetCapsuleComponent();
    const FVector Location = Fighter.GetActorLocation();
    UE_LOG(LogRiverlightAcademyView, Display,
        TEXT("[RiverlightAcademyView] event=%s view=%s pawn_id=%u rival_id=%u player_hp=%d rival_hp=%d ")
        TEXT("player_x_cm=%.3f player_y_cm=%.3f player_z_cm=%.3f capsule_radius_cm=%.3f capsule_half_cm=%.3f %s"),
        Event, GetModeTag(), Fighter.GetUniqueID(), Rival ? Rival->GetUniqueID() : 0, Fighter.GetHealth(),
        Rival ? Rival->GetHealth() : 0, Location.X, Location.Y, Location.Z,
        Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight(), *Details);
}
