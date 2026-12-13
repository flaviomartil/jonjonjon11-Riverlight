#pragma once

#include "CoreMinimal.h"

enum class ERiverlightNeonWeapon : uint8 { Unarmed, Staff, Sword, Greatsword, Count };
enum class ERiverlightNeonWeaponMove : uint8 { Open, Return, Lift, Power, Count };

namespace RiverlightNeonWeapons
{
    inline constexpr int32 MoveCount = static_cast<int32>(ERiverlightNeonWeaponMove::Count);

    inline int32 MoveIndex(ERiverlightNeonWeapon Weapon, ERiverlightNeonWeaponMove Move)
    {
        check(Weapon > ERiverlightNeonWeapon::Unarmed && Weapon < ERiverlightNeonWeapon::Count);
        return (static_cast<int32>(Weapon) - 1) * MoveCount + static_cast<int32>(Move);
    }
}
