#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "RiverlightContactEffect.h"
#include "RiverlightGameMode.generated.h"

class ARiverlightFieldExhibit;
class ARiverlightBeamGallery;
class ARiverlightRuinGate;
class ARiverlightCounterCourt;
class ARiverlightCircleSpar;
class ARiverlightAcademyShelterRoute;
class ARiverlightCounterLesson;
class ARiverlightClinchLesson;
class ARiverlightLiveCourtyard;
class ARiverlightRisingLesson;
class ARiverlightDojoFighter;
class ARiverlightPracticeFord;
class ARiverlightPressureCourt;
class ARiverlightWaterCourt;
class ARiverlightSlashCourse;
class URiverlightAcademyView;
class ARiverlightPracticeGate;
class ARiverlightPracticeVerge;
class ARiverlightEquipmentDrill;
class ARiverlightTrainingAircraft;
class ARiverlightAircraftRange;
class ARiverlightFormsInstructor;
class ARiverlightSkyCombat;
class ARiverlightRealmTransit;
class ARiverlightTidegate;
class ARiverlightWaterfrontResident;
class ARiverlightWaveBench;
class UCameraComponent;
class UMaterialInstanceDynamic;
class USceneComponent;
class UStaticMeshComponent;
class UTexture2D;
class URiverlightDojoFlight;
class USpringArmComponent;
enum class ERiverlightDojoStrike : uint8;
enum class ERiverlightProjectedMove : uint8;

UCLASS()
class ARiverlightSurveyor : public ACharacter
{
    GENERATED_BODY()

public:
    ARiverlightSurveyor();
    virtual void BeginPlay() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    void SetSharedOutfit(int32 Seat, uint8 Style);
    uint8 GetSharedStyle() const;
    bool HasSharedOutfitMaterials() const;

private:
    UFUNCTION() void OnRep_SharedOutfit();
    // Zero leaves existing solo and standalone Watch rendering alone.
    UPROPERTY(ReplicatedUsing=OnRep_SharedOutfit) uint8 SharedOutfit = 0;

protected:
    UPROPERTY() TObjectPtr<USpringArmComponent> Boom;
    UPROPERTY() TObjectPtr<UCameraComponent> Camera;
};

UCLASS()
class ARiverlightPlayerController : public APlayerController
{
    GENERATED_BODY()

public:
    virtual void SetupInputComponent() override;
    virtual bool InputKey(const FInputKeyEventArgs& Params) override;
    virtual void FlushPressedKeys() override;
    virtual void PlayerTick(float DeltaTime) override;
    virtual void BuildInputStack(TArray<UInputComponent*>& InputStack) override;

    bool IsFocusing() const { return bFocusing; }
    FVector2D GetStrokeStart() const { return StrokeStart; }
    FVector2D GetPointer() const { return Pointer; }
    float GetSeamFlash() const { return FMath::Clamp((SeamUntil - GetWorld()->GetTimeSeconds()) / 0.22f, 0.0f, 1.0f); }
    const FString& GetStatus() const { return Status; }
    void SetTimedFeedback(FString Message);
    bool IsStandingAcademyXR() const;
    bool HasTimedFeedback() const { return GetWorld()->GetTimeSeconds() < FeedbackUntil && !Status.IsEmpty(); }
    FVector GetProjectedAimPoint() const;
    bool IsJumpLabAvailable() const;
    void AppendJumpLabLines(TArray<FString>& Lines) const;

private:
    void ToggleJumpLab();
    void UpdateJumpLab();
    struct FJumpLab
    {
        bool bEnabled = false;
        FVector Origin = FVector::ZeroVector;
        double StartedAt = -1.0;
        double PeakM = 0.0;
        FString InAir;
        FString Latest;
        FString Previous;
    };
    FJumpLab JumpLab;
    void MoveForward(float Value);
    void MoveRight(float Value);
    void MouseX(float Value);
    void MouseY(float Value);
    void StickX(float Value);
    void StickY(float Value);
    void StartJump();
    void StopJump();
    void BeginFocus(FKey Key);
    void ReleaseFocus();
    void CancelFocus();
    void FinishGuard();
    void ResetEncounter();
    void DojoJab();
    void ReleaseDojoJab();
    void ToggleGalleryShutter(FKey Key);
    void BeginProjectedSlash();
    void BeginProjectedPressure(FKey Key);
    void BeginProjectedWater();
    void BeginProjectedAttack(ERiverlightProjectedMove Move);
    void ShowProjectedOutcome(ERiverlightProjectedMove Move, const TCHAR* Outcome);
    bool RouteStandardLandingPalmStrike(ERiverlightDojoStrike Strike);
    void DojoKick();
    void SwitchDojoTarget();
    void StartRisingLesson(FKey Key);
    bool IsDesktopSoloRelay() const;
    void DojoRisingStrike(FKey Key);
    void DojoCourtyardStrike(FKey Key);
    void StartClinchLesson();
    void DojoClinchAction();
    void BeginDojoCrouch(FKey Key);
    void ReleaseDojoCrouch(FKey Key);
    void EndDojoCrouch();
    void SetDojoCrouch(bool bHeld);
    void CounterSlipLeft();
    void CounterSlipRight();
    void CounterSlip(int32 Side);
    void TalkToFormsInstructor();
    void EquipBlade();
    void EquipPulse(FKey Key);
    bool BeginNeonChiInput(FKey Key);
    void ReleaseNeonChiInput(FKey Key);
    void ClearEquipment();
    void TravelBetweenMaps();
    void HostLocalHarbor();
    void JoinLocalHarbor();
    void EnterLocalHarbor(bool bHost);
    void VisitFieldGallery();
    void VisitCollegeMorning();
    void TravelFlightCourt();
    bool TryCycleAcademyView();
    void CycleAcademyView(FKey Key);
    bool TryRelayGroupSweep();
    void StepIntoTrackedHandRange(FKey Key);
    void ReleaseTrackedPrimary(FKey Key);
    void SetSimulatedHand(bool bRight, bool bHeld);
    URiverlightAcademyView* GetAcademyView() const;
    void TravelCoastalWatch();
    void TravelSkyCourt();
    void ToggleSkyPressure();
    void ToggleFlight();
    void BoardOrExitAircraft();
    void BeginFlightDescent();
    void EndFlightDescent();
    void BeginFlightBoost();
    void EndFlightBoost();
    void BeginFlightBrake();
    void EndFlightBrake();
    void ChargeIn();
    void ChargeOut(FKey Key);
    void OffsetCharge(float Centimeters);
    void ToggleFrameCapture();
    bool TryCut();
    void ObserveWaterfrontWalk();
    void UpdateCircleSparView(float DeltaTime);
    ARiverlightSkyCombat* GetSkyCombat() const;
    URiverlightDojoFlight* GetAcademyFlight() const;
    bool CanLeaveAcademy();

    FVector2D StrokeStart = FVector2D::ZeroVector;
    FVector2D Pointer = FVector2D::ZeroVector;
    FMatrix FocusInverse = FMatrix::Identity;
    FIntRect FocusRect;
    FIntPoint FocusViewportSize = FIntPoint::ZeroValue;
    FVector FocusOrigin = FVector::ZeroVector;
    bool bRelayStickStepAccepted = false;
    FString Status;
    FKey NeonChiInputKey;
    TWeakObjectPtr<AActor> ActiveProjectedAttack;
    double FeedbackUntil = -1;
    FGuid WaterfrontWalk;
    int32 LastWaterfrontZone = INDEX_NONE;
    double NextWaterfrontSample = 0.0;
    double CircleCameraHoldUntil = 0.0;
    double NextCircleViewSample = 0.0;
    float SeamUntil = -1;
    bool bFocusing = false;
};

UCLASS()
class ARiverlightHUD : public AHUD
{
    GENERATED_BODY()

public:
    virtual void DrawHUD() override;

private:
    UPROPERTY(Transient)
    TObjectPtr<UTexture2D> AcademyQuickHandsIcon;

    UPROPERTY(Transient)
    TObjectPtr<UTexture2D> AcademyLongKicksIcon;

    bool bLoadedAcademyStanceIcons = false;
};

UCLASS()
class ARiverlightGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ARiverlightGameMode();
    virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
    virtual void RestartPlayer(AController* NewPlayer) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    ARiverlightRuinGate* GetGate() const { return Gate; }
    ARiverlightFieldExhibit* GetExhibit() const { return Exhibit; }
    ARiverlightLiveCourtyard* GetLiveCourtyard() const { return LiveCourtyard; }
    ARiverlightDojoFighter* GetDojoRival() const { return DojoRival; }
    bool IsLaunchPursuitEnabled() const { return bLaunchPursuit; }
    bool IsKineticTrainingEnabled() const { return bKineticTraining; }
    bool IsKineticPartnerGuarding() const { return bKineticPartnerGuard; }
    void ToggleKineticPartnerGuard(const ARiverlightDojoFighter& Player);
    void OfferTerraceCounter();
    bool TryToggleTerraceCounter(ARiverlightDojoFighter& Player);
    bool IsTerraceCounterActive() const { return TerraceCounter == ETerraceCounter::Active; }
    const TCHAR* GetTerraceCounterPrompt(const ARiverlightDojoFighter& Player) const;
    ARiverlightPracticeGate* GetPracticeGate() const { return PracticeGate; }
    ARiverlightSlashCourse* GetSlashCourse() const { return SlashCourse; }
    ARiverlightPressureCourt* GetPressureCourt() const { return PressureCourt; }
    ARiverlightWaterCourt* GetWaterCourt() const { return WaterCourt; }
    ARiverlightPracticeFord* GetPracticeFord() const { return PracticeFord; }
    ARiverlightCircleSpar* GetCircleSpar() const { return CircleSpar; }
    ARiverlightAcademyShelterRoute* GetShelterRoute() const { return ShelterRoute; }
    ARiverlightCounterLesson* GetCounterLesson() const { return CounterLesson; }
    ARiverlightRisingLesson* GetRisingLesson() const { return RisingLesson; }
    ARiverlightClinchLesson* GetClinchLesson() const { return ClinchLesson; }
    bool IsClinchLessonEngaged() const;
    bool IsDojoLessonEngaged() const;
    ARiverlightEquipmentDrill* GetEquipment() const { return Equipment; }
    ARiverlightTrainingAircraft* GetTrainingAircraft() const { return TrainingAircraft; }
    ARiverlightAircraftRange* GetAircraftRange() const { return AircraftRange; }
    ARiverlightFormsInstructor* GetFormsInstructor() const { return FormsInstructor; }
    ARiverlightSkyCombat* GetSkyCombat() const { return SkyCombat; }
    ARiverlightRealmTransit* GetRealmTransit() const { return RealmTransit; }
    bool StartSunbreakTravel(ARiverlightPlayerController& Player);
    ARiverlightSkyCombat* GetAcademyAscentCombat() const { return AcademyAscentCombat; }
    ARiverlightTidegate* GetTidegate() const { return Tidegate; }
    ARiverlightBeamGallery* GetBeamGallery() const { return BeamGallery; }
    bool HasWaterfront() const { return WaterfrontWaveBench != nullptr; }
    bool IsOnWaterfrontRoute(const ACharacter& Student) const;
    bool IsInTidegateArea(const ACharacter& Student) const;
    bool TryWaterfrontInteract(ACharacter& Student, FString& Message);
    bool TryWaterfrontDepth(ACharacter& Student, FString& Message);
    FString GetWaterfrontHint(const ACharacter& Student) const;
    FString GetWaterfrontReadout(const ACharacter& Student) const;
    const FGuid& GetSkyTrip() const { return SkyTrip; }
    void ResetDojo(ARiverlightDojoFighter& Player);
    void NotifyDojoContact(ARiverlightDojoFighter& Striker, ARiverlightDojoFighter& Receiver, ERiverlightDojoStrike Move, bool bBlocked,
        const FVector& Point, const FVector& Direction, bool bGroundedSweep);
    void ClearAcademyContactEffect() { ContactEffect.Clear(TEXT("reset")); }
    void NotifyDojoRecovered(ARiverlightDojoFighter& Fighter);

private:
    enum class ETerraceCounter : uint8 { Locked, Offered, Active };

    bool CanJoinTerraceCounter(const ARiverlightDojoFighter& Player) const;
    void TrackSkyArrival(APlayerController& Player, bool bAtCourt, bool bRestored);

    UPROPERTY() TObjectPtr<class USoundBase> KineticGuardCue;
    UPROPERTY() TObjectPtr<class USoundBase> KineticLightCue;
    UPROPERTY() TObjectPtr<class USoundBase> KineticMediumCue;
    UPROPERTY() TObjectPtr<class USoundBase> KineticDownwardCue;
    FRiverlightContactEffect ContactEffect;
    UPROPERTY() TObjectPtr<ARiverlightRuinGate> Gate;
    UPROPERTY() TObjectPtr<ARiverlightFieldExhibit> Exhibit;
    UPROPERTY() TObjectPtr<ARiverlightLiveCourtyard> LiveCourtyard;
    UPROPERTY() TObjectPtr<ARiverlightDojoFighter> DojoRival;
    UPROPERTY() TObjectPtr<ARiverlightPracticeGate> PracticeGate;
    UPROPERTY() TObjectPtr<ARiverlightSlashCourse> SlashCourse;
    UPROPERTY() TObjectPtr<ARiverlightPressureCourt> PressureCourt;
    UPROPERTY() TObjectPtr<ARiverlightWaterCourt> WaterCourt;
    UPROPERTY() TObjectPtr<ARiverlightPracticeFord> PracticeFord;
    UPROPERTY() TObjectPtr<ARiverlightPracticeVerge> PracticeVerge;
    UPROPERTY() TObjectPtr<ARiverlightCircleSpar> CircleSpar;
    UPROPERTY() TObjectPtr<ARiverlightAcademyShelterRoute> ShelterRoute;
    UPROPERTY() TObjectPtr<ARiverlightCounterCourt> CounterCourt;
    UPROPERTY() TObjectPtr<ARiverlightCounterLesson> CounterLesson;
    UPROPERTY() TObjectPtr<ARiverlightRisingLesson> RisingLesson;
    UPROPERTY() TObjectPtr<ARiverlightClinchLesson> ClinchLesson;
    UPROPERTY() TObjectPtr<ARiverlightEquipmentDrill> Equipment;
    UPROPERTY() TObjectPtr<ARiverlightTrainingAircraft> TrainingAircraft;
    UPROPERTY() TObjectPtr<ARiverlightAircraftRange> AircraftRange;
    UPROPERTY() TObjectPtr<ARiverlightFormsInstructor> FormsInstructor;
    UPROPERTY() TObjectPtr<ARiverlightSkyCombat> SkyCombat;
    UPROPERTY() TObjectPtr<ARiverlightRealmTransit> RealmTransit;
    UPROPERTY() TObjectPtr<ARiverlightSkyCombat> AcademyAscentCombat;
    bool bLaunchPursuit = false;
    bool bKineticTraining = false;
    bool bKineticPartnerGuard = false;
    bool bEnableTerraceCounter = false;
    ETerraceCounter TerraceCounter = ETerraceCounter::Locked;
    UPROPERTY() TObjectPtr<ARiverlightWaveBench> WaterfrontWaveBench;
    UPROPERTY() TObjectPtr<ARiverlightTidegate> Tidegate;
    UPROPERTY() TObjectPtr<ARiverlightBeamGallery> BeamGallery;
    UPROPERTY() TObjectPtr<ARiverlightWaterfrontResident> WaterfrontGuide;
    UPROPERTY() TObjectPtr<ARiverlightWaterfrontResident> WaterfrontRunner;
    bool bWaterfrontBriefed = false;
    FGuid SkyTrip;
    FTimerHandle SkyArrivalTimer;
};
