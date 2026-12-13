#include "RiverlightWatchGame.h"

#include "RiverlightCoastalCourier.h"
#include "RiverlightCoastalTraverseGame.h"
#include "RiverlightCoastalWatch.h"
#include "RiverlightCoastalTraversePilot.h"
#include "RiverlightDojoFighter.h"
#include "RiverlightDojoFlight.h"
#include "RiverlightEarthSurveyGame.h"
#include "RiverlightGameMode.h"
#include "RiverlightLunarCombat.h"
#include "RiverlightOrbitalCraft.h"
#include "RiverlightSkyCombat.h"
#include "RiverlightUpperAirPilot.h"
#include "RiverlightWatchState.h"
#include "RiverlightLocalHarbor.h"
#include "RiverlightSharedWaterfront.h"
#include "RiverlightWaterfrontJournal.h"
#include "RiverlightVRoidAppearance.h"
#include "Components/InputComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/PlayerInput.h"
#include "GameFramework/PlayerState.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "TimerManager.h"
#include "Kismet/GameplayStatics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightWatchGame, Log, All);

namespace
{
const FName Lark(TEXT("Lark"));
const FName Tern(TEXT("Tern"));

FName ReadCallsign(const FString& Options)
{
    const FString Value = UGameplayStatics::ParseOption(Options, TEXT("WatchCallsign"));
    if (Value.IsEmpty() || Value.Equals(TEXT("Lark"), ESearchCase::IgnoreCase))
    {
        return Lark;
    }
    if (Value.Equals(TEXT("Tern"), ESearchCase::IgnoreCase))
    {
        return Tern;
    }
    return NAME_None;
}
}

ARiverlightWatchGameMode::ARiverlightWatchGameMode()
{
    DefaultPawnClass = ARiverlightSurveyor::StaticClass();
    PlayerControllerClass = ARiverlightWatchController::StaticClass();
    HUDClass = ARiverlightWatchHUD::StaticClass();
    GameStateClass = ARiverlightWatchState::StaticClass();
}

void ARiverlightWatchGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
    Super::InitGame(MapName, Options, ErrorMessage);
    bRegionalRequested = UGameplayStatics::HasOption(Options, TEXT("RiverlightWatchSession"));
    if (!bRegionalRequested)
    {
        return;
    }
    auto* Journey = GetGameInstance()->GetSubsystem<URiverlightSharedEarthSession>();
    if (MapName != TEXT("CoastalWatch") || !Journey || !Journey->OpenWatch(*GetWorld(),
        UGameplayStatics::ParseOption(Options, TEXT("RiverlightWatchSession")), true,
        UGameplayStatics::ParseOption(Options, TEXT("WaterfrontProfile"))))
    {
        ErrorMessage = TEXT("Shared Coastal Watch opens at the Academy promenade gate.");
        return;
    }
    RegionalJourney = Journey;
    bUseSeamlessTravel = true;
    PrimaryActorTick.bCanEverTick = true;
    BuildRiverlightCoastalWatch(*GetWorld());
}

void ARiverlightWatchGameMode::InitGameState()
{
    Super::InitGameState();
    if (RegionalJourney)
    {
        auto& Watch = GetGameState<ARiverlightWatchState>()->Snapshot.SharedWatch;
        Watch.bEnabled = true;
        Watch.Outing = RegionalJourney->WatchOuting;
    }
}

void ARiverlightWatchGameMode::HandleSeamlessTravelPlayer(AController*& Controller)
{
    if (!bRegionalRequested)
    {
        Super::HandleSeamlessTravelPlayer(Controller);
        return;
    }

    const auto* Previous = Cast<ARiverlightSharedWaterfrontController>(Controller);
    const int32 Seat = RegionalJourney ? RegionalJourney->TakeWatchSeat(Controller) : INDEX_NONE;
    if (!Previous || Seat < 0 || Seat >= 2 || RegionalSeats[Seat] || Previous->GetProfile().Seat != Seat)
    {
        if (Controller) { Controller->Destroy(); }
        return;
    }

    // UE 5.8 may request a spawn inside Super. RestartPlayer waits until this controller owns a seat.
    Super::HandleSeamlessTravelPlayer(Controller);
    if (auto* Player = Cast<ARiverlightWatchController>(Controller))
    {
        AttachRegionalSeat(*Player, Seat);
        if (!Player->GetPawn())
        {
            RestartPlayer(Player);
        }
    }
}

void ARiverlightWatchGameMode::RestartPlayer(AController* NewPlayer)
{
    if (!bRegionalRequested)
    {
        Super::RestartPlayer(NewPlayer);
        return;
    }

    const auto* Player = Cast<ARiverlightWatchController>(NewPlayer);
    const int32 Seat = Player ? GetRegionalSeat(*Player) : INDEX_NONE;
    if (Seat == INDEX_NONE)
    {
        return;
    }

    const FName StartTag = Seat == 0 ? Lark : Tern;
    for (TActorIterator<APlayerStart> Start(GetWorld()); Start; ++Start)
    {
        if (Start->PlayerStartTag == StartTag)
        {
            const FVector Location = Start->GetActorLocation();
            RestartPlayerAtPlayerStart(NewPlayer, *Start);
            const APawn* SpawnedPawn = NewPlayer->GetPawn();
            if (auto* Walker = Cast<ARiverlightSurveyor>(NewPlayer->GetPawn()))
            {
                const uint8 Style = RiverlightWaterfrontJournal::ReadStyle(RiverlightWaterfrontJournal::Load(*this,
                    RiverlightWaterfrontJournal::SlotName(RegionalJourney->WatchProfile, Seat)));
                if (Style)
                {
                    Walker->SetSharedOutfit(Seat, Style);
                }
            }
            UE_LOG(LogRiverlightWatchGame, Display,
                TEXT("Riverlight shared-watch event=role_start seat=%s tag=%s start=%s location=%s possessed=%d pawn_location=%s"),
                Seat == 0 ? TEXT("Mooring") : TEXT("Beacon"), *Start->PlayerStartTag.ToString(),
                *Start->GetName(), *Location.ToString(), SpawnedPawn != nullptr,
                SpawnedPawn ? *SpawnedPawn->GetActorLocation().ToString() : TEXT("none"));
            return;
        }
    }

    UE_LOG(LogRiverlightWatchGame, Error, TEXT("Riverlight shared-watch missing authored start tag=%s"), *StartTag.ToString());
}

void ARiverlightWatchGameMode::AttachRegionalSeat(ARiverlightWatchController& Player, int32 Seat)
{
    RegionalSeats[Seat] = &Player;
    Player.ArrivalCallsign = Seat == 0 ? Lark : Tern;
    if (auto* Identity = Player.GetPlayerState<APlayerState>())
    {
        Identity->SetPlayerName(Player.ArrivalCallsign.ToString());
    }
    UE_LOG(LogRiverlightWatchGame, Display, TEXT("Riverlight shared-watch event=seat_attached seat=%s role=%s leg=%d outing=%s"),
        Seat == 0 ? TEXT("Mooring") : TEXT("Beacon"), *Player.ArrivalCallsign.ToString(), RegionalJourney->Leg,
        *RegionalJourney->WatchOuting.ToString(EGuidFormats::Digits));
}

int32 ARiverlightWatchGameMode::GetRegionalSeat(const APlayerController& Player) const
{
    if (!RegionalJourney || !IsValid(&Player) || RegionalJourney->bPending)
    {
        return INDEX_NONE;
    }
    if (RegionalSeats[0] == &Player && Player.IsLocalController())
    {
        return 0;
    }
    return RegionalSeats[1] == &Player && !Player.IsLocalController() && Player.GetNetConnection() ? 1 : INDEX_NONE;
}

uint8 ARiverlightWatchGameMode::PlayersAtReturnGate() const
{
    uint8 Present = 0;
    for (int32 Seat = 0; Seat < 2; ++Seat)
    {
        const auto* Player = RegionalSeats[Seat].Get();
        const auto* Walker = IsValid(Player) ? Player->GetCharacter() : nullptr;
        if (Walker && GetRegionalSeat(*Player) == Seat
            && RiverlightSharedEarthTravel::IsAt(*Walker, RiverlightSharedEarthTravel::WatchReturnGate,
                RiverlightSharedEarthTravel::WatchGateReachCm))
        {
            Present |= 1 << Seat;
        }
    }
    return Present;
}

void ARiverlightWatchGameMode::ClearReturnVotes(const TCHAR* Reason)
{
    auto* State = GetGameState<ARiverlightWatchState>();
    if (State && State->Snapshot.SharedWatch.Votes && !RegionalJourney->bPending)
    {
        State->Snapshot.SharedWatch.Votes = 0;
        State->ForceNetUpdate();
        UE_LOG(LogRiverlightWatchGame, Display,
            TEXT("Riverlight shared-watch event=votes_cleared region=watch reason=%s"), Reason);
    }
}

void ARiverlightWatchGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    auto* State = GetGameState<ARiverlightWatchState>();
    if (RegionalJourney && State && (State->Snapshot.SharedWatch.Votes & ~PlayersAtReturnGate()))
    {
        ClearReturnVotes(TEXT("walk_off"));
    }
}

void ARiverlightWatchGameMode::VoteForAcademy(ARiverlightWatchController& Player, const FGuid& Outing, bool bCancel)
{
    const int32 Seat = GetRegionalSeat(Player);
    auto* State = GetGameState<ARiverlightWatchState>();
    if (Seat == INDEX_NONE || !State || Outing != RegionalJourney->WatchOuting)
    {
        return;
    }

    auto& Watch = State->Snapshot.SharedWatch;
    const uint8 Present = PlayersAtReturnGate();
    if (bCancel || (Watch.Votes & (1 << Seat)))
    {
        ClearReturnVotes(TEXT("cancel"));
        return;
    }
    if (Watch.Votes & ~Present)
    {
        ClearReturnVotes(TEXT("walk_off"));
    }
    if (!(Present & (1 << Seat)))
    {
        Player.ClientStationFeedback(TEXT("Stand on the walking floor at the purple Academy return gate."));
        return;
    }
    Watch.Votes |= 1 << Seat;
    State->ForceNetUpdate();
    UE_LOG(LogRiverlightWatchGame, Display, TEXT("Riverlight shared-watch event=vote region=watch role=%s mask=%u grounded=1"),
        *Player.ArrivalCallsign.ToString(), Watch.Votes);
    if (Watch.Votes != 3)
    {
        return;
    }
    if (PlayersAtReturnGate() != 3 || State->IsPulseActive())
    {
        ClearReturnVotes(TEXT("gate_or_pulse_busy"));
        Player.ClientStationFeedback(TEXT("Wait for pulse contact and stand together at the return gate."));
        return;
    }

    FileRegionalDiversion();
    if (State->GetPhase() == ERiverlightWatchPhase::Diverted
        && State->Snapshot.Surveyor == Lark.ToString() && State->Snapshot.Interceptor == Tern.ToString()
        && !Watch.Proof.IsValid())
    {
        ClearReturnVotes(TEXT("pair_write_pending"));
        for (const auto& Operator : RegionalSeats)
        {
            Operator->ClientStationFeedback(TEXT("Pulse hit. Both journals need confirmation. Press H together to retry and return."));
        }
        return;
    }
    if (!RegionalJourney->TravelWatch(*GetWorld(), false, RegionalJourney->WatchProfile, *RegionalSeats[0], *RegionalSeats[1]))
    {
        ClearReturnVotes(TEXT("travel_failed"));
        Player.ClientStationFeedback(TEXT("The Academy could not open. Vote again at the return gate."));
    }
}

void ARiverlightWatchGameMode::FileRegionalDiversion()
{
    auto* State = GetGameState<ARiverlightWatchState>();
    if (!RegionalJourney || RegionalJourney->bPending || !State || State->GetPhase() != ERiverlightWatchPhase::Diverted
        || State->Snapshot.Surveyor != Lark.ToString() || State->Snapshot.Interceptor != Tern.ToString()
        || State->Snapshot.SharedWatch.Proof.IsValid())
    {
        return;
    }

    auto& Watch = State->Snapshot.SharedWatch;
    const FString First = RiverlightWaterfrontJournal::SlotName(RegionalJourney->WatchProfile, 0);
    const FString Second = RiverlightWaterfrontJournal::SlotName(RegionalJourney->WatchProfile, 1);
    const FGuid& Session = RegionalJourney->Session;
    const bool bConfirmed = RiverlightWaterfrontJournal::RecordWatchPair(*this, First, Second, Watch.Outing, Session);
    if (bConfirmed)
    {
        Watch.Proof = Watch.Outing;
        Watch.ProofSession = Session;
        State->ForceNetUpdate();
    }
    UE_LOG(LogRiverlightWatchGame, Display,
        TEXT("Riverlight shared-watch event=%s outcome=pulse_hit sequence=%d session=%s outing=%s slot1=%s slot2=%s"),
        bConfirmed ? TEXT("pair_confirmed") : TEXT("pair_write_pending"), State->GetSequence(),
        *Session.ToString(EGuidFormats::Digits), *Watch.Outing.ToString(EGuidFormats::Digits), *First, *Second);
}

void ARiverlightWatchGameMode::PreLogin(const FString& Options, const FString& Address,
    const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
    Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
    if (!ErrorMessage.IsEmpty())
    {
        return;
    }
    if (bRegionalRequested)
    {
        if (!RegionalJourney || RegionalJourney->bPending || RegionalSeats[1] || RegionalJourney->IsWatchGuestInTransit()
            || !RiverlightSharedEarthTravel::IsLoopback(Address)
            || UGameplayStatics::ParseOption(Options, TEXT("WaterfrontSeat")) != TEXT("Beacon")
            || UGameplayStatics::HasOption(Options, TEXT("WatchCallsign")))
        {
            ErrorMessage = TEXT("Use F8 from the local Academy to join the vacant Beacon / Tern seat.");
        }
        return;
    }

    const FName Callsign = ReadCallsign(Options);
    if (Callsign.IsNone())
    {
        ErrorMessage = TEXT("Coastal Watch accepts the Lark and Tern stations.");
    }
    else if (ActiveCallsigns.Contains(Callsign))
    {
        ErrorMessage = TEXT("That Coastal Watch station already has an operator.");
    }
}

FString ARiverlightWatchGameMode::InitNewPlayer(APlayerController* NewPlayer, const FUniqueNetIdRepl& UniqueId,
    const FString& Options, const FString& Portal)
{
    auto* Operator = Cast<ARiverlightWatchController>(NewPlayer);
    if (bRegionalRequested)
    {
        if (!RegionalJourney || RegionalJourney->bPending || !Operator || Operator->IsLocalController() || RegionalSeats[1]
            || RegionalJourney->IsWatchGuestInTransit()
            || UGameplayStatics::ParseOption(Options, TEXT("WaterfrontSeat")) != TEXT("Beacon"))
        {
            return TEXT("The regional Beacon / Tern seat is unavailable.");
        }
        Operator->ArrivalCallsign = Tern;
        const FString Error = Super::InitNewPlayer(NewPlayer, UniqueId, Options, Portal);
        if (Error.IsEmpty())
        {
            AttachRegionalSeat(*Operator, 1);
        }
        return Error;
    }
    if (Operator && FParse::Param(FCommandLine::Get(), TEXT("RiverlightWatchHeadless"))
        && UGameplayStatics::ParseOption(Options, TEXT("WatchCallsign")).Equals(TEXT("Authority"), ESearchCase::IgnoreCase))
    {
        // Remote admission rejects this callsign in PreLogin. The local host has no gameplay seat.
        Operator->ArrivalCallsign = TEXT("Authority");
        FString Error = Super::InitNewPlayer(NewPlayer, UniqueId, Options, Portal);
        bHeadlessObserver = Error.IsEmpty();
        if (bHeadlessObserver)
        {
            Operator->GetPlayerState<APlayerState>()->SetPlayerName(TEXT("Authority"));
            UE_LOG(LogRiverlightWatchGame, Display, TEXT("Riverlight Watch headless loopback authority ready"));
        }
        return Error;
    }
    const FName Callsign = ReadCallsign(Options);
    if (!Operator || Callsign.IsNone() || ActiveCallsigns.Contains(Callsign))
    {
        return TEXT("The requested Coastal Watch station is unavailable.");
    }

    Operator->ArrivalCallsign = Callsign;
    FString Error = Super::InitNewPlayer(NewPlayer, UniqueId, Options, Portal);
    if (Error.IsEmpty())
    {
        if (auto* PlayerState = Operator->GetPlayerState<APlayerState>())
        {
            PlayerState->SetPlayerName(Callsign.ToString());
        }
        ActiveCallsigns.Add(Callsign);
        bHadFullCrew |= ActiveCallsigns.Num() == 2;
    }
    return Error;
}

AActor* ARiverlightWatchGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
    if (GetNetMode() == NM_Standalone && GetGameInstance()->GetSubsystem<URiverlightEarthJourney>()->IsReturningToCoast())
    {
        if (!SurveyReturnStart)
        {
            FActorSpawnParameters Spawn;
            Spawn.ObjectFlags |= RF_Transient;
            SurveyReturnStart = GetWorld()->SpawnActor<APlayerStart>(URiverlightEarthJourney::CoastArrival, FRotator::ZeroRotator, Spawn);
        }
        if (SurveyReturnStart)
        {
            return SurveyReturnStart;
        }
    }
    if (const auto* Operator = Cast<ARiverlightWatchController>(Player))
    {
        for (TActorIterator<APlayerStart> Start(GetWorld()); Start; ++Start)
        {
            if (Start->PlayerStartTag == Operator->ArrivalCallsign)
            {
                return *Start;
            }
        }
    }
    return Super::ChoosePlayerStart_Implementation(Player);
}

bool ARiverlightWatchGameMode::MustSpectate_Implementation(APlayerController* Controller) const
{
    const auto* Operator = Cast<ARiverlightWatchController>(Controller);
    return (Operator && Operator->ArrivalCallsign == TEXT("Authority")) || Super::MustSpectate_Implementation(Controller);
}

void ARiverlightWatchGameMode::PostLogin(APlayerController* NewPlayer)
{
    Super::PostLogin(NewPlayer);
    if (auto* State = GetGameState<ARiverlightWatchState>())
    {
        State->NotifyPlayerJoined(*NewPlayer);
    }
    if (!bRegionalRequested)
    {
        GetGameInstance()->GetSubsystem<URiverlightEarthJourney>()->TrackArrival(*NewPlayer, ERiverlightJourneySite::Coast);
    }
}

void ARiverlightWatchGameMode::Logout(AController* Exiting)
{
    if (auto* Operator = Cast<ARiverlightWatchController>(Exiting))
    {
        if (RegionalJourney)
        {
            for (auto& Seat : RegionalSeats)
            {
                if (Seat == Operator)
                {
                    Seat = nullptr;
                    ClearReturnVotes(TEXT("seat_left"));
                }
            }
        }
        ActiveCallsigns.Remove(Operator->ArrivalCallsign);
        if (auto* State = GetGameState<ARiverlightWatchState>())
        {
            State->NotifyPlayerLeft(*Operator);
        }
    }
    Super::Logout(Exiting);
    if (bHeadlessObserver && bHadFullCrew && ActiveCallsigns.IsEmpty())
    {
        FTimerDelegate Shutdown;
        Shutdown.BindWeakLambda(this, [this]()
        {
            if (ActiveCallsigns.IsEmpty())
            {
                UE_LOG(LogRiverlightWatchGame, Display, TEXT("Riverlight Watch host exiting after both operators disconnected"));
                FPlatformMisc::RequestExit(false);
            }
        });
        GetWorldTimerManager().SetTimer(EmptyHostTimer, Shutdown, 0.65f, false);
    }
}

void ARiverlightWatchController::SetupInputComponent()
{
    Super::SetupInputComponent();
    PlayerInput->SetMouseSensitivity(1.0f);
    InputComponent->BindAxis(TEXT("Forward"), this, &ThisClass::Forward);
    InputComponent->BindAxis(TEXT("Right"), this, &ThisClass::Strafe);
    InputComponent->BindAxis(TEXT("MouseX"), this, &ThisClass::LookYaw);
    InputComponent->BindAxis(TEXT("MouseY"), this, &ThisClass::LookPitch);
    InputComponent->BindAxis(TEXT("LookX"), this, &ThisClass::StickYaw);
    InputComponent->BindAxis(TEXT("LookY"), this, &ThisClass::StickPitch);
    InputComponent->BindAction(TEXT("Jump"), IE_Pressed, this, &ThisClass::Jump);
    InputComponent->BindAction(TEXT("Jump"), IE_Released, this, &ThisClass::StopJump);
    InputComponent->BindAction(TEXT("ChargeOut"), IE_Pressed, this, &ThisClass::Survey);
    InputComponent->BindAction(TEXT("ChargeIn"), IE_Pressed, this, &ThisClass::PreviousSurveySample);
    InputComponent->BindAction(TEXT("DojoJab"), IE_Pressed, this, &ThisClass::Intercept);
    if (ARiverlightLunarCombat::IsEnabled(*GetWorld()))
    {
        InputComponent->BindAction(TEXT("DojoKick"), IE_Pressed, this, &ThisClass::LunarKick);
        InputComponent->BindAction(TEXT("Cancel"), IE_Pressed, this, &ThisClass::BeginLunarGuard);
        InputComponent->BindAction(TEXT("Cancel"), IE_Released, this, &ThisClass::EndLunarGuard);
        InputComponent->BindAction(TEXT("SkyPressure"), IE_Pressed, this, &ThisClass::ToggleLunarAirPressure);
    }
    InputComponent->BindAction(TEXT("TravelWatch"), IE_Pressed, this, &ThisClass::ReturnToAcademy);
    if (GetWorld()->GetMapName().EndsWith(TEXT("CoastalWatch")))
    {
        InputComponent->BindAction(TEXT("Cancel"), IE_Pressed, this, &ThisClass::CancelAcademyVote);
    }
    InputComponent->BindAction(TEXT("TravelEarthSurvey"), IE_Pressed, this, &ThisClass::TravelEarthSurvey);
    InputComponent->BindAction(TEXT("TravelUpperAir"), IE_Pressed, this, &ThisClass::TravelUpperAir);
    InputComponent->BindAction(TEXT("TravelCoastalTraverse"), IE_Pressed, this, &ThisClass::TravelCoastalTraverse);
    InputComponent->BindAction(TEXT("Reset"), IE_Pressed, this, &ThisClass::ApproachCoastalStation);
    InputComponent->BindAction(TEXT("ProfileFrames"), IE_Pressed, this, &ThisClass::ToggleCoastalFrameCapture);
    InputComponent->BindAction(TEXT("DojoFormsLesson"), IE_Pressed, this, &ThisClass::UseCoastalRelay);
    InputComponent->BindAction(TEXT("FlightToggle"), IE_Pressed, this, &ThisClass::ToggleFlightMode);
    InputComponent->BindAction(TEXT("BoardAircraft"), IE_Pressed, this, &ThisClass::ToggleVehicleSeat);
    if (URiverlightVRoidAppearance::IsKeelguardEnabled(*GetWorld()))
    {
        InputComponent->BindKey(EKeys::I, IE_Pressed, this, &ThisClass::ServiceKeelguard);
    }

    const auto BindFlightHold = [this](const FName Action, void (ARiverlightUpperAirPilot::*SetUpperAir)(bool),
        void (ARiverlightCoastalTraversePilot::*SetTraverse)(bool), void (ARiverlightOrbitalCraft::*SetOrbital)(bool),
        void (ARiverlightCoastalCourier::*SetCourier)(bool), void (URiverlightDojoFlight::*SetPersonal)(bool))
    {
        for (const EInputEvent Event : {IE_Pressed, IE_Released})
        {
            FInputActionBinding Binding(Action, Event);
            Binding.ActionDelegate.GetDelegateForManualSet().BindWeakLambda(this,
                [this, SetUpperAir, SetTraverse, SetOrbital, SetCourier, SetPersonal, Event]()
            {
                if (auto* Pilot = Cast<ARiverlightUpperAirPilot>(GetPawn()))
                {
                    (Pilot->*SetUpperAir)(Event == IE_Pressed);
                }
                else if (auto* Traverse = Cast<ARiverlightCoastalTraversePilot>(GetPawn()))
                {
                    (Traverse->*SetTraverse)(Event == IE_Pressed);
                }
                else if (auto* Craft = Cast<ARiverlightOrbitalCraft>(GetPawn()); Craft && SetOrbital)
                {
                    (Craft->*SetOrbital)(Event == IE_Pressed);
                }
                else if (auto* Courier = Cast<ARiverlightCoastalCourier>(GetPawn()); Courier && SetCourier)
                {
                    (Courier->*SetCourier)(Event == IE_Pressed);
                }
                else if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()); Fighter && SetPersonal)
                {
                    if (auto* Flight = Fighter->GetDojoFlight())
                    {
                        const bool bHeld = Event == IE_Pressed;
                        if (!bHeld || Flight->IsInFlight())
                        {
                            (Flight->*SetPersonal)(bHeld);
                        }
                        if (SetPersonal == &URiverlightDojoFlight::SetDescentHeld
                            && (!bHeld || (!Flight->IsInFlight() && FindLunarCombat())))
                        {
                            Fighter->SetDojoCrouch(bHeld);
                        }
                    }
                }
            });
            InputComponent->AddActionBinding(MoveTemp(Binding));
        }
    };
    BindFlightHold(TEXT("FlightDescent"), &ARiverlightUpperAirPilot::SetDescentHeld,
        &ARiverlightCoastalTraversePilot::SetDescentHeld, &ARiverlightOrbitalCraft::SetDescentHeld,
        &ARiverlightCoastalCourier::SetDescentHeld, &URiverlightDojoFlight::SetDescentHeld);
    BindFlightHold(TEXT("FlightBoost"), &ARiverlightUpperAirPilot::SetBoostHeld,
        &ARiverlightCoastalTraversePilot::SetBoostHeld, nullptr, nullptr, &URiverlightDojoFlight::SetBoostHeld);
    BindFlightHold(TEXT("FlightBrake"), &ARiverlightUpperAirPilot::SetBrakeHeld,
        &ARiverlightCoastalTraversePilot::SetBrakeHeld, &ARiverlightOrbitalCraft::SetBrakeHeld,
        &ARiverlightCoastalCourier::SetBrakeHeld, &URiverlightDojoFlight::SetBrakeHeld);
}

void ARiverlightWatchController::FlushPressedKeys()
{
    Super::FlushPressedKeys();
    ClearLunarInput();
    if (auto* Pilot = Cast<ARiverlightUpperAirPilot>(GetPawn()))
    {
        Pilot->ClearFlightInput();
    }
    else if (auto* Traverse = Cast<ARiverlightCoastalTraversePilot>(GetPawn()))
    {
        Traverse->ClearFlightInput();
    }
    else if (auto* Craft = Cast<ARiverlightOrbitalCraft>(GetPawn()))
    {
        Craft->ClearFlightInput();
    }
    else if (auto* Courier = Cast<ARiverlightCoastalCourier>(GetPawn()))
    {
        Courier->ClearFlightInput();
    }
}

void ARiverlightWatchController::OnUnPossess()
{
    ClearLunarInput();
    Super::OnUnPossess();
}

void ARiverlightWatchController::ClearLunarInput()
{
    if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()))
    {
        EndLunarGuard();
        Fighter->ClearDojoMovement();
        Fighter->SetDojoCrouch(false);
        Fighter->StopJumping();
        if (auto* Flight = Fighter->GetDojoFlight())
        {
            Flight->ClearInput();
        }
    }
}

void ARiverlightWatchController::Forward(float Value)
{
    if (auto* Pilot = Cast<ARiverlightUpperAirPilot>(GetPawn()))
    {
        Pilot->FlightAxisForward(Value);
    }
    else if (auto* Traverse = Cast<ARiverlightCoastalTraversePilot>(GetPawn()))
    {
        Traverse->FlightAxisForward(Value);
    }
    else if (auto* Craft = Cast<ARiverlightOrbitalCraft>(GetPawn()))
    {
        Craft->FlightAxisForward(Value);
    }
    else if (auto* Courier = Cast<ARiverlightCoastalCourier>(GetPawn()))
    {
        Courier->FlightAxisForward(Value);
    }
    else if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()))
    {
        if (auto* Flight = Fighter->GetDojoFlight(); Flight && Flight->IsInFlight())
        {
            Flight->SetForward(Value);
        }
        else
        {
            Fighter->SubmitDojoForward(Value);
        }
    }
    else if (GetPawn() && Value != 0.f)
    {
        GetPawn()->AddMovementInput(FRotator(0, GetControlRotation().Yaw, 0).Vector(), Value);
    }
}

void ARiverlightWatchController::Strafe(float Value)
{
    if (auto* Pilot = Cast<ARiverlightUpperAirPilot>(GetPawn()))
    {
        Pilot->FlightAxisRight(Value);
    }
    else if (auto* Traverse = Cast<ARiverlightCoastalTraversePilot>(GetPawn()))
    {
        Traverse->FlightAxisRight(Value);
    }
    else if (auto* Craft = Cast<ARiverlightOrbitalCraft>(GetPawn()))
    {
        Craft->FlightAxisRight(Value);
    }
    else if (auto* Courier = Cast<ARiverlightCoastalCourier>(GetPawn()))
    {
        Courier->FlightAxisRight(Value);
    }
    else if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()))
    {
        if (auto* Flight = Fighter->GetDojoFlight(); Flight && Flight->IsInFlight())
        {
            Flight->SetRight(Value);
        }
        else
        {
            Fighter->SubmitDojoRight(Value);
        }
    }
    else if (GetPawn() && Value != 0.f)
    {
        GetPawn()->AddMovementInput(FRotator(0, GetControlRotation().Yaw + 90.0, 0).Vector(), Value);
    }
}

void ARiverlightWatchController::LookYaw(float Value) { AddYawInput(Value * 0.13f); }
void ARiverlightWatchController::LookPitch(float Value) { AddPitchInput(-Value * 0.13f); }
void ARiverlightWatchController::StickYaw(float Value) { AddYawInput(Value * GetWorld()->GetDeltaSeconds() * 108.f); }
void ARiverlightWatchController::StickPitch(float Value) { AddPitchInput(Value * GetWorld()->GetDeltaSeconds() * 88.f); }

void ARiverlightWatchController::Jump()
{
    if (auto* Courier = Cast<ARiverlightCoastalCourier>(GetPawn()))
    {
        Courier->SetClimbHeld(true);
        return;
    }
    if (auto* Craft = Cast<ARiverlightOrbitalCraft>(GetPawn()))
    {
        Craft->SetClimbHeld(true);
        return;
    }
    if (auto* Pilot = Cast<ARiverlightUpperAirPilot>(GetPawn()); Pilot && Pilot->IsInFlight())
    {
        Pilot->SetClimbHeld(true);
        return;
    }
    if (auto* Pilot = Cast<ARiverlightCoastalTraversePilot>(GetPawn()); Pilot && Pilot->IsInFlight())
    {
        Pilot->SetClimbHeld(true);
        return;
    }
    if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()))
    {
        if (auto* Flight = Fighter->GetDojoFlight(); Flight && Flight->IsInFlight())
        {
            Flight->SetClimbHeld(true);
        }
        else if (Fighter->AllowsMovement())
        {
            Fighter->Jump();
        }
        return;
    }
    if (ACharacter* Walker = GetCharacter())
    {
        Walker->Jump();
    }
}

void ARiverlightWatchController::StopJump()
{
    if (auto* Craft = Cast<ARiverlightOrbitalCraft>(GetPawn()))
    {
        Craft->SetClimbHeld(false);
    }
    else if (auto* Pilot = Cast<ARiverlightUpperAirPilot>(GetPawn()))
    {
        Pilot->SetClimbHeld(false);
    }
    else if (auto* Traverse = Cast<ARiverlightCoastalTraversePilot>(GetPawn()))
    {
        Traverse->SetClimbHeld(false);
    }
    else if (auto* Courier = Cast<ARiverlightCoastalCourier>(GetPawn()))
    {
        Courier->SetClimbHeld(false);
    }
    else if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()))
    {
        if (auto* Flight = Fighter->GetDojoFlight())
        {
            Flight->SetClimbHeld(false);
        }
    }
    if (ACharacter* Walker = GetCharacter())
    {
        Walker->StopJumping();
    }
}

void ARiverlightWatchController::Survey()
{
    if (auto* Sky = FindLunarAirCombat())
    {
        ShowLocalFeedback(Sky->TryPulse());
        return;
    }
    auto* CoastalMode = GetWorld()->GetAuthGameMode<ARiverlightCoastalTraverseMode>();
    if (CoastalMode && CoastalMode->HandleCourierSurvey(*this))
    {
        return;
    }
    if (auto* Pilot = Cast<ARiverlightCoastalTraversePilot>(GetPawn()))
    {
        FString Message = Pilot->HasCompletedRoute() ? FString() : Pilot->RecordStation();
        if (Pilot->HasCompletedRoute())
        {
            Message = CoastalMode && CoastalMode->FileJournal() ? TEXT("Traverse filed. Press U to return to Coastal Watch.")
                : TEXT("Traverse complete. Press E again to retry saving the journal.");
        }
        ShowLocalFeedback(Message);
        return;
    }
    if (auto* Pilot = Cast<ARiverlightUpperAirPilot>(GetPawn()))
    {
        ShowLocalFeedback(Pilot->TryMeasureBeacon());
        return;
    }
    if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightEarthSurveyGameMode>())
    {
        Mode->SelectSample(*this, 1);
        return;
    }
    if (const auto* State = GetWorld()->GetGameState<ARiverlightWatchState>())
    {
        ServerUseStation(true, State->GetSequence());
    }
}

void ARiverlightWatchController::PreviousSurveySample()
{
    if (auto* Sky = FindLunarAirCombat())
    {
        ShowLocalFeedback(Sky->ToggleAimAssist());
    }
    else if (auto* Court = FindLunarCombat())
    {
        if (auto* Rival = Court->GetGroundRival())
        {
            Rival->ToggleRivalPressure();
            ShowLocalFeedback(Rival->GetFeedback());
        }
    }
    else if (auto* Pilot = Cast<ARiverlightCoastalTraversePilot>(GetPawn()))
    {
        Pilot->FaceDestination();
    }
    else if (auto* Courier = Cast<ARiverlightCoastalCourier>(GetPawn()))
    {
        Courier->FaceDestination();
    }
    else if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightEarthSurveyGameMode>())
    {
        Mode->SelectSample(*this, -1);
    }
}

void ARiverlightWatchController::TravelEarthSurvey()
{
    if (GetNetMode() != NM_Standalone)
    {
        return;
    }
    auto* Journey = GetGameInstance()->GetSubsystem<URiverlightEarthJourney>();
    if (auto* Survey = GetWorld()->GetAuthGameMode<ARiverlightEarthSurveyGameMode>())
    {
        if (!Survey->UseLunarTransfer(*this))
        {
            Journey->DepartDeck(*this);
        }
    }
    else if (GetWorld()->GetAuthGameMode<ARiverlightWatchGameMode>())
    {
        Journey->DepartCoast(*this, ERiverlightJourneySite::EarthDeck);
    }
}

void ARiverlightWatchController::TravelUpperAir()
{
    if (GetNetMode() != NM_Standalone)
    {
        return;
    }
    auto* Journey = GetGameInstance()->GetSubsystem<URiverlightEarthJourney>();
    if (Cast<ARiverlightUpperAirPilot>(GetPawn()))
    {
        Journey->DepartUpperAir(*this);
    }
    else if (Cast<ARiverlightCoastalTraversePilot>(GetPawn()))
    {
        Journey->DepartCoastalTraverse(*this);
    }
    else if (GetWorld()->GetAuthGameMode<ARiverlightWatchGameMode>())
    {
        Journey->DepartCoast(*this, ERiverlightJourneySite::UpperAir);
    }
}

void ARiverlightWatchController::TravelCoastalTraverse()
{
    if (GetWorld()->GetAuthGameMode<ARiverlightWatchGameMode>())
    {
        GetGameInstance()->GetSubsystem<URiverlightEarthJourney>()->DepartCoast(*this, ERiverlightJourneySite::CoastalTraverse);
    }
}

void ARiverlightWatchController::ApproachCoastalStation()
{
    if (auto* Court = FindLunarCombat(false); Court && Cast<ARiverlightDojoFighter>(GetPawn()))
    {
        ClearLunarInput();
        Court->Reset(*this);
    }
    else if (auto* Pilot = Cast<ARiverlightCoastalTraversePilot>(GetPawn()))
    {
        ShowLocalFeedback(Pilot->ToggleApproach());
    }
    else if (auto* Courier = Cast<ARiverlightCoastalCourier>(GetPawn()))
    {
        ShowLocalFeedback(Courier->ToggleApproach());
    }
}

void ARiverlightWatchController::UseCoastalRelay()
{
    if (auto* Court = FindLunarCombat(false); Court && Cast<ARiverlightDojoFighter>(GetPawn()))
    {
        Court->Start(*this);
    }
    else if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightCoastalTraverseMode>())
    {
        Mode->UseCourierRelay(*this);
    }
}

void ARiverlightWatchController::ToggleCoastalFrameCapture()
{
    if (FParse::Param(FCommandLine::Get(), TEXT("RiverlightArtStills")))
    {
        FScreenshotRequest::RequestScreenshot(
            FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Screenshots/RiverlightArt.png")), true, true);
        return;
    }
#if CSV_PROFILER
    if (!GetWorld()->GetAuthGameMode<ARiverlightCoastalTraverseMode>() || !FParse::Param(FCommandLine::Get(), TEXT("RiverlightProfile")))
    {
        return;
    }
    FCsvProfiler* Profiler = FCsvProfiler::Get();
    if (FCsvProfiler::IsCapturing())
    {
        Profiler->EndCapture();
    }
    else if (!Profiler->IsWritingFile())
    {
        Profiler->BeginCapture(-1, FString(), FString::Printf(TEXT("Riverlight-Coastal-%s.csv"), *FDateTime::UtcNow().ToString()));
    }
#endif
}

void ARiverlightWatchController::ToggleFlightMode()
{
    if (auto* Pilot = Cast<ARiverlightUpperAirPilot>(GetPawn()))
    {
        Pilot->ToggleFlight();
    }
    else if (auto* Traverse = Cast<ARiverlightCoastalTraversePilot>(GetPawn()))
    {
        Traverse->ToggleFlight();
    }
    else if (auto* Courier = Cast<ARiverlightCoastalCourier>(GetPawn()))
    {
        ShowLocalFeedback(Courier->ToggleFlight());
    }
    else if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightEarthSurveyGameMode>())
    {
        auto* Court = Mode->GetLunarCombat();
        if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()); Fighter && Court)
        {
            if (auto* Flight = Fighter->GetDojoFlight(); Flight && (Court->IsActiveFor(*this) || Court->CanFlyFromBase(*this)))
            {
                Flight->ToggleFlight();
                ShowLocalFeedback(Flight->GetStatus());
            }
            else
            {
                ShowLocalFeedback(Court->IsPursuit() ? TEXT("Walk east to the ridge gate. T starts pursuit.")
                    : TEXT("Walk to the marked lunar court. T starts practice."));
            }
            return;
        }
        Mode->ToggleOrbitalFlight(*this);
    }
}

void ARiverlightWatchController::ToggleVehicleSeat()
{
    if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightCoastalTraverseMode>())
    {
        Mode->ToggleCourierSeat(*this);
    }
    else if (auto* EarthMode = GetWorld()->GetAuthGameMode<ARiverlightEarthSurveyGameMode>())
    {
        EarthMode->BoardOrLeaveOrbitalCraft(*this);
    }
}

void ARiverlightWatchController::ServiceKeelguard()
{
    if (auto* Survey = GetWorld()->GetAuthGameMode<ARiverlightEarthSurveyGameMode>())
    {
        Survey->ServiceKeelguard(*this);
    }
}

void ARiverlightWatchController::Intercept()
{
    if (auto* Sky = FindLunarAirCombat())
    {
        ShowLocalFeedback(Sky->TryMelee());
        return;
    }
    if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()); Fighter && FindLunarCombat())
    {
        Fighter->TryStrike(ERiverlightDojoStrike::Jab);
        return;
    }
    if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightEarthSurveyGameMode>())
    {
        Mode->FireOrbitalPulse(*this);
        return;
    }
    if (const auto* State = GetWorld()->GetGameState<ARiverlightWatchState>())
    {
        ServerUseStation(false, State->GetSequence());
    }
}

void ARiverlightWatchController::LunarKick()
{
    if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()); Fighter && FindLunarCombat())
    {
        Fighter->TryStrike(ERiverlightDojoStrike::RoundKick);
    }
}

void ARiverlightWatchController::BeginLunarGuard()
{
    if (auto* Sky = FindLunarAirCombat())
    {
        Sky->SetGuard(true);
    }
    else if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()); Fighter && FindLunarCombat())
    {
        Fighter->SetGuard(true);
    }
}

void ARiverlightWatchController::EndLunarGuard()
{
    if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()))
    {
        Fighter->SetGuard(false);
        if (auto* Court = FindLunarCombat(false))
        {
            if (auto* Sky = Court->GetSkyCombat())
            {
                Sky->SetGuard(false);
            }
        }
    }
}

void ARiverlightWatchController::ToggleLunarAirPressure()
{
    if (auto* Sky = FindLunarAirCombat())
    {
        ShowLocalFeedback(Sky->TogglePressure());
    }
}

ARiverlightLunarCombat* ARiverlightWatchController::FindLunarCombat(bool bRequireActive) const
{
    const UWorld* World = GetWorld();
    const auto* Mode = World ? World->GetAuthGameMode<ARiverlightEarthSurveyGameMode>() : nullptr;
    auto* Court = Mode ? Mode->GetLunarCombat() : nullptr;
    return Court && (!bRequireActive || Court->IsActiveFor(*this)) ? Court : nullptr;
}

ARiverlightSkyCombat* ARiverlightWatchController::FindLunarAirCombat() const
{
    const auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn());
    const auto* Flight = Fighter ? Fighter->GetDojoFlight() : nullptr;
    auto* Court = Flight && Flight->IsInFlight() ? FindLunarCombat() : nullptr;
    return Court ? Court->GetSkyCombat() : nullptr;
}

void ARiverlightWatchController::ServerUseStation_Implementation(bool bSurvey, int32 ExpectedSequence)
{
    if (auto* State = GetWorld()->GetGameState<ARiverlightWatchState>())
    {
        ClientStationFeedback(bSurvey ? State->TrySurvey(*this, ExpectedSequence) : State->TryIntercept(*this, ExpectedSequence));
    }
}

void ARiverlightWatchController::ClientStationFeedback_Implementation(const FString& Message)
{
    ShowLocalFeedback(Message);
}

void ARiverlightWatchController::ShowLocalFeedback(const FString& Message)
{
    Feedback = Message;
    FeedbackUntil = GetWorld()->GetTimeSeconds() + 3.5;
}

FString ARiverlightWatchController::GetOperatorFeedback() const
{
    return GetWorld()->GetTimeSeconds() < FeedbackUntil ? Feedback : FString();
}

void ARiverlightWatchController::CancelAcademyVote()
{
    const auto* State = GetWorld()->GetGameState<ARiverlightWatchState>();
    if (State && State->GetSharedWatch().bEnabled && State->GetSharedWatch().Votes)
    {
        ServerAcademyVote(State->GetSharedWatch().Outing, true);
    }
}

void ARiverlightWatchController::ServerAcademyVote_Implementation(FGuid Outing, bool bCancel)
{
    if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightWatchGameMode>())
    {
        Mode->VoteForAcademy(*this, Outing, bCancel);
    }
}

void ARiverlightWatchController::ReturnToAcademy()
{
    const auto* State = GetWorld()->GetGameState<ARiverlightWatchState>();
    if (State && State->GetSharedWatch().bEnabled)
    {
        ServerAcademyVote(State->GetSharedWatch().Outing, false);
        return;
    }
    if (GetNetMode() == NM_Standalone && GetWorld()->GetAuthGameMode<ARiverlightWatchGameMode>())
    {
        if (!GetGameInstance()->GetSubsystem<URiverlightEarthJourney>()->ReturnToAcademy(*this))
        {
            UGameplayStatics::OpenLevel(this, TEXT("/Game/Maps/AcademyDojo"));
        }
    }
}

void ARiverlightWatchHUD::DrawHUD()
{
    Super::DrawHUD();
    const auto* State = GetWorld()->GetGameState<ARiverlightWatchState>();
    const auto* Player = Cast<ARiverlightWatchController>(GetOwningPlayerController());
    if (!Canvas || !Player || !State)
    {
        return;
    }

    const auto* Identity = Player->GetPlayerState<APlayerState>();
    const FString Callsign = Identity ? Identity->GetPlayerName() : FString();
    const float Scale = Canvas->SizeY / 720.f;
    const float Margin = 20 * Scale;
    const float TextX = Margin + 11 * Scale;
    const FLinearColor Ink(0.022f, 0.044f, 0.053f, 0.91f);
    const FLinearColor Cream(0.99f, 0.94f, 0.81f);
    const FLinearColor Teal(0.56f, 1.0f, 0.90f);
    const FLinearColor Amber(1.0f, 0.79f, 0.47f);
    UFont* Font = GEngine->GetLargeFont();
    const bool bDiverted = State->GetPhase() == ERiverlightWatchPhase::Diverted;
    const auto* Journey = GetGameInstance()->GetSubsystem<URiverlightEarthJourney>();
    const auto& Watch = State->GetSharedWatch();
    const bool bAcademyTraveller = !Watch.bEnabled && Journey->HasAcademyTraveller();
    const float Panel = FMath::Min(520 * Scale, Canvas->SizeX - 2 * Margin);
    DrawRect(Ink, Margin, Margin, Panel, 124 * Scale);
    DrawRect(bAcademyTraveller || bDiverted ? Teal : Amber, Margin, Margin, 3 * Scale, 124 * Scale);
    if (bAcademyTraveller)
    {
        const bool bSurveySaved = Journey->HasCompletedAcademySurvey();
        const bool bOrbitRoute = Journey->HasAcademyOrbitalTraveller();
        const bool bDebriefSaved = Journey->HasCompletedAcademyOrbit();
        const bool bExpeditionSaved = Journey->HasAcademyExpeditionCompleted();
        DrawText(TEXT("Coastal Watch  |  Ironreed"), Cream, TextX, Margin + 7 * Scale, Font, 1.22f * Scale);
        DrawText(bExpeditionSaved ? TEXT("Lunar pursuit filed") : bDebriefSaved ? TEXT("Orbital debrief saved")
            : bSurveySaved ? TEXT("Upper Air survey saved") : TEXT("Upper Air departure"), Teal,
            TextX, Margin + 38 * Scale, Font, 1.08f * Scale);
        DrawText(bExpeditionSaved ? TEXT("Press H to take the journal back to the Academy.")
            : bSurveySaved && bOrbitRoute && !bDebriefSaved ? TEXT("Press O for the 400 km deck, or H for the Academy.")
            : bSurveySaved || bDebriefSaved ? TEXT("Press H to return to the Academy.")
            : TEXT("Walk to the Survey terminal and press U."),
            Cream, TextX, Margin + 67 * Scale, Font, 0.95f * Scale);
        DrawText(FString::Printf(TEXT("%d HP"), Journey->GetAcademyHealth()), Teal, TextX, Margin + 96 * Scale, Font, 0.91f * Scale);
    }
    else
    {
        DrawText(FString::Printf(TEXT("Coastal Watch  |  %s"), *Callsign), Cream, TextX, Margin + 7 * Scale, Font, 1.22f * Scale);
        DrawText(State->GetWatchStatus(), bDiverted ? Teal : Amber, TextX, Margin + 38 * Scale, Font, 1.08f * Scale);
        DrawText(State->GetWatchReadout(), Cream, TextX, Margin + 67 * Scale, Font, 0.95f * Scale);
        DrawText(FString::Printf(TEXT("%d / 2 connected"), State->GetConnectedPlayers()),
            Teal, TextX, Margin + 96 * Scale, Font, 0.91f * Scale);
    }

    if (Watch.bEnabled)
    {
        const float Top = Margin + 132 * Scale;
        DrawRect(Ink, Margin, Top, Panel, 92 * Scale);
        DrawText(TEXT("Mooring / Lark surveys E   |   Beacon / Tern intercepts J"),
            Cream, TextX, Top + 6 * Scale, Font, 0.84f * Scale);
        DrawText(FString::Printf(TEXT("Purple return gate H   |   Lark %s   Tern %s"),
            Watch.Votes & 1 ? TEXT("ready") : TEXT("wait"), Watch.Votes & 2 ? TEXT("ready") : TEXT("wait")),
            Teal, TextX, Top + 32 * Scale, Font, 0.84f * Scale);
        DrawText(Watch.Proof.IsValid()
            ? FString::Printf(TEXT("Watch pair filed %s"), *Watch.Proof.ToString(EGuidFormats::Digits).Left(12))
            : bDiverted ? TEXT("Diversion confirmed   |   Journal pair pending")
                        : FString::Printf(TEXT("Sequence %d   |   Return gate between original spawns"), State->GetSequence()),
            Teal, TextX, Top + 58 * Scale, Font, 0.84f * Scale);
        if (Watch.Proof.IsValid() && Watch.Proof != LastDrawnProof)
        {
            LastDrawnProof = Watch.Proof;
            UE_LOG(LogRiverlightWatchGame, Display,
                TEXT("Riverlight shared-watch event=local_pair_view role=%s outing=%s session=%s"),
                *Callsign, *Watch.Proof.ToString(EGuidFormats::Digits), *Watch.ProofSession.ToString(EGuidFormats::Digits));
        }
    }
    const float Y = Canvas->SizeY - 85 * Scale;
    DrawRect(Ink, Margin, Y, Panel, 66 * Scale);
    DrawRect(Teal, Margin, Y, 3 * Scale, 66 * Scale);
    const FString Feedback = Player->GetOperatorFeedback();
    const bool bSurvey = Callsign == Lark.ToString();
    const bool bStandalone = Player->GetNetMode() == NM_Standalone;
    const TCHAR* Prompt = bStandalone ? TEXT("O Earth Survey   |   U Upper Air Course   |   N Coastal Traverse")
        : bSurvey ? TEXT("Survey station   |   WASD to approach   |   E to track")
        : TEXT("Deflection station   |   WASD to approach   |   J to launch");
    DrawText(Prompt, Cream, TextX, Y + 8 * Scale, Font, 0.99f * Scale);
    const TCHAR* Help = bStandalone ? TEXT("Mouse looks   |   H returns to the Academy")
        : TEXT("Mouse looks   |   Coordinate with the other operator");
    DrawText(Feedback.IsEmpty() ? Help : Feedback, Teal, TextX, Y + 34 * Scale, Font, 0.94f * Scale);

    if (State->IsThreatActive())
    {
        const FVector Screen = Project(State->GetThreatPosition());
        if (Screen.Z > 0 && Screen.X >= 0 && Screen.Y >= 0 && Screen.X < Canvas->SizeX && Screen.Y < Canvas->SizeY)
        {
            const FLinearColor Mark = bDiverted ? Teal : Amber;
            DrawLine(Screen.X - 9 * Scale, Screen.Y, Screen.X + 9 * Scale, Screen.Y, Mark, 2 * Scale);
            DrawLine(Screen.X, Screen.Y - 9 * Scale, Screen.X, Screen.Y + 9 * Scale, Mark, 2 * Scale);
        }
    }

    if (!Callsign.IsEmpty() && State->GetSequence() != LastDrawnSequence)
    {
        LastDrawnSequence = State->GetSequence();
        UE_LOG(LogRiverlightWatchGame, Display,
            TEXT("Riverlight watch event=local_view callsign=%s round=%d sequence=%d phase_id=%d connected=%d"),
            *Callsign, State->GetRoundId(), LastDrawnSequence, static_cast<int32>(State->GetPhase()), State->GetConnectedPlayers());
    }
}
