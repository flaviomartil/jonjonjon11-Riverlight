#include "RiverlightOrbitalCrewMode.h"
#include "RiverlightLunarJourney.h"
#include "RiverlightLunarScene.h"

#include "RiverlightEarthSurveyScene.h"
#include "RiverlightOrbitalCraft.h"
#include "RiverlightOrbitalConvoy.h"
#include "RiverlightOrbitalCrewController.h"
#include "RiverlightOrbitalIntercept.h"
#include "RiverlightSharedWaterfront.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerState.h"
#include "HAL/PlatformFileManager.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightOrbitalCrew, Log, All);

namespace
{
    const FVector& CrewBerth = RiverlightEarthSurveyScene::CraftBerth;
    constexpr uint8 FullCrew = 3;
    constexpr uint8 FullContactMask = 7;
    constexpr uint8 ReturnAction = 5;
    constexpr double AxisExpirySeconds = 0.45;
    constexpr double MinimumAxesInterval = 0.012;
    constexpr double MinimumActionInterval = 0.12;

    FString SeatOption(const FString& Options)
    {
        return UGameplayStatics::ParseOption(Options, TEXT("OrbitSeat"));
    }

    int32 ParseSeat(const FString& Options)
    {
        const FString Name = SeatOption(Options);
        return Name.Equals(TEXT("Pilot"), ESearchCase::IgnoreCase) ? 0
            : Name.Equals(TEXT("Systems"), ESearchCase::IgnoreCase) ? 1 : INDEX_NONE;
    }

    int32 ParseReturningSeat(const FString& Options)
    {
        return UGameplayStatics::ParseOption(Options, TEXT("WaterfrontSeat")).Equals(TEXT("Beacon"), ESearchCase::IgnoreCase)
            ? 1 : INDEX_NONE;
    }

    const TCHAR* AcademySeatName(int32 Seat)
    {
        return Seat == 0 ? TEXT("Mooring") : TEXT("Beacon");
    }

    FString CheckpointDirectory(const FRiverlightOrbitalCrewFrame& Frame)
    {
        const TCHAR* Directory = Frame.bLargeBody ? TEXT("OrbitalLargeBodyCheckpoints")
            : Frame.bConvoy ? TEXT("OrbitalConvoyCheckpoints") : TEXT("OrbitalCrewCheckpoints");
        return FPaths::ProjectSavedDir() / Directory;
    }

    bool ValidSlot(const FString& Slot)
    {
        if (Slot.IsEmpty() || Slot.Len() > 40)
        {
            return false;
        }
        for (const TCHAR Character : Slot)
        {
            const bool bAsciiLetter = (Character >= 'A' && Character <= 'Z') || (Character >= 'a' && Character <= 'z');
            if (!(bAsciiLetter || (Character >= '0' && Character <= '9') || Character == '-' || Character == '_'))
            {
                return false;
            }
        }
        return true;
    }

    FString EncodeOutcome(int32 Sortie, bool bCleared, double Clearance)
    {
        return FString::Printf(TEXT("RIVERLIGHT_ORBITAL_CREW\nschema=1\nsortie=%d\noutcome=%s\nclearance_m=%.5f\n"),
            Sortie, bCleared ? TEXT("clear") : TEXT("breach"), Clearance);
    }

    bool DecodeOutcome(const FString& Contents, int32& Sortie, bool& bCleared, double& Clearance)
    {
        TArray<FString> Lines;
        Contents.TrimEnd().ParseIntoArrayLines(Lines);
        if (Lines.Num() != 5 || Lines[0] != TEXT("RIVERLIGHT_ORBITAL_CREW") || Lines[1] != TEXT("schema=1")
            || !Lines[2].StartsWith(TEXT("sortie=")) || !Lines[4].StartsWith(TEXT("clearance_m="))
            || !LexTryParseString(Sortie, *Lines[2].RightChop(7)) || !LexTryParseString(Clearance, *Lines[4].RightChop(12)))
        {
            return false;
        }
        bCleared = Lines[3] == TEXT("outcome=clear");
        return Sortie >= 1 && Sortie < MAX_int32 && FMath::IsFinite(Clearance) && Clearance >= 0.0 && Clearance <= 10000.0
            && (bCleared || Lines[3] == TEXT("outcome=breach"))
            && Contents.Equals(EncodeOutcome(Sortie, bCleared, Clearance), ESearchCase::CaseSensitive);
    }

    FString EncodeLargeBodyOutcome(const FRiverlightOrbitalCrewFrame& Frame)
    {
        return FString::Printf(TEXT("RIVERLIGHT_ORBITAL_LARGE_BODY\nschema=1\nsortie=%d\noutcome=%s\nclearance_m=%.5f\nrim_clearance_m=%.5f\ndeflection_contacts=%d\n"),
            Frame.Sortie, Frame.bCleared ? TEXT("clear") : TEXT("breach"), Frame.ClearanceM,
            Frame.RimClearanceM, Frame.DeflectionContacts);
    }

    bool DecodeLargeBodyOutcome(const FString& Contents, const ARiverlightOrbitalIntercept& Mission,
        FRiverlightOrbitalCrewFrame& Result)
    {
        TArray<FString> Lines;
        Contents.TrimEnd().ParseIntoArrayLines(Lines);
        if (Lines.Num() != 7 || Lines[0] != TEXT("RIVERLIGHT_ORBITAL_LARGE_BODY") || Lines[1] != TEXT("schema=1")
            || !Lines[2].StartsWith(TEXT("sortie=")) || !Lines[4].StartsWith(TEXT("clearance_m="))
            || !Lines[5].StartsWith(TEXT("rim_clearance_m=")) || !Lines[6].StartsWith(TEXT("deflection_contacts="))
            || !LexTryParseString(Result.Sortie, *Lines[2].RightChop(7))
            || !LexTryParseString(Result.ClearanceM, *Lines[4].RightChop(12))
            || !LexTryParseString(Result.RimClearanceM, *Lines[5].RightChop(16))
            || !LexTryParseString(Result.DeflectionContacts, *Lines[6].RightChop(20)))
        {
            return false;
        }

        Result.bCleared = Lines[3] == TEXT("outcome=clear");
        const double Threshold = Mission.GetProtectedRadiusM();
        const double RoundingMargin = 0.00002;
        return Result.Sortie >= 1 && Result.Sortie < MAX_int32
            && FMath::IsFinite(Result.ClearanceM) && Result.ClearanceM >= 0.0 && Result.ClearanceM <= 10000.0
            && FMath::IsFinite(Result.RimClearanceM)
            && FMath::IsNearlyEqual(Result.ClearanceM - Mission.GetTargetRadiusM(), Result.RimClearanceM, RoundingMargin)
            && Result.DeflectionContacts >= 0 && Result.DeflectionContacts <= 100
            && (Result.bCleared ? Result.RimClearanceM >= Threshold - RoundingMargin
                : Lines[3] == TEXT("outcome=breach") && Result.RimClearanceM <= Threshold + RoundingMargin)
            && Contents.Equals(EncodeLargeBodyOutcome(Result), ESearchCase::CaseSensitive);
    }

    FString EncodeConvoyOutcome(const FRiverlightOrbitalCrewFrame& Frame)
    {
        return FString::Printf(TEXT("RIVERLIGHT_ORBITAL_CONVOY\nschema=2\nsortie=%d\noutcome=%s\nclearance_m=%.5f\nsafe_mask=%u\nbreach_mask=%u\nescorted=%u\n"),
            Frame.Sortie, Frame.bCleared ? TEXT("clear") : TEXT("breach"), Frame.ClearanceM,
            Frame.SafeMask, Frame.BreachMask, Frame.Escorted);
    }

    bool DecodeConvoyOutcome(const FString& Contents, FRiverlightOrbitalCrewFrame& Result)
    {
        TArray<FString> Lines;
        Contents.TrimEnd().ParseIntoArrayLines(Lines);
        if (Lines.Num() != 8 || Lines[0] != TEXT("RIVERLIGHT_ORBITAL_CONVOY") || Lines[1] != TEXT("schema=2")
            || !Lines[2].StartsWith(TEXT("sortie=")) || !Lines[4].StartsWith(TEXT("clearance_m="))
            || !Lines[5].StartsWith(TEXT("safe_mask=")) || !Lines[6].StartsWith(TEXT("breach_mask=")) || !Lines[7].StartsWith(TEXT("escorted=")))
        {
            return false;
        }
        int32 Safe = 0, Breach = 0, Escorted = 0;
        if (!LexTryParseString(Result.Sortie, *Lines[2].RightChop(7)) || !LexTryParseString(Result.ClearanceM, *Lines[4].RightChop(12))
            || !LexTryParseString(Safe, *Lines[5].RightChop(10)) || !LexTryParseString(Breach, *Lines[6].RightChop(12))
            || !LexTryParseString(Escorted, *Lines[7].RightChop(9)) || Result.Sortie < 1 || Result.Sortie == MAX_int32
            || !FMath::IsFinite(Result.ClearanceM) || Result.ClearanceM < 0 || Result.ClearanceM > 10000
            || Safe < 0 || Safe > FullContactMask || Breach < 0 || Breach > FullContactMask || (Safe & Breach))
        {
            return false;
        }
        Result.bCleared = Lines[3] == TEXT("outcome=clear") && Safe == FullContactMask && Breach == 0 && Escorted == 3;
        Result.bFailed = Lines[3] == TEXT("outcome=breach") && Breach != 0 && Escorted == 0;
        if (!Result.bCleared && !Result.bFailed)
        {
            return false;
        }
        Result.SafeMask = static_cast<uint8>(Safe);
        Result.BreachMask = static_cast<uint8>(Breach);
        Result.Escorted = static_cast<uint8>(Escorted);
        return Contents.Equals(EncodeConvoyOutcome(Result), ESearchCase::CaseSensitive);
    }
}

ARiverlightOrbitalCrewState::ARiverlightOrbitalCrewState()
{
    PrimaryActorTick.bCanEverTick = true;
    SetNetUpdateFrequency(30.0f);
    SetMinNetUpdateFrequency(12.0f);
}

void ARiverlightOrbitalCrewState::BeginPlay()
{
    Super::BeginPlay();
    EnsureScene();
}

void ARiverlightOrbitalCrewState::EnsureScene()
{
    // A newly joined viewport needs the authoritative scenario before building its local backdrop.
    if (bCrewSceneAllowed && !bCrewSceneBuilt && (HasAuthority() || Frame.Revision > 0))
    {
        BuildRiverlightEarthSurveyScene(*GetWorld(), Frame.bLargeBody);
        if (Frame.IsLunar())
        {
            BuildRiverlightLunarCrewEarthBerth(*GetWorld());
            BuildRiverlightLunarScene(*GetWorld(), ARiverlightLunarJourney::GetMoonOrigin(), false, false, true);
            LunarVisual = GetWorld()->SpawnActor<ARiverlightLunarJourney>();
            if (LunarVisual)
            {
                LunarVisual->InitializeCruiseVisual(RiverlightLunarRoute::CruiseView);
            }
        }
        bCrewSceneBuilt = true;
    }
}

void ARiverlightOrbitalCrewState::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (LunarVisual)
    {
        const bool bToMoon = Frame.LunarStage == ELunarCrewStage::Outbound;
        const auto Reading = RiverlightLunarTransfer::Sample(
            Frame.GetLunarPlaySeconds(GetServerWorldTimeSeconds()) * RiverlightLunarTransfer::ModelSecondsPerPlaySecond,
            bToMoon);
        LunarVisual->SetCruiseVisual(Frame.IsLunarCruise(), bToMoon, Reading);
    }
}

void ARiverlightOrbitalCrewState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ARiverlightOrbitalCrewState, Frame);
    DOREPLIFETIME(ARiverlightOrbitalCrewState, Craft);
    DOREPLIFETIME(ARiverlightOrbitalCrewState, Contacts);
    DOREPLIFETIME(ARiverlightOrbitalCrewState, Convoy);
}

const TCHAR* ARiverlightOrbitalCrewState::SeatName(int32 Seat)
{
    return Seat == 0 ? TEXT("Pilot") : Seat == 1 ? TEXT("Systems") : TEXT("Authority");
}

const TCHAR* ARiverlightOrbitalCrewState::ContactName(int32 Index)
{
    const TCHAR* Names[] = {TEXT("Amber"), TEXT("Cobalt"), TEXT("Violet")};
    return Index >= 0 && Index < UE_ARRAY_COUNT(Names) ? Names[Index] : TEXT("Unknown");
}

const TCHAR* ARiverlightOrbitalCrewState::PhaseName(EOrbitalCrewPhase Phase)
{
    switch (Phase)
    {
    case EOrbitalCrewPhase::Ready: return TEXT("ready");
    case EOrbitalCrewPhase::Flight: return TEXT("flight");
    case EOrbitalCrewPhase::Paused: return TEXT("paused");
    case EOrbitalCrewPhase::Review: return TEXT("review");
    case EOrbitalCrewPhase::Waiting: return TEXT("waiting");
    }
    return TEXT("waiting");
}

void ARiverlightOrbitalCrewState::Publish(const TCHAR* Event, const FString& Details)
{
    ++Frame.Revision;
    ForceNetUpdate();
    Log(Event, Details);
}

void ARiverlightOrbitalCrewState::Log(const TCHAR* Event, const FString& Details) const
{
    FString Objective = Frame.bConvoy ? FString::Printf(
        TEXT(" scenario=convoy selected=%u tracked_mask=%u safe_mask=%u breach_mask=%u escorted=%u"),
        Frame.Selected, Frame.TrackedMask, Frame.SafeMask, Frame.BreachMask, Frame.Escorted) : FString();
    if (Frame.IsLunar())
    {
        Objective = FString::Printf(TEXT(" scenario=lunar lunar_stage=%s aboard=%u samples=%u grounded=%u votes=%u shared_leg=%d session=%s"),
            *UEnum::GetValueAsString(Frame.LunarStage), Frame.LunarSeats, Frame.LunarSamples, Frame.LunarGrounded,
            Frame.ReturnVotes, Frame.SharedLeg, *Frame.SharedSession.ToString(EGuidFormats::Digits));
    }
    if (Frame.bLargeBody)
    {
        Objective = FString::Printf(TEXT(" scenario=large_body deflection_contacts=%d"), Frame.DeflectionContacts);
        if (Frame.bCleared || Frame.bFailed)
        {
            Objective += FString::Printf(TEXT(" rim_clearance_m=%.5f"), Frame.RimClearanceM);
        }
    }
    UE_LOG(LogRiverlightOrbitalCrew, Display,
        TEXT("Riverlight orbital_crew event=%s sortie=%d revision=%d phase=%s seat_mask=%u tracked=%d cleared=%d failed=%d clearance_m=%.5f reset_votes=%u axes_epoch=%d%s%s%s"),
        Event, Frame.Sortie, Frame.Revision, PhaseName(Frame.Phase), Frame.SeatMask, Frame.bTracked, Frame.bCleared,
        Frame.bFailed, Frame.ClearanceM, Frame.ResetVotes, Frame.AxesEpoch, *Objective,
        Details.IsEmpty() ? TEXT("") : TEXT(" "), *Details);
}

void ARiverlightOrbitalCrewState::OnRep_Frame()
{
    if (HasActorBegunPlay())
    {
        EnsureScene();
    }
    Log(TEXT("replica"), TEXT("reason=replicated"));
}

ARiverlightOrbitalCrewMode::ARiverlightOrbitalCrewMode()
{
    DefaultPawnClass = nullptr;
    PlayerControllerClass = ARiverlightOrbitalCrewController::StaticClass();
    GameStateClass = ARiverlightOrbitalCrewState::StaticClass();
    HUDClass = ARiverlightOrbitalCrewHUD::StaticClass();
    bStartPlayersAsSpectators = true;
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;
}

void ARiverlightOrbitalCrewMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
    const FString Scenario = UGameplayStatics::ParseOption(Options, TEXT("OrbitScenario"));
    bLunarRequested = Scenario.Equals(TEXT("Lunar"), ESearchCase::IgnoreCase);
    Super::InitGame(MapName, Options, ErrorMessage);
    if (!ErrorMessage.IsEmpty())
    {
        return;
    }
    bConvoyScenario = Scenario.Equals(TEXT("Convoy"), ESearchCase::IgnoreCase);
    bLargeBodyScenario = Scenario.Equals(TEXT("LargeBody"), ESearchCase::IgnoreCase);
    const FString Session = UGameplayStatics::ParseOption(Options, TEXT("RiverlightEarthSession"));
    if (Session.IsEmpty())
    {
        if (bLunarRequested) { ErrorMessage = TEXT("Lunar Survey opens at the shared Earth berth."); }
        return;
    }
    auto* EarthSession = GetGameInstance()->GetSubsystem<URiverlightSharedEarthSession>();
    if (!EarthSession || !MapName.EndsWith(TEXT("EarthSurvey")) || (!bConvoyScenario && !bLargeBodyScenario && !bLunarRequested)
        || (bLunarRequested && (MapName != TEXT("EarthSurvey") || !UGameplayStatics::HasOption(Options, TEXT("listen"))))
        || !EarthSession->OpenSortie(Session, UGameplayStatics::ParseOption(Options, TEXT("WaterfrontProfile")),
            bLargeBodyScenario, bLunarRequested, GetWorld()))
    {
        ErrorMessage = TEXT("A shared sortie opens from the Academy's orbital berth.");
        return;
    }
    Journey = EarthSession;
    bLunarScenario = bLunarRequested;
    bUseSeamlessTravel = true;
}

void ARiverlightOrbitalCrewMode::InitGameState()
{
    Super::InitGameState();
    if (auto* State = GetGameState<ARiverlightOrbitalCrewState>())
    {
        State->bCrewSceneAllowed = !bLunarRequested || bLunarScenario;
        State->Frame.bConvoy = bConvoyScenario;
        if (bLunarScenario) { State->Frame.LunarStage = ELunarCrewStage::EarthDeparture; }
        State->Frame.bLargeBody = bLargeBodyScenario;
        if (Journey)
        {
            State->Frame.SharedSession = Journey->Session;
            State->Frame.SharedLeg = Journey->Leg;
        }
    }
}

void ARiverlightOrbitalCrewMode::BeginPlay()
{
    Super::BeginPlay();
    if (bLunarRequested && !bLunarScenario)
    {
        UE_LOG(LogRiverlightOrbitalCrew, Warning, TEXT("Lunar Survey opens at the shared Earth berth. Trusted Harbor arrival required."));
        return;
    }
    auto* State = GetGameState<ARiverlightOrbitalCrewState>();
    if (!State)
    {
        UE_LOG(LogRiverlightOrbitalCrew, Error, TEXT("Riverlight orbital_crew event=host_failed reason=missing_crew_state"));
        return;
    }
    State->Craft = bLunarScenario
        ? GetWorld()->SpawnActor<ARiverlightLunarCrewCraft>(CrewBerth, FRotator::ZeroRotator)
        : GetWorld()->SpawnActor<ARiverlightOrbitalCraft>(CrewBerth, FRotator::ZeroRotator);
    if (!State->Craft)
    {
        State->Log(TEXT("host_failed"), TEXT("reason=craft_or_mission_spawn"));
        return;
    }

    State->Craft->EnableCrewControl();
    for (int32 Index = 0; Index < State->GetContactCount(); ++Index)
    {
        auto* Contact = GetWorld()->SpawnActor<ARiverlightOrbitalIntercept>(FVector::ZeroVector, FRotator::ZeroRotator);
        if (!Contact)
        {
            State->Log(TEXT("host_failed"), TEXT("reason=contact_spawn"));
            return;
        }
        if (bConvoyScenario)
        {
            Contact->ConfigureConvoyContact(Index);
        }
        else if (bLargeBodyScenario)
        {
            Contact->ConfigureLargeBody();
        }
        Contact->BindEmitter(*State->Craft);
        State->Contacts.Add(Contact);
    }
    if (bConvoyScenario)
    {
        State->Convoy = GetWorld()->SpawnActor<ARiverlightOrbitalConvoy>(FVector::ZeroVector, FRotator::ZeroRotator);
        if (!State->Convoy)
        {
            State->Log(TEXT("host_failed"), TEXT("reason=convoy_spawn"));
            return;
        }
    }
    if (!Journey)
    {
        RestoreCheckpoint(*State);
    }
    State->Publish(TEXT("host_ready"), FString::Printf(TEXT("headless=%d"),
        FParse::Param(FCommandLine::Get(), TEXT("RiverlightOrbitHeadless"))));
}

void ARiverlightOrbitalCrewMode::HandleStartingNewPlayer_Implementation(APlayerController*)
{
    // The shared craft remains authority-driven and both seats view the same simulated actor.
}

void ARiverlightOrbitalCrewMode::PreLogin(const FString& Options, const FString& Address,
    const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
    Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
    if (bLunarRequested && !bLunarScenario)
    {
        ErrorMessage = TEXT("Lunar Survey opens at the shared Earth berth.");
        return;
    }
    if (!ErrorMessage.IsEmpty())
    {
        return;
    }
    const int32 Seat = Journey ? ParseReturningSeat(Options) : ParseSeat(Options);
    if (Journey && (!(Address == TEXT("127.0.0.1") || Address.StartsWith(TEXT("127.0.0.1:"))) || Journey->bPending))
    {
        ErrorMessage = TEXT("This shared sortie only accepts an unoccupied Beacon seat from this PC.");
        return;
    }
    if (Seat == INDEX_NONE)
    {
        ErrorMessage = Journey ? TEXT("Rejoin the shared sortie as Beacon.") : TEXT("Orbital Crew accepts the Pilot and Systems seats.");
    }
    else if (SeatOwner(Seat) || (bLunarScenario && Journey->IsLunarGuestInTransit()))
    {
        ErrorMessage = TEXT("That Kestrel seat is occupied.");
    }
}

FString ARiverlightOrbitalCrewMode::InitNewPlayer(APlayerController* NewPlayer, const FUniqueNetIdRepl& UniqueId,
    const FString& Options, const FString& Portal)
{
    auto* Crew = Cast<ARiverlightOrbitalCrewController>(NewPlayer);
    if (bLunarRequested && !bLunarScenario)
    {
        return TEXT("Lunar Survey opens at the shared Earth berth.");
    }
    const bool bObserverLogin = !Journey && FParse::Param(FCommandLine::Get(), TEXT("RiverlightOrbitHeadless"))
        && SeatOption(Options).Equals(TEXT("Authority"), ESearchCase::IgnoreCase);
    const int32 Seat = Journey ? ParseReturningSeat(Options) : ParseSeat(Options);
    if (!Crew || (bObserverLogin ? AuthorityObserver != nullptr : Seat == INDEX_NONE || SeatOwner(Seat))
        || (Journey && (Crew->IsLocalController() || Journey->bPending || (bLunarScenario && Journey->IsLunarGuestInTransit()))))
    {
        return TEXT("The requested Kestrel seat is unavailable.");
    }
    const FString Error = Super::InitNewPlayer(NewPlayer, UniqueId, Options, Portal);
    if (!Error.IsEmpty())
    {
        return Error;
    }
    if (bObserverLogin)
    {
        bHeadlessAuthority = true;
        AuthorityObserver = Crew;
    }
    AttachCrewSeat(*Crew, Seat);
    return FString();
}

void ARiverlightOrbitalCrewMode::AttachCrewSeat(ARiverlightOrbitalCrewController& Player, int32 Seat)
{
    if (Seat == 0)
    {
        Pilot = &Player;
        LastAxesSerial = 0;
    }
    else if (Seat == 1)
    {
        Systems = &Player;
    }
    Player.SetCrewSeat(Seat);
    if (auto* Identity = Player.GetPlayerState<APlayerState>())
    {
        Identity->SetPlayerName(ARiverlightOrbitalCrewState::SeatName(Seat));
    }
}

void ARiverlightOrbitalCrewMode::HandleSeamlessTravelPlayer(AController*& Controller)
{
    const auto* Previous = Cast<ARiverlightSharedWaterfrontController>(Controller);
    const int32 Seat = Previous ? Previous->GetProfile().Seat : INDEX_NONE;
    if (bLunarRequested && (!bLunarScenario || !Previous || (Seat != 0 && Seat != 1) || SeatOwner(Seat)
        || (Seat == 1 && !Journey->TakeLunarGuest(*Previous))))
    {
        if (Controller) { Controller->Destroy(); }
        return;
    }
    Super::HandleSeamlessTravelPlayer(Controller);
    if (!Journey || (Seat != 0 && Seat != 1) || SeatOwner(Seat))
    {
        return;
    }
    if (auto* Crew = Cast<ARiverlightOrbitalCrewController>(Controller); Crew && Crew->IsLocalController() == (Seat == 0))
    {
        if (auto* State = GetGameState<ARiverlightOrbitalCrewState>())
        {
            AttachCrewSeat(*Crew, Seat);
            ActivateCrewSeat(*Crew, *State, true);
        }
    }
}

void ARiverlightOrbitalCrewMode::PostLogin(APlayerController* NewPlayer)
{
    Super::PostLogin(NewPlayer);
    auto* Crew = Cast<ARiverlightOrbitalCrewController>(NewPlayer);
    auto* State = GetGameState<ARiverlightOrbitalCrewState>();
    if (!State || !Crew || !OwnsSeat(*Crew))
    {
        return;
    }
    ActivateCrewSeat(*Crew, *State, false);
}

void ARiverlightOrbitalCrewMode::ActivateCrewSeat(ARiverlightOrbitalCrewController& Player, ARiverlightOrbitalCrewState& State,
    bool bTravelArrival)
{
    const int32 Seat = Player.GetCrewSeat();
    GetWorldTimerManager().ClearTimer(ExitTimer);
    if (bLunarScenario && bTravelArrival && Player.GetPawn())
    {
        APawn* OldPawn = Player.GetPawn();
        Player.UnPossess();
        OldPawn->Destroy();
    }
    State.Frame.SeatMask |= static_cast<uint8>(1 << Seat);
    if (bLunarScenario && (State.Frame.LunarStage == ELunarCrewStage::EarthDeparture || bTravelArrival))
    {
        State.Frame.LunarSeats |= 1 << Seat;
    }
    LastActionReceived[Seat] = -1.0;
    State.Publish(TEXT("seat_join"), FString::Printf(TEXT("seat=%s"), ARiverlightOrbitalCrewState::SeatName(Seat)));
    if (Journey)
    {
        const auto* Identity = Player.GetPlayerState<APlayerState>();
        LogDefense(State.Frame, TEXT("crew_seat"), Seat, FString::Printf(TEXT("player_id=%d connection=%s"),
            Identity ? Identity->GetPlayerId() : INDEX_NONE, bTravelArrival ? TEXT("travel") : TEXT("reconnect")));
    }
    ReconcileCrew(State);
}

void ARiverlightOrbitalCrewMode::Logout(AController* Exiting)
{
    if (const auto* Crew = Cast<ARiverlightOrbitalCrewController>(Exiting); Crew && OwnsSeat(*Crew))
    {
        auto* State = GetGameState<ARiverlightOrbitalCrewState>();
        const int32 Seat = Crew->GetCrewSeat();
        if (Seat == 0)
        {
            Pilot = nullptr;
        }
        else
        {
            Systems = nullptr;
        }
        if (bLunarScenario && Crew->GetPawn())
        {
            Crew->GetPawn()->Destroy();
        }
        if (State)
        {
            const uint8 SeatBit = static_cast<uint8>(1 << Seat);
            State->Frame.SeatMask &= ~SeatBit;
            State->Frame.ResetVotes &= ~SeatBit;
            State->Frame.ReturnVotes &= ~SeatBit;
            if (bLunarScenario)
            {
                State->Frame.ReturnVotes = 0;
                State->Frame.LunarGrounded &= ~SeatBit;
            }
            State->Publish(TEXT("seat_leave"), FString::Printf(TEXT("seat=%s"), ARiverlightOrbitalCrewState::SeatName(Seat)));
            ReconcileCrew(*State);
            if (bHeadlessAuthority && bHadFullCrew && State->Frame.SeatMask == 0)
            {
                GetWorldTimerManager().SetTimer(ExitTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
                {
                    if (const auto* Current = GetGameState<ARiverlightOrbitalCrewState>(); Current && Current->Frame.SeatMask == 0)
                    {
                        Current->Log(TEXT("host_exit"), TEXT("reason=crew_disconnected"));
                        FPlatformMisc::RequestExit(false);
                    }
                }), 0.8f, false);
            }
        }
    }
    Super::Logout(Exiting);
}

ARiverlightOrbitalCrewController* ARiverlightOrbitalCrewMode::SeatOwner(int32 Seat) const
{
    return Seat == 0 ? Pilot.Get() : Seat == 1 ? Systems.Get() : nullptr;
}

bool ARiverlightOrbitalCrewMode::OwnsSeat(const ARiverlightOrbitalCrewController& Player) const
{
    return SeatOwner(Player.GetCrewSeat()) == &Player;
}

void ARiverlightOrbitalCrewMode::ReconcileCrew(ARiverlightOrbitalCrewState& State)
{
    auto& Frame = State.Frame;
    if (Frame.SeatMask == FullCrew)
    {
        bHadFullCrew = true;
        if (Frame.Phase == EOrbitalCrewPhase::Waiting)
        {
            Frame.Phase = EOrbitalCrewPhase::Ready;
            State.Publish(TEXT("frame"), TEXT("reason=crew_ready"));
        }
        else if (Frame.Phase == EOrbitalCrewPhase::Paused)
        {
            SetPaused(State, false);
        }
    }
    else if (Frame.Phase == EOrbitalCrewPhase::Flight)
    {
        SetPaused(State, true);
    }
    else if (Frame.Phase == EOrbitalCrewPhase::Ready)
    {
        Frame.Phase = EOrbitalCrewPhase::Waiting;
        State.Publish(TEXT("frame"), TEXT("reason=seat_missing"));
    }
}

void ARiverlightOrbitalCrewMode::ClearPilotControls(ARiverlightOrbitalCrewState& State)
{
    AppliedAxes = FVector2f::ZeroVector;
    AppliedHolds = 0;
    LastAxesReceived = -1.0;
    if (State.Craft)
    {
        State.Craft->ClearFlightInput();
    }
}

void ARiverlightOrbitalCrewMode::SetPaused(ARiverlightOrbitalCrewState& State, bool bPaused)
{
    if (State.Frame.IsLunar())
    {
        if (State.Frame.IsLunarCruise())
        {
            const double Now = State.GetServerWorldTimeSeconds();
            State.Frame.LunarClock = State.Frame.GetLunarPlaySeconds(Now);
            State.Frame.LunarClockStart = Now;
        }
        State.Frame.Phase = bPaused ? EOrbitalCrewPhase::Paused : EOrbitalCrewPhase::Flight;
        State.Craft->SetCrewPaused(bPaused);
        ResetLunarControls(State);
        State.Publish(bPaused ? TEXT("lunar_pause") : TEXT("lunar_resume"));
        return;
    }
    ClearPilotControls(State);
    State.Craft->SetCrewPaused(bPaused);
    for (const auto& Contact : State.Contacts)
    {
        Contact->SetCrewPaused(bPaused);
    }
    if (State.Convoy)
    {
        State.Convoy->SetEscortPaused(bPaused);
    }
    State.Frame.Phase = bPaused ? EOrbitalCrewPhase::Paused : EOrbitalCrewPhase::Flight;
    ++State.Frame.AxesEpoch;
    const FVector Craft = State.Craft->GetActorLocation();
    const auto* Mission = State.GetMission();
    const FVector Target = Mission->GetTargetPosition();
    State.Publish(bPaused ? TEXT("pause") : TEXT("resume"), FString::Printf(
        TEXT("sim_s=%.6f craft_x_cm=%.3f craft_y_cm=%.3f craft_z_cm=%.3f target_x_cm=%.3f target_y_cm=%.3f target_z_cm=%.3f"),
        Mission->GetSortieTimeSeconds(), Craft.X, Craft.Y, Craft.Z, Target.X, Target.Y, Target.Z));
}

void ARiverlightOrbitalCrewMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    auto* State = GetGameState<ARiverlightOrbitalCrewState>();
    if (!State || !State->Craft)
    {
        return;
    }
    if (State->Frame.Phase == EOrbitalCrewPhase::Flight && LastAxesReceived >= 0.0
        && GetWorld()->GetTimeSeconds() - LastAxesReceived > AxisExpirySeconds)
    {
        ClearPilotControls(*State);
        State->Log(TEXT("axes_expired"), TEXT("seat=Pilot"));
    }
    if (State->Frame.IsLunar())
    {
        TickLunar(*State);
    }
    else if (State->Frame.Phase == EOrbitalCrewPhase::Flight && State->GetMission())
    {
        UpdateObjective(*State);
    }
}

void ARiverlightOrbitalCrewMode::UpdateObjective(ARiverlightOrbitalCrewState& State)
{
    auto& Frame = State.Frame;
    const auto* Mission = State.GetMission();
    if (Frame.bLargeBody && Frame.DeflectionContacts != Mission->GetDeflectionContactCount())
    {
        Frame.DeflectionContacts = Mission->GetDeflectionContactCount();
        State.Publish(TEXT("body_contact"));
    }
    if (Frame.bConvoy && (!Journey || Mission->IsActiveSortie()))
    {
        UpdateConvoyObjective(State);
    }
    else if (!Frame.bCleared && !Frame.bFailed && (Mission->HasClearedCorridor() || Mission->HasFailedCorridor()))
    {
        Frame.bCleared = Mission->HasClearedCorridor();
        Frame.bFailed = Mission->HasFailedCorridor();
        Frame.ClearanceM = Mission->GetCrossingClearanceM();
        if (Frame.bLargeBody)
        {
            Frame.RimClearanceM = Mission->GetProjectedRimClearanceM();
        }
        State.Publish(TEXT("outcome"), TEXT("reason=physical_crossing"));
    }
    if ((Frame.bCleared || Frame.bFailed || (Journey && !Mission->IsActiveSortie())) && State.Craft->IsDocked())
    {
        ClearPilotControls(State);
        ++Frame.AxesEpoch;
        Frame.Phase = EOrbitalCrewPhase::Review;
        StopObjective(State);
        State.Publish(TEXT("review"), TEXT("reason=recovered"));
        if (!Journey)
        {
            SaveCheckpoint(State);
        }
    }
}

void ARiverlightOrbitalCrewMode::UpdateConvoyObjective(ARiverlightOrbitalCrewState& State)
{
    auto& Frame = State.Frame;
    if (!State.Convoy || Frame.bCleared || Frame.bFailed)
    {
        return;
    }
    for (int32 Index = 0; Index < State.Contacts.Num(); ++Index)
    {
        const auto* Contact = State.GetContact(Index);
        const uint8 Bit = static_cast<uint8>(1u << Index);
        if (((Frame.SafeMask | Frame.BreachMask) & Bit) || (!Contact->HasClearedCorridor() && !Contact->HasFailedCorridor()))
        {
            continue;
        }
        const bool bSafe = Contact->HasClearedCorridor();
        if (bSafe)
        {
            Frame.SafeMask |= Bit;
        }
        else
        {
            Frame.BreachMask |= Bit;
        }
        const double Clearance = Contact->GetCrossingClearanceM();
        Frame.ClearanceM = Frame.ClearanceM < 0 ? Clearance : FMath::Min(Frame.ClearanceM, Clearance);
        State.Publish(TEXT("contact_crossing"), FString::Printf(TEXT("contact=%d safe=%d contact_clearance_m=%.5f"),
            Index, bSafe, Clearance));
    }
    State.Convoy->SetCorridorState(Frame.SafeMask == FullContactMask, Frame.BreachMask != 0);
    const uint8 Escorted = static_cast<uint8>(FMath::Clamp(State.Convoy->GetEscortedCount(), 0, 3));
    if (Escorted != Frame.Escorted)
    {
        Frame.Escorted = Escorted;
        State.Publish(TEXT("escort_progress"));
    }
    if (State.Convoy->HasArrived() || State.Convoy->WasHalted())
    {
        Frame.bCleared = State.Convoy->HasArrived() && Frame.SafeMask == FullContactMask && Frame.BreachMask == 0;
        Frame.bFailed = State.Convoy->WasHalted();
        State.Publish(TEXT("escort_outcome"), Frame.bCleared ? TEXT("reason=convoy_arrived") : TEXT("reason=corridor_breach"));
    }
}

void ARiverlightOrbitalCrewMode::StopObjective(ARiverlightOrbitalCrewState& State)
{
    for (const auto& Contact : State.Contacts)
    {
        Contact->EndSortie();
    }
    if (State.Convoy)
    {
        State.Convoy->StopEscort();
    }
}

void ARiverlightOrbitalCrewMode::ReceiveAxes(ARiverlightOrbitalCrewController& Player, float Forward, float Right, uint8 Holds,
    float Yaw, float Pitch, int32 ExpectedEpoch, int32 Serial)
{
    auto* State = GetGameState<ARiverlightOrbitalCrewState>();
    if (!State || &Player != Pilot.Get() || !State->Craft || State->Frame.Phase != EOrbitalCrewPhase::Flight
        || (State->Frame.IsLunar() && (State->Frame.IsLunarCruise() || State->Frame.LunarSeats != FullCrew))
        || State->Frame.AxesEpoch != ExpectedEpoch || Serial <= LastAxesSerial || (Holds & ~7) != 0
        || !FMath::IsFinite(Forward) || !FMath::IsFinite(Right) || !FMath::IsFinite(Yaw) || !FMath::IsFinite(Pitch))
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (LastAxesReceived >= 0.0 && Now - LastAxesReceived < MinimumAxesInterval)
    {
        return;
    }
    LastAxesReceived = Now;
    LastAxesSerial = Serial;
    const FVector2f Axes(FMath::Clamp(Forward, -1.0f, 1.0f), FMath::Clamp(Right, -1.0f, 1.0f));
    const FRotator Aim(FMath::Clamp(Pitch, -55.0f, 55.0f), FRotator::NormalizeAxis(Yaw), 0.0);
    if (Axes != AppliedAxes || Holds != AppliedHolds || !AppliedAim.Equals(Aim, 0.8))
    {
        State->Log(TEXT("axes"), FString::Printf(TEXT("seat=Pilot serial=%d forward=%.3f lateral=%.3f holds=%u yaw=%.2f pitch=%.2f"),
            Serial, Axes.X, Axes.Y, Holds, Aim.Yaw, Aim.Pitch));
    }
    AppliedAxes = Axes;
    AppliedHolds = Holds;
    AppliedAim = Aim;
    State->Craft->FlightAxisForward(Axes.X);
    State->Craft->FlightAxisRight(Axes.Y);
    State->Craft->SetClimbHeld((Holds & 1) != 0);
    State->Craft->SetDescentHeld((Holds & 2) != 0);
    State->Craft->SetBrakeHeld((Holds & 4) != 0);
    State->Craft->SetCrewAim(Aim);
}

void ARiverlightOrbitalCrewMode::Respond(ARiverlightOrbitalCrewState& State, ARiverlightOrbitalCrewController& Controller,
    const TCHAR* Action, const TCHAR* Reason, bool bAccepted, const FString& Feedback) const
{
    const FString Contact = State.Frame.bConvoy ? FString::Printf(TEXT(" contact=%u"), State.Frame.Selected) : FString();
    State.Log(bAccepted ? TEXT("action_accepted") : TEXT("action_rejected"), FString::Printf(TEXT("seat=%s action=%s reason=%s%s"),
        ARiverlightOrbitalCrewState::SeatName(Controller.GetCrewSeat()), Action, Reason, *Contact));
    Controller.ClientCrewFeedback(Feedback);
}

void ARiverlightOrbitalCrewMode::ReceiveAction(ARiverlightOrbitalCrewController& Player, uint8 Action, int32 ExpectedSortie, int32 ExpectedEpoch)
{
    auto* State = GetGameState<ARiverlightOrbitalCrewState>();
    if (State && State->Craft && OwnsSeat(Player) && State->Frame.IsLunar())
    {
        ReceiveLunarAction(Player, *State, Action, ExpectedEpoch);
        return;
    }
    if (!State || !OwnsSeat(Player) || !State->Craft || !State->GetMission()
        || Action > ReturnAction || (Action == ReturnAction && !Journey))
    {
        return;
    }
    auto& Frame = State->Frame;
    auto* Mission = State->GetMission();
    const int32 Seat = Player.GetCrewSeat();
    const bool bLaunch = Frame.Phase != EOrbitalCrewPhase::Flight && Frame.Phase != EOrbitalCrewPhase::Paused;
    const TCHAR* Name = Action == 0 ? (bLaunch ? TEXT("launch") : TEXT("recover")) : Action == 1 ? TEXT("track")
        : Action == 2 ? TEXT("pulse") : Action == 3 ? TEXT("reset") : Action == 4 ? TEXT("select") : TEXT("return");
    const auto Deny = [&](const TCHAR* Reason, const TCHAR* Feedback)
    {
        if (Action == ReturnAction)
        {
            LogDefense(Frame, TEXT("return_denied"), Seat, FString::Printf(TEXT("sortie=%d reason=%s"), Frame.Sortie, Reason));
        }
        Respond(*State, Player, Name, Reason, false, Feedback);
    };
    if (Frame.bReturning)
    {
        Deny(TEXT("return_in_progress"), TEXT("The Academy transfer is underway."));
        return;
    }
    if ((Action == 0 && Seat != 0) || ((Action == 1 || Action == 2 || Action == 4) && Seat != 1))
    {
        Deny(TEXT("role"), TEXT("That action belongs to the other crew station."));
        return;
    }
    if (Frame.Sortie != ExpectedSortie)
    {
        Deny(TEXT("stale_sortie"), TEXT("The crew has opened a different sortie."));
        return;
    }
    if (Frame.SeatMask != FullCrew)
    {
        Deny(TEXT("crew_not_ready"), TEXT("Both crew members must be connected."));
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (LastActionReceived[Seat] >= 0.0 && Now - LastActionReceived[Seat] < MinimumActionInterval)
    {
        Deny(TEXT("input_rate"), TEXT("Wait for the current action."));
        return;
    }
    LastActionReceived[Seat] = Now;

    switch (Action)
    {
    case 0:
        if (Frame.Phase == EOrbitalCrewPhase::Ready && State->Craft->IsDocked() && State->Craft->ToggleLaunchOrDock())
        {
            ClearPilotControls(*State);
            ++Frame.AxesEpoch;
            for (const auto& Contact : State->Contacts)
            {
                Contact->BeginSortie(CrewBerth);
            }
            if (State->Convoy)
            {
                State->Convoy->BeginEscort(CrewBerth);
            }
            Frame.Phase = EOrbitalCrewPhase::Flight;
            State->Publish(TEXT("frame"), TEXT("reason=launched"));
            Respond(*State, Player, Name, TEXT("launched"), true, TEXT("Kestrel away. Approach under pilot control."));
            return;
        }
        if (Frame.Phase == EOrbitalCrewPhase::Flight && State->Craft->IsAirborne() && State->Craft->ToggleLaunchOrDock())
        {
            ClearPilotControls(*State);
            if (Journey && !Frame.bCleared && !Frame.bFailed)
            {
                StopObjective(*State);
                State->Publish(TEXT("frame"), TEXT("reason=sortie_canceled"));
                Respond(*State, Player, Name, TEXT("recovering"), true, TEXT("Sortie canceled. Recovering to the orbital berth."));
                return;
            }
            Respond(*State, Player, Name, TEXT("recovering"), true, TEXT("Recovering to the orbital berth."));
            return;
        }
        Deny(TEXT("flight_gate"), TEXT("The craft cannot change flight mode right now."));
        return;

    case 1:
        if (Frame.Phase != EOrbitalCrewPhase::Flight || !State->Craft->IsAirborne() || !Mission->HasLiveTarget()
            || Frame.bCleared || Frame.bFailed)
        {
            Deny(TEXT("outside_flight"), TEXT("Track debris during an active flight."));
            return;
        }
        if (!Frame.bTracked)
        {
            Frame.bTracked = true;
            Frame.TrackedMask |= static_cast<uint8>(1u << Frame.Selected);
            State->Publish(TEXT("frame"), TEXT("reason=tracked"));
        }
        Respond(*State, Player, Name, TEXT("tracked"), true, Frame.bLargeBody
            ? TEXT("Rock tracked. Check the predicted edge clearance after each pulse.")
            : TEXT("Debris tracked. Confirm range before firing."));
        return;

    case 2:
        if (Frame.Phase != EOrbitalCrewPhase::Flight || !State->Craft->IsAirborne() || Frame.bCleared || Frame.bFailed)
        {
            Deny(TEXT("outside_flight"), TEXT("The pulse is available during an active flight."));
            return;
        }
        if (!Frame.bTracked)
        {
            Deny(TEXT("awaiting_track"), TEXT("Track the debris with E before firing."));
            return;
        }
        if (Frame.bConvoy && State->Contacts.ContainsByPredicate([](const auto& Contact) { return Contact->IsPulseBusy(); }))
        {
            Deny(TEXT("emitter_busy"), TEXT("Wait until the previous pulse has cleared."));
            return;
        }
        {
            const FString Rejection = Mission->TryFire(State->Craft->GetFireOrigin(), State->Craft->GetFireDirection());
            Respond(*State, Player, Name, Rejection.IsEmpty() ? TEXT("charging") : TEXT("fire_gate"), Rejection.IsEmpty(), Rejection);
        }
        return;

    case 4:
        if (!Frame.bConvoy || Frame.Phase != EOrbitalCrewPhase::Flight || Frame.bCleared || Frame.bFailed)
        {
            Deny(TEXT("outside_convoy"), TEXT("Select different contacts during the convoy sortie."));
            return;
        }
        for (int32 Step = 1; Step < State->Contacts.Num(); ++Step)
        {
            const int32 Next = (Frame.Selected + Step) % State->Contacts.Num();
            const auto* Candidate = State->GetContact(Next);
            if (Candidate->HasClearedCorridor() || Candidate->HasFailedCorridor() || Candidate->WasDeflected())
            {
                continue;
            }
            Frame.Selected = static_cast<uint8>(Next);
            Frame.bTracked = (Frame.TrackedMask & (1u << Next)) != 0;
            State->Publish(TEXT("frame"), TEXT("reason=selected"));
            Respond(*State, Player, Name, TEXT("selected"), true,
                FString::Printf(TEXT("%s selected. Press E to track."), ARiverlightOrbitalCrewState::ContactName(Next)));
            return;
        }
        Deny(TEXT("no_other_contact"), TEXT("Waiting for the measured crossings."));
        return;

    case 3:
        if (Frame.Phase != EOrbitalCrewPhase::Review)
        {
            Deny(TEXT("outside_review"), TEXT("Reset is available after both players reach debrief."));
            return;
        }
        {
            if (bLargeBodyJournalFiled)
            {
                Deny(TEXT("journal_already_filed"), TEXT("Finish returning to the Academy with this journal result."));
                return;
            }
            if (Frame.ReturnVotes)
            {
                Deny(TEXT("return_vote_pending"), TEXT("Withdraw the Academy return vote with O before retrying."));
                return;
            }
            const uint8 SeatBit = static_cast<uint8>(1 << Seat);
            if (Journey)
            {
                Frame.ResetVotes ^= SeatBit;
                State->Publish(TEXT("frame"), TEXT("reason=reset_vote"));
            }
            else if ((Frame.ResetVotes & SeatBit) == 0)
            {
                Frame.ResetVotes |= SeatBit;
                State->Publish(TEXT("frame"), TEXT("reason=reset_vote"));
            }
            const bool bVoted = (Frame.ResetVotes & SeatBit) != 0;
            Respond(*State, Player, Name, bVoted ? TEXT("voted") : TEXT("withdrawn"), true,
                bVoted ? TEXT("Ready for another sortie.") : TEXT("Retry vote withdrawn."));
            if (Frame.ResetVotes == FullCrew)
            {
                ResetReview(*State);
            }
        }
        return;

    case ReturnAction:
        if (Frame.Phase != EOrbitalCrewPhase::Review || !State->Craft->IsDocked())
        {
            Deny(TEXT("flight_or_dock"), TEXT("Recover to the berth and wait for the debrief before returning."));
            return;
        }
        if (Frame.ResetVotes)
        {
            Deny(TEXT("reset_vote_pending"), TEXT("Withdraw the retry vote with R before returning."));
            return;
        }
        VoteReturn(Player, *State);
        return;
    }
}

void ARiverlightOrbitalCrewMode::LogDefense(const FRiverlightOrbitalCrewFrame& Frame, const TCHAR* Event,
    int32 Seat, const FString& Details) const
{
    UE_LOG(LogRiverlightOrbitalCrew, Display,
        TEXT("Riverlight shared-defense event=%s seat=%s role=%s leg=%d session=%s %s%s"),
        Event, AcademySeatName(Seat), ARiverlightOrbitalCrewState::SeatName(Seat), Frame.SharedLeg,
        *Frame.SharedSession.ToString(EGuidFormats::Digits), *Details, Frame.bLargeBody ? TEXT(" scenario=large_body") : TEXT(""));
}

void ARiverlightOrbitalCrewMode::VoteReturn(ARiverlightOrbitalCrewController& Player, ARiverlightOrbitalCrewState& State)
{
    auto& Frame = State.Frame;
    const int32 Seat = Player.GetCrewSeat();
    const uint8 SeatBit = static_cast<uint8>(1 << Seat);
    Frame.ReturnVotes ^= SeatBit;
    State.Publish(TEXT("frame"), TEXT("reason=return_vote"));
    const bool bObjectiveComplete = Frame.bLargeBody
        ? Frame.DeflectionContacts > 0 && Frame.RimClearanceM >= State.GetMission()->GetProtectedRadiusM()
        : Frame.SafeMask == FullContactMask && Frame.BreachMask == 0 && Frame.Escorted == 3;
    const bool bSuccess = Frame.bCleared && !Frame.bFailed && bObjectiveComplete;
    LogDefense(Frame, TEXT("return_vote"), Seat, FString::Printf(TEXT("sortie=%d mask=%u docked=1 success=%d"),
        Frame.Sortie, Frame.ReturnVotes, bSuccess));
    if (Frame.ReturnVotes != FullCrew)
    {
        const bool bVoted = (Frame.ReturnVotes & SeatBit) != 0;
        Respond(State, Player, TEXT("return"), bVoted ? TEXT("voted") : TEXT("withdrawn"), true,
            bVoted ? TEXT("Waiting for the other seat to confirm return.") : TEXT("Academy return vote withdrawn."));
        return;
    }

    bool bFiled = true;
    if (bSuccess)
    {
        const bool bPilotFiled = Journey->RecordDefense(0, Frame.RimClearanceM, Frame.DeflectionContacts);
        const bool bSystemsFiled = Journey->RecordDefense(1, Frame.RimClearanceM, Frame.DeflectionContacts);
        bFiled = bPilotFiled && bSystemsFiled;
        // Once a seat has credited this result, retries must finish both writes on the same sortie.
        bLargeBodyJournalFiled |= Frame.bLargeBody && (bPilotFiled || bSystemsFiled);
    }
    if (bFiled)
    {
        Frame.bReturning = true;
        if (Journey->ReturnFromSortie(*GetWorld()))
        {
            State.Publish(TEXT("frame"), TEXT("reason=return_started"));
            return;
        }
        Frame.bReturning = false;
    }
    Frame.ReturnVotes = 0;
    const TCHAR* Reason = bFiled ? TEXT("travel_unavailable") : TEXT("journal_save_failed");
    State.Publish(TEXT("frame"), FString::Printf(TEXT("reason=%s"), Reason));
    LogDefense(Frame, TEXT("return_denied"), Seat, FString::Printf(TEXT("sortie=%d reason=%s"), Frame.Sortie, Reason));
    const FString Feedback = bFiled ? TEXT("Academy transfer unavailable. Vote again to retry.")
        : TEXT("A journal save failed. Vote again to retry.");
    Pilot->ClientCrewFeedback(Feedback);
    Systems->ClientCrewFeedback(Feedback);
}

void ARiverlightOrbitalCrewMode::ResetReview(ARiverlightOrbitalCrewState& State)
{
    ClearPilotControls(State);
    AppliedAim = FRotator::ZeroRotator;
    State.Craft->SetCrewAim(AppliedAim);
    StopObjective(State);
    auto& Frame = State.Frame;
    ++Frame.Sortie;
    ++Frame.AxesEpoch;
    Frame.Phase = EOrbitalCrewPhase::Ready;
    Frame.bTracked = Frame.bCleared = Frame.bFailed = false;
    Frame.ClearanceM = Frame.RimClearanceM = -1.0;
    Frame.DeflectionContacts = 0;
    Frame.ResetVotes = 0;
    Frame.ReturnVotes = 0;
    Frame.Selected = Frame.TrackedMask = Frame.SafeMask = Frame.BreachMask = Frame.Escorted = 0;
    State.Publish(TEXT("reset"), TEXT("reason=both_voted"));
}

void ARiverlightOrbitalCrewMode::RestoreCheckpoint(ARiverlightOrbitalCrewState& State)
{
    FString Slot;
    if (!FParse::Value(FCommandLine::Get(), TEXT("RiverlightOrbitalCrewSlot="), Slot))
    {
        return;
    }
    if (!ValidSlot(Slot))
    {
        State.Log(TEXT("checkpoint_failed"), TEXT("operation=load reason=invalid_slot"));
        return;
    }
    CheckpointSlot = Slot;
    const FString Path = CheckpointDirectory(State.Frame) / (Slot + TEXT(".txt"));
    IPlatformFile& Files = FPlatformFileManager::Get().GetPlatformFile();
    if (!Files.FileExists(*Path) && !Files.DirectoryExists(*Path))
    {
        bCanWriteCheckpoint = true;
        State.Log(TEXT("checkpoint_empty"), FString::Printf(TEXT("slot=%s"), *Slot));
        return;
    }
    FString Contents;
    const int64 Size = Files.FileSize(*Path);
    auto Restored = State.Frame;
    const bool bLoaded = Size > 0 && Size <= 512 && FFileHelper::LoadFileToString(Contents, *Path);
    const bool bValid = bLoaded && (bLargeBodyScenario ? DecodeLargeBodyOutcome(Contents, *State.GetMission(), Restored)
        : bConvoyScenario ? DecodeConvoyOutcome(Contents, Restored)
        : DecodeOutcome(Contents, Restored.Sortie, Restored.bCleared, Restored.ClearanceM));
    if (!bValid)
    {
        State.Log(TEXT("checkpoint_failed"), FString::Printf(TEXT("slot=%s operation=load reason=invalid_outcome"), *Slot));
        return;
    }
    Restored.Phase = EOrbitalCrewPhase::Review;
    Restored.bTracked = Restored.bCleared;
    Restored.bFailed = !Restored.bCleared;
    Restored.TrackedMask = Restored.bCleared ? static_cast<uint8>(bConvoyScenario ? FullContactMask : 1) : 0;
    State.Frame = Restored;
    State.Publish(TEXT("checkpoint_restored"), FString::Printf(TEXT("slot=%s schema=%d"), *Slot, bConvoyScenario ? 2 : 1));
}

void ARiverlightOrbitalCrewMode::SaveCheckpoint(ARiverlightOrbitalCrewState& State)
{
    if (!bCanWriteCheckpoint || CheckpointSlot.IsEmpty())
    {
        return;
    }
    bCanWriteCheckpoint = false;
    const FString Directory = CheckpointDirectory(State.Frame);
    const FString Path = Directory / (CheckpointSlot + TEXT(".txt"));
    const FString Temporary = Directory / (CheckpointSlot + TEXT(".") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".tmp"));
    const FString Contents = bLargeBodyScenario ? EncodeLargeBodyOutcome(State.Frame)
        : bConvoyScenario ? EncodeConvoyOutcome(State.Frame)
        : EncodeOutcome(State.Frame.Sortie, State.Frame.bCleared, State.Frame.ClearanceM);
    IPlatformFile& Files = FPlatformFileManager::Get().GetPlatformFile();
    if (!Files.CreateDirectoryTree(*Directory) || Files.FileExists(*Path) || Files.DirectoryExists(*Path))
    {
        State.Log(TEXT("checkpoint_failed"), FString::Printf(TEXT("slot=%s operation=save reason=directory_or_existing_slot"), *CheckpointSlot));
        return;
    }
    const FTCHARToUTF8 Utf8(*Contents);
    TUniquePtr<IFileHandle> File(Files.OpenWrite(*Temporary));
    const bool bWritten = File && File->Write(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length()) && File->Flush(true);
    File.Reset();
    FString Staged;
    if (!bWritten || !FFileHelper::LoadFileToString(Staged, *Temporary)
        || !Staged.Equals(Contents, ESearchCase::CaseSensitive) || !Files.MoveFile(*Path, *Temporary))
    {
        Files.DeleteFile(*Temporary);
        State.Log(TEXT("checkpoint_failed"), FString::Printf(TEXT("slot=%s operation=save reason=publish_failed"), *CheckpointSlot));
        return;
    }
    State.Log(TEXT("checkpoint_saved"), FString::Printf(TEXT("slot=%s schema=%d"), *CheckpointSlot, bConvoyScenario ? 2 : 1));
}
