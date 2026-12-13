#pragma once

#include "CoreMinimal.h"

class UWorld;

namespace RiverlightFieldCampScene
{
    FVector Center();
    void Build(UWorld& World);
    void Update(UWorld& World, uint8 ReadyMask, bool bHasRecord);
}
