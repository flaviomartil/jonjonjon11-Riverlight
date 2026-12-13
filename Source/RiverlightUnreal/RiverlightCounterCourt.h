#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightCounterCourt.generated.h"

class UInstancedStaticMeshComponent;

UCLASS()
class ARiverlightCounterCourt : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightCounterCourt();

    void SetLessonVisible(bool bVisible);
    void SetStanceAnchors(FVector Student, FVector Tutor);
    void SetTelegraph(FVector Origin, FVector End, bool bVisible, double HeightCm = 0.0);

protected:
    virtual void BeginPlay() override;

private:
    void RebuildStances();
    void RebuildTelegraph();
    void UpdateVisibility();

    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> StudentMarks;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> TutorMarks;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> AttackLane;

    FVector StudentAnchor = FVector(-120, 0, 0);
    FVector TutorAnchor = FVector(80, 0, 0);
    FVector LaneOrigin = FVector::ZeroVector;
    FVector LaneEnd = FVector::ZeroVector;
    bool bLessonVisible = false;
    bool bTelegraphVisible = false;
};
