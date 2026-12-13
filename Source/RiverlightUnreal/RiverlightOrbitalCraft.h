#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "RiverlightOrbitalCraft.generated.h"

class UCameraComponent;
class USceneComponent;
class USphereComponent;
class USpringArmComponent;

UENUM()
enum class ERiverlightOrbitalFlightPhase : uint8 { Docked, Flight, Returning };

UCLASS()
class ARiverlightOrbitalCraft : public APawn
{
    GENERATED_BODY()

public:
    ARiverlightOrbitalCraft();
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    void EnableCrewControl();
    void SetCrewAim(const FRotator& Aim);
    void SetCrewPaused(bool bPaused);
    void FlightAxisForward(float Value);
    void FlightAxisRight(float Value);
    void SetClimbHeld(bool bHeld);
    void SetDescentHeld(bool bHeld);
    void SetBrakeHeld(bool bHeld);
    void ClearFlightInput();
    bool ToggleLaunchOrDock();
    bool ReframeForSoloTransfer(const FVector& Start, const FTransform& TargetBerth, bool bInTransit);
    bool ReframeForCrewTransfer(const FVector& Start, const FTransform& TargetBerth, bool bInTransit);
    const FTransform& GetBerth() const { return Berth; }
    bool IsManualFlight() const { return Phase == EFlightPhase::Flight && !bTransferTransit; }

    bool IsAirborne() const;
    bool IsDocked() const;
    FVector GetFireOrigin() const;
    FVector GetFireDirection() const;
    double GetSpeedMps() const;
    FString GetFlightStatus() const;

protected:
    virtual void BeginPlay() override;

private:
    using EFlightPhase = ERiverlightOrbitalFlightPhase;

    void StepFlight(double Seconds);
    void StepReturn(double Seconds);
    bool MoveSwept(const FVector& Delta);
    bool ReframeTransfer(const FVector& Start, const FTransform& TargetBerth, bool bInTransit);
    void UpdateCameraAndBank(float Seconds);
    void BuildCraftVisual();
    void LogEvent(const TCHAR* Event, const FString& Details = FString()) const;
    void LogReplicaPose() const;
    const TCHAR* GetPhaseName() const;

    UPROPERTY() TObjectPtr<USphereComponent> Body;
    UPROPERTY() TObjectPtr<USceneComponent> VisualRoot;
    UPROPERTY() TObjectPtr<USpringArmComponent> Boom;
    UPROPERTY() TObjectPtr<UCameraComponent> Camera;

    UPROPERTY(Replicated) FTransform Berth = FTransform::Identity;
    UPROPERTY(Replicated) FVector Velocity = FVector::ZeroVector;
    UPROPERTY(Replicated) ERiverlightOrbitalFlightPhase Phase = ERiverlightOrbitalFlightPhase::Docked;
    UPROPERTY(Replicated) float BankDegrees = 0.0f;
    UPROPERTY(Replicated) bool bBrakeHeld = false;
    UPROPERTY(Replicated) bool bAtFlightBoundary = false;
    UPROPERTY(Replicated) bool bReturnWasBlocked = false;
    UPROPERTY(Replicated) bool bCrewPaused = false;
    FRotator CrewAim = FRotator::ZeroRotator;
    float ForwardInput = 0.0f;
    float RightInput = 0.0f;
    double Clock = 0.0;
    double NextSample = 0.0;
    double NextCollisionReport = 0.0;
    double ReturnStarted = 0.0;
    double BrakeStarted = 0.0;
    double BrakeDistanceCm = 0.0;
    double NextReplicaSample = 0.0;
    bool bClimbHeld = false;
    bool bDescentHeld = false;
    bool bMeasuringBrake = false;
    bool bCrewControlled = false;
    UPROPERTY(Replicated) bool bTransferTransit = false;
};

UCLASS()
class ARiverlightLunarCrewCraft : public ARiverlightOrbitalCraft
{
    GENERATED_BODY()

public:
    ARiverlightLunarCrewCraft();
};
