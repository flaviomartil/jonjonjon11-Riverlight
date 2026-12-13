#pragma once

#include "CoreMinimal.h"
#include "TimerManager.h"

class AActor;
class UMaterialInstanceDynamic;
class USceneComponent;
class UStaticMeshComponent;

enum class ERiverlightContactScene : uint8 { Rural, Academy, Moon };

struct FRiverlightContactEffect
{
    void Prepare(AActor& Owner, ERiverlightContactScene InScene);
    bool IsReady() const { return Root.IsValid(); }
    void Play(const FVector& Point, const FVector& Direction, bool bBlocked, uint32 StrikerId, uint32 ReceiverId, const FVector& AcceptedPoint);
    void Clear(const TCHAR* Reason);

private:
    void Update();

    TWeakObjectPtr<USceneComponent> Root;
    TWeakObjectPtr<UStaticMeshComponent> Sparks[3];
    TWeakObjectPtr<UMaterialInstanceDynamic> Tint;
    FTransform Pieces[3];
    FTimerHandle Timer;
    ERiverlightContactScene Scene = ERiverlightContactScene::Rural;
    double StartedAt = 0.0;
    double Lifetime = 0.20;
    bool bGuard = false;
    bool bReduced = false;
};
