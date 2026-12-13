#include "RiverlightWatchState.h"

#include "RiverlightCoastalWatch.h"
#include "RiverlightWatchCheckpoint.h"
#include "RiverlightSharedEarthScene.h"
#include "RiverlightWatchGame.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightWatch, Log, All);

namespace
{
    const FVector SurveyConsole(-160, -270, 0);
    const FVector InterceptConsole(-160, 270, 0);
    const FVector PulseAperture(992, 450, 289);
    const FVector InitialThreat(5420, -1300, 1900);
    const FVector ImpactPoint(2160, -470, 150);
    const FVector DeflectedVelocity(66, 97, 126);
    constexpr double ConsoleRadius = 195.0;
    constexpr double ArrivalDuration = 120.0;
    constexpr double LockDuration = 22.0;
    constexpr double PulseDuration = 1.25;
    constexpr double PulseTimingMargin = 0.18;
    constexpr double MinimumInterceptDistance = 800.0;
    constexpr double ThreatRadius = 180.0;
    constexpr double PulseRadius = 34.0;
    constexpr double DiversionDisplaySeconds = 20.0;

    FString Callsign(const APlayerController* Player)
    {
        const APlayerState* State = Player ? Player->GetPlayerState<APlayerState>() : nullptr;
        return State ? State->GetPlayerName().TrimStartAndEnd() : FString();
    }

    FString LogCallsign(const FString& Name)
    {
        FString Token = Name.IsEmpty() ? TEXT("none") : Name;
        for (TCHAR& Character : Token)
        {
            if (!FChar::IsAlnum(Character) && Character != TEXT('-') && Character != TEXT('_'))
            {
                Character = TEXT('_');
            }
        }
        return Token;
    }

    const TCHAR* PhaseName(ERiverlightWatchPhase Phase)
    {
        switch (Phase)
        {
            case ERiverlightWatchPhase::Waiting: return TEXT("waiting");
            case ERiverlightWatchPhase::Approaching: return TEXT("approaching");
            case ERiverlightWatchPhase::Locked: return TEXT("locked");
            case ERiverlightWatchPhase::PulseTransit: return TEXT("pulse_transit");
            case ERiverlightWatchPhase::Diverted: return TEXT("diverted");
            case ERiverlightWatchPhase::Failed: return TEXT("failed");
        }
        return TEXT("unknown");
    }
}

ARiverlightWatchState::ARiverlightWatchState()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = true;
    SetNetUpdateFrequency(20.0f);
    SetActorHiddenInGame(false);
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("WatchVisualRoot"));
    RockRoot = CreateDefaultSubobject<USceneComponent>(TEXT("MovingAsteroid"));
    RockRoot->SetupAttachment(RootComponent);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Stone(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    const auto Configure = [](UStaticMeshComponent& Mesh, USceneComponent* Parent, UStaticMesh* Shape, UMaterialInterface* Material)
    {
        Mesh.SetupAttachment(Parent);
        Mesh.SetStaticMesh(Shape);
        Mesh.SetMaterial(0, Material);
        Mesh.SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh.SetGenerateOverlapEvents(false);
        Mesh.SetCanEverAffectNavigation(false);
        Mesh.SetCastShadow(false);
        Mesh.SetVisibility(false);
    };

    RockBody = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AsteroidSilhouette"));
    Configure(*RockBody, RockRoot, Sphere.Object, Stone.Object);
    RockBody->SetRelativeScale3D(FVector(3.6, 3.1, 2.8));
    RockLobe = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AsteroidBoulder"));
    Configure(*RockLobe, RockRoot, Sphere.Object, Stone.Object);
    RockLobe->SetRelativeLocation(FVector(66, -69, 55));
    RockLobe->SetRelativeScale3D(FVector(2.1, 2.51, 2.07));
    TrackTrail = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("OrbitTrace"));
    Configure(*TrackTrail, RootComponent, Sphere.Object, Stone.Object);
    PulseBody = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("InterceptionPulse"));
    Configure(*PulseBody, RootComponent, Sphere.Object, Stone.Object);
    PulseBody->SetRelativeScale3D(FVector(1.02));
    PulseTrail = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("InterceptionWake"));
    Configure(*PulseTrail, RootComponent, Sphere.Object, Stone.Object);
    PulseTrail->SetRelativeScale3D(FVector(3.5, 0.42, 0.42));
}

void ARiverlightWatchState::BeginPlay()
{
    Super::BeginPlay();
    bWatchActive = UGameplayStatics::GetCurrentLevelName(this) == TEXT("CoastalWatch");
    if (!bWatchActive)
    {
        SetActorTickEnabled(false);
        return;
    }
    InitializeCheckpoint();

    // Every process builds the same ground support. Rendered processes also build the local scenery.
    BuildRiverlightCoastalWatch(*GetWorld());
    if (Snapshot.SharedWatch.bEnabled)
    {
        RiverlightSharedEarthScene::BuildWatchGate(*GetWorld(), true);
    }
    if (GetNetMode() != NM_DedicatedServer)
    {
        const auto ColorMesh = [](UStaticMeshComponent& Component, const FLinearColor& Color)
        {
            UMaterialInstanceDynamic* Material = Component.CreateDynamicMaterialInstance(0);
            if (Material)
            {
                Material->SetVectorParameterValue(TEXT("Color"), Color);
            }
            return Material;
        };
        ColorMesh(*RockBody, FLinearColor(0.26f, 0.105f, 0.057f));
        ColorMesh(*RockLobe, FLinearColor(0.39f, 0.18f, 0.074f));
        TrackTint = ColorMesh(*TrackTrail, FLinearColor(1.1f, 0.35f, 0.10f));
        ColorMesh(*PulseBody, FLinearColor(0.42f, 0.95f, 1.0f));
        ColorMesh(*PulseTrail, FLinearColor(0.04f, 0.53f, 0.85f));
        PresentEncounter();
    }
    if (HasAuthority())
    {
        if (Snapshot.Phase == ERiverlightWatchPhase::Waiting)
        {
            LogSnapshot(TEXT("authority"), TEXT("reason=waiting_for_players"));
        }
        RefreshRoster(GetServerWorldTimeSeconds());
    }
}

void ARiverlightWatchState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ARiverlightWatchState, Snapshot);
}

void ARiverlightWatchState::OnRep_WatchSnapshot()
{
    if (Snapshot.SharedWatch.bEnabled)
    {
        RiverlightSharedEarthScene::BuildWatchGate(*GetWorld(), true);
    }
    const FString Viewer = Callsign(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr);
    LogSnapshot(TEXT("replica"), FString::Printf(TEXT("viewer=%s"), *LogCallsign(Viewer)));
}

ARiverlightWatchState::FWatchRoster ARiverlightWatchState::GatherRoster() const
{
    FWatchRoster Ready;
    for (auto Iter = GetWorld()->GetPlayerControllerIterator(); Iter; ++Iter)
    {
        APlayerController* Player = Iter->Get();
        if (!IsValid(Player) || Departed.Contains(TWeakObjectPtr<APlayerController>(Player)) || !IsValid(Player->GetPawn())
            || (!Player->IsLocalController() && !Player->GetNetConnection()))
        {
            continue;
        }
        const FString Key = Callsign(Player).ToLower();
        if ((Key == TEXT("lark") || Key == TEXT("tern")) && !Ready.Contains(Key))
        {
            Ready.Add(Key, Player);
        }
    }
    return Ready;
}

void ARiverlightWatchState::NotifyPlayerJoined(APlayerController& Player)
{
    if (HasAuthority() && bWatchActive)
    {
        Departed.Remove(TWeakObjectPtr<APlayerController>(&Player));
        RefreshRoster(GetServerWorldTimeSeconds());
    }
}

void ARiverlightWatchState::NotifyPlayerLeft(APlayerController& Player)
{
    if (HasAuthority() && bWatchActive)
    {
        Departed.Add(TWeakObjectPtr<APlayerController>(&Player));
        RefreshRoster(GetServerWorldTimeSeconds());
    }
}

void ARiverlightWatchState::RefreshRoster(double Now)
{
    const FWatchRoster Ready = GatherRoster();
    if (Snapshot.Connected != Ready.Num())
    {
        Snapshot.Connected = Ready.Num();
        ForceNetUpdate();
        LogSnapshot(TEXT("roster"));
    }
    if (Snapshot.Phase == ERiverlightWatchPhase::Waiting && Snapshot.Connected >= 2)
    {
        Snapshot.Round = 1;
        Snapshot.StartedAt = Now;
        Snapshot.ImpactAt = Now + ArrivalDuration;
        ChangePhase(ERiverlightWatchPhase::Approaching, TEXT("two_players_ready"));
    }
    else if (Snapshot.Phase == ERiverlightWatchPhase::Locked && Now < Snapshot.ImpactAt
        && !Ready.Contains(Snapshot.Surveyor.ToLower()))
    {
        ReleaseLock(TEXT("surveyor_left"));
    }
}

void ARiverlightWatchState::ChangePhase(ERiverlightWatchPhase Phase, const TCHAR* Reason)
{
    Snapshot.Phase = Phase;
    ++Snapshot.Sequence;
    ForceNetUpdate();
    LogSnapshot(TEXT("authority"), FString::Printf(TEXT("reason=%s"), Reason));
    if (Phase == ERiverlightWatchPhase::Diverted || Phase == ERiverlightWatchPhase::Failed)
    {
        SaveCheckpoint();
    }
}

void ARiverlightWatchState::ReleaseLock(const TCHAR* Reason)
{
    Snapshot.Surveyor.Reset();
    Snapshot.LockExpiresAt = 0.0;
    ChangePhase(ERiverlightWatchPhase::Approaching, Reason);
}

void ARiverlightWatchState::AdvanceEncounter(double Now)
{
    if (Snapshot.Phase == ERiverlightWatchPhase::Approaching || Snapshot.Phase == ERiverlightWatchPhase::Locked)
    {
        if (Now >= Snapshot.ImpactAt)
        {
            ChangePhase(ERiverlightWatchPhase::Failed, TEXT("impact"));
        }
        else if (Snapshot.Phase == ERiverlightWatchPhase::Locked && Now >= Snapshot.LockExpiresAt)
        {
            ReleaseLock(TEXT("lock_expired"));
        }
    }
    else if (Snapshot.Phase == ERiverlightWatchPhase::PulseTransit && Now >= Snapshot.PulseArrivesAt)
    {
        const FVector ThreatOnArrival = ApproachPosition(Snapshot.PulseArrivesAt);
        const bool bContact = Snapshot.PulseArrivesAt < Snapshot.ImpactAt
            && FVector::DistSquared(ThreatOnArrival, Snapshot.Intercept) <= FMath::Square(ThreatRadius + PulseRadius);
        if (bContact)
        {
            ChangePhase(ERiverlightWatchPhase::Diverted, TEXT("pulse_hit"));
            if (Snapshot.SharedWatch.bEnabled)
            {
                if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightWatchGameMode>())
                {
                    Mode->FileRegionalDiversion();
                }
            }
        }
        else
        {
            ChangePhase(ERiverlightWatchPhase::Failed, TEXT("pulse_missed"));
        }
    }
}

void ARiverlightWatchState::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bWatchActive)
    {
        return;
    }
    if (HasAuthority())
    {
        const double Now = GetServerWorldTimeSeconds();
        if (Now >= NextRosterSync)
        {
            RefreshRoster(Now);
            NextRosterSync = Now + 0.20;
        }
        AdvanceEncounter(Now);
    }
    if (GetNetMode() != NM_DedicatedServer)
    {
        PresentEncounter();
    }
}

FString ARiverlightWatchState::TrySurvey(APlayerController& Player, int32 ExpectedSequence)
{
    return TryAction(Player, ExpectedSequence, false);
}

FString ARiverlightWatchState::TryIntercept(APlayerController& Player, int32 ExpectedSequence)
{
    return TryAction(Player, ExpectedSequence, true);
}

FString ARiverlightWatchState::TryAction(APlayerController& Player, int32 ExpectedSequence, bool bIntercept)
{
    const TCHAR* Action = bIntercept ? TEXT("intercept") : TEXT("survey");
    const auto Reject = [this, &Player, Action](const TCHAR* Reason, const TCHAR* Feedback)
    {
        return ReportDecision(Player, Action, false, Reason, Feedback);
    };
    if (!HasAuthority() || !bWatchActive)
    {
        return Reject(TEXT("wrong_context"), TEXT("This console is available at Coastal Watch."));
    }

    const double Now = GetServerWorldTimeSeconds();
    RefreshRoster(Now);
    AdvanceEncounter(Now);
    const FString Name = Callsign(&Player);
    const FWatchRoster Ready = GatherRoster();
    APlayerController* const* Seat = Ready.Find(Name.ToLower());
    if (Name.IsEmpty() || !Seat || *Seat != &Player)
    {
        return Reject(TEXT("unregistered_player"), TEXT("Join the watch with a distinct callsign."));
    }
    if (Snapshot.SharedWatch.bEnabled)
    {
        const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightWatchGameMode>();
        if (!Mode || Mode->GetRegionalSeat(Player) != (bIntercept ? 1 : 0))
        {
            return Reject(TEXT("wrong_role"), bIntercept ? TEXT("Tern operates the deflection console.")
                : TEXT("Lark operates the survey console."));
        }
    }
    if (Snapshot.Phase == ERiverlightWatchPhase::Diverted || Snapshot.Phase == ERiverlightWatchPhase::Failed)
    {
        return Reject(TEXT("outcome_final"), TEXT("The watch has recorded this round's outcome."));
    }
    if (Snapshot.Connected < 2 || Snapshot.Phase == ERiverlightWatchPhase::Waiting)
    {
        return Reject(TEXT("need_two_players"), TEXT("A second crew member must join the watch."));
    }
    if (ExpectedSequence != Snapshot.Sequence && (ExpectedSequence != INDEX_NONE || GetNetMode() != NM_Standalone))
    {
        return Reject(TEXT("stale_sequence"), TEXT("The console updated. Try the current instruction."));
    }
    if (Snapshot.Phase == ERiverlightWatchPhase::PulseTransit)
    {
        return Reject(TEXT("pulse_already_sent"), TEXT("The pulse is already on its way."));
    }
    if (!bIntercept && Snapshot.Phase == ERiverlightWatchPhase::Locked)
    {
        return Reject(TEXT("already_locked"), TEXT("A survey lock is already active."));
    }
    if (bIntercept && Snapshot.Phase != ERiverlightWatchPhase::Locked)
    {
        return Reject(TEXT("no_lock"), TEXT("A crew member must survey the asteroid first."));
    }
    if (bIntercept && Name.Equals(Snapshot.Surveyor, ESearchCase::IgnoreCase))
    {
        return Reject(TEXT("same_player"), TEXT("The other crew member must operate the deflection console."));
    }

    const auto* Character = Cast<ACharacter>(Player.GetPawn());
    if (!Character || !Character->GetCharacterMovement()->IsMovingOnGround()
        || !Character->GetCharacterMovement()->CurrentFloor.IsWalkableFloor())
    {
        return Reject(TEXT("not_grounded"), TEXT("Stand on the console platform to operate it."));
    }
    const FVector Console = bIntercept ? InterceptConsole : SurveyConsole;
    if (Snapshot.SharedWatch.bEnabled && !RiverlightSharedEarthTravel::IsAt(*Character, Console, ConsoleRadius))
    {
        return Reject(TEXT("outside_console"), TEXT("Stand on the walking floor beside your console."));
    }
    const FVector CharacterPosition = Character->GetActorLocation();
    const double FootZ = CharacterPosition.Z - Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    if (FVector::DistSquared2D(CharacterPosition, Console) > FMath::Square(ConsoleRadius)
        || FMath::Abs(FootZ - Console.Z) > 65.0)
    {
        return Reject(TEXT("outside_console"), bIntercept ? TEXT("Stand at the deflection console.") : TEXT("Stand at the survey console."));
    }

    const double ArrivalAt = Now + PulseDuration;
    if (ArrivalAt + PulseTimingMargin >= Snapshot.ImpactAt)
    {
        return Reject(TEXT("too_late"), TEXT("The pulse can no longer reach the asteroid before impact."));
    }
    const FVector EstimatedIntercept = ApproachPosition(ArrivalAt);
    if (FVector::DistSquared(PulseAperture, EstimatedIntercept) < FMath::Square(MinimumInterceptDistance))
    {
        return Reject(TEXT("intercept_too_close"), TEXT("The projected intercept is inside the deflection limit."));
    }

    if (!bIntercept)
    {
        Snapshot.Surveyor = Name;
        Snapshot.LockExpiresAt = FMath::Min(Now + LockDuration, Snapshot.ImpactAt - PulseDuration - PulseTimingMargin);
        ChangePhase(ERiverlightWatchPhase::Locked, TEXT("survey"));
        return ReportDecision(Player, Action, true, TEXT("track_locked"), TEXT("Track locked. The other crew member can launch."));
    }

    Snapshot.Interceptor = Name;
    Snapshot.Intercept = EstimatedIntercept;
    Snapshot.PulseStartedAt = Now;
    Snapshot.PulseArrivesAt = ArrivalAt;
    ChangePhase(ERiverlightWatchPhase::PulseTransit, TEXT("intercept"));
    return ReportDecision(Player, Action, true, TEXT("pulse_launched"), TEXT("Pulse launched toward the predicted intercept."));
}

FString ARiverlightWatchState::ReportDecision(const APlayerController& Player, const TCHAR* Action, bool bAccepted,
    const TCHAR* Reason, FString Feedback) const
{
    const FVector Position = Player.GetPawn() ? Player.GetPawn()->GetActorLocation() : FVector::ZeroVector;
    LogSnapshot(TEXT("decision"), FString::Printf(
        TEXT("action=%s result=%s reason=%s player=%s x_cm=%.2f y_cm=%.2f z_cm=%.2f"), Action,
        bAccepted ? TEXT("accepted") : TEXT("rejected"), Reason, *LogCallsign(Callsign(&Player)), Position.X, Position.Y, Position.Z));
    return Feedback;
}

void ARiverlightWatchState::LogSnapshot(const TCHAR* Event, const FString& Details) const
{
    UE_LOG(LogRiverlightWatch, Display,
        TEXT("Riverlight watch event=%s round=%d sequence=%d phase=%s connected=%d server_s=%.3f surveyor=%s interceptor=%s lock_expires_s=%.3f impact_s=%.3f pulse_arrives_s=%.3f intercept_x_cm=%.2f intercept_y_cm=%.2f intercept_z_cm=%.2f %s"),
        Event, Snapshot.Round, Snapshot.Sequence, PhaseName(Snapshot.Phase), Snapshot.Connected,
        GetServerWorldTimeSeconds(), *LogCallsign(Snapshot.Surveyor), *LogCallsign(Snapshot.Interceptor),
        Snapshot.LockExpiresAt, Snapshot.ImpactAt, Snapshot.PulseArrivesAt,
        Snapshot.Intercept.X, Snapshot.Intercept.Y, Snapshot.Intercept.Z, *Details);
}

void ARiverlightWatchState::InitializeCheckpoint()
{
    if (!HasAuthority() || (GetNetMode() != NM_ListenServer && GetNetMode() != NM_DedicatedServer))
    {
        return;
    }
    if (Snapshot.SharedWatch.bEnabled)
    {
        LogSnapshot(TEXT("regional_checkpoint_isolated"));
        return;
    }
    if (!RiverlightWatchCheckpoint::ResolveSlot(CheckpointSlot))
    {
        LogSnapshot(TEXT("checkpoint_failed"), TEXT("slot=invalid operation=load reason=invalid_slot"));
        return;
    }

    FRiverlightWatchCheckpoint Saved;
    FString Error;
    const RiverlightWatchCheckpoint::ELoadResult Result = RiverlightWatchCheckpoint::Load(CheckpointSlot, Saved, Error);
    if (Result == RiverlightWatchCheckpoint::ELoadResult::Missing)
    {
        bCanWriteCheckpoint = true;
        LogSnapshot(TEXT("checkpoint_empty"), FString::Printf(TEXT("slot=%s"), *CheckpointSlot));
        return;
    }
    if (Result == RiverlightWatchCheckpoint::ELoadResult::Invalid)
    {
        LogSnapshot(TEXT("checkpoint_failed"), FString::Printf(TEXT("slot=%s operation=load reason=%s"), *CheckpointSlot, *Error));
        return;
    }

    const bool bHadPulse = !Saved.Interceptor.IsEmpty();
    if (bHadPulse)
    {
        const double ModelSeconds = Saved.InterceptModelSeconds;
        const FVector Expected = FMath::Lerp(InitialThreat, ImpactPoint, ModelSeconds / ArrivalDuration);
        if (ModelSeconds < PulseDuration || ModelSeconds + PulseTimingMargin >= ArrivalDuration
            || FVector::DistSquared(Expected, Saved.Intercept) > FMath::Square(0.05)
            || FVector::DistSquared(PulseAperture, Saved.Intercept) < FMath::Square(MinimumInterceptDistance))
        {
            LogSnapshot(TEXT("checkpoint_failed"), FString::Printf(TEXT("slot=%s operation=load reason=invalid_intercept"), *CheckpointSlot));
            return;
        }
    }

    Snapshot.Phase = Saved.Outcome;
    Snapshot.Round = Saved.Round;
    Snapshot.Sequence = Saved.Sequence;
    Snapshot.Surveyor = MoveTemp(Saved.Surveyor);
    Snapshot.Interceptor = MoveTemp(Saved.Interceptor);
    Snapshot.Intercept = Saved.Intercept;

    const double Now = GetServerWorldTimeSeconds();
    if (bHadPulse)
    {
        // World time starts anew for each host process. Resume the settled image beyond the animated transit.
        Snapshot.PulseArrivesAt = Now - DiversionDisplaySeconds - 1.0;
        Snapshot.PulseStartedAt = Snapshot.PulseArrivesAt - PulseDuration;
        Snapshot.StartedAt = Snapshot.PulseArrivesAt - Saved.InterceptModelSeconds;
    }
    else
    {
        Snapshot.StartedAt = Now - ArrivalDuration;
    }
    Snapshot.ImpactAt = Snapshot.StartedAt + ArrivalDuration;
    ForceNetUpdate();
    LogCheckpoint(TEXT("checkpoint_restored"));
}

void ARiverlightWatchState::SaveCheckpoint()
{
    if (!bCanWriteCheckpoint)
    {
        return;
    }
    bCanWriteCheckpoint = false;
    const double InterceptModelSeconds = Snapshot.Interceptor.IsEmpty() ? 0.0 : Snapshot.PulseArrivesAt - Snapshot.StartedAt;
    const FRiverlightWatchCheckpoint Saved{Snapshot.Round, Snapshot.Sequence, Snapshot.Phase, Snapshot.Surveyor,
        Snapshot.Interceptor, Snapshot.Intercept, InterceptModelSeconds};
    FString Error;
    if (!RiverlightWatchCheckpoint::SaveNew(CheckpointSlot, Saved, Error))
    {
        LogSnapshot(TEXT("checkpoint_failed"), FString::Printf(TEXT("slot=%s operation=save reason=%s"), *CheckpointSlot, *Error));
        return;
    }
    LogCheckpoint(TEXT("checkpoint_saved"));
}

void ARiverlightWatchState::LogCheckpoint(const TCHAR* Event) const
{
    LogSnapshot(Event, FString::Printf(TEXT("slot=%s schema=%d saved_round=%d saved_sequence=%d outcome=%s"),
        *CheckpointSlot, RiverlightWatchCheckpoint::SchemaVersion, Snapshot.Round, Snapshot.Sequence, PhaseName(Snapshot.Phase)));
}

FVector ARiverlightWatchState::ApproachPosition(double AtTime) const
{
    if (Snapshot.ImpactAt <= Snapshot.StartedAt)
    {
        return InitialThreat;
    }
    const double Alpha = (AtTime - Snapshot.StartedAt) / (Snapshot.ImpactAt - Snapshot.StartedAt);
    return FMath::Lerp(InitialThreat, ImpactPoint, FMath::Clamp(Alpha, 0.0, 1.0));
}

FVector ARiverlightWatchState::GetThreatPosition() const
{
    const double Now = GetServerWorldTimeSeconds();
    if (Snapshot.Phase == ERiverlightWatchPhase::Diverted)
    {
        return Snapshot.Intercept + DeflectedVelocity * FMath::Clamp(Now - Snapshot.PulseArrivesAt, 0.0, DiversionDisplaySeconds);
    }
    return ApproachPosition(Now);
}

FVector ARiverlightWatchState::GetPulsePosition() const
{
    const double Alpha = FMath::Clamp((GetServerWorldTimeSeconds() - Snapshot.PulseStartedAt) / PulseDuration, 0.0, 1.0);
    return FMath::Lerp(PulseAperture, Snapshot.Intercept, Alpha);
}

bool ARiverlightWatchState::IsThreatActive() const
{
    return Snapshot.Phase != ERiverlightWatchPhase::Waiting && Snapshot.Phase != ERiverlightWatchPhase::Failed;
}

bool ARiverlightWatchState::IsPulseActive() const
{
    return Snapshot.Phase == ERiverlightWatchPhase::PulseTransit;
}

void ARiverlightWatchState::PresentEncounter()
{
    const bool bThreat = IsThreatActive();
    const bool bPulse = IsPulseActive();
    const bool bDiverted = Snapshot.Phase == ERiverlightWatchPhase::Diverted;
    RockBody->SetVisibility(bThreat);
    RockLobe->SetVisibility(bThreat);
    TrackTrail->SetVisibility(bThreat);
    PulseBody->SetVisibility(bPulse);
    PulseTrail->SetVisibility(bPulse);
    if (bThreat)
    {
        const double Time = GetServerWorldTimeSeconds();
        const FVector Threat = GetThreatPosition();
        RockRoot->SetWorldLocationAndRotation(Threat, FRotator(Time * 7.0, Time * 10.0, Time * 15.0));
        const FVector TrailAxis = (bDiverted ? DeflectedVelocity : ImpactPoint - InitialThreat).GetSafeNormal();
        TrackTrail->SetWorldLocationAndRotation(Threat - TrailAxis * 327.0, TrailAxis.Rotation());
        TrackTrail->SetWorldScale3D(FVector(5.8, 0.32, 0.32));
    }
    if (bPulse)
    {
        const FVector Position = GetPulsePosition();
        const FVector Heading = (Snapshot.Intercept - PulseAperture).GetSafeNormal();
        PulseBody->SetWorldLocation(Position);
        PulseTrail->SetWorldLocationAndRotation(Position - Heading * 100.0, Heading.Rotation());
    }
    if (TrackTint && bShowingDiversion != bDiverted)
    {
        bShowingDiversion = bDiverted;
        TrackTint->SetVectorParameterValue(TEXT("Color"), bDiverted ? FLinearColor(0.08f, 1.8f, 1.2f) : FLinearColor(1.1f, 0.35f, 0.10f));
    }
}

FString ARiverlightWatchState::GetWatchStatus() const
{
    switch (Snapshot.Phase)
    {
        case ERiverlightWatchPhase::Waiting: return TEXT("Waiting for two crew members");
        case ERiverlightWatchPhase::Approaching: return TEXT("Asteroid approaching the coast");
        case ERiverlightWatchPhase::Locked: return FString::Printf(TEXT("Track locked by %s"), *Snapshot.Surveyor);
        case ERiverlightWatchPhase::PulseTransit: return FString::Printf(TEXT("Pulse launched by %s"), *Snapshot.Interceptor);
        case ERiverlightWatchPhase::Diverted: return TEXT("Asteroid diverted. Coast safe.");
        case ERiverlightWatchPhase::Failed: return TEXT("The asteroid reached the coast.");
    }
    return FString();
}

FString ARiverlightWatchState::GetWatchReadout() const
{
    const double Now = GetServerWorldTimeSeconds();
    const double RangeM = FVector::Distance(GetThreatPosition(), PulseAperture) * 0.01;
    switch (Snapshot.Phase)
    {
        case ERiverlightWatchPhase::Waiting:
            return FString::Printf(TEXT("Crew %d / 2"), Snapshot.Connected);
        case ERiverlightWatchPhase::Approaching:
            return FString::Printf(TEXT("Modelled range %.1f m    Impact in %.1f s"), RangeM, FMath::Max(0.0, Snapshot.ImpactAt - Now));
        case ERiverlightWatchPhase::Locked:
            return FString::Printf(TEXT("Modelled range %.1f m    Lock %.1f s    Pulse %.2f s"), RangeM,
                FMath::Max(0.0, Snapshot.LockExpiresAt - Now), PulseDuration);
        case ERiverlightWatchPhase::PulseTransit:
            return FString::Printf(TEXT("Predicted contact in %.2f s"), FMath::Max(0.0, Snapshot.PulseArrivesAt - Now));
        case ERiverlightWatchPhase::Diverted:
            return FString::Printf(TEXT("Survey %s    Deflection %s    Round %d recorded"), *Snapshot.Surveyor, *Snapshot.Interceptor, Snapshot.Round);
        case ERiverlightWatchPhase::Failed:
            return FString::Printf(TEXT("Round %d recorded"), Snapshot.Round);
    }
    return FString();
}
