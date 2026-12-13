#pragma once

#include "RiverlightDojoFighter.h"

inline const TCHAR* CourtyardBranchMoveName(ERiverlightDojoStrike Move)
{
    switch (Move)
    {
        case ERiverlightDojoStrike::Jab: return TEXT("jab");
        case ERiverlightDojoStrike::LeftPunch: return TEXT("left_punch");
        case ERiverlightDojoStrike::Hook: return TEXT("hook");
        case ERiverlightDojoStrike::RoundKick: return TEXT("round_kick");
        case ERiverlightDojoStrike::RisingHand: return TEXT("rising_hand");
        case ERiverlightDojoStrike::FrontKick: return TEXT("front_kick");
        case ERiverlightDojoStrike::SideKick: return TEXT("side_kick");
        default: return TEXT("outside_branch");
    }
}

using ERelayStrike = ERiverlightDojoStrike;
enum class ERelayTap : uint8 { LP, HP, LK, HK };

inline constexpr ERelayStrike RelayTapOpeners[] = {
    ERelayStrike::RelayTapLowHand, ERelayStrike::RelayTapHighHand,
    ERelayStrike::RelayTapLowLeg, ERelayStrike::RelayTapHighLeg,
};

struct FRelayTapString
{
    ERelayTap Opener;
    ERelayTap Second;
    ERelayTap Third;
    ERelayStrike Link;
    ERelayStrike ThirdMove;
    bool bSoloOnly = false;
    ERelayTap Fourth{};
    ERelayStrike FourthMove{};
    bool bGroupOnly = false;

    constexpr bool HasFourth() const { return FourthMove != ERelayStrike{}; }
};

inline constexpr FRelayTapString RelayTapStrings[] = {
    {ERelayTap::HP, ERelayTap::HP, ERelayTap::HP, ERelayStrike::RelayTapHighHook, ERelayStrike::RelayTapHighHammer},
    {ERelayTap::HK, ERelayTap::HK, ERelayTap::HK, ERelayStrike::RelayTapHighSnap, ERelayStrike::RelayTapHighWheel},
    {ERelayTap::HP, ERelayTap::HP, ERelayTap::LK, ERelayStrike::RelayTapHighHook, ERelayStrike::RelayTapHeelCheck, true},
    {ERelayTap::HK, ERelayTap::HK, ERelayTap::LP, ERelayStrike::RelayTapHighSnap, ERelayStrike::RelayTapLowBackfist, true},
    {ERelayTap::LP, ERelayTap::LP, ERelayTap::LP, ERelayStrike::RelayTapCross, ERelayStrike::RelayTapDrive},
    {ERelayTap::LP, ERelayTap::LP, ERelayTap::HK, ERelayStrike::RelayTapCross,
        ERelayStrike::RelayTapGroupCrossPalm, false, {}, {}, true},
    {ERelayTap::LP, ERelayTap::HP, ERelayTap::LP, ERelayStrike::RelayTapHighHand, ERelayStrike::RelayTapInside},
    {ERelayTap::LK, ERelayTap::LK, ERelayTap::LK, ERelayStrike::RelayTapShin, ERelayStrike::RelayTapSweep},
    {ERelayTap::LK, ERelayTap::HK, ERelayTap::LK, ERelayStrike::RelayTapHighLeg, ERelayStrike::RelayTapOutside},
    {ERelayTap::LP, ERelayTap::LP, ERelayTap::HP, ERelayStrike::RelayTapCross, ERelayStrike::RelayTapRisingPalm},
    {ERelayTap::LK, ERelayTap::LK, ERelayTap::HK, ERelayStrike::RelayTapShin, ERelayStrike::RelayTapSideThrust},
    {ERelayTap::LK, ERelayTap::LK, ERelayTap::HP, ERelayStrike::RelayTapShin, ERelayStrike::RelayTapLeverUppercut},
    {ERelayTap::HP, ERelayTap::HP, ERelayTap::LP, ERelayStrike::RelayTapHighHook,
        ERelayStrike::RelayTapBodyCheck, true, ERelayTap::HK, ERelayStrike::RelayTapArcKick},
};

// Beat one looks up a two-button prefix. Every row sharing that prefix
// must commit the same link, and each full three-button input is unique.
static_assert([] {
    for (const auto& A : RelayTapStrings)
    {
        for (const auto& B : RelayTapStrings)
        {
            if (&A != &B && A.Opener == B.Opener && A.Second == B.Second
                && (A.Link != B.Link || A.Third == B.Third))
            {
                return false;
            }
        }
    }
    return true;
}());

inline constexpr bool AllowsFourthRelayEdge(uint8 Beat, ERelayTap First, ERelayTap Second,
    ERelayTap Third, const ERelayTap* Pending, int32 Count, ERelayTap Candidate)
{
    if (Beat < 1 || Beat > 3 || Beat + Count != 3)
    {
        return false;
    }
    const ERelayTap Prefix[] = { First, Beat >= 2 ? Second : Pending[0], Beat == 3 ? Third : Pending[2 - Beat] };
    for (const auto& Route : RelayTapStrings)
    {
        if (Route.HasFourth() && Route.Opener == Prefix[0] && Route.Second == Prefix[1]
            && Route.Third == Prefix[2] && Route.Fourth == Candidate)
        {
            return true;
        }
    }
    return false;
}

static_assert([] {
    using T = ERelayTap;
    constexpr T Rapid[] = {T::HP, T::LP, T::HK};
    constexpr T Hammer[] = {T::HP, T::HP};
    constexpr T Heel[] = {T::HP, T::LK};
    return AllowsFourthRelayEdge(1, T::HP, T::LP, T::LP, Rapid, 2, T::HK)
        && AllowsFourthRelayEdge(2, T::HP, T::HP, T::HK, Rapid + 1, 1, T::HK)
        && AllowsFourthRelayEdge(3, T::HP, T::HP, T::LP, nullptr, 0, T::HK)
        && !AllowsFourthRelayEdge(1, T::HP, T::LP, T::LP, Rapid, 3, T::HK)
        && !AllowsFourthRelayEdge(1, T::HP, T::LP, T::LP, Rapid, 2, T::LP)
        && !AllowsFourthRelayEdge(1, T::HP, T::LP, T::LP, Hammer, 2, T::HK)
        && !AllowsFourthRelayEdge(1, T::HP, T::LP, T::LP, Heel, 2, T::HK)
        && !AllowsFourthRelayEdge(1, T::HK, T::LP, T::LP, Rapid, 2, T::HK);
}());

inline constexpr bool IsRelayStepHigh(ERelayStrike Move)
{
    return Move == ERelayStrike::RelayTapStepHighLeft || Move == ERelayStrike::RelayTapStepHighRight;
}

inline constexpr bool IsRelayTapOpener(ERelayTap Tap, ERelayStrike Move)
{
    return RelayTapOpeners[static_cast<uint8>(Tap)] == Move
        || (Tap == ERelayTap::HP && (Move == ERelayStrike::RelayTapLandingHighPalm || Move == ERelayStrike::RelayTapApproach || Move == ERelayStrike::RelayTapGuardReturn || IsRelayStepHigh(Move)))
        || (Tap == ERelayTap::HK && Move == ERelayStrike::RelayTapRunningKick);
}

inline constexpr bool CanContinueRelayTap(ERelayStrike Move)
{
    for (const auto Opener : RelayTapOpeners)
    {
        if (Opener == Move)
        {
            return true;
        }
    }
    for (const auto& Route : RelayTapStrings)
    {
        if (Route.Link == Move || (Route.HasFourth() && Route.ThirdMove == Move))
        {
            return true;
        }
    }
    return Move == ERelayStrike::RelayTapLandingHighPalm || Move == ERelayStrike::RelayTapApproach || Move == ERelayStrike::RelayTapGuardReturn
        || Move == ERelayStrike::RelayTapRunningKick || IsRelayStepHigh(Move);
}

inline constexpr bool IsRelayTapStrike(ERelayStrike Move)
{
    for (const auto& Route : RelayTapStrings)
    {
        if (Route.ThirdMove == Move || (Route.HasFourth() && Route.FourthMove == Move))
        {
            return true;
        }
    }
    return CanContinueRelayTap(Move);
}

enum class ECourtyardBranchOutcome : uint8 { Pending, FighterHit, Block, Miss };

struct FCourtyardHitBranch
{
    ERiverlightDojoStrike Previous;
    ERiverlightDojoStrike Request;
    ERiverlightDojoStrike Action;
    ECourtyardBranchOutcome RequiredOutcome;
    const TCHAR* Choice;
    bool bOrdinarySoloOnly = false;
};

inline constexpr FCourtyardHitBranch CourtyardHitBranches[] = {
    {ERiverlightDojoStrike::Jab, ERiverlightDojoStrike::FrontKick, ERiverlightDojoStrike::FrontKick,
        ECourtyardBranchOutcome::FighterHit, TEXT("7: Front kick"), true},
    {ERiverlightDojoStrike::FrontKick, ERiverlightDojoStrike::SideKick, ERiverlightDojoStrike::SideKick,
        ECourtyardBranchOutcome::FighterHit, TEXT("8: Side kick"), true},
    {ERiverlightDojoStrike::Jab, ERiverlightDojoStrike::Jab, ERiverlightDojoStrike::LeftPunch,
        ECourtyardBranchOutcome::FighterHit, TEXT("J: Left punch")},
    {ERiverlightDojoStrike::Jab, ERiverlightDojoStrike::LeftPunch, ERiverlightDojoStrike::LeftPunch,
        ECourtyardBranchOutcome::FighterHit, TEXT(""), true},
    {ERiverlightDojoStrike::Jab, ERiverlightDojoStrike::Hook, ERiverlightDojoStrike::Hook,
        ECourtyardBranchOutcome::FighterHit, TEXT("6: Hook")},
    {ERiverlightDojoStrike::Jab, ERiverlightDojoStrike::RoundKick, ERiverlightDojoStrike::RoundKick,
        ECourtyardBranchOutcome::FighterHit, TEXT("K: Round kick")},
    {ERiverlightDojoStrike::LeftPunch, ERiverlightDojoStrike::RoundKick, ERiverlightDojoStrike::RoundKick,
        ECourtyardBranchOutcome::FighterHit, TEXT("K: Round kick")},
    {ERiverlightDojoStrike::LeftPunch, ERiverlightDojoStrike::Jab, ERiverlightDojoStrike::Jab,
        ECourtyardBranchOutcome::FighterHit, TEXT("J: Jab"), true},
    {ERiverlightDojoStrike::Hook, ERiverlightDojoStrike::RisingHand, ERiverlightDojoStrike::RisingHand,
        ECourtyardBranchOutcome::FighterHit, TEXT("I: Rising hand")},
    {ERiverlightDojoStrike::RoundKick, ERiverlightDojoStrike::Jab, ERiverlightDojoStrike::Hook,
        ECourtyardBranchOutcome::FighterHit, TEXT("J / Xbox X Hook"), true},
    {ERiverlightDojoStrike::RoundKick, ERiverlightDojoStrike::RoundKick, ERiverlightDojoStrike::SideKick,
        ECourtyardBranchOutcome::FighterHit, TEXT("K / RB Side kick"), true},
    {ERiverlightDojoStrike::RoundKick, ERiverlightDojoStrike::RisingHand, ERiverlightDojoStrike::RisingHand,
        ECourtyardBranchOutcome::FighterHit, TEXT("I: Rising hand")},
};

constexpr const FCourtyardHitBranch* FindCourtyardHitBranch(ERiverlightDojoStrike Previous,
    ERiverlightDojoStrike Request, ECourtyardBranchOutcome Outcome, bool bOrdinarySolo = false)
{
    for (const auto& Branch : CourtyardHitBranches)
    {
        if (Branch.Previous == Previous && Branch.Request == Request && Branch.RequiredOutcome == Outcome
            && (!Branch.bOrdinarySoloOnly || bOrdinarySolo))
        {
            return &Branch;
        }
    }
    return nullptr;
}

// Compiled with the game target. Cover both routes, neutral requests, and rejected outcomes.
namespace RiverlightCourtyardBranchChecks
{
using S = ERiverlightDojoStrike;
using O = ECourtyardBranchOutcome;
static_assert(FindCourtyardHitBranch(S::Jab, S::Jab, O::FighterHit)->Action == S::LeftPunch);
static_assert(FindCourtyardHitBranch(S::LeftPunch, S::RoundKick, O::FighterHit)->Action == S::RoundKick);
static_assert(FindCourtyardHitBranch(S::Jab, S::Hook, O::FighterHit)->Action == S::Hook);
static_assert(FindCourtyardHitBranch(S::Hook, S::RisingHand, O::FighterHit)->Action == S::RisingHand);
static_assert(FindCourtyardHitBranch(S::Jab, S::RoundKick, O::FighterHit)->Action == S::RoundKick);
static_assert(FindCourtyardHitBranch(S::RoundKick, S::RisingHand, O::FighterHit)->Action == S::RisingHand);
static_assert(!FindCourtyardHitBranch(S::Jab, S::Jab, O::Block));
static_assert(!FindCourtyardHitBranch(S::Jab, S::Jab, O::Miss));
static_assert(!FindCourtyardHitBranch(S::Jab, S::Jab, O::Pending));
static_assert(!FindCourtyardHitBranch(S::LeftPunch, S::Jab, O::FighterHit));
static_assert(FindCourtyardHitBranch(S::LeftPunch, S::Jab, O::FighterHit, true)->Action == S::Jab);
static_assert(FindCourtyardHitBranch(S::Jab, S::LeftPunch, O::FighterHit, true)->Action == S::LeftPunch);
static_assert(!FindCourtyardHitBranch(S::Jab, S::LeftPunch, O::Block, true));
static_assert(!FindCourtyardHitBranch(S::RisingHand, S::Jab, O::FighterHit));
static_assert(FindCourtyardHitBranch(S::RoundKick, S::Jab, O::FighterHit, true)->Action == S::Hook);
static_assert(FindCourtyardHitBranch(S::RoundKick, S::RoundKick, O::FighterHit, true)->Action == S::SideKick);
static_assert(!FindCourtyardHitBranch(S::RoundKick, S::RoundKick, O::FighterHit));
static_assert(!FindCourtyardHitBranch(S::RoundKick, S::Jab, O::Block, true));
static_assert(!FindCourtyardHitBranch(S::RoundKick, S::RoundKick, O::Miss, true));
static_assert(!FindCourtyardHitBranch(S::SideKick, S::RoundKick, O::FighterHit, true));
}


constexpr ERiverlightDojoStrike ResolveRiverlightGuidedFollowup(
    ERiverlightDojoStrike Previous, ERiverlightDojoStrike Requested, bool bConfirmedFighterHit)
{
    if (!bConfirmedFighterHit)
    {
        return Requested;
    }

    using EStrike = ERiverlightDojoStrike;
    struct FFollowup
    {
        EStrike Previous;
        EStrike Requested;
        EStrike Move;
    };

    constexpr FFollowup Followups[] = {
        {EStrike::Jab, EStrike::Jab, EStrike::LeftPunch},
        {EStrike::LeftPunch, EStrike::Jab, EStrike::RoundKick},
    };

    for (const FFollowup& Followup : Followups)
    {
        if (Followup.Previous == Previous && Followup.Requested == Requested)
        {
            return Followup.Move;
        }
    }
    return Requested;
}
