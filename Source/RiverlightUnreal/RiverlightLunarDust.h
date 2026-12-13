#pragma once

#include "Components/ActorComponent.h"
#include "RiverlightLunarDust.generated.h"

class ACharacter;
class UInstancedStaticMeshComponent;

UCLASS()
class URiverlightLunarDust : public UActorComponent
{
    GENERATED_BODY()

public:
    URiverlightLunarDust();
    void SetPilot(ACharacter* Character);
    void GroundImpact(ACharacter& LocalPilot, const FVector& Direction, bool bHeavy);

private:
    struct FGrain
    {
        FVector Position = FVector::ZeroVector;
        FVector Velocity = FVector::ZeroVector;
        FRotator Rotation = FRotator::ZeroRotator;
        float Age = 0.f;
        float Life = 0.f;
        float Size = 0.f;
        float Alpha = 0.f;
        bool bFleck = false;
        bool bSettled = false;
    };

    static constexpr int32 Capacity = 24;
    enum class ESpray : uint8 { Step, Landing, Strike };
    bool CanEmit() const;
    bool IsRegolith(const FHitResult& Hit) const;
    bool TraceSurface(const FVector& Start, const FVector& End, FHitResult& Hit) const;
    void Emit(const FVector& WorldPoint, const FVector& Direction, ESpray Kind, float Strength);
    void Clear();
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* Tick) override;

    UFUNCTION()
    void OnLanded(const FHitResult& Hit);
    UFUNCTION()
    void OnMovement(float DeltaTime, FVector OldLocation, FVector OldVelocity);

    UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Batch;
    TWeakObjectPtr<ACharacter> Pilot;
    FGrain Grains[Capacity];
    UPROPERTY(EditAnywhere, Category="Regolith", meta=(ClampMin="25", ClampMax="150"))
    float StepSpacingCm = 62.f;
    FVector PreviousLocation = FVector::ZeroVector;
    double WalkedCm = 0.0;
    double ReadyAt = 0.0;
    double NextImpactAt = 0.0;
    bool bLeftStep = false;
    bool bGroundedLastUpdate = false;
};
