#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightLunarPursuitTerrain.generated.h"

class ARiverlightDojoFighter;

namespace RiverlightLunarPursuitTerrain
{
inline constexpr double WestCm = 4000.0;
inline constexpr double SouthCm = -8250.0;
inline constexpr double CellLengthCm = 5000.0;
inline constexpr double CellWidthCm = 5500.0;
inline constexpr int32 ColumnCount = 4;
inline constexpr int32 RowCount = 3;
inline constexpr double EastCm = WestCm + ColumnCount * CellLengthCm;
inline constexpr double NorthCm = SouthCm + RowCount * CellWidthCm;

inline const FVector StartMark(3300.0, 350.0, 0.0);
inline const FVector Saddle(11750.0, 1550.0, 0.0);
inline const FVector Recovery(21300.0, 350.0, 240.0);

// Analytic ground profile in Moon-local centimeters. Gameplay contacts use the live mesh.
double HeightAt(double X, double Y);
}

UCLASS()
class ARiverlightLunarPursuitTerrain : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightLunarPursuitTerrain();

    void Initialize(const FVector& InMoonOrigin);
    void SetPilot(ARiverlightDojoFighter* NewPilot);
    virtual void Tick(float DeltaSeconds) override;

protected:
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    void RefreshCells();
    void ReleaseCells();

    UPROPERTY() TObjectPtr<ARiverlightDojoFighter> Pilot;
    UPROPERTY() TMap<int32, TObjectPtr<AActor>> ActiveCells;

    FVector MoonOrigin = FVector::ZeroVector;
    FIntPoint Entered = FIntPoint(INDEX_NONE, INDEX_NONE);
    bool bInitialized = false;
};
