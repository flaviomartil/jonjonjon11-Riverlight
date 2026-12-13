#pragma once

#include "CoreMinimal.h"

class AActor;
class UWorld;

namespace RiverlightLunarScene
{
inline constexpr double LandingPadDiameterCm = 736.0;
inline constexpr double SurveyPlateDiameterCm = 137.0;
inline const FVector SurveyPlateCenter(160.0, 350.0, 0.0);
inline const FVector CourtCenter(1450.0, 350.0, 0.0);
inline const FVector CourtPilotStart(1020.0, 350.0, 0.0);
inline const FVector CourtRivalStart(1545.0, 350.0, 0.0);
inline const FVector CourtAirHome(1860.0, 350.0, 496.0);
}

// Native Moon terrain uses centimeters relative to the receiving flight frame.
AActor* BuildRiverlightLunarScene(UWorld& World, const FVector& Origin, bool bCombatCourt = false, bool bPursuit = false, bool bSharedCrew = false);
AActor* SpawnRiverlightLunarPursuitCell(UWorld& World, const FVector& Origin, int32 Column, int32 Row);
