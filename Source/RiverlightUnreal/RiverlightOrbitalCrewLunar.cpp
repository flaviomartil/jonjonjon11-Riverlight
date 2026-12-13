#include "RiverlightOrbitalCrewMode.h"

#include "RiverlightEarthSurveyScene.h"
#include "RiverlightLunarJourney.h"
#include "RiverlightOrbitalCraft.h"
#include "RiverlightOrbitalCrewController.h"
#include "RiverlightSharedEarthTravel.h"
#include "RiverlightSharedWaterfront.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerState.h"

namespace
{
constexpr uint8 Pair = 3;
constexpr double SurveyReach = 175.0;
constexpr double LaneReach = 155.0;
FVector WalkAnchor(bool bMoon, int32 Seat)
{
    return bMoon ? ARiverlightLunarJourney::GetMoonOrigin() + FVector(-430, Seat == 0 ? 295 : 405, 0)
        : FVector(-530, Seat == 0 ? 265 : 375, 0);
}

bool IsAtAssignedLane(const ACharacter& Walker, bool bMoon, int32 Seat)
{
    const FVector Anchor = WalkAnchor(bMoon, Seat);
    const FVector Position = Walker.GetActorLocation();
    return FVector::DistSquared2D(Position, Anchor) < FVector::DistSquared2D(Position, WalkAnchor(bMoon, 1 - Seat))
        && RiverlightSharedEarthTravel::IsAt(Walker, Anchor, LaneReach);
}

bool IsTransferReady(const ARiverlightOrbitalCraft& Craft)
{
    return Craft.IsManualFlight() && FVector::Dist(Craft.GetActorLocation(), Craft.GetBerth().GetLocation()) >= RiverlightLunarRoute::GateRadiusCm
        && Craft.GetSpeedMps() <= RiverlightLunarRoute::GateSpeedMps
        && FVector::DotProduct(Craft.GetActorForwardVector(), FVector::ForwardVector) >= RiverlightLunarRoute::MinimumBearing;
}
}

void ARiverlightOrbitalCrewMode::ResetLunarControls(ARiverlightOrbitalCrewState& State)
{
    ClearPilotControls(State);
    AppliedAim = State.Craft->GetActorRotation();
    State.Craft->SetCrewAim(AppliedAim);
    ++State.Frame.AxesEpoch;
    State.Frame.ReturnVotes = 0;
}

bool ARiverlightOrbitalCrewMode::SpawnLunarWalker(ARiverlightOrbitalCrewController& Player, bool bMoon)
{
    const int32 Seat = Player.GetCrewSeat();
    const FVector Anchor = WalkAnchor(bMoon, Seat);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(SharedLunarArrival), false);
    FHitResult Ground;
    if (!GetWorld()->LineTraceSingleByChannel(Ground, Anchor + FVector(0, 0, 190),
        Anchor - FVector(0, 0, 35), ECC_Pawn, Query))
    {
        return false;
    }

    const auto* Capsule = GetDefault<ARiverlightWaterfrontWalker>()->GetCapsuleComponent();
    const double HalfHeight = Capsule->GetUnscaledCapsuleHalfHeight();
    const FVector Place(Anchor.X, Anchor.Y, Ground.ImpactPoint.Z + HalfHeight + 2.15);
    const auto Shape = FCollisionShape::MakeCapsule(Capsule->GetUnscaledCapsuleRadius() + 3.0, HalfHeight);
    const FCollisionResponseParams Response(Capsule->GetCollisionResponseToChannels());
    if (GetWorld()->OverlapBlockingTestByChannel(Place, FQuat::Identity, ECC_Pawn, Shape, Query, Response))
    {
        return false;
    }
    auto* Walker = GetWorld()->SpawnActor<ARiverlightWaterfrontWalker>(Place, FRotator::ZeroRotator);
    if (!Walker)
    {
        return false;
    }
    auto* Movement = Walker->GetCharacterMovement();
    FFindFloorResult Floor;
    Movement->FindFloor(Place, Floor, false);
    if (!Movement->IsWalkable(Ground) || !Floor.IsWalkableFloor() || !Floor.bBlockingHit || Floor.bLineTrace)
    {
        Walker->Destroy();
        return false;
    }
    if (bMoon)
    {
        Walker->SetLunarGravity();
    }
    Walker->bAlwaysRelevant = true;
    Walker->SetSeat(Seat, Journey ? Journey->ReadSortieStyle(*this, Seat) : 0);
    Player.Possess(Walker);
    if (Player.GetPawn() != Walker)
    {
        Walker->Destroy();
        return false;
    }
    Player.SetControlRotation(FRotator::ZeroRotator);
    Movement->SetMovementMode(MOVE_Walking);
    Movement->FindFloor(Walker->GetActorLocation(), Movement->CurrentFloor, false);
    return true;
}

void ARiverlightOrbitalCrewMode::TickLunar(ARiverlightOrbitalCrewState& State)
{
    auto& Frame = State.Frame;
    auto& Craft = *State.Craft;
    if (Frame.bReturning || Frame.SeatMask != Pair)
    {
        return;
    }

    if (Frame.IsLunarCruise())
    {
        constexpr double Rate = RiverlightLunarTransfer::ModelSecondsPerPlaySecond;
        if (Frame.GetLunarPlaySeconds(State.GetServerWorldTimeSeconds()) * Rate < RiverlightLunarTransfer::DurationModelSeconds())
        {
            return;
        }

        const bool bToMoon = Frame.LunarStage == ELunarCrewStage::Outbound;
        const FVector Berth = bToMoon ? ARiverlightLunarJourney::GetMoonBerth() : RiverlightEarthSurveyScene::CraftBerth;
        const FVector Entry = RiverlightLunarRoute::Approach(RiverlightEarthSurveyScene::CraftBerth, bToMoon);
        if (!Craft.ReframeForCrewTransfer(Entry, FTransform(FRotator::ZeroRotator, Berth), false))
        {
            if (!Frame.bLunarArrivalBlocked)
            {
                Frame.bLunarArrivalBlocked = true;
                State.Publish(TEXT("lunar_approach_blocked"));
            }
            return;
        }
        Frame.bLunarArrivalBlocked = false;
        Frame.LunarStage = bToMoon ? ELunarCrewStage::MoonApproach : ELunarCrewStage::EarthApproach;
        ResetLunarControls(State);
        State.Publish(TEXT("lunar_approach"), FString::Printf(TEXT("craft_id=%u x_cm=%.2f y_cm=%.2f z_cm=%.2f"),
            Craft.GetUniqueID(), Entry.X, Entry.Y, Entry.Z));
        return;
    }

    if (Craft.IsDocked() && (Frame.LunarStage == ELunarCrewStage::MoonApproach || Frame.LunarStage == ELunarCrewStage::EarthApproach))
    {
        const bool bMoon = Frame.LunarStage == ELunarCrewStage::MoonApproach;
        Frame.LunarStage = bMoon ? ELunarCrewStage::MoonSurface : ELunarCrewStage::EarthSurface;
        Frame.Phase = EOrbitalCrewPhase::Ready;
        ResetLunarControls(State);
        State.Publish(TEXT("lunar_physical_dock"), FString::Printf(TEXT("craft_id=%u site=%s"), Craft.GetUniqueID(),
            bMoon ? TEXT("moon") : TEXT("earth")));
    }
    if (Frame.ReturnVotes && !IsTransferReady(Craft))
    {
        Frame.ReturnVotes = 0;
        State.Publish(TEXT("lunar_transfer_withdrawn"), TEXT("reason=flight_gate"));
    }

    const bool bMoonSurface = Frame.LunarStage == ELunarCrewStage::MoonSurface;
    const bool bEarthSurface = Frame.LunarStage == ELunarCrewStage::EarthSurface;
    if (!bMoonSurface && !bEarthSurface)
    {
        return;
    }
    uint8 Grounded = 0;
    for (int32 Seat = 0; Seat < 2; ++Seat)
    {
        if (Frame.LunarSeats & (1 << Seat))
        {
            continue;
        }
        auto* Player = SeatOwner(Seat);
        const double Now = GetWorld()->GetTimeSeconds();
        if (Player && !Player->GetPawn() && Now >= NextLunarWalkerRetry[Seat])
        {
            NextLunarWalkerRetry[Seat] = Now + 0.5;
            if (SpawnLunarWalker(*Player, bMoonSurface))
            {
                ResetLunarControls(State);
                State.Publish(TEXT("lunar_walk_rejoin"), FString::Printf(TEXT("seat=%d"), Seat));
            }
        }
        const auto* Walker = Player ? Player->GetCharacter() : nullptr;
        if (Walker && IsAtAssignedLane(*Walker, bMoonSurface, Seat))
        {
            Grounded |= 1 << Seat;
        }
    }
    if (Grounded != Frame.LunarGrounded)
    {
        Frame.LunarGrounded = Grounded;
        State.Publish(TEXT("lunar_grounded_berth"));
    }

    if (bEarthSurface && Grounded == Pair && Frame.LunarSamples == Pair && Journey
        && GetWorld()->GetTimeSeconds() >= NextLunarReturnAttempt)
    {
        NextLunarReturnAttempt = GetWorld()->GetTimeSeconds() + 2.0;
        Frame.bReturning = true;
        Journey->bLunarProofPending = true;
        if (Journey->ReturnFromSortie(*GetWorld(), SeatOwner(1)))
        {
            State.Publish(TEXT("lunar_earth_deck_return"), FString::Printf(TEXT("outing=%s craft_id=%u"),
                *Journey->LunarOuting.ToString(EGuidFormats::Digits), Craft.GetUniqueID()));
        }
        else
        {
            Frame.bReturning = false;
            Journey->bLunarProofPending = false;
            State.Publish(TEXT("lunar_deck_return_retry"));
        }
    }
}

void ARiverlightOrbitalCrewMode::ReceiveLunarAction(ARiverlightOrbitalCrewController& Player,
    ARiverlightOrbitalCrewState& State, uint8 Action, int32 ExpectedEpoch)
{
    auto& Frame = State.Frame;
    auto& Craft = *State.Craft;
    const int32 Seat = Player.GetCrewSeat();
    const uint8 Bit = 1 << Seat;
    auto* Walker = Player.GetCharacter();
    const TCHAR* Name = Action == 0 ? TEXT("flight_toggle") : Action == 1 ? TEXT("surface_sample")
        : Action == 5 ? TEXT("transfer_vote") : TEXT("board_or_exit");
    const auto Reply = [&](bool bAccepted, const TCHAR* Reason, const TCHAR* Message)
    {
        Respond(State, Player, Name, Reason, bAccepted, Message);
    };

    if (Frame.bReturning || ExpectedEpoch != Frame.AxesEpoch || (Action != 0 && Action != 1 && Action != 5 && Action != 6))
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now - LastActionReceived[Seat] < 0.12)
    {
        return;
    }
    LastActionReceived[Seat] = Now;
    if (Frame.SeatMask != Pair || !SeatOwner(0) || !SeatOwner(1))
    {
        Reply(false, TEXT("seat_missing"), TEXT("Waiting for your crew partner to rejoin."));
        return;
    }
    if (Action == 0)
    {
        const bool bSurface = Frame.LunarStage == ELunarCrewStage::MoonSurface || Frame.LunarStage == ELunarCrewStage::EarthSurface;
        if (Seat != 0 || Frame.LunarSeats != Pair || bSurface || !Craft.ToggleLaunchOrDock())
        {
            Reply(false, TEXT("pilot_or_phase"), TEXT("Pilot flies with G when both seats are aboard and local flight is available."));
            return;
        }
        Frame.Phase = EOrbitalCrewPhase::Flight;
        ResetLunarControls(State);
        State.Publish(TEXT("lunar_local_flight"), FString::Printf(TEXT("craft_id=%u"), Craft.GetUniqueID()));
        return;
    }
    if (Action == 5)
    {
        const bool bFromMoon = Frame.LunarStage == ELunarCrewStage::MoonDeparture;
        if (Frame.LunarSeats != Pair || !IsTransferReady(Craft)
            || (Frame.LunarStage != ELunarCrewStage::EarthDeparture && !bFromMoon))
        {
            Reply(false, TEXT("flight_gate"), TEXT("Fly 12 m clear on heading 000, brake below 3 m/s, then both press O."));
            return;
        }
        Frame.ReturnVotes ^= Bit;
        State.Publish(TEXT("lunar_transfer_vote"), FString::Printf(TEXT("seat=%d"), Seat));
        if (Frame.ReturnVotes != Pair)
        {
            return;
        }
        if (!Craft.ReframeForCrewTransfer(RiverlightLunarRoute::CruiseView, Craft.GetBerth(), true))
        {
            Frame.ReturnVotes = 0;
            State.Publish(TEXT("lunar_departure_blocked"));
            Reply(false, TEXT("blocked"), TEXT("Cruise frame obstructed. Remain in local flight."));
            return;
        }
        Frame.LunarStage = bFromMoon ? ELunarCrewStage::Inbound : ELunarCrewStage::Outbound;
        Frame.LunarClock = 0.0;
        Frame.LunarClockStart = State.GetServerWorldTimeSeconds();
        ResetLunarControls(State);
        State.Publish(TEXT("lunar_depart"), FString::Printf(TEXT("craft_id=%u"), Craft.GetUniqueID()));
        return;
    }

    const bool bMoon = Frame.LunarStage == ELunarCrewStage::MoonSurface || Frame.LunarStage == ELunarCrewStage::MoonDeparture;
    const bool bEarth = Frame.LunarStage == ELunarCrewStage::EarthSurface;
    if ((!bMoon && !bEarth) || !Craft.IsDocked())
    {
        Reply(false, TEXT("undocked_or_phase"), TEXT("Wait for physical docking before stepping out."));
        return;
    }
    if (Action == 1)
    {
        const FVector Survey = RiverlightLunarRoute::SurveyAnchor();
        if (!Journey || !bMoon || !Walker || (Frame.LunarSeats & Bit)
            || !RiverlightSharedEarthTravel::IsAt(*Walker, Survey, SurveyReach))
        {
            Reply(false, TEXT("sample_floor_or_range"), TEXT("Walk to the amber instrument and press E while grounded."));
            return;
        }
        const auto* Identity = Player.GetPlayerState<APlayerState>();
        const auto* Partner = SeatOwner(1 - Seat);
        const auto* OtherIdentity = Partner->GetPlayerState<APlayerState>();
        const double Gravity = -Walker->GetCharacterMovement()->GetGravityZ() * 0.01;
        if (!Identity || !OtherIdentity || Identity == OtherIdentity || Identity->GetPlayerId() == OtherIdentity->GetPlayerId()
            || !FMath::IsNearlyEqual(Gravity, 1.62, 0.001))
        {
            Reply(false, TEXT("sample_identity_or_gravity"), TEXT("Two distinct crew seats and lunar gravity are required."));
            return;
        }
        if (!(Frame.LunarSamples & Bit))
        {
            Frame.LunarSamples |= Bit;
            Journey->LunarGravity[Seat] = Gravity;
            State.Publish(TEXT("lunar_surface_sample"), FString::Printf(
                TEXT("seat=%d player_id=%d pawn_id=%u craft_id=%u gravity_mps2=%.6f grounded=1 walkable=1 range_cm=%.2f"),
                Seat, Identity->GetPlayerId(), Walker->GetUniqueID(), Craft.GetUniqueID(), Gravity,
                FVector::Dist2D(Walker->GetActorLocation(), Survey)));
        }
        Reply(true, TEXT("sample"), TEXT("Reading accepted. Return to your berth lane and press B."));
        return;
    }

    if (Frame.LunarSeats & Bit)
    {
        if (Walker || !SpawnLunarWalker(Player, bMoon))
        {
            Reply(false, TEXT("unsafe_exit"), TEXT("Your berth lane is obstructed. Remain aboard."));
            return;
        }
        Frame.LunarSeats &= ~Bit;
        if (bMoon)
        {
            Frame.LunarStage = ELunarCrewStage::MoonSurface;
        }
        Reply(true, TEXT("grounded_exit"), bMoon ? TEXT("Walk toward the amber instrument. Take a grounded reading with E.")
            : TEXT("Remain grounded at the berth for the shared deck return."));
        State.Publish(TEXT("lunar_disembark"), FString::Printf(TEXT("seat=%d pawn_id=%u"), Seat, Player.GetPawn()->GetUniqueID()));
    }
    else if (bMoon && Walker && Frame.LunarSamples == Pair
        && IsAtAssignedLane(*Walker, true, Seat))
    {
        Player.UnPossess();
        Walker->Destroy();
        Frame.LunarSeats |= Bit;
        if (Frame.LunarSeats == Pair)
        {
            Frame.LunarStage = ELunarCrewStage::MoonDeparture;
            ResetLunarControls(State);
        }
        State.Publish(TEXT("lunar_reboard"), FString::Printf(TEXT("seat=%d craft_id=%u"), Seat, Craft.GetUniqueID()));
    }
    else
    {
        Reply(false, TEXT("reboard_floor_or_samples"), TEXT("Both crews must sample. Stand in your marked berth lane and press B."));
    }
}
