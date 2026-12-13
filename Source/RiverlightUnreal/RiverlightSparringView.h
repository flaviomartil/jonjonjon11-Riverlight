#pragma once

#include "Camera/CameraActor.h"
#include "GameFramework/HUD.h"
#include "RiverlightSparringView.generated.h"

class ARiverlightDojoFighter;
class UFont;
struct FRiverlightSparringImpact;

UCLASS(NotBlueprintable)
class ARiverlightSparringCamera : public ACameraActor
{
    GENERATED_BODY()

public:
    ARiverlightSparringCamera();
    void SetFighters(ARiverlightDojoFighter* Student, ARiverlightDojoFighter* Rival);
    virtual void Tick(float DeltaSeconds) override;

private:
    void Reframe(float DeltaSeconds, bool bSnap);

    UPROPERTY()
    TWeakObjectPtr<ARiverlightDojoFighter> Harbor;

    UPROPERTY()
    TWeakObjectPtr<ARiverlightDojoFighter> Ridge;

    FVector FramedFocus = FVector::ZeroVector;
    float PairYaw = 0.0f;
    double ArmLength = 560.0;
    bool bFramed = false;
};

UCLASS(NotBlueprintable)
class ARiverlightSparringHUD : public AHUD
{
    GENERATED_BODY()

public:
    virtual void DrawHUD() override;

private:
    void DrawFighterMeter(float X, float Y, float Width, float Scale, UFont& Font,
        FString Name, int32 Health, bool bOccupied, bool bLocal, const FLinearColor& Accent);
    void DrawMatchImpact(const FRiverlightSparringImpact& Impact, float Age, float Scale, UFont& Font, float CenterBandY);
    FString LastDrawnView;
};
