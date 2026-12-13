#include "RiverlightCoastalTraverseGame.h"

#include "RiverlightCoastalCourier.h"
#include "RiverlightCoastalRelay.h"
#include "RiverlightCoastalTraverseCoordinates.h"
#include "RiverlightCoastalTraversePilot.h"
#include "RiverlightEquipmentDrill.h"
#include "RiverlightWatchGame.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightCourierStation, Log, All);

namespace
{
constexpr double BoardReachCm = 550.0;
constexpr double CargoReachCm = 1000.0;
constexpr double ExitReachCm = 1350.0;
const FRotator StationFacing(0.0, 90.0, 0.0);

bool IsWalking(const ARiverlightCoastalTraversePilot& Pilot)
{
    const auto& Movement = *Pilot.GetCharacterMovement();
    return !Pilot.IsInFlight() && Movement.IsMovingOnGround() && Movement.CurrentFloor.IsWalkableFloor();
}

bool FindDeckExit(ARiverlightCoastalTraversePilot& Pilot, const FVector& ExpectedFloor, FVector& OutExit, FHitResult& OutFloor)
{
    const auto& Capsule = *Pilot.GetCapsuleComponent();
    const auto& Movement = *Pilot.GetCharacterMovement();
    const ECollisionChannel Channel = Capsule.GetCollisionObjectType();
    const FCollisionResponseParams Responses(Capsule.GetCollisionResponseToChannels());
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(RiverlightCourierDisembark), false, &Pilot);
    UWorld& World = *Pilot.GetWorld();
    const double Half = Capsule.GetScaledCapsuleHalfHeight();
    const double Radius = Capsule.GetScaledCapsuleRadius();
    if (!World.LineTraceSingleByChannel(OutFloor, ExpectedFloor + FVector(0, 0, 190),
            ExpectedFloor - FVector(0, 0, 35), Channel, Query, Responses)
        || !Movement.IsWalkable(OutFloor) || FMath::Abs(OutFloor.ImpactPoint.Z - ExpectedFloor.Z) > 5.0)
    {
        return false;
    }
    OutExit = OutFloor.ImpactPoint + FVector(0, 0, Half + 2.15);
    FHitResult Support;
    return !World.OverlapBlockingTestByChannel(OutExit + FVector(0, 0, 6.0), FQuat::Identity, Channel,
            FCollisionShape::MakeCapsule(Radius + 4.0, Half + 6.0), Query, Responses)
        && World.SweepSingleByChannel(Support, OutExit, OutExit - FVector(0, 0, 8), FQuat::Identity, Channel,
            FCollisionShape::MakeCapsule(Radius, Half), Query, Responses)
        && Movement.IsWalkable(Support);
}

void ReportGrounded(const TCHAR* Event, int32 Site, const ARiverlightCoastalCourier& Craft,
    const ARiverlightCoastalTraversePilot& Pilot, const FString& Detail)
{
    const FVector Position = Pilot.GetActorLocation();
    UE_LOG(LogRiverlightCourierStation, Display,
        TEXT("[RiverlightCoastalCourier] event=%s site=%d craft=%u pawn=%u x_cm=%.3f y_cm=%.3f z_cm=%.3f grounded=1 walkable=1 %s"),
        Event, Site, Craft.GetUniqueID(), Pilot.GetUniqueID(), Position.X, Position.Y, Position.Z, *Detail);
}

void NoteRefusal(const TCHAR* Event, const TCHAR* Reason)
{
    UE_LOG(LogRiverlightCourierStation, Display, TEXT("[RiverlightCoastalCourier] event=%s reason=%s"), Event, Reason);
}
}

void ARiverlightCoastalTraverseMode::CreateCourierStations()
{
    Courier = GetWorld()->SpawnActor<ARiverlightCoastalCourier>(ARiverlightCoastalCourier::SpawnLocation(), StationFacing);
    Relay = GetWorld()->SpawnActor<ARiverlightCoastalRelay>(FVector::ZeroVector, FRotator::ZeroRotator);
    if (Relay)
    {
        Relay->OnArrived.AddUObject(this, &ThisClass::OnCourierArrived);
    }
}

void ARiverlightCoastalTraverseMode::ToggleCourierSeat(ARiverlightWatchController& Player)
{
    if (!Courier || SeatedPilot && Player.GetPawn() != Courier)
    {
        return;
    }
    if (Player.GetPawn() == Courier)
    {
        DisembarkCourier(Player);
        return;
    }
    auto* Pilot = Cast<ARiverlightCoastalTraversePilot>(Player.GetPawn());
    const int32 Site = Courier->GetLandedSite();
    const double Range = Pilot ? FVector::Dist2D(Pilot->GetActorLocation(), Courier->GetActorLocation()) : TNumericLimits<double>::Max();
    if (!Pilot || !IsWalking(*Pilot) || Site == INDEX_NONE || Range > BoardReachCm)
    {
        Player.ShowLocalFeedback(TEXT("Walk within 5.5 m of the parked courier to board."));
        NoteRefusal(TEXT("courier_board_denied"), TEXT("range_or_floor"));
        return;
    }
    if (bCargoRecorded)
    {
        Player.ShowLocalFeedback(TEXT("Cargo recorded. Use the marked return relay on foot."));
        NoteRefusal(TEXT("courier_board_denied"), TEXT("cargo_already_filed"));
        return;
    }

    Player.Possess(Courier);
    if (Player.GetPawn() != Courier)
    {
        if (Player.GetPawn() != Pilot)
        {
            Player.Possess(Pilot);
        }
        Player.ShowLocalFeedback(TEXT("The courier seat is unavailable."));
        NoteRefusal(TEXT("courier_board_denied"), TEXT("possession_failed"));
        return;
    }
    ReportGrounded(TEXT("courier_boarded"), Site, *Courier, *Pilot,
        FString::Printf(TEXT("range_m=%.3f"), Range * 0.01));
    SeatedPilot = Pilot;
    if (Site == 0)
    {
        CourierStudent = Pilot;
    }
    CourierExit = FVector::ZeroVector;
    Pilot->StopJumping();
    Pilot->ClearFlightInput();
    Pilot->GetCharacterMovement()->StopMovementImmediately();
    Pilot->GetCharacterMovement()->DisableMovement();
    Pilot->SetActorEnableCollision(false);
    Pilot->SetActorHiddenInGame(true);
    Pilot->SetActorTickEnabled(false);
    Courier->ClearFlightInput();
    Player.ShowLocalFeedback(TEXT("Courier seated. Press G to lift clear of the deck."));
}

void ARiverlightCoastalTraverseMode::DisembarkCourier(ARiverlightWatchController& Player)
{
    const int32 Site = Courier->GetLandedSite();
    if (!SeatedPilot || Site == INDEX_NONE)
    {
        Player.ShowLocalFeedback(TEXT("Land on a station deck before leaving the seat."));
        NoteRefusal(TEXT("courier_disembark_denied"), TEXT("airborne"));
        return;
    }
    auto& Pilot = *SeatedPilot;
    const FVector DeckFloor = RiverlightCoastalTraverseCoordinates::Floor(Site) + FVector(-1450, 0, 0);
    FVector Exit;
    FHitResult Floor;
    if (!FindDeckExit(Pilot, DeckFloor, Exit, Floor))
    {
        Player.ShowLocalFeedback(TEXT("The walking exit is blocked. Stay aboard."));
        NoteRefusal(TEXT("courier_disembark_denied"), TEXT("exit_obstructed"));
        return;
    }

    const FTransform Previous = Pilot.GetActorTransform();
    Pilot.SetActorEnableCollision(true);
    const bool bPlaced = Pilot.TeleportTo(Exit, StationFacing, false, false)
        && FVector::DistSquared(Pilot.GetActorLocation(), Exit) < 1.0;
    auto& Movement = *Pilot.GetCharacterMovement();
    if (bPlaced)
    {
        Movement.SetMovementMode(MOVE_Walking);
        Movement.FindFloor(Exit, Movement.CurrentFloor, false);
        if (IsWalking(Pilot))
        {
            Player.Possess(&Pilot);
        }
    }
    if (!bPlaced || Player.GetPawn() != &Pilot)
    {
        if (Player.GetPawn() != Courier)
        {
            Player.Possess(Courier);
        }
        Movement.DisableMovement();
        Pilot.SetActorEnableCollision(false);
        Pilot.SetActorTransform(Previous, false, nullptr, ETeleportType::TeleportPhysics);
        Player.ShowLocalFeedback(TEXT("Unable to restore walking at the deck exit. Stay aboard."));
        NoteRefusal(TEXT("courier_disembark_denied"), TEXT("placement_or_possession_failed"));
        return;
    }

    Courier->ClearFlightInput();
    Pilot.SetActorHiddenInGame(false);
    Pilot.SetActorTickEnabled(true);
    Player.SetControlRotation(StationFacing);
    if (Site == 1 && CourierStudent.Get() == &Pilot)
    {
        CourierExit = Pilot.GetActorLocation();
    }
    ReportGrounded(TEXT("courier_disembarked"), Site, *Courier, Pilot,
        FString::Printf(TEXT("floor_z_cm=%.3f"), Floor.ImpactPoint.Z));
    SeatedPilot = nullptr;
    Player.ShowLocalFeedback(Site == 1 ? TEXT("On foot at Tideglass. Walk toward the gold relay and press E.")
        : TEXT("On foot at Saltwind Point."));
}

bool ARiverlightCoastalTraverseMode::IsCourierStudent(const ARiverlightCoastalTraversePilot& Pilot) const
{
    return CourierStudent.Get() == &Pilot && !CourierExit.IsZero();
}

bool ARiverlightCoastalTraverseMode::HandleCourierSurvey(ARiverlightWatchController& Player)
{
    if (Player.GetPawn() == Courier && Courier)
    {
        Player.ShowLocalFeedback(TEXT("Land, disembark and walk to the relay before recording delivery."));
        NoteRefusal(TEXT("cargo_denied"), TEXT("walking_required"));
        return true;
    }
    auto* Pilot = Cast<ARiverlightCoastalTraversePilot>(Player.GetPawn());
    if (!Pilot || !Relay || !IsCourierStudent(*Pilot))
    {
        return false;
    }
    if (Relay->HasArrived())
    {
        Player.ShowLocalFeedback(FileCourierJournal() ? TEXT("Courier and relay recorded. U returns to Coastal Watch.")
            : TEXT("Journal save failed. Press E to retry."));
        return true;
    }
    if (bCargoRecorded)
    {
        Player.ShowLocalFeedback(TEXT("Cargo recorded. Press T near the gold relay to return."));
        return true;
    }

    const double Walk = FVector::Dist2D(Pilot->GetActorLocation(), CourierExit);
    if (!IsWalking(*Pilot) || Walk < 50.0
        || FVector::Dist2D(Pilot->GetActorLocation(), Relay->GetDepartureFloor()) > CargoReachCm)
    {
        Player.ShowLocalFeedback(TEXT("Walk toward the Tideglass relay before recording delivery."));
        NoteRefusal(TEXT("cargo_denied"), TEXT("tideglass_walk_required"));
        return true;
    }
    bCargoRecorded = true;
    ReportGrounded(TEXT("cargo_recorded"), 1, *Courier, *Pilot, FString::Printf(TEXT("walk_m=%.3f"), Walk * 0.01));
    Player.ShowLocalFeedback(TEXT("Cargo recorded. Press T at the marked gold return relay."));
    return true;
}

void ARiverlightCoastalTraverseMode::UseCourierRelay(ARiverlightWatchController& Player)
{
    if (!bCargoRecorded || !Relay || Player.GetPawn() != CourierStudent.Get())
    {
        Player.ShowLocalFeedback(TEXT("Deliver and record the courier cargo before using the return relay."));
        NoteRefusal(TEXT("relay_locked"), TEXT("cargo_required"));
        return;
    }
    Player.ShowLocalFeedback(Relay->ConfirmReturn(Player));
}

bool ARiverlightCoastalTraverseMode::FileCourierJournal()
{
    if (bHasArchivedCourier)
    {
        return true;
    }
    if (URiverlightAcademyRecord::RecordCoastalCourier())
    {
        if (const auto* Record = URiverlightAcademyRecord::LoadCurrent(); Record && Record->bCoastalCourierCompleted)
        {
            bHasArchivedCourier = true;
            LogJournal(TEXT("journal_saved"), *Record, true);
            return true;
        }
    }
    NoteRefusal(TEXT("journal_save_failed"), TEXT("write_or_verify"));
    return false;
}

void ARiverlightCoastalTraverseMode::OnCourierArrived()
{
    if (auto* Player = Cast<ARiverlightWatchController>(GetWorld()->GetFirstPlayerController()))
    {
        Player->ShowLocalFeedback(FileCourierJournal()
            ? TEXT("Arrived at Saltwind Point. Courier filed. U returns to Coastal Watch.")
            : TEXT("Arrived at Saltwind Point. Press E to retry the journal save."));
    }
}

bool ARiverlightCoastalTraverseMode::CanExitAfterCourier(const ARiverlightCoastalTraversePilot& Pilot) const
{
    return IsCourierStudent(Pilot) && Relay && Relay->HasArrived() && bHasArchivedCourier && IsWalking(Pilot)
        && FVector::Dist2D(Pilot.GetActorLocation(), Relay->GetArrivalFloor()) <= ExitReachCm;
}

void ARiverlightCoastalTraverseMode::LogCourierReturnWalk(const ARiverlightCoastalTraversePilot& Pilot) const
{
    const double Walk = FVector::Dist2D(Pilot.GetActorLocation(), Relay->GetArrivalFloor()) * 0.01;
    if (Walk >= 0.5)
    {
        ReportGrounded(TEXT("courier_return_walk"), 0, *Courier, Pilot, FString::Printf(TEXT("walk_m=%.3f"), Walk));
    }
}

FString ARiverlightCoastalTraverseMode::GetCourierStatus() const
{
    if (Relay && Relay->HasArrived())
    {
        return bHasArchivedCourier ? TEXT("Courier and relay filed in the Academy journal.")
            : TEXT("Return relay complete. E retries the journal save.");
    }
    if (bCargoRecorded && Relay)
    {
        return Relay->GetStatus();
    }
    return TEXT("Walk toward the gold relay and press E to record delivery.");
}
