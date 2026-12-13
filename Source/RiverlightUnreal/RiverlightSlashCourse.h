#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightSlashCourse.generated.h"

class ARiverlightRuinGate;
class UBoxComponent;
class UStaticMeshComponent;

UCLASS(NotBlueprintable)
class ARiverlightSlashCourse : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightSlashCourse();

    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

    FVector GetAimPoint() const;
    bool IsCoverRaised() const { return bCoverRaised; }

    const TCHAR* ApplySlashContact(const FHitResult& Hit, const FVector& CenterAtHit, const FVector& Forward,
        const FVector& SpanAxis, double HalfSpanCm, uint32 AttackId);
    void ToggleCover();
    void ResetCourse();

protected:
    virtual void BeginPlay() override;

private:
    void SetCoverRaised(bool bRaised);
    bool PawnOccupies(const FVector& LocalCenter, const FVector& HalfExtent) const;
    void ObserveCrossing();
    void MarkStone(const FHitResult& Hit, const FVector& SpanAxis, double HalfSpanCm);

    UPROPERTY(Transient) TObjectPtr<ARiverlightRuinGate> Gate;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Cover;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> CoverFace;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> CoverAccent;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Score;
    double SillDrop = 0.0;
    double OpenAge = 0.0;
    FVector LastPilotPosition = FVector::ZeroVector;
    bool bCoverRaised = false;
    bool bRetractionComplete = false;
    bool bSawApproach = false;
    bool bCrossed = false;
};
