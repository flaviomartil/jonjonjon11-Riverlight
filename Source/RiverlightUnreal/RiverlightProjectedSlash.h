#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightProjectedSlash.generated.h"

class ARiverlightDojoFighter;
class ARiverlightSlashCourse;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;

/** An autonomous slash whose rendered front and first blocking sweep share a fixed world frame. */
UCLASS()
class ARiverlightProjectedSlash : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightProjectedSlash();
    void Release(ARiverlightDojoFighter& Fighter, ARiverlightSlashCourse& Course, uint32 AttackId,
        const FVector& Hand, const FVector& Aim, bool bAirborne, TFunction<void(const TCHAR*)> OnOutcome);
    virtual void Tick(float DeltaSeconds) override;

private:
    void BuildRibbon();
    void Finish(const TCHAR* Outcome, const FHitResult* Contact = nullptr);
    void LogFlight(const TCHAR* Event, const TCHAR* Outcome, const FHitResult* Contact = nullptr) const;

    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Ribbon;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Edge;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Core;
    TWeakObjectPtr<ARiverlightDojoFighter> Source;
    TWeakObjectPtr<ARiverlightSlashCourse> Receiver;
    TFunction<void(const TCHAR*)> Report;
    FVector Start = FVector::ZeroVector;
    FVector Forward = FVector::ForwardVector;
    FVector Span = FVector::RightVector;
    FVector ContactCenter = FVector::ZeroVector;
    double TraveledCm = 0.0;
    double NextLogCm = 120.0;
    float FadeSeconds = -1.0f;
    uint32 ActionId = 0;
    uint32 SourceId = 0;
    bool bPowered = false;
};
