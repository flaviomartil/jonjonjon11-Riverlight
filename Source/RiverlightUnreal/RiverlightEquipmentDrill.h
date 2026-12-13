#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameFramework/SaveGame.h"
#include "RiverlightEquipmentDrill.generated.h"

class ARiverlightDojoFighter;
class UBoxComponent;
class USphereComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInterface;

enum class ERiverlightKit : uint8 { None, Blade, Pulse };

USTRUCT()
struct FRiverlightSharedLunarProof
{
    GENERATED_BODY()

    UPROPERTY() FGuid Session;
    UPROPERTY() double PilotGravityMps2 = 0.0;
    UPROPERTY() double SystemsGravityMps2 = 0.0;

    bool operator==(const FRiverlightSharedLunarProof& Other) const
    {
        return Session == Other.Session && PilotGravityMps2 == Other.PilotGravityMps2
            && SystemsGravityMps2 == Other.SystemsGravityMps2;
    }
};

UCLASS()
class URiverlightAcademyRecord : public USaveGame
{
    GENERATED_BODY()

public:
    UPROPERTY() bool bBladeCompleted = false;
    UPROPERTY() bool bPulseCompleted = false;
    UPROPERTY() bool bAircraftCompleted = false;
    UPROPERTY() bool bFormsCompleted = false;
    UPROPERTY() bool bGuidedSparCompleted = false;
    UPROPERTY() bool bSkyCourtCompleted = false;
    UPROPERTY() bool bOrbitalInterceptCompleted = false;
    UPROPERTY() double WaterfrontShallowSeconds = 0.0;
    UPROPERTY() double WaterfrontDeepSeconds = 0.0;
    UPROPERTY() bool bCounterCompleted = false;
    UPROPERTY() bool bTidegateCompleted = false;
    UPROPERTY() bool bTideLampRestored = false;
    UPROPERTY() bool bTideLampCalibrated = false;
    UPROPERTY() TArray<FGuid> SharedHarborProofs;
    UPROPERTY() TArray<FGuid> SharedPlaygroundProofs;
    // Outing GUID -> shared session GUID. Both host seat journals must agree.
    UPROPERTY() TMap<FGuid, FGuid> SharedWatchProofs;
    UPROPERTY() TMap<FGuid, FRiverlightSharedLunarProof> SharedLunarProofs;
    UPROPERTY() uint8 SharedWardrobeStyle = 0;
    UPROPERTY() bool bConvoyDefenseCompleted = false;
    UPROPERTY() bool bRisingLessonCompleted = false;
    UPROPERTY() bool bBeamGalleryCompleted = false;
    UPROPERTY() bool bCoastalTraverseCompleted = false;
    UPROPERTY() bool bCoastalCourierCompleted = false;
    UPROPERTY() bool bClinchLessonCompleted = false;
    UPROPERTY() bool bLargeBodyDefenseCompleted = false;
    UPROPERTY() double LargeBodyDefenseRimM = 0.0;
    UPROPERTY() int32 LargeBodyDefenseContacts = 0;
    UPROPERTY() double HorizonBeaconHeightMeters = 0.0;
    UPROPERTY() double OrbitalCrossingClearanceMeters = 0.0;
    UPROPERTY() double OrbitalProtectedRadiusMeters = 0.0;
    UPROPERTY() bool bLunarSurveyCompleted = false;
    UPROPERTY() bool bLunarCombatCompleted = false;
    UPROPERTY() bool bLunarPursuitCompleted = false;
    UPROPERTY() double LunarRoundTripKm = 0.0;
    UPROPERTY() double LunarModelSeconds = 0.0;

    static FString GetSlotName();
    static URiverlightAcademyRecord* LoadCurrent();
    static bool RecordSkyCourtLesson();
    static bool RecordOrbitalIntercept();
    static bool RecordOrbitalDebrief(double CrossingClearanceMeters, double ProtectedRadiusMeters);
    static bool RecordCoastalTraverse();
    static bool RecordCoastalCourier();
    static bool RecordHorizonSurvey(double BeaconHeightMeters);
    static bool RecordLunarSurvey(double RoundTripKm, double ModelSeconds, bool bCombatCompleted = false, bool bPursuitCompleted = false);

private:
    static bool RecordLesson(bool URiverlightAcademyRecord::* Flag);
};

UCLASS()
class ARiverlightEquipmentDrill : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightEquipmentDrill();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    void BindStudent(ARiverlightDojoFighter& InStudent);
    void Equip(ERiverlightKit Requested);
    void Practice();
    void ResetPractice();
    bool IsEquipmentEquipped() const { return Kit != ERiverlightKit::None; }
    FString ControlsHint() const;
    const FString& GetFeedback() const { return Feedback; }
    int32 GetCompletionCount() const;
    bool HasAircraftLesson() const { return Journal && Journal->bAircraftCompleted; }
    bool HasFormsLesson() const { return Journal && Journal->bFormsCompleted; }
    bool HasSkyCourtLesson() const { return Journal && Journal->bSkyCourtCompleted; }
    bool HasOrbitalIntercept() const { return Journal && Journal->bOrbitalInterceptCompleted; }
    bool HasCounterLesson() const { return Journal && Journal->bCounterCompleted; }
    bool HasTidegateLesson() const { return Journal && Journal->bTidegateCompleted; }
    bool HasConvoyDefenseLesson() const { return Journal && Journal->bConvoyDefenseCompleted; }
    bool HasRisingLesson() const { return Journal && Journal->bRisingLessonCompleted; }
    bool HasBeamGalleryLesson() const { return Journal && Journal->bBeamGalleryCompleted; }
    bool HasCoastalTraverseLesson() const { return Journal && Journal->bCoastalTraverseCompleted; }
    bool HasCoastalCourierLesson() const { return Journal && Journal->bCoastalCourierCompleted; }
    bool HasClinchLesson() const { return Journal && Journal->bClinchLessonCompleted; }
    double GetHorizonBeaconHeightMeters() const;
    bool GetOrbitalDebrief(double& CrossingClearanceMeters, double& ProtectedRadiusMeters) const;
    bool GetLunarJournal(double& RoundTripKm, double& ModelSeconds, bool& bPursuit) const;
    bool GetWaterfrontReadings(double& ShallowSeconds, double& DeepSeconds) const;
    bool RecordWaterfrontLesson(double ShallowSeconds, double DeepSeconds);
    bool RecordFormsLesson();
    bool RecordGuidedSparLesson();
    bool HasGuidedSparLesson() const { return Journal && Journal->bGuidedSparCompleted; }
    bool RecordCounterLesson();
    bool RecordTidegateLesson();
    bool RecordTideLampService() { return RecordLessonFlag(&URiverlightAcademyRecord::bTideLampRestored); }
    bool HasTideLampService() const { return Journal && Journal->bTideLampRestored; }
    bool RecordTideLampCalibration()
    {
        return HasTideLampService() && RecordLessonFlag(&URiverlightAcademyRecord::bTideLampCalibrated);
    }
    bool HasTideLampCalibration() const { return HasTideLampService() && Journal->bTideLampCalibrated; }
    bool RecordRisingLesson();
    bool RecordBeamGalleryLesson();
    bool RecordClinchLesson();
    bool GetAimPoint(FVector& Point) const;

private:
    UStaticMeshComponent* AddShape(const FName Name, UStaticMesh* Mesh, const TCHAR* Color,
        USceneComponent& Parent, const FVector& Location, const FVector& Size,
        const FRotator& Rotation = FRotator::ZeroRotator);
    USphereComponent* AddTarget(const FName Name, const FVector& Center, double Radius);
    bool AtStation() const;
    FVector Hand() const;
    FRotator BladeRotation(double Seconds) const;
    void MoveBlade(double Seconds);
    void TickBlade(double DeltaSeconds);
    void BeginPulse();
    void TickPulse(double DeltaSeconds);
    void EndPulse();
    void StrikeTarget(double DistanceMeters, double DurationSeconds);
    void Miss(const TCHAR* Reason);
    void Record(const TCHAR* Event, const FString& Detail = FString()) const;
    bool RecordLessonFlag(bool URiverlightAcademyRecord::* Flag);
    void LogClinchJournal(const TCHAR* Event) const;

    UPROPERTY() TObjectPtr<ARiverlightDojoFighter> Student;
    UPROPERTY() TObjectPtr<URiverlightAcademyRecord> Journal;
    UPROPERTY() TObjectPtr<UStaticMesh> Cube;
    UPROPERTY() TObjectPtr<UStaticMesh> Round;
    UPROPERTY() TObjectPtr<UStaticMesh> Cylinder;
    UPROPERTY() TObjectPtr<UMaterialInterface> BaseMaterial;
    UPROPERTY() TObjectPtr<USceneComponent> Blade;
    UPROPERTY() TObjectPtr<USceneComponent> Caster;
    UPROPERTY() TObjectPtr<USceneComponent> PulseOrb;
    UPROPERTY() TObjectPtr<USphereComponent> BladeTarget;
    UPROPERTY() TObjectPtr<UBoxComponent> PulseTarget;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> BladeIndicator;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> PulseIndicator;

    FString SaveSlot;
    FString Feedback;
    FVector ShotOrigin = FVector::ZeroVector;
    FVector ShotDirection = FVector::ZeroVector;
    FVector PreviousGrip = FVector::ZeroVector;
    FVector PreviousTip = FVector::ZeroVector;
    double BladeTime = 0.0;
    double PulseTime = 0.0;
    ERiverlightKit Kit = ERiverlightKit::None;
    bool bCanSave = true;
    bool bSwinging = false;
    bool bBladeResolved = false;
    bool bPulseInFlight = false;
};
