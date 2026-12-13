#pragma once

#include "CoreMinimal.h"

class UWorld;

namespace RiverlightSharedEarthScene
{
    void BuildAcademyGate(UWorld& World);
    void BuildWatchGate(UWorld& World, bool bAtWatch);
    void BuildDeck(UWorld& World);
    void BuildKestrelBerth(UWorld& World, bool bLargeBody = false);
    FText KestrelMissionName(bool bLargeBody);
    FVector GateCenter(bool bDeck);
    FTransform GateArrival(bool bDeck, int32 Seat);
    FVector InstrumentCenter();
    FVector KestrelBerthCenter();
}
