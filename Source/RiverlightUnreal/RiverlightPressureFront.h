#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightPressureFront.generated.h"

class ARiverlightDojoFighter;
class ARiverlightPressureCourt;
class UMaterialInstanceDynamic;
class UPrimitiveComponent;
class UProceduralMeshComponent;

UCLASS(NotBlueprintable)
class ARiverlightPressureFront : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightPressureFront();
    void Release(ARiverlightDojoFighter& Fighter, ARiverlightPressureCourt& Court, uint32 AttackId,
        const FVector& Hand, const FVector& Aim, bool bAirborne, TFunction<void(const TCHAR*)> OnOutcome);
    virtual void Tick(float DeltaSeconds) override;

private:
    void BuildFront();
    void SetBrightness(float Weight);
    void Finish(const TCHAR* Terminal, const FHitResult* Contact = nullptr);
    void LogEvent(const TCHAR* Event, const TCHAR* Outcome, double DistanceCm, const FHitResult* Contact = nullptr,
        double ImpulseNs = 0.0, const TCHAR* Terminal = TEXT("none")) const;

    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> FrontMesh;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> BandMaterials;
    TWeakObjectPtr<ARiverlightDojoFighter> Source;
    TWeakObjectPtr<ARiverlightPressureCourt> Receiver;
    TSet<TWeakObjectPtr<UPrimitiveComponent>> Contacted;
    TFunction<void(const TCHAR*)> Report;

    FVector Start = FVector::ZeroVector;
    FVector Direction = FVector::ForwardVector;
    double TraveledCm = 0.0;
    double NextLogCm = 120.0;
    float RadianceScale = 1.0f;
    float FadeSeconds = -1.0f;
    uint32 ActionId = 0;
    uint32 SourceId = 0;
    bool bPowered = false;
    bool bHitLoose = false;
    bool bHitBolted = false;
};
