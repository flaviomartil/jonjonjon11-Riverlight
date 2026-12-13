#pragma once

#include "CoreMinimal.h"
#include "Containers/BitArray.h"
#include "ProceduralMeshComponent.h"
#include "RiverlightJacketCloth.generated.h"

class UMaterialInterface;

// Visual-only panel. Its seven top nodes follow its socket and the bounded loose edge has no body collisions.
UCLASS(NotBlueprintable, Transient)
class URiverlightJacketCloth : public UProceduralMeshComponent
{
    GENERATED_BODY()

public:
    explicit URiverlightJacketCloth(const FObjectInitializer& ObjectInitializer);
    void Configure(const FVector& TopLeft, const FVector& TopRight, const FVector& Down, const FVector& Outward,
        float LengthCm, UMaterialInterface& Cloth, UMaterialInterface& Lining, float WaistCurveCm = 0.0f, bool bRefit = false);
    void ApplyHeavyContact(const FVector& WorldPoint);
    void Restore();
    bool IsTorn() const { return bTorn; }

    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

private:
    struct FConstraint
    {
        int32 A;
        int32 B;
        double RestLength;
    };

    struct FEdge
    {
        int32 A;
        int32 B;
        int32 Interior;
        int32 Count = 1;
    };

    static constexpr int32 Columns = 7;
    static constexpr int32 Rows = 6;
    static constexpr int32 NodeCount = Columns * Rows;

    void MakeTopology();
    void ResetNodes();
    void TransferWorldInertia(const FTransform& CurrentFrame);
    void Step(const FVector& LocalGravity);
    void WriteMesh(bool bNewTopology);
    void LogState(const TCHAR* Event, const FString& Details = FString()) const;
    FString DescribeMotion() const;

    FVector WidthAxis = FVector::ZeroVector;
    FVector DownAxis = FVector::ZeroVector;
    FVector OutwardAxis = FVector::ZeroVector;
    FTransform LastFrame = FTransform::Identity;
    TArray<FVector> Rest;
    TArray<FVector> Positions;
    TArray<FVector> Previous;
    TBitArray<> ActiveNodes;
    TArray<FConstraint> Constraints;
    TArray<FEdge> TornEdges;
    TArray<int32> FrontTriangles;
    TArray<int32> BackTriangles;
    TArray<FVector> FrontNormals;
    TArray<FVector> BackPositions;
    TArray<FVector> BackNormals;
    TArray<FVector2D> FrontUV;
    TArray<FVector2D> BackUV;
    double TimePending = 0.0;
    double TracePending = 0.0;
    double PeakHemCm = 0.0;
    int32 SimulatedSteps = 0;
    bool bConfigured = false;
    bool bTorn = false;
    bool bSimulate = true;
    bool bTrace = false;
};
