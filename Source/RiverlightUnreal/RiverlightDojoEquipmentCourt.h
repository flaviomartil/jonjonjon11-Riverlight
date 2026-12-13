#pragma once

#include "Math/Vector.h"

class UWorld;

namespace RiverlightEquipmentCourt
{
    extern const FVector MeleeOrigin;
    extern const FVector MeleeTarget;
    extern const FVector PulseOrigin;
    extern const FVector PulseTarget;
}

void BuildRiverlightDojoEquipmentCourt(UWorld& World);
