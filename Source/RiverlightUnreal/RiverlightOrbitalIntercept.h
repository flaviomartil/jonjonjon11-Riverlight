#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "GameFramework/Actor.h"
#include "RiverlightOrbitalIntercept.generated.h"

class ARiverlightOrbitalCraft;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

UENUM()
enum class ERiverlightOrbitalSortiePhase : uint8 { Idle, Tracking, Diverted, Clear, Failed };

USTRUCT()
struct FRiverlightOrbitalMissionSnapshot
{
    GENERATED_BODY()

    UPROPERTY() FGuid Sortie;
    UPROPERTY() ERiverlightOrbitalSortiePhase Phase = ERiverlightOrbitalSortiePhase::Idle;
    UPROPERTY() FVector_NetQuantize10 TargetPosition = FVector::ZeroVector;
    UPROPERTY() FVector_NetQuantize10 TargetVelocity = FVector::ZeroVector;
    UPROPERTY() FVector_NetQuantize10 SafetyPlane = FVector::ZeroVector;
    UPROPERTY() FVector_NetQuantize10 PulsePosition = FVector::ZeroVector;
    UPROPERTY() FVector_NetQuantizeNormal PulseDirection = FVector::ForwardVector;
    UPROPERTY() FVector_NetQuantize10 FlashPosition = FVector::ZeroVector;
    UPROPERTY() double SimSeconds = 0.0;
    UPROPERTY() float ChargeRemaining = 0.f;
    UPROPERTY() float PulseAge = 0.f;
    UPROPERTY() float FlashEndsAt = -1.f;
    UPROPERTY() float CrossingClearanceMeters = -1.f;
    UPROPERTY() int32 DeflectionContactCount = 0;
    UPROPERTY() bool bPulseActive = false;
    UPROPERTY() bool bDeflected = false;
    UPROPERTY() bool bPaused = false;
};

UCLASS()
class ARiverlightOrbitalIntercept : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightOrbitalIntercept();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    void BindEmitter(ARiverlightOrbitalCraft& Craft);
    void ConfigureConvoyContact(int32 InContactIndex);
    void ConfigureLargeBody();
    void SetCrewPaused(bool bPaused);
    void BeginSortie(FVector LaunchOrigin);
    void EndSortie();
    FString TryFire(const FVector& Origin, const FVector& AimForward);
    FString GetStatus() const;
    FString GetSoloPilotCue() const;
    bool IsActiveSortie() const;
    bool WasDeflected() const;
    bool HasClearedCorridor() const;
    bool HasFailedCorridor() const;
    bool IsLargeBody() const { return bLargeBody; }
    double GetTargetRadiusM() const;
    double GetProtectedRadiusM() const;
    double GetProjectedRimClearanceM() const;
    int32 GetDeflectionContactCount() const { return DeflectionContactCount; }
    bool HasLiveTarget() const { return IsActiveSortie(); }
    bool IsPulseBusy() const { return ChargeRemaining > 0.0 || bPulseActive; }
    double GetCrossingClearanceM() const { return CrossingClearanceMeters; }
    double GetCrossingETA() const;
    double GetSortieTimeSeconds() const { return SimSeconds; }
    double GetTrackingRangeM() const;
    FVector GetTargetPosition() const;
    bool GetPulsePosition(FVector& OutPosition) const;

private:
    using EPhase = ERiverlightOrbitalSortiePhase;

    void Advance(double DeltaSeconds);
    void IntegrateTarget(double Seconds);
    void LaunchPulse();
    void AdvancePulse(double Seconds);
    void RegisterContact();
    void ResolveCrossing();
    UStaticMeshComponent* CreateVisualShape(USceneComponent& Parent, UStaticMesh& Asset, UMaterialInterface& Material,
        FName Name, const FVector& Offset, const FVector& Scale, const FRotator& Rotation, const FLinearColor& Color);
    void RefreshContactAppearance();
    void BuildLargeBodyDetails();
    void UpdatePresentation();
    void PublishCrewFrame(bool bForce = false);
    UFUNCTION() void OnRep_CrewFrame();
    UFUNCTION() void OnRep_ContactIndex();
    UFUNCTION() void OnRep_LargeBody();
    void LogReplicaPose() const;
    FString LargeBodyMeasurements() const;
    double ReplicaLeadSeconds() const;
    void FinishPulse(const TCHAR* Event, const FString& Detail = FString());
    void LogOrbit(const TCHAR* Event, const FString& Detail = FString()) const;
    void LogPulse(const TCHAR* Event, const FString& Detail = FString()) const;
    const TCHAR* GetPhaseName() const;
    const TCHAR* GetFireDenial(const FVector& Origin, const FVector& AimForward, double& RangeMeters, double& ConeDot) const;
    double CrossingEta() const;
    double ProjectedClearanceMeters() const;
    double TargetRadius() const;
    double FireRange() const;
    double PulseLifetime() const;
    bool HasEnoughCorridorClearance(double CenterClearanceM) const;

    UPROPERTY() TObjectPtr<USceneComponent> TargetVisual;
    UPROPERTY() TObjectPtr<USceneComponent> FormationVisual;
    UPROPERTY() TObjectPtr<USceneComponent> LargeBodyDetails;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> TargetBody;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> PulseBody;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> PulseTrail;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> ContactFlash;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> TargetTint;
    UPROPERTY(Replicated) TObjectPtr<ARiverlightOrbitalCraft> Emitter;
    UPROPERTY(ReplicatedUsing=OnRep_CrewFrame) FRiverlightOrbitalMissionSnapshot CrewFrame;
    UPROPERTY(ReplicatedUsing=OnRep_ContactIndex) int32 ContactIndex = INDEX_NONE;
    UPROPERTY(ReplicatedUsing=OnRep_LargeBody) bool bLargeBody = false;

    FGuid Sortie;
    EPhase Phase = EPhase::Idle;
    FVector TargetPosition = FVector::ZeroVector;
    FVector TargetVelocity = FVector::ZeroVector;
    FVector SafetyPlane = FVector::ZeroVector;
    FVector RequestedOrigin = FVector::ZeroVector;
    FVector RequestedDirection = FVector::ForwardVector;
    FVector PulsePosition = FVector::ZeroVector;
    FVector PulseDirection = FVector::ForwardVector;
    FVector FlashPosition = FVector::ZeroVector;
    double SimSeconds = 0.0;
    double ChargeRemaining = 0.0;
    double PulseAge = 0.0;
    double NextTargetSample = 0.0;
    double NextPulseSample = 0.0;
    double FlashEndsAt = -1.0;
    double CrossingClearanceMeters = -1.0;
    double ReplicaSampleAge = 0.0;
    double NextReplicaLog = 0.0;
    int32 PulseId = 0;
    int32 DeflectionContactCount = 0;
    bool bPulseActive = false;
    bool bDeflected = false;
    bool bCrewPaused = false;
};
