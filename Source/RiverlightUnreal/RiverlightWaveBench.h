#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightWaveBench.generated.h"

class ACharacter;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPackageMap;
class UStaticMesh;
class UStaticMeshComponent;
class UTextRenderComponent;

USTRUCT()
struct FRiverlightWaveSnapshot
{
    GENERATED_BODY()

    UPROPERTY() double StartedAt = 0.0;
    UPROPERTY() double ShallowSeconds = -1.0;
    UPROPERTY() double DeepSeconds = -1.0;
    UPROPERTY() int32 RunNumber = 0;
    UPROPERTY() uint8 DepthIndex = 0;
    UPROPERTY() uint8 ReachedGauges = 0;
    UPROPERTY() bool bPulseMoving = false;

    bool NetSerialize(FArchive& Archive, UPackageMap* Map, bool& bOutSuccess);
};

template<>
struct TStructOpsTypeTraits<FRiverlightWaveSnapshot> : TStructOpsTypeTraitsBase2<FRiverlightWaveSnapshot>
{
    enum { WithNetSerializer = true };
};

UCLASS()
class RIVERLIGHTUNREAL_API ARiverlightWaveBench : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightWaveBench();
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    bool IsAtBench(const ACharacter& Visitor) const;
    FString ToggleDepth(ACharacter& Visitor);
    FString LaunchPulse(ACharacter& Visitor);
    FString GetReadout() const;
    bool HasBothReadings() const { return GetShallowTravelSeconds() > 0.0 && GetDeepTravelSeconds() > 0.0; }
    double GetShallowTravelSeconds() const { return Snapshot.ShallowSeconds; }
    double GetDeepTravelSeconds() const { return Snapshot.DeepSeconds; }
    bool IsPulseMoving() const { return Snapshot.bPulseMoving; }
    int32 GetRunNumber() const { return Snapshot.RunNumber; }
    int32 GetDepthIndex() const { return Snapshot.DepthIndex; }
    int32 GetLastMeasuredRun() const { return LastMeasuredRun; }
    const FRiverlightWaveSnapshot& GetSnapshot() const { return Snapshot; }
    void RestoreIdleSnapshot(const FRiverlightWaveSnapshot& Saved);

protected:
    virtual void BeginPlay() override;

private:
    UFUNCTION() void OnRep_Snapshot();
    UStaticMeshComponent* AddShape(UStaticMesh* Mesh, UMaterialInterface* Material, const FVector& Position,
        const FVector& Dimensions, const TCHAR* Color, bool bMovable = false, bool bCollision = false);
    UTextRenderComponent* AddLabel(const FVector& Position, const FText& Text, float WorldSize, const FColor& Color);
    void RefreshDepth();
    void UpdateCrest(double CenterY);
    void HideCrest();
    void UpdateGaugeLamps();
    void DrawReplicaPulse();
    void MeasureCrossing(int32 GaugeIndex, double PreviousY, double NextY, double PreviousSeconds, double NextSeconds);
    void StopPulse();
    double GetDepthM() const;
    double GetSpeedMps() const;
    double GetWaveClock() const;

    UPROPERTY() TObjectPtr<UStaticMeshComponent> WaterColumn;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> WaterSurface;
    UPROPERTY() TObjectPtr<UTextRenderComponent> DepthLabel;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Foam;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> GaugeLamps;
    UPROPERTY(ReplicatedUsing=OnRep_Snapshot) FRiverlightWaveSnapshot Snapshot;

    double GaugeSeconds[2] = {-1.0, -1.0};
    double PulseElapsed = 0.0;
    int32 LastMeasuredRun = 0;
    int32 ReplicaRun = 0;
    int32 LastLoggedReplicaRun = 0;
    uint8 LitGauges = MAX_uint8;
};
