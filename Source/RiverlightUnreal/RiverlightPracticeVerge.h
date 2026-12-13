#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightPracticeVerge.generated.h"

class ACharacter;
class UProceduralMeshComponent;

UCLASS(NotBlueprintable)
class ARiverlightPracticeVerge : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightPracticeVerge();
    virtual void Tick(float DeltaSeconds) override;
    void BindPilot(ACharacter& Character);
    void ResetBend();

protected:
    virtual void BeginPlay() override;

private:
    struct FMeshSection
    {
        TArray<FVector> RestPositions;
        TArray<FVector> RestNormals;
        TArray<FVector> BentPositions;
        TArray<FVector> BentNormals;
        TArray<int32> Triangles;

        void AddTriangle(const FVector& A, const FVector& B, const FVector& C);
        void AddFace(const FVector& A, const FVector& B, const FVector& C, const FVector& D);
    };

    struct FClump
    {
        FVector Root;
        double Height;
        int32 FirstVertex[3]{};
        int32 LastVertex[3]{};
        FVector2D Bend = FVector2D::ZeroVector;
        FVector2D BendVelocity = FVector2D::ZeroVector;
        FVector2D PublishedBend = FVector2D::ZeroVector;
        double PublishedTipDisplacementCm = 0.0;
    };

    void BuildVerge();
    void PublishBend();
    void LogBend(const TCHAR* Event, const ACharacter& Character, double AngleDeg, double DistanceCm,
        double CapsuleRadiusCm, double SpeedCm, double TipDisplacementCm) const;

    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Plants;
    TWeakObjectPtr<ACharacter> Pilot;
    TArray<FClump> Clumps;
    FMeshSection LeafSections[3];
    FVector LastCapsuleCenter = FVector::ZeroVector;
    double PeakAngleDeg = 0.0;
    bool bBendEpisode = false;
};
