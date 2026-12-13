#pragma once

#include "CoreMinimal.h"

// Shared by the runtime weapon visuals and the static Meridian weapon preview.
namespace RiverlightNeonWeaponStyle
{
    enum class EKit : uint8 { Staff, Sword, Greatsword };
    enum class EPrimitive : uint8 { Box, Sphere, Cylinder, Cone };
    enum class EFinish : uint8 { Carbide, Grip, Silver, Brass, Teal, White, Amber, Violet };

    struct FPrimitiveAsset
    {
        EPrimitive Primitive;
        const TCHAR* Path;
        bool bAssetAxisZ;
    };

    inline constexpr FPrimitiveAsset PrimitiveAssets[] = {
        {EPrimitive::Box, TEXT("/Engine/BasicShapes/Cube.Cube"), false},
        {EPrimitive::Sphere, TEXT("/Engine/BasicShapes/Sphere.Sphere"), false},
        {EPrimitive::Cylinder, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), true},
        {EPrimitive::Cone, TEXT("/Engine/BasicShapes/Cone.Cone"), true},
    };

    struct FMaterial
    {
        EFinish Finish;
        float R, G, B;
        float Metallic, Roughness;
        bool bEmissive;
    };

    inline constexpr FMaterial Materials[] = {
        {EFinish::Carbide, .051f, .070f, .081f, .62f, .59f, false},
        {EFinish::Grip, .027f, .031f, .038f, .08f, .84f, false},
        {EFinish::Silver, .43f, .55f, .63f, .78f, .32f, false},
        {EFinish::Brass, .34f, .19f, .10f, .71f, .49f, false},
        {EFinish::Teal, .042f, 2.95f, 2.05f, .32f, .40f, true},
        {EFinish::White, 1.32f, 2.10f, 2.62f, .39f, .34f, true},
        {EFinish::Amber, 3.20f, 1.13f, .14f, .31f, .42f, true},
        {EFinish::Violet, 1.25f, .26f, 2.55f, .39f, .40f, true},
    };

    struct FPart
    {
        EPrimitive Primitive;
        EFinish Finish;
        double X, Y, Z;
        double Length, Width, Thickness;
        double Roll;
    };

    // Centimeters, centered asset bounds. Length is along kit-local +X; Roll rotates the cross-section about X.
    inline constexpr FPart StaffParts[] = {
        {EPrimitive::Cylinder, EFinish::Carbide, 0, 0, 0, 184, 5.8, 5.8, 0},
        {EPrimitive::Cylinder, EFinish::Grip, -1, 0, 0, 19, 7.4, 7.4, 0},
        {EPrimitive::Cylinder, EFinish::Grip, 33, 0, 0, 19, 7.2, 7.2, 0},
        {EPrimitive::Cylinder, EFinish::Silver, 12, 0, 0, 4.5, 7.8, 7.8, 0},
        {EPrimitive::Cylinder, EFinish::Silver, 44, 0, 0, 3, 7.7, 7.7, 0},
        {EPrimitive::Cylinder, EFinish::Carbide, -78, 0, 0, 23, 9.0, 9.0, 0},
        {EPrimitive::Cylinder, EFinish::Silver, -88, 0, 0, 5, 9.6, 9.6, 0},
        {EPrimitive::Sphere, EFinish::Carbide, -93, 0, 0, 6, 8.0, 8.0, 0},
        {EPrimitive::Cylinder, EFinish::Silver, 78, 0, 0, 22, 8.8, 8.8, 0},
        {EPrimitive::Cylinder, EFinish::Teal, 88, 0, 0, 3, 9.4, 9.4, 0},
        {EPrimitive::Sphere, EFinish::Carbide, 92, 0, 0, 8, 7.6, 7.6, 0},
        {EPrimitive::Box, EFinish::Teal, 56, 2.8, 0, 22, 1.2, 2, 0},
        {EPrimitive::Box, EFinish::Teal, -65, -2.8, 0, 18, 1.2, 2, 0},
        {EPrimitive::Box, EFinish::Carbide, 74, -4.1, 0, 15, 2.5, 3.5, 22},
    };

    inline constexpr FPart SwordParts[] = {
        {EPrimitive::Box, EFinish::Grip, -1, 0, 0, 24, 5.8, 4.8, 12},
        {EPrimitive::Sphere, EFinish::Carbide, -10.5, 0, 0, 5, 7.6, 5.6, 0},
        {EPrimitive::Box, EFinish::Carbide, 12, -1.7, 0, 7, 17.0, 4.8, 0},
        {EPrimitive::Box, EFinish::Silver, 9.8, -8.2, 0, 5.5, 7, 5.1, 0},
        {EPrimitive::Box, EFinish::Silver, 14, 5.8, 0, 8, 4.5, 5.1, 0},
        {EPrimitive::Box, EFinish::Silver, 42, -.20, 0, 57, 9.7, 2.5, 0},
        {EPrimitive::Box, EFinish::Silver, 66, -.05, 0, 38, 8.0, 2.4, 0},
        {EPrimitive::Cone, EFinish::Silver, 89.5, -.05, 0, 13, 7.2, 2.4, 0},
        {EPrimitive::Box, EFinish::Carbide, 41, 1.7, 0, 54, 5.4, 3.2, 0},
        {EPrimitive::Box, EFinish::Carbide, 73, 1.3, 0, 24, 4.2, 3.0, 0},
        {EPrimitive::Box, EFinish::White, 48, .65, 1.65, 60, 1.0, .65, 0},
        {EPrimitive::Box, EFinish::White, 47, .65, -1.65, 55, 1.0, .65, 0},
        {EPrimitive::Box, EFinish::White, 16, -5.7, .2, 3.5, 4.0, 4.8, 0},
    };

    inline constexpr FPart GreatswordParts[] = {
        {EPrimitive::Cylinder, EFinish::Grip, 3.5, 0, 0, 61, 6.2, 6.2, 0},
        {EPrimitive::Sphere, EFinish::Carbide, -28, 0, 0, 6, 9.0, 7.6, 0},
        {EPrimitive::Cylinder, EFinish::Brass, -13, 0, 0, 3.2, 7.2, 7.2, 0},
        {EPrimitive::Cylinder, EFinish::Brass, 32.2, 0, 0, 3.4, 7.8, 7.8, 0},
        {EPrimitive::Box, EFinish::Carbide, 38, -2.2, 0, 13, 37, 7.2, 0},
        {EPrimitive::Box, EFinish::Brass, 35.5, -18.5, 0, 9, 8.5, 8, 0},
        {EPrimitive::Box, EFinish::Carbide, 46, 14.3, 0, 18, 7.6, 9.5, 0},
        {EPrimitive::Box, EFinish::Silver, 75, -1.4, 0, 72, 29, 4.2, 0},
        {EPrimitive::Box, EFinish::Silver, 117, -.3, 0, 53, 22.5, 4.1, 0},
        {EPrimitive::Cone, EFinish::Silver, 153, -.3, 0, 26, 21.4, 4.1, 0},
        {EPrimitive::Box, EFinish::Carbide, 48, 1.6, 0, 24, 26, 8.0, 0},
        {EPrimitive::Box, EFinish::Carbide, 84, 2.2, 0, 64, 17, 6.8, 0},
        {EPrimitive::Box, EFinish::Carbide, 120, 1.8, 0, 33, 12, 5.7, 0},
        {EPrimitive::Box, EFinish::Brass, 46, -13.5, 0, 20, 6.3, 6.2, 0},
        {EPrimitive::Box, EFinish::Amber, 71, -4.9, 3.4, 66, 2.3, 1.6, 0},
        {EPrimitive::Box, EFinish::Amber, 70, -4.2, -3.4, 62, 2.0, 1.6, 0},
        {EPrimitive::Box, EFinish::Violet, 79, 6.5, 3.4, 54, 2.7, 1.4, 0},
        {EPrimitive::Box, EFinish::Violet, 97, 6.1, -3.4, 32, 2.2, 1.4, 0},
        {EPrimitive::Box, EFinish::Amber, 35.5, -18.5, 4.2, 4.5, 5.5, 1.2, 0},
    };

    struct FKit
    {
        EKit Kit;
        const FPart* Parts;
        int32 PartCount;
        double RearX, TipX;
        double RightGripX, LeftGripX;
        bool bTwoHanded;
    };

    inline constexpr FKit Kits[] = {
        {EKit::Staff, StaffParts, UE_ARRAY_COUNT(StaffParts), -96, 96, 0, 33, true},
        {EKit::Sword, SwordParts, UE_ARRAY_COUNT(SwordParts), -13, 96, 0, 0, false},
        {EKit::Greatsword, GreatswordParts, UE_ARRAY_COUNT(GreatswordParts), -31, 166, 0, 23, true},
    };

    constexpr bool HasExactBounds(const FKit& Kit)
    {
        bool bRear = false;
        bool bTip = false;
        for (int32 Index = 0; Index < Kit.PartCount; ++Index)
        {
            const FPart& Part = Kit.Parts[Index];
            const double Min = Part.X - Part.Length * .5;
            const double Max = Part.X + Part.Length * .5;
            if (Min < Kit.RearX || Max > Kit.TipX || Part.Length <= 0 || Part.Width <= 0 || Part.Thickness <= 0)
            {
                return false;
            }
            bRear |= Min == Kit.RearX;
            bTip |= Max == Kit.TipX;
        }
        return bRear && bTip;
    }

    static_assert(HasExactBounds(Kits[0]) && HasExactBounds(Kits[1]) && HasExactBounds(Kits[2]));
    static_assert(UE_ARRAY_COUNT(Kits) == static_cast<int32>(EKit::Greatsword) + 1);
    static_assert(UE_ARRAY_COUNT(Materials) == static_cast<int32>(EFinish::Violet) + 1);
    static_assert(UE_ARRAY_COUNT(PrimitiveAssets) == static_cast<int32>(EPrimitive::Cone) + 1);

    inline FTransform MakePartTransform(const FPart& Part, const FVector& AssetOrigin, const FVector& AssetSize)
    {
        const bool bAxisZ = PrimitiveAssets[static_cast<int32>(Part.Primitive)].bAssetAxisZ;
        const FQuat Roll = FRotator(0, 0, Part.Roll).Quaternion();
        const FQuat Rotation = bAxisZ ? Roll * FRotator(-90, 0, 0).Quaternion() : Roll;
        const FVector Size = bAxisZ ? FVector(Part.Thickness, Part.Width, Part.Length)
            : FVector(Part.Length, Part.Width, Part.Thickness);
        const FVector Scale = Size / AssetSize;
        const FVector Center(Part.X, Part.Y, Part.Z);
        return FTransform(Rotation, Center - Rotation.RotateVector(AssetOrigin * Scale), Scale);
    }
}
