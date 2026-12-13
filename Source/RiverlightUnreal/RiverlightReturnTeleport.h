#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "RiverlightReturnTeleport.generated.h"

class AController;
class APlayerController;
class ARiverlightFlightSurveyor;
class ULocalPlayer;
class UWorld;

namespace RiverlightReturnTeleport
{
    void BuildDepartureAnchor(UWorld& World);
    void BuildArrivalAnchor(UWorld& World);
    FString GetStatus(const ARiverlightFlightSurveyor& Pilot);
    bool Request(APlayerController& Player, FString& OutStatus);
    bool CompleteArrival(AController& Player, const FString& TravelOptions);
}

UCLASS()
class URiverlightReturnTransit : public UGameInstanceSubsystem
{
    GENERATED_BODY()

private:
    friend bool RiverlightReturnTeleport::Request(APlayerController& Player, FString& OutStatus);
    friend bool RiverlightReturnTeleport::CompleteArrival(AController& Player, const FString& TravelOptions);

    TWeakObjectPtr<ULocalPlayer> Initiator;
    FGuid Identity;
    FGuid PendingTicket;
    FGuid ConsumedTicket;
    FString PassengerName;
    double ExpiresAt = 0.0;
};
