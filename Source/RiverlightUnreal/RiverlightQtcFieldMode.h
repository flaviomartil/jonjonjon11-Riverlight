#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "RiverlightQtcFieldMode.generated.h"

class UMaterialInterface;
class UProceduralMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTextRenderComponent;
class UTextureRenderTarget2D;

enum class ERiverlightFieldModel : uint8
{
    Sweep,
    Hydrogen1s,
    Hydrogen2pz,
    DistanceAtlas
};

UCLASS()
class ARiverlightQtcFieldMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ARiverlightQtcFieldMode();
    virtual void StartPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

    bool IsSweeping() const { return bSweeping; }
    bool IsInteracting() const { return bInteracting; }
    bool IsFieldReady() const { return Offsets != nullptr; }
    int32 GetResetCount() const { return ResetCount; }
    int32 GetSweepCount() const { return SweepCount; }
    ERiverlightFieldModel GetModel() const { return Model; }
    bool HasHydrogenModels() const { return HydrogenMaterial != nullptr; }
    int32 GetAtlasIndex() const { return AtlasIndex; }

private:
    void BuildStudio();
    void BuildParticles();
    void BuildHydrogenSamples();
    void CycleModel();
    void ToggleAtlas();
    void BuildAtlas();
    void VerifyFixture();
    void ReadField(const TCHAR* Event);
    void ResetField();
    void ToggleInteraction();
    void ReturnToRuin();
    void CaptureStill();
    bool GetSweepPoint(const APlayerController& Player, FVector3f& Point) const;
    UStaticMeshComponent* AddStudioMesh(UStaticMesh* Mesh, FName Name, const FVector& Location,
        const FVector& Size, const FLinearColor& Color, bool bBlocking = false);

    UPROPERTY() TObjectPtr<UMaterialInterface> ParticleMaterial;
    UPROPERTY() TObjectPtr<UMaterialInterface> HydrogenMaterial;
    UPROPERTY() TObjectPtr<UMaterialInterface> StudioMaterial;
    UPROPERTY() TObjectPtr<UStaticMesh> Cube;
    UPROPERTY() TObjectPtr<UStaticMesh> Sphere;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Particles;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> HydrogenSamples;
    UPROPERTY() TArray<TObjectPtr<UTextRenderComponent>> AtlasLabels;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Pointer;
    UPROPERTY() TObjectPtr<UTextureRenderTarget2D> Offsets;
    UPROPERTY() TObjectPtr<UTextureRenderTarget2D> FixtureOffsets;

    TArray<FVector3f> RestPositions;
    FVector3f PreviousPoint = FVector3f::ZeroVector;
    float AccumulatedTime = 0.0f;
    int32 ResetCount = 0;
    int32 SweepCount = 0;
    int32 AtlasIndex = 0;
    ERiverlightFieldModel Model = ERiverlightFieldModel::Sweep;
    bool bInteracting = false;
    bool bSweeping = false;
    bool bHasPreviousPoint = false;
    bool bVerify = false;
};

UCLASS()
class ARiverlightQtcFieldHud : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
};
