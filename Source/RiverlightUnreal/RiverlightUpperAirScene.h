#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightUpperAirScene.generated.h"

class UWorld;
class UMaterialInterface;
class USceneComponent;
class UTextRenderComponent;

UCLASS(NotBlueprintable)
class ARiverlightUpperAirVista : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightUpperAirVista();
    void Build(UMaterialInterface& Emissive);
    virtual void Tick(float DeltaSeconds) override;

private:
    UPROPERTY()
    TObjectPtr<USceneComponent> Planet;

    UPROPERTY()
    TObjectPtr<USceneComponent> Stars;

    UPROPERTY()
    TObjectPtr<UTextRenderComponent> WestGateText;

    UPROPERTY()
    TObjectPtr<UTextRenderComponent> EastGateText;
};

void BuildRiverlightUpperAirScene(UWorld& World);
