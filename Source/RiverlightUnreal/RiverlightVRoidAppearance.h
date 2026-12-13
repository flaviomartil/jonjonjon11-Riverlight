#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Components/ActorComponent.h"
#include "RiverlightVRoidAppearance.generated.h"

class ACharacter;
class UIKRetargeter;
class URiverlightKeelguard;
class USceneComponent;
class USkeletalMeshComponent;
class UWorld;
enum class EVisibilityBasedAnimTickOption : uint8;
enum class ERiverlightVRoidCharacter : uint8 { Ironreed, AnyaSedge, NeriPike, CasualBlack, CasualTeal, Sunforge, Nightcurrent, Jadeguard };

UCLASS(Transient)
class URiverlightVRoidAnimInstance : public UAnimInstance
{
    GENERATED_BODY()

public:
    URiverlightVRoidAnimInstance();
    virtual void NativeInitializeAnimation() override;
    bool HasEvaluatedMotion();

protected:
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;
};

UCLASS(Transient)
class URiverlightVRoidAppearance : public UActorComponent
{
    GENERATED_BODY()

public:
    URiverlightVRoidAppearance();

    static URiverlightVRoidAppearance* AttachTo(ACharacter& Character,
        ERiverlightVRoidCharacter Appearance = ERiverlightVRoidCharacter::Ironreed);
    static const TCHAR* GetAppearanceSlug(ERiverlightVRoidCharacter Appearance);
    static bool IsKeelguardEnabled(const UWorld& World);
    static void ApplyKeelguardImpact(ACharacter& Character, const TCHAR* Source, int32 Damage, int32 Health);
    bool ApplyCourtyardUniform(uint8 JacketStyle, uint8 ShoeStyle);
    void Detach();
    bool IsShowing() const;
    void SetLocalViewPresentation(bool bHideHead, bool bHideBody);
    bool TryGetBoneLocation(FName Bone, FVector& Out) const;
    bool TryGetLedgePalms(FVector& Left, FVector& Right) const;
    bool TryGetLedgePalm(bool bLeft, FVector& Palm) const;
    void RecordPose(const TCHAR* Phase);

    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

private:
    friend class URiverlightVRoidAnimInstance;

    bool InitializeAppearance(ACharacter& Character);
    bool IsAnya() const { return Variant == ERiverlightVRoidCharacter::AnyaSedge; }
    const TCHAR* LogMarker() const;

    UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> SourceMesh;
    UPROPERTY(Transient) TObjectPtr<UIKRetargeter> Retargeter;
    UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Body;
    UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Face;
    UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Hair;
    UPROPERTY(Transient) TObjectPtr<URiverlightKeelguard> Keelguard;
    TArray<TWeakObjectPtr<USceneComponent>> HiddenWardrobe;
    ERiverlightVRoidCharacter Variant = ERiverlightVRoidCharacter::Ironreed;
    EVisibilityBasedAnimTickOption SavedSourceTickOption;
    double StartedAt = 0.0;
    double NextPoseSample = 0.0;
    bool bShowing = false;
    bool bSourceWasVisible = false;
};
