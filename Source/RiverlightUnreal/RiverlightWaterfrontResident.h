#pragma once

#include "RiverlightGameMode.h"
#include "RiverlightWaterfrontResident.generated.h"

class UTextRenderComponent;

UENUM()
enum class ERiverlightWaterfrontRole : uint8
{
    Unassigned,
    Mira,
    Tavi,
    ShelterTavi
};

UCLASS()
class ARiverlightWaterfrontResident : public ARiverlightSurveyor
{
    GENERATED_BODY()

public:
    ARiverlightWaterfrontResident();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    void SetWaterfrontRole(bool bAsMira);
    void SetShelterRole();
    bool IsMira() const { return ResidentRole == ERiverlightWaterfrontRole::Mira; }
    bool CanSpeakTo(const ACharacter& Player) const;
    FString Greet(ACharacter& Player);

private:
    UFUNCTION() void OnRep_WaterfrontRole();
    void ApplyRoleAppearance();
    void BuildAppearance();
    void WalkRounds(double Now);
    void FaceConversationPartner(const ACharacter& Player, float DeltaSeconds);
    void LogResident(const TCHAR* Event, const FString& Details = FString()) const;

    UPROPERTY() TObjectPtr<UTextRenderComponent> NameSign;
    UPROPERTY(ReplicatedUsing=OnRep_WaterfrontRole)
    ERiverlightWaterfrontRole ResidentRole = ERiverlightWaterfrontRole::Unassigned;
    TWeakObjectPtr<ACharacter> ConversationPartner;
    FVector RouteStart = FVector::ZeroVector;
    FVector LegStart = FVector::ZeroVector;
    double WaitUntil = 0.0;
    double ConversationUntil = 0.0;
    bool bRoleAppearanceBuilt = false;
    bool bProxyWasWalking = false;
    bool bWalkingLeg = false;
    bool bHeadingWest = true;
    bool bReportedFacing = false;
};
