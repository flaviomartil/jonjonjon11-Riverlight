#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "RiverlightSharedCurrentExchange.generated.h"

class ARiverlightNeonBattleCity;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

// Shipping strips map overrides at startup. Only explicit host and join requests
// schedule travel after the ordinary standalone world has finished loading.
UCLASS()
class RIVERLIGHTUNREAL_API URiverlightExchangeTravel final : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;

private:
    void OnLoaded(UWorld* World);
    void StartTravel();
    FString Endpoint;
    bool bHost = false;
};

USTRUCT()
struct FRiverlightExchangeDrillView
{
    GENERATED_BODY()

    UPROPERTY() uint8 Connected = 0;
    UPROPERTY() uint8 OnPlates = 0;
    UPROPERTY() uint8 Ready = 0;
    UPROPERTY() int32 Completed = 0;
    UPROPERTY() double ReadyUntil = 0.0;
    UPROPERTY() bool bStepOffToReset = false;
};

UCLASS()
class RIVERLIGHTUNREAL_API ARiverlightSharedCurrentExchangeState : public AGameStateBase
{
    GENERATED_BODY()

public:
    bool OpenOnServer(int32 SeatCount);
    int32 GetCapacity() const { return Capacity; }
    bool HasLocalCity() const { return bLocalCityReady; }
    const FGuid& GetSession() const { return Session; }
    const FRiverlightExchangeDrillView& GetDrill() const { return Drill; }
    const UStaticMeshComponent* GetLocalPlate(int32 Seat) const;
    void PublishDrill(const FRiverlightExchangeDrillView& View);

    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
    virtual void BeginPlay() override;

private:
    UFUNCTION() void OnRep_Session();
    UFUNCTION() void OnRep_Drill();
    bool BuildLocalCity();

    UPROPERTY(ReplicatedUsing=OnRep_Session) uint8 Capacity = 0;
    UPROPERTY(ReplicatedUsing=OnRep_Session) FGuid Session;
    UPROPERTY(ReplicatedUsing=OnRep_Drill) FRiverlightExchangeDrillView Drill;
    UPROPERTY(Transient) TObjectPtr<ARiverlightNeonBattleCity> LocalCity;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Plates;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> PlateMaterials;
    bool bLocalCityReady = false;
};

UCLASS()
class RIVERLIGHTUNREAL_API ARiverlightSharedCurrentExchangeController : public APlayerController
{
    GENERATED_BODY()

public:
    int32 GetExchangeSeat() const { return Seat; }
    void AssignExchangeSeat(int32 NewSeat);
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual void PlayerTick(float DeltaSeconds) override;

protected:
    virtual void SetupInputComponent() override;

private:
    void MoveForward(float Value);
    void MoveRight(float Value);
    void LookRight(float Value);
    void LookUp(float Value);
    void GamepadLookRight(float Value);
    void GamepadLookUp(float Value);
    void StartJump();
    void FinishJump();
    void ReadyOnPlate();
    void ReturnToSolo();

    UFUNCTION(Server, Reliable) void ServerExchangeSceneReady(FGuid Session);
    UFUNCTION(Server, Reliable) void ServerExchangeReady(FGuid Session);

    UPROPERTY(Replicated) int32 Seat = INDEX_NONE;
    double NextSceneReadyRequest = 0.0;
};

UCLASS()
class RIVERLIGHTUNREAL_API ARiverlightSharedCurrentExchangeHUD : public AHUD
{
    GENERATED_BODY()

public:
    virtual void DrawHUD() override;
};

UCLASS()
class RIVERLIGHTUNREAL_API ARiverlightSharedCurrentExchangeMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ARiverlightSharedCurrentExchangeMode();
    virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
    virtual void InitGameState() override;
    virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId,
        FString& ErrorMessage) override;
    virtual FString InitNewPlayer(APlayerController* NewPlayer, const FUniqueNetIdRepl& UniqueId,
        const FString& Options, const FString& Portal = TEXT("")) override;
    virtual void RestartPlayer(AController* NewPlayer) override;
    virtual void Logout(AController* Exiting) override;
    virtual void Tick(float DeltaSeconds) override;

    void AcceptSceneReady(ARiverlightSharedCurrentExchangeController& Player, const FGuid& Session);
    void AcceptReady(ARiverlightSharedCurrentExchangeController& Player, const FGuid& Session);

private:
    struct FSeat
    {
        TWeakObjectPtr<ARiverlightSharedCurrentExchangeController> Controller;
        double LastReadyRequest = -1.0;
        bool bGeometryReady = false;
        bool bReportedGrounded = false;
    };

    int32 FindSeat(const AController* Player) const;
    int32 FindGuestSeat() const;
    bool PawnOnPlate(int32 Seat) const;
    void RefreshDrill(double Now);

    FSeat Seats[4];
    int32 Capacity = 2;
    bool bNetworkSession = false;
    FRiverlightExchangeDrillView Drill;
    bool bAuthorizedRoute = false;
};
