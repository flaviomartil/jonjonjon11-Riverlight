#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "RiverlightWaveBench.h"
#include "RiverlightSharedEarthTravel.generated.h"

class ACharacter;
class APlayerController;
class UNetConnection;
class UNetDriver;

USTRUCT()
struct FRiverlightSharedWatchView
{
    GENERATED_BODY()

    UPROPERTY() bool bEnabled = false;
    UPROPERTY() uint8 Votes = 0;
    UPROPERTY() FGuid Outing;
    UPROPERTY() FGuid Proof;
    UPROPERTY() FGuid ProofSession;
};

USTRUCT()
struct FRiverlightSharedEarthView
{
    GENERATED_BODY()

    UPROPERTY() FGuid Session;
    UPROPERTY() int32 Leg = 0;
    UPROPERTY() int32 SampleIndex = 2;
    UPROPERTY() int32 SampleRevision = 0;
    UPROPERTY() uint8 Votes = 0;
    UPROPERTY() bool bDeparting = false;
    UPROPERTY() bool bFieldCampEnabled = false;
    UPROPERTY() bool bCollegeMorning = false;
    UPROPERTY() bool bCampRestored = false;
    UPROPERTY() FGuid CampId;
    UPROPERTY() uint8 CampVotes = 0;
    UPROPERTY() FRiverlightSharedWatchView Watch;
    UPROPERTY() FGuid LunarProof;
};

UCLASS()
class URiverlightSharedEarthSession : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    bool OpenRegion(bool bDeck, const FString& IncomingSession, bool bEnableDefense = false, bool bEnableCamp = false);
    bool ResumeFieldCamp(int32 SavedLeg);
    bool OpenSortie(const FString& IncomingSession, const FString& InProfilePrefix, bool bLargeBody, bool bLunar = false,
        const UWorld* ArrivalWorld = nullptr);
    bool StartSortie(UWorld& World, const FString& InProfilePrefix, bool bLargeBody, bool bLunar = false,
        APlayerController* Beacon = nullptr);
    bool IsLunarGuestInTransit() const;
    bool TakeLunarGuest(const APlayerController& Player);
    bool RecordDefense(int32 Seat, double RimClearanceM, int32 Contacts);
    bool ReturnFromSortie(UWorld& World, APlayerController* Beacon = nullptr);
    uint8 ReadSortieStyle(UObject& Owner, int32 Seat) const;
    bool TravelWatch(UWorld& World, bool bToWatch, const FString& ProfilePrefix,
        APlayerController& Mooring, APlayerController& Beacon);
    bool OpenWatch(UWorld& World, const FString& IncomingSession, bool bToWatch, const FString& ProfilePrefix);
    int32 TakeWatchSeat(const AController* Controller);
    bool IsWatchGuestInTransit() const;
    bool IsInWatch() const { return bInWatch; }

    FGuid LunarOuting;
    double LunarGravity[2] = {};
    bool bLunarProofPending = false;
    bool bLunarProofFiled = false;

    FGuid WatchOuting;
    FString WatchProfile;

    FGuid Session;
    int32 Leg = 0;
    bool bPending = false;
    bool bDestinationDeck = false;
    bool bDefenseEnabled = false;
    bool bFieldCampEnabled = false;
    bool bCollegeMorning = false;
    bool Briefed[2] = {};
    uint8 Observations[2] = {};
    FRiverlightWaveSnapshot AcademyFlume;

private:
    bool ConsumeArrival(const FString& IncomingSession);
    bool TravelDefense(UWorld& World, const FString& Url, bool bToSortie);
    bool bDestinationSortie = false;
    bool bInSortie = false;
    bool bLargeBodySortie = false;
    bool bLunarSortie = false;
    bool bInDeck = false;
    FString DefenseProfile;
    TWeakObjectPtr<UNetDriver> LunarDepartureDriver;
    TWeakObjectPtr<UNetConnection> LunarGuestConnection;
    enum class EWatchTransfer { None, ToWatch, ToAcademy };
    EWatchTransfer WatchTransfer = EWatchTransfer::None;
    bool bInWatch = false;
    TWeakObjectPtr<APlayerController> WatchPassengers[2];
};

namespace RiverlightSharedEarthTravel
{
    inline const FVector AcademyWatchGate(-2160, -180, 0);
    inline const FVector WatchReturnGate(-620, 0, 0);
    inline constexpr double WatchGateReachCm = 145.0;
    bool IsLocalHarbor(const UWorld& World);
    bool IsLoopback(const FString& Address);
    bool IsAt(const ACharacter& Character, const FVector& Anchor, double ReachCm);
    FString LocalHarborTravelOptions(const UWorld& World);
    const TCHAR* Region(bool bDeck);
}
