#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightEarthSurveyScene.generated.h"

class UWorld;

namespace RiverlightEarthSurveyScene
{
    inline const FVector CraftBerth(-530, 650, 200);
}

void BuildRiverlightEarthSurveyScene(UWorld& World, bool bDistantBackdrop = false);
void BuildRiverlightLunarCrewEarthBerth(UWorld& World);

class APlayerController;
class UMaterialInterface;
class UProceduralMeshComponent;

UCLASS(NotBlueprintable, Transient)
class ARiverlightEarthSurveyVista : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightEarthSurveyVista();
    void EnableLimb(UMaterialInterface& Emissive, const FVector& Center, double Radius);
    virtual void Tick(float DeltaSeconds) override;

private:
    struct FLocalLimb
    {
        TWeakObjectPtr<APlayerController> Controller;
        UProceduralMeshComponent* Bands[3]{};
        FVector LastCamera = FVector::ZeroVector;
        bool bVisible = false;
        bool bLogged = false;
    };

    UPROPERTY()
    TObjectPtr<UMaterialInterface> LimbMaterial;

    TArray<FLocalLimb> LocalLimbs;
    FVector EarthCenter = FVector::ZeroVector;
    double EarthRadius = 0.0;
    bool bLogLimb = false;
};
