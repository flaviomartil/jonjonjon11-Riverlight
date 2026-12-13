#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "RiverlightGeodesy.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "RiverlightEarthSurveyGame.generated.h"

class ARiverlightWatchController;
class ARiverlightOrbitalCraft;
class ARiverlightOrbitalIntercept;
class ARiverlightLunarJourney;
class ARiverlightLunarCombat;
class ARiverlightDojoFighter;
class ARiverlightEquipmentDrill;
class ACharacter;
class AStaticMeshActor;
class ULocalPlayer;
class UTexture2D;

enum class ERiverlightJourneySite : uint8 { Coast, EarthDeck, UpperAir, CoastalTraverse };

UCLASS()
class URiverlightEarthJourney : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    static const FVector CoastArrival;
    static const FVector DeckArrival;

    void DepartCoast(ARiverlightWatchController& Player, ERiverlightJourneySite Destination);
    void DepartDeck(ARiverlightWatchController& Player);
    void DepartUpperAir(ARiverlightWatchController& Player);
    void DepartCoastalTraverse(ARiverlightWatchController& Player);
    bool IsReturningToCoast() const;
    void TrackArrival(APlayerController& Player, ERiverlightJourneySite Site);
    static bool IsAcademyHorizonEnabled(const UWorld& World);
    static bool IsAcademyExpeditionEnabled(const UWorld& World);
    bool DepartAcademy(ARiverlightDojoFighter& Fighter);
    bool ReturnToAcademy(ARiverlightWatchController& Player);
    void RestoreAcademyTraveller(ARiverlightDojoFighter& Fighter);
    void ReportAcademyJournal(const ARiverlightDojoFighter& Fighter, const ARiverlightEquipmentDrill& Journal) const;
    bool HasAcademyTraveller() const { return AcademyStage == EAcademyStage::Away; }
    bool HasCompletedAcademySurvey() const { return bAcademySurveyCompleted; }
    bool HasAcademyOrbitalTraveller() const;
    bool HasCompletedAcademyOrbit() const { return bAcademyOrbitCompleted; }
    bool HasAcademyExpeditionCompleted() const { return bAcademySurveyCompleted && bAcademyLunarPursuitCompleted; }
    int32 GetAcademyHealth() const { return AcademyHealth; }
    bool IsKeelguardWorn() const { return bKeelguardWorn; }
    void SetKeelguardWorn(bool bWorn) { bKeelguardWorn = bWorn; }
    void ReportOrbitalSeat(const ACharacter& Pilot, const ARiverlightOrbitalCraft& Craft, bool bBoarding);
    void ReportOrbitalDebrief(const ACharacter& Pilot, const ARiverlightOrbitalCraft& Craft, double ClearanceM, double RadiusM);
    void ReportLunarDebrief(const ACharacter& Pilot, const ARiverlightOrbitalCraft& Craft, bool bPursuitCompleted);

private:
    enum class EStage : uint8 { None, ToDeck, OnDeck, ToUpperAir, InUpperAir, ToTraverse, InTraverse, ToCoast };

    enum class EAcademyStage : uint8 { None, ToCoast, Away, ToAcademy };
    struct FAcademyDepartureAnchor
    {
        FGuid Trip;
        TWeakObjectPtr<ULocalPlayer> Player;
        FVector Position;
    };

    const TCHAR* TryRestoreAcademyDepartureAnchor(APlayerController& Player) const;
    void TrackAcademyFloor(APlayerController& Player, EAcademyStage Expected);
    void LogAcademyExpedition(const TCHAR* Event, const ACharacter& Character, const FString& Details = FString()) const;

    EStage Stage = EStage::None;
    EAcademyStage AcademyStage = EAcademyStage::None;
    FGuid Trip;
    FGuid AcademyTrip;
    TOptional<FAcademyDepartureAnchor> AcademyDepartureAnchor;
    FTimerHandle ArrivalTimer;
    ERiverlightJourneySite Route = ERiverlightJourneySite::Coast;
    int32 AcademyHealth = 100;
    bool bAcademySurveyCompleted = false;
    bool bAcademyOrbitCompleted = false;
    bool bAcademyLunarPursuitCompleted = false;
    bool bKeelguardWorn = false;
};

UCLASS()
class ARiverlightEarthSurveyGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ARiverlightEarthSurveyGameMode();
    virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
    virtual void PostLogin(APlayerController* NewPlayer) override;
    virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;

    static bool PlayerAtInstrument(const APlayerController& Player);
    bool PlayerAtOrbitalBerth(const APlayerController& Player) const;
    void BoardOrLeaveOrbitalCraft(ARiverlightWatchController& Player);
    void ServiceKeelguard(ARiverlightWatchController& Player);
    void ToggleOrbitalFlight(ARiverlightWatchController& Player);
    void FireOrbitalPulse(ARiverlightWatchController& Player);
    bool UseLunarTransfer(ARiverlightWatchController& Player);
    const ARiverlightLunarJourney* GetLunarJourney() const { return LunarJourney; }
    ARiverlightLunarCombat* GetLunarCombat() const;
    const ARiverlightOrbitalIntercept* GetOrbitalMission() const { return OrbitalMission; }
    bool HasOrbitalRecord() const { return bOrbitalRecorded; }
    bool HasPendingOrbitalDebrief() const { return PendingOrbitalClearanceM >= 0.0; }
    void SelectSample(ARiverlightWatchController& Player, int32 Direction);
    double GetHeightKm() const;
    double GetCentralGravity() const { return CentralGravity; }
    double GetRadiusKm() const { return EcefMeters.Length() / 1000.0; }
    const FVector3d& GetEcefMeters() const { return EcefMeters; }
    const FVector3d& GetEnuMeters() const { return EnuMeters; }
    const TCHAR* GetSampleLabel() const;
    bool HasValidSample() const { return bHasValidSample; }
    bool HasMoonBase() const { return bMoonBase; }
    bool IsAtMoonObservatory(const APlayerController& Player) const;
    UTexture2D* GetObservatoryImage() const;
    const TCHAR* GetObservatoryBody() const;
    const TCHAR* GetObservatoryCaption() const;

private:
    void ApplySample(int32 Index);
    void BuildAltitudeRuler();
    void BuildOrbitalBerth();
    void LoadOrbitalBriefing();
    void PrepareMoonPractice(APlayerController& Player);
    void LeaveOrbitalCraft(ARiverlightWatchController& Player);
    bool SaveOrbitalDebrief(const ACharacter& Pilot);
    bool FileLunarReturn(const ACharacter& Pilot);
    FVector GetOrbitalWalkAnchor() const;

    UPROPERTY()
    TObjectPtr<AStaticMeshActor> RulerMarker;
    UPROPERTY() TObjectPtr<ARiverlightOrbitalCraft> OrbitalCraft;
    UPROPERTY() TObjectPtr<ARiverlightOrbitalIntercept> OrbitalMission;
    UPROPERTY() TObjectPtr<ACharacter> OrbitalPilot;
    UPROPERTY() TObjectPtr<ARiverlightLunarJourney> LunarJourney;
    UPROPERTY() TObjectPtr<ARiverlightLunarCombat> LunarCombat;
    UPROPERTY() TObjectPtr<AActor> MoonStart;
    UPROPERTY() TArray<TObjectPtr<UTexture2D>> ObservatoryImages;
    FTimerHandle MoonStartTimer;
    int32 ObservatoryIndex = 0;
    bool bMoonBase = false;

    int32 SampleIndex = 2;
    FVector3d EcefMeters = FVector3d::ZeroVector;
    FVector3d EnuMeters = FVector3d::ZeroVector;
    double CentralGravity = 0.0;
    bool bHasValidSample = false;
    bool bOrbitalRecorded = false;
    double PendingOrbitalClearanceM = -1.0;
    double PendingOrbitalRadiusM = 0.0;
    float DeckGravityScale = 1.0f;
};

UCLASS()
class ARiverlightEarthSurveyHUD : public AHUD
{
    GENERATED_BODY()

public:
    virtual void DrawHUD() override;
};
