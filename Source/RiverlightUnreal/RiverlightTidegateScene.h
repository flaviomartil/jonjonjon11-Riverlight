#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightTidegateScene.generated.h"

struct FRiverlightHarborView;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS()
class ARiverlightTidegateScene : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightTidegateScene();
    virtual void Tick(float DeltaSeconds) override;

    void SetWater(double UpM, double DownM, double FlowM3S);
    bool BreakGate();
    void RestoreGate(bool bBraced);
    bool HasIntactGate(bool bBraced) const;
    bool HasDebrisSettled() const { return bDebrisSettled; }
    bool BuildInspectionWalk(bool bShared = false);
    void ReadBrokenPanels(TArray<FTransform>& OutPanels) const;
    void ApplyHarborPreview(const FRiverlightHarborView& View);
    void SetInspectionWalkOpen(bool bOpen);

protected:
    virtual void BeginPlay() override;

private:
    void InitializeGeometry();
    void BuildBasin();
    void BuildGate();
    void BuildWater();
    void Paint(UStaticMeshComponent& Part, const TCHAR* Color, float Roughness);
    UStaticMeshComponent* Shape(const TCHAR* Name, UStaticMesh* Mesh, const FVector& At, const FVector& Size,
        const TCHAR* Color, bool bMovable = false, const FRotator& Rotation = FRotator::ZeroRotator);
    void AddBasinCollision(const TCHAR* Name, const FVector& At, const FVector& Extent, bool bBlocksPawn);
    void AddSign(const TCHAR* Name, const FText& Label, const FVector& At, float Size, const FColor& Color,
        const FRotator& Rotation);
    void DrawWater();
    void DrawFlow();
    void ReadDebris(float DeltaSeconds);
    void UpdateTickState();

    UFUNCTION() void OnPanelHit(UPrimitiveComponent* Panel, AActor* OtherActor, UPrimitiveComponent* OtherComponent,
        FVector NormalImpulse, const FHitResult& Hit);

    UPROPERTY() TObjectPtr<UStaticMesh> Cube;
    UPROPERTY() TObjectPtr<UStaticMesh> Sphere;
    UPROPERTY() TObjectPtr<UMaterialInterface> SurfaceMaterial;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Panels;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Braces;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> WaterVolumes;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> WaterSurfaces;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Foam;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Spill;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> InspectionGate;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> InspectionSignal;

    TArray<FTransform> AnchoredPanels;
    TArray<int32> PanelContacts;
    double UpDepthCm = 0.0;
    double DownDepthCm = 0.0;
    double Flow = 0.0;
    double DebrisSeconds = 0.0;
    double NextDebrisSample = 0.0;
    double SlowSeconds = 0.0;
    double PeakSpeed = 0.0;
    bool bSceneReady = false;
    bool bSharedPreview = false;
    bool bInspectionOpen = false;
    bool bGateBraced = false;
    bool bGateBroken = false;
    bool bDebrisSettled = false;
    bool bContainmentFault = false;
};
