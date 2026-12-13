#include "RiverlightSharedEarthTravel.h"

#include "Engine/GameInstance.h"
#include "Engine/NetConnection.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "RiverlightLocalHarbor.h"
#include "RiverlightWaterfrontJournal.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightSharedDefense, Log, All);

bool URiverlightSharedEarthSession::OpenRegion(bool bDeck, const FString& IncomingSession, bool bEnableDefense, bool bEnableCamp)
{
    if (IncomingSession.IsEmpty() && !bDeck)
    {
        Session = FGuid::NewGuid();
        Leg = 0;
        bPending = false;
        bDestinationDeck = false;
        bDestinationSortie = false;
        bInSortie = false;
        bLargeBodySortie = false;
        bInDeck = false;
        bDefenseEnabled = bEnableDefense;
        bFieldCampEnabled = bEnableCamp;
        bCollegeMorning = false;
        DefenseProfile.Reset();
        bLunarSortie = bLunarProofPending = bLunarProofFiled = false;
        LunarOuting.Invalidate();
        LunarDepartureDriver.Reset();
        LunarGuestConnection.Reset();
        LunarGravity[0] = LunarGravity[1] = 0.0;
        WatchTransfer = EWatchTransfer::None;
        bInWatch = false;
        WatchOuting.Invalidate();
        WatchProfile.Reset();
        WatchPassengers[0].Reset();
        WatchPassengers[1].Reset();
        Briefed[0] = Briefed[1] = false;
        Observations[0] = Observations[1] = 0;
        AcademyFlume = FRiverlightWaveSnapshot();
        return true;
    }
    if (bInWatch || WatchTransfer != EWatchTransfer::None || bDestinationSortie
        || bDeck != bDestinationDeck || !ConsumeArrival(IncomingSession))
    {
        return false;
    }
    bInDeck = bDeck;
    bInSortie = false;
    return true;
}

bool URiverlightSharedEarthSession::ResumeFieldCamp(int32 SavedLeg)
{
    if (Session.IsValid() || SavedLeg <= 0)
    {
        return false;
    }
    Session = FGuid::NewGuid();
    Leg = SavedLeg;
    bInDeck = true;
    bFieldCampEnabled = true;
    return true;
}

bool URiverlightSharedEarthSession::ConsumeArrival(const FString& IncomingSession)
{
    FGuid Incoming;
    if (!bPending || !FGuid::ParseExact(IncomingSession, EGuidFormats::Digits, Incoming) || Incoming != Session)
    {
        return false;
    }
    bPending = false;
    return true;
}

bool URiverlightSharedEarthSession::OpenSortie(const FString& IncomingSession, const FString& InProfilePrefix, bool bLargeBody, bool bLunar,
    const UWorld* ArrivalWorld)
{
    if (bLunar && (!ArrivalWorld || !RiverlightSharedEarthTravel::IsLocalHarbor(*ArrivalWorld)
        || ArrivalWorld->GetNetDriver() != LunarDepartureDriver.Get()))
    {
        return false;
    }
    if (!bDefenseEnabled || !bInDeck || !bDestinationSortie || DefenseProfile != InProfilePrefix
        || bLunar != bLunarSortie || bLargeBody != bLargeBodySortie || !ConsumeArrival(IncomingSession))
    {
        return false;
    }
    LunarDepartureDriver.Reset();
    bInSortie = true;
    bInDeck = false;
    bDestinationSortie = false;
    UE_LOG(LogRiverlightSharedDefense, Display, TEXT("Riverlight shared-defense event=regional_sortie leg=%d session=%s profile=%s%s"),
        Leg, *Session.ToString(EGuidFormats::Digits), *DefenseProfile, bLargeBodySortie ? TEXT(" scenario=large_body") : TEXT(""));
    return true;
}

bool URiverlightSharedEarthSession::StartSortie(UWorld& World, const FString& InProfilePrefix, bool bLargeBody, bool bLunar,
    APlayerController* Beacon)
{
    if (!bDefenseEnabled || !bInDeck || bPending || bLunarProofPending || !World.IsNetMode(NM_ListenServer)
        || (bLunar && (!RiverlightSharedEarthTravel::IsLocalHarbor(World)
            || World.GetOutermost()->GetName() != TEXT("/Game/Maps/EarthSurvey")))
        || RiverlightWaterfrontJournal::SlotName(InProfilePrefix, 0).IsEmpty())
    {
        return false;
    }
    const FString Prefix = InProfilePrefix.IsEmpty() ? TEXT("Default") : InProfilePrefix;
    const FString Url = FString::Printf(
        TEXT("/Game/Maps/EarthSurvey?game=OrbitalCrew?listen?OrbitScenario=%s?WaterfrontProfile=%s?RiverlightEarthSession=%s"),
        bLunar ? TEXT("Lunar") : bLargeBody ? TEXT("LargeBody") : TEXT("Convoy"), *Prefix, *Session.ToString(EGuidFormats::Digits));
    DefenseProfile = Prefix;
    bLargeBodySortie = bLargeBody;
    bLunarSortie = bLunar;
    if (bLunar)
    {
        LunarDepartureDriver = World.GetNetDriver();
        LunarGuestConnection = Beacon ? Beacon->GetNetConnection() : nullptr;
    }
    if (!TravelDefense(World, Url, true))
    {
        DefenseProfile.Reset();
        bLargeBodySortie = bLunarSortie = false;
        LunarDepartureDriver.Reset();
        LunarGuestConnection.Reset();
        return false;
    }
    if (bLunar)
    {
        LunarOuting = FGuid::NewGuid();
        LunarGravity[0] = LunarGravity[1] = 0.0;
        bLunarProofFiled = false;
    }
    return true;
}

bool URiverlightSharedEarthSession::IsLunarGuestInTransit() const
{
    const auto* Connection = LunarGuestConnection.Get();
    return Connection && Connection->GetConnectionState() == USOCK_Open;
}

bool URiverlightSharedEarthSession::TakeLunarGuest(const APlayerController& Player)
{
    if (!IsLunarGuestInTransit() || Player.GetNetConnection() != LunarGuestConnection.Get())
    {
        return false;
    }
    LunarGuestConnection.Reset();
    return true;
}

bool URiverlightSharedEarthSession::RecordDefense(int32 Seat, double RimClearanceM, int32 Contacts)
{
    UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
    AGameModeBase* Mode = World ? World->GetAuthGameMode() : nullptr;
    if (!Mode || !bInSortie || !bDefenseEnabled || bPending || bLunarSortie)
    {
        return false;
    }
    const FString Slot = RiverlightWaterfrontJournal::SlotName(DefenseProfile, Seat);
    bool bAlreadyFiled = false;
    const bool bWritten = bLargeBodySortie
        ? RiverlightWaterfrontJournal::RecordLargeBodyDefense(*Mode, Slot, RimClearanceM, Contacts, bAlreadyFiled)
        : RiverlightWaterfrontJournal::RecordDefense(*Mode, Slot, bAlreadyFiled);
    const FString Outcome = bLargeBodySortie
        ? FString::Printf(TEXT(" scenario=large_body rim_clearance_m=%.5f deflection_contacts=%d"), RimClearanceM, Contacts)
        : FString();
    UE_LOG(LogRiverlightSharedDefense, Display,
        TEXT("Riverlight shared-defense event=journal_write seat=%s role=%s slot=%s leg=%d session=%s saved=%d existing=%d%s"),
        Seat == 0 ? TEXT("Mooring") : TEXT("Beacon"), Seat == 0 ? TEXT("Pilot") : TEXT("Systems"), *Slot,
        Leg, *Session.ToString(EGuidFormats::Digits), bWritten, bAlreadyFiled, *Outcome);
    return bWritten;
}

uint8 URiverlightSharedEarthSession::ReadSortieStyle(UObject& Owner, int32 Seat) const
{
    return RiverlightWaterfrontJournal::ReadStyle(RiverlightWaterfrontJournal::Load(Owner,
        RiverlightWaterfrontJournal::SlotName(DefenseProfile, Seat)));
}

bool URiverlightSharedEarthSession::ReturnFromSortie(UWorld& World, APlayerController* Beacon)
{
    if (!bInSortie || bPending || !World.IsNetMode(NM_ListenServer))
    {
        return false;
    }
    const FString Url = FString::Printf(
        TEXT("%s?game=Waterfront?listen?WaterfrontSeat=Mooring?WaterfrontProfile=%s?RiverlightEarthSession=%s"),
        bLunarSortie ? TEXT("/Game/Maps/EarthSurvey") : TEXT("/Game/Maps/AcademyDojo"), *DefenseProfile, *Session.ToString(EGuidFormats::Digits));
    if (bLunarSortie)
    {
        LunarGuestConnection = Beacon ? Beacon->GetNetConnection() : nullptr;
    }
    if (!TravelDefense(World, Url, false))
    {
        LunarGuestConnection.Reset();
        return false;
    }
    return true;
}

bool URiverlightSharedEarthSession::TravelDefense(UWorld& World, const FString& Url, bool bToSortie)
{
    bPending = true;
    bDestinationDeck = bLunarSortie && !bToSortie;
    bDestinationSortie = bToSortie;
    ++Leg;
    if (!World.ServerTravel(Url + RiverlightSharedEarthTravel::LocalHarborTravelOptions(World), true))
    {
        --Leg;
        bPending = false;
        bDestinationSortie = false;
        return false;
    }
    UE_LOG(LogRiverlightSharedDefense, Display, TEXT("Riverlight shared-defense event=journey_depart from=%s to=%s leg=%d session=%s%s"),
        bToSortie ? TEXT("deck") : TEXT("sortie"), bToSortie ? TEXT("sortie") : bLunarSortie ? TEXT("deck") : TEXT("academy"),
        Leg, *Session.ToString(EGuidFormats::Digits), bLargeBodySortie ? TEXT(" scenario=large_body") : TEXT(""));
    return true;
}

bool URiverlightSharedEarthSession::TravelWatch(UWorld& World, bool bToWatch, const FString& ProfilePrefix,
    APlayerController& Mooring, APlayerController& Beacon)
{
    using namespace RiverlightSharedEarthTravel;
    if (bPending || bInDeck || bInSortie || bInWatch == bToWatch || !Session.IsValid() || !IsLocalHarbor(World)
        || !Mooring.IsLocalController() || Beacon.IsLocalController() || !Beacon.GetNetConnection()
        || Mooring.GetWorld() != &World || Beacon.GetWorld() != &World
        || RiverlightWaterfrontJournal::SlotName(ProfilePrefix, 0).IsEmpty()
        || (!bToWatch && WatchProfile != ProfilePrefix))
    {
        return false;
    }

    WatchProfile = ProfilePrefix;
    if (!WatchOuting.IsValid())
    {
        WatchOuting = FGuid::NewGuid();
    }
    WatchPassengers[0] = &Mooring;
    WatchPassengers[1] = &Beacon;
    const TCHAR* RegionPath = bToWatch ? TEXT("/Game/Maps/CoastalWatch?game=Watch")
        : TEXT("/Game/Maps/AcademyDojo?game=Waterfront");
    const FString Url = FString::Printf(TEXT("%s?listen?WaterfrontSeat=Mooring?WaterfrontProfile=%s?RiverlightWatchSession=%s"),
        RegionPath, *WatchProfile, *Session.ToString(EGuidFormats::Digits)) + LocalHarborTravelOptions(World);
    WatchTransfer = bToWatch ? EWatchTransfer::ToWatch : EWatchTransfer::ToAcademy;
    bPending = true;
    ++Leg;
    if (!World.ServerTravel(Url, true))
    {
        --Leg;
        bPending = false;
        WatchTransfer = EWatchTransfer::None;
        WatchPassengers[0].Reset();
        WatchPassengers[1].Reset();
        return false;
    }
    UE_LOG(LogRiverlightSharedDefense, Display,
        TEXT("Riverlight shared-watch event=departure region=%s leg=%d session=%s outing=%s"),
        bToWatch ? TEXT("watch") : TEXT("academy"), Leg, *Session.ToString(EGuidFormats::Digits),
        *WatchOuting.ToString(EGuidFormats::Digits));
    return true;
}

bool URiverlightSharedEarthSession::OpenWatch(UWorld& World, const FString& IncomingSession,
    bool bToWatch, const FString& ProfilePrefix)
{
    const EWatchTransfer Expected = bToWatch ? EWatchTransfer::ToWatch : EWatchTransfer::ToAcademy;
    if (WatchTransfer != Expected || bInWatch == bToWatch || WatchProfile != ProfilePrefix
        || !RiverlightSharedEarthTravel::IsLocalHarbor(World) || !ConsumeArrival(IncomingSession))
    {
        return false;
    }
    WatchTransfer = EWatchTransfer::None;
    bInWatch = bToWatch;
    bDestinationDeck = false;
    return true;
}

int32 URiverlightSharedEarthSession::TakeWatchSeat(const AController* Controller)
{
    for (int32 Seat = 0; Seat < 2; ++Seat)
    {
        if (Controller && WatchPassengers[Seat].Get() == Controller)
        {
            WatchPassengers[Seat].Reset();
            return Seat;
        }
    }
    return INDEX_NONE;
}

bool URiverlightSharedEarthSession::IsWatchGuestInTransit() const
{
    const auto* Guest = WatchPassengers[1].Get();
    return Guest && Guest->GetNetConnection();
}

bool RiverlightSharedEarthTravel::IsLocalHarbor(const UWorld& World)
{
    return World.IsNetMode(NM_ListenServer) && World.WorldType == EWorldType::Game
        && World.GetNetDriver() && World.GetNetDriver()->IsA<URiverlightHarborNetDriver>();
}

bool RiverlightSharedEarthTravel::IsLoopback(const FString& Address)
{
    return Address == TEXT("127.0.0.1") || Address.StartsWith(TEXT("127.0.0.1:"));
}

bool RiverlightSharedEarthTravel::IsAt(const ACharacter& Character, const FVector& Anchor, double ReachCm)
{
    const auto* Movement = Character.GetCharacterMovement();
    return Movement && Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor()
        && FMath::Abs(Movement->CurrentFloor.HitResult.ImpactPoint.Z - Anchor.Z) <= 15.0
        && FVector::DistSquared2D(Character.GetActorLocation(), Anchor) <= FMath::Square(ReachCm);
}

FString RiverlightSharedEarthTravel::LocalHarborTravelOptions(const UWorld& World)
{
    FString Options;
    if (FCString::Strcmp(World.URL.GetOption(TEXT("RiverlightSharedHarbor="), TEXT("")), TEXT("1")) == 0)
    {
        Options += TEXT("?RiverlightSharedHarbor=1");
    }
    if (FCString::Stricmp(World.URL.GetOption(TEXT("NetDriverDef="), TEXT("")), TEXT("RiverlightLocalHarbor")) == 0)
    {
        Options += TEXT("?NetDriverDef=RiverlightLocalHarbor");
    }
    return Options;
}

const TCHAR* RiverlightSharedEarthTravel::Region(bool bDeck)
{
    return bDeck ? TEXT("deck") : TEXT("academy");
}
