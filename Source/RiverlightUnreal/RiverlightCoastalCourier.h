#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "RiverlightCoastalCourier.generated.h"

class UBoxComponent;
class UCameraComponent;
class USceneComponent;
class USpringArmComponent;

UCLASS()
class ARiverlightCoastalCourier : public APawn
{
    GENERATED_BODY()

public:
    ARiverlightCoastalCourier();
    virtual void Tick(float DeltaSeconds) override;

    static FVector SpawnLocation();
    void FlightAxisForward(float Value);
    void FlightAxisRight(float Value);
    void SetClimbHeld(bool bHeld);
    void SetDescentHeld(bool bHeld);
    void SetBrakeHeld(bool bHeld);
    void ClearFlightInput();
    FString ToggleFlight();
    FString ToggleApproach();
    void FaceDestination();
    bool IsAirborne() const { return bAirborne; }
    bool IsApproaching() const { return bApproaching; }
    int32 GetLandedSite() const;
    int32 GetDestinationSite() const { return DestinationSite; }
    double GetSpeedMps() const;
    double GetHeightM() const;
    double GetDestinationRangeM() const;
    FVector GetDestinationFloor() const;
    FString GetStatus() const;

protected:
    virtual void BeginPlay() override;

private:
    bool ProbeDeck(FHitResult& Hit) const;
    void StepFlight(double StepSeconds);
    void MoveSwept(const FVector& Displacement, bool bDescendingToDeck);
    void TouchDown(const FHitResult& Hit, int32 Site);
    void CancelApproach(const TCHAR* Reason);
    void UpdatePresentation(float DeltaSeconds);
    double GetReferenceFloorZ() const;
    void LogFlight(const TCHAR* Event, int32 Site, const FString& Details = FString()) const;

    UPROPERTY() TObjectPtr<UBoxComponent> Body;
    UPROPERTY() TObjectPtr<USceneComponent> VisualRoot;
    UPROPERTY() TObjectPtr<USpringArmComponent> Boom;
    UPROPERTY() TObjectPtr<UCameraComponent> Camera;

    FVector Velocity = FVector::ZeroVector;
    double HoverTargetZ = 0.0;
    double FlightSeconds = 0.0;
    double NextSample = 0.0;
    double PathMeters = 0.0;
    double MaxStepMeters = 0.0;
    double NextCollisionLog = 0.0;
    float ForwardInput = 0.f;
    float SteerInput = 0.f;
    float VisibleBank = 0.f;
    float VisiblePitch = 0.f;
    int32 DestinationSite = 1;
    int32 LandedSite = INDEX_NONE;
    int32 ReportedBankSign = 0;

    bool bAirborne = false;
    bool bLifting = false;
    bool bApproaching = false;
    bool bAligned = false;
    bool bClimbHeld = false;
    bool bDescentHeld = false;
    bool bBrakeHeld = false;
};
