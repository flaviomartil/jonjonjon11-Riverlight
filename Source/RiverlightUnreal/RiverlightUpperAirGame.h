#pragma once

#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "RiverlightUpperAirGame.generated.h"

UCLASS()
class ARiverlightUpperAirGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ARiverlightUpperAirGameMode();
    virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
    virtual void PostLogin(APlayerController* NewPlayer) override;
};

UCLASS()
class ARiverlightUpperAirHUD : public AHUD
{
    GENERATED_BODY()

public:
    virtual void DrawHUD() override;
};
