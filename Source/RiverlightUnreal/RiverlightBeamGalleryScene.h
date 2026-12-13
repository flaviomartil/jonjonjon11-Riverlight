#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightBeamGalleryScene.generated.h"

class UBoxComponent;
class ULineBatchComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UPrimitiveComponent;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS()
class ARiverlightBeamGalleryScene : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightBeamGalleryScene();

    bool IsReady() const { return bReady; }
    FVector GetEmitterLocation() const;
    UPrimitiveComponent* GetShutterCollider() const;
    UPrimitiveComponent* GetShieldCollider() const;
    UPrimitiveComponent* GetReceiverCollider() const;
    void SetShutterOpen(bool bOpen);
    void SetShieldFraction(double Fraction);
    void SetReceiverFraction(double Fraction);
    void DrawBeam(const FVector& Origin, const FVector& End, bool bHasHit);
    void HideBeam();
    bool GetDrawnSegment(FVector& Start, FVector& End) const;

protected:
    virtual void BeginPlay() override;

private:
    void BuildLane();
    void BuildEmitter();
    void BuildShutter();
    void BuildTargets();
    void BuildBeam();

    UStaticMeshComponent* Shape(const TCHAR* Name, UStaticMesh& Mesh, const FVector& Center, const FVector& Size,
        const TCHAR* Color, const FRotator& Rotation = FRotator::ZeroRotator, USceneComponent* Parent = nullptr,
        bool bMovable = false);
    UBoxComponent* TraceBox(const TCHAR* Name, USceneComponent& Parent, const FVector& Center, const FVector& HalfSize);
    void Sign(const TCHAR* Name, const FText& Label, const FVector& Center, float Size, const FColor& Color);

    UPROPERTY() TObjectPtr<UStaticMesh> Cube;
    UPROPERTY() TObjectPtr<UStaticMesh> Cylinder;
    UPROPERTY() TObjectPtr<UMaterialInterface> SurfaceMaterial;
    UPROPERTY() TMap<FName, TObjectPtr<UMaterialInstanceDynamic>> Paint;
    UPROPERTY() TObjectPtr<USceneComponent> ShutterSlide;
    UPROPERTY() TObjectPtr<UBoxComponent> ShutterCollider;
    UPROPERTY() TObjectPtr<UBoxComponent> ShieldCollider;
    UPROPERTY() TObjectPtr<UBoxComponent> ReceiverCollider;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> ShieldPanel;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> ShieldMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> ReceiverMaterial;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> ShieldGauge;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> ReceiverGauge;
    UPROPERTY() TObjectPtr<ULineBatchComponent> BeamRibbon;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Glint;
    UPROPERTY() TObjectPtr<UPointLightComponent> EndpointLight;
    bool bReady = false;
};
