#pragma once

#include "CoreMinimal.h"

class ACharacter;
class UWorld;

namespace RiverlightCyberspace
{
    bool IsArrival(const UWorld& World);
    bool BuildArrival(UWorld& World);
    bool BuildTraining(UWorld& World);
    bool FitRobot(ACharacter& Fighter, bool bHeavy, bool bServiceMachine = false);
    bool FitMeridianPilot(ACharacter& Fighter);
}

