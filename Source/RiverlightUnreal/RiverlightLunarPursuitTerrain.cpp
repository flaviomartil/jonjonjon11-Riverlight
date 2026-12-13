#include "RiverlightLunarPursuitTerrain.h"

#include "RiverlightDojoFighter.h"
#include "RiverlightLunarScene.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightLunarTerrain, Log, All);

namespace
{
using namespace RiverlightLunarPursuitTerrain;

int32 CellKey(int32 Column, int32 Row)
{
    return Row * ColumnCount + Column;
}

bool IsFieldCell(int32 Column, int32 Row)
{
    return Column >= 0 && Column < ColumnCount && Row >= 0 && Row < RowCount;
}
}

ARiverlightLunarPursuitTerrain::ARiverlightLunarPursuitTerrain()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickInterval = 0.1f;
}

void ARiverlightLunarPursuitTerrain::Initialize(const FVector& InMoonOrigin)
{
    MoonOrigin = InMoonOrigin;
    bInitialized = true;
    UE_LOG(LogRiverlightLunarTerrain, Display,
        TEXT("[RiverlightLunarTerrain] event=ready west_cm=%.0f east_cm=%.0f south_cm=%.0f north_cm=%.0f cols=%d rows=%d"),
        WestCm, EastCm, SouthCm, NorthCm, ColumnCount, RowCount);
    SetActorTickEnabled(IsValid(Pilot));
    if (IsValid(Pilot))
    {
        RefreshCells();
    }
}

void ARiverlightLunarPursuitTerrain::SetPilot(ARiverlightDojoFighter* NewPilot)
{
    if (Pilot == NewPilot)
    {
        return;
    }
    ReleaseCells();
    Pilot = NewPilot;
    Entered = FIntPoint(INDEX_NONE, INDEX_NONE);
    SetActorTickEnabled(bInitialized && IsValid(Pilot));
    if (bInitialized && IsValid(Pilot))
    {
        RefreshCells();
    }
}

void ARiverlightLunarPursuitTerrain::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (IsValid(Pilot))
    {
        RefreshCells();
        return;
    }
    ReleaseCells();
    SetActorTickEnabled(false);
}

void ARiverlightLunarPursuitTerrain::RefreshCells()
{
    const FVector Local = Pilot->GetActorLocation() - MoonOrigin;
    const int32 PilotColumn = FMath::FloorToInt((Local.X - WestCm) / CellLengthCm);
    const int32 PilotRow = FMath::FloorToInt((Local.Y - SouthCm) / CellWidthCm);
    const int32 NearbyColumn = FMath::Clamp(PilotColumn, 0, ColumnCount - 1);
    const int32 NearbyRow = FMath::Clamp(PilotRow, 0, RowCount - 1);
    const int32 MinColumn = FMath::Max(0, NearbyColumn - 1);
    const int32 MaxColumn = FMath::Min(ColumnCount - 1, NearbyColumn + 1);
    const int32 MinRow = FMath::Max(0, NearbyRow - 1);
    const int32 MaxRow = FMath::Min(RowCount - 1, NearbyRow + 1);

    // Cook neighbors before retiring anything, leaving a full cell of physical runway ahead.
    for (int32 Row = MinRow; Row <= MaxRow; ++Row)
    {
        for (int32 Column = MinColumn; Column <= MaxColumn; ++Column)
        {
            const int32 Key = CellKey(Column, Row);
            if (IsValid(ActiveCells.FindRef(Key)))
            {
                continue;
            }
            if (auto* Cell = SpawnRiverlightLunarPursuitCell(*GetWorld(), MoonOrigin, Column, Row))
            {
                ActiveCells.Add(Key, Cell);
                UE_LOG(LogRiverlightLunarTerrain, Display,
                    TEXT("[RiverlightLunarTerrain] event=cell_load pawn_id=%u col=%d row=%d active=%d x_cm=%.3f y_cm=%.3f cell_id=%u"),
                    Pilot->GetUniqueID(), Column, Row, ActiveCells.Num(), Local.X, Local.Y, Cell->GetUniqueID());
            }
        }
    }
    for (auto It = ActiveCells.CreateIterator(); It; ++It)
    {
        const int32 Column = It.Key() % ColumnCount;
        const int32 Row = It.Key() / ColumnCount;
        if (Column >= MinColumn && Column <= MaxColumn && Row >= MinRow && Row <= MaxRow)
        {
            continue;
        }
        const uint32 CellId = IsValid(It.Value()) ? It.Value()->GetUniqueID() : 0;
        if (CellId != 0)
        {
            It.Value()->Destroy();
        }
        It.RemoveCurrent();
        UE_LOG(LogRiverlightLunarTerrain, Display,
            TEXT("[RiverlightLunarTerrain] event=cell_unload pawn_id=%u col=%d row=%d active=%d x_cm=%.3f y_cm=%.3f cell_id=%u reason=distance"),
            Pilot->GetUniqueID(), Column, Row, ActiveCells.Num(), Local.X, Local.Y, CellId);
    }

    if (!IsFieldCell(PilotColumn, PilotRow))
    {
        Entered = FIntPoint(INDEX_NONE, INDEX_NONE);
        return;
    }
    const FIntPoint Current(PilotColumn, PilotRow);
    if (Current != Entered)
    {
        if (auto* Cell = ActiveCells.FindRef(CellKey(PilotColumn, PilotRow)).Get())
        {
            Entered = Current;
            UE_LOG(LogRiverlightLunarTerrain, Display,
                TEXT("[RiverlightLunarTerrain] event=cell_enter pawn_id=%u col=%d row=%d active=%d x_cm=%.3f y_cm=%.3f cell_id=%u"),
                Pilot->GetUniqueID(), PilotColumn, PilotRow, ActiveCells.Num(), Local.X, Local.Y, Cell->GetUniqueID());
        }
    }
}

void ARiverlightLunarPursuitTerrain::ReleaseCells()
{
    const uint32 PilotId = IsValid(Pilot) ? Pilot->GetUniqueID() : 0;
    const FVector Local = IsValid(Pilot) ? Pilot->GetActorLocation() - MoonOrigin : FVector::ZeroVector;
    for (auto It = ActiveCells.CreateIterator(); It; ++It)
    {
        const int32 Column = It.Key() % ColumnCount;
        const int32 Row = It.Key() / ColumnCount;
        if (IsValid(It.Value()))
        {
            It.Value()->Destroy();
        }
        It.RemoveCurrent();
        UE_LOG(LogRiverlightLunarTerrain, Display,
            TEXT("[RiverlightLunarTerrain] event=cell_unload pawn_id=%u col=%d row=%d active=%d x_cm=%.3f y_cm=%.3f reason=pilot_released"),
            PilotId, Column, Row, ActiveCells.Num(), Local.X, Local.Y);
    }
}

void ARiverlightLunarPursuitTerrain::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (EndPlayReason == EEndPlayReason::Destroyed && GetWorld() && !GetWorld()->bIsTearingDown)
    {
        ReleaseCells();
    }
    Super::EndPlay(EndPlayReason);
}
