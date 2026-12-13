#include "RiverlightCollegeMorning.h"

#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "RiverlightDojoFighter.h"
#include "RiverlightEquipmentDrill.h"
#include "RiverlightLiveCourtyard.h"
#include "RiverlightSharedEarthTravel.h"
#include "RiverlightVRoidAppearance.h"

using namespace RiverlightCollegeMorning;

namespace
{
const TCHAR* const JacketNames[] = {TEXT("Rust"), TEXT("Deep teal"), TEXT("Indigo")};
const TCHAR* const ShoeNames[] = {TEXT("Amber"), TEXT("Slate"), TEXT("Ivory")};

FString WardrobeSlot()
{
    return URiverlightAcademyRecord::GetSlotName() + TEXT("_CollegeWardrobe");
}
}

bool ARiverlightLiveCourtyard::IsInResidence(const ARiverlightDojoFighter& Fighter) const
{
    const FVector P = Fighter.GetActorLocation();
    return bCollegeMorning && Player.Get() == &Fighter
        && P.X >= -1125.0 && P.X <= DoorX + 35.0
        && FMath::Abs(P.Y - DoorY) <= 219.0 && P.Z < 260.0;
}

bool ARiverlightLiveCourtyard::CanUseWardrobe(const ARiverlightDojoFighter& Fighter) const
{
    return IsInResidence(Fighter) && Fighter.GetCharacterMovement()->IsMovingOnGround()
        && FVector::DistSquared2D(Fighter.GetActorLocation(), Wardrobe) <= FMath::Square(125.0);
}

FString ARiverlightLiveCourtyard::GetResidencePrompt(const ARiverlightDojoFighter& Fighter) const
{
    if (!IsInResidence(Fighter))
    {
        return {};
    }
    return CanUseWardrobe(Fighter)
        ? FString::Printf(TEXT("E Jacket: %s    Q Shoes: %s"), JacketNames[JacketStyle], ShoeNames[ShoeStyle])
        : FString(TEXT("Walk out through the open doorway. Approach the wardrobe to change clothes."));
}

void ARiverlightLiveCourtyard::LoadCollegeWardrobe(ARiverlightDojoFighter& Fighter)
{
    const FString Slot = WardrobeSlot();
    const bool bExists = UGameplayStatics::DoesSaveGameExist(Slot, 0);
    const auto* Saved = bExists
        ? Cast<URiverlightCollegeWardrobe>(UGameplayStatics::LoadGameFromSlot(Slot, 0)) : nullptr;
    JacketStyle = Saved && Saved->Jacket < UE_ARRAY_COUNT(JacketNames) ? Saved->Jacket : 0;
    ShoeStyle = Saved && Saved->Shoes < UE_ARRAY_COUNT(ShoeNames) ? Saved->Shoes : 0;
    auto* Appearance = URiverlightVRoidAppearance::AttachTo(Fighter);
    const bool bApplied = Appearance && Appearance->ApplyCourtyardUniform(JacketStyle, ShoeStyle);
    UE_LOG(LogTemp, Display, TEXT("[RiverlightMorning] event=wardrobe_loaded pawn=%s slot=%s exists=%d readable=%d jacket=%u shoes=%u material_verified=%d"),
        *Fighter.GetName(), *Slot, bExists, Saved != nullptr, JacketStyle, ShoeStyle, bApplied);
}

bool ARiverlightLiveCourtyard::TryCollegeWardrobe(ARiverlightDojoFighter& Fighter, bool bJacket, FString& Message)
{
    if (!CanUseWardrobe(Fighter))
    {
        return false;
    }
    const uint8 NextJacket = bJacket ? (JacketStyle + 1) % UE_ARRAY_COUNT(JacketNames) : JacketStyle;
    const uint8 NextShoes = bJacket ? ShoeStyle : (ShoeStyle + 1) % UE_ARRAY_COUNT(ShoeNames);
    auto* Appearance = Fighter.FindComponentByClass<URiverlightVRoidAppearance>();
    if (!Appearance || !Appearance->ApplyCourtyardUniform(NextJacket, NextShoes))
    {
        if (Appearance)
        {
            Appearance->ApplyCourtyardUniform(JacketStyle, ShoeStyle);
        }
        Message = TEXT("Wardrobe materials are unavailable.");
        return true;
    }

    auto* Save = NewObject<URiverlightCollegeWardrobe>();
    Save->Jacket = NextJacket;
    Save->Shoes = NextShoes;
    const FString Slot = WardrobeSlot();
    const bool bSaved = UGameplayStatics::SaveGameToSlot(Save, Slot, 0);
    UE_LOG(LogTemp, Display, TEXT("[RiverlightMorning] event=wardrobe_choice pawn=%s slot=%s input=%s jacket=%u shoes=%u saved=%d"),
        *Fighter.GetName(), *Slot, bJacket ? TEXT("E") : TEXT("Q"), NextJacket, NextShoes, bSaved);
    if (!bSaved)
    {
        Appearance->ApplyCourtyardUniform(JacketStyle, ShoeStyle);
        Message = TEXT("Wardrobe save failed. Previous colors restored.");
        return true;
    }
    JacketStyle = NextJacket;
    ShoeStyle = NextShoes;
    Message = FString::Printf(TEXT("Wardrobe saved. %s jacket   /   %s shoes"), JacketNames[JacketStyle], ShoeNames[ShoeStyle]);
    return true;
}

void ARiverlightLiveCourtyard::ObserveCollegeMorning(const ARiverlightDojoFighter& Fighter)
{
    const auto* Movement = Fighter.GetCharacterMovement();
    if (!bCollegeMorning || !Movement->IsMovingOnGround() || !Movement->CurrentFloor.IsWalkableFloor())
    {
        PreviousMorningGround.Reset();
        return;
    }
    const FVector Position = Fighter.GetActorLocation();
    const TOptional<FVector> PreviousSample = PreviousMorningGround;
    PreviousMorningGround = Position;
    if (!PreviousSample.IsSet() || FVector::DistSquared(PreviousSample.GetValue(), Position) >= FMath::Square(120.0))
    {
        return;
    }
    const FVector Previous = PreviousSample.GetValue();
    if (!bMorningDoorCrossed && Previous.X < DoorX && Position.X >= DoorX)
    {
        const FVector Crossing = FMath::Lerp(Previous, Position, (DoorX - Previous.X) / (Position.X - Previous.X));
        if (FMath::Abs(Crossing.Y - DoorY) < DoorWidth * 0.5 && Crossing.Z < 125.0)
        {
            bMorningDoorCrossed = true;
            UE_LOG(LogTemp, Display, TEXT("[RiverlightMorning] event=door_crossed pawn=%s grounded=1 crossing=%s"),
                *Fighter.GetName(), *Crossing.ToCompactString());
        }
    }
    const auto Entered = [&Previous, &Position](const FVector& Target, double Radius)
    {
        return FVector::DistSquared2D(Position, Target) < FMath::Square(Radius)
            && FVector::DistSquared2D(Previous, Target) >= FMath::Square(Radius);
    };
    if (bMorningDoorCrossed && !bMorningWalkway && Entered(WalkwayTurn, 110.0))
    {
        bMorningWalkway = true;
        UE_LOG(LogTemp, Display, TEXT("[RiverlightMorning] event=walkway pawn=%s grounded=1 position=%s"),
            *Fighter.GetName(), *Position.ToCompactString());
    }
    if (bMorningWalkway && !bMorningArrived && Entered(CourtArrival, 110.0))
    {
        bMorningArrived = true;
        UE_LOG(LogTemp, Display, TEXT("[RiverlightMorning] event=courtyard_arrival pawn=%s grounded=1 position=%s"),
            *Fighter.GetName(), *Position.ToCompactString());
    }
}

uint8 RiverlightCollegeMorning::CycleStyle(uint8 Style, bool bTrim)
{
    const uint8 Jacket = Style % StyleCount;
    const uint8 Trim = Style / StyleCount;
    return bTrim ? Jacket + StyleCount * ((Trim + 1) % StyleCount)
        : (Jacket + 1) % StyleCount + StyleCount * Trim;
}

FString RiverlightCollegeMorning::DescribeStyle(uint8 Style)
{
    Style = IsValidStyle(Style) ? Style : 0;
    const uint8 Jacket = Style % StyleCount;
    const uint8 Trim = Style / StyleCount;
    return FString::Printf(TEXT("%s jacket / %s trim"), Jacket ? JacketNames[Jacket - 1] : TEXT("Seat"),
        Trim ? ShoeNames[Trim - 1] : TEXT("seat"));
}

bool RiverlightCollegeMorning::IsAtWardrobe(const ACharacter& Character)
{
    return RiverlightSharedEarthTravel::IsAt(Character, Wardrobe, 125.0);
}

FLinearColor RiverlightCollegeMorning::OutfitColor(int32 Seat, uint8 Style, bool bTrim)
{
    static const FLinearColor Jackets[] = {
        {0.67f, 0.22f, 0.10f}, {0.08f, 0.53f, 0.50f}, {0.26f, 0.23f, 0.72f}
    };
    static const FLinearColor Trims[] = {
        {0.82f, 0.55f, 0.29f}, {0.25f, 0.39f, 0.57f}, {0.91f, 0.86f, 0.70f}
    };
    const uint8 Jacket = Style % StyleCount;
    const uint8 Trim = Style / StyleCount;
    const FLinearColor Default = FLinearColor::FromSRGBColor(Seat == 0 ? FColor(64, 137, 142) : FColor(180, 105, 65));
    if (bTrim)
    {
        return Trim ? Trims[Trim - 1] : Default;
    }
    return Jacket ? Jackets[Jacket - 1] : Default;
}
