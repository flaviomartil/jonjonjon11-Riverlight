#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightPracticeGate.generated.h"

class ACharacter;
class UBoxComponent;
class UPrimitiveComponent;
class UProceduralMeshComponent;
class USceneComponent;
class UStaticMeshComponent;

UCLASS(NotBlueprintable)
class ARiverlightPracticeGate : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightPracticeGate();
    virtual void Tick(float DeltaSeconds) override;

    void SetCourtyardProp(bool bLowBarrier);
    void BindPilot(ACharacter& Player);
    bool SweepStrike(const FVector& Start, const FVector& End, double Radius, FHitResult& Hit);
    void ApplyStrike(const ACharacter& Striker, const TCHAR* Move, int32 Damage, const FHitResult& Hit,
        double Seconds, FVector SweepPoint, double VisibleErrorCm, double RadiusCm);
    void ResetGate();
    bool BlocksGuidedAirLane(const FVector& Launch, const FVector& Student, double FloorZ) const;
    void StowForGuidedAir();
    bool RestoreWhenGuidedAirLaneClear();
    bool IsOpen() const { return Integrity == 0; }
    int32 GetIntegrity() const { return Integrity; }
    int32 GetFullIntegrity() const { return FullIntegrity; }
    bool IsGateBlocker(const UPrimitiveComponent* Component) const;

protected:
    virtual void BeginPlay() override;

private:
    void BuildScreen();
    void Fracture(const ACharacter& Striker);
    void ObserveCrossing();
    void ReadDebris(float DeltaSeconds);

    UFUNCTION()
    void OnPieceHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent,
        FVector NormalImpulse, const FHitResult& Hit);

    static constexpr int32 FullIntegrity = 24;
    int32 Integrity = FullIntegrity;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Frame;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> ScreenSkin;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> ScreenBlocker;
    UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Pieces;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> GrainMarks;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> DamageMark;
    UPROPERTY(Transient) TWeakObjectPtr<ACharacter> Pilot;
    TArray<FTransform> AnchoredTransforms;
    TArray<FVector> ReleasedPositions;
    TArray<int32> FloorContactCounts;

    double FlexAge = 0.0;
    double DebrisAge = 0.0;
    double NextDebrisSample = 0.0;
    double SlowDebrisAge = 0.0;
    double ApproachLocalX = 0.0;
    bool bStowedForGuidedAir = false;
    bool bCourtyardProp = false;
    bool bCourtyardLowBarrier = false;
    bool bSettled = false;
    bool bApproachedOpening = false;
    bool bCrossed = false;
};
