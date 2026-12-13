#include "RiverlightLocalHarbor.h"
#include "RiverlightCollegeMorning.h"

#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "IPAddress.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RiverlightSharedWaterfront.h"
#include "SocketSubsystem.h"
#include "Sockets.h"
#include "UObject/UObjectGlobals.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightLocalHarbor, Log, All);

namespace
{
constexpr int32 HarborPort = 17777;
constexpr TCHAR Loopback[] = TEXT("127.0.0.1");
constexpr TCHAR Academy[] = TEXT("/Game/Maps/AcademyDojo");
constexpr TCHAR SoloOptions[] = TEXT("RiverlightSunlitCourtyard");
constexpr TCHAR DriverName[] = TEXT("RiverlightLocalHarbor");
}

bool URiverlightHarborNetDriver::InitListen(FNetworkNotify* InNotify, FURL& URL, bool, FString& Error)
{
    URL.Port = HarborPort;
    MaxPortCountToTry = 0;
    bExitOnBindFailure = false;
    return Super::InitListen(InNotify, URL, false, Error);
}

FUniqueSocket URiverlightHarborNetDriver::CreateAndBindSocket(TSharedRef<FInternetAddr> Address, int32 Port,
    bool, int32 ReceiveSize, int32 SendSize, FString& Error)
{
    if (Address->GetProtocolType() != FNetworkProtocolTypes::IPv4 || Port != HarborPort)
    {
        Error = TEXT("Shared Harbor requires its fixed IPv4 loopback endpoint.");
        return nullptr;
    }

    // The 5.8 resolver passes each candidate address to this hook before the actual bind.
    bool bValid = false;
    Address->SetIp(Loopback, bValid);
    if (!bValid || Address->ToString(false) != Loopback)
    {
        Error = TEXT("Shared Harbor could not select the loopback address.");
        return nullptr;
    }

    FUniqueSocket Socket = Super::CreateAndBindSocket(Address, Port, false, ReceiveSize, SendSize, Error);
    if (Socket)
    {
        Socket->GetAddress(*Address);
        if (Address->ToString(false) != Loopback || Address->GetPort() != HarborPort)
        {
            Error = TEXT("Shared Harbor socket did not report the required loopback endpoint.");
            return nullptr;
        }
        UE_LOG(LogRiverlightLocalHarbor, Display, TEXT("event=listener_bound address=%s"), *Address->ToString(true));
    }
    return Socket;
}

void URiverlightLocalHarbor::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    if (!GEngine)
    {
        return;
    }

    const FName Name(DriverName);
    const FName Class(*URiverlightHarborNetDriver::StaticClass()->GetPathName());
    auto* Definition = GEngine->NetDriverDefinitions.FindByPredicate(
        [Name](const FNetDriverDefinition& Entry) { return Entry.DefName == Name; });
    if (!Definition)
    {
        Definition = &GEngine->NetDriverDefinitions.AddDefaulted_GetRef();
        Definition->DefName = Name;
        Definition->DriverClassName = Class;
        Definition->DriverClassNameFallback = Class;
    }
    FString Overrides;
    bCanHost = Definition->DriverClassName == Class && Definition->DriverClassNameFallback == Class
        && !FParse::Value(FCommandLine::Get(), TEXT("NetDriverOverrides="), Overrides);
    GEngine->OnNetworkFailure().AddUObject(this, &ThisClass::OnNetworkFailure);
    GEngine->OnTravelFailure().AddUObject(this, &ThisClass::OnTravelFailure);
    FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ThisClass::OnLoaded);
}

void URiverlightLocalHarbor::Deinitialize()
{
    if (GEngine)
    {
        GEngine->OnNetworkFailure().RemoveAll(this);
        GEngine->OnTravelFailure().RemoveAll(this);
    }
    FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);
    Super::Deinitialize();
}

void URiverlightLocalHarbor::Enter(APlayerController& Player, bool bHost)
{
    UWorld* World = Player.GetWorld();
    if (Route != ERoute::Idle || !World || World->WorldType != EWorldType::Game || !Player.IsLocalController())
    {
        return;
    }
    if (bHost && !bCanHost)
    {
        Feedback = TEXT("Local host unavailable. F8 joins an existing local host.");
        return;
    }

    Route = bHost ? ERoute::Hosting : ERoute::Joining;
    Feedback = bHost ? TEXT("Opening Shared Harbor as Mooring...") : TEXT("Joining Shared Harbor as Beacon...");
    UE_LOG(LogRiverlightLocalHarbor, Display, TEXT("event=%s endpoint=%s:%d"), bHost ? TEXT("host_requested") : TEXT("join_requested"),
        Loopback, HarborPort);
    if (bHost)
    {
        FString Options = FString::Printf(TEXT("game=Waterfront?listen?NetDriverDef=%s?WaterfrontSeat=Mooring?WaterfrontProfile=AcademyLocalHarbor?RiverlightSharedHarbor=1?RiverlightSharedDefense=1"), DriverName);
        if (World->URL.HasOption(RiverlightCollegeMorning::Option))
        {
            Options += FString(TEXT("?")) + RiverlightCollegeMorning::SharedOption;
        }
        UGameplayStatics::OpenLevel(&Player, FName(Academy), true, Options);
    }
    else
    {
        Player.ClientTravel(FString::Printf(TEXT("%s:%d?WaterfrontSeat=Beacon"), Loopback, HarborPort), TRAVEL_Absolute);
    }
}

void URiverlightLocalHarbor::Leave(APlayerController& Player)
{
    if (Route != ERoute::Returning && Player.IsLocalController() && Player.GetWorld()->WorldType == EWorldType::Game)
    {
        UE_LOG(LogRiverlightLocalHarbor, Display, TEXT("event=leave_requested net_mode=%d"), Player.GetNetMode());
        Route = ERoute::Returning;
        Feedback = TEXT("Left Shared Harbor. Solo Academy journal reopened.");
        ReturnToAcademy(*Player.GetWorld());
    }
}

void URiverlightLocalHarbor::ReturnToAcademy(UWorld& World)
{
    UGameplayStatics::OpenLevel(&World, FName(Academy), true, SoloOptions);
}

void URiverlightLocalHarbor::OnLoaded(UWorld* World)
{
    if (!World || World->GetGameInstance() != GetGameInstance() || World->WorldType != EWorldType::Game)
    {
        return;
    }
    if (Route == ERoute::Returning && World->GetNetMode() == NM_Standalone
        && World->URL.HasOption(SoloOptions))
    {
        Route = ERoute::Idle;
        UE_LOG(LogRiverlightLocalHarbor, Display, TEXT("event=solo_academy_return"));
    }
    else if ((Route == ERoute::Hosting && World->GetNetMode() == NM_ListenServer)
        || (Route == ERoute::Joining && World->GetNetMode() == NM_Client))
    {
        Route = ERoute::Active;
        Feedback.Reset();
        UE_LOG(LogRiverlightLocalHarbor, Display, TEXT("event=shared_map_loaded net_mode=%d"), World->GetNetMode());
    }
}

void URiverlightLocalHarbor::OnNetworkFailure(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type, const FString& Reason)
{
    if (World && World->GetGameInstance() != GetGameInstance())
    {
        return;
    }

    if (Route == ERoute::Hosting)
    {
        Recover(TEXT("Could not host on local port 17777. Close the other host or press F8 to join it."), Reason);
    }
    else if (Route == ERoute::Joining || (Route == ERoute::Active && World && World->GetNetMode() == NM_Client))
    {
        if (!World && (!Driver || Driver->NetDriverName != FName(TEXT("PendingNetDriver"))))
        {
            return;
        }
        Recover(TEXT("Shared Harbor connection ended. Check that the local host is open and Beacon is free, then press F8."), Reason);
    }
}

void URiverlightLocalHarbor::OnTravelFailure(UWorld* World, ETravelFailure::Type, const FString& Reason)
{
    if (World && World->GetGameInstance() == GetGameInstance()
        && (Route == ERoute::Hosting || Route == ERoute::Joining || Route == ERoute::Active))
    {
        Recover(TEXT("Could not open Shared Harbor. Press F7 to host or F8 to retry joining."), Reason);
    }
}

void URiverlightLocalHarbor::Recover(const TCHAR* Message, const FString& Reason)
{
    Route = ERoute::Returning;
    Feedback = Message;
    UE_LOG(LogRiverlightLocalHarbor, Warning, TEXT("event=connection_failed reason=%s"), *Reason);
    // Engine failure handlers and pending-game cleanup can change the scheduled travel this frame.
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float)
    {
        if (UWorld* World = GetGameInstance()->GetWorld(); World && Route == ERoute::Returning)
        {
            ReturnToAcademy(*World);
        }
        return false;
    }));
}
