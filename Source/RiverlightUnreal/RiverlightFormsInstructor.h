#pragma once

#include "RiverlightGameMode.h"
#include "RiverlightFormsInstructor.generated.h"

class UAnimSequence;
class USkeletalMeshComponent;
class USoundAttenuation;
class USoundWave;
class UTextRenderComponent;

UCLASS()
class ARiverlightFormsInstructor : public ARiverlightSurveyor
{
    GENERATED_BODY()

public:
    ARiverlightFormsInstructor();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    void BindStudent(ARiverlightDojoFighter& Learner, ARiverlightEquipmentDrill* AcademyRecord);
    void Enroll(ARiverlightDojoFighter& Learner);
    void ObserveContact(ARiverlightDojoFighter& Striker, ARiverlightDojoFighter& Receiver,
        ERiverlightDojoStrike Move, bool bBlocked);
    void ObserveRecovery(ARiverlightDojoFighter& Fighter);
    void ResetPractice();
    FString GetPrompt(const ARiverlightDojoFighter& Learner, bool bHarborIncident) const;
    bool HasLivingClass() const { return PracticePeer != nullptr; }

private:
    enum class EStep : uint8 { Idle, Hands, Feet, Guard, Recover, Complete };

    bool WithinReach(const ARiverlightDojoFighter& Learner) const;
    void StartLivingClass();
    void SetPracticeParticipation(bool bJoined);
    void AdvancePeerDrill(float DeltaSeconds);
    void ResumePeerDrill();
    void PlayPeerFootPlant() const;
    void Record(const TCHAR* Event, const TCHAR* Detail = TEXT("")) const;

    UPROPERTY()
    TObjectPtr<ARiverlightDojoFighter> Student;

    UPROPERTY()
    TObjectPtr<ARiverlightEquipmentDrill> RecordKeeper;

    UPROPERTY()
    TObjectPtr<UTextRenderComponent> Sign;

    UPROPERTY()
    TObjectPtr<USkeletalMeshComponent> PracticePeer;

    UPROPERTY()
    TObjectPtr<UAnimSequence> PeerDrill;

    UPROPERTY()
    TObjectPtr<UAnimSequence> PartnerDrill;

    UPROPERTY()
    TObjectPtr<UAnimSequence> PeerStepRight;

    UPROPERTY()
    TObjectPtr<UAnimSequence> PeerStepLeft;

    UPROPERTY()
    TObjectPtr<USoundWave> PeerFootworkSound;

    UPROPERTY(Transient)
    TObjectPtr<USoundAttenuation> PeerFootworkAttenuation;

    FVector PeerPracticePosition = FVector::ZeroVector;
    FRotator PeerInviteFacing = FRotator::ZeroRotator;
    double PeerInviteUntil = 0.0;
    double PeerDrillPhase = 0.0;
    int64 PeerDrillCount = 0;
    TOptional<int64> PeerRoomCount;
    EStep Step = EStep::Idle;
    bool bSaved = false;
    bool bPracticeJoined = false;
    bool bPeerMoving = false;
};
