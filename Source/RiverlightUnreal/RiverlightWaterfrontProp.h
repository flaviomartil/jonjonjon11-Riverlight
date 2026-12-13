#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightWaterfrontProp.generated.h"

class ARiverlightDojoFighter;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS(NotBlueprintable, Transient)
class ARiverlightWaterfrontProp : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightWaterfrontProp();

    void AddPiece(UStaticMesh& Mesh, UMaterialInterface* Material, const FVector& Offset, const FVector& Size);
    bool BreakFromThrow(const ARiverlightDojoFighter& Thrower, const ARiverlightDojoFighter& Receiver,
        const FVector& Flight, const FHitResult& Contact);
    bool IsBroken() const { return bBroken; }

private:
    UPROPERTY()
    TArray<TObjectPtr<UStaticMeshComponent>> Pieces;
    bool bBroken = false;
};
