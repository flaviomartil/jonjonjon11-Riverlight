#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightSkyCourtScene.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;
class UWorld;

UCLASS(NotBlueprintable)
class ARiverlightSkyCourtWind : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightSkyCourtWind();
    void SetAppearance(UStaticMesh& Sphere, UMaterialInterface& Material);
    virtual void Tick(float DeltaSeconds) override;

private:
    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> Flecks;

    double WindAge = 0.0;
};

void BuildRiverlightSkyCourt(UWorld& World);
