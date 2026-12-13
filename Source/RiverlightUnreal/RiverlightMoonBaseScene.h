#pragma once

#include "CoreMinimal.h"

class UWorld;

// All geometry is authored in centimetres relative to the existing lunar frame.
void BuildRiverlightMoonBaseScene(UWorld& World, const FVector& MoonOrigin);
