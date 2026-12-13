#pragma once

#include "CoreMinimal.h"

class ACharacter;
class ARiverlightPracticeGate;
class ARiverlightWaterfrontProp;
class UInstancedStaticMeshComponent;
class UTextRenderComponent;
class UWorld;
struct FKey;

struct FRiverlightElementBench
{
    bool TryStep(const ACharacter& Student, int32 Direction);
    bool TryNumberKey(const ACharacter& Student, const FKey& Key);
    void Tick(float DeltaSeconds, const ACharacter* Student);
    void Select(int32 Index);

    TWeakObjectPtr<UTextRenderComponent> Readout;
    TWeakObjectPtr<UTextRenderComponent> NumberLabel;
    TWeakObjectPtr<UInstancedStaticMeshComponent> Fill;
    TWeakObjectPtr<UInstancedStaticMeshComponent> ParticleGroups[3];
    double DisplayedEv = 0.0;
    int32 Selected = 0;

private:
    bool IsInReach(const ACharacter& Student) const;
    void RefreshNumberLabel();

    FString NumberEntry;
    float SelectionAge = 0.28f;
};

struct FRiverlightWaterfrontFightProps
{
    struct FControlPart
    {
        TWeakObjectPtr<UInstancedStaticMeshComponent> Group;
        int32 Index = INDEX_NONE;
        FTransform Original;
    };

    TWeakObjectPtr<ARiverlightWaterfrontProp> Bench;
    TWeakObjectPtr<ARiverlightWaterfrontProp> Railing;
    TWeakObjectPtr<ARiverlightPracticeGate> ShorePracticeScreen;
    FRiverlightElementBench ElementBench;
    TArray<FControlPart, TInlineAllocator<3>> ControlBench;
    bool IsControlBenchIntact() const;
};

void BuildRiverlightWaterfront(UWorld& World, FRiverlightWaterfrontFightProps* Fight = nullptr,
    bool bRelayDistrict = false);
