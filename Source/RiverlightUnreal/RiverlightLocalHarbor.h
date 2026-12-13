#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "IpNetDriver.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "RiverlightLocalHarbor.generated.h"

UCLASS(Transient)
class URiverlightHarborNetDriver final : public UIpNetDriver
{
    GENERATED_BODY()

    bool InitListen(FNetworkNotify* Notify, FURL& URL, bool bReuse, FString& Error) override;
    FUniqueSocket CreateAndBindSocket(TSharedRef<FInternetAddr> Address, int32 Port,
        bool bReuse, int32 ReceiveSize, int32 SendSize, FString& Error) override;
};

UCLASS()
class URiverlightLocalHarbor final : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    void Initialize(FSubsystemCollectionBase& Collection) override;
    void Deinitialize() override;
    void Enter(APlayerController& Player, bool bHost);
    void Leave(APlayerController& Player);
    const FString& GetFeedback() const { return Feedback; }

private:
    void OnLoaded(UWorld* World);
    void OnNetworkFailure(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Failure, const FString& Reason);
    void OnTravelFailure(UWorld* World, ETravelFailure::Type Failure, const FString& Reason);
    void Recover(const TCHAR* Message, const FString& Reason);
    void ReturnToAcademy(UWorld& World);

    enum class ERoute { Idle, Hosting, Joining, Active, Returning };
    ERoute Route = ERoute::Idle;
    FString Feedback;
    bool bCanHost = false;
};
