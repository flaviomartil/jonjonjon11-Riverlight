#include "RiverlightLunarJourney.h"

#include "RiverlightEquipmentDrill.h"
#include "RiverlightLunarScene.h"
#include "RiverlightLunarDust.h"
#include "RiverlightOrbitalCraft.h"
#include "RiverlightWatchGame.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightLunar, Log, All);

namespace
{
const FVector MoonOrigin(5000000, 1200000, 0);
const FVector MoonBerth = MoonOrigin + FVector(0, 0, 174);
const FVector MoonApproach = MoonOrigin + FVector(-8000, 0, 1300);
const FVector MoonSurvey = MoonOrigin + FVector(160, 350, 0);
const FVector DiskOffset(21000, 5500, 4400);
}

using namespace RiverlightLunarRoute;

FVector RiverlightLunarRoute::Approach(const FVector& EarthBerth, bool bToMoon)
{
    return bToMoon ? MoonApproach : EarthBerth + FVector(8000, 0, 1250);
}

FVector RiverlightLunarRoute::SurveyAnchor()
{
    return MoonSurvey;
}

ARiverlightLunarJourney::ARiverlightLunarJourney()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("LunarJourneyRoot")));
    GetRootComponent()->SetMobility(EComponentMobility::Movable);
    DestinationDisk = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CruiseDestinationDisk"));
    DestinationDisk->SetupAttachment(GetRootComponent());
    DestinationDisk->SetMobility(EComponentMobility::Movable);
    DestinationDisk->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    DestinationDisk->SetCastShadow(false);
    DestinationDisk->SetCanEverAffectNavigation(false);
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;
}

void ARiverlightLunarJourney::Bind(ARiverlightOrbitalCraft& InCraft, const FVector& InEarthBerth,
    bool bCombatCourt, bool bPursuit, bool bStartAtMoon)
{
    Craft = &InCraft;
    EarthBerth = InEarthBerth;
    bAtMoon = bStartAtMoon;
    if (AActor* Stage = BuildRiverlightLunarScene(*GetWorld(), MoonOrigin, bCombatCourt, bPursuit))
    {
        SurfaceDust = Stage->FindComponentByClass<URiverlightLunarDust>();
    }
    InitializeCruiseVisual(CruiseView);
}

void ARiverlightLunarJourney::SetCruiseVisual(bool bVisible, bool bToMoon, const FRiverlightLunarTransferSample& Sample)
{
    bAtMoon = !bToMoon;
    Reading = Sample;
    UpdateDestinationDisk();
    DestinationDisk->SetVisibility(bVisible);
}

void ARiverlightLunarJourney::InitializeCruiseVisual(const FVector& Origin)
{
    SetActorLocation(Origin);
    DestinationDisk->SetRelativeLocation(DiskOffset);
    DestinationDisk->SetVisibility(false);
    if (auto* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
    {
        DestinationDisk->SetStaticMesh(Sphere);
        if (auto* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
        {
            DiskColor = DestinationDisk->CreateDynamicMaterialInstance(0, Material);
        }
    }
}

void ARiverlightLunarJourney::RegisterPracticePilot(ACharacter& InPilot)
{
    if (bAtMoon && !bDepartedEarth && !Pilot)
    {
        Pilot = &InPilot;
        if (auto* Dust = SurfaceDust.Get())
        {
            Dust->SetPilot(&InPilot);
        }
    }
}

FVector ARiverlightLunarJourney::GetMoonOrigin()
{
    return MoonOrigin;
}

FVector ARiverlightLunarJourney::GetMoonBerth()
{
    return MoonBerth;
}

void ARiverlightLunarJourney::LoadJournal()
{
    const auto* Record = URiverlightAcademyRecord::LoadCurrent();
    bHasSavedSurvey = Record && Record->bLunarSurveyCompleted;
    bHasSavedCombat = Record && Record->bLunarCombatCompleted;
    bHasSavedPursuit = Record && Record->bLunarPursuitCompleted;
    UE_LOG(LogRiverlightLunar, Display, TEXT("[RiverlightLunar] event=journal_load slot=%s lunar=%d round_trip_km=%.3f model_s=%.3f orbital=%d counter=%d lunar_combat=%d lunar_pursuit=%d"),
        *URiverlightAcademyRecord::GetSlotName(), bHasSavedSurvey, Record ? Record->LunarRoundTripKm : 0.0,
        Record ? Record->LunarModelSeconds : 0.0, Record && Record->bOrbitalInterceptCompleted,
        Record && Record->bCounterCompleted, bHasSavedCombat, bHasSavedPursuit);
}

FVector ARiverlightLunarJourney::GetLunarWalkAnchor() const
{
    return MoonOrigin + FVector(-430, 350, 0);
}

FVector ARiverlightLunarJourney::GetLunarCourtOrigin() const
{
    return MoonOrigin + RiverlightLunarScene::CourtCenter;
}

bool ARiverlightLunarJourney::UseTransfer(ARiverlightWatchController& Player, ACharacter* GroundPilot)
{
    if (!Craft || Player.GetPawn() != Craft)
    {
        if (bAtMoon)
        {
            Player.ShowLocalFeedback(TEXT("Return to the lunar berth. Board with B and launch with G."));
        }
        return bAtMoon;
    }
    if (bTransit)
    {
        Player.ShowLocalFeedback(TEXT("The transfer drive is active. Local flight resumes at the approach."));
        return true;
    }
    const FVector Berth = bAtMoon ? MoonBerth : EarthBerth;
    const double Range = FVector::Dist(Berth, Craft->GetActorLocation());
    const double Bearing = FVector::DotProduct(Craft->GetActorForwardVector(), FVector::ForwardVector);
    const double Speed = Craft->GetSpeedMps();
    const bool bManualFlight = Craft->IsManualFlight();
    const bool bClear = bManualFlight && Range >= GateRadiusCm && Speed <= GateSpeedMps && Bearing >= MinimumBearing;
    if (!GroundPilot || !bClear || (bAtMoon && !bSurfaceSample))
    {
        FString Feedback;
        if (bAtMoon && !bSurfaceSample)
        {
            Feedback = TEXT("Land at the pad, exit with B, and press E at the amber gravity instrument.");
        }
        else if (!GroundPilot)
        {
            Feedback = TEXT("The survey pilot must board before a lunar transfer.");
        }
        else if (!bManualFlight)
        {
            Feedback = TEXT("Press G to launch the Kestrel before transferring.");
        }
        else if (Range < GateRadiusCm)
        {
            Feedback = FString::Printf(TEXT("Fly %.1f m farther clear of the berth, then brake."), (GateRadiusCm - Range) * 0.01);
        }
        else if (Bearing < MinimumBearing)
        {
            Feedback = TEXT("Turn the Kestrel toward heading 000 before transferring.");
        }
        else
        {
            Feedback = FString::Printf(TEXT("Hold Ctrl to brake. Speed %.1f m/s. Use O at %.1f m/s or less."), Speed, GateSpeedMps);
        }
        Player.ShowLocalFeedback(Feedback);
        UE_LOG(LogRiverlightLunar, Display,
            TEXT("[RiverlightLunar] event=gate_refused site=%s manual=%d range_m=%.3f speed_mps=%.3f bearing=%.3f sample=%d"),
            bAtMoon ? TEXT("moon") : TEXT("earth"), bManualFlight, Range * 0.01, Speed, Bearing, bSurfaceSample);
        return true;
    }
    if (!Craft->ReframeForSoloTransfer(CruiseView, FTransform(FRotator::ZeroRotator, Berth), true))
    {
        Player.ShowLocalFeedback(TEXT("Flight corridor is obstructed. Remain in local flight."));
        return true;
    }
    Pilot = GroundPilot;
    if (!bAtMoon)
    {
        bDepartedEarth = true;
        bSurfaceSample = bReturned = bFileComplete = bCombatCompleted = bPursuitCompleted = false;
    }
    bTransit = true;
    bArrivalObstructed = false;
    PlaySeconds = 0.0;
    NextTelemetry = 1.0;
    Reading = RiverlightLunarTransfer::Sample(0.0, !bAtMoon);
    UpdateDestinationDisk();
    DestinationDisk->SetVisibility(true);
    LogTransfer(TEXT("depart"));
    return true;
}

void ARiverlightLunarJourney::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bTransit)
    {
        StepTransit(DeltaSeconds);
    }
    else if (bAtMoon)
    {
        ObserveSurfaceJump();
    }
}

void ARiverlightLunarJourney::StepTransit(double Seconds)
{
    namespace Transfer = RiverlightLunarTransfer;
    constexpr double Rate = Transfer::ModelSecondsPerPlaySecond;
    PlaySeconds = FMath::Min(PlaySeconds + FMath::Clamp(Seconds, 0.0, 0.10), Transfer::DurationModelSeconds() / Rate);
    Reading = Transfer::Sample(PlaySeconds * Rate, !bAtMoon);
    UpdateDestinationDisk();
    if (PlaySeconds >= NextTelemetry)
    {
        NextTelemetry = FMath::FloorToDouble(PlaySeconds) + 1.0;
        LogTransfer(TEXT("transit"));
    }
    if (Reading.RemainingKm > 0.000001)
    {
        return;
    }
    const FVector TargetBerth = bAtMoon ? EarthBerth : MoonBerth;
    const FVector TargetEntry = Approach(EarthBerth, !bAtMoon);
    if (!Craft->ReframeForSoloTransfer(TargetEntry, FTransform(FRotator::ZeroRotator, TargetBerth), false))
    {
        if (!bArrivalObstructed)
        {
            bArrivalObstructed = true;
            LogTransfer(TEXT("approach_blocked"));
        }
        return;
    }
    LogTransfer(TEXT("approach"));
    bReturned = bAtMoon && bDepartedEarth;
    bAtMoon = !bAtMoon;
    bTransit = false;
    DestinationDisk->SetVisibility(false);
    if (auto* Player = Cast<ARiverlightWatchController>(Craft->GetController()))
    {
        Player->ShowLocalFeedback(bAtMoon ? TEXT("Lunar approach. Press G to recover to the pad.")
            : TEXT("Earth approach. Press G to recover to the deck."));
    }
}

bool ARiverlightLunarJourney::UseSurfaceInstrument(ARiverlightWatchController& Player)
{
    if (!bAtMoon || bTransit)
    {
        return false;
    }
    auto* Character = Player.GetCharacter();
    auto* Movement = Character ? Character->GetCharacterMovement() : nullptr;
    const double Range = Character ? FVector::Dist2D(MoonSurvey, Character->GetActorLocation()) : -1.0;
    if (!Movement || Character != Pilot || !Movement->IsMovingOnGround() || !Movement->CurrentFloor.IsWalkableFloor()
        || FVector::DistSquared2D(MoonSurvey, Character->GetActorLocation()) > FMath::Square(175.0))
    {
        Player.ShowLocalFeedback(TEXT("Walk to the amber lunar instrument. Press E on the ground."));
        UE_LOG(LogRiverlightLunar, Display,
            TEXT("[RiverlightLunar] event=surface_sample_rejected pilot_on_foot=%d grounded=%d walkable=%d range_cm=%.2f"),
            Character && Character == Pilot, Movement && Movement->IsMovingOnGround(),
            Movement && Movement->CurrentFloor.IsWalkableFloor(), Range);
        return true;
    }
    if (!bSurfaceSample)
    {
        bSurfaceSample = true;
        UE_LOG(LogRiverlightLunar, Display,
            TEXT("[RiverlightLunar] event=surface_sample pilot_id=%u craft_id=%u gravity_mps2=%.3f grounded=1 walkable=1 range_cm=%.2f"),
            Pilot->GetUniqueID(), Craft->GetUniqueID(), -Movement->GetGravityZ() * 0.01,
            Range);
    }
    Player.ShowLocalFeedback(TEXT("Lunar gravity sampled. Return to the berth and board with B."));
    return true;
}

void ARiverlightLunarJourney::ObserveSurfaceJump()
{
    if (!Pilot || !Pilot->GetController())
    {
        bObservingJump = false;
        return;
    }
    const auto* Move = Pilot->GetCharacterMovement();
    const double Z = Pilot->GetActorLocation().Z;
    if (Move->IsFalling())
    {
        if (!bObservingJump)
        {
            bObservingJump = true;
            JumpStartSeconds = GetWorld()->GetTimeSeconds();
            JumpStartZ = JumpPeakZ = Z;
        }
        JumpPeakZ = FMath::Max(JumpPeakZ, Z);
    }
    else if (bObservingJump && Move->IsMovingOnGround() && Move->CurrentFloor.IsWalkableFloor())
    {
        UE_LOG(LogRiverlightLunar, Display, TEXT("[RiverlightLunar] event=lunar_jump pilot_id=%u airtime_s=%.3f rise_cm=%.2f gravity_mps2=%.3f"),
            Pilot->GetUniqueID(), GetWorld()->GetTimeSeconds() - JumpStartSeconds, JumpPeakZ - JumpStartZ, -Move->GetGravityZ() * 0.01);
        bObservingJump = false;
    }
}

void ARiverlightLunarJourney::LogSeat(ACharacter& GroundPilot, bool bBoarding)
{
    if (auto* Dust = SurfaceDust.Get())
    {
        Dust->SetPilot(!bBoarding && bAtMoon ? &GroundPilot : nullptr);
    }
    const auto* Move = GroundPilot.GetCharacterMovement();
    UE_LOG(LogRiverlightLunar, Display,
        TEXT("[RiverlightLunar] event=%s site=%s pilot_id=%u craft_id=%u docked=%d speed_mps=%.3f grounded=%d walkable=%d gravity_mps2=%.3f"),
        bBoarding ? TEXT("board") : TEXT("disembark"), bAtMoon ? TEXT("moon") : TEXT("earth"),
        GroundPilot.GetUniqueID(), Craft->GetUniqueID(), Craft->IsDocked(), Craft->GetSpeedMps(),
        bBoarding || Move->IsMovingOnGround(), bBoarding || Move->CurrentFloor.IsWalkableFloor(), -Move->GetGravityZ() * 0.01);
}

bool ARiverlightLunarJourney::FileReturn(const ACharacter& GroundPilot)
{
    const auto* Move = GroundPilot.GetCharacterMovement();
    if (!HasPendingReturn() || bAtMoon || !bSurfaceSample || Pilot != &GroundPilot || !Craft->IsDocked()
        || !Move->IsMovingOnGround() || !Move->CurrentFloor.IsWalkableFloor())
    {
        return false;
    }
    const double Total = 2.0 * RiverlightLunarTransfer::Sample(0.0, true).RemainingKm;
    const double ModelSeconds = 2.0 * RiverlightLunarTransfer::DurationModelSeconds();
    bFileComplete = URiverlightAcademyRecord::RecordLunarSurvey(Total, ModelSeconds, bCombatCompleted, bPursuitCompleted);
    bHasSavedSurvey |= bFileComplete;
    bHasSavedCombat |= bFileComplete && bCombatCompleted;
    bHasSavedPursuit |= bFileComplete && bPursuitCompleted;
    UE_LOG(LogRiverlightLunar, Display,
        TEXT("[RiverlightLunar] event=%s slot=%s pilot_id=%u craft_id=%u round_trip_km=%.3f model_s=%.3f lunar_combat=%d lunar_pursuit=%d"),
        bFileComplete ? TEXT("journal_saved") : TEXT("journal_retry"), *URiverlightAcademyRecord::GetSlotName(),
        GroundPilot.GetUniqueID(), Craft->GetUniqueID(), Total, ModelSeconds, bHasSavedCombat, bHasSavedPursuit);
    return bFileComplete;
}

void ARiverlightLunarJourney::UpdateDestinationDisk()
{
    const double Radius = bAtMoon ? 6378.137 : RiverlightLunarTransfer::LunarRadiusKm;
    const double Center = bAtMoon ? Reading.EarthCenterKm : Reading.MoonCenterKm;
    const double DisplayRatio = FMath::Clamp(Radius / FMath::Max(Radius, Center), 0.004, 0.24);
    DestinationDisk->SetRelativeScale3D(FVector(DiskOffset.Size() * DisplayRatio * 0.02));
    if (DiskColor)
    {
        DiskColor->SetVectorParameterValue(TEXT("Color"), bAtMoon ? FLinearColor(0.07, 0.29, 0.55) : FLinearColor(0.58, 0.62, 0.65));
    }
}

void ARiverlightLunarJourney::LogTransfer(const TCHAR* Event) const
{
    UE_LOG(LogRiverlightLunar, Display,
        TEXT("[RiverlightLunar] event=%s leg=%s phase=%s craft_id=%u pilot_id=%u play_s=%.3f model_s=%.3f earth_km=%.3f moon_km=%.3f remaining_km=%.3f speed_km_s=%.4f"),
        Event, bAtMoon ? TEXT("home") : TEXT("outbound"), Reading.Phase, Craft->GetUniqueID(),
        Pilot ? Pilot->GetUniqueID() : 0, PlaySeconds, Reading.ElapsedModelSeconds,
        Reading.EarthCenterKm, Reading.MoonCenterKm, Reading.RemainingKm, Reading.SpeedKmS);
}
