#include "RiverlightSharedWaterfront.h"
#include "RiverlightLocalHarbor.h"
#include "RiverlightPlayground.h"

#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "RiverlightCollegeMorning.h"
#include "RiverlightDojoCourtyard.h"
#include "RiverlightEquipmentDrill.h"
#include "RiverlightFieldCampScene.h"
#include "RiverlightOrbitalCrewController.h"
#include "RiverlightSharedEarthLesson.h"
#include "RiverlightSharedEarthScene.h"
#include "RiverlightTidegateScene.h"
#include "RiverlightWaterfrontJournal.h"
#include "RiverlightWaterfrontResident.h"
#include "RiverlightWaterfrontScene.h"
#include "RiverlightWaveBench.h"
#include "RiverlightWatchGame.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightSharedWaterfront, Log, All);

namespace
{
const FTransform HarborWorkshop(FVector(-3780.0, -40.0, 0.0));
constexpr double BridgeStart = -1115.0;
constexpr double BridgeEnd = -1890.0;
constexpr uint8 BothDepths = 3;
constexpr uint8 BothSeats = 3;
constexpr double GateReachCm = 220.0;
constexpr double InstrumentReachCm = 245.0;
constexpr double BerthReachCm = 140.0;
const FLinearColor Panel(0.014f, 0.042f, 0.058f, 0.90f);
const FLinearColor Cream(0.94f, 0.92f, 0.83f);
const FLinearColor Teal(0.55f, 0.94f, 0.87f);

const TCHAR* ZoneName(int32 Zone)
{
    return Zone == 0 ? TEXT("academy") : Zone == 1 ? TEXT("bridge") : TEXT("waterfront");
}

int32 WaterfrontZone(double X)
{
    return X >= BridgeStart ? 0 : X > BridgeEnd ? 1 : 2;
}

bool IsGrounded(const ACharacter& Character)
{
    const auto* Movement = Character.GetCharacterMovement();
    return Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor();
}

int32 RequestedSeat(const FString& Options)
{
    const FString Name = UGameplayStatics::ParseOption(Options, TEXT("WaterfrontSeat"));
    if (Name == TEXT("Mooring"))
    {
        return 0;
    }
    return Name == TEXT("Beacon") ? 1 : INDEX_NONE;
}

void LogRegionalArrival(const ARiverlightSharedWaterfrontController& Player, const ACharacter& Walker,
    const ARiverlightSharedWaterfrontState& State, const TCHAR* Owner, const FString& Slot)
{
    const auto& Profile = Player.GetProfile();
    const FVector Place = Walker.GetActorLocation();
    UE_LOG(LogRiverlightSharedWaterfront, Display,
        TEXT("Riverlight shared-earth event=arrival seat=%s region=%s leg=%d session=%s grounded=1 floor_z_cm=%.2f x_cm=%.2f y_cm=%.2f z_cm=%.2f yaw_deg=%.2f filed=%d shallow_s=%.6f deep_s=%.6f observed=%u owner=%s controller=%s slot=%s"),
        State.SeatName(Profile.Seat), RiverlightSharedEarthTravel::Region(State.IsDeck()), State.Earth.Leg,
        *State.Earth.Session.ToString(EGuidFormats::Digits), Walker.GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z,
        Place.X, Place.Y, Place.Z, Player.GetControlRotation().Yaw, Profile.IsFiled(), Profile.Shallow, Profile.Deep,
        Profile.ObservedDepths, Owner, *Player.GetName(), *Slot);
}

void LogEarthSample(const TCHAR* Event, const TCHAR* Seat, const FRiverlightSharedEarthView& View)
{
    const auto Sample = RiverlightSharedEarthLesson::Sample(View.SampleIndex);
    if (Sample.bValid)
    {
        UE_LOG(LogRiverlightSharedWaterfront, Display,
            TEXT("Riverlight shared-earth event=%s seat=%s region=deck leg=%d index=%d height_m=%.0f radius_m=%.3f gravity_m_s2=%.6f revision=%d session=%s up_m=%.3f"),
            Event, Seat, View.Leg, View.SampleIndex, Sample.HeightMeters, Sample.RadiusMeters, Sample.CentralGravity,
            View.SampleRevision, *View.Session.ToString(EGuidFormats::Digits), Sample.EnuMeters.Z);
    }
}
}

ARiverlightWaterfrontWalker::ARiverlightWaterfrontWalker()
{
    PrimaryActorTick.bCanEverTick = true;
    Sign = CreateDefaultSubobject<UTextRenderComponent>(TEXT("SeatSign"));
    Sign->SetupAttachment(GetRootComponent());
    Sign->SetRelativeLocation(FVector(0, 0, 112));
    Sign->SetHorizontalAlignment(EHTA_Center);
    Sign->SetWorldSize(19.0f);
    Sign->SetVisibility(false);
    SetNetUpdateFrequency(60.0f);
    SetMinNetUpdateFrequency(15.0f);
}

void ARiverlightWaterfrontWalker::SetSeat(int32 PlayerSeat, uint8 Style)
{
    Seat = PlayerSeat;
    SetSharedOutfit(PlayerSeat, Style);
    OnRep_Seat();
    ForceNetUpdate();
}

void ARiverlightWaterfrontWalker::SetLunarGravity()
{
    bLunarGravity = true;
    OnRep_LunarGravity();
}

void ARiverlightWaterfrontWalker::OnRep_LunarGravity()
{
    if (bLunarGravity)
    {
        GetCharacterMovement()->GravityScale = 162.0f / FMath::Abs(GetWorld()->GetGravityZ());
    }
}

void ARiverlightWaterfrontWalker::OnRep_Seat()
{
    Sign->SetText(FText::FromString(ARiverlightSharedWaterfrontState::SeatName(Seat)));
    Sign->SetTextRenderColor(Seat == 0 ? FColor(143, 240, 216) : FColor(255, 204, 131));

}

void ARiverlightWaterfrontWalker::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const auto* State = GetWorld()->GetGameState<ARiverlightSharedWaterfrontState>();
    if (IsLocallyControlled() && State && State->Earth.bCollegeMorning && !State->IsDeck())
    {
        const FVector P = GetActorLocation();
        const double Room = (1.0 - FMath::SmoothStep(-785.0, -655.0, P.X))
            * FMath::SmoothStep(-1170.0, -1115.0, P.X)
            * FMath::SmoothStep(-845.0, -795.0, P.Y)
            * (1.0 - FMath::SmoothStep(-407.0, -350.0, P.Y));
        Boom->TargetArmLength = FMath::Lerp(422.0, 104.0, Room);
        Boom->SocketOffset = FMath::Lerp(FVector(0, 76, 51), FVector(0, 26, 15), Room);
        Camera->SetFieldOfView(FMath::Lerp(72.0, 94.0, Room));
    }
    const auto* Viewer = GetWorld()->GetFirstPlayerController();
    if (Seat == INDEX_NONE || !Viewer || !Viewer->IsLocalController() || Viewer->GetPawn() == this)
    {
        Sign->SetVisibility(false);
        return;
    }
    FVector CameraPosition;
    FRotator CameraRotation;
    Viewer->GetPlayerViewPoint(CameraPosition, CameraRotation);
    const FVector Direction = CameraPosition - Sign->GetComponentLocation();
    const bool bNearby = Direction.SizeSquared2D() < FMath::Square(1400.0);
    Sign->SetVisibility(bNearby);
    if (bNearby && Direction.SizeSquared2D() > 1.0)
    {
        Sign->SetWorldRotation(FRotator(0, Direction.Rotation().Yaw, 0));
    }
}

void ARiverlightWaterfrontWalker::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ARiverlightWaterfrontWalker, Seat);
    DOREPLIFETIME_CONDITION(ARiverlightWaterfrontWalker, bLunarGravity, COND_InitialOnly);
}

void ARiverlightSharedWaterfrontState::BeginPlay()
{
    Super::BeginPlay();
    if (!HasAuthority())
    {
        if (IsDeck())
        {
            RiverlightSharedEarthScene::BuildDeck(*GetWorld());
        }
        else
        {
            OnRep_Earth();
        }
    }
}

bool ARiverlightSharedWaterfrontState::IsDeck() const
{
    return GetWorld()->GetMapName().EndsWith(TEXT("EarthSurvey"));
}

bool ARiverlightSharedWaterfrontState::IsDistrictReady() const
{
    return Earth.Session.IsValid() && (IsDeck() || ((HasAuthority() || bLocalAcademyBuilt) && Bench && Mira && Tavi));
}

void ARiverlightSharedWaterfrontState::OnRep_Earth()
{
    if (!HasAuthority() && !bLocalAcademyBuilt && Earth.Session.IsValid()
        && GetWorld()->GetMapName().EndsWith(TEXT("AcademyDojo")))
    {
        if (BuildRiverlightDojoCourtyard(*GetWorld(), false, Earth.bCollegeMorning, Earth.bCollegeMorning))
        {
            BuildRiverlightWaterfront(*GetWorld());
            RiverlightSharedEarthScene::BuildAcademyGate(*GetWorld());
            bLocalAcademyBuilt = true;
            OnRep_Harbor();
            UE_LOG(LogRiverlightSharedWaterfront, Display, TEXT("[RiverlightMorning] event=client_scene_ready morning=%d leg=%d"),
                Earth.bCollegeMorning, Earth.Leg);
        }
    }
    if (Earth.Watch.bEnabled && bLocalAcademyBuilt)
    {
        RiverlightSharedEarthScene::BuildWatchGate(*GetWorld(), false);
    }
    if (Earth.bFieldCampEnabled && IsDeck())
    {
        RiverlightFieldCampScene::Build(*GetWorld());
        RiverlightFieldCampScene::Update(*GetWorld(), Earth.CampVotes, Earth.CampId.IsValid());
    }
    if (Earth.Session.IsValid() && IsDeck() && Earth.SampleRevision != LoggedSampleRevision)
    {
        LoggedSampleRevision = Earth.SampleRevision;
        LogEarthSample(TEXT("sample_view"), TEXT("local"), Earth);
    }
}

void ARiverlightSharedWaterfrontState::OnRep_DefenseBerth()
{
    if (bDefenseEnabled && IsDeck() && Berth.Revision != LoggedBerthRevision)
    {
        LoggedBerthRevision = Berth.Revision;
        RiverlightSharedEarthScene::BuildKestrelBerth(*GetWorld(), Berth.bLargeBody);
        UE_LOG(LogRiverlightSharedWaterfront, Display,
            TEXT("Riverlight shared-defense event=berth_view leg=%d scenario=%s berth_revision=%d mask=%u session=%s owner=%s"),
            Earth.Leg, Berth.Scenario(), Berth.Revision, Berth.Votes,
            *Earth.Session.ToString(EGuidFormats::Digits), HasAuthority() ? TEXT("authority") : TEXT("client"));
    }
}

void ARiverlightSharedWaterfrontState::OnRep_Harbor()
{
    if (HasAuthority() || !bLocalAcademyBuilt || Harbor.Revision == 0)
    {
        return;
    }
    if (!IsValid(HarborPreview))
    {
        FActorSpawnParameters Params;
        Params.Owner = this;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        HarborPreview = GetWorld()->SpawnActor<ARiverlightTidegateScene>(ARiverlightTidegateScene::StaticClass(),
            HarborWorkshop, Params);
    }
    if (HarborPreview)
    {
        HarborPreview->ApplyHarborPreview(Harbor);
    }
}

void ARiverlightSharedWaterfrontState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ARiverlightSharedWaterfrontState, Playground);
    DOREPLIFETIME(ARiverlightSharedWaterfrontState, Bench);
    DOREPLIFETIME(ARiverlightSharedWaterfrontState, Mira);
    DOREPLIFETIME(ARiverlightSharedWaterfrontState, Tavi);
    DOREPLIFETIME(ARiverlightSharedWaterfrontState, Mooring);
    DOREPLIFETIME(ARiverlightSharedWaterfrontState, Beacon);
    DOREPLIFETIME(ARiverlightSharedWaterfrontState, BenchRevision);
    DOREPLIFETIME(ARiverlightSharedWaterfrontState, Harbor);
    DOREPLIFETIME(ARiverlightSharedWaterfrontState, Earth);
    DOREPLIFETIME(ARiverlightSharedWaterfrontState, bDefenseEnabled);
    DOREPLIFETIME(ARiverlightSharedWaterfrontState, Berth);
}

const TCHAR* ARiverlightSharedWaterfrontState::SeatName(int32 Seat)
{
    return Seat == 0 ? TEXT("Mooring") : Seat == 1 ? TEXT("Beacon") : TEXT("Unassigned");
}

ARiverlightWaterfrontWalker* ARiverlightSharedWaterfrontState::GetWalker(int32 Seat) const
{
    return Seat == 0 ? Mooring.Get() : Seat == 1 ? Beacon.Get() : nullptr;
}

EWaterfrontTarget ARiverlightSharedWaterfrontState::FindTarget(const ACharacter& Visitor) const
{
    if (Harbor.Revision != 0 && ARiverlightTidegate::IsGroundedAtControls(Visitor, HarborWorkshop))
    {
        return EWaterfrontTarget::Workshop;
    }
    if (Mira && Mira->CanSpeakTo(Visitor))
    {
        return EWaterfrontTarget::Mira;
    }
    if (Tavi && Tavi->CanSpeakTo(Visitor))
    {
        return EWaterfrontTarget::Tavi;
    }
    return Bench && Bench->IsAtBench(Visitor) ? EWaterfrontTarget::Bench : EWaterfrontTarget::None;
}

void ARiverlightSharedWaterfrontController::SetupInputComponent()
{
    Super::SetupInputComponent();
    InputComponent->BindAction(TEXT("FieldCampVote"), IE_Pressed, this, &ThisClass::ToggleCampVote);
    InputComponent->BindAxis(TEXT("Forward"), this, &ThisClass::MoveForward);
    InputComponent->BindAxis(TEXT("Right"), this, &ThisClass::MoveRight);
    InputComponent->BindAxis(TEXT("MouseX"), this, &ThisClass::LookRight);
    InputComponent->BindAxis(TEXT("MouseY"), this, &ThisClass::LookUp);
    InputComponent->BindAction(TEXT("Jump"), IE_Pressed, this, &ThisClass::Jump);
    InputComponent->BindAction(TEXT("Jump"), IE_Released, this, &ThisClass::StopJump);
    InputComponent->BindAction(TEXT("ChargeOut"), IE_Pressed, this, &ThisClass::Interact);
    InputComponent->BindAction(TEXT("ChargeIn"), IE_Pressed, this, &ThisClass::ChangeDepth);
    InputComponent->BindAction(TEXT("TravelEarthSurvey"), IE_Pressed, this, &ThisClass::ToggleTravelVote);
    InputComponent->BindAction(TEXT("TravelWatch"), IE_Pressed, this, &ThisClass::ToggleWatchVote);
    InputComponent->BindAction(TEXT("Cancel"), IE_Pressed, this, &ThisClass::CancelWatchVote);
    InputComponent->BindKey(EKeys::J, IE_Pressed, this, &ThisClass::FirePlaygroundPulse);
    InputComponent->BindKey(EKeys::F7, IE_Pressed, this, &ThisClass::LeaveLocalHarbor);
    InputComponent->BindAction(TEXT("DojoRisingLesson"), IE_Pressed, this, &ThisClass::ToggleLunarVote);
    InputComponent->BindAction(TEXT("BoardAircraft"), IE_Pressed, this, &ThisClass::ToggleBerthVote);
    InputComponent->BindAction(TEXT("GalleryShutter"), IE_Pressed, this, &ThisClass::ToggleBerthMission);
}

void ARiverlightSharedWaterfrontController::MoveForward(float Value)
{
    if (GetPawn() && Value != 0.0f)
    {
        GetPawn()->AddMovementInput(FRotator(0, GetControlRotation().Yaw, 0).Vector(), Value);
    }
}

void ARiverlightSharedWaterfrontController::MoveRight(float Value)
{
    if (GetPawn() && Value != 0.0f)
    {
        GetPawn()->AddMovementInput(FRotator(0, GetControlRotation().Yaw + 90, 0).Vector(), Value);
    }
}

void ARiverlightSharedWaterfrontController::LookRight(float Value) { AddYawInput(Value * 0.13f); }
void ARiverlightSharedWaterfrontController::LookUp(float Value) { AddPitchInput(Value * 0.12f); }
void ARiverlightSharedWaterfrontController::Jump() { if (GetCharacter()) { GetCharacter()->Jump(); } }
void ARiverlightSharedWaterfrontController::StopJump() { if (GetCharacter()) { GetCharacter()->StopJumping(); } }
void ARiverlightSharedWaterfrontController::Interact()
{
    const auto* State = GetWorld()->GetGameState<ARiverlightSharedWaterfrontState>();
    if (State && State->Playground && GetPawn() && State->Playground->IsNearby(GetPawn()->GetActorLocation()))
    {
        ServerPlayground(false, State->Playground->GetView().Revision);
        return;
    }
    SelectAction(false);
}

void ARiverlightSharedWaterfrontController::FirePlaygroundPulse()
{
    const auto* State = GetWorld()->GetGameState<ARiverlightSharedWaterfrontState>();
    if (State && State->Playground && GetPawn() && State->Playground->IsNearby(GetPawn()->GetActorLocation()))
    {
        ServerPlayground(true, State->Playground->GetView().Revision);
    }
}

void ARiverlightSharedWaterfrontController::ServerPlayground_Implementation(bool bPulse, int32 ExpectedRevision)
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now - LastRequest >= .12)
    {
        LastRequest = Now;
        if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightSharedWaterfrontMode>())
        {
            Mode->UsePlayground(*this, bPulse, ExpectedRevision);
        }
    }
}
void ARiverlightSharedWaterfrontController::ChangeDepth() { SelectAction(true); }

void ARiverlightSharedWaterfrontController::SelectAction(bool bDepth)
{
    const auto* State = GetWorld()->GetGameState<ARiverlightSharedWaterfrontState>();
    if (State && GetCharacter() && Profile.Seat != INDEX_NONE)
    {
        if (!State->IsDeck() && State->Earth.bCollegeMorning && RiverlightCollegeMorning::IsAtWardrobe(*GetCharacter()))
        {
            ServerWardrobe(bDepth, State->Earth.Leg);
        }
        else if (State->IsDeck())
        {
            ServerUse(static_cast<uint8>(EWaterfrontTarget::None), bDepth, State->Earth.SampleRevision);
        }
        else
        {
            const auto NearbyTarget = State->FindTarget(*GetCharacter());
            const auto Target = bDepth && NearbyTarget != EWaterfrontTarget::Workshop
                ? EWaterfrontTarget::Bench : NearbyTarget;
            ServerUse(static_cast<uint8>(Target), bDepth,
                Target == EWaterfrontTarget::Workshop ? State->Harbor.Revision : State->BenchRevision);
        }
    }
}

void ARiverlightSharedWaterfrontController::LeaveLocalHarbor()
{
    const auto* State = GetWorld()->GetGameState<ARiverlightSharedWaterfrontState>();
    if (State && State->Harbor.Revision > 0 && !State->Earth.bDeparting)
    {
        if (auto* Harbor = GetGameInstance()->GetSubsystem<URiverlightLocalHarbor>())
        {
            Harbor->Leave(*this);
        }
    }
}

void ARiverlightSharedWaterfrontController::ToggleTravelVote()
{
    if (const auto* State = GetWorld()->GetGameState<ARiverlightSharedWaterfrontState>(); State && State->IsDistrictReady())
    {
        ServerVote(State->Earth.Leg);
    }
}

void ARiverlightSharedWaterfrontController::ToggleWatchVote()
{
    SendWatchVote(false);
}

void ARiverlightSharedWaterfrontController::CancelWatchVote()
{
    SendWatchVote(true);
}

void ARiverlightSharedWaterfrontController::SendWatchVote(bool bCancel)
{
    const auto* State = GetWorld()->GetGameState<ARiverlightSharedWaterfrontState>();
    if (State && State->IsDistrictReady() && State->Earth.Watch.bEnabled
        && (!bCancel || State->Earth.Watch.Votes))
    {
        ServerWatchVote(State->Earth.Leg, bCancel);
    }
}

void ARiverlightSharedWaterfrontController::ServerWatchVote_Implementation(int32 ExpectedLeg, bool bCancel)
{
    if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightSharedWaterfrontMode>())
    {
        Mode->VoteForWatch(*this, ExpectedLeg, bCancel);
    }
}

void ARiverlightSharedWaterfrontController::ToggleBerthVote()
{
    const auto* State = GetWorld()->GetGameState<ARiverlightSharedWaterfrontState>();
    if (State && State->IsDistrictReady() && State->IsDeck() && State->bDefenseEnabled)
    {
        ServerBerthVote(State->Earth.Leg, State->Berth.Revision, false);
    }
}

void ARiverlightSharedWaterfrontController::ToggleLunarVote()
{
    const auto* State = GetWorld()->GetGameState<ARiverlightSharedWaterfrontState>();
    if (State && State->IsDistrictReady() && State->IsDeck() && State->bDefenseEnabled)
    {
        ServerBerthVote(State->Earth.Leg, State->Berth.Revision, true);
    }
}

void ARiverlightSharedWaterfrontController::ToggleBerthMission()
{
    const auto* State = GetWorld()->GetGameState<ARiverlightSharedWaterfrontState>();
    if (State && State->IsDistrictReady() && State->IsDeck() && State->bDefenseEnabled)
    {
        ServerBerthMission(State->Earth.Leg, State->Berth.Revision);
    }
}

void ARiverlightSharedWaterfrontController::ToggleCampVote()
{
    const auto* State = GetWorld()->GetGameState<ARiverlightSharedWaterfrontState>();
    if (State && State->IsDistrictReady() && State->Earth.bFieldCampEnabled)
    {
        ServerCampVote(State->Earth.Leg, State->Earth.SampleRevision, State->Earth.CampId);
    }
}

void ARiverlightSharedWaterfrontController::ServerCampVote_Implementation(int32 ExpectedLeg, int32 ExpectedSampleRevision,
    FGuid ExpectedCamp)
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now - LastRequest >= 0.12)
    {
        LastRequest = Now;
        if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightSharedWaterfrontMode>())
        {
            Mode->VoteAtFieldCamp(*this, ExpectedLeg, ExpectedSampleRevision, ExpectedCamp);
        }
    }
}

void ARiverlightSharedWaterfrontController::ServerVote_Implementation(int32 ExpectedLeg)
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now - LastRequest >= 0.12)
    {
        LastRequest = Now;
        if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightSharedWaterfrontMode>())
        {
            Mode->VoteForTravel(*this, ExpectedLeg);
        }
    }
}

void ARiverlightSharedWaterfrontController::ServerBerthVote_Implementation(int32 ExpectedLeg, int32 ExpectedBerthRevision, bool bLunar)
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now - LastRequest >= 0.12)
    {
        LastRequest = Now;
        if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightSharedWaterfrontMode>())
        {
            Mode->VoteAtBerth(*this, ExpectedLeg, ExpectedBerthRevision, bLunar);
        }
    }
}

void ARiverlightSharedWaterfrontController::ServerBerthMission_Implementation(int32 ExpectedLeg, int32 ExpectedBerthRevision)
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now - LastRequest >= 0.12)
    {
        LastRequest = Now;
        if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightSharedWaterfrontMode>())
        {
            Mode->SelectBerthMission(*this, ExpectedLeg, ExpectedBerthRevision);
        }
    }
}

void ARiverlightSharedWaterfrontController::ClearWorldInputState()
{
    Feedback.Reset();
    FeedbackUntil = 0.0;
    NextSceneReadyRequest = 0.0;
    LastRequest = -1.0;
    LastLocalZone = INDEX_NONE;
    bPeerSeen = false;
    FlushPressedKeys();
}

void ARiverlightSharedWaterfrontController::ServerWardrobe_Implementation(bool bTrim, int32 ExpectedLeg)
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now - LastRequest >= 0.12)
    {
        LastRequest = Now;
        if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightSharedWaterfrontMode>())
        {
            Mode->UseWardrobe(*this, bTrim, ExpectedLeg);
        }
    }
}

void ARiverlightSharedWaterfrontController::ServerUse_Implementation(uint8 Target, bool bDepth, int32 ExpectedRevision)
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now - LastRequest >= 0.12 && Target <= static_cast<uint8>(EWaterfrontTarget::Workshop))
    {
        LastRequest = Now;
        if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightSharedWaterfrontMode>())
        {
            Mode->Use(*this, static_cast<EWaterfrontTarget>(Target), bDepth, ExpectedRevision);
        }
    }
}

void ARiverlightSharedWaterfrontController::ClientWaterfrontFeedback_Implementation(const FString& Message)
{
    Feedback = Message;
    FeedbackUntil = GetWorld()->GetTimeSeconds() + 5.0;
}

FString ARiverlightSharedWaterfrontController::GetFeedback() const
{
    return GetWorld()->GetTimeSeconds() < FeedbackUntil ? Feedback : FString();
}

void ARiverlightSharedWaterfrontController::UpdateProfile(const FRiverlightWaterfrontProfileView& View)
{
    check(HasAuthority());
    Profile = View;
    ForceNetUpdate();
    if (IsLocalController())
    {
        OnRep_Profile();
    }
}

void ARiverlightSharedWaterfrontController::OnRep_Profile()
{
    UE_LOG(LogRiverlightSharedWaterfront, Display,
        TEXT("Riverlight shared-waterfront event=profile_view seat=%s briefed=%d observed=%u filed=%d shallow_s=%.6f deep_s=%.6f defense=%d large_body=%d large_body_rim_m=%.5f large_body_hits=%d"),
        ARiverlightSharedWaterfrontState::SeatName(Profile.Seat), Profile.bBriefed, Profile.ObservedDepths,
        Profile.IsFiled(), Profile.Shallow, Profile.Deep, Profile.bConvoyDefenseCompleted,
        Profile.bLargeBodyDefenseCompleted, Profile.LargeBodyDefenseRimM, Profile.LargeBodyDefenseContacts);
}

void ARiverlightSharedWaterfrontController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(ARiverlightSharedWaterfrontController, Profile, COND_OwnerOnly);
}

void ARiverlightSharedWaterfrontController::ServerAcademySceneReady_Implementation(FGuid Session, int32 Leg)
{
    const auto* State = GetWorld()->GetGameState<ARiverlightSharedWaterfrontState>();
    auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightSharedWaterfrontMode>();
    if (Mode && State && State->Earth.bCollegeMorning && !State->IsDeck()
        && State->Earth.Session == Session && State->Earth.Leg == Leg && !State->Earth.bDeparting
        && Profile.Seat == 1 && GetNetConnection() && HasClientLoadedCurrentWorld() && !GetPawn())
    {
        Mode->ConfirmAcademySceneReady(*this);
    }
}

void ARiverlightSharedWaterfrontController::PlayerTick(float DeltaSeconds)
{
    Super::PlayerTick(DeltaSeconds);
    if (!IsLocalController() || Profile.Seat == INDEX_NONE)
    {
        return;
    }
    const auto* State = GetWorld()->GetGameState<ARiverlightSharedWaterfrontState>();
    if (!HasAuthority() && !GetPawn() && State && State->Earth.bCollegeMorning
        && State->HasLocalAcademyScene() && GetWorld()->GetTimeSeconds() >= NextSceneReadyRequest)
    {
        NextSceneReadyRequest = GetWorld()->GetTimeSeconds() + 1.0;
        ServerAcademySceneReady(State->Earth.Session, State->Earth.Leg);
    }
    if (!State || !State->IsDistrictReady() || !GetCharacter() || !IsGrounded(*GetCharacter()))
    {
        return;
    }
    const TCHAR* Seat = ARiverlightSharedWaterfrontState::SeatName(Profile.Seat);
    if (!bReadyLogged)
    {
        bReadyLogged = true;
        UE_LOG(LogRiverlightSharedWaterfront, Display,
            TEXT("Riverlight shared-waterfront event=client_ready seat=%s authority=%d"), Seat, HasAuthority());
    }
    if (LastArrivalLeg != State->Earth.Leg || LastArrivalSession != State->Earth.Session)
    {
        if (LastArrivalLeg != INDEX_NONE)
        {
            ClearWorldInputState();
        }
        LastArrivalLeg = State->Earth.Leg;
        LastArrivalSession = State->Earth.Session;
        LogRegionalArrival(*this, *GetCharacter(), *State, TEXT("local"), TEXT("owner"));
        const auto& Watch = State->Earth.Watch;
        if (Watch.bEnabled && Watch.Proof.IsValid())
        {
            UE_LOG(LogRiverlightSharedWaterfront, Display,
                TEXT("Riverlight shared-watch event=local_academy_pair_view seat=%s outing=%s proof_session=%s"),
                Seat, *Watch.Proof.ToString(EGuidFormats::Digits), *Watch.ProofSession.ToString(EGuidFormats::Digits));
        }
    }
    if (State->IsDeck())
    {
        const auto& View = State->Earth;
        const auto* Peer = State->GetWalker(1 - Profile.Seat);
        if (View.CampId.IsValid() && Peer
            && (LoggedCamp != View.CampId || LoggedCampSession != View.Session || LoggedCampSampleRevision != View.SampleRevision))
        {
            LoggedCamp = View.CampId;
            LoggedCampSession = View.Session;
            LoggedCampSampleRevision = View.SampleRevision;
            const FVector Position = GetCharacter()->GetActorLocation();
            const FVector PeerPosition = Peer->GetActorLocation();
            UE_LOG(LogRiverlightSharedWaterfront, Display,
                TEXT("[RiverlightFieldCamp] event=replica seat=%s camp=%s session=%s leg=%d sample_index=%d sample_revision=%d votes=%u restored=%d connected_peer=1 x_cm=%.3f y_cm=%.3f z_cm=%.3f yaw_deg=%.3f peer_x_cm=%.3f peer_y_cm=%.3f peer_z_cm=%.3f"),
                Seat, *View.CampId.ToString(EGuidFormats::Digits), *View.Session.ToString(EGuidFormats::Digits),
                View.Leg, View.SampleIndex, View.SampleRevision, View.CampVotes, View.bCampRestored,
                Position.X, Position.Y, Position.Z, GetControlRotation().Yaw, PeerPosition.X, PeerPosition.Y, PeerPosition.Z);
        }
        return;
    }
    const FVector Location = GetPawn()->GetActorLocation();
    const int32 Zone = WaterfrontZone(Location.X);
    if (LastLocalZone != Zone)
    {
        LastLocalZone = Zone;
        UE_LOG(LogRiverlightSharedWaterfront, Display,
            TEXT("Riverlight shared-waterfront event=client_zone seat=%s zone=%s x_cm=%.2f y_cm=%.2f yaw_deg=%.2f grounded=1"),
            Seat, ZoneName(Zone), Location.X, Location.Y, GetControlRotation().Yaw);
    }
    const int32 PeerSeat = 1 - Profile.Seat;
    if (const auto* Peer = State->GetWalker(PeerSeat); Peer && !bPeerSeen && Peer->GetActorLocation().X < BridgeStart
        && FVector::DistSquared2D(Location, Peer->GetActorLocation()) < FMath::Square(650.0))
    {
        bPeerSeen = true;
        UE_LOG(LogRiverlightSharedWaterfront, Display,
            TEXT("Riverlight shared-waterfront event=peer_view seat=%s peer=%s x_cm=%.2f y_cm=%.2f"),
            Seat, State->SeatName(PeerSeat), Peer->GetActorLocation().X, Peer->GetActorLocation().Y);
    }
}

void ARiverlightSharedWaterfrontHUD::DrawHUD()
{
    Super::DrawHUD();
    const auto* Player = Cast<ARiverlightSharedWaterfrontController>(GetOwningPlayerController());
    const auto* State = GetWorld()->GetGameState<ARiverlightSharedWaterfrontState>();
    if (!Canvas || !Player || !State || !Player->GetCharacter())
    {
        return;
    }
    const auto& Profile = Player->GetProfile();
    const auto* Peer = State->GetWalker(1 - Profile.Seat);
    const bool bDeck = State->IsDeck();
    const auto& Earth = State->Earth;
    const bool bAtGate = RiverlightSharedEarthTravel::IsAt(*Player->GetCharacter(), RiverlightSharedEarthScene::GateCenter(bDeck), GateReachCm);
    const bool bAtBerth = bDeck && State->bDefenseEnabled && RiverlightSharedEarthTravel::IsAt(
        *Player->GetCharacter(), RiverlightSharedEarthScene::KestrelBerthCenter(), BerthReachCm);
    const float Scale = FMath::Max(0.7f, Canvas->SizeY / 720.f);
    const float Pad = 14 * Scale;
    const float Left = 14 * Scale;
    const float JournalOffset = !bDeck && Profile.bLargeBodyDefenseCompleted ? 22.0f * Scale : 0.0f;
    const float Bottom = Canvas->SizeY - 132 * Scale - JournalOffset;
    const float Width = FMath::Min(568 * Scale, Canvas->SizeX - 2 * Left);
    const float TextScale = 1.05f * Scale;
    UFont* Font = GEngine->GetSmallFont();
    DrawRect(Panel, Left, Left, 288 * Scale, 62 * Scale);
    DrawText(bDeck ? TEXT("Earth Survey   |   400 km deck")
        : Earth.bCollegeMorning ? TEXT("Shared College Morning") : TEXT("Academy Waterfront"), Cream, Left + Pad, Left + 7 * Scale, Font, 1.30f * Scale);
    DrawText(FString::Printf(TEXT("%s   |   %s"), State->SeatName(Profile.Seat), Peer ? TEXT("Partner present") : TEXT("Awaiting partner")),
        Teal, Left + Pad, Left + 33 * Scale, Font, TextScale);

    if (State->Harbor.Revision > 0 && !Earth.bDeparting && GetWorld()->WorldType == EWorldType::Game)
    {
        DrawRect(Panel, Left, Left + 68 * Scale, 330 * Scale, 29 * Scale);
        DrawText(Profile.Seat == 0 ? TEXT("F7 Close Shared Harbor and return to solo Academy")
            : TEXT("F7 Leave Shared Harbor and return to solo Academy"),
            Cream, Left + Pad, Left + 75 * Scale, Font, TextScale);
    }

    const float GateWidth = 290 * Scale;
    const float GateX = Canvas->SizeX - Left - GateWidth;
    DrawRect(Panel, GateX, Left, GateWidth, 57 * Scale);
    DrawText(bDeck ? TEXT("Academy return gate") : TEXT("Earth Survey departure gate"), Cream, GateX + Pad, Left + 7 * Scale, Font, TextScale);
    const int32 VotesCount = (Earth.Votes & 1) + ((Earth.Votes >> 1) & 1);
    const FString VoteHint = Earth.bDeparting ? TEXT("Departing together")
        : bAtGate ? FString::Printf(TEXT("O   %s   |   %d / 2 ready"), Earth.Votes & (1 << FMath::Max(0, Profile.Seat)) ? TEXT("Withdraw vote") : TEXT("Ready to travel"), VotesCount)
        : bDeck ? TEXT("Return to the arrival gate") : TEXT("Find the blue gate beside the dojo");
    DrawText(VoteHint, Teal, GateX + Pad, Left + 29 * Scale, Font, TextScale);
    if (Earth.Watch.bEnabled)
    {
        const float Top = Left + 64 * Scale;
        const auto& Watch = Earth.Watch;
        const bool bAtWatchGate = RiverlightSharedEarthTravel::IsAt(*Player->GetCharacter(),
            RiverlightSharedEarthTravel::AcademyWatchGate, RiverlightSharedEarthTravel::WatchGateReachCm);
        DrawRect(Panel, GateX, Top, GateWidth, (Watch.Proof.IsValid() ? 81 : 59) * Scale);
        DrawText(bAtWatchGate ? TEXT("Coastal Watch   |   H to vote") : TEXT("Purple H gate near Mira"),
            Cream, GateX + Pad, Top + 6 * Scale, Font, TextScale);
        DrawText(FString::Printf(TEXT("Mooring %s   |   Beacon %s"), Watch.Votes & 1 ? TEXT("ready") : TEXT("wait"),
            Watch.Votes & 2 ? TEXT("ready") : TEXT("wait")), Teal, GateX + Pad, Top + 28 * Scale, Font, TextScale);
        if (Watch.Proof.IsValid())
        {
            DrawText(FString::Printf(TEXT("%s %s"),
                Watch.Outing.IsValid() && Watch.Outing != Watch.Proof ? TEXT("Prior Watch pair") : TEXT("Watch pair filed"),
                *Watch.Proof.ToString(EGuidFormats::Digits).Left(12)),
                Teal, GateX + Pad, Top + 50 * Scale, Font, TextScale);
        }
    }
    if (bDeck && Earth.bFieldCampEnabled)
    {
        const float CampTop = Left + 64 * Scale;
        const bool bAtCamp = RiverlightSharedEarthTravel::IsAt(*Player->GetCharacter(), RiverlightFieldCampScene::Center(), 370.0);
        const int32 Ready = (Earth.CampVotes & 1) + ((Earth.CampVotes >> 1) & 1);
        DrawRect(Panel, GateX, CampTop, GateWidth, 58 * Scale);
        DrawText(Earth.bCampRestored ? TEXT("Field Camp restored") : Earth.CampId.IsValid() ? TEXT("Field Camp saved") : TEXT("Field Camp"),
            Cream, GateX + Pad, CampTop + 7 * Scale, Font, TextScale);
        DrawText(bAtCamp ? FString::Printf(TEXT("K   Vote together   |   %d / 2 ready"), Ready)
            : FString(TEXT("Meet by the survey instrument")), Teal, GateX + Pad, CampTop + 30 * Scale, Font, TextScale);
    }

    const bool bShelterRestored = State->Playground && State->Playground->GetView().Phase == EPlaygroundPhase::Restored;
    if (State->Playground && State->Playground->IsNearby(Player->GetPawn()->GetActorLocation())
        && (!Earth.bCollegeMorning || Profile.bPairFiled || bShelterRestored))
    {
        DrawRect(Panel, Left, Bottom, Width, 95 * Scale);
        DrawText(TEXT("Playground Shelter"), Cream, Left + Pad, Bottom + 10 * Scale, Font, TextScale);
        DrawText(State->Playground->Hint(Profile.Seat, Peer != nullptr), Teal, Left + Pad, Bottom + 34 * Scale, Font, TextScale);
        DrawText(Player->GetFeedback(), Cream, Left + Pad, Bottom + 60 * Scale, Font, TextScale);
        return;
    }

    FString Progress = Profile.IsFiled()
        ? FString::Printf(TEXT("Academy journal   20 cm %.2f s   |   80 cm %.2f s"), Profile.Shallow, Profile.Deep)
        : FString::Printf(TEXT("Your observations   20 cm %s   |   80 cm %s"),
            Profile.ObservedDepths & 1 ? TEXT("ready") : TEXT("pending"), Profile.ObservedDepths & 2 ? TEXT("ready") : TEXT("pending"));
    if (Earth.bCollegeMorning && bShelterRestored)
    {
        Progress += TEXT("   |   Shelter restored");
    }
    if (Earth.LunarProof.IsValid())
    {
        Progress += TEXT("   |   Paired lunar survey filed");
    }
    if (Profile.bConvoyDefenseCompleted)
    {
        Progress += TEXT("   |   Convoy defense recorded");
    }
    if (bDeck)
    {
        if (bAtBerth && Profile.Seat >= 0)
        {
            const auto& Berth = State->Berth;
            const int32 Count = (Berth.Votes & 1) + ((Berth.Votes >> 1) & 1);
            const FString Mission = RiverlightSharedEarthScene::KestrelMissionName(Berth.bLargeBody).ToString();
            DrawRect(Panel, Left, Bottom, Width, 136 * Scale);
            DrawText(FString::Printf(TEXT("Kestrel berth   |   %s"), *Mission),
                Cream, Left + Pad, Bottom + 9 * Scale, Font, 1.17f * Scale);
            DrawText(Berth.bLargeBody ? TEXT("Divert a 52 m object away from the protected corridor")
                : TEXT("Clear three incoming formations and escort the shuttles"),
                Teal, Left + Pad, Bottom + 30 * Scale, Font, TextScale);
            DrawText(FString::Printf(TEXT("B   %s as %s   |   %d / 2 ready"),
                Berth.Votes & (1 << Profile.Seat) ? TEXT("Withdraw vote") : TEXT("Board Kestrel"),
                Profile.Seat == 0 ? TEXT("Pilot") : TEXT("Systems"), Count),
                Cream, Left + Pad, Bottom + 52 * Scale, Font, TextScale);
            DrawText(Profile.Seat == 0 ? TEXT("M   Change sortie when both are at the berth") : TEXT("Mooring can select the mission with M"),
                Teal, Left + Pad, Bottom + 73 * Scale, Font, TextScale);
            DrawText(FString::Printf(TEXT("L   Lunar Survey  |  %s  |  %d / 2 ready"),
                Berth.LunarVotes & (1 << Profile.Seat) ? TEXT("Withdraw") : TEXT("Board"),
                (Berth.LunarVotes & 1) + ((Berth.LunarVotes >> 1) & 1)),
                Teal, Left + Pad, Bottom + 93 * Scale, Font, TextScale);
            DrawText(Player->GetFeedback(), Cream, Left + Pad, Bottom + 111 * Scale, Font, TextScale);
            return;
        }

        const auto Sample = RiverlightSharedEarthLesson::Sample(Earth.SampleIndex);
        const bool bAtInstrument = RiverlightSharedEarthTravel::IsAt(*Player->GetCharacter(), RiverlightSharedEarthScene::InstrumentCenter(), InstrumentReachCm);
        DrawRect(Panel, Left, Bottom, Width, 118 * Scale);
        if (Sample.bValid)
        {
            DrawText(FString::Printf(TEXT("%s   |   %.0f km ellipsoid height"), Sample.Label, Sample.HeightMeters / 1000.0),
                Cream, Left + Pad, Bottom + 9 * Scale, Font, 1.17f * Scale);
            DrawText(FString::Printf(TEXT("Earth-center radius %.2f km   |   Central gravity %.3f m/s²"), Sample.RadiusMeters / 1000.0, Sample.CentralGravity),
                Teal, Left + Pad, Bottom + 30 * Scale, Font, TextScale);
        }
        FString Activity = bAtInstrument ? TEXT("Q / E   Compare the three model heights together")
            : TEXT("Walk to the survey instrument to compare heights");
        if (State->bDefenseEnabled && !bAtInstrument)
        {
            Activity = Profile.Seat == 0 ? TEXT("Kestrel berth right of arrival   |   Mooring pilots")
                : TEXT("Kestrel berth right of arrival   |   Beacon tracks and pulses");
        }
        DrawText(Activity, Cream, Left + Pad, Bottom + 52 * Scale, Font, TextScale);
        DrawText(Progress, Teal, Left + Pad, Bottom + 73 * Scale, Font, TextScale);
        DrawText(Player->GetFeedback(), Cream, Left + Pad, Bottom + 93 * Scale, Font, TextScale);
        return;
    }

    FString Hint;
    FString Readout;
    const auto Target = State->FindTarget(*Player->GetCharacter());
    if (Target == EWaterfrontTarget::Mira && Profile.ObservedDepths == BothDepths && !Profile.IsFiled())
    {
        Hint = TEXT("E   Give both readings to Mira");
    }
    else if (Target == EWaterfrontTarget::Mira)
    {
        Hint = TEXT("E   Talk to Mira");
    }
    else if (Target == EWaterfrontTarget::Tavi)
    {
        Hint = Earth.bCollegeMorning && Profile.bPairFiled ? TEXT("E   Ask Tavi about the south Playground")
            : TEXT("E   Talk to Tavi");
    }
    else if (Target == EWaterfrontTarget::Workshop)
    {
        const auto& Harbor = State->Harbor;
        Hint = Harbor.Prompt(Profile.Seat);
        Readout = FString::Printf(TEXT("%s   |   Up %.2f m   Down %.2f m   |   %s"),
            Harbor.bOpen ? TEXT("Walk open") : TEXT("Walk closed"), Harbor.UpM, Harbor.DownM,
            Harbor.BrokenPanels.Num() > 0 ? TEXT("Panel broken") : Harbor.bBraced ? TEXT("Braced panel") : TEXT("Original panel"));
    }
    else if (Target == EWaterfrontTarget::Bench)
    {
        Hint = Profile.bBriefed ? TEXT("Q   Change depth     E   Send a pulse together") : TEXT("Talk to Mira before using the flume");
        Readout = State->Bench->GetReadout();
    }
    else
    {
        const FVector P = Player->GetPawn()->GetActorLocation();
        const int32 Zone = WaterfrontZone(P.X);
        Hint = Zone == 0 ? TEXT("Walk toward the timber bridge") : Zone == 1 ? TEXT("Follow the bridge to the promenade")
            : !Profile.bBriefed ? TEXT("Find Mira under the first teal awning")
            : Profile.ObservedDepths == BothDepths && !Profile.IsFiled() ? TEXT("Take your readings to Mira")
            : State->Harbor.Revision && Profile.IsFiled() ? TEXT("Harbor Incident: yellow controls past the flume")
            : TEXT("Meet your partner at the wave bench");
        if (Earth.bCollegeMorning)
        {
            if (P.X < -765 && P.X > -1115 && P.Y > -805 && P.Y < -375)
            {
                const auto* Walker = Cast<ARiverlightWaterfrontWalker>(Player->GetPawn());
                Hint = Walker && RiverlightCollegeMorning::IsAtWardrobe(*Walker)
                    ? FString::Printf(TEXT("E Jacket    Q Trim   |   %s"),
                        *RiverlightCollegeMorning::DescribeStyle(Walker->GetSharedStyle()))
                    : TEXT("Wardrobe for outfits. MIRA'S CLASS to leave.");
            }
            else if (Profile.bPairFiled)
            {
                Hint = bShelterRestored ? TEXT("Visit the restored shelter in the Academy south court")
                    : Zone == 2 ? TEXT("E with Tavi on the south promenade. Return via the timber bridge.")
                    : TEXT("Follow PLAYGROUND / SOUTH COURT to the shelter lane");
            }
            else if (Profile.IsFiled())
            {
                Hint = TEXT("Meet at Mira's awning after both students file their readings");
            }
        }
    }
    DrawRect(Panel, Left, Bottom, Width, 118 * Scale + JournalOffset);
    DrawText(Hint, Cream, Left + Pad, Bottom + 11 * Scale, Font, TextScale);
    DrawText(Progress, Teal, Left + Pad, Bottom + 33 * Scale, Font, TextScale);
    if (Profile.bLargeBodyDefenseCompleted)
    {
        DrawText(FString::Printf(TEXT("Large Body Diversion recorded   |   %.2f m rim   |   %d hits"),
            Profile.LargeBodyDefenseRimM, Profile.LargeBodyDefenseContacts),
            Teal, Left + Pad, Bottom + 55 * Scale, Font, TextScale);
    }
    DrawText(Readout, Teal, Left + Pad, Bottom + 55 * Scale + JournalOffset, Font, TextScale);
    DrawText(Player->GetFeedback(), Cream, Left + Pad, Bottom + 78 * Scale + JournalOffset, Font, TextScale);
}

ARiverlightSharedWaterfrontMode::ARiverlightSharedWaterfrontMode()
{
    DefaultPawnClass = ARiverlightWaterfrontWalker::StaticClass();
    PlayerControllerClass = ARiverlightSharedWaterfrontController::StaticClass();
    GameStateClass = ARiverlightSharedWaterfrontState::StaticClass();
    HUDClass = ARiverlightSharedWaterfrontHUD::StaticClass();
    bUseSeamlessTravel = true;
    PrimaryActorTick.bCanEverTick = true;
    Seats.SetNum(2);
}

void ARiverlightSharedWaterfrontMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
    Super::InitGame(MapName, Options, ErrorMessage);
    bDeck = MapName.EndsWith(TEXT("EarthSurvey"));
    if (!bDeck && !MapName.EndsWith(TEXT("AcademyDojo")))
    {
        ErrorMessage = TEXT("The shared waterfront opens in the Academy Dojo map.");
        return;
    }
    bSharedHarbor = UGameplayStatics::ParseOption(Options, TEXT("RiverlightSharedHarbor")) == TEXT("1");
    ProfilePrefix = UGameplayStatics::ParseOption(Options, TEXT("WaterfrontProfile"));
    for (int32 Seat = 0; Seat < Seats.Num(); ++Seat)
    {
        Seats[Seat].Slot = RiverlightWaterfrontJournal::SlotName(ProfilePrefix, Seat);
    }
    if (Seats[0].Slot.IsEmpty() || Seats[1].Slot.IsEmpty())
    {
        ErrorMessage = TEXT("The host's waterfront profile name is invalid.");
        return;
    }

    Journey = GetGameInstance()->GetSubsystem<URiverlightSharedEarthSession>();
    const bool bEnableDefense = UGameplayStatics::ParseOption(Options, TEXT("RiverlightSharedDefense")) == TEXT("1");
    const bool bEnableCamp = UGameplayStatics::ParseOption(Options, TEXT("RiverlightSharedCamp")) == TEXT("1");
    if (UGameplayStatics::HasOption(Options, TEXT("RiverlightWatchSession")))
    {
        if (bDeck || !bSharedHarbor || !Journey || !Journey->OpenWatch(*GetWorld(),
            UGameplayStatics::ParseOption(Options, TEXT("RiverlightWatchSession")), false, ProfilePrefix))
        {
            ErrorMessage = TEXT("The shared Watch return requires the current local Academy session.");
            return;
        }
        bWatchReturn = true;
    }
    else if (UGameplayStatics::ParseOption(Options, TEXT("RiverlightRestoreCamp")) == TEXT("1"))
    {
        if (!PrepareCampRestore(Options, ErrorMessage))
        {
            return;
        }
    }
    else if (!Journey || !Journey->OpenRegion(bDeck, UGameplayStatics::ParseOption(Options, TEXT("RiverlightEarthSession")), bEnableDefense, bEnableCamp))
    {
        ErrorMessage = TEXT("Earth Survey opens from the Academy's shared departure gate.");
        return;
    }

    UWorld& World = *GetWorld();
    UE_LOG(LogRiverlightSharedWaterfront, Display, TEXT("Riverlight shared-earth event=regional_session region=%s leg=%d session=%s"),
        RiverlightSharedEarthTravel::Region(bDeck), Journey->Leg, *Journey->Session.ToString(EGuidFormats::Digits));
    if (bDeck)
    {
        RiverlightSharedEarthScene::BuildDeck(World);
        if (Journey->bFieldCampEnabled)
        {
            RiverlightFieldCampScene::Build(World);
            RiverlightFieldCampScene::Update(World, 0, RestoredCamp.Camp.IsValid());
        }
        if (Journey->bDefenseEnabled)
        {
            RiverlightSharedEarthScene::BuildKestrelBerth(World);
        }
        return;
    }
    if (Journey->Leg == 0)
    {
        Journey->bCollegeMorning = bSharedHarbor && UGameplayStatics::HasOption(Options, RiverlightCollegeMorning::SharedOption);
    }
    if (!BuildRiverlightDojoCourtyard(World, false, Journey->bCollegeMorning, Journey->bCollegeMorning))
    {
        ErrorMessage = TEXT("The Academy courtyard could not be constructed.");
        return;
    }
    BuildRiverlightWaterfront(World);
    RiverlightSharedEarthScene::BuildAcademyGate(World);
    if (bSharedHarbor && RiverlightSharedEarthTravel::IsLocalHarbor(World))
    {
        RiverlightSharedEarthScene::BuildWatchGate(World, false);
    }
    Bench = World.SpawnActor<ARiverlightWaveBench>(FVector(-3010, 0, 0), FRotator::ZeroRotator);
    Mira = World.SpawnActor<ARiverlightWaterfrontResident>(FVector(-2160, 140, 100), FRotator(0, -23, 0));
    Tavi = World.SpawnActor<ARiverlightWaterfrontResident>(FVector(-2290, -430, 100), FRotator(0, 180, 0));
    if (Mira) { Mira->SetWaterfrontRole(true); }
    if (Tavi) { Tavi->SetWaterfrontRole(false); }
    if (Bench && Journey->Leg > 0)
    {
        Bench->RestoreIdleSnapshot(Journey->AcademyFlume);
    }
}

void ARiverlightSharedWaterfrontMode::InitGameState()
{
    Super::InitGameState();
    auto* State = GetGameState<ARiverlightSharedWaterfrontState>();
    State->Bench = Bench;
    State->Mira = Mira;
    State->Tavi = Tavi;
    if (Journey)
    {
        State->Earth.Session = Journey->Session;
        State->Earth.Leg = Journey->Leg;
        State->Earth.bCollegeMorning = Journey->bCollegeMorning;
        auto& Watch = State->Earth.Watch;
        Watch.bEnabled = !bDeck && bSharedHarbor && RiverlightSharedEarthTravel::IsLocalHarbor(*GetWorld());
        if (Watch.bEnabled)
        {
            Watch.Outing = Journey->WatchOuting;
            Watch.Proof = Watch.Outing;
            if (!RiverlightWaterfrontJournal::ReadWatchPair(*this, Seats[0].Slot, Seats[1].Slot, Watch.Proof, Watch.ProofSession))
            {
                Watch.Proof.Invalidate();
                RiverlightWaterfrontJournal::ReadWatchPair(*this, Seats[0].Slot, Seats[1].Slot, Watch.Proof, Watch.ProofSession);
            }
            if (Watch.Proof.IsValid())
            {
                UE_LOG(LogRiverlightSharedWaterfront, Display,
                    TEXT("Riverlight shared-watch event=academy_pair_readback outing=%s proof_session=%s current_session=%s slot1=%s slot2=%s"),
                    *Watch.Proof.ToString(EGuidFormats::Digits), *Watch.ProofSession.ToString(EGuidFormats::Digits),
                    *Journey->Session.ToString(EGuidFormats::Digits), *Seats[0].Slot, *Seats[1].Slot);
            }
        }
        State->Earth.bFieldCampEnabled = Journey->bFieldCampEnabled;
        State->bDefenseEnabled = Journey->bDefenseEnabled;
        if (bDeck)
        {
            if (RestoredCamp.Camp.IsValid())
            {
                State->Earth.CampId = RestoredCamp.Camp;
                State->Earth.SampleIndex = RestoredCamp.SampleIndex;
                State->Earth.SampleRevision = RestoredCamp.SampleRevision;
                State->Earth.bCampRestored = true;
            }
            LogEarthSample(TEXT("sample_initial"), TEXT("authority"), State->Earth);
        }
    }
}

void ARiverlightSharedWaterfrontMode::StartPlay()
{
    Super::StartPlay();
    if (!bSharedHarbor || bDeck || GetNetMode() != NM_ListenServer)
    {
        return;
    }

    for (auto& Entry : Seats)
    {
        Entry.Journal = RiverlightWaterfrontJournal::Load(*this, Entry.Slot);
    }
    HarborProof = RiverlightWaterfrontJournal::FindHarborPair(Seats[0].Journal, Seats[1].Journal);
    const bool bRestoreProof = HarborProof.IsValid();
    if (!bRestoreProof)
    {
        HarborProof = FGuid::NewGuid();
    }

    if (auto* State = GetGameState<ARiverlightSharedWaterfrontState>())
    {
        State->Playground = GetWorld()->SpawnActor<ARiverlightPlayground>(FVector::ZeroVector, FRotator::ZeroRotator);
        if (State->Playground)
        {
            State->Playground->Initialize(Seats[0].Slot, Seats[1].Slot);
            State->ForceNetUpdate();
        }
    }

    Workshop = GetWorld()->SpawnActorDeferred<ARiverlightTidegate>(ARiverlightTidegate::StaticClass(),
        HarborWorkshop, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (Workshop)
    {
        Workshop->ConfigureSharedHarbor(bRestoreProof,
            TDelegate<bool()>::CreateUObject(this, &ThisClass::FileHarborProof));
        Workshop->FinishSpawning(HarborWorkshop);
    }
    PublishHarbor(true);
    UE_LOG(LogRiverlightSharedWaterfront, Display, TEXT("Riverlight shared-harbor event=initial restored_pair=%d proof=%s"),
        bRestoreProof, *HarborProof.ToString(EGuidFormats::Digits));
}

bool ARiverlightSharedWaterfrontMode::BothHarborReadingsFiled() const
{
    double Shallow = 0.0;
    double Deep = 0.0;
    return RiverlightWaterfrontJournal::Read(Seats[0].Journal, Shallow, Deep)
        && RiverlightWaterfrontJournal::Read(Seats[1].Journal, Shallow, Deep);
}

bool ARiverlightSharedWaterfrontMode::FileHarborProof()
{
    if (!BothHarborReadingsFiled())
    {
        return false;
    }
    for (int32 Seat = 0; Seat < Seats.Num(); ++Seat)
    {
        auto& Entry = Seats[Seat];
        auto* Journal = Entry.Journal.Get();
        const bool bSaved = RiverlightWaterfrontJournal::RecordHarborProof(*this, Entry.Slot, HarborProof, Journal);
        UE_LOG(LogRiverlightSharedWaterfront, Display, TEXT("Riverlight shared-harbor event=%s seat=%s slot=%s proof=%s"),
            bSaved ? TEXT("proof_filed") : TEXT("proof_write_failed"), ARiverlightSharedWaterfrontState::SeatName(Seat),
            *Entry.Slot, *HarborProof.ToString(EGuidFormats::Digits));
        if (!bSaved)
        {
            return false;
        }
        Entry.Journal = Journal;
    }
    return true;
}

void ARiverlightSharedWaterfrontMode::PublishHarbor(bool bImmediate)
{
    auto* State = GetGameState<ARiverlightSharedWaterfrontState>();
    if (!IsValid(Workshop) || !State)
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    const int32 PreviousRevision = State->Harbor.Revision;
    if (!bImmediate && Now < NextHarborUpdate)
    {
        return;
    }
    NextHarborUpdate = Now + 0.10;
    Workshop->ReadSharedHarbor(State->Harbor);
    State->Harbor.bBothFiled = BothHarborReadingsFiled();
    if (bImmediate || PreviousRevision != State->Harbor.Revision)
    {
        State->ForceNetUpdate();
    }
}

void ARiverlightSharedWaterfrontMode::PreLogin(const FString& Options, const FString& Address,
    const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
    Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
    if (ErrorMessage.IsEmpty() && (!RiverlightSharedEarthTravel::IsLoopback(Address)
        || RequestedSeat(Options) != 1 || Seats[1].Controller || !Journey || Journey->bPending
        || (bWatchReturn && Journey->IsWatchGuestInTransit()) || (bDeck && Journey->IsLunarGuestInTransit())))
    {
        ErrorMessage = TEXT("This local waterfront session only accepts an unoccupied Beacon seat from this PC.");
    }
}

FString ARiverlightSharedWaterfrontMode::InitNewPlayer(APlayerController* NewPlayer, const FUniqueNetIdRepl& UniqueId,
    const FString& Options, const FString& Portal)
{
    auto* Player = Cast<ARiverlightSharedWaterfrontController>(NewPlayer);
    const int32 Seat = RequestedSeat(Options);
    if (!Player || !Seats.IsValidIndex(Seat) || Player->IsLocalController() != (Seat == 0)
        || Seats[Seat].Controller || Seats[Seat].Slot.IsEmpty() || GetNetMode() != NM_ListenServer
        || (Seat == 1 && Journey && ((bWatchReturn && Journey->IsWatchGuestInTransit())
            || (bDeck && Journey->IsLunarGuestInTransit()))))
    {
        return TEXT("The requested waterfront seat is unavailable.");
    }
    const FString Error = Super::InitNewPlayer(NewPlayer, UniqueId, Options, Portal);
    if (!Error.IsEmpty())
    {
        return Error;
    }
    AttachSeat(*Player, Seat);
    return FString();
}

void ARiverlightSharedWaterfrontMode::AttachSeat(ARiverlightSharedWaterfrontController& Player, int32 Seat)
{
    auto& Entry = Seats[Seat];
    Entry.Controller = &Player;
    Entry.bAcademySceneReady = false;
    Entry.Journal = RiverlightWaterfrontJournal::Load(*this, Entry.Slot);
    if (Journey)
    {
        Entry.bBriefed = Entry.bBriefed || Journey->Briefed[Seat];
        Entry.ObservedDepths |= Journey->Observations[Seat];
    }
    if (auto* Identity = Player.GetPlayerState<APlayerState>())
    {
        Identity->SetPlayerName(ARiverlightSharedWaterfrontState::SeatName(Seat));
    }
    SendProfile(Seat);
    if (Journey && Journey->bCollegeMorning && Seats[1 - Seat].Controller)
    {
        SendProfile(1 - Seat);
    }
}

void ARiverlightSharedWaterfrontMode::HandleSeamlessTravelPlayer(AController*& Controller)
{
    if (bWatchReturn && Journey)
    {
        const int32 Seat = Journey->TakeWatchSeat(Controller);
        if (!Seats.IsValidIndex(Seat) || Seats[Seat].Controller || !Cast<ARiverlightWatchController>(Controller))
        {
            if (Controller) { Controller->Destroy(); }
            return;
        }
        // Until AttachSeat sets Profile.Seat, RestartPlayer deliberately defers the base spawn.
        Super::HandleSeamlessTravelPlayer(Controller);
        if (auto* Player = Cast<ARiverlightSharedWaterfrontController>(Controller))
        {
            AttachSeat(*Player, Seat);
            RestartPlayer(Player);
        }
        return;
    }
    const auto* PreviousCrew = Cast<ARiverlightOrbitalCrewController>(Controller);
    const int32 ReturningSeat = PreviousCrew ? PreviousCrew->GetCrewSeat() : INDEX_NONE;
    if (Journey && Journey->bDefenseEnabled && Journey->Leg > 0 && Seats.IsValidIndex(ReturningSeat))
    {
        if (Seats[ReturningSeat].Controller || (bDeck && ReturningSeat == 1 && !Journey->TakeLunarGuest(*PreviousCrew)))
        {
            Controller->Destroy();
            return;
        }
        if (bDeck && PreviousCrew->GetPawn())
        {
            APawn* ExitPawn = PreviousCrew->GetPawn();
            CastChecked<ARiverlightOrbitalCrewController>(Controller)->UnPossess();
            ExitPawn->Destroy();
        }
        Super::HandleSeamlessTravelPlayer(Controller);
        if (auto* Player = Cast<ARiverlightSharedWaterfrontController>(Controller); Player && !Seats[ReturningSeat].Controller)
        {
            AttachSeat(*Player, ReturningSeat);
            RestartPlayer(Player);
        }
        return;
    }
    if (auto* Player = Cast<ARiverlightSharedWaterfrontController>(Controller);
        Player && Seats.IsValidIndex(Player->Profile.Seat) && Journey && Journey->Leg > 0)
    {
        if (APawn* PreviousPawn = Player->GetPawn())
        {
            Player->UnPossess();
            if (IsValid(PreviousPawn) && PreviousPawn->GetWorld() == GetWorld())
            {
                PreviousPawn->Destroy();
            }
        }
        Player->ClearWorldInputState();
        AttachSeat(*Player, Player->Profile.Seat);
        // These regions use the same controller and seat. The base path replaces the controller in UE 5.8.
        InitSeamlessTravelPlayer(Controller);
        GenericPlayerInitialization(Controller);
        HandleStartingNewPlayer(Player);
        return;
    }
    Super::HandleSeamlessTravelPlayer(Controller);
}

void ARiverlightSharedWaterfrontMode::ConfirmAcademySceneReady(ARiverlightSharedWaterfrontController& Player)
{
    auto& Entry = Seats[1];
    if (Entry.Controller == &Player)
    {
        Entry.bAcademySceneReady = true;
        UE_LOG(LogRiverlightSharedWaterfront, Display,
            TEXT("[RiverlightMorning] event=beacon_scene_ack leg=%d"), Journey->Leg);
        RestartPlayer(&Player);
    }
}

void ARiverlightSharedWaterfrontMode::UseWardrobe(ARiverlightSharedWaterfrontController& Player, bool bTrim, int32 ExpectedLeg)
{
    const int32 Seat = Player.Profile.Seat;
    if (!Journey || bDeck || !Journey->bCollegeMorning || Journey->bPending || Journey->Leg != ExpectedLeg
        || ProfilePrefix != TEXT("AcademyLocalHarbor") || !RiverlightSharedEarthTravel::IsLocalHarbor(*GetWorld())
        || !Seats.IsValidIndex(Seat) || Seats[Seat].Controller != &Player || Player.IsLocalController() != (Seat == 0)
        || (Seat == 1 && !Player.GetNetConnection()))
    {
        return;
    }
    auto* Walker = Cast<ARiverlightWaterfrontWalker>(Player.GetPawn());
    if (!Walker || Walker->GetController() != &Player || !RiverlightCollegeMorning::IsAtWardrobe(*Walker))
    {
        Player.ClientWaterfrontFeedback(TEXT("Stand on the floor in front of the wardrobe."));
        return;
    }
    if (!Walker->HasSharedOutfitMaterials())
    {
        Player.ClientWaterfrontFeedback(TEXT("Wardrobe materials are unavailable."));
        return;
    }

    auto& Entry = Seats[Seat];
    const uint8 Style = RiverlightCollegeMorning::CycleStyle(Walker->GetSharedStyle(), bTrim);
    auto* Journal = Entry.Journal.Get();
    const bool bSaved = RiverlightWaterfrontJournal::RecordStyle(*this, Entry.Slot, Style, Journal);
    UE_LOG(LogRiverlightSharedWaterfront, Display, TEXT("[RiverlightWardrobe] event=choice seat=%s slot=%s input=%s style=%u readback=%d leg=%d"),
        ARiverlightSharedWaterfrontState::SeatName(Seat), *Entry.Slot, bTrim ? TEXT("Q") : TEXT("E"), Style, bSaved, ExpectedLeg);
    if (!bSaved)
    {
        Player.ClientWaterfrontFeedback(TEXT("Wardrobe save could not be confirmed. Current outfit kept."));
        return;
    }
    Entry.Journal = Journal;
    Walker->SetSharedOutfit(Seat, Style);
    Player.ClientWaterfrontFeedback(FString::Printf(TEXT("Outfit saved. %s"), *RiverlightCollegeMorning::DescribeStyle(Style)));
}

void ARiverlightSharedWaterfrontMode::RestartPlayer(AController* NewPlayer)
{
    auto* Player = Cast<ARiverlightSharedWaterfrontController>(NewPlayer);
    if (!Player || !Seats.IsValidIndex(Player->Profile.Seat))
    {
        return;
    }
    const int32 Seat = Player->Profile.Seat;
    auto& Entry = Seats[Seat];
    Entry.bArrivalLogged = false;
    const bool bMorningAcademy = Journey && Journey->bCollegeMorning && !bDeck;
    const bool bResidenceStart = bMorningAcademy && Journey->Leg == 0;
    if (bMorningAcademy && Seat == 1 && !Entry.bAcademySceneReady)
    {
        return;
    }
    const FTransform Start = bWatchReturn
        ? FTransform(FRotator::ZeroRotator, RiverlightSharedEarthTravel::AcademyWatchGate + FVector(40, Seat == 0 ? -58 : 58, 100))
        : Journey && Journey->Leg > 0 ? RiverlightSharedEarthScene::GateArrival(bDeck, Seat)
        : bResidenceStart ? FTransform(FRotator::ZeroRotator, FVector(-980, RiverlightCollegeMorning::DoorY + (Seat == 0 ? -42 : 42), 99))
        : FTransform(FRotator(0, 180, 0), FVector(-430, Seat == 0 ? 80 : -80, 99));
    if (Entry.bTryCampRestore)
    {
        Entry.bTryCampRestore = false;
        FTransform CampStart;
        if (FindFieldCampStart(Seat, CampStart))
        {
            RestartPlayerAtTransform(Player, CampStart);
            if (Player->GetPawn())
            {
                Player->SetControlRotation(CampStart.Rotator());
                Entry.bLogCampArrival = true;
            }
        }
        if (!Player->GetPawn())
        {
            UE_LOG(LogRiverlightSharedWaterfront, Warning,
                TEXT("[RiverlightFieldCamp] event=restore_fallback seat=%s reason=floor_or_clearance"),
                ARiverlightSharedWaterfrontState::SeatName(Seat));
            Player->ClientWaterfrontFeedback(TEXT("Your saved camp position is occupied. Arriving at the gate."));
        }
    }
    const bool bTryRestore = !Player->GetPawn() && Entry.bHasArrival;
    if (bTryRestore)
    {
        RestartPlayerAtTransform(Player, Entry.GroundedArrival);
        if (Player->GetPawn())
        {
            Player->SetControlRotation(Entry.GroundedArrival.Rotator());
        }
    }
    const bool bResumed = Entry.bLogCampArrival || (bTryRestore && Player->GetPawn());
    if (!Player->GetPawn())
    {
        RestartPlayerAtTransform(Player, Start);
        if (!Player->GetPawn() && bResidenceStart)
        {
            RestartPlayerAtTransform(Player, FTransform(FRotator::ZeroRotator, FVector(-864, RiverlightCollegeMorning::DoorY, 99)));
        }
        if (Player->GetPawn() && bResidenceStart)
        {
            Player->SetControlRotation(FRotator::ZeroRotator);
        }
    }
    if (auto* Walker = Cast<ARiverlightWaterfrontWalker>(Player->GetPawn()))
    {
        Walker->SetSeat(Seat, RiverlightWaterfrontJournal::ReadStyle(Entry.Journal));
        PublishRoster(Seat, Walker);
        const FVector Position = Walker->GetActorLocation();
        UE_LOG(LogRiverlightSharedWaterfront, Display,
            TEXT("Riverlight shared-waterfront event=seat_join seat=%s slot=%s resumed=%d filed=%d observed=%u orbital=%d sky=%d forms=%d equipment=%d aircraft=%d x_cm=%.2f y_cm=%.2f"),
            ARiverlightSharedWaterfrontState::SeatName(Seat), *Entry.Slot, bResumed, Player->Profile.IsFiled(), Entry.ObservedDepths,
            Entry.Journal && Entry.Journal->bOrbitalInterceptCompleted, Entry.Journal && Entry.Journal->bSkyCourtCompleted,
            Entry.Journal && Entry.Journal->bFormsCompleted,
            Entry.Journal ? static_cast<int32>(Entry.Journal->bBladeCompleted) + static_cast<int32>(Entry.Journal->bPulseCompleted) : 0,
            Entry.Journal && Entry.Journal->bAircraftCompleted, Position.X, Position.Y);
    }
}

void ARiverlightSharedWaterfrontMode::Logout(AController* Exiting)
{
    if (const auto* Player = Cast<ARiverlightSharedWaterfrontController>(Exiting); Player && Seats.IsValidIndex(Player->Profile.Seat))
    {
        const int32 Seat = Player->Profile.Seat;
        auto& Entry = Seats[Seat];
        if (Entry.Controller == Player)
        {
            ClearFieldCampVotes(TEXT("seat_left"));
            ClearWatchVotes(TEXT("seat_left"));
            Entry.Controller = nullptr;
            Entry.LastZone = INDEX_NONE;
            Entry.bArrivalLogged = false;
            WatchingSeats &= ~(1 << Seat);
            if (auto* State = GetGameState<ARiverlightSharedWaterfrontState>())
            {
                State->Berth.Votes &= ~(1 << Seat);
                State->Berth.LunarVotes = 0;
            }
            PublishRoster(Seat, nullptr);
            UE_LOG(LogRiverlightSharedWaterfront, Display,
                TEXT("Riverlight shared-waterfront event=seat_leave seat=%s saved_arrival=%d observed=%u"),
                ARiverlightSharedWaterfrontState::SeatName(Seat), Entry.bHasArrival, Entry.ObservedDepths);
        }
    }
    Super::Logout(Exiting);
}

void ARiverlightSharedWaterfrontMode::PublishRoster(int32 Seat, ARiverlightWaterfrontWalker* Walker)
{
    if (auto* State = GetGameState<ARiverlightSharedWaterfrontState>())
    {
        (Seat == 0 ? State->Mooring : State->Beacon) = Walker;
        State->ForceNetUpdate();
    }
}

void ARiverlightSharedWaterfrontMode::SendProfile(int32 Seat)
{
    const auto& Entry = Seats[Seat];
    FRiverlightWaterfrontProfileView View;
    View.Seat = Seat;
    View.ObservedDepths = Entry.ObservedDepths;
    View.bBriefed = Entry.bBriefed;
    View.bPairFiled = BothHarborReadingsFiled();
    View.bConvoyDefenseCompleted = Entry.Journal && Entry.Journal->bConvoyDefenseCompleted;
    View.bLargeBodyDefenseCompleted = RiverlightWaterfrontJournal::ReadLargeBodyDefense(
        Entry.Journal, View.LargeBodyDefenseRimM, View.LargeBodyDefenseContacts);
    RiverlightWaterfrontJournal::Read(Entry.Journal, View.Shallow, View.Deep);
    Entry.Controller->UpdateProfile(View);
    if (!bDeck && Journey && Journey->bDefenseEnabled)
    {
        const auto* Journal = Entry.Journal.Get();
        const auto* Identity = Entry.Controller->GetPlayerState<APlayerState>();
        UE_LOG(LogRiverlightSharedWaterfront, Display,
            TEXT("Riverlight shared-defense event=academy_profile seat=%s role=%s slot=%s leg=%d session=%s defense=%d filed=%d shallow_s=%.6f deep_s=%.6f orbital=%d sky=%d forms=%d equipment=%d aircraft=%d counter=%d tidegate=%d player_id=%d large_body=%d large_body_rim_m=%.5f large_body_hits=%d"),
            ARiverlightSharedWaterfrontState::SeatName(Seat), Seat == 0 ? TEXT("Pilot") : TEXT("Systems"),
            *Entry.Slot, Journey->Leg, *Journey->Session.ToString(EGuidFormats::Digits), View.bConvoyDefenseCompleted,
            View.IsFiled(), View.Shallow, View.Deep, Journal && Journal->bOrbitalInterceptCompleted,
            Journal && Journal->bSkyCourtCompleted, Journal && Journal->bFormsCompleted,
            Journal ? int32(Journal->bBladeCompleted) + int32(Journal->bPulseCompleted) : 0,
            Journal && Journal->bAircraftCompleted, Journal && Journal->bCounterCompleted, Journal && Journal->bTidegateCompleted,
            Identity ? Identity->GetPlayerId() : INDEX_NONE, View.bLargeBodyDefenseCompleted,
            View.LargeBodyDefenseRimM, View.LargeBodyDefenseContacts);
    }
}

uint8 ARiverlightSharedWaterfrontMode::PlayersAtBench(const ARiverlightWaveBench& WaveBench) const
{
    uint8 Players = 0;
    for (int32 Seat = 0; Seat < Seats.Num(); ++Seat)
    {
        const auto& Entry = Seats[Seat];
        if (Entry.bBriefed && Entry.Controller && Entry.Controller->GetCharacter() && WaveBench.IsAtBench(*Entry.Controller->GetCharacter()))
        {
            Players |= 1 << Seat;
        }
    }
    return Players;
}

uint8 ARiverlightSharedWaterfrontMode::PlayersAtGate() const
{
    const FVector Gate = RiverlightSharedEarthScene::GateCenter(bDeck);
    uint8 Present = 0;
    for (int32 Seat = 0; Seat < Seats.Num(); ++Seat)
    {
        const auto* Walker = Seats[Seat].Controller ? Seats[Seat].Controller->GetCharacter() : nullptr;
        if (Walker && RiverlightSharedEarthTravel::IsAt(*Walker, Gate, GateReachCm))
        {
            Present |= 1 << Seat;
        }
    }
    return Present;
}

uint8 ARiverlightSharedWaterfrontMode::PlayersAtBerth() const
{
    const FVector Berth = RiverlightSharedEarthScene::KestrelBerthCenter();
    uint8 Present = 0;
    for (int32 Seat = 0; Seat < Seats.Num(); ++Seat)
    {
        const auto* Walker = Seats[Seat].Controller ? Seats[Seat].Controller->GetCharacter() : nullptr;
        if (Walker && RiverlightSharedEarthTravel::IsAt(*Walker, Berth, BerthReachCm))
        {
            Present |= 1 << Seat;
        }
    }
    return Present;
}

void ARiverlightSharedWaterfrontMode::SelectBerthMission(ARiverlightSharedWaterfrontController& Player,
    int32 ExpectedLeg, int32 ExpectedBerthRevision)
{
    const int32 Seat = Player.Profile.Seat;
    auto* State = GetGameState<ARiverlightSharedWaterfrontState>();
    if (!bDeck || !Journey || !Journey->bDefenseEnabled || !State || !Seats.IsValidIndex(Seat)
        || Seats[Seat].Controller != &Player || !Player.GetCharacter())
    {
        return;
    }
    const auto& Earth = State->Earth;
    auto& Berth = State->Berth;
    const FString SessionId = Journey->Session.ToString(EGuidFormats::Digits);
    const TCHAR* Name = State->SeatName(Seat);
    const auto Deny = [&](const TCHAR* Reason, const TCHAR* Feedback)
    {
        UE_LOG(LogRiverlightSharedWaterfront, Display,
            TEXT("Riverlight shared-defense event=mission_denied seat=%s leg=%d reason=%s scenario=%s berth_revision=%d session=%s"),
            Name, Earth.Leg, Reason, Berth.Scenario(), Berth.Revision, *SessionId);
        Player.ClientWaterfrontFeedback(Feedback);
    };
    if (Seat != 0)
    {
        Deny(TEXT("role"), TEXT("Mooring selects the sortie. Both players confirm with B."));
        return;
    }
    if (Journey->bPending || Earth.bDeparting || Earth.Leg != ExpectedLeg)
    {
        Deny(TEXT("stale_leg"), TEXT("The crew transfer is already in progress."));
        return;
    }
    if (Berth.Revision != ExpectedBerthRevision)
    {
        Deny(TEXT("stale_mission"), TEXT("The sortie changed. Press M again to select the other one."));
        return;
    }
    if (PlayersAtBerth() != BothSeats)
    {
        Deny(TEXT("crew_not_at_berth"), TEXT("Meet your partner on the marked berth to change the sortie."));
        return;
    }

    const uint8 PreviousVotes = Berth.Votes;
    Berth.bLargeBody = !Berth.bLargeBody;
    Berth.Votes = 0;
    ++Berth.Revision;
    UE_LOG(LogRiverlightSharedWaterfront, Display,
        TEXT("Riverlight shared-defense event=mission_selected seat=%s leg=%d scenario=%s previous_votes=%u votes=%u berth_revision=%d session=%s"),
        Name, Earth.Leg, Berth.Scenario(), PreviousVotes, Berth.Votes, Berth.Revision, *SessionId);
    State->OnRep_DefenseBerth();
    State->ForceNetUpdate();

    const FString Mission = RiverlightSharedEarthScene::KestrelMissionName(Berth.bLargeBody).ToString();
    const FString Prompt = FString::Printf(TEXT("%s selected. Board with B."), *Mission);
    for (const auto& Entry : Seats)
    {
        Entry.Controller->ClientWaterfrontFeedback(Prompt);
    }
}

void ARiverlightSharedWaterfrontMode::VoteAtBerth(ARiverlightSharedWaterfrontController& Player,
    int32 ExpectedLeg, int32 ExpectedBerthRevision, bool bLunar)
{
    const int32 Seat = Player.Profile.Seat;
    auto* State = GetGameState<ARiverlightSharedWaterfrontState>();
    if (!bDeck || !Journey || !Journey->bDefenseEnabled || !State || !Seats.IsValidIndex(Seat)
        || Seats[Seat].Controller != &Player || !Player.GetCharacter())
    {
        return;
    }
    const auto& View = State->Earth;
    auto& Berth = State->Berth;
    const FString SessionId = Journey->Session.ToString(EGuidFormats::Digits);
    const TCHAR* Name = State->SeatName(Seat);
    const bool bStaleLeg = Journey->bPending || View.bDeparting || View.Leg != ExpectedLeg;
    const bool bStaleMission = Berth.Revision != ExpectedBerthRevision;
    uint8 Present = PlayersAtBerth();
    if (bLunar)
    {
        for (int32 Index = 0; Index < Seats.Num(); ++Index)
        {
            const auto* Crew = Seats[Index].Controller.Get();
            if (!IsValid(Crew) || Crew->GetProfile().Seat != Index
                || (Index == 0 ? !Crew->IsLocalController() : Crew->GetNetConnection() == nullptr))
            {
                Present &= ~(1 << Index);
            }
        }
    }
    const uint8 SeatBit = 1 << Seat;
    if (bStaleLeg || bStaleMission || !(Present & SeatBit))
    {
        const TCHAR* Reason = bStaleLeg ? TEXT("stale_leg") : bStaleMission ? TEXT("stale_mission") : TEXT("range_or_floor");
        UE_LOG(LogRiverlightSharedWaterfront, Display,
            TEXT("Riverlight shared-defense event=berth_denied seat=%s leg=%d reason=%s session=%s scenario=%s berth_revision=%d"),
            Name, View.Leg, Reason, *SessionId, Berth.Scenario(), Berth.Revision);
        Player.ClientWaterfrontFeedback(bStaleLeg ? TEXT("The crew transfer is already in progress.")
            : bStaleMission ? TEXT("The sortie changed. Press B to confirm the current one.")
            : TEXT("Stand on the marked Kestrel berth before voting."));
        return;
    }

    uint8& Votes = bLunar ? Berth.LunarVotes : Berth.Votes;
    uint8& OtherVotes = bLunar ? Berth.Votes : Berth.LunarVotes;
    OtherVotes &= ~SeatBit;
    Votes = (Votes & Present) ^ SeatBit;
    State->ForceNetUpdate();
    const auto& Walker = *Player.GetCharacter();
    UE_LOG(LogRiverlightSharedWaterfront, Display,
        TEXT("Riverlight shared-defense event=berth_vote seat=%s leg=%d mask=%u session=%s grounded=1 floor_z_cm=%.2f distance_cm=%.2f scenario=%s berth_revision=%d"),
        Name, View.Leg, Votes, *SessionId, Walker.GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z,
        FVector::Dist2D(Walker.GetActorLocation(), RiverlightSharedEarthScene::KestrelBerthCenter()),
        bLunar ? TEXT("lunar") : Berth.Scenario(), Berth.Revision);
    if (Votes != BothSeats)
    {
        Player.ClientWaterfrontFeedback(Votes & SeatBit ? TEXT("Waiting for your crew partner at the berth.")
            : TEXT("Your boarding vote was withdrawn."));
        return;
    }

    State->Earth.bDeparting = true;
    State->ForceNetUpdate();
    if (!Journey->StartSortie(*GetWorld(), ProfilePrefix, !bLunar && Berth.bLargeBody, bLunar, Seats[1].Controller))
    {
        State->Earth.bDeparting = false;
        Votes = 0;
        State->ForceNetUpdate();
        for (const auto& Entry : Seats)
        {
            Entry.Controller->ClientWaterfrontFeedback(TEXT("The Kestrel berth is unavailable. Vote again to retry."));
        }
    }
}

uint8 ARiverlightSharedWaterfrontMode::PlayersAtWatchGate() const
{
    uint8 Present = 0;
    for (int32 Seat = 0; Seat < Seats.Num(); ++Seat)
    {
        const auto* Player = Seats[Seat].Controller.Get();
        const auto* Walker = IsValid(Player) ? Player->GetCharacter() : nullptr;
        if (Walker && Player->GetProfile().Seat == Seat && (Seat == 0 ? Player->IsLocalController() : Player->GetNetConnection() != nullptr)
            && RiverlightSharedEarthTravel::IsAt(*Walker, RiverlightSharedEarthTravel::AcademyWatchGate,
                RiverlightSharedEarthTravel::WatchGateReachCm))
        {
            Present |= 1 << Seat;
        }
    }
    return Present;
}

void ARiverlightSharedWaterfrontMode::ClearWatchVotes(const TCHAR* Reason)
{
    auto* State = GetGameState<ARiverlightSharedWaterfrontState>();
    if (State && State->Earth.Watch.Votes && !State->Earth.bDeparting)
    {
        State->Earth.Watch.Votes = 0;
        State->ForceNetUpdate();
        UE_LOG(LogRiverlightSharedWaterfront, Display,
            TEXT("Riverlight shared-watch event=votes_cleared region=academy reason=%s"), Reason);
    }
}

void ARiverlightSharedWaterfrontMode::CaptureAcademyFlume()
{
    if (!bDeck && Bench)
    {
        Journey->AcademyFlume = Bench->GetSnapshot();
        for (int32 Index = 0; Index < Seats.Num(); ++Index)
        {
            Journey->Briefed[Index] = Seats[Index].bBriefed;
            Journey->Observations[Index] = Seats[Index].ObservedDepths;
        }
    }
}

void ARiverlightSharedWaterfrontMode::VoteForWatch(ARiverlightSharedWaterfrontController& Player, int32 ExpectedLeg, bool bCancel)
{
    const int32 Seat = Player.Profile.Seat;
    auto* State = GetGameState<ARiverlightSharedWaterfrontState>();
    if (!Journey || Journey->bPending || !State || !State->Earth.Watch.bEnabled || State->Earth.bDeparting
        || State->Earth.Leg != ExpectedLeg || !Seats.IsValidIndex(Seat) || Seats[Seat].Controller != &Player)
    {
        return;
    }

    auto& Watch = State->Earth.Watch;
    const uint8 Present = PlayersAtWatchGate();
    if (bCancel || (Watch.Votes & (1 << Seat)))
    {
        ClearWatchVotes(TEXT("cancel"));
        return;
    }
    if (Watch.Votes & ~Present)
    {
        ClearWatchVotes(TEXT("walk_off"));
    }
    if (!(Present & (1 << Seat)))
    {
        Player.ClientWaterfrontFeedback(TEXT("Stand on the promenade at the purple Coastal Watch gate."));
        return;
    }
    Watch.Votes |= 1 << Seat;
    State->ForceNetUpdate();
    UE_LOG(LogRiverlightSharedWaterfront, Display,
        TEXT("Riverlight shared-watch event=vote region=academy seat=%s mask=%u grounded=1 leg=%d"),
        State->SeatName(Seat), Watch.Votes, ExpectedLeg);
    if (Watch.Votes != BothSeats)
    {
        return;
    }
    if (PlayersAtWatchGate() != BothSeats || WatchingRun != 0 || (Bench && Bench->IsPulseMoving()))
    {
        ClearWatchVotes(TEXT("gate_or_flume_busy"));
        Player.ClientWaterfrontFeedback(TEXT("Wait for the flume to settle and both partners to stand at the gate."));
        return;
    }

    CaptureAcademyFlume();
    if (Journey->TravelWatch(*GetWorld(), true, ProfilePrefix, *Seats[0].Controller, *Seats[1].Controller))
    {
        State->Earth.bDeparting = true;
        Watch.Outing = Journey->WatchOuting;
        State->ForceNetUpdate();
    }
    else
    {
        ClearWatchVotes(TEXT("travel_failed"));
        Player.ClientWaterfrontFeedback(TEXT("Coastal Watch could not open. Vote again at the gate."));
    }
}

void ARiverlightSharedWaterfrontMode::VoteForTravel(ARiverlightSharedWaterfrontController& Player, int32 ExpectedLeg)
{
    const int32 Seat = Player.Profile.Seat;
    if (bDeck && Journey && Journey->bLunarProofPending)
    {
        Player.ClientWaterfrontFeedback(TEXT("The paired lunar journal is saving. Try O again when it is filed."));
        return;
    }
    auto* State = GetGameState<ARiverlightSharedWaterfrontState>();
    if (!Journey || !State || !Seats.IsValidIndex(Seat) || Seats[Seat].Controller != &Player || !Player.GetCharacter())
    {
        return;
    }
    auto& View = State->Earth;
    const TCHAR* Name = State->SeatName(Seat);
    const TCHAR* Region = RiverlightSharedEarthTravel::Region(bDeck);
    const FString SessionId = Journey->Session.ToString(EGuidFormats::Digits);
    const uint8 AtGate = PlayersAtGate();
    const uint8 SeatBit = 1 << Seat;
    if (View.bDeparting || ExpectedLeg != View.Leg || !(AtGate & SeatBit))
    {
        const TCHAR* Reason = View.bDeparting || ExpectedLeg != View.Leg ? TEXT("stale_leg") : TEXT("range_or_floor");
        UE_LOG(LogRiverlightSharedWaterfront, Display,
            TEXT("Riverlight shared-earth event=vote_denied seat=%s region=%s leg=%d reason=%s session=%s"),
            Name, Region, View.Leg, Reason, *SessionId);
        Player.ClientWaterfrontFeedback(TEXT("Stand beside the gate on the walking floor before voting."));
        return;
    }
    View.Votes = (View.Votes & AtGate) ^ SeatBit;
    State->ForceNetUpdate();
    const double Distance = FVector::Dist2D(Player.GetPawn()->GetActorLocation(), RiverlightSharedEarthScene::GateCenter(bDeck));
    UE_LOG(LogRiverlightSharedWaterfront, Display,
        TEXT("Riverlight shared-earth event=vote seat=%s region=%s leg=%d mask=%u session=%s grounded=1 distance_cm=%.2f"),
        Name, Region, View.Leg, View.Votes, *SessionId, Distance);
    if (View.Votes != BothSeats)
    {
        Player.ClientWaterfrontFeedback(View.Votes & SeatBit ? TEXT("Waiting for your partner at the gate.") : TEXT("Your travel vote was withdrawn."));
        return;
    }
    if (Bench && Bench->IsPulseMoving())
    {
        View.Votes = 0;
        State->ForceNetUpdate();
        for (const auto& Entry : Seats)
        {
            Entry.Controller->ClientWaterfrontFeedback(TEXT("The flume is still running. Vote again once it settles."));
        }
        return;
    }

    CaptureAcademyFlume();
    const bool bNextDeck = !bDeck;
    const TCHAR* NextMap = bNextDeck ? TEXT("/Game/Maps/EarthSurvey") : TEXT("/Game/Maps/AcademyDojo");
    const FString Url = FString::Printf(TEXT("%s?game=Waterfront?listen?WaterfrontSeat=Mooring?WaterfrontProfile=%s?RiverlightEarthSession=%s"),
        NextMap, *ProfilePrefix, *SessionId) + RiverlightSharedEarthTravel::LocalHarborTravelOptions(*GetWorld());
    Journey->bPending = true;
    Journey->bDestinationDeck = bNextDeck;
    ++Journey->Leg;
    View.bDeparting = true;
    State->ForceNetUpdate();
    if (!GetWorld()->ServerTravel(Url, true))
    {
        Journey->bPending = false;
        --Journey->Leg;
        View.bDeparting = false;
        View.Votes = 0;
        State->ForceNetUpdate();
        for (const auto& Entry : Seats)
        {
            Entry.Controller->ClientWaterfrontFeedback(TEXT("The destination is unavailable. You can try again at this gate."));
        }
        UE_LOG(LogRiverlightSharedWaterfront, Warning, TEXT("Riverlight shared-earth event=travel_failed region=%s session=%s"), Region, *SessionId);
        return;
    }
    UE_LOG(LogRiverlightSharedWaterfront, Display,
        TEXT("Riverlight shared-earth event=departure region=%s target=%s leg=%d mask=%u session=%s"),
        Region, RiverlightSharedEarthTravel::Region(bNextDeck), Journey->Leg, View.Votes, *SessionId);
}

void ARiverlightSharedWaterfrontMode::ChangeEarthSample(ARiverlightSharedWaterfrontController& Player, bool bPrevious, int32 ExpectedRevision)
{
    auto* State = GetGameState<ARiverlightSharedWaterfrontState>();
    auto& View = State->Earth;
    if (!RiverlightSharedEarthTravel::IsAt(*Player.GetCharacter(), RiverlightSharedEarthScene::InstrumentCenter(), InstrumentReachCm)
        || ExpectedRevision != View.SampleRevision)
    {
        Player.ClientWaterfrontFeedback(TEXT("Stand by the shared survey instrument and use its current reading."));
        return;
    }
    const int32 Candidate = FMath::Clamp(View.SampleIndex + (bPrevious ? -1 : 1), 0, RiverlightSharedEarthLesson::SampleCount - 1);
    if (Candidate != View.SampleIndex)
    {
        View.SampleIndex = Candidate;
        ++View.SampleRevision;
        ClearFieldCampVotes(TEXT("sample_changed"));
        State->ForceNetUpdate();
        LogEarthSample(TEXT("sample"), State->SeatName(Player.Profile.Seat), View);
    }
}

void ARiverlightSharedWaterfrontMode::UpdateLunarJournal(ARiverlightSharedWaterfrontState& State)
{
    if (!Journey || !Seats[0].Controller || !Seats[1].Controller
        || !Seats[0].bArrivalLogged || !Seats[1].bArrivalLogged)
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (bDeck && Journey->bLunarProofPending && Now >= NextLunarJournalAttempt)
    {
        NextLunarJournalAttempt = Now + 2.0;
        FRiverlightSharedLunarProof Proof;
        Proof.Session = Journey->Session;
        Proof.PilotGravityMps2 = Journey->LunarGravity[0];
        Proof.SystemsGravityMps2 = Journey->LunarGravity[1];
        const bool bFiled = RiverlightWaterfrontJournal::RecordLunarPair(*this, Seats[0].Slot, Seats[1].Slot,
            Journey->LunarOuting, Proof);
        UE_LOG(LogRiverlightSharedWaterfront, Display,
            TEXT("Riverlight shared-lunar event=%s leg=%d outing=%s session=%s pilot_gravity=%.6f systems_gravity=%.6f slots=%s,%s"),
            bFiled ? TEXT("journal_pair_saved") : TEXT("journal_pair_retry"), Journey->Leg,
            *Journey->LunarOuting.ToString(EGuidFormats::Digits), *Journey->Session.ToString(EGuidFormats::Digits),
            Proof.PilotGravityMps2, Proof.SystemsGravityMps2, *Seats[0].Slot, *Seats[1].Slot);
        if (bFiled)
        {
            State.Earth.LunarProof = Journey->LunarOuting;
            Journey->bLunarProofPending = false;
            Journey->bLunarProofFiled = true;
            State.ForceNetUpdate();
        }
        for (const auto& Entry : Seats)
        {
            Entry.Controller->ClientWaterfrontFeedback(bFiled ? TEXT("Paired lunar survey filed. O/O at the gate returns to Academy.")
                : TEXT("Paired lunar journal is retrying. Stay on the shared deck."));
        }
    }
    else if (!Journey->bLunarProofPending && !State.Earth.LunarProof.IsValid() && Now >= NextLunarJournalAttempt)
    {
        NextLunarJournalAttempt = TNumericLimits<double>::Max();
        FGuid Outing = Journey->bLunarProofFiled ? Journey->LunarOuting : FGuid();
        FRiverlightSharedLunarProof Proof;
        if (RiverlightWaterfrontJournal::ReadLunarPair(*this, Seats[0].Slot, Seats[1].Slot, Outing, Proof))
        {
            State.Earth.LunarProof = Outing;
            State.ForceNetUpdate();
            UE_LOG(LogRiverlightSharedWaterfront, Display, TEXT("Riverlight shared-lunar event=journal_pair_read leg=%d outing=%s proof_session=%s current_session=%s"),
                Journey->Leg, *Outing.ToString(EGuidFormats::Digits), *Proof.Session.ToString(EGuidFormats::Digits),
                *Journey->Session.ToString(EGuidFormats::Digits));
        }
    }
}

void ARiverlightSharedWaterfrontMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UpdatePlaygroundPair();
    auto* State = GetGameState<ARiverlightSharedWaterfrontState>();
    if (!State || !State->IsDistrictReady() || State->Earth.bDeparting)
    {
        return;
    }
    PublishHarbor(false);
    UpdateFieldCampVotes();
    if (State->Earth.Watch.Votes && (State->Earth.Watch.Votes & ~PlayersAtWatchGate()))
    {
        ClearWatchVotes(TEXT("walk_off"));
    }
    if (bDeck && (State->Berth.LunarVotes & ~PlayersAtBerth()))
    {
        State->Berth.LunarVotes = 0;
        State->ForceNetUpdate();
    }
    if (bDeck && State->Berth.Votes)
    {
        const uint8 Present = PlayersAtBerth();
        const uint8 Before = State->Berth.Votes;
        State->Berth.Votes &= Present;
        if (State->Berth.Votes != Before)
        {
            State->ForceNetUpdate();
            UE_LOG(LogRiverlightSharedWaterfront, Display,
                TEXT("Riverlight shared-defense event=berth_votes_pruned leg=%d mask=%u session=%s"),
                State->Earth.Leg, State->Berth.Votes, *State->Earth.Session.ToString(EGuidFormats::Digits));
        }
    }
    for (int32 Seat = 0; Seat < Seats.Num(); ++Seat)
    {
        auto& Entry = Seats[Seat];
        const auto* Walker = Entry.Controller ? Entry.Controller->GetCharacter() : nullptr;
        if (!Walker || !IsGrounded(*Walker))
        {
            continue;
        }
        if (!Entry.bArrivalLogged)
        {
            Entry.bArrivalLogged = true;
            LogRegionalArrival(*Entry.Controller, *Walker, *State, TEXT("authority"), Entry.Slot);
        }
        if (Entry.bLogCampArrival)
        {
            LogFieldCampArrival(Seat, *Walker);
        }
        const FVector Place = Walker->GetActorLocation();
        if (FMath::Abs(Place.Z - 96.0) < 13.0
            && (bDeck || (Place.X >= -4180 && Place.X <= 435 && FMath::Abs(Place.Y) <= 1130)))
        {
            Entry.GroundedArrival = FTransform(FRotator(0, Entry.Controller->GetControlRotation().Yaw, 0), Place + FVector(0, 0, 2));
            Entry.bHasArrival = true;
        }
        const int32 Zone = WaterfrontZone(Place.X);
        if (!bDeck && Zone != Entry.LastZone)
        {
            Entry.LastZone = Zone;
            UE_LOG(LogRiverlightSharedWaterfront, Display,
                TEXT("Riverlight shared-waterfront event=seat_zone seat=%s zone=%s x_cm=%.2f y_cm=%.2f grounded=1 floor_z_cm=%.2f speed_cm_s=%.2f"),
                ARiverlightSharedWaterfrontState::SeatName(Seat), ZoneName(Zone), Place.X, Place.Y,
                Walker->GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z, Walker->GetVelocity().Size2D());
        }
    }

    UpdateLunarJournal(*State);
    if (State->Earth.Votes)
    {
        const uint8 Remaining = State->Earth.Votes & PlayersAtGate();
        if (Remaining != State->Earth.Votes)
        {
            State->Earth.Votes = Remaining;
            State->ForceNetUpdate();
            UE_LOG(LogRiverlightSharedWaterfront, Display, TEXT("Riverlight shared-earth event=vote_cleared region=%s leg=%d mask=%u"),
                RiverlightSharedEarthTravel::Region(bDeck), State->Earth.Leg, Remaining);
        }
    }

    if (!Bench || WatchingRun == 0)
    {
        return;
    }
    WatchingSeats &= PlayersAtBench(*Bench);
    if (Bench->GetLastMeasuredRun() == WatchingRun)
    {
        const int32 Depth = Bench->GetDepthIndex();
        if (State->Earth.bCollegeMorning && WatchingSeats != BothSeats)
        {
            WatchingSeats = 0;
            for (auto& Entry : Seats)
            {
                if (Entry.Controller)
                {
                    Entry.Controller->ClientWaterfrontFeedback(TEXT("Stay together at the bench until the crest passes gauge two."));
                }
            }
        }
        for (int32 Seat = 0; Seat < Seats.Num(); ++Seat)
        {
            if ((WatchingSeats & (1 << Seat)) && Seats[Seat].Controller)
            {
                Seats[Seat].ObservedDepths |= 1 << Depth;
                SendProfile(Seat);
            }
        }
        UE_LOG(LogRiverlightSharedWaterfront, Display,
            TEXT("Riverlight shared-waterfront event=observed run=%d depth_index=%d seat_mask=%u"), WatchingRun, Depth, WatchingSeats);
        WatchingRun = 0;
    }
}

void ARiverlightSharedWaterfrontMode::UpdatePlaygroundPair()
{
    auto* State = GetGameState<ARiverlightSharedWaterfrontState>();
    if (!State || !State->Playground) { return; }
    ACharacter* Pawns[2] = {};
    for (int32 Seat = 0; Seat < 2; ++Seat)
    {
        auto* Controller = Seats[Seat].Controller.Get();
        auto* Walker = State->GetWalker(Seat);
        if (IsValid(Controller) && IsValid(Walker) && Controller->GetCharacter() == Walker
            && Walker->GetController() == Controller && (Seat == 0 ? Controller->IsLocalController() : Controller->GetNetConnection() != nullptr))
        {
            Pawns[Seat] = Walker;
        }
    }
    State->Playground->UpdatePair(Pawns[0], Pawns[1], State->Earth.bDeparting);
}

void ARiverlightSharedWaterfrontMode::UsePlayground(ARiverlightSharedWaterfrontController& Player, bool bPulse, int32 ExpectedRevision)
{
    auto* State = GetGameState<ARiverlightSharedWaterfrontState>();
    const int32 Seat = Player.Profile.Seat;
    auto* Walker = Player.GetCharacter();
    if (!State || !State->Playground || !Seats.IsValidIndex(Seat) || Seats[Seat].Controller != &Player
        || !Walker || State->GetWalker(Seat) != Walker || !State->Playground->IsNearby(Walker->GetActorLocation()))
    {
        return;
    }
    if (State->Earth.bCollegeMorning && !BothHarborReadingsFiled()
        && State->Playground->GetView().Phase != EPlaygroundPhase::Restored)
    {
        Player.ClientWaterfrontFeedback(TEXT("Both students must file their flume readings with Mira first."));
        return;
    }
    UpdatePlaygroundPair();
    Player.ClientWaterfrontFeedback(State->Playground->Use(*Walker, Seat, bPulse, ExpectedRevision));
}

void ARiverlightSharedWaterfrontMode::Use(ARiverlightSharedWaterfrontController& Player, EWaterfrontTarget Target,
    bool bDepth, int32 ExpectedRevision)
{
    const int32 Seat = Player.Profile.Seat;
    auto* State = GetGameState<ARiverlightSharedWaterfrontState>();
    auto* Walker = Player.GetCharacter();
    if (!Seats.IsValidIndex(Seat) || Seats[Seat].Controller != &Player || !State || !State->IsDistrictReady() || !Walker)
    {
        return;
    }
    if (State->Earth.bDeparting)
    {
        return;
    }
    if (bDeck)
    {
        if (Target != EWaterfrontTarget::Workshop)
        {
            ChangeEarthSample(Player, bDepth, ExpectedRevision);
        }
        return;
    }
    auto& Entry = Seats[Seat];
    const TCHAR* Name = State->SeatName(Seat);
    if (Target == EWaterfrontTarget::None || Target != State->FindTarget(*Walker))
    {
        UE_LOG(LogRiverlightSharedWaterfront, Display, TEXT("Riverlight shared-waterfront event=denied seat=%s reason=range_or_floor"), Name);
        Player.ClientWaterfrontFeedback(Target == EWaterfrontTarget::Workshop
            ? TEXT("Stand beside the yellow workshop controls.")
            : TEXT("Move closer to Mira, Tavi, or the flume controls."));
        return;
    }
    if (Target == EWaterfrontTarget::Workshop)
    {
        if (!IsValid(Workshop) || State->GetWalker(Seat) != Walker)
        {
            return;
        }
        if (!BothHarborReadingsFiled())
        {
            Player.ClientWaterfrontFeedback(TEXT("Both seats must file both flume readings with Mira."));
            return;
        }
        Player.ClientWaterfrontFeedback(Workshop->UseSharedHarbor(*Walker, Seat, bDepth, ExpectedRevision));
        PublishHarbor(true);
        return;
    }
    if (Target == EWaterfrontTarget::Tavi)
    {
        const FString Greeting = Tavi->Greet(*Walker);
        if (State->Earth.bCollegeMorning && Player.Profile.bPairFiled)
        {
            Player.ClientWaterfrontFeedback(TEXT("Tavi: Back at the Academy, look for the PLAYGROUND / SOUTH COURT sign."));
        }
        else
        {
            Player.ClientWaterfrontFeedback(Greeting);
        }
        return;
    }
    if (Target == EWaterfrontTarget::Mira)
    {
        Mira->Greet(*Walker);
        if (!Entry.bBriefed)
        {
            Entry.bBriefed = true;
            SendProfile(Seat);
            UE_LOG(LogRiverlightSharedWaterfront, Display, TEXT("Riverlight shared-waterfront event=brief seat=%s"), Name);
            Player.ClientWaterfrontFeedback(TEXT("Mira: Watch both depths with your partner. Bring me your readings."));
        }
        else if (Player.Profile.IsFiled())
        {
            Player.ClientWaterfrontFeedback(State->Earth.bCollegeMorning && Player.Profile.bPairFiled
                ? TEXT("Mira: Both journals are filed. Find Tavi along the south promenade.")
                : TEXT("Mira: Your journal is complete. You can still run the flume."));
        }
        else if (Entry.ObservedDepths == BothDepths)
        {
            const double Shallow = Bench->GetShallowTravelSeconds();
            const double Deep = Bench->GetDeepTravelSeconds();
            auto* Journal = Entry.Journal.Get();
            const bool bSaved = RiverlightWaterfrontJournal::Record(*this, Entry.Slot, Journal, Shallow, Deep);
            if (bSaved)
            {
                Entry.Journal = Journal;
                SendProfile(Seat);
                const int32 Partner = 1 - Seat;
                if (State->Earth.bCollegeMorning && Seats[Partner].Controller)
                {
                    SendProfile(Partner);
                }
                PublishHarbor(true);
            }
            UE_LOG(LogRiverlightSharedWaterfront, Display,
                TEXT("Riverlight shared-waterfront event=%s seat=%s slot=%s shallow_s=%.6f deep_s=%.6f"),
                bSaved ? TEXT("filed") : TEXT("save_failed"), Name, *Entry.Slot, Shallow, Deep);
            Player.ClientWaterfrontFeedback(!bSaved ? TEXT("Mira: The journal could not save. Try again.")
                : State->Earth.bCollegeMorning ? (Player.Profile.bPairFiled
                    ? TEXT("Mira: Find Tavi on the south promenade, then help at the Academy Playground.")
                    : TEXT("Mira: Have your partner file here too. Then meet Tavi to the south."))
                : Workshop ? TEXT("Mira: Readings filed. The yellow controls are past the flume.")
                : TEXT("Mira: Both readings are now in your journal."));
        }
        else
        {
            UE_LOG(LogRiverlightSharedWaterfront, Display, TEXT("Riverlight shared-waterfront event=denied seat=%s reason=need_observations observed=%u"), Name, Entry.ObservedDepths);
            Player.ClientWaterfrontFeedback(TEXT("Mira: Stay at the flume until the crest crosses both gauges at each depth."));
        }
        return;
    }
    if (!Entry.bBriefed || ExpectedRevision != State->BenchRevision)
    {
        UE_LOG(LogRiverlightSharedWaterfront, Display, TEXT("Riverlight shared-waterfront event=denied seat=%s reason=%s"),
            Name, !Entry.bBriefed ? TEXT("need_brief") : TEXT("stale_bench"));
        Player.ClientWaterfrontFeedback(!Entry.bBriefed ? TEXT("Talk to Mira first.") : TEXT("The flume changed. Check the current setting and try again."));
        return;
    }
    const bool bMoving = Bench->IsPulseMoving();
    const uint8 Present = PlayersAtBench(*Bench);
    if (!bDepth && !bMoving && Present != BothSeats)
    {
        UE_LOG(LogRiverlightSharedWaterfront, Display, TEXT("Riverlight shared-waterfront event=denied seat=%s reason=need_partner seat_mask=%u"), Name, Present);
        Player.ClientWaterfrontFeedback(TEXT("Both players need Mira's briefing and a place by the controls."));
        return;
    }
    Player.ClientWaterfrontFeedback(bDepth ? Bench->ToggleDepth(*Walker) : Bench->LaunchPulse(*Walker));
    if (!bMoving)
    {
        ++State->BenchRevision;
        State->ForceNetUpdate();
        if (!bDepth && Bench->IsPulseMoving())
        {
            WatchingRun = Bench->GetRunNumber();
            WatchingSeats = Present;
        }
        UE_LOG(LogRiverlightSharedWaterfront, Display,
            TEXT("Riverlight shared-waterfront event=bench_action seat=%s action=%s revision=%d run=%d depth_index=%d seat_mask=%u"),
            Name, bDepth ? TEXT("depth") : TEXT("launch"), State->BenchRevision, Bench->GetRunNumber(), Bench->GetDepthIndex(), Present);
    }
}
