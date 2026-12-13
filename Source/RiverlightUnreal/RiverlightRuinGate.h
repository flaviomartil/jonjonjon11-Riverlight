#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightRuinGate.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UPointLightComponent;
class UProceduralMeshComponent;

UCLASS()
class ARiverlightRuinGate : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightRuinGate();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    bool Cut(const FVector& PlaneOrigin, const FVector& PlaneNormal, const FVector& Contact,
        const FVector& SeamStart, const FVector& SeamEnd);
    void ResetGate();
    bool IsCut() const { return Detached != nullptr; }

private:
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Stone;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Detached;
    UPROPERTY() TObjectPtr<UMaterialInterface> CutMaterial;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> SparkMesh;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Inlays;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> DetachedInlays;
    UPROPERTY() TObjectPtr<UPointLightComponent> ReleaseLight;

    TArray<FTransform> Sparks;
    TArray<FVector> Velocities;
    FVector UpperInitial = FVector::ZeroVector;
    float ReleaseAge = -1.0f;
    bool bSettledLogged = false;
    void BuildIntactStone();
    void BuildFrontInlays();
    void SplitInlays(const FVector& PlaneOrigin, const FVector& RetainBaseNormal);
    void StartRelease(const FVector& Contact, const FVector& SeamStart, const FVector& SeamEnd);
};
