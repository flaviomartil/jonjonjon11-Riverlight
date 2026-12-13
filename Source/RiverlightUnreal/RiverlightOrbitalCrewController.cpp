#include "RiverlightOrbitalCrewController.h"

#include "RiverlightOrbitalCraft.h"
#include "RiverlightLunarTransfer.h"
#include "RiverlightEarthSurveyScene.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "RiverlightOrbitalConvoy.h"
#include "RiverlightOrbitalCrewMode.h"
#include "RiverlightOrbitalIntercept.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Math/RotationMatrix.h"
#include "Net/UnrealNetwork.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightOrbitalCrewClient, Log, All);

namespace
{
constexpr int32 OrbitalPilotSeat = 0;
constexpr int32 OrbitalSystemsSeat = 1;
constexpr uint8 OrbitalClimbBit = 1;
constexpr uint8 OrbitalDescentBit = 2;
constexpr uint8 OrbitalBrakeBit = 4;

enum : uint8
{
    OrbitalLaunchOrRecoverAction,
    OrbitalTrackAction,
    OrbitalPulseAction,
    OrbitalVoteResetAction,
    OrbitalSelectAction,
    OrbitalVoteReturnAction,
    OrbitalBoardOrExitAction
};
}

ARiverlightOrbitalCrewController::ARiverlightOrbitalCrewController()
{
    bAutoManageActiveCameraTarget = false;
}

void ARiverlightOrbitalCrewController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(ThisClass, Seat, COND_OwnerOnly);
}

void ARiverlightOrbitalCrewController::SetCrewSeat(int32 NewSeat)
{
    if (HasAuthority())
    {
        Seat = NewSeat;
        ForceNetUpdate();
    }
}

void ARiverlightOrbitalCrewController::SetupInputComponent()
{
    Super::SetupInputComponent();
    InputComponent->BindAxis(TEXT("Forward"), this, &ThisClass::SetForward);
    InputComponent->BindAxis(TEXT("Right"), this, &ThisClass::SetRight);
    InputComponent->BindAxis(TEXT("MouseX"), this, &ThisClass::SteerYaw);
    InputComponent->BindAxis(TEXT("MouseY"), this, &ThisClass::SteerPitch);
    InputComponent->BindAction(TEXT("Jump"), IE_Pressed, this, &ThisClass::ClimbOn);
    InputComponent->BindAction(TEXT("Jump"), IE_Released, this, &ThisClass::ClimbOff);
    InputComponent->BindAction(TEXT("FlightDescent"), IE_Pressed, this, &ThisClass::DescendOn);
    InputComponent->BindAction(TEXT("FlightDescent"), IE_Released, this, &ThisClass::DescendOff);
    InputComponent->BindAction(TEXT("FlightBrake"), IE_Pressed, this, &ThisClass::BrakeOn);
    InputComponent->BindAction(TEXT("FlightBrake"), IE_Released, this, &ThisClass::BrakeOff);
    InputComponent->BindAction(TEXT("FlightToggle"), IE_Pressed, this, &ThisClass::LaunchOrRecover);
    InputComponent->BindAction(TEXT("ChargeOut"), IE_Pressed, this, &ThisClass::Track);
    InputComponent->BindAction(TEXT("ChargeIn"), IE_Pressed, this, &ThisClass::SelectContact);
    InputComponent->BindAction(TEXT("DojoJab"), IE_Pressed, this, &ThisClass::Fire);
    InputComponent->BindAction(TEXT("Reset"), IE_Pressed, this, &ThisClass::VoteReset);
    InputComponent->BindAction(TEXT("BoardAircraft"), IE_Pressed, this, &ThisClass::BoardOrExit);
    InputComponent->BindAction(TEXT("TravelEarthSurvey"), IE_Pressed, this, &ThisClass::VoteReturn);
}

void ARiverlightOrbitalCrewController::FlushPressedKeys()
{
    Super::FlushPressedKeys();
    Axes = FVector2f::ZeroVector;
    Holds = 0;
    NextAxes = 0.0;
}

void ARiverlightOrbitalCrewController::SetForward(float Value)
{
    if (auto* Walker = GetCharacter())
    {
        Walker->AddMovementInput(FRotator(0, GetControlRotation().Yaw, 0).Vector(), Value);
    }
    else
    {
        Axes.X = Value;
    }
}

void ARiverlightOrbitalCrewController::SetRight(float Value)
{
    if (auto* Walker = GetCharacter())
    {
        Walker->AddMovementInput(FRotator(0, GetControlRotation().Yaw + 90, 0).Vector(), Value);
    }
    else
    {
        Axes.Y = Value;
    }
}
void ARiverlightOrbitalCrewController::SteerYaw(float Value)
{
    if (GetCharacter()) { AddYawInput(Value * 0.13f); }
    else if (bHadPilotControls)
    {
        AimYaw = FRotator::NormalizeAxis(AimYaw + Value * 0.13f);
    }
}
void ARiverlightOrbitalCrewController::SteerPitch(float Value)
{
    if (GetCharacter()) { AddPitchInput(Value * 0.12f); }
    else if (bHadPilotControls)
    {
        AimPitch = FMath::Clamp(AimPitch - Value * 0.13f, -55.f, 55.f);
    }
}
void ARiverlightOrbitalCrewController::ClimbOn()
{
    if (auto* Walker = GetCharacter()) { Walker->Jump(); }
    else { Holds |= OrbitalClimbBit; }
}
void ARiverlightOrbitalCrewController::ClimbOff()
{
    if (auto* Walker = GetCharacter()) { Walker->StopJumping(); }
    Holds &= ~OrbitalClimbBit;
}
void ARiverlightOrbitalCrewController::DescendOn() { Holds |= OrbitalDescentBit; }
void ARiverlightOrbitalCrewController::DescendOff() { Holds &= ~OrbitalDescentBit; }
void ARiverlightOrbitalCrewController::BrakeOn() { Holds |= OrbitalBrakeBit; }
void ARiverlightOrbitalCrewController::BrakeOff() { Holds &= ~OrbitalBrakeBit; }
void ARiverlightOrbitalCrewController::LaunchOrRecover() { SendAction(OrbitalLaunchOrRecoverAction); }
void ARiverlightOrbitalCrewController::Track() { SendAction(OrbitalTrackAction); }
void ARiverlightOrbitalCrewController::SelectContact() { SendAction(OrbitalSelectAction); }
void ARiverlightOrbitalCrewController::Fire() { SendAction(OrbitalPulseAction); }
void ARiverlightOrbitalCrewController::VoteReset() { SendAction(OrbitalVoteResetAction); }
void ARiverlightOrbitalCrewController::BoardOrExit()
{
    if (const auto* State = GetWorld()->GetGameState<ARiverlightOrbitalCrewState>(); State && State->GetCrewFrame().IsLunar())
    {
        SendAction(OrbitalBoardOrExitAction);
    }
}

void ARiverlightOrbitalCrewController::VoteReturn()
{
    if (const auto* State = GetWorld()->GetGameState<ARiverlightOrbitalCrewState>();
        State && State->GetCrewFrame().SharedSession.IsValid())
    {
        SendAction(OrbitalVoteReturnAction);
    }
}

void ARiverlightOrbitalCrewController::SendAction(uint8 Action)
{
    if ((Seat == OrbitalPilotSeat || Seat == OrbitalSystemsSeat) && IsLocalController())
    {
        if (const auto* State = GetWorld()->GetGameState<ARiverlightOrbitalCrewState>())
        {
            ServerCrewAction(Action, State->GetCrewFrame().Sortie, State->GetCrewFrame().AxesEpoch);
        }
    }
}

void ARiverlightOrbitalCrewController::ServerCrewAxes_Implementation(float Forward, float Right, uint8 HoldMask,
    float Yaw, float Pitch, int32 ExpectedAxesEpoch, int32 Serial)
{
    if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightOrbitalCrewMode>())
    {
        Mode->ReceiveAxes(*this, Forward, Right, HoldMask, Yaw, Pitch, ExpectedAxesEpoch, Serial);
    }
}

void ARiverlightOrbitalCrewController::ServerCrewAction_Implementation(uint8 Action, int32 ExpectedSortie, int32 ExpectedEpoch)
{
    if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightOrbitalCrewMode>())
    {
        Mode->ReceiveAction(*this, Action, ExpectedSortie, ExpectedEpoch);
    }
}

void ARiverlightOrbitalCrewController::ClientCrewFeedback_Implementation(const FString& Message)
{
    Feedback = Message;
    FeedbackUntil = GetWorld()->GetTimeSeconds() + 2.6;
}

FString ARiverlightOrbitalCrewController::GetCrewFeedback() const
{
    return GetWorld()->GetTimeSeconds() < FeedbackUntil ? Feedback : FString();
}

void ARiverlightOrbitalCrewController::PlayerTick(float DeltaSeconds)
{
    Super::PlayerTick(DeltaSeconds);
    if (!IsLocalController() || (Seat != OrbitalPilotSeat && Seat != OrbitalSystemsSeat))
    {
        return;
    }
    const auto* State = GetWorld()->GetGameState<ARiverlightOrbitalCrewState>();
    if (!State || !State->GetCraft() || (!State->GetMission() && !State->GetCrewFrame().IsLunar()))
    {
        return;
    }
    const auto& Frame = State->GetCrewFrame();
    if (Frame.bLargeBody && !State->GetMission()->IsLargeBody())
    {
        return;
    }
    const bool bPawnChanged = LastWalkPawn.Get() != GetPawn() || (LastWalkPawn.IsStale() && !GetPawn());
    LastWalkPawn = GetPawn();
    const bool bPilotControls = Seat == OrbitalPilotSeat && Frame.Phase == EOrbitalCrewPhase::Flight
        && (!Frame.IsLunar() || (!Frame.IsLunarCruise() && Frame.LunarSeats == 3 && !GetPawn()));
    if (bPilotControls != bHadPilotControls || Frame.AxesEpoch != LastAxesEpoch || bPawnChanged)
    {
        FlushPressedKeys();
        const FRotator Heading = State->GetCraft()->GetActorRotation();
        AimYaw = Heading.Yaw;
        AimPitch = Heading.Pitch;
        bHadPilotControls = bPilotControls;
        LastAxesEpoch = Frame.AxesEpoch;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (bPilotControls && Now >= NextAxes)
    {
        ServerCrewAxes(Axes.X, Axes.Y, Holds, AimYaw, AimPitch, Frame.AxesEpoch, ++InputSerial);
        NextAxes = Now + 0.050;
    }
    UpdateCrewCamera(*State, DeltaSeconds);
    if (!Frame.IsLunar())
    {
        ObserveCrew(*State, Now);
    }
    else if (Frame.Revision != LastRevision || bPawnChanged)
    {
        LastRevision = Frame.Revision;
        const auto* Walker = GetCharacter();
        const double Gravity = Walker ? -Walker->GetCharacterMovement()->GetGravityZ() * 0.01 : 0.0;
        const FVector Position = Walker ? Walker->GetActorLocation() : State->GetCraft()->GetActorLocation();
        UE_LOG(LogRiverlightOrbitalCrewClient, Display,
            TEXT("Riverlight orbital_crew event=lunar_local_view seat=%d stage=%s revision=%d aboard=%u samples=%u own_pawn=%d gravity_mps2=%.6f x_cm=%.2f y_cm=%.2f z_cm=%.2f"),
            Seat, *UEnum::GetValueAsString(Frame.LunarStage), Frame.Revision, Frame.LunarSeats, Frame.LunarSamples,
            Walker != nullptr, Gravity, Position.X, Position.Y, Position.Z);
    }
}

void ARiverlightOrbitalCrewController::UpdateCrewCamera(const ARiverlightOrbitalCrewState& State, float DeltaSeconds)
{
    auto* Craft = State.GetCraft();
    const auto& Frame = State.GetCrewFrame();
    if (Frame.IsLunar() && GetCharacter())
    {
        if (GetViewTarget() != GetCharacter()) { SetViewTarget(GetCharacter()); }
        CameraEpoch = INDEX_NONE;
        return;
    }
    const bool bEarthApproach = Frame.LunarStage == ELunarCrewStage::EarthApproach;
    if (Seat == OrbitalPilotSeat && !bEarthApproach)
    {
        if (GetViewTarget() != Craft)
        {
            SetViewTarget(Craft);
        }
        return;
    }
    if (!SystemsCamera)
    {
        SystemsCamera = GetWorld()->SpawnActor<ACameraActor>();
        if (!SystemsCamera)
        {
            return;
        }
        SystemsCamera->GetCameraComponent()->SetFieldOfView(Frame.bLargeBody ? 75.f : 67.f);
    }
    const FVector Nose = Craft->GetActorForwardVector();
    FVector Position = Craft->GetActorLocation() - Nose * 1120.0 + Craft->GetActorRightVector() * 470.0
        + FVector::UpVector * 415.0;
    FVector Sight = Craft->GetActorLocation() + Nose * 2580.0 + FVector::UpVector * 195.0;
    if (const auto* Convoy = State.GetConvoy(); Convoy && Frame.SafeMask == 7 && Frame.Phase == EOrbitalCrewPhase::Flight)
    {
        Sight = Convoy->GetLeadPosition();
        Position = Sight + FVector(1240.0, -1320.0, 720.0);
    }
    else if (const auto* Mission = State.GetMission(); Frame.bLargeBody && Frame.bTracked && Mission && Mission->HasLiveTarget())
    {
        // Keep the hull in frame while it is ahead. The view returns forward as the hull passes.
        const FVector Track = (Mission->GetTargetPosition() - Craft->GetActorLocation()).GetSafeNormal();
        const double ForwardAlignment = FVector::DotProduct(Nose, Track);
        const double TrackWeight = 0.85 * FMath::SmoothStep(0.08, 0.55, ForwardAlignment);
        const FVector SightDirection = FMath::Lerp(Nose, Track, TrackWeight).GetSafeNormal();
        Sight = Craft->GetActorLocation() + SightDirection * 2580.0 + FVector::UpVector * 195.0;
    }
    if (bEarthApproach)
    {
        const FVector TowardDeck = (RiverlightEarthSurveyScene::CraftBerth - Craft->GetActorLocation()).GetSafeNormal();
        Position = Craft->GetActorLocation() - TowardDeck * 915.0 + FVector(0, Seat == 0 ? -300 : 380, 405);
        Sight = Craft->GetActorLocation() + TowardDeck * 2500.0;
    }
    // Craft movement and the crew frame replicate independently on approach.
    constexpr double LunarCameraJumpCm = 4000.0;
    const bool bLunarTargetJump = Frame.IsLunar()
        && FVector::DistSquared(Position, LastCrewCameraTarget) > FMath::Square(LunarCameraJumpCm);
    LastCrewCameraTarget = Position;
    if (Frame.IsLunar())
    {
        FHitResult Hit;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(LunarCrewCamera), false, Craft);
        if (GetWorld()->SweepSingleByChannel(Hit, Craft->GetActorLocation(), Position, FQuat::Identity, ECC_Camera,
            FCollisionShape::MakeSphere(18), Query))
        {
            Position = Hit.Location;
        }
    }
    const FRotator Rotation = (Sight - Position).Rotation();
    if (GetViewTarget() != SystemsCamera || (Frame.IsLunar() && (CameraEpoch != Frame.AxesEpoch || bLunarTargetJump)))
    {
        SystemsCamera->SetActorLocationAndRotation(Position, Rotation);
        CameraEpoch = Frame.AxesEpoch;
        SetViewTarget(SystemsCamera);
    }
    else
    {
        SystemsCamera->SetActorLocationAndRotation(
            FMath::VInterpTo(SystemsCamera->GetActorLocation(), Position, DeltaSeconds, 12.f),
            FMath::RInterpTo(SystemsCamera->GetActorRotation(), Rotation, DeltaSeconds, 10.f));
    }
}

void ARiverlightOrbitalCrewController::ObserveCrew(const ARiverlightOrbitalCrewState& State, double Now)
{
    const auto& Frame = State.GetCrewFrame();
    const TCHAR* SeatLabel = ARiverlightOrbitalCrewState::SeatName(Seat);
    const TCHAR* Phase = ARiverlightOrbitalCrewState::PhaseName(Frame.Phase);
    if (!bReadyLogged && GetViewTarget() && GetViewTarget() != this)
    {
        bReadyLogged = true;
        UE_LOG(LogRiverlightOrbitalCrewClient, Display, TEXT("Riverlight orbital_crew event=client_ready seat=%s"), SeatLabel);
    }
    const auto* Mission = State.GetMission();
    if (Frame.Revision != LastRevision)
    {
        LastRevision = Frame.Revision;
        FString Objective;
        if (Frame.bConvoy)
        {
            Objective = FString::Printf(TEXT(" scenario=convoy selected=%u tracked_mask=%u safe_mask=%u breach_mask=%u escorted=%u"),
                Frame.Selected, Frame.TrackedMask, Frame.SafeMask, Frame.BreachMask, Frame.Escorted);
        }
        else if (Frame.bLargeBody)
        {
            Objective = FString::Printf(TEXT(" scenario=large_body body_radius_m=%.3f required_rim_m=%.3f deflection_contacts=%d"),
                Mission->GetTargetRadiusM(), Mission->GetProtectedRadiusM(), Frame.DeflectionContacts);
            if (Frame.bCleared || Frame.bFailed)
            {
                Objective += FString::Printf(TEXT(" rim_clearance_m=%.5f"), Frame.RimClearanceM);
            }
        }
        const FString Shared = Frame.SharedSession.IsValid() ? FString::Printf(
            TEXT(" shared_session=%s shared_leg=%d return_votes=%u returning=%d"),
            *Frame.SharedSession.ToString(EGuidFormats::Digits), Frame.SharedLeg, Frame.ReturnVotes, Frame.bReturning) : FString();
        UE_LOG(LogRiverlightOrbitalCrewClient, Display,
            TEXT("Riverlight orbital_crew event=local_view seat=%s sortie=%d revision=%d phase=%s seat_mask=%d tracked=%d cleared=%d failed=%d clearance_m=%.5f%s%s"),
            SeatLabel, Frame.Sortie, Frame.Revision, Phase, Frame.SeatMask, Frame.bTracked, Frame.bCleared, Frame.bFailed,
            Frame.ClearanceM, *Objective, *Shared);
    }
    uint8 VisiblePulses = 0;
    for (int32 Index = 0; Index < State.GetContactCount(); ++Index)
    {
        FVector Position;
        if (const auto* Contact = State.GetContact(Index); Contact && Contact->GetPulsePosition(Position))
        {
            VisiblePulses |= static_cast<uint8>(1u << Index);
        }
    }
    if (Now >= NextObserve || LastVisiblePulses != VisiblePulses)
    {
        NextObserve = Now + 0.25;
        LastVisiblePulses = VisiblePulses;
        const FVector Craft = State.GetCraft()->GetActorLocation();
        const FVector Target = Mission->GetTargetPosition();
        const double ServerTime = State.GetServerWorldTimeSeconds();
        FString LargeBody;
        if (Frame.bLargeBody)
        {
            LargeBody = FString::Printf(TEXT(" scenario=large_body deflection_contacts=%d"), Mission->GetDeflectionContactCount());
            if (Mission->IsActiveSortie() && !Frame.bCleared && !Frame.bFailed)
            {
                LargeBody += FString::Printf(TEXT(" projected_rim_m=%.5f"), Mission->GetProjectedRimClearanceM());
            }
        }
        UE_LOG(LogRiverlightOrbitalCrewClient, Display,
            TEXT("Riverlight orbital_crew event=local_pose seat=%s sortie=%d revision=%d phase=%s server_s=%.4f craft_x_cm=%.3f craft_y_cm=%.3f craft_z_cm=%.3f target_x_cm=%.3f target_y_cm=%.3f target_z_cm=%.3f pulse_visible=%d mission_active=%d%s"),
            SeatLabel, Frame.Sortie, Frame.Revision, Phase, ServerTime, Craft.X, Craft.Y, Craft.Z,
            Target.X, Target.Y, Target.Z, (VisiblePulses & (1u << Frame.Selected)) != 0, Mission->IsActiveSortie(), *LargeBody);
        if (Frame.bConvoy && Frame.Phase != EOrbitalCrewPhase::Waiting)
        {
            for (int32 Index = 0; Index < State.GetContactCount(); ++Index)
            {
                if (const auto* Contact = State.GetContact(Index))
                {
                    const FVector Position = Contact->GetTargetPosition();
                    UE_LOG(LogRiverlightOrbitalCrewClient, Display,
                        TEXT("Riverlight orbital_crew event=local_contact seat=%s sortie=%d contact=%d server_s=%.4f target_x_cm=%.3f target_y_cm=%.3f target_z_cm=%.3f pulse_visible=%d active=%d"),
                        SeatLabel, Frame.Sortie, Index, ServerTime, Position.X, Position.Y, Position.Z,
                        (VisiblePulses & (1u << Index)) != 0, Contact->IsActiveSortie());
                }
            }
            if (const auto* Convoy = State.GetConvoy())
            {
                const FVector Lead = Convoy->GetLeadPosition();
                UE_LOG(LogRiverlightOrbitalCrewClient, Display,
                    TEXT("Riverlight orbital_crew event=local_convoy seat=%s sortie=%d server_s=%.4f lead_x_cm=%.3f lead_y_cm=%.3f lead_z_cm=%.3f escorted=%u"),
                    SeatLabel, Frame.Sortie, ServerTime, Lead.X, Lead.Y, Lead.Z, Frame.Escorted);
            }
        }
    }
}

void ARiverlightOrbitalCrewHUD::DrawHUD()
{
    Super::DrawHUD();
    const auto* Player = Cast<ARiverlightOrbitalCrewController>(GetOwningPlayerController());
    const auto* State = GetWorld()->GetGameState<ARiverlightOrbitalCrewState>();
    if (!Canvas || !Player || !State || !State->GetCraft() || (!State->GetMission() && !State->GetCrewFrame().IsLunar()) || Player->GetCrewSeat() < 0)
    {
        return;
    }

    const auto& Frame = State->GetCrewFrame();
    const auto* Craft = State->GetCraft();
    const auto* Mission = State->GetMission();
    if (Frame.bLargeBody && !Mission->IsLargeBody())
    {
        return;
    }
    const bool bPilot = Player->GetCrewSeat() == OrbitalPilotSeat;
    const bool bSharedDefense = Frame.SharedSession.IsValid();
    const float Scale = Canvas->SizeY / 720.f;
    const float X = 21.f * Scale;
    const float TextX = X + 13.f * Scale;
    const float Width = FMath::Min(545.f * Scale, Canvas->SizeX - 2.f * X);
    const FLinearColor Ink(0.016f, 0.037f, 0.056f, 0.92f);
    const FLinearColor White(0.93f, 0.98f, 1.f);
    const FLinearColor Cyan(0.47f, 0.94f, 1.f);
    const FLinearColor Amber(1.f, 0.76f, 0.36f);
    const FLinearColor Alert(1.f, 0.48f, 0.34f);
    UFont* Font = GEngine->GetLargeFont();
    DrawRect(Ink, X, X, Width, 119.f * Scale);
    DrawRect(bPilot ? Cyan : Amber, X, X, 4.f * Scale, 119.f * Scale);
    if (Frame.IsLunar())
    {
        DrawText(FString::Printf(TEXT("Lunar Survey  /  %s"), bPilot ? TEXT("Pilot / Mooring") : TEXT("Systems / Beacon")),
            White, TextX, X + 9 * Scale, Font, Scale);
        FString Prompt;
        FString Detail;
        const uint8 SeatBit = 1 << Player->GetCrewSeat();
        switch (Frame.LunarStage)
        {
        case ELunarCrewStage::Outbound:
        case ELunarCrewStage::Inbound:
        {
            const bool bToMoon = Frame.LunarStage == ELunarCrewStage::Outbound;
            const auto Reading = RiverlightLunarTransfer::Sample(Frame.GetLunarPlaySeconds(State->GetServerWorldTimeSeconds())
                * RiverlightLunarTransfer::ModelSecondsPerPlaySecond, bToMoon);
            Prompt = FString::Printf(TEXT("%s transfer  |  %.0f km left  |  %.2f km/s"),
                bToMoon ? TEXT("Moon") : TEXT("Earth"), Reading.RemainingKm, Reading.SpeedKmS);
            Detail = FString::Printf(TEXT("Earth %.0f km  |  Moon %.0f km  |  Time scale 2400x"), Reading.EarthCenterKm, Reading.MoonCenterKm);
            if (Frame.bLunarArrivalBlocked) { Detail = TEXT("Approach obstructed. Holding in the transfer frame."); }
            break;
        }
        case ELunarCrewStage::MoonApproach:
        case ELunarCrewStage::EarthApproach:
            Prompt = bPilot ? TEXT("G  Start swept docking") : TEXT("Pilot uses G to dock");
            Detail = Craft->GetFlightStatus();
            break;
        case ELunarCrewStage::MoonSurface:
        case ELunarCrewStage::EarthSurface:
            if (Frame.LunarSeats & SeatBit) { Prompt = TEXT("B  Step out into your berth lane"); }
            else if (Frame.LunarStage == ELunarCrewStage::EarthSurface)
            {
                Prompt = Frame.bReturning ? TEXT("Returning to the shared Earth Survey deck") : TEXT("Stay grounded in your berth lane");
            }
            else if (Frame.LunarSamples & SeatBit) { Prompt = TEXT("Return to your berth lane  |  B  Reboard after both readings"); }
            else { Prompt = TEXT("Walk to the amber pad  |  E  Sample gravity while grounded"); }
            Detail = FString::Printf(TEXT("Gravity readings  |  Pilot %s  |  Systems %s"), Frame.LunarSamples & 1 ? TEXT("filed") : TEXT("pending"),
                Frame.LunarSamples & 2 ? TEXT("filed") : TEXT("pending"));
            break;
        default:
            Prompt = Craft->IsDocked() ? (bPilot ? TEXT("G  Launch") : TEXT("Pilot uses G to launch"))
                : TEXT("Fly 12 m clear on heading 000  |  Ctrl brake  |  O/O approve");
            Detail = FString::Printf(TEXT("Range %.1f m  |  Speed %.1f m/s  |  Pilot %s  |  Systems %s"),
                FVector::Dist(Craft->GetActorLocation(), Craft->GetBerth().GetLocation()) * 0.01, Craft->GetSpeedMps(),
                Frame.ReturnVotes & 1 ? TEXT("ready") : TEXT("waiting"), Frame.ReturnVotes & 2 ? TEXT("ready") : TEXT("waiting"));
            break;
        }
        if (Frame.SeatMask != 3) { Prompt = TEXT("Flight held. Waiting for the returning crew member."); }
        DrawText(Prompt, Cyan, TextX, X + 35 * Scale, Font, 0.82f * Scale);
        DrawText(Detail, Amber, TextX, X + 59 * Scale, Font, 0.82f * Scale);
        DrawText(Player->GetCrewFeedback(), White, TextX, X + 84 * Scale, Font, 0.78f * Scale);
        return;
    }
    const TCHAR* Activity = Frame.bLargeBody ? TEXT("Large Body Diversion") : Frame.bConvoy ? TEXT("Convoy Guard") : TEXT("Kestrel");
    const FString Title = FString::Printf(TEXT("%s  /  %s"), Activity, ARiverlightOrbitalCrewState::SeatName(Player->GetCrewSeat()));
    DrawText(Title, White, TextX, X + 9.f * Scale, Font, 1.52f * Scale);
    const FString Briefing = Frame.bLargeBody
        ? FString::Printf(TEXT("%.0f m diameter   |   400 km reference   |   Sortie %d"), 2.0 * Mission->GetTargetRadiusM(), Frame.Sortie)
        : FString::Printf(TEXT("400 km reference   |   Sortie %d   |   %s"), Frame.Sortie,
            ARiverlightOrbitalCrewState::PhaseName(Frame.Phase));
    DrawText(Briefing, Cyan, TextX, X + 51.f * Scale, Font, 1.05f * Scale);
    DrawText(FString::Printf(TEXT("Pilot %s  /  Systems %s"), (Frame.SeatMask & 1) != 0 ? TEXT("ready") : TEXT("away"),
        (Frame.SeatMask & 2) != 0 ? TEXT("ready") : TEXT("away")), White, TextX, X + 84.f * Scale, Font, 1.03f * Scale);

    const FString Feedback = Player->GetCrewFeedback();
    const float Bottom = Canvas->SizeY - 117.f * Scale;
    const float ControlWidth = FMath::Min(692.f * Scale, Canvas->SizeX - 2.f * X);
    DrawRect(Ink, X, Bottom, ControlWidth, 95.f * Scale);
    DrawRect(bPilot ? Cyan : Amber, X, Bottom, 4.f * Scale, 95.f * Scale);
    const TCHAR* Controls = Frame.Phase == EOrbitalCrewPhase::Review
        ? (bSharedDefense ? TEXT("O  Vote to return to the Academy    R  Vote for another sortie") : TEXT("R  Vote for another sortie"))
        : bPilot ? TEXT("WASD  Thrust   Mouse  Steer   Space/C  Vertical   Ctrl  Brake   G  Launch/recover")
        : Frame.bConvoy ? TEXT("Q  Select formation   E  Track selected   J  Deflect in range")
        : Frame.bLargeBody ? TEXT("E  Track large body   J  Pulse when tracked and in range")
        : TEXT("E  Track debris   J  Deflect when tracked and in range");
    DrawText(Controls, White, TextX, Bottom + 8.f * Scale, Font, 1.04f * Scale);

    FString Status;
    if (Frame.Phase == EOrbitalCrewPhase::Review)
    {
        if (bSharedDefense && !Frame.bCleared && !Frame.bFailed)
        {
            Status = TEXT("Sortie canceled. Kestrel docked.");
        }
        else if (Frame.bConvoy)
        {
            Status = FString::Printf(TEXT("%s  |  %u / 3 shuttles through  |  Min. clearance %.2f m"),
                Frame.bCleared ? TEXT("Convoy arrived") : TEXT("Convoy held safely"), Frame.Escorted, Frame.ClearanceM);
        }
        else if (Frame.bLargeBody && (Frame.bCleared || Frame.bFailed))
        {
            const TCHAR* Outcome = Frame.bCleared ? TEXT("Corridor clear") : TEXT("Corridor breached");
            const int32 RetryVotes = int32((Frame.ResetVotes & 1) != 0) + int32((Frame.ResetVotes & 2) != 0);
            if (bSharedDefense)
            {
                const int32 ReturnVotes = int32((Frame.ReturnVotes & 1) != 0) + int32((Frame.ReturnVotes & 2) != 0);
                Status = Frame.bReturning ? TEXT("Returning to the Academy.") : FString::Printf(
                    TEXT("%s   |   Return %d/2   |   Retry %d/2"), Outcome, ReturnVotes, RetryVotes);
            }
            else
            {
                Status = FString::Printf(TEXT("%s   |   Reset votes %d/2"), Outcome, RetryVotes);
            }
        }
        else if (Frame.bCleared || Frame.bFailed)
        {
            Status = FString::Printf(TEXT("%s  |  Clearance %.2f m  |  Votes %d/2"),
                Frame.bCleared ? TEXT("Corridor clear") : TEXT("Corridor breached"), Frame.ClearanceM,
                int32((Frame.ResetVotes & 1) != 0) + int32((Frame.ResetVotes & 2) != 0));
        }
        else
        {
            Status = TEXT("Craft recovered before corridor crossing.");
        }
    }
    else if (Frame.Phase == EOrbitalCrewPhase::Paused)
    {
        Status = TEXT("Sortie paused. Rejoin the missing seat to resume.");
    }
    else if (const auto* Convoy = State->GetConvoy(); Convoy && (Frame.SafeMask == 7 || Frame.bFailed))
    {
        Status = Convoy->GetEscortStatus();
    }
    else if (Mission->IsActiveSortie())
    {
        Status = Mission->GetStatus();
    }
    else if (Frame.bLargeBody)
    {
        Status = Frame.SeatMask != 3 ? TEXT("Incoming body detected. Waiting for both crew seats.")
            : bPilot ? TEXT("Incoming body detected. Launch and close the range.")
            : TEXT("Incoming body detected. Track it once the Pilot launches.");
    }
    else
    {
        Status = Frame.SeatMask == 3 ? TEXT("Crew aboard. Pilot can launch.") : TEXT("Waiting for both crew seats.");
    }
    DrawText(Status, Frame.bFailed ? Alert : Frame.bCleared ? Cyan : Amber, TextX, Bottom + 35.f * Scale, Font, 1.06f * Scale);
    FString Readout;
    FLinearColor ReadoutColor = Cyan;
    if (bSharedDefense && Frame.Phase == EOrbitalCrewPhase::Review
        && (!Frame.bLargeBody || (!Frame.bCleared && !Frame.bFailed)))
    {
        const int32 ReturnCount = int32((Frame.ReturnVotes & 1) != 0) + int32((Frame.ReturnVotes & 2) != 0);
        const int32 RetryCount = int32((Frame.ResetVotes & 1) != 0) + int32((Frame.ResetVotes & 2) != 0);
        Readout = Frame.bReturning ? TEXT("Returning to the Academy.") : FString::Printf(
            TEXT("Return %d/2  |  Retry %d/2  |  %s"), ReturnCount, RetryCount,
            Frame.bCleared ? TEXT("Returning files both journals") : TEXT("No sortie credit"));
    }
    else if (Frame.bLargeBody)
    {
        const double Required = Mission->GetProtectedRadiusM();
        const bool bCrossed = Frame.bCleared || Frame.bFailed;
        if (bCrossed || Mission->IsActiveSortie())
        {
            const double Rim = bCrossed ? Frame.RimClearanceM : Mission->GetProjectedRimClearanceM();
            const int32 Contacts = bCrossed ? Frame.DeflectionContacts : Mission->GetDeflectionContactCount();
            Readout = FString::Printf(TEXT("%s rim %.1f m   |   Need %.1f m   |   Pulse hits %d"),
                bCrossed ? TEXT("Measured") : TEXT("Projected"), Rim, Required, Contacts);
            if (bPilot && Frame.Phase == EOrbitalCrewPhase::Flight)
            {
                Readout += FString::Printf(TEXT("   |   %.1f m/s ship"), Craft->GetSpeedMps());
            }
            ReadoutColor = Frame.bFailed ? Alert : Rim >= Required ? Cyan : Amber;
        }
        else
        {
            Readout = FString::Printf(TEXT("Keep the object's rim at least %.1f m from corridor center."), Required);
        }
    }
    else if (Frame.bConvoy)
    {
        Readout = FString::Printf(TEXT("%.1f m/s relative  |  %s %s  |  %u / 3 escorted"), Craft->GetSpeedMps(),
            ARiverlightOrbitalCrewState::ContactName(Frame.Selected), Frame.bTracked ? TEXT("tracked") : TEXT("selected"), Frame.Escorted);
    }
    else
    {
        Readout = FString::Printf(TEXT("%.1f m/s relative  |  %s"), Craft->GetSpeedMps(),
            Frame.bTracked ? TEXT("Systems tracked debris") : TEXT("Track open"));
    }
    DrawText(Frame.bLargeBody || Feedback.IsEmpty() ? Readout : Feedback, ReadoutColor, TextX, Bottom + 66.f * Scale, Font, 0.99f * Scale);
    if (Frame.bLargeBody && !Feedback.IsEmpty())
    {
        const float FeedbackTop = Bottom - 34.f * Scale;
        DrawRect(Ink, X, FeedbackTop, ControlWidth, 29.f * Scale);
        DrawText(Feedback, White, TextX, FeedbackTop + 4.f * Scale, Font, 0.99f * Scale);
    }

    if (Frame.bConvoy)
    {
        const float PanelWidth = 263.f * Scale;
        const float PanelX = Canvas->SizeX - PanelWidth - X;
        DrawRect(Ink, PanelX, X, PanelWidth, 154.f * Scale);
        DrawText(TEXT("Incoming formations"), White, PanelX + 12.f * Scale, X + 8.f * Scale, Font, 1.12f * Scale);
        for (int32 Index = 0; Index < State->GetContactCount(); ++Index)
        {
            const float Y = X + (39.f + 28.f * Index) * Scale;
            const uint8 Mask = static_cast<uint8>(1u << Index);
            const auto* Contact = State->GetContact(Index);
            const bool bSafe = (Frame.SafeMask & Mask) != 0;
            const bool bBreach = (Frame.BreachMask & Mask) != 0;
            const double Eta = Contact ? Contact->GetCrossingETA() : -1.0;
            const FString Detail = bSafe ? TEXT("Clear") : bBreach ? TEXT("Breach")
                : Contact && Contact->WasDeflected() ? TEXT("Deflected")
                : Eta >= 0.0 ? FString::Printf(TEXT("%.1f s"), Eta) : TEXT("Awaiting launch");
            if (Index == Frame.Selected)
            {
                DrawRect(Amber, PanelX, Y, 3.f * Scale, 20.f * Scale);
            }
            DrawText(FString::Printf(TEXT("%s   %s"), ARiverlightOrbitalCrewState::ContactName(Index), *Detail),
                bBreach ? Alert : bSafe ? Cyan : White, PanelX + 12.f * Scale, Y, Font, 1.0f * Scale);
        }
        DrawText(FString::Printf(TEXT("Convoy   %u / 3 through"), Frame.Escorted), Cyan,
            PanelX + 12.f * Scale, X + 128.f * Scale, Font, 1.05f * Scale);
    }

    if (Frame.bTracked && Mission->HasLiveTarget())
    {
        const FVector Center = Mission->GetTargetPosition();
        const FVector Screen = Project(Center);
        if (Screen.Z > 0.0 && Screen.X > 24 && Screen.Y > 24 && Screen.X < Canvas->SizeX - 24 && Screen.Y < Canvas->SizeY - 24)
        {
            const auto Color = Frame.bCleared ? Cyan : Frame.bLargeBody && Frame.bFailed ? Alert : Amber;
            if (Frame.bLargeBody)
            {
                FVector CameraLocation;
                FRotator CameraRotation;
                Player->GetPlayerViewPoint(CameraLocation, CameraRotation);
                const FVector Right = FRotationMatrix(CameraRotation).GetUnitAxis(EAxis::Y);
                const FVector Edge = Project(Center + Right * (Mission->GetTargetRadiusM() * 100.0));
                const float Radius = static_cast<float>(FMath::Abs(Edge.X - Screen.X)) + 8.f * Scale;
                const float CornerLength = 18.f * Scale;
                for (const float Side : {-1.f, 1.f})
                {
                    for (const float Vertical : {-1.f, 1.f})
                    {
                        const float CornerX = static_cast<float>(Screen.X) + Side * Radius;
                        const float CornerY = static_cast<float>(Screen.Y) + Vertical * Radius;
                        if (CornerX > X && CornerX < Canvas->SizeX - X && CornerY > X && CornerY < Canvas->SizeY - X)
                        {
                            DrawLine(CornerX, CornerY, CornerX - Side * CornerLength, CornerY, Color, 2.f * Scale);
                            DrawLine(CornerX, CornerY, CornerX, CornerY - Vertical * CornerLength, Color, 2.f * Scale);
                        }
                    }
                }
            }
            else
            {
                const float MarkSize = (bPilot ? 16.f : 24.f) * Scale;
                for (const float Side : {-1.f, 1.f})
                {
                    const float SideX = Screen.X + Side * MarkSize;
                    DrawLine(SideX, Screen.Y - MarkSize, SideX, Screen.Y + MarkSize, Color, 2.f * Scale);
                    DrawLine(SideX, Screen.Y - MarkSize, SideX - Side * MarkSize * 0.35f, Screen.Y - MarkSize, Color, 2.f * Scale);
                    DrawLine(SideX, Screen.Y + MarkSize, SideX - Side * MarkSize * 0.35f, Screen.Y + MarkSize, Color, 2.f * Scale);
                }
            }
        }
    }
}
