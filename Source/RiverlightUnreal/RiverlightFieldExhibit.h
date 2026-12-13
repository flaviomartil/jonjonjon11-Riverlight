#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightFieldExhibit.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMeshComponent;
class UTextRenderComponent;

UCLASS()
class RIVERLIGHTUNREAL_API ARiverlightFieldExhibit : public AActor
{
	GENERATED_BODY()

public:
	ARiverlightFieldExhibit();
	void SetRevealed(bool bReveal);
	void OffsetNegative(float DeltaCentimeters);
	FString GetProbeReadout() const;
	double GetProbeMagnitude() const;
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	FVector SampleField(const FVector& SampleCentimeters) const;
	void RebuildDisplay();

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> PositiveCharge;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> NegativeCharge;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Probe;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> FieldSegments;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> DirectionMarkers;
	UPROPERTY()
	TObjectPtr<UTextRenderComponent> PositiveSign;
	UPROPERTY()
	TObjectPtr<UTextRenderComponent> NegativeSign;
	UPROPERTY()
	TObjectPtr<UTextRenderComponent> ProbeLabel;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> ShapeMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> EmissiveMaterial;

	FVector NegativePosition = FVector::ZeroVector;
	bool bRevealed = false;
};
