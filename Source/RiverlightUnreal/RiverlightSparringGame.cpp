#include "RiverlightSparringGame.h"

#include "RiverlightDojoCourtyard.h"
#include "RiverlightDojoFighter.h"
#include "RiverlightSparringView.h"
#include "Components/InputComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerState.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightSparring, Log, All);

namespace
{
    const FVector SparringStarts[] = {FVector(-262.5, 0, 100), FVector(262.5, 0, 100)};
    const FRotator SparringFacings[] = {FRotator::ZeroRotator, FRotator(0, 180, 0)};
    constexpr uint8 FullSparringSeats = 3;
    constexpr int32 RetainedImpacts = 12;
    constexpr double AxisExpirySeconds = 0.55;

    const TCHAR* ImpactMoveName(uint8 Move)
    {
        switch (static_cast<ERiverlightDojoStrike>(Move))
        {
        case ERiverlightDojoStrike::Jab: return TEXT("jab");
        case ERiverlightDojoStrike::RoundKick: return TEXT("kick");
        case ERiverlightDojoStrike::ClinchThrow: return TEXT("clinch_throw");
        default: return TEXT("unknown");
        }
    }

    FString SeatOption(const FString& Options)
    {
        return UGameplayStatics::ParseOption(Options, TEXT("SparringSeat"));
    }

    int32 ParseSeat(const FString& Options)
    {
        const FString Value = SeatOption(Options);
        if (Value.Equals(TEXT("Harbor"), ESearchCase::IgnoreCase))
        {
            return 0;
        }
        if (Value.Equals(TEXT("Ridge"), ESearchCase::IgnoreCase))
        {
            return 1;
        }
        return INDEX_NONE;
    }
}

ARiverlightSparringState::ARiverlightSparringState()
{
    SetNetUpdateFrequency(30.0f);
    SetMinNetUpdateFrequency(12.0f);
}

void ARiverlightSparringState::BeginPlay()
{
    Super::BeginPlay();
    if (!HasAuthority())
    {
        BuildRiverlightDojoCourtyard(*GetWorld());
    }
}

void ARiverlightSparringState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ARiverlightSparringState, Round);
    DOREPLIFETIME(ARiverlightSparringState, Impacts);
    DOREPLIFETIME(ARiverlightSparringState, HarborFighter);
    DOREPLIFETIME(ARiverlightSparringState, RidgeFighter);
}

const TCHAR* ARiverlightSparringState::SeatName(int32 Seat)
{
    return Seat == 0 ? TEXT("Harbor") : Seat == 1 ? TEXT("Ridge") : TEXT("Authority");
}

const TCHAR* ARiverlightSparringState::PhaseName(ESparringPhase Phase)
{
    switch (Phase)
    {
    case ESparringPhase::Live: return TEXT("live");
    case ESparringPhase::Review: return TEXT("review");
    case ESparringPhase::Waiting: return TEXT("waiting");
    }
    return TEXT("waiting");
}

int32 ARiverlightSparringState::CountSeats(uint8 SeatMask)
{
    return (SeatMask & 1) + ((SeatMask >> 1) & 1);
}

ARiverlightDojoFighter* ARiverlightSparringState::GetFighter(int32 Seat) const
{
    return Seat == 0 ? HarborFighter.Get() : Seat == 1 ? RidgeFighter.Get() : nullptr;
}

const FRiverlightSparringImpact* ARiverlightSparringState::GetLatestImpact() const
{
    return !Impacts.IsEmpty() && Impacts.Last().RoundId == Round.RoundId ? &Impacts.Last() : nullptr;
}

void ARiverlightSparringState::LogRound(const TCHAR* Event, const TCHAR* Reason) const
{
    UE_LOG(LogRiverlightSparring, Display,
        TEXT("Riverlight sparring event=%s round=%d revision=%d phase=%s seat_mask=%u occupied=%d votes=%u reason=%s clinch=%d"),
        Event, Round.RoundId, Round.Revision, PhaseName(Round.Phase),
        Round.SeatMask, CountSeats(Round.SeatMask), Round.RematchVotes, Reason, Round.bClinchEnabled);
}

void ARiverlightSparringState::PublishRound(const TCHAR* Reason)
{
    ++Round.Revision;
    ForceNetUpdate();
    LogRound(TEXT("match"), Reason);
}

void ARiverlightSparringState::OnRep_Round()
{
    LogRound(TEXT("replica"), TEXT("replicated"));
}

void ARiverlightSparringState::LogImpact(const TCHAR* Event, const FRiverlightSparringImpact& Impact)
{
    const FVector Point = Impact.Point;
    UE_LOG(LogRiverlightSparring, Display,
        TEXT("Riverlight sparring event=%s round=%d impact=%d striker=%s receiver=%s move=%s outcome=%s receiver_hp=%d x_cm=%.0f y_cm=%.0f z_cm=%.0f"),
        Event, Impact.RoundId, Impact.Serial, SeatName(Impact.StrikerSeat), SeatName(1 - Impact.StrikerSeat),
        ImpactMoveName(Impact.Move), Impact.bBlocked ? TEXT("block") : TEXT("hit"),
        Impact.ReceiverHealth, Point.X, Point.Y, Point.Z);
}

void ARiverlightSparringState::PublishImpact(int32 StrikerSeat, ERiverlightDojoStrike Move, bool bBlocked,
    int32 ReceiverHealth, const FVector& Point)
{
    if (Impacts.Num() >= RetainedImpacts)
    {
        Impacts.RemoveAt(0);
    }
    auto& Impact = Impacts.AddDefaulted_GetRef();
    Impact.Serial = ++NextImpactSerial;
    Impact.RoundId = Round.RoundId;
    Impact.StrikerSeat = static_cast<uint8>(StrikerSeat);
    Impact.Move = static_cast<uint8>(Move);
    Impact.bBlocked = bBlocked;
    Impact.ReceiverHealth = ReceiverHealth;
    Impact.Point = FVector(FMath::RoundToDouble(Point.X), FMath::RoundToDouble(Point.Y), FMath::RoundToDouble(Point.Z));
    Impact.ServerSeconds = GetServerWorldTimeSeconds();
    ForceNetUpdate();
    LogImpact(TEXT("contact"), Impact);
}

void ARiverlightSparringState::OnRep_Impacts()
{
    for (const auto& Impact : Impacts)
    {
        if (Impact.Serial > LastSeenImpact)
        {
            LastSeenImpact = Impact.Serial;
            LogImpact(TEXT("contact_replica"), Impact);
        }
    }
}

ARiverlightSparringController::ARiverlightSparringController()
{
    bAutoManageActiveCameraTarget = false;
    bShowMouseCursor = false;
}

void ARiverlightSparringController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ARiverlightSparringController, Seat);
}

void ARiverlightSparringController::SetupInputComponent()
{
    Super::SetupInputComponent();
    InputComponent->BindAxis(TEXT("Forward"), this, &ThisClass::SetForward);
    InputComponent->BindAxis(TEXT("Right"), this, &ThisClass::SetRight);
    InputComponent->BindAction(TEXT("DojoJab"), IE_Pressed, this, &ThisClass::Jab);
    InputComponent->BindAction(TEXT("DojoKick"), IE_Pressed, this, &ThisClass::Kick);
    InputComponent->BindAction(TEXT("DojoClinchAction"), IE_Pressed, this, &ThisClass::Clinch);
    InputComponent->BindAction(TEXT("Cancel"), IE_Pressed, this, &ThisClass::GuardOn);
    InputComponent->BindAction(TEXT("Cancel"), IE_Released, this, &ThisClass::GuardOff);
    InputComponent->BindAction(TEXT("ChargeIn"), IE_Pressed, this, &ThisClass::ToggleGuard);
    InputComponent->BindAction(TEXT("Jump"), IE_Pressed, this, &ThisClass::Jump);
    InputComponent->BindAction(TEXT("Reset"), IE_Pressed, this, &ThisClass::Rematch);
}

void ARiverlightSparringController::FlushPressedKeys()
{
    Super::FlushPressedKeys();
    const bool bReleaseGuard = bGuardHeld && !bGuardLatched;
    bGuardHeld = false;
    ForwardInput = RightInput = 0.0f;
    if (bReleaseGuard)
    {
        SendAction(EAction::GuardOff);
    }
    if (IsLocalController() && Seat != INDEX_NONE && (SentForward != 0.f || SentRight != 0.f))
    {
        ServerAxes(0.f, 0.f, SentRound, ++NextInputSerial);
        SentForward = SentRight = 0.f;
    }
}

void ARiverlightSparringController::SetForward(float Value) { ForwardInput = FMath::Clamp(Value, -1.f, 1.f); }
void ARiverlightSparringController::SetRight(float Value) { RightInput = FMath::Clamp(Value, -1.f, 1.f); }
void ARiverlightSparringController::Jab() { SendAction(EAction::Jab); }
void ARiverlightSparringController::Kick() { SendAction(EAction::Kick); }
void ARiverlightSparringController::Jump() { SendAction(EAction::Jump); }
void ARiverlightSparringController::Rematch() { SendAction(EAction::Rematch); }

void ARiverlightSparringController::Clinch()
{
    if (const auto* State = GetWorld()->GetGameState<ARiverlightSparringState>(); State && State->GetRound().bClinchEnabled)
    {
        SendAction(EAction::Clinch);
    }
}

void ARiverlightSparringController::GuardOn()
{
    bGuardHeld = true;
    if (!bGuardLatched)
    {
        SendAction(EAction::GuardOn);
    }
}

void ARiverlightSparringController::GuardOff()
{
    bGuardHeld = false;
    if (!bGuardLatched)
    {
        SendAction(EAction::GuardOff);
    }
}

void ARiverlightSparringController::ToggleGuard()
{
    const auto* State = GetWorld()->GetGameState<ARiverlightSparringState>();
    if (!State || State->GetRound().Phase != ESparringPhase::Live)
    {
        bGuardLatched = false;
        return;
    }
    bGuardLatched = !bGuardLatched;
    SendAction(bGuardLatched || bGuardHeld ? EAction::GuardOn : EAction::GuardOff);
}

const TCHAR* ARiverlightSparringController::ActionName(EAction Action)
{
    switch (Action)
    {
    case EAction::Jab: return TEXT("jab");
    case EAction::Kick: return TEXT("kick");
    case EAction::GuardOn:
    case EAction::GuardOff: return TEXT("guard");
    case EAction::Jump: return TEXT("jump");
    case EAction::Rematch: return TEXT("reset");
    case EAction::Clinch: return TEXT("clinch");
    }
    return TEXT("unknown");
}

void ARiverlightSparringController::SendAction(EAction Action)
{
    if (const auto* State = GetWorld()->GetGameState<ARiverlightSparringState>(); IsLocalController() && Seat != INDEX_NONE && State)
    {
        ServerAction(static_cast<uint8>(Action), State->GetRound().RoundId);
    }
}

void ARiverlightSparringController::UpdateLocalCamera(const ARiverlightSparringState& State)
{
    auto* Harbor = State.GetFighter(0);
    auto* Ridge = State.GetFighter(1);
    if (LocalCamera || !Harbor || !Ridge)
    {
        return;
    }
    LocalCamera = GetWorld()->SpawnActor<ARiverlightSparringCamera>();
    if (LocalCamera)
    {
        LocalCamera->SetFighters(Harbor, Ridge);
        SetViewTarget(LocalCamera);
        SetInputMode(FInputModeGameOnly());
        if (!bLoggedReady)
        {
            bLoggedReady = true;
            UE_LOG(LogRiverlightSparring, Display, TEXT("Riverlight sparring event=client_ready seat=%s"),
                ARiverlightSparringState::SeatName(Seat));
        }
    }
}

void ARiverlightSparringController::PlayerTick(float DeltaTime)
{
    Super::PlayerTick(DeltaTime);
    const auto* State = GetWorld()->GetGameState<ARiverlightSparringState>();
    if (!IsLocalController() || Seat == INDEX_NONE || !State)
    {
        return;
    }
    UpdateLocalCamera(*State);
    const auto& Round = State->GetRound();
    if (Round.RoundId != SentRound || Round.Phase != ESparringPhase::Live)
    {
        bGuardHeld = bGuardLatched = false;
    }
    if (Round.Phase != ESparringPhase::Live)
    {
        return;
    }

    const double Now = GetWorld()->GetTimeSeconds();
    const bool bChanged = !FMath::IsNearlyEqual(ForwardInput, SentForward, 0.02f)
        || !FMath::IsNearlyEqual(RightInput, SentRight, 0.02f) || SentRound != Round.RoundId;
    if ((!bChanged || Now < NextChangedSend) && Now < NextSend)
    {
        return;
    }
    SentForward = ForwardInput;
    SentRight = RightInput;
    SentRound = Round.RoundId;
    NextSend = Now + 0.14;
    NextChangedSend = Now + 0.035;
    ServerAxes(SentForward, SentRight, SentRound, ++NextInputSerial);
}

void ARiverlightSparringController::ServerAxes_Implementation(float Forward, float Right, int32 ExpectedRound, int32 InputSerial)
{
    if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightSparringGameMode>())
    {
        Mode->AcceptAxes(*this, Forward, Right, ExpectedRound, InputSerial);
    }
}

void ARiverlightSparringController::ServerAction_Implementation(uint8 Action, int32 ExpectedRound)
{
    if (Action <= static_cast<uint8>(EAction::Clinch))
    {
        if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightSparringGameMode>())
        {
            Mode->AcceptAction(*this, static_cast<EAction>(Action), ExpectedRound);
        }
    }
}

ARiverlightSparringGameMode::ARiverlightSparringGameMode()
{
    DefaultPawnClass = nullptr;
    PlayerControllerClass = ARiverlightSparringController::StaticClass();
    GameStateClass = ARiverlightSparringState::StaticClass();
    HUDClass = ARiverlightSparringHUD::StaticClass();
    bStartPlayersAsSpectators = true;
    PrimaryActorTick.bCanEverTick = true;
}

void ARiverlightSparringGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
    Super::InitGame(MapName, Options, ErrorMessage);
    bClinchEnabled = UGameplayStatics::ParseOption(Options, TEXT("SparringClinch")) == TEXT("1");
    if (ErrorMessage.IsEmpty())
    {
        BuildRiverlightDojoCourtyard(*GetWorld());
    }
}

void ARiverlightSparringGameMode::BeginPlay()
{
    Super::BeginPlay();
    auto* State = GetGameState<ARiverlightSparringState>();
    if (!State)
    {
        return;
    }
    State->Round.bClinchEnabled = bClinchEnabled;
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    State->HarborFighter = GetWorld()->SpawnActor<ARiverlightDojoFighter>(SparringStarts[0], SparringFacings[0], Spawn);
    State->RidgeFighter = GetWorld()->SpawnActor<ARiverlightDojoFighter>(SparringStarts[1], SparringFacings[1], Spawn);
    if (State->HarborFighter && State->RidgeFighter)
    {
        for (int32 Seat = 0; Seat < 2; ++Seat)
        {
            auto* Fighter = State->GetFighter(Seat);
            Fighter->SetOpponent(State->GetFighter(1 - Seat), Seat == 1);
            Fighter->EnableNetworkSparring();
            Fighter->SetSparringClinchEnabled(bClinchEnabled);
            Fighter->SuspendNetworkSparring();
        }
        State->PublishRound(TEXT("court_ready"));
        if (State->Round.SeatMask == FullSparringSeats)
        {
            StartRound(TEXT("seats_filled"));
        }
    }
}

ARiverlightSparringController* ARiverlightSparringGameMode::GetSeat(int32 Seat) const
{
    return Seat == 0 ? HarborPlayer.Get() : Seat == 1 ? RidgePlayer.Get() : nullptr;
}

bool ARiverlightSparringGameMode::OwnsSeat(const ARiverlightSparringController& Player) const
{
    return GetSeat(Player.Seat) == &Player;
}

void ARiverlightSparringGameMode::PreLogin(const FString& Options, const FString& Address,
    const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
    Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
    if (!ErrorMessage.IsEmpty())
    {
        return;
    }
    const int32 Seat = ParseSeat(Options);
    if (Seat == INDEX_NONE)
    {
        ErrorMessage = TEXT("Academy Sparring accepts Harbor and Ridge players.");
    }
    else if (GetSeat(Seat))
    {
        ErrorMessage = TEXT("The requested Academy sparring seat is occupied.");
    }
}

FString ARiverlightSparringGameMode::InitNewPlayer(APlayerController* Player, const FUniqueNetIdRepl& UniqueId,
    const FString& Options, const FString& Portal)
{
    auto* Partner = Cast<ARiverlightSparringController>(Player);
    if (!Partner)
    {
        return TEXT("Could not create the sparring player.");
    }

    const bool bHeadless = Partner->IsLocalController()
        && FParse::Param(FCommandLine::Get(), TEXT("RiverlightSparringHeadless"))
        && SeatOption(Options).Equals(TEXT("Authority"), ESearchCase::IgnoreCase);
    const int32 Requested = ParseSeat(Options);
    if (!bHeadless && (Requested == INDEX_NONE || GetSeat(Requested)))
    {
        return TEXT("The requested Academy sparring seat is unavailable.");
    }
    FString Error = Super::InitNewPlayer(Player, UniqueId, Options, Portal);
    if (!Error.IsEmpty())
    {
        return Error;
    }

    if (bHeadless)
    {
        bHeadlessAuthority = true;
        UE_LOG(LogRiverlightSparring, Display, TEXT("Riverlight Sparring headless loopback authority ready"));
    }
    else
    {
        Partner->Seat = Requested;
        if (Requested == 0)
        {
            HarborPlayer = Partner;
        }
        else
        {
            RidgePlayer = Partner;
        }
    }
    if (auto* Identity = Partner->GetPlayerState<APlayerState>())
    {
        Identity->SetPlayerName(ARiverlightSparringState::SeatName(Partner->Seat));
    }
    Partner->ForceNetUpdate();
    return Error;
}

void ARiverlightSparringGameMode::PostLogin(APlayerController* NewPlayer)
{
    Super::PostLogin(NewPlayer);
    auto* Partner = Cast<ARiverlightSparringController>(NewPlayer);
    auto* State = GetGameState<ARiverlightSparringState>();
    if (!Partner || !State || !OwnsSeat(*Partner))
    {
        return;
    }
    GetWorldTimerManager().ClearTimer(ShutdownTimer);
    State->Round.SeatMask |= 1 << Partner->Seat;
    UE_LOG(LogRiverlightSparring, Display, TEXT("Riverlight sparring event=occupancy action=join seat=%s round=%d seat_mask=%u"),
        ARiverlightSparringState::SeatName(Partner->Seat), State->Round.RoundId, State->Round.SeatMask);
    if (State->Round.SeatMask == FullSparringSeats)
    {
        bHadTwoPlayers = true;
        StartRound(TEXT("seats_filled"));
    }
    else
    {
        State->PublishRound(TEXT("partner_wait"));
    }
}

void ARiverlightSparringGameMode::Logout(AController* Exiting)
{
    auto* Partner = Cast<ARiverlightSparringController>(Exiting);
    auto* State = GetGameState<ARiverlightSparringState>();
    if (Partner && State && OwnsSeat(*Partner))
    {
        const int32 Leaving = Partner->Seat;
        if (Leaving == 0)
        {
            HarborPlayer = nullptr;
        }
        else
        {
            RidgePlayer = nullptr;
        }
        State->Round.SeatMask &= ~(1 << Leaving);
        State->Round.RematchVotes = 0;
        State->Round.Phase = ESparringPhase::Waiting;
        UE_LOG(LogRiverlightSparring, Display, TEXT("Riverlight sparring event=occupancy action=leave seat=%s round=%d seat_mask=%u"),
            ARiverlightSparringState::SeatName(Leaving), State->Round.RoundId, State->Round.SeatMask);
        for (int32 Seat = 0; Seat < 2; ++Seat)
        {
            if (auto* Fighter = State->GetFighter(Seat))
            {
                Fighter->SuspendNetworkSparring();
            }
            if (auto* Remaining = GetSeat(Seat))
            {
                ClearInput(*Remaining);
            }
        }
        State->PublishRound(TEXT("partner_left"));
        if (bHeadlessAuthority && bHadTwoPlayers && State->Round.SeatMask == 0)
        {
            FTimerDelegate Shutdown;
            Shutdown.BindWeakLambda(this, [this]()
            {
                if (!HarborPlayer && !RidgePlayer)
                {
                    UE_LOG(LogRiverlightSparring, Display, TEXT("Riverlight Sparring host exiting after both players disconnected"));
                    FPlatformMisc::RequestExit(false);
                }
            });
            GetWorldTimerManager().SetTimer(ShutdownTimer, Shutdown, 0.65f, false);
        }
    }
    Super::Logout(Exiting);
}

void ARiverlightSparringGameMode::StartRound(const TCHAR* Reason)
{
    auto* State = GetGameState<ARiverlightSparringState>();
    if (!State || State->Round.SeatMask != FullSparringSeats || !State->GetFighter(0) || !State->GetFighter(1))
    {
        return;
    }
    ++State->Round.RoundId;
    State->Round.Phase = ESparringPhase::Live;
    State->Round.RematchVotes = 0;
    State->Impacts.Reset();
    for (int32 Seat = 0; Seat < 2; ++Seat)
    {
        ClearInput(*GetSeat(Seat));
        auto* Fighter = State->GetFighter(Seat);
        Fighter->ResetDrill(SparringStarts[Seat], SparringFacings[Seat]);
        Fighter->ForceNetUpdate();
    }
    State->PublishRound(Reason);
}

void ARiverlightSparringGameMode::ClearInput(ARiverlightSparringController& Player)
{
    Player.AppliedAxes = FVector2f::ZeroVector;
    Player.LastAxesReceived = -1.0;
    Player.LastAttackReceived = -1.0;
    if (auto* State = GetGameState<ARiverlightSparringState>(); State && State->GetFighter(Player.Seat))
    {
        State->GetFighter(Player.Seat)->ClearDojoMovement();
    }
}

void ARiverlightSparringGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const double Now = GetWorld()->GetTimeSeconds();
    for (int32 Seat = 0; Seat < 2; ++Seat)
    {
        if (auto* Player = GetSeat(Seat); Player && Player->LastAxesReceived >= 0.0
            && !Player->AppliedAxes.IsNearlyZero() && Now - Player->LastAxesReceived > AxisExpirySeconds)
        {
            auto* State = GetGameState<ARiverlightSparringState>();
            if (State && State->GetFighter(Seat))
            {
                State->GetFighter(Seat)->ClearDojoMovement();
            }
            Player->AppliedAxes = FVector2f::ZeroVector;
            UE_LOG(LogRiverlightSparring, Display, TEXT("Riverlight sparring event=axis_expired seat=%s"),
                ARiverlightSparringState::SeatName(Seat));
        }
    }
}

void ARiverlightSparringGameMode::AcceptAxes(ARiverlightSparringController& Player, float Forward, float Right,
    int32 ExpectedRound, int32 InputSerial)
{
    auto* State = GetGameState<ARiverlightSparringState>();
    if (!State || State->Round.Phase != ESparringPhase::Live || !OwnsSeat(Player) || ExpectedRound != State->Round.RoundId
        || InputSerial <= Player.LastReceivedSerial || !FMath::IsFinite(Forward) || !FMath::IsFinite(Right)
        || FMath::Abs(Forward) > 1.f || FMath::Abs(Right) > 1.f)
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now - Player.LastAxesReceived < 0.022)
    {
        return;
    }

    Player.LastReceivedSerial = InputSerial;
    Player.LastAxesReceived = Now;
    if (auto* Fighter = State->GetFighter(Player.Seat))
    {
        Fighter->SubmitDojoForward(Forward);
        Fighter->SubmitDojoRight(Right);
        const FVector2f Applied(Forward, Right);
        if (!Applied.Equals(Player.AppliedAxes, 0.02f))
        {
            Player.AppliedAxes = Applied;
            UE_LOG(LogRiverlightSparring, Display, TEXT("Riverlight sparring event=axis seat=%s round=%d forward=%.3f right=%.3f"),
                ARiverlightSparringState::SeatName(Player.Seat), State->Round.RoundId, Forward, Right);
        }
    }
}

void ARiverlightSparringGameMode::RejectAction(const ARiverlightSparringController& Player, EAction Action, const TCHAR* Reason) const
{
    UE_LOG(LogRiverlightSparring, Display, TEXT("Riverlight sparring event=input_rejected seat=%s action=%s reason=%s"),
        ARiverlightSparringState::SeatName(Player.Seat), ARiverlightSparringController::ActionName(Action), Reason);
}

void ARiverlightSparringGameMode::AcceptAction(ARiverlightSparringController& Player, EAction Action, int32 ExpectedRound)
{
    auto* State = GetGameState<ARiverlightSparringState>();
    if (!State || !OwnsSeat(Player))
    {
        return;
    }
    if (ExpectedRound != State->Round.RoundId)
    {
        RejectAction(Player, Action, TEXT("stale_round"));
        return;
    }
    if (State->Round.Phase == ESparringPhase::Waiting)
    {
        RejectAction(Player, Action, TEXT("waiting"));
        return;
    }
    if (Action == EAction::Rematch)
    {
        const uint8 Vote = 1 << Player.Seat;
        if (!(State->Round.RematchVotes & Vote))
        {
            State->Round.RematchVotes |= Vote;
            UE_LOG(LogRiverlightSparring, Display, TEXT("Riverlight sparring event=rematch_vote seat=%s round=%d votes=%u"),
                ARiverlightSparringState::SeatName(Player.Seat), State->Round.RoundId, State->Round.RematchVotes);
            if (State->Round.RematchVotes == FullSparringSeats)
            {
                StartRound(TEXT("rematch"));
            }
            else
            {
                State->PublishRound(TEXT("rematch_vote"));
            }
        }
        return;
    }
    if (State->Round.Phase != ESparringPhase::Live)
    {
        RejectAction(Player, Action, TEXT("review"));
        return;
    }

    auto* Fighter = State->GetFighter(Player.Seat);
    if (!Fighter)
    {
        return;
    }
    if (Action == EAction::GuardOn || Action == EAction::GuardOff)
    {
        const bool bHeld = Action == EAction::GuardOn;
        Fighter->SetGuard(bHeld);
        UE_LOG(LogRiverlightSparring, Display, TEXT("Riverlight sparring event=guard seat=%s round=%d held=%d"),
            ARiverlightSparringState::SeatName(Player.Seat), State->Round.RoundId, bHeld);
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now - Player.LastAttackReceived < 0.10)
    {
        RejectAction(Player, Action, TEXT("rate"));
        return;
    }
    Player.LastAttackReceived = Now;
    if (Action == EAction::Clinch)
    {
        if (!State->Round.bClinchEnabled)
        {
            RejectAction(Player, Action, TEXT("clinch_disabled"));
        }
        else if (Fighter->TrySparringClinchAction())
        {
            UE_LOG(LogRiverlightSparring, Display, TEXT("Riverlight sparring event=action seat=%s round=%d action=clinch"),
                ARiverlightSparringState::SeatName(Player.Seat), State->Round.RoundId);
        }
        else
        {
            RejectAction(Player, Action, TEXT("clinch_unavailable"));
        }
        return;
    }
    if (!Fighter->AllowsMovement() || !Fighter->GetCharacterMovement()->IsMovingOnGround())
    {
        RejectAction(Player, Action, TEXT("fighter_busy"));
        return;
    }
    UE_LOG(LogRiverlightSparring, Display, TEXT("Riverlight sparring event=action seat=%s round=%d action=%s"),
        ARiverlightSparringState::SeatName(Player.Seat), State->Round.RoundId, ARiverlightSparringController::ActionName(Action));
    if (Action == EAction::Jump)
    {
        Fighter->Jump();
    }
    else
    {
        Fighter->TryStrike(Action == EAction::Jab ? ERiverlightDojoStrike::Jab : ERiverlightDojoStrike::RoundKick);
    }
}

int32 ARiverlightSparringGameMode::SeatForFighter(const ARiverlightDojoFighter& Fighter) const
{
    const auto* State = GetGameState<ARiverlightSparringState>();
    return !State ? INDEX_NONE : State->GetFighter(0) == &Fighter ? 0 : State->GetFighter(1) == &Fighter ? 1 : INDEX_NONE;
}

void ARiverlightSparringGameMode::NotifyFighterContact(ARiverlightDojoFighter& Striker, ARiverlightDojoFighter& Receiver,
    ERiverlightDojoStrike Move, bool bBlocked, const FVector& Point)
{
    auto* State = GetGameState<ARiverlightSparringState>();
    const int32 Seat = SeatForFighter(Striker);
    if (Seat == INDEX_NONE || !State || State->Round.Phase != ESparringPhase::Live || State->GetFighter(1 - Seat) != &Receiver)
    {
        return;
    }
    State->PublishImpact(Seat, Move, bBlocked, Receiver.GetHealth(), Point);
    if (Receiver.GetHealth() <= 0)
    {
        State->Round.Phase = ESparringPhase::Review;
        for (int32 Index = 0; Index < 2; ++Index)
        {
            ClearInput(*GetSeat(Index));
        }
        State->PublishRound(TEXT("knockdown"));
    }
}

void ARiverlightSparringGameMode::NotifyClinchLanded(ARiverlightDojoFighter& Striker, ARiverlightDojoFighter& Receiver,
    const FVector& Point)
{
    if (bClinchEnabled)
    {
        NotifyFighterContact(Striker, Receiver, ERiverlightDojoStrike::ClinchThrow, false, Point);
    }
}

void ARiverlightSparringGameMode::NotifyFighterRecovered(ARiverlightDojoFighter& Fighter)
{
    const int32 Seat = SeatForFighter(Fighter);
    if (const auto* State = GetGameState<ARiverlightSparringState>(); State && Seat != INDEX_NONE)
    {
        UE_LOG(LogRiverlightSparring, Display, TEXT("Riverlight sparring event=recovered round=%d seat=%s hp=%d"),
            State->Round.RoundId, ARiverlightSparringState::SeatName(Seat), Fighter.GetHealth());
    }
}
