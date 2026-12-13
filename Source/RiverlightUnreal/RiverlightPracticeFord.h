#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightPracticeFord.generated.h"

class ACharacter;
class UProceduralMeshComponent;
class UStaticMeshComponent;

UCLASS(NotBlueprintable)
class ARiverlightPracticeFord : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightPracticeFord();
    virtual void Tick(float DeltaSeconds) override;
    void BindPilot(ACharacter& Character);
    double GetDepthCm(const ACharacter& Character) const;
    double GetWaterLevelCm() const { return WaterLevelCm; }
    bool IsSluiceOpen() const { return bSluiceOpen; }
    bool CanUseSluice(const ACharacter& Character) const;
    void ToggleSluice(const ACharacter& Character);
    void ResetFord();

protected:
    virtual void BeginPlay() override;

private:
    struct FFootContact
    {
        FVector Previous = FVector::ZeroVector;
        bool bRaised = false;
    };

    struct FWake
    {
        FVector2D Center = FVector2D::ZeroVector;
        FVector2D Heading = FVector2D(1.0, 0.0);
        double Age = -1.0;
        double WaveSpeed = 0.0;
        double Strength = 0.0;
    };

    static constexpr double HalfLength = 165.0;
    static constexpr double HalfWidth = 120.0;
    static constexpr double FullWaterDepth = 18.0;
    static constexpr int32 WakeCapacity = 8;
    static constexpr int32 RingSides = 24;
    static constexpr int32 RingVertices = (RingSides + 1) * 2;

    void UpdateWaterSurface();
    void ObserveWalking(ACharacter& Character, double DeltaSeconds);
    void AddWake(const ACharacter& Character, const FVector& Foot, const TCHAR* Name, double Descent);
    void UpdateWakeMesh();
    void Log(const TCHAR* Event, const ACharacter& Character, const FString& Details = FString()) const;
    int32 CountWakes() const;

    UPROPERTY() TObjectPtr<UStaticMeshComponent> Surface;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> WakeMesh;
    TWeakObjectPtr<ACharacter> Pilot;
    FFootContact Feet[2];
    FWake Wakes[WakeCapacity];
    TArray<FVector> WakeVertices;
    TArray<FVector> WakeNormals;
    double WaterLevelCm = FullWaterDepth;
    double SampleCooldown = 0.0;
    double StepCooldown = 0.0;
    double WakeRenderCooldown = 0.0;
    bool bWasWet = false;
    bool bHasFeet = false;
    bool bSluiceOpen = false;
};
