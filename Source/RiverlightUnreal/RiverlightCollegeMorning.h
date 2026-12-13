#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "RiverlightCollegeMorning.generated.h"

class ACharacter;

UCLASS()
class URiverlightCollegeWardrobe : public USaveGame
{
    GENERATED_BODY()

public:
    UPROPERTY(SaveGame)
    uint8 Jacket = 0;

    UPROPERTY(SaveGame)
    uint8 Shoes = 0;
};

namespace RiverlightCollegeMorning
{
    // Zero in either channel preserves the seat's original color.
    inline constexpr uint8 StyleCount = 4;
    inline constexpr bool IsValidStyle(uint8 Style) { return Style < StyleCount * StyleCount; }
    uint8 CycleStyle(uint8 Style, bool bTrim);
    FString DescribeStyle(uint8 Style);
    bool IsAtWardrobe(const ::ACharacter& Character);
    FLinearColor OutfitColor(int32 Seat, uint8 Style, bool bTrim);

    inline constexpr TCHAR Option[] = TEXT("RiverlightCollegeMorning");
    inline constexpr TCHAR SharedOption[] = TEXT("RiverlightSharedMorning");
    inline constexpr double DoorX = -765.0;
    inline constexpr double DoorY = -590.0;
    inline constexpr double DoorWidth = 166.0;
    inline const FVector ResidenceSpawn(-980.0, DoorY, 100.0);
    inline const FVector Wardrobe(-1005.0, -765.0, 0.0);
    inline const FVector WalkwayTurn(-630.0, DoorY, 0.0);
    inline const FVector CourtArrival(-355.0, -112.0, 0.0);
}
