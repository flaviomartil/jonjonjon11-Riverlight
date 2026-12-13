#include "RiverlightSparringView.h"

#include "RiverlightDojoFighter.h"
#include "RiverlightSparringGame.h"

#include "Camera/CameraComponent.h"
#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
#include "Containers/StringView.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightSparringView, Log, All);

namespace
{
    const FLinearColor Ink(0.026f, 0.048f, 0.062f, 0.95f);
    const FLinearColor Loam(0.055f, 0.084f, 0.095f, 0.95f);
    const FLinearColor Cream(0.98f, 0.94f, 0.83f);
    const FLinearColor Quiet(0.69f, 0.79f, 0.79f);
    const FLinearColor Teal(0.45f, 0.88f, 0.79f);
    const FLinearColor Clay(0.97f, 0.68f, 0.49f);
    constexpr float BroadcastFov = 60.0f;
    constexpr float ImpactLifetime = 1.03f;

    FVector FighterFocus(const ARiverlightDojoFighter& Fighter)
    {
        return Fighter.GetActorLocation() + FVector(0.0, 0.0, 95.0 - Fighter.GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
    }

    struct FClinchCue
    {
        const TCHAR* Label = nullptr;
        const TCHAR* Evidence = TEXT("none");
        bool bActionAvailable = false;
    };

    FClinchCue ClinchCue(const ARiverlightDojoFighter& Fighter)
    {
        const FStringView Phase(Fighter.GetSparringPhase());
        if (Phase == TEXTVIEW("clinch_held"))
        {
            if (!Fighter.IsSparringClinchInitiator())
            {
                return {TEXT("U  Break hold"), TEXT("break_hold"), true};
            }
            return Fighter.CanCommitSparringClinch()
                ? FClinchCue{TEXT("U  Throw"), TEXT("throw"), true}
                : FClinchCue{TEXT("Planting your grip"), TEXT("planting")};
        }
        if (Phase == TEXTVIEW("clinch_reach"))
        {
            return {TEXT("Reaching for a grip"), TEXT("reaching")};
        }
        if (Phase == TEXTVIEW("clinch_windup"))
        {
            return {TEXT("Throw committed"), TEXT("committed")};
        }
        if (Phase == TEXTVIEW("clinch_release") || Phase == TEXTVIEW("clinch_air"))
        {
            return {TEXT("Throw in motion"), TEXT("throw_in_motion")};
        }
        if (Phase == TEXTVIEW("clinch_land") || Phase == TEXTVIEW("clinch_unwind"))
        {
            return {TEXT("Returning to stance"), TEXT("recovering")};
        }
        if (Phase == TEXTVIEW("ready") && Fighter.GetCharacterMovement()->IsMovingOnGround())
        {
            return {TEXT("U  Reach for a grip"), TEXT("reach"), true};
        }
        if (Phase == TEXTVIEW("guard"))
        {
            return {TEXT("Lower your guard to reach"), TEXT("lower_guard")};
        }
        return {};
    }
}

ARiverlightSparringCamera::ARiverlightSparringCamera()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;
    UCameraComponent* Camera = GetCameraComponent();
    Camera->SetFieldOfView(BroadcastFov);
    Camera->SetConstraintAspectRatio(false);
    Camera->PostProcessSettings.bOverride_MotionBlurAmount = true;
    Camera->PostProcessSettings.MotionBlurAmount = 0.0f;
}

void ARiverlightSparringCamera::SetFighters(ARiverlightDojoFighter* Student, ARiverlightDojoFighter* Rival)
{
    if (Harbor.Get() == Student && Ridge.Get() == Rival)
    {
        return;
    }
    Harbor = Student;
    Ridge = Rival;
    Reframe(0.0f, true);
}

void ARiverlightSparringCamera::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    Reframe(DeltaSeconds, false);
}

void ARiverlightSparringCamera::Reframe(float DeltaSeconds, bool bSnap)
{
    const ARiverlightDojoFighter* Student = Harbor.Get();
    const ARiverlightDojoFighter* Rival = Ridge.Get();
    if (!Student && !Rival)
    {
        return;
    }

    const FVector Start = Student ? FighterFocus(*Student) : FighterFocus(*Rival) - FVector(420.0, 0.0, 0.0);
    const FVector End = Rival ? FighterFocus(*Rival) : Start + FVector(420.0, 0.0, 0.0);
    const FVector Separation = End - Start;
    const double Span = Separation.Size2D();
    const FVector Focus = (Start + End) * 0.5 + FVector(0.0, 0.0, 8.0);
    const float DesiredYaw = Span > 95.0 ? static_cast<float>(Separation.Rotation().Yaw) : PairYaw;
    const double Fit = 1.19 * (Span * 0.50 + 119.0) / FMath::Tan(FMath::DegreesToRadians(BroadcastFov * 0.5));
    const double DesiredArm = FMath::Clamp(Fit + FMath::Abs(Separation.Z) * 0.68, 510.0, 1560.0);
    bSnap = bSnap || !bFramed || FVector::DistSquared(Focus, FramedFocus) > FMath::Square(730.0);
    if (bSnap)
    {
        FramedFocus = Focus;
        PairYaw = DesiredYaw;
        ArmLength = DesiredArm;
        bFramed = true;
    }
    else
    {
        FramedFocus = FMath::VInterpTo(FramedFocus, Focus, DeltaSeconds, 7.2f);
        PairYaw = FMath::FixedTurn(PairYaw, DesiredYaw, 156.0f * DeltaSeconds);
        ArmLength = FMath::FInterpTo(ArmLength, DesiredArm, DeltaSeconds, DesiredArm > ArmLength ? 8.3f : 4.0f);
    }

    const FVector Along = FRotator(0.0, PairYaw, 0.0).Vector();
    const FVector Side = FVector::CrossProduct(FVector::UpVector, Along);
    const FVector ViewSide = (Side * 0.96 - Along * 0.28).GetSafeNormal();
    FVector CameraPosition = FramedFocus + ViewSide * ArmLength + FVector(0.0, 0.0, 108.0 + ArmLength * 0.24);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RiverlightSparringCamera), false, this);
    if (Student)
    {
        Query.AddIgnoredActor(Student);
    }
    if (Rival)
    {
        Query.AddIgnoredActor(Rival);
    }
    FHitResult Obstruction;
    if (GetWorld()->LineTraceSingleByChannel(Obstruction, FramedFocus, CameraPosition, ECC_Camera, Query))
    {
        CameraPosition = Obstruction.ImpactPoint + (FramedFocus - Obstruction.ImpactPoint).GetSafeNormal() * 21.0;
    }
    SetActorLocationAndRotation(CameraPosition, (FramedFocus - CameraPosition).Rotation());
}

void ARiverlightSparringHUD::DrawFighterMeter(float X, float Y, float Width, float Scale, UFont& Font,
    FString Name, int32 Health, bool bOccupied, bool bLocal, const FLinearColor& Accent)
{
    const float Pad = 12.0f * Scale;
    const float Rail = Width - 2.0f * Pad;
    DrawRect(Ink, X, Y, Width, 56.0f * Scale);
    DrawRect(bOccupied ? Accent : Quiet, X, Y, 3.0f * Scale, 56.0f * Scale);
    if (bLocal)
    {
        Name += TEXT("   You");
    }
    DrawText(Name, bOccupied ? Accent : Quiet, X + Pad, Y + 5.0f * Scale, &Font, Scale * 1.04f);
    const FString Value = !bOccupied ? TEXT("Open seat") : Health < 0 ? TEXT("Syncing") : FString::Printf(TEXT("%d HP"), Health);
    float ValueWidth = 0.0f;
    float ValueHeight = 0.0f;
    GetTextSize(Value, ValueWidth, ValueHeight, &Font, 0.91f * Scale);
    DrawText(Value, Cream, X + Width - Pad - ValueWidth, Y + 7.0f * Scale, &Font, 0.91f * Scale);
    DrawRect(Loam, X + Pad, Y + 37.0f * Scale, Rail, 7.0f * Scale);
    if (bOccupied && Health > 0)
    {
        DrawRect(Accent, X + Pad, Y + 37.0f * Scale, Rail * FMath::Clamp(Health / 100.0f, 0.0f, 1.0f), 7.0f * Scale);
    }
}

void ARiverlightSparringHUD::DrawMatchImpact(const FRiverlightSparringImpact& Impact, float Age, float Scale,
    UFont& Font, float CenterBandY)
{
    const float Alpha = FMath::Clamp((ImpactLifetime - Age) * 3.8f, 0.0f, 1.0f);
    FLinearColor Cue = Impact.bBlocked ? Teal : FLinearColor(1.0f, 0.75f, 0.42f);
    Cue.A = Alpha;
    const auto Move = static_cast<ERiverlightDojoStrike>(Impact.Move);
    const FString Result = Move == ERiverlightDojoStrike::ClinchThrow
        ? FString(TEXT("Clinch throw lands"))
        : FString::Printf(TEXT("%s %s"), Move == ERiverlightDojoStrike::RoundKick ? TEXT("Round kick") : TEXT("Jab"),
            Impact.bBlocked ? TEXT("guarded") : TEXT("connects"));
    float LabelWidth = 0.0f;
    float LabelHeight = 0.0f;
    GetTextSize(Result, LabelWidth, LabelHeight, &Font, Scale * 0.87f);
    const float LabelX = 0.5f * (Canvas->SizeX - LabelWidth);
    DrawRect(FLinearColor(Ink.R, Ink.G, Ink.B, Ink.A * Alpha), LabelX - 9.0f * Scale, CenterBandY,
        LabelWidth + 18.0f * Scale, 23.0f * Scale);
    DrawText(Result, Cue, LabelX, CenterBandY + 3.0f * Scale, &Font, Scale * 0.87f);

    const FVector Projected = Project(Impact.Point);
    const float Gap = 9.0f * Scale;
    const float Tip = Gap + 13.0f * Scale;
    const float Edge = 28.0f * Scale;
    if (Projected.Z <= 0.0 || Projected.X < Edge || Projected.X > Canvas->SizeX - Edge ||
        Projected.Y < CenterBandY + Edge || Projected.Y > Canvas->SizeY - Edge)
    {
        return;
    }
    const float X = Projected.X;
    const float Y = Projected.Y;
    for (const float Sign : {-1.0f, 1.0f})
    {
        DrawLine(X + Sign * Gap, Y, X + Sign * Tip, Y, Cue, 2.1f * Scale);
        DrawLine(X, Y + Sign * Gap, X, Y + Sign * Tip, Cue, 2.1f * Scale);
    }
}

void ARiverlightSparringHUD::DrawHUD()
{
    Super::DrawHUD();
    const ARiverlightSparringState* State = GetWorld()->GetGameState<ARiverlightSparringState>();
    const auto* Controller = Cast<ARiverlightSparringController>(GetOwningPlayerController());
    UFont* Font = GEngine ? GEngine->GetLargeFont() : nullptr;
    if (!Canvas || !State || !Controller || !Font)
    {
        return;
    }

    const FRiverlightSparringRound& Round = State->GetRound();
    const int32 Seat = Controller->GetSparringSeat();
    const auto* Student = State->GetFighter(0);
    const auto* Rival = State->GetFighter(1);
    const bool bHarborSeated = (Round.SeatMask & 1) != 0;
    const bool bRidgeSeated = (Round.SeatMask & 2) != 0;
    const int32 HarborHealth = bHarborSeated ? (Student ? Student->GetHealth() : INDEX_NONE) : 0;
    const int32 RidgeHealth = bRidgeSeated ? (Rival ? Rival->GetHealth() : INDEX_NONE) : 0;
    const FRiverlightSparringImpact* Impact = State->GetLatestImpact();
    const bool bCurrentImpact = Impact && Impact->RoundId == Round.RoundId;

    const float Width = Canvas->SizeX;
    const float Height = Canvas->SizeY;
    const float Scale = FMath::Clamp(FMath::Min(Height / 720.0f, Width / 1100.0f), 0.54f, 1.9f);
    const float Margin = 22.0f * Scale;
    const float Card = FMath::Min(310.0f * Scale, (Width - 4.0f * Margin) * 0.28f);
    DrawFighterMeter(Margin, Margin, Card, Scale, *Font, TEXT("Harbor"), HarborHealth, bHarborSeated, Seat == 0, Teal);
    DrawFighterMeter(Width - Margin - Card, Margin, Card, Scale, *Font, TEXT("Ridge"), RidgeHealth, bRidgeSeated, Seat == 1, Clay);

    const bool bReview = Round.Phase == ESparringPhase::Review;
    const bool bLive = Round.Phase == ESparringPhase::Live;
    const bool bLiveClinch = bLive && Round.bClinchEnabled;
    const FString Heading = bLiveClinch ? TEXT("Clinch sparring") : bLive ? TEXT("Live sparring")
        : bReview ? TEXT("Round complete") : TEXT("Waiting for a partner");
    FString Detail;
    if (bReview)
    {
        Detail = FString::Printf(TEXT("Rematch %d / 2"), ARiverlightSparringState::CountSeats(Round.RematchVotes));
    }
    else if (bLive)
    {
        Detail = FString::Printf(TEXT("Round %d"), Round.RoundId);
    }
    else
    {
        Detail = Seat < 0 ? TEXT("Joining the dojo") : TEXT("The round starts when both seats are filled");
    }
    float HeadingW = 0.0f;
    float UnusedH = 0.0f;
    float DetailW = 0.0f;
    GetTextSize(Heading, HeadingW, UnusedH, Font, 1.03f * Scale);
    GetTextSize(Detail, DetailW, UnusedH, Font, 0.78f * Scale);
    const float CenterW = FMath::Max(150.0f * Scale, FMath::Max(HeadingW, DetailW) + 21.0f * Scale);
    DrawRect(Ink, (Width - CenterW) * 0.5f, Margin, CenterW, 48.0f * Scale);
    DrawRect(bLive ? Teal : Clay, (Width - CenterW) * 0.5f, Margin, CenterW, 2.0f * Scale);
    DrawText(Heading, Cream, (Width - HeadingW) * 0.5f, Margin + 7.0f * Scale, Font, 1.03f * Scale);
    DrawText(Detail, Quiet, (Width - DetailW) * 0.5f, Margin + 28.0f * Scale, Font, 0.78f * Scale);

    const bool bLocalVote = Seat >= 0 && Seat < 2 && (Round.RematchVotes & (1 << Seat)) != 0;
    const FString Controls = bReview ? (bLocalVote ? TEXT("Rematch requested. Waiting for your partner.") : TEXT("R  Request rematch"))
        : TEXT("W/S  Advance / retreat    A/D  Sidestep    Space  Jump    J  Jab    K  Round kick    RMB  Hold guard    Q  Toggle guard");
    float ControlsW = 0.0f;
    GetTextSize(Controls, ControlsW, UnusedH, Font, 0.88f * Scale);
    const float ControlsY = Height - Margin - 30.0f * Scale;
    DrawRect(Ink, Margin, ControlsY, ControlsW + 21.0f * Scale, 30.0f * Scale);
    DrawText(Controls, Cream, Margin + 10.0f * Scale, ControlsY + 6.0f * Scale, Font, 0.88f * Scale);

    const auto* LocalFighter = Seat == 0 ? Student : Seat == 1 ? Rival : nullptr;
    const FClinchCue Cue = bLiveClinch && LocalFighter ? ClinchCue(*LocalFighter) : FClinchCue{};
    if (Cue.Label)
    {
        float CueWidth = 0.0f;
        GetTextSize(Cue.Label, CueWidth, UnusedH, Font, 0.88f * Scale);
        const float CueY = ControlsY - 32.0f * Scale;
        DrawRect(Ink, Margin, CueY, CueWidth + 21.0f * Scale, 28.0f * Scale);
        DrawText(Cue.Label, Cue.bActionAvailable ? Teal : Quiet,
            Margin + 10.0f * Scale, CueY + 5.0f * Scale, Font, 0.88f * Scale);
    }

    const double Age = bCurrentImpact ? State->GetServerWorldTimeSeconds() - Impact->ServerSeconds : ImpactLifetime;
    if (bCurrentImpact && Age < ImpactLifetime && Age >= -0.35)
    {
        DrawMatchImpact(*Impact, static_cast<float>(FMath::Max(0.0, Age)), Scale, *Font, Margin + 58.0f * Scale);
    }

    if ((Seat == 0 || Seat == 1) && HarborHealth != INDEX_NONE && RidgeHealth != INDEX_NONE)
    {
        FString Stamp = FString::Printf(TEXT("seat=%s round=%d revision=%d phase=%s occupied=%d harbor_hp=%d ridge_hp=%d latest_impact=%d"),
            Seat == 0 ? TEXT("Harbor") : TEXT("Ridge"), Round.RoundId, Round.Revision, ARiverlightSparringState::PhaseName(Round.Phase),
            ARiverlightSparringState::CountSeats(Round.SeatMask),
            HarborHealth, RidgeHealth, bCurrentImpact ? Impact->Serial : 0);
        if (Round.bClinchEnabled)
        {
            Stamp += FString::Printf(TEXT(" clinch=1 harbor_fighter_phase=%s ridge_fighter_phase=%s clinch_prompt=%s"),
                Student ? Student->GetSparringPhase() : TEXT("absent"), Rival ? Rival->GetSparringPhase() : TEXT("absent"), Cue.Evidence);
        }
        if (Stamp != LastDrawnView)
        {
            LastDrawnView = Stamp;
            UE_LOG(LogRiverlightSparringView, Display, TEXT("Riverlight sparring event=local_view %s"), *LastDrawnView);
        }
    }
}
