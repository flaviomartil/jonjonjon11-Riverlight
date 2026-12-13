#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "RiverlightOrbitalCrewController.generated.h"

class ACameraActor;
class ARiverlightOrbitalCrewState;

UCLASS()
class ARiverlightOrbitalCrewController : public APlayerController
{
    GENERATED_BODY()

public:
    ARiverlightOrbitalCrewController();
    virtual void SetupInputComponent() override;
    virtual void PlayerTick(float DeltaSeconds) override;
    virtual void FlushPressedKeys() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    void SetCrewSeat(int32 NewSeat);
    int32 GetCrewSeat() const { return Seat; }
    FString GetCrewFeedback() const;
    UFUNCTION(Client, Reliable) void ClientCrewFeedback(const FString& Message);

private:
    void SetForward(float Value);
    void SetRight(float Value);
    void SteerYaw(float Value);
    void SteerPitch(float Value);
    void ClimbOn();
    void ClimbOff();
    void DescendOn();
    void DescendOff();
    void BrakeOn();
    void BrakeOff();
    void LaunchOrRecover();
    void Track();
    void SelectContact();
    void Fire();
    void VoteReset();
    void VoteReturn();
    void BoardOrExit();
    void SendAction(uint8 Action);
    void UpdateCrewCamera(const ARiverlightOrbitalCrewState& State, float DeltaSeconds);
    void ObserveCrew(const ARiverlightOrbitalCrewState& State, double Now);

    UFUNCTION(Server, Unreliable) void ServerCrewAxes(float Forward, float Right, uint8 HoldMask,
        float Yaw, float Pitch, int32 ExpectedAxesEpoch, int32 Serial);
    UFUNCTION(Server, Reliable) void ServerCrewAction(uint8 Action, int32 ExpectedSortie, int32 ExpectedEpoch);

    UPROPERTY(Replicated) int32 Seat = INDEX_NONE;
    UPROPERTY() TObjectPtr<ACameraActor> SystemsCamera;
    FVector2f Axes = FVector2f::ZeroVector;
    float AimYaw = 0.f;
    float AimPitch = 0.f;
    uint8 Holds = 0;
    int32 InputSerial = 0;
    int32 LastRevision = INDEX_NONE;
    int32 LastAxesEpoch = INDEX_NONE;
    double NextAxes = 0.0;
    double NextObserve = 0.0;
    FString Feedback;
    double FeedbackUntil = 0.0;
    TWeakObjectPtr<APawn> LastWalkPawn;
    int32 CameraEpoch = INDEX_NONE;
    FVector LastCrewCameraTarget = FVector::ZeroVector;
    bool bReadyLogged = false;
    bool bHadPilotControls = false;
    uint8 LastVisiblePulses = 0;
};

UCLASS()
class ARiverlightOrbitalCrewHUD : public AHUD
{
    GENERATED_BODY()

public:
    virtual void DrawHUD() override;
};
