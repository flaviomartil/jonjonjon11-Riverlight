#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverlightWaterStream.generated.h"

class ARiverlightDojoFighter;
class ARiverlightWaterCourt;
class UInstancedStaticMeshComponent;

UCLASS(NotBlueprintable)
class ARiverlightWaterStream : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightWaterStream();
    void Release(ARiverlightDojoFighter& Fighter, ARiverlightWaterCourt& Court, uint32 AttackId,
        const FVector& Hand, const FVector& Aim, bool bAirborne, TFunction<void(const TCHAR*)> OnOutcome);
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    struct FWaterPacket
    {
        FVector Origin = FVector::ZeroVector;
        FVector Velocity = FVector::ZeroVector;
        FVector Position = FVector::ZeroVector;
        double EmittedAt = 0.0;
        double Age = 0.0;
        double Distance = 0.0;
        int32 Number = 0;
        bool bActive = true;
    };

    struct FSplash
    {
        FVector Origin;
        FVector Velocity;
        double StartTime;
    };

    FVector LaunchVelocity(const FVector& Hand) const;
    FVector PacketPosition(const FWaterPacket& Packet, double Time) const;
    bool TraceOutlet(const FVector& Hand, const FVector& Velocity, FHitResult& Hit) const;
    void EmitPacket(const FVector& Hand, const TCHAR* HandSource);
    void AdvancePacket(FWaterPacket& Packet);
    void ResolveContact(FWaterPacket& Packet, const FHitResult& Hit, bool bOutletObstructed = false);
    void Finish(const TCHAR* Outcome, const FHitResult* Hit = nullptr);
    void LogEvent(const TCHAR* Event, const TCHAR* Outcome, const FWaterPacket* Packet = nullptr,
        const FHitResult* Hit = nullptr, const TCHAR* HandSource = TEXT("none")) const;
    void InitializeVisuals();
    void UpdateVisuals();

    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> WaterBodies;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> WaterGleams;
    TWeakObjectPtr<ARiverlightDojoFighter> Source;
    TWeakObjectPtr<ARiverlightWaterCourt> Receiver;
    TFunction<void(const TCHAR*)> Report;
    TArray<FWaterPacket> Packets;
    TArray<FSplash> Splashes;
    TArray<FTransform> BodyTransforms;
    TArray<FTransform> GleamTransforms;

    FVector LaunchHand = FVector::ZeroVector;
    FVector AimPoint = FVector::ZeroVector;
    double CastAge = 0.0;
    int32 Deposited = 0;
    int32 Blocked = 0;
    int32 Missed = 0;
    int32 Discarded = 0;
    uint32 ActionId = 0;
    uint32 SourceId = 0;
    bool bPowered = false;
    bool bFeedStopped = false;
    bool bFinished = false;
};
