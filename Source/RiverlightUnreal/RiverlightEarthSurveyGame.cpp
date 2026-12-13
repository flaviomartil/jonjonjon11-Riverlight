#include "RiverlightEarthSurveyGame.h"

#include "RiverlightCoastalTraverseCoordinates.h"
#include "RiverlightCoastalTraverseGame.h"
#include "RiverlightCoastalTraversePilot.h"
#include "RiverlightDojoFighter.h"
#include "RiverlightDojoFlight.h"
#include "RiverlightEarthSurveyScene.h"
#include "RiverlightEquipmentDrill.h"
#include "RiverlightGameMode.h"
#include "RiverlightKeelguard.h"
#include "RiverlightLunarCombat.h"
#include "RiverlightLunarJourney.h"
#include "RiverlightMoonBaseScene.h"
#include "RiverlightMoonDomeScene.h"
#include "RiverlightVRoidAppearance.h"
#include "RiverlightOrbitalCraft.h"
#include "RiverlightOrbitalIntercept.h"
#include "RiverlightSkyCombat.h"
#include "RiverlightUpperAirCoordinates.h"
#include "RiverlightUpperAirPilot.h"
#include "RiverlightWatchGame.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerStart.h"
#include "ImageUtils.h"
#include "Engine/TextRenderActor.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightEarthSurvey, Log, All);

const FVector URiverlightEarthJourney::CoastArrival = RiverlightUpperAirCoordinates::LaunchFloor + FVector(0, 0, 100);
const FVector URiverlightEarthJourney::DeckArrival(-630, 0, 100);

namespace
{
using namespace RiverlightGeodesy;

constexpr double EarthGravitationalParameter = 3.986004418e14; // WGS 84, m^3/s^2.
constexpr double InstrumentReachCm = 245.0;
const FVector Instrument(50, 0, 0);
const FVector OrbitalBerth(-530, 320, 0);
const FVector OrbitalDock(-530, 650, 200);
const FVector MoonBaseSpawn(-1140, -1050, 123);
const FVector MoonObservatory(-630, -1050, 25);
constexpr double MoonObservatoryReachCm = 220.0;
struct FObservatoryBody
{
    const TCHAR* Name;
    const TCHAR* Caption;
};
const FObservatoryBody ObservatoryBodies[] = {
    {TEXT("Moon"), TEXT("Lunar Reconnaissance Orbiter | NASA SVS")},
    {TEXT("Sun"), TEXT("SDO AIA 171 Angstrom | False color EUV")},
    {TEXT("Mars"), TEXT("Viking mosaic | NASA/JPL-Caltech/USGS")},
};
constexpr double OrbitalBoardReachCm = 165.0;
constexpr FGeodeticCoordinate Samples[] = {CoastalSurfaceAnchor, CoastalNearSpaceAnchor, CoastalOrbitalAnchor};
const TCHAR* SampleLabels[] = {TEXT("Coastal reference"), TEXT("Near-space reference"), TEXT("Orbital altitude")};
const TCHAR* SampleIds[] = {TEXT("surface"), TEXT("near_space"), TEXT("orbital")};

bool HasWalkableFloor(const APlayerController& Player)
{
    const ACharacter* Character = Player.GetCharacter();
    const auto* Movement = Character ? Character->GetCharacterMovement() : nullptr;
    return Movement && Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor();
}

void LogHorizon(const TCHAR* Event, const FGuid& AcademyTrip, const ACharacter& Pawn, int32 Health,
    const FString& Details = FString(), bool bVerifiedBeforePossession = false)
{
    const auto* Movement = Pawn.GetCharacterMovement();
    const FVector Position = Pawn.GetActorLocation();
    UE_LOG(LogRiverlightEarthSurvey, Display,
        TEXT("[RiverlightAcademyHorizon] event=%s trip=%s person=Ironreed slot=%s pawn_id=%u health=%d grounded=%d walkable_floor=%d x_cm=%.2f y_cm=%.2f z_cm=%.2f %s"),
        Event, AcademyTrip.IsValid() ? *AcademyTrip.ToString(EGuidFormats::Digits) : TEXT("-"),
        *URiverlightAcademyRecord::GetSlotName(), Pawn.GetUniqueID(), Health,
        bVerifiedBeforePossession || Movement->IsMovingOnGround(),
        bVerifiedBeforePossession || Movement->CurrentFloor.IsWalkableFloor(),
        Position.X, Position.Y, Position.Z, *Details);
}

bool IsAt(const APlayerController& Player, const FVector& Anchor, double Reach)
{
    return HasWalkableFloor(Player) && FVector::Dist2D(Player.GetPawn()->GetActorLocation(), Anchor) <= Reach;
}

void LogUpperAirTransfer(const TCHAR* Event, const FGuid& Trip, const FVector& Position)
{
    const double ErrorMeters = FVector::Dist2D(Position, URiverlightEarthJourney::CoastArrival) / 100.0;
    UE_LOG(LogRiverlightEarthSurvey, Display,
        TEXT("Riverlight upper route event=%s trip=%s lat_deg=%.2f lon_deg=%.2f height_m=0 x_cm=%.2f y_cm=%.2f z_cm=%.2f grounded=1 walkable_floor=1 anchor_error_m=%.3f"),
        Event, *Trip.ToString(EGuidFormats::Digits), CoastalSurfaceAnchor.LatitudeDegrees, CoastalSurfaceAnchor.LongitudeDegrees,
        Position.X, Position.Y, Position.Z, ErrorMeters);
}

void LogTraverseTransfer(const TCHAR* Event, const FGuid& Trip, const FVector& Position, const FVector& Anchor)
{
    UE_LOG(LogRiverlightEarthSurvey, Display,
        TEXT("[RiverlightCoastalTraverse] event=%s trip=%s site=0 x_cm=%.2f y_cm=%.2f z_cm=%.2f grounded=1 walkable_floor=1 anchor_error_m=%.3f"),
        Event, *Trip.ToString(EGuidFormats::Digits), Position.X, Position.Y, Position.Z,
        FVector::Dist2D(Position, Anchor) / 100.0);
}

AStaticMeshActor* AddRulerPart(UWorld& World, UStaticMesh* Mesh, const FVector& Position,
    const FVector& Scale, const FLinearColor& Color)
{
    auto* Part = World.SpawnActor<AStaticMeshActor>(Position, FRotator::ZeroRotator);
    if (!Part || !Mesh)
    {
        return nullptr;
    }
    auto* Component = Part->GetStaticMeshComponent();
    Component->SetMobility(EComponentMobility::Movable);
    Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Component->SetCastShadow(false);
    Component->SetStaticMesh(Mesh);
    Part->SetActorScale3D(Scale);
    auto* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (Base)
    {
        if (auto* Paint = Component->CreateDynamicMaterialInstance(0, Base))
        {
            Paint->SetVectorParameterValue(TEXT("Color"), Color);
        }
    }
    return Part;
}
}

bool URiverlightEarthJourney::IsAcademyHorizonEnabled(const UWorld& World)
{
    return World.IsNetMode(NM_Standalone)
        && FParse::Param(FCommandLine::Get(), TEXT("RiverlightAcademyHorizon"))
        && FParse::Param(FCommandLine::Get(), TEXT("RiverlightAcademyAscent"))
        && FParse::Param(FCommandLine::Get(), TEXT("RiverlightIronreed"));
}

bool URiverlightEarthJourney::IsAcademyExpeditionEnabled(const UWorld& World)
{
    const TCHAR* CommandLine = FCommandLine::Get();
    return IsAcademyHorizonEnabled(World)
        && FParse::Param(CommandLine, TEXT("RiverlightAcademyOrbit"))
        && FParse::Param(CommandLine, TEXT("RiverlightAcademyExpedition"))
        && FParse::Param(CommandLine, TEXT("RiverlightLunarRoute"))
        && FParse::Param(CommandLine, TEXT("RiverlightLunarCombat"))
        && FParse::Param(CommandLine, TEXT("RiverlightLunarPursuit"));
}

void URiverlightEarthJourney::LogAcademyExpedition(const TCHAR* Event, const ACharacter& Character, const FString& Details) const
{
    const auto* Armor = Character.FindComponentByClass<URiverlightKeelguard>();
    const bool bArmored = Armor && Armor->IsShowing();
    const auto* Move = Character.GetCharacterMovement();
    UE_LOG(LogRiverlightEarthSurvey, Display,
        TEXT("[RiverlightAcademyExpedition] event=%s trip=%s slot=%s pawn_id=%u health=%d armored=%d worn=%d grounded=%d walkable=%d %s"),
        Event, *AcademyTrip.ToString(EGuidFormats::Digits), *URiverlightAcademyRecord::GetSlotName(), Character.GetUniqueID(),
        AcademyHealth, bArmored, bArmored && Armor->IsWorn(), Move->IsMovingOnGround(), Move->CurrentFloor.IsWalkableFloor(), *Details);
}

bool URiverlightEarthJourney::HasAcademyOrbitalTraveller() const
{
    static const bool bOrbit = FParse::Param(FCommandLine::Get(), TEXT("RiverlightAcademyOrbit"));
    return bOrbit && HasAcademyTraveller();
}

bool URiverlightEarthJourney::DepartAcademy(ARiverlightDojoFighter& Fighter)
{
    auto* Player = Cast<APlayerController>(Fighter.GetController());
    const auto* Flight = Fighter.GetDojoFlight();
    if (!Player || !Flight || !IsAcademyHorizonEnabled(*Fighter.GetWorld()) || AcademyStage != EAcademyStage::None)
    {
        return false;
    }
    if (Flight->IsInFlight() || !HasWalkableFloor(*Player))
    {
        LogHorizon(TEXT("academy_depart_denied"), AcademyTrip, Fighter, Fighter.GetHealth(), TEXT("reason=airborne_or_floor"));
        return false;
    }
    if (!Fighter.IsCounterReady())
    {
        return false;
    }
    AcademyTrip = FGuid::NewGuid();
    AcademyDepartureAnchor.Emplace(FAcademyDepartureAnchor{
        AcademyTrip, Player->GetLocalPlayer(), Fighter.GetActorLocation()});
    AcademyHealth = Fighter.GetHealth();
    bAcademySurveyCompleted = false;
    bAcademyOrbitCompleted = false;
    bAcademyLunarPursuitCompleted = false;
    AcademyStage = EAcademyStage::ToCoast;
    LogHorizon(TEXT("academy_depart"), AcademyTrip, Fighter, AcademyHealth);
    UGameplayStatics::OpenLevel(Player, TEXT("/Game/Maps/CoastalWatch"));
    return true;
}

bool URiverlightEarthJourney::ReturnToAcademy(ARiverlightWatchController& Player)
{
    if (AcademyStage == EAcademyStage::None)
    {
        return false;
    }
    if (!HasAcademyTraveller() || Stage != EStage::None || !HasWalkableFloor(Player))
    {
        Player.ShowLocalFeedback(TEXT("Stand on the coastal walkway to return to the Academy."));
        return true;
    }
    LogHorizon(TEXT("coast_depart_academy"), AcademyTrip, *Player.GetCharacter(), AcademyHealth);
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
    if (AcademyDepartureAnchor.IsSet() && FParse::Param(FCommandLine::Get(), TEXT("RiverlightTestStaleAcademyAnchor")))
    {
        AcademyDepartureAnchor->Trip.Invalidate();
        LogHorizon(TEXT("academy_anchor_fixture"), AcademyTrip, *Player.GetCharacter(), AcademyHealth,
            TEXT("case=stale_trip"));
    }
#endif
    AcademyStage = EAcademyStage::ToAcademy;
    UGameplayStatics::OpenLevel(&Player, TEXT("/Game/Maps/AcademyDojo"));
    return true;
}

void URiverlightEarthJourney::RestoreAcademyTraveller(ARiverlightDojoFighter& Fighter)
{
    if (AcademyStage == EAcademyStage::ToAcademy)
    {
        Fighter.SetAcademyAirHealth(AcademyHealth);
        if (auto* Player = Cast<APlayerController>(Fighter.GetController()))
        {
            TrackAcademyFloor(*Player, EAcademyStage::ToAcademy);
        }
    }
}

const TCHAR* URiverlightEarthJourney::TryRestoreAcademyDepartureAnchor(APlayerController& Player) const
{
    if (!AcademyDepartureAnchor.IsSet() || !AcademyTrip.IsValid() || AcademyDepartureAnchor->Trip != AcademyTrip
        || !AcademyDepartureAnchor->Player.IsValid() || AcademyDepartureAnchor->Player.Get() != Player.GetLocalPlayer())
    {
        return TEXT("missing_or_stale");
    }

    const FVector Position = AcademyDepartureAnchor->Position;
    if (Position.ContainsNaN())
    {
        return TEXT("invalid_position");
    }

    ACharacter& Character = *Player.GetCharacter();
    const auto& Capsule = *Character.GetCapsuleComponent();
    auto& Movement = *Character.GetCharacterMovement();
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(RiverlightAcademyDepartureAnchor), false, &Character);
    const FCollisionResponseParams Responses(Capsule.GetCollisionResponseToChannels());
    if (Character.GetWorld()->OverlapBlockingTestByChannel(Position, Capsule.GetComponentQuat(),
        Capsule.GetCollisionObjectType(), Capsule.GetCollisionShape(), Query, Responses))
    {
        return TEXT("blocked_capsule");
    }

    FFindFloorResult Floor;
    Movement.FindFloor(Position, Floor, false);
    if (!Floor.IsWalkableFloor() || Floor.HitResult.bStartPenetrating
        || Floor.GetDistanceToFloor() > UCharacterMovementComponent::MAX_FLOOR_DIST)
    {
        return TEXT("no_walkable_floor");
    }

    const FVector SafeSpawn = Character.GetActorLocation();
    const FFindFloorResult SpawnFloor = Movement.CurrentFloor;
    // The exact capsule location was checked above. Keep it instead of searching for a nearby location.
    const bool bRestored = Character.TeleportTo(Position, Character.GetActorRotation(), false, true)
        && Character.GetActorLocation().Equals(Position, 0.01);
    if (!bRestored)
    {
        Character.SetActorLocation(SafeSpawn, false, nullptr, ETeleportType::TeleportPhysics);
        Floor = SpawnFloor;
    }

    Movement.StopMovementImmediately();
    Movement.SetMovementMode(MOVE_Walking);
    Movement.CurrentFloor = Floor;
    Movement.SetBaseFromFloor(Floor);
    return bRestored ? nullptr : TEXT("move_failed");
}

void URiverlightEarthJourney::ReportAcademyJournal(const ARiverlightDojoFighter& Fighter,
    const ARiverlightEquipmentDrill& Journal) const
{
    if (IsAcademyHorizonEnabled(*Fighter.GetWorld()))
    {
        double ClearanceM = 0.0;
        double RadiusM = 0.0;
        Journal.GetOrbitalDebrief(ClearanceM, RadiusM);
        LogHorizon(TEXT("journal"), AcademyTrip, Fighter, Fighter.GetHealth(),
            FString::Printf(TEXT("beacon_height_m=%.3f sky=%d aircraft=%d forms=%d equipment_lessons=%d orbital=%d orbital_clearance_m=%.3f orbital_protected_radius_m=%.3f"),
                Journal.GetHorizonBeaconHeightMeters(), Journal.HasSkyCourtLesson(), Journal.HasAircraftLesson(),
                Journal.HasFormsLesson(), Journal.GetCompletionCount(), Journal.HasOrbitalIntercept(), ClearanceM, RadiusM));
    }
}

void URiverlightEarthJourney::ReportOrbitalSeat(const ACharacter& Pilot, const ARiverlightOrbitalCraft& Craft, bool bBoarding)
{
    if (HasAcademyOrbitalTraveller())
    {
        if (const auto* Fighter = Cast<ARiverlightDojoFighter>(&Pilot); Fighter && IsAcademyExpeditionEnabled(*Pilot.GetWorld()))
        {
            AcademyHealth = Fighter->GetHealth();
        }
        LogHorizon(bBoarding ? TEXT("kestrel_board") : TEXT("kestrel_disembark"), AcademyTrip, Pilot, AcademyHealth,
            FString::Printf(TEXT("craft_id=%u docked=%d pilot_hidden=%d pilot_collision=%d"),
                Craft.GetUniqueID(), Craft.IsDocked(), Pilot.IsHidden(), Pilot.GetActorEnableCollision()), bBoarding);
        if (const auto* Armor = Pilot.FindComponentByClass<URiverlightKeelguard>(); Armor && Armor->IsShowing())
        {
            const auto* Movement = Pilot.GetCharacterMovement();
            UE_LOG(LogRiverlightEarthSurvey, Display,
                TEXT("[RiverlightKeelguard] event=seat phase=%s pawn_id=%u craft_id=%u map=%s worn=%d grounded=%d hidden=%d"),
                bBoarding ? TEXT("board") : TEXT("disembark"), Pilot.GetUniqueID(), Craft.GetUniqueID(),
                *Pilot.GetWorld()->GetMapName(), Armor->IsWorn(),
                bBoarding || (Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor()), Pilot.IsHidden());
        }
    }
}

void URiverlightEarthJourney::ReportLunarDebrief(const ACharacter& Pilot, const ARiverlightOrbitalCraft& Craft, bool bPursuitCompleted)
{
    if (!HasAcademyOrbitalTraveller() || !IsAcademyExpeditionEnabled(*Pilot.GetWorld()))
    {
        return;
    }
    bAcademyLunarPursuitCompleted |= bPursuitCompleted;
    const auto* Journal = URiverlightAcademyRecord::LoadCurrent();
    LogAcademyExpedition(TEXT("lunar_debrief"), Pilot,
        FString::Printf(TEXT("craft_id=%u lunar_pursuit=%d round_trip_km=%.3f model_s=%.3f"),
            Craft.GetUniqueID(), bPursuitCompleted, Journal ? Journal->LunarRoundTripKm : 0.0, Journal ? Journal->LunarModelSeconds : 0.0));
}

void URiverlightEarthJourney::ReportOrbitalDebrief(const ACharacter& Pilot, const ARiverlightOrbitalCraft& Craft,
    double ClearanceM, double RadiusM)
{
    if (HasAcademyOrbitalTraveller())
    {
        bAcademyOrbitCompleted = true;
        LogHorizon(TEXT("orbital_debrief"), AcademyTrip, Pilot, AcademyHealth,
            FString::Printf(TEXT("craft_id=%u clearance_m=%.3f protected_radius_m=%.3f"),
                Craft.GetUniqueID(), ClearanceM, RadiusM));
    }
}

void URiverlightEarthJourney::TrackAcademyFloor(APlayerController& Player, EAcademyStage Expected)
{
    const bool bAtCoast = Expected == EAcademyStage::ToCoast;
    auto* World = Player.GetWorld();
    auto Timer = FTimerDelegate::CreateWeakLambda(&Player, [this, &Player, World, Expected, bAtCoast, Attempts = 0]() mutable
    {
        if (AcademyStage != Expected)
        {
            World->GetTimerManager().ClearTimer(ArrivalTimer);
            return;
        }
        if (HasWalkableFloor(Player))
        {
            FString Details;
            if (!bAtCoast)
            {
                if (const TCHAR* Failure = TryRestoreAcademyDepartureAnchor(Player))
                {
                    Details = FString::Printf(TEXT("return_anchor=spawn fallback_reason=%s"), Failure);
                }
                else
                {
                    Details = TEXT("return_anchor=departure");
                }
                AcademyDepartureAnchor.Reset();
            }
            LogHorizon(bAtCoast ? TEXT("coast_arrive") : TEXT("academy_return"), AcademyTrip,
                *Player.GetCharacter(), AcademyHealth, Details);
            AcademyStage = bAtCoast ? EAcademyStage::Away : EAcademyStage::None;
            if (bAtCoast)
            {
                if (auto* Operator = Cast<ARiverlightWatchController>(&Player))
                {
                    Operator->ShowLocalFeedback(TEXT("Walk to the coastal survey terminal. Press U to enter Upper Air."));
                }
            }
            else
            {
                if (IsAcademyExpeditionEnabled(*World))
                {
                    LogAcademyExpedition(TEXT("academy_return"), *Player.GetCharacter(),
                        FString::Printf(TEXT("expedition=%d"), HasAcademyExpeditionCompleted()));
                }
                AcademyTrip.Invalidate();
            }
            World->GetTimerManager().ClearTimer(ArrivalTimer);
        }
        else if (++Attempts >= 50)
        {
            UE_LOG(LogRiverlightEarthSurvey, Warning, TEXT("[RiverlightAcademyHorizon] event=arrival_failed trip=%s"),
                *AcademyTrip.ToString(EGuidFormats::Digits));
            AcademyDepartureAnchor.Reset();
            AcademyTrip.Invalidate();
            AcademyStage = EAcademyStage::None;
            World->GetTimerManager().ClearTimer(ArrivalTimer);
        }
    });
    World->GetTimerManager().SetTimer(ArrivalTimer, MoveTemp(Timer), 0.05f, true);
}

void URiverlightEarthJourney::DepartCoast(ARiverlightWatchController& Player, ERiverlightJourneySite Destination)
{
    if (Player.GetNetMode() != NM_Standalone || Stage != EStage::None || AcademyStage == EAcademyStage::ToCoast)
    {
        return;
    }
    const bool bUpperAir = Destination == ERiverlightJourneySite::UpperAir;
    const bool bTraverse = Destination == ERiverlightJourneySite::CoastalTraverse;
    if (!IsAt(Player, CoastArrival, InstrumentReachCm))
    {
        Player.ShowLocalFeedback(TEXT("Approach the survey terminal on foot to transfer."));
        UE_LOG(LogRiverlightEarthSurvey, Display, TEXT("Riverlight %s event=transfer_rejected site=coast reason=terminal_range_or_floor"),
            bUpperAir ? TEXT("upper route") : bTraverse ? TEXT("coastal traverse") : TEXT("earth"));
        return;
    }

    Trip = FGuid::NewGuid();
    Route = Destination;
    if (bTraverse)
    {
        Stage = EStage::ToTraverse;
        LogTraverseTransfer(TEXT("route_enter"), Trip, Player.GetPawn()->GetActorLocation(), CoastArrival);
        UGameplayStatics::OpenLevel(&Player, TEXT("/Game/Maps/UpperAirCourse"), true, TEXT("game=CoastalTraverse"));
        return;
    }
    if (bUpperAir)
    {
        Stage = EStage::ToUpperAir;
        LogUpperAirTransfer(TEXT("coast_depart"), Trip, Player.GetPawn()->GetActorLocation());
        if (HasAcademyTraveller())
        {
            LogHorizon(TEXT("coast_depart"), AcademyTrip, *Player.GetCharacter(), AcademyHealth);
        }
        UGameplayStatics::OpenLevel(&Player, TEXT("/Game/Maps/UpperAirCourse"));
        return;
    }
    Stage = EStage::ToDeck;
    if (HasAcademyOrbitalTraveller())
    {
        LogHorizon(TEXT("orbit_coast_depart"), AcademyTrip, *Player.GetCharacter(), AcademyHealth, TEXT("height_m=0"));
    }
    UE_LOG(LogRiverlightEarthSurvey, Display, TEXT("Riverlight earth event=coast_depart trip=%s height_m=0"),
        *Trip.ToString(EGuidFormats::Digits));
    UGameplayStatics::OpenLevel(&Player, TEXT("/Game/Maps/EarthSurvey"));
}

void URiverlightEarthJourney::DepartDeck(ARiverlightWatchController& Player)
{
    if (Player.GetNetMode() != NM_Standalone)
    {
        return;
    }
    if ((Stage != EStage::OnDeck && Stage != EStage::None) || !ARiverlightEarthSurveyGameMode::PlayerAtInstrument(Player))
    {
        Player.ShowLocalFeedback(TEXT("Approach the instrument on foot to return to the coast."));
        UE_LOG(LogRiverlightEarthSurvey, Display, TEXT("Riverlight earth event=transfer_rejected site=deck reason=terminal_range_or_floor"));
        return;
    }

    if (const auto* Survey = Player.GetWorld()->GetAuthGameMode<ARiverlightEarthSurveyGameMode>())
    {
        const auto* Lunar = Survey->GetLunarJourney();
        if (Survey->HasPendingOrbitalDebrief() || (Lunar && Lunar->HasPendingReturn()))
        {
            Player.ShowLocalFeedback(TEXT("Return to the Kestrel berth and press B to retry saving the debrief."));
            return;
        }
    }
    if (Stage == EStage::None)
    {
        Trip = FGuid::NewGuid(); // A map opened directly can still take the normal coast return.
    }
    Route = ERiverlightJourneySite::EarthDeck;
    Stage = EStage::ToCoast;
    if (HasAcademyOrbitalTraveller())
    {
        if (const auto* Fighter = Cast<ARiverlightDojoFighter>(Player.GetCharacter());
            Fighter && IsAcademyExpeditionEnabled(*Player.GetWorld()))
        {
            AcademyHealth = Fighter->GetHealth();
            LogAcademyExpedition(TEXT("deck_depart"), *Fighter);
        }
        LogHorizon(TEXT("deck_depart"), AcademyTrip, *Player.GetCharacter(), AcademyHealth, TEXT("height_m=400000"));
    }
    UE_LOG(LogRiverlightEarthSurvey, Display, TEXT("Riverlight earth event=deck_depart trip=%s height_m=400000"),
        *Trip.ToString(EGuidFormats::Digits));
    UGameplayStatics::OpenLevel(&Player, TEXT("/Game/Maps/CoastalWatch"));
}

void URiverlightEarthJourney::DepartUpperAir(ARiverlightWatchController& Player)
{
    if (Player.GetNetMode() != NM_Standalone)
    {
        return;
    }
    const auto* Pilot = Cast<ARiverlightUpperAirPilot>(Player.GetPawn());
    if ((Stage != EStage::InUpperAir && Stage != EStage::None) || !Pilot || !Pilot->HasReturnedToAnchor()
        || !IsAt(Player, CoastArrival, InstrumentReachCm))
    {
        Player.ShowLocalFeedback(TEXT("Record the beacon and walk near the coastal marker after landing."));
        UE_LOG(LogRiverlightEarthSurvey, Display,
            TEXT("Riverlight upper route event=transfer_rejected site=course reason=finish_beacon_return_and_reach_terminal"));
        return;
    }

    if (HasAcademyTraveller())
    {
        const double Height = Pilot->GetRecordedBeaconHeightMeters();
        if (!URiverlightAcademyRecord::RecordHorizonSurvey(Height))
        {
            Player.ShowLocalFeedback(TEXT("The beacon reading could not be saved. Press U to retry."));
            return;
        }
        LogHorizon(TEXT("survey_saved"), AcademyTrip, *Pilot, AcademyHealth,
            FString::Printf(TEXT("beacon_height_m=%.3f"), Height));
        bAcademySurveyCompleted = true;
        LogHorizon(TEXT("course_depart"), AcademyTrip, *Pilot, AcademyHealth);
    }
    if (Stage == EStage::None)
    {
        Trip = FGuid::NewGuid();
    }
    Route = ERiverlightJourneySite::UpperAir;
    Stage = EStage::ToCoast;
    LogUpperAirTransfer(TEXT("course_depart"), Trip, Pilot->GetActorLocation());
    UGameplayStatics::OpenLevel(&Player, TEXT("/Game/Maps/CoastalWatch"));
}

void URiverlightEarthJourney::DepartCoastalTraverse(ARiverlightWatchController& Player)
{
    if (!Player.GetWorld()->IsNetMode(NM_Standalone))
    {
        return;
    }
    const auto* Pilot = Cast<ARiverlightCoastalTraversePilot>(Player.GetPawn());
    const auto* Mode = Player.GetWorld()->GetAuthGameMode<ARiverlightCoastalTraverseMode>();
    const bool bCourierReturned = Pilot && Mode && Mode->CanExitAfterCourier(*Pilot);
    const bool bFootRouteComplete = Pilot && Mode && Pilot->CanExitRoute() && Mode->HasArchivedTraverse();
    if ((Stage != EStage::InTraverse && Stage != EStage::None) || (!bFootRouteComplete && !bCourierReturned))
    {
        Player.ShowLocalFeedback(TEXT("Complete either coastal survey before returning."));
        UE_LOG(LogRiverlightEarthSurvey, Display, TEXT("[RiverlightCoastalTraverse] event=route_exit_denied"));
        return;
    }
    if (bCourierReturned)
    {
        Mode->LogCourierReturnWalk(*Pilot);
    }
    if (Stage == EStage::None)
    {
        Trip = FGuid::NewGuid();
    }
    Route = ERiverlightJourneySite::CoastalTraverse;
    Stage = EStage::ToCoast;
    LogTraverseTransfer(TEXT("route_exit"), Trip, Pilot->GetActorLocation(), RiverlightCoastalTraverseCoordinates::PadSpawn(0));
    UGameplayStatics::OpenLevel(&Player, TEXT("/Game/Maps/CoastalWatch"));
}

bool URiverlightEarthJourney::IsReturningToCoast() const
{
    return Stage == EStage::ToCoast;
}

void URiverlightEarthJourney::TrackArrival(APlayerController& Player, ERiverlightJourneySite Site)
{
    const bool bDeck = Site == ERiverlightJourneySite::EarthDeck;
    const bool bCourse = Site == ERiverlightJourneySite::UpperAir;
    const bool bTraverse = Site == ERiverlightJourneySite::CoastalTraverse;
    if (Player.GetNetMode() == NM_Standalone && AcademyStage != EAcademyStage::None)
    {
        if (auto* Character = Player.GetCharacter())
        {
            URiverlightVRoidAppearance::AttachTo(*Character);
        }
        if (AcademyStage == EAcademyStage::ToCoast && Site == ERiverlightJourneySite::Coast)
        {
            TrackAcademyFloor(Player, EAcademyStage::ToCoast);
            return;
        }
    }
    const EStage ExpectedStage = bDeck ? EStage::ToDeck : bCourse ? EStage::ToUpperAir
        : bTraverse ? EStage::ToTraverse : EStage::ToCoast;
    if (Player.GetNetMode() != NM_Standalone || Stage != ExpectedStage)
    {
        return;
    }

    auto* World = Player.GetWorld();
    auto Timer = FTimerDelegate::CreateWeakLambda(&Player,
        [this, &Player, World, ExpectedStage, bDeck, bCourse, bTraverse, Attempts = 0]() mutable
        {
            if (Stage != ExpectedStage)
            {
                World->GetTimerManager().ClearTimer(ArrivalTimer);
                return;
            }
            const FVector Anchor = bDeck ? DeckArrival
                : bTraverse ? RiverlightCoastalTraverseCoordinates::PadSpawn(0) : CoastArrival;
            if (IsAt(Player, Anchor, 45.0)
                && FMath::Abs(Player.GetPawn()->GetActorLocation().Z - Anchor.Z) < 15.0)
            {
                const FVector Position = Player.GetPawn()->GetActorLocation();
                if (Route == ERiverlightJourneySite::CoastalTraverse)
                {
                    LogTraverseTransfer(bTraverse ? TEXT("course_arrival") : TEXT("coast_arrival"), Trip, Position, Anchor);
                }
                else if (Route == ERiverlightJourneySite::UpperAir)
                {
                    LogUpperAirTransfer(bCourse ? TEXT("course_arrival") : TEXT("coast_arrival"), Trip, Position);
                    if (HasAcademyTraveller())
                    {
                        LogHorizon(bCourse ? TEXT("course_arrive") : TEXT("coast_return"), AcademyTrip,
                            *Player.GetCharacter(), AcademyHealth);
                    }
                }
                else
                {
                    UE_LOG(LogRiverlightEarthSurvey, Display,
                        TEXT("Riverlight earth event=%s trip=%s height_m=%d x_cm=%.2f y_cm=%.2f z_cm=%.2f grounded=1 walkable_floor=1"),
                        bDeck ? TEXT("deck_arrival") : TEXT("return_arrival"), *Trip.ToString(EGuidFormats::Digits),
                        bDeck ? 400000 : 0, Position.X, Position.Y, Position.Z);
                    if (HasAcademyOrbitalTraveller() && Route == ERiverlightJourneySite::EarthDeck)
                    {
                        if (auto* Fighter = Cast<ARiverlightDojoFighter>(Player.GetCharacter());
                            bDeck && Fighter && IsAcademyExpeditionEnabled(*World))
                        {
                            Fighter->SetAcademyAirHealth(AcademyHealth);
                            LogAcademyExpedition(TEXT("deck_fit"), *Fighter);
                        }
                        LogHorizon(bDeck ? TEXT("deck_arrive") : TEXT("orbital_coast_return"), AcademyTrip,
                            *Player.GetCharacter(), AcademyHealth, bDeck ? TEXT("height_m=400000") : TEXT("height_m=0"));
                    }
                }
                Stage = bDeck ? EStage::OnDeck : bCourse ? EStage::InUpperAir
                    : bTraverse ? EStage::InTraverse : EStage::None;
                if (auto* Operator = Cast<ARiverlightWatchController>(&Player))
                {
                    Operator->ShowLocalFeedback(bDeck && HasAcademyOrbitalTraveller()
                        ? TEXT("400 km deck. Walk right to the Kestrel berth.") :
                        bDeck ? TEXT("Deck arrival confirmed. Walk to the survey instrument.") :
                        bCourse || bTraverse ? TEXT("Launch pad ready. Press G to lift into hover.") :
                        TEXT("Coastal arrival confirmed. H returns to the Academy."));
                }
                World->GetTimerManager().ClearTimer(ArrivalTimer);
            }
            else if (++Attempts >= 50)
            {
                UE_LOG(LogRiverlightEarthSurvey, Warning, TEXT("Riverlight %s event=arrival_failed site=%s trip=%s"),
                    Route == ERiverlightJourneySite::UpperAir ? TEXT("upper route") : TEXT("earth"),
                    bDeck ? TEXT("deck") : bCourse ? TEXT("course") : bTraverse ? TEXT("traverse") : TEXT("coast"),
                    *Trip.ToString(EGuidFormats::Digits));
                Stage = EStage::None;
                World->GetTimerManager().ClearTimer(ArrivalTimer);
            }
        });
    World->GetTimerManager().SetTimer(ArrivalTimer, MoveTemp(Timer), 0.05f, true);
}

ARiverlightEarthSurveyGameMode::ARiverlightEarthSurveyGameMode()
{
    DefaultPawnClass = ARiverlightSurveyor::StaticClass();
    PlayerControllerClass = ARiverlightWatchController::StaticClass();
    HUDClass = ARiverlightEarthSurveyHUD::StaticClass();
}

void ARiverlightEarthSurveyGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
    Super::InitGame(MapName, Options, ErrorMessage);
    if (ErrorMessage.IsEmpty() && GetNetMode() == NM_Standalone)
    {
        if (ARiverlightLunarCombat::IsEnabled(*GetWorld()))
        {
            DefaultPawnClass = ARiverlightDojoFighter::StaticClass();
        }
        bMoonBase = ARiverlightLunarCombat::IsPursuitEnabled(*GetWorld())
            && FParse::Param(FCommandLine::Get(), TEXT("RiverlightMoonBase"));
        BuildRiverlightEarthSurveyScene(*GetWorld());
        BuildAltitudeRuler();
        BuildOrbitalBerth();
        RunRiverlightGeodesyChecks();
        ApplySample(SampleIndex);
    }
}

void ARiverlightEarthSurveyGameMode::PostLogin(APlayerController* NewPlayer)
{
    Super::PostLogin(NewPlayer);
    if (MoonStart)
    {
        PrepareMoonPractice(*NewPlayer);
    }
    else
    {
        GetGameInstance()->GetSubsystem<URiverlightEarthJourney>()->TrackArrival(*NewPlayer, ERiverlightJourneySite::EarthDeck);
    }
    if (GetNetMode() == NM_Standalone)
    {
        LoadOrbitalBriefing();
        if (LunarJourney)
        {
            LunarJourney->LoadJournal();
        }
    }
}

AActor* ARiverlightEarthSurveyGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
    return IsValid(MoonStart.Get()) ? MoonStart.Get() : Super::ChoosePlayerStart_Implementation(Player);
}

void ARiverlightEarthSurveyGameMode::PrepareMoonPractice(APlayerController& Player)
{
    auto* Fighter = Cast<ARiverlightDojoFighter>(Player.GetPawn());
    if (!Fighter || !LunarJourney || !LunarCombat)
    {
        return;
    }
    auto* Move = Fighter->GetCharacterMovement();
    Move->GravityScale = 162.0 / FMath::Abs(GetWorld()->GetGravityZ());
    GetWorldTimerManager().SetTimer(MoonStartTimer, FTimerDelegate::CreateWeakLambda(Fighter,
        [this, Fighter, &Player, Attempts = 0]() mutable
        {
            if (Player.GetPawn() == Fighter && HasWalkableFloor(Player))
            {
                LunarJourney->RegisterPracticePilot(*Fighter);
                LunarCombat->SetSurfacePilot(*Fighter);
                const FVector Local = Fighter->GetActorLocation() - ARiverlightLunarJourney::GetMoonOrigin();
                UE_LOG(LogRiverlightEarthSurvey, Display,
                    TEXT("[RiverlightMoonBase] event=open pawn_id=%u craft_id=%u x_cm=%.3f y_cm=%.3f z_cm=%.3f gravity_mps2=%.3f grounded=1 walkable=1"),
                    Fighter->GetUniqueID(), OrbitalCraft->GetUniqueID(), Local.X, Local.Y, Local.Z,
                    -Fighter->GetCharacterMovement()->GetGravityZ() * 0.01);
                if (auto* Operator = Cast<ARiverlightWatchController>(&Player))
                {
                    Operator->ShowLocalFeedback(TEXT("Walk to the observatory. E changes the view. G starts personal flight."));
                }
                GetWorldTimerManager().ClearTimer(MoonStartTimer);
            }
            else if (++Attempts >= 40)
            {
                GetWorldTimerManager().ClearTimer(MoonStartTimer);
                UE_LOG(LogRiverlightEarthSurvey, Warning, TEXT("[RiverlightMoonBase] event=start_floor_missing"));
            }
        }), 0.05f, true);
}

bool ARiverlightEarthSurveyGameMode::IsAtMoonObservatory(const APlayerController& Player) const
{
    return bMoonBase && LunarJourney && LunarJourney->IsAtMoon()
        && IsAt(Player, ARiverlightLunarJourney::GetMoonOrigin() + MoonObservatory, MoonObservatoryReachCm);
}

UTexture2D* ARiverlightEarthSurveyGameMode::GetObservatoryImage() const
{
    return ObservatoryImages.IsValidIndex(ObservatoryIndex) ? ObservatoryImages[ObservatoryIndex].Get() : nullptr;
}

const TCHAR* ARiverlightEarthSurveyGameMode::GetObservatoryBody() const
{
    return ObservatoryBodies[ObservatoryIndex].Name;
}

const TCHAR* ARiverlightEarthSurveyGameMode::GetObservatoryCaption() const
{
    return ObservatoryBodies[ObservatoryIndex].Caption;
}

bool ARiverlightEarthSurveyGameMode::PlayerAtInstrument(const APlayerController& Player)
{
    return IsAt(Player, Instrument, InstrumentReachCm);
}

void ARiverlightEarthSurveyGameMode::BuildOrbitalBerth()
{
    UWorld& World = *GetWorld();
    const bool bStartAtMoon = bMoonBase && FParse::Param(FCommandLine::Get(), TEXT("RiverlightMoonBaseStart"));
    const FVector StartBerth = bStartAtMoon ? ARiverlightLunarJourney::GetMoonBerth() : OrbitalDock;
    OrbitalCraft = World.SpawnActor<ARiverlightOrbitalCraft>(StartBerth, FRotator::ZeroRotator);
    OrbitalMission = World.SpawnActor<ARiverlightOrbitalIntercept>(FVector::ZeroVector, FRotator::ZeroRotator);
    if (!OrbitalCraft || !OrbitalMission)
    {
        UE_LOG(LogRiverlightEarthSurvey, Error, TEXT("Riverlight orbit route event=berth_failed"));
        return;
    }
    OrbitalMission->BindEmitter(*OrbitalCraft);
    if (FParse::Param(FCommandLine::Get(), TEXT("RiverlightLunarRoute")))
    {
        LunarJourney = World.SpawnActor<ARiverlightLunarJourney>();
        if (LunarJourney)
        {
            const bool bCombatCourt = ARiverlightLunarCombat::IsEnabled(World);
            LunarJourney->Bind(*OrbitalCraft, OrbitalDock, bCombatCourt, ARiverlightLunarCombat::IsPursuitEnabled(World), bStartAtMoon);
            if (bCombatCourt)
            {
                LunarCombat = World.SpawnActor<ARiverlightLunarCombat>();
                if (LunarCombat)
                {
                    LunarCombat->BindCourt(LunarJourney->GetLunarCourtOrigin(), bMoonBase);
                }
            }
        }
    }
    if (bMoonBase)
    {
        const FVector Origin = ARiverlightLunarJourney::GetMoonOrigin();
        BuildRiverlightMoonBaseScene(World, Origin);
        BuildRiverlightMoonDomeScene(World, Origin);
        if (bStartAtMoon)
        {
            MoonStart = World.SpawnActor<APlayerStart>(Origin + MoonBaseSpawn, FRotator::ZeroRotator);
        }
        for (const FObservatoryBody& Body : ObservatoryBodies)
        {
            const FString FileName = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("LunarObservatory"),
                FString(Body.Name) + TEXT(".jpg"));
            ObservatoryImages.Add(FImageUtils::ImportFileAsTexture2D(FileName));
        }
    }

    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    const FLinearColor PadColor(0.025f, 0.21f, 0.26f);
    const FLinearColor MarkColor(0.23f, 0.88f, 0.89f);
    AddRulerPart(World, Cube, OrbitalBerth + FVector(0, 0, 2.8), FVector(2.35, 1.55, 0.035), PadColor);
    for (const double XOffset : {-82.0, 82.0})
    {
        AddRulerPart(World, Cube, OrbitalBerth + FVector(XOffset, -56, 5), FVector(0.28, 0.032, 0.02), MarkColor);
        AddRulerPart(World, Cube, OrbitalBerth + FVector(XOffset, 56, 5), FVector(0.28, 0.032, 0.02), MarkColor);
    }
    AddRulerPart(World, Cube, OrbitalDock + FVector(0, 0, -45), FVector(3.1, 2.18, 0.07), PadColor);
    for (const double YOffset : {-111.0, 111.0})
    {
        AddRulerPart(World, Cube, OrbitalDock + FVector(0, YOffset, -39), FVector(3.0, 0.046, 0.045), MarkColor);
    }
    if (auto* Sign = World.SpawnActor<ATextRenderActor>(OrbitalBerth + FVector(100, 6, 80), FRotator(0, 180, 0)))
    {
        auto* Text = Sign->GetTextRender();
        Text->SetText(NSLOCTEXT("RiverlightOrbitalBerth", "BoardingSign", "INTERCEPTOR  /  B"));
        Text->SetHorizontalAlignment(EHTA_Center);
        Text->SetWorldSize(21.f);
        Text->SetTextRenderColor(FColor(183, 241, 245));
    }
    if (URiverlightVRoidAppearance::IsKeelguardEnabled(World))
    {
        const FVector ServicePosition = OrbitalBerth + FVector(148, 52, 0);
        const FLinearColor FrameColor(0.075f, 0.098f, 0.105f);
        const FLinearColor CopperColor(0.69f, 0.29f, 0.10f);
        AddRulerPart(World, Cube, ServicePosition + FVector(0, 0, 7), FVector(0.54, 1.11, 0.14), FrameColor);
        AddRulerPart(World, Cube, ServicePosition + FVector(0, 0, 44), FVector(0.29, 0.92, 0.71), PadColor);
        AddRulerPart(World, Cube, ServicePosition + FVector(-4, 0, 85), FVector(0.40, 1.02, 0.13), CopperColor);
        if (auto* Sign = World.SpawnActor<ATextRenderActor>(ServicePosition + FVector(-25, 0, 105), FRotator(0, 180, 0)))
        {
            auto* Text = Sign->GetTextRender();
            Text->SetText(NSLOCTEXT("RiverlightOrbitalBerth", "KeelguardServiceSign", "KEELGUARD  /  I"));
            Text->SetHorizontalAlignment(EHTA_Center);
            Text->SetWorldSize(13.f);
            Text->SetTextRenderColor(FColor(246, 197, 134));
        }
    }
}

void ARiverlightEarthSurveyGameMode::LoadOrbitalBriefing()
{
    const auto* Record = URiverlightAcademyRecord::LoadCurrent();
    bOrbitalRecorded = Record && Record->bOrbitalInterceptCompleted;
    const int32 Equipment = Record ? int32(Record->bBladeCompleted) + int32(Record->bPulseCompleted) : 0;
    UE_LOG(LogRiverlightEarthSurvey, Display,
        TEXT("Riverlight orbit route event=deck_profile slot=%s orbital=%d sky=%d forms=%d equipment_lessons=%d aircraft=%d"),
        *URiverlightAcademyRecord::GetSlotName(), bOrbitalRecorded, Record && Record->bSkyCourtCompleted,
        Record && Record->bFormsCompleted, Equipment, Record && Record->bAircraftCompleted);
}

bool ARiverlightEarthSurveyGameMode::PlayerAtOrbitalBerth(const APlayerController& Player) const
{
    return OrbitalCraft && OrbitalMission && IsAt(Player, GetOrbitalWalkAnchor(), OrbitalBoardReachCm);
}

FVector ARiverlightEarthSurveyGameMode::GetOrbitalWalkAnchor() const
{
    return LunarJourney && LunarJourney->IsAtMoon() ? LunarJourney->GetLunarWalkAnchor() : OrbitalBerth;
}

bool ARiverlightEarthSurveyGameMode::UseLunarTransfer(ARiverlightWatchController& Player)
{
    if (!LunarJourney)
    {
        return false;
    }
    const bool bAboutToDepartEarth = !LunarJourney->IsAtMoon() && !LunarJourney->IsInTransit();
    const bool bHandled = LunarJourney->UseTransfer(Player, OrbitalPilot);
    if (bAboutToDepartEarth && LunarJourney->IsInTransit() && LunarCombat)
    {
        LunarCombat->BeginNewPursuitVisit();
    }
    return bHandled;
}

bool ARiverlightEarthSurveyGameMode::FileLunarReturn(const ACharacter& Pilot)
{
    if (!LunarJourney || !LunarJourney->FileReturn(Pilot))
    {
        return false;
    }
    GetGameInstance()->GetSubsystem<URiverlightEarthJourney>()->ReportLunarDebrief(
        Pilot, *OrbitalCraft, LunarJourney->HasPursuitFromCurrentVisit());
    return true;
}

ARiverlightLunarCombat* ARiverlightEarthSurveyGameMode::GetLunarCombat() const
{
    return LunarJourney && LunarJourney->IsAtMoon() ? LunarCombat.Get() : nullptr;
}

void ARiverlightEarthSurveyGameMode::ServiceKeelguard(ARiverlightWatchController& Player)
{
    if (!OrbitalCraft || !URiverlightVRoidAppearance::IsKeelguardEnabled(*GetWorld()))
    {
        return;
    }
    const bool bAboard = Player.GetPawn() == OrbitalCraft;
    auto* Walker = bAboard ? OrbitalPilot.Get() : Player.GetCharacter();
    auto* Armor = Walker ? Walker->FindComponentByClass<URiverlightKeelguard>() : nullptr;
    if (!Armor || !Armor->IsShowing())
    {
        return;
    }
    const bool bGrounded = HasWalkableFloor(Player);
    const bool bAtService = IsAt(Player, OrbitalBerth, OrbitalBoardReachCm);
    if (bAboard || !bAtService || !Armor->IsWorn())
    {
        const TCHAR* Reason = bAboard ? TEXT("aboard") : !bAtService ? TEXT("range_or_floor") : TEXT("already_ready");
        Player.ShowLocalFeedback(bAboard ? TEXT("Dock and step onto the berth to refit Keelguard.")
            : !bAtService ? TEXT("Use the Keelguard stand on the orbital berth.") : TEXT("Keelguard shell is ready."));
        UE_LOG(LogRiverlightEarthSurvey, Display,
            TEXT("[RiverlightKeelguard] event=repair_denied reason=%s pawn_id=%u craft_id=%u map=%s worn=%d grounded=%d"),
            Reason, Walker->GetUniqueID(), OrbitalCraft->GetUniqueID(), *GetWorld()->GetMapName(), Armor->IsWorn(), bGrounded);
        return;
    }
    Armor->SetWorn(false);
    GetGameInstance()->GetSubsystem<URiverlightEarthJourney>()->SetKeelguardWorn(false);
    Player.ShowLocalFeedback(TEXT("Keelguard outer plate replaced."));
    UE_LOG(LogRiverlightEarthSurvey, Display,
        TEXT("[RiverlightKeelguard] event=repair pawn_id=%u craft_id=%u map=%s worn=0 grounded=1"),
        Walker->GetUniqueID(), OrbitalCraft->GetUniqueID(), *GetWorld()->GetMapName());
}

void ARiverlightEarthSurveyGameMode::BoardOrLeaveOrbitalCraft(ARiverlightWatchController& Player)
{
    if (GetNetMode() != NM_Standalone || !OrbitalCraft || !OrbitalMission)
    {
        return;
    }
    if (Player.GetPawn() == OrbitalCraft)
    {
        LeaveOrbitalCraft(Player);
        return;
    }
    auto* WalkingPilot = Player.GetCharacter();
    if (!WalkingPilot || !PlayerAtOrbitalBerth(Player))
    {
        Player.ShowLocalFeedback(TEXT("Walk to the marked interceptor berth on the starboard side."));
        UE_LOG(LogRiverlightEarthSurvey, Display, TEXT("Riverlight orbit route event=board_rejected reason=range_or_floor"));
        return;
    }
    if (HasPendingOrbitalDebrief())
    {
        const bool bSaved = SaveOrbitalDebrief(*WalkingPilot);
        Player.ShowLocalFeedback(bSaved ? TEXT("Earth corridor cleared. Debrief recorded.")
            : TEXT("Debrief could not save. Press B to retry."));
        return;
    }
    if (LunarJourney && LunarJourney->HasPendingReturn())
    {
        const bool bSaved = FileLunarReturn(*WalkingPilot);
        Player.ShowLocalFeedback(bSaved ? TEXT("Lunar survey filed. B boards the Kestrel for another flight.")
            : TEXT("Lunar survey could not save. Press B to retry."));
        return;
    }
    if (!OrbitalCraft->IsDocked() || OrbitalPilot)
    {
        return;
    }

    const FVector Start = WalkingPilot->GetActorLocation();
    Player.Possess(OrbitalCraft);
    if (Player.GetPawn() != OrbitalCraft)
    {
        Player.Possess(WalkingPilot);
        Player.ShowLocalFeedback(TEXT("The interceptor seat is unavailable."));
        return;
    }
    OrbitalPilot = WalkingPilot;
    if (auto* Combat = GetLunarCombat())
    {
        if (Combat->HasCompleted() && Combat->IsPursuit())
        {
            LunarJourney->MarkPursuitCompleted();
        }
        else if (Combat->HasCompleted())
        {
            LunarJourney->MarkCombatCompleted();
        }
        Combat->LeaveSurface();
    }
    if (LunarJourney && !LunarJourney->IsAtMoon())
    {
        DeckGravityScale = WalkingPilot->GetCharacterMovement()->GravityScale;
    }
    WalkingPilot->StopJumping();
    WalkingPilot->SetBase(static_cast<UPrimitiveComponent*>(nullptr));
    WalkingPilot->GetCharacterMovement()->StopMovementImmediately();
    WalkingPilot->GetCharacterMovement()->SetMovementMode(MOVE_None);
    WalkingPilot->SetActorEnableCollision(false);
    WalkingPilot->SetActorHiddenInGame(true);
    OrbitalCraft->ClearFlightInput();
    Player.SetControlRotation(FRotator::ZeroRotator);
    Player.ShowLocalFeedback(LunarJourney ? TEXT("Boarded. Press G to launch the Kestrel.")
        : TEXT("Boarded. Press G to launch the interceptor."));
    // PlayerAtOrbitalBerth verified the floor before possession disabled the walking motor.
    GetGameInstance()->GetSubsystem<URiverlightEarthJourney>()->ReportOrbitalSeat(*WalkingPilot, *OrbitalCraft, true);
    if (LunarJourney)
    {
        LunarJourney->LogSeat(*WalkingPilot, true);
    }
    UE_LOG(LogRiverlightEarthSurvey, Display,
        TEXT("Riverlight orbit route event=board grounded=1 walkable=1 pilot_hidden=%d distance_cm=%.3f x_cm=%.3f y_cm=%.3f z_cm=%.3f"),
        WalkingPilot->IsHidden(), FVector::Dist2D(Start, OrbitalBerth), Start.X, Start.Y, Start.Z);
}

void ARiverlightEarthSurveyGameMode::LeaveOrbitalCraft(ARiverlightWatchController& Player)
{
    if (!OrbitalCraft->IsDocked() || !OrbitalPilot)
    {
        Player.ShowLocalFeedback(TEXT("Recover the craft at its berth before leaving the seat."));
        UE_LOG(LogRiverlightEarthSurvey, Display, TEXT("Riverlight orbit route event=disembark_rejected reason=undocked"));
        return;
    }
    ACharacter* WalkingPilot = OrbitalPilot;
    auto* Movement = WalkingPilot->GetCharacterMovement();
    const auto* Capsule = WalkingPilot->GetCapsuleComponent();
    const double Radius = Capsule->GetScaledCapsuleRadius();
    const double HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
    const ECollisionChannel Channel = Capsule->GetCollisionObjectType();
    const FCollisionResponseParams Responses(Capsule->GetCollisionResponseToChannels());
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(RiverlightOrbitalDisembark), false, WalkingPilot);
    FHitResult Ground;
    const FVector WalkAnchor = GetOrbitalWalkAnchor();
    if (!GetWorld()->LineTraceSingleByChannel(Ground, WalkAnchor + FVector(0, 0, 190),
            WalkAnchor - FVector(0, 0, 35), Channel, Query, Responses) || !Movement->IsWalkable(Ground))
    {
        Player.ShowLocalFeedback(TEXT("The berth has no walkable floor. Remain aboard."));
        return;
    }
    const FVector Exit(WalkAnchor.X, WalkAnchor.Y, Ground.ImpactPoint.Z + HalfHeight + 2.15);
    if (GetWorld()->OverlapBlockingTestByChannel(Exit, FQuat::Identity, Channel,
            FCollisionShape::MakeCapsule(Radius + 3.0, HalfHeight), Query, Responses))
    {
        Player.ShowLocalFeedback(TEXT("The berth is blocked. Remain aboard."));
        return;
    }
    Player.Possess(WalkingPilot);
    if (Player.GetPawn() != WalkingPilot)
    {
        Player.Possess(OrbitalCraft);
        return;
    }
    WalkingPilot->SetActorLocationAndRotation(Exit, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
    WalkingPilot->SetActorEnableCollision(true);
    WalkingPilot->SetActorHiddenInGame(false);
    if (LunarJourney)
    {
        Movement->GravityScale = LunarJourney->IsAtMoon()
            ? static_cast<float>(162.0 / FMath::Abs(GetWorld()->GetGravityZ())) : DeckGravityScale;
    }
    Movement->SetMovementMode(MOVE_Walking);
    Movement->FindFloor(Exit, Movement->CurrentFloor, false);
    Player.SetControlRotation(FRotator::ZeroRotator);
    OrbitalPilot = nullptr;

    if (LunarJourney)
    {
        LunarJourney->LogSeat(*WalkingPilot, false);
        GetGameInstance()->GetSubsystem<URiverlightEarthJourney>()->ReportOrbitalSeat(*WalkingPilot, *OrbitalCraft, false);
        if (LunarJourney->IsAtMoon())
        {
            if (auto* Fighter = Cast<ARiverlightDojoFighter>(WalkingPilot); Fighter && LunarCombat)
            {
                LunarCombat->SetSurfacePilot(*Fighter);
            }
            Player.ShowLocalFeedback(TEXT("Walk forward to the amber station. Press E to sample lunar gravity."));
        }
        else
        {
            Player.ShowLocalFeedback(FileLunarReturn(*WalkingPilot) ? TEXT("Lunar result filed. Walk to the Earth instrument and press O for the coast.")
                : LunarJourney->HasPendingReturn() ? TEXT("Lunar survey could not save. Press B to retry.")
                : TEXT("Back on the 400 km deck."));
        }
        return;
    }

    const bool bCompleted = OrbitalMission->WasDeflected() && OrbitalMission->HasClearedCorridor();
    if (bCompleted)
    {
        PendingOrbitalClearanceM = OrbitalMission->GetCrossingClearanceM();
        PendingOrbitalRadiusM = OrbitalMission->GetProtectedRadiusM();
    }
    const bool bRecorded = bCompleted && SaveOrbitalDebrief(*WalkingPilot);
    OrbitalMission->EndSortie();
    Player.ShowLocalFeedback(bRecorded ? TEXT("Earth corridor cleared. Debrief recorded.")
        : HasPendingOrbitalDebrief() ? TEXT("Debrief could not save. Press B to retry.") : TEXT("Back on deck. B opens another sortie."));
    GetGameInstance()->GetSubsystem<URiverlightEarthJourney>()->ReportOrbitalSeat(*WalkingPilot, *OrbitalCraft, false);
    UE_LOG(LogRiverlightEarthSurvey, Display,
        TEXT("Riverlight orbit route event=disembark grounded=%d walkable=%d x_cm=%.3f y_cm=%.3f z_cm=%.3f completed=%d recorded=%d"),
        Movement->IsMovingOnGround(), Movement->CurrentFloor.IsWalkableFloor(), Exit.X, Exit.Y, Exit.Z, bCompleted, bRecorded);
}

bool ARiverlightEarthSurveyGameMode::SaveOrbitalDebrief(const ACharacter& Pilot)
{
    if (!Pilot.GetCharacterMovement()->CurrentFloor.IsWalkableFloor()
        || !URiverlightAcademyRecord::RecordOrbitalDebrief(PendingOrbitalClearanceM, PendingOrbitalRadiusM))
    {
        return false;
    }
    bOrbitalRecorded = true;
    GetGameInstance()->GetSubsystem<URiverlightEarthJourney>()->ReportOrbitalDebrief(
        Pilot, *OrbitalCraft, PendingOrbitalClearanceM, PendingOrbitalRadiusM);
    PendingOrbitalClearanceM = -1.0;
    PendingOrbitalRadiusM = 0.0;
    return true;
}

void ARiverlightEarthSurveyGameMode::ToggleOrbitalFlight(ARiverlightWatchController& Player)
{
    if (!OrbitalCraft || !OrbitalMission || Player.GetPawn() != OrbitalCraft)
    {
        return;
    }
    const bool bLaunching = OrbitalCraft->IsDocked();
    if (!OrbitalCraft->ToggleLaunchOrDock())
    {
        return;
    }
    if (bLaunching && !LunarJourney)
    {
        OrbitalMission->BeginSortie(OrbitalDock);
    }
    Player.ShowLocalFeedback(OrbitalCraft->GetFlightStatus());
}

void ARiverlightEarthSurveyGameMode::FireOrbitalPulse(ARiverlightWatchController& Player)
{
    if (LunarJourney)
    {
        Player.ShowLocalFeedback(TEXT("The Kestrel is on a lunar survey flight."));
        return;
    }
    if (!OrbitalCraft || !OrbitalMission || Player.GetPawn() != OrbitalCraft || !OrbitalCraft->IsAirborne())
    {
        Player.ShowLocalFeedback(TEXT("Board and launch the interceptor before firing."));
        UE_LOG(LogRiverlightEarthSurvey, Display, TEXT("Riverlight orbit route event=fire_rejected reason=not_in_flight"));
        return;
    }
    Player.ShowLocalFeedback(OrbitalMission->TryFire(OrbitalCraft->GetFireOrigin(), OrbitalCraft->GetFireDirection()));
}

void ARiverlightEarthSurveyGameMode::SelectSample(ARiverlightWatchController& Player, int32 Direction)
{
    if (Player.GetNetMode() != NM_Standalone)
    {
        return;
    }
    if (LunarJourney && LunarJourney->IsAtMoon())
    {
        if (Direction > 0 && IsAtMoonObservatory(Player))
        {
            ObservatoryIndex = (ObservatoryIndex + 1) % UE_ARRAY_COUNT(ObservatoryBodies);
            const auto* Image = GetObservatoryImage();
            const FVector Local = Player.GetPawn()->GetActorLocation() - ARiverlightLunarJourney::GetMoonOrigin();
            UE_LOG(LogRiverlightEarthSurvey, Display,
                TEXT("[RiverlightMoonBase] event=observation pawn_id=%u body=%s image=%d width=%d height=%d range_cm=%.3f"),
                Player.GetPawn()->GetUniqueID(), GetObservatoryBody(), Image != nullptr,
                Image ? Image->GetSizeX() : 0, Image ? Image->GetSizeY() : 0, FVector::Dist2D(Local, MoonObservatory));
            Player.ShowLocalFeedback(FString::Printf(TEXT("%s view selected. E changes the view."), GetObservatoryBody()));
            return;
        }
        if (Direction > 0)
        {
            LunarJourney->UseSurfaceInstrument(Player);
        }
        return;
    }
    if (!PlayerAtInstrument(Player))
    {
        Player.ShowLocalFeedback(TEXT("Approach the instrument on foot to select a sample."));
        UE_LOG(LogRiverlightEarthSurvey, Display, TEXT("Riverlight earth event=sample_rejected reason=instrument_range_or_floor"));
        return;
    }

    const int32 NextIndex = FMath::Clamp(SampleIndex + Direction, 0, UE_ARRAY_COUNT(Samples) - 1);
    if (NextIndex != SampleIndex)
    {
        ApplySample(NextIndex);
        Player.ShowLocalFeedback(FString::Printf(TEXT("%s selected at %.0f km."), GetSampleLabel(), GetHeightKm()));
    }
}

void ARiverlightEarthSurveyGameMode::ApplySample(int32 Index)
{
    FEnuFrame Coast;
    FVector3d Position;
    if (!TryMakeEnuFrame(CoastalSurfaceAnchor, Coast) || !TryGeodeticToEcef(Samples[Index], Position))
    {
        UE_LOG(LogRiverlightEarthSurvey, Error, TEXT("Riverlight earth event=invalid_sample index=%d"), Index);
        return;
    }
    SampleIndex = Index;
    EcefMeters = Position;
    EnuMeters = Coast.EcefToEnuMeters(Position);
    CentralGravity = EarthGravitationalParameter / Position.SquaredLength();
    bHasValidSample = true;
    if (RulerMarker)
    {
        RulerMarker->SetActorLocation(FVector(-100.0 + GetHeightKm(), 273, 92));
    }
    UE_LOG(LogRiverlightEarthSurvey, Display,
        TEXT("Riverlight earth event=sample site=deck kind=%s height_m=%.0f lat_deg=%.2f lon_deg=%.2f ecef_x_m=%.3f ecef_y_m=%.3f ecef_z_m=%.3f enu_e_m=%.3f enu_n_m=%.3f enu_u_m=%.3f central_g_m_s2=%.6f"),
        SampleIds[Index], Samples[Index].HeightMeters, Samples[Index].LatitudeDegrees, Samples[Index].LongitudeDegrees,
        EcefMeters.X, EcefMeters.Y, EcefMeters.Z, EnuMeters.X, EnuMeters.Y, EnuMeters.Z, CentralGravity);
}

double ARiverlightEarthSurveyGameMode::GetHeightKm() const { return Samples[SampleIndex].HeightMeters / 1000.0; }

const TCHAR* ARiverlightEarthSurveyGameMode::GetSampleLabel() const { return SampleLabels[SampleIndex]; }

void ARiverlightEarthSurveyGameMode::BuildAltitudeRuler()
{
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    const FLinearColor Frame(0.05f, 0.31f, 0.32f);
    const FLinearColor ScaleMarks(0.24f, 0.81f, 0.83f);
    AddRulerPart(*GetWorld(), Cube, FVector(100, 273, 71), FVector(4.12, 0.13, 0.08), ScaleMarks);
    for (const FGeodeticCoordinate& Sample : Samples)
    {
        AddRulerPart(*GetWorld(), Cube, FVector(-100 + Sample.HeightMeters / 1000.0, 273, 35),
            FVector(0.12, 0.18, 0.70), Frame);
    }
    RulerMarker = AddRulerPart(*GetWorld(), Sphere, FVector(300, 273, 92), FVector(0.27), FLinearColor(1.0f, 0.58f, 0.15f));
}

void ARiverlightEarthSurveyHUD::DrawHUD()
{
    Super::DrawHUD();
    const auto* Player = Cast<ARiverlightWatchController>(GetOwningPlayerController());
    const auto* Survey = GetWorld()->GetAuthGameMode<ARiverlightEarthSurveyGameMode>();
    if (!Canvas || !Player || !Survey || !Survey->HasValidSample())
    {
        return;
    }

    const float Scale = Canvas->SizeY / 720.f;
    const float Margin = 22 * Scale;
    const float Left = Margin + 13 * Scale;
    const FLinearColor Back(0.014f, 0.037f, 0.061f, 0.91f);
    const FLinearColor Cream(0.92f, 0.97f, 1.0f);
    const FLinearColor Cyan(0.49f, 0.90f, 1.0f);
    const FLinearColor Amber(1.0f, 0.79f, 0.45f);
    UFont* Font = GEngine->GetLargeFont();
    const float Panel = FMath::Min(515 * Scale, Canvas->SizeX - 2 * Margin);
    const auto* Journey = GetGameInstance()->GetSubsystem<URiverlightEarthJourney>();
    const bool bAcademyOrbit = Journey->HasAcademyOrbitalTraveller();
    const auto* Craft = Cast<ARiverlightOrbitalCraft>(Player->GetPawn());
    const auto* Lunar = Survey->GetLunarJourney();
    const auto* Combat = Survey->GetLunarCombat();
    if (Lunar && (Craft || Lunar->IsAtMoon()))
    {
        const bool bTransit = Lunar->IsInTransit();
        const bool bMoon = Lunar->IsAtMoon();
        const bool bPursuit = Combat && Combat->IsPursuit();
        const bool bActive = Combat && Combat->IsActiveFor(*Player);
        const bool bBase = bMoon && Survey->HasMoonBase();
        const bool bBasePilot = bBase && Combat && Combat->CanFlyFromBase(*Player);
        const auto* Fighter = bActive || bBasePilot ? Cast<ARiverlightDojoFighter>(Player->GetPawn()) : nullptr;
        const auto* Flight = Fighter ? Fighter->GetDojoFlight() : nullptr;
        const bool bFlying = Flight && Flight->IsInFlight();
        const float Height = (bTransit ? 150 : 115) * Scale;
        DrawRect(Back, Margin, Margin, Panel, Height);
        DrawRect(bMoon ? Amber : Cyan, Margin, Margin, 3 * Scale, Height);
        const TCHAR* Title = bTransit ? TEXT("Kestrel  |  Earth–Moon transfer")
            : bMoon ? (Combat && !Craft ? (bBase && !bActive ? TEXT("Moon  |  Lunar Bastion")
                : bPursuit ? TEXT("Moon  |  Far Reach Ridge") : TEXT("Moon  |  Lunar Spar Court"))
                : TEXT("Moon  |  Survey landing site"))
            : TEXT("Kestrel  |  Earth Survey");
        DrawText(Title, Cream, Left, Margin + 8 * Scale, Font, 1.37f * Scale);
        if (bTransit)
        {
            const auto& Reading = Lunar->GetTransfer();
            const double TotalKm = RiverlightLunarTransfer::Sample(0.0, true).RemainingKm;
            DrawText(FString::Printf(TEXT("%s  |  %.1f km/s  |  %.1f modeled hours"),
                Reading.ElapsedModelSeconds < RiverlightLunarTransfer::DurationModelSeconds() * 0.5 ? TEXT("Accelerating") : TEXT("Braking"),
                Reading.SpeedKmS, Reading.ElapsedModelSeconds / 3600.0), Cyan, Left, Margin + 41 * Scale, Font, 0.99f * Scale);
            DrawText(FString::Printf(TEXT("Earth center %.0f km   |   Moon center %.0f km"),
                Reading.EarthCenterKm, Reading.MoonCenterKm), Cream, Left, Margin + 70 * Scale, Font, 0.95f * Scale);
            DrawText(FString::Printf(TEXT("%.0f km to approach   |   Model time x2400"), Reading.RemainingKm),
                Cream, Left, Margin + 96 * Scale, Font, 0.95f * Scale);
            DrawRect(FLinearColor(0.18f, 0.24f, 0.31f), Left, Margin + 129 * Scale, Panel - 26 * Scale, 6 * Scale);
            DrawRect(Amber, Left, Margin + 129 * Scale, (Panel - 26 * Scale) * (1.0 - Reading.RemainingKm / TotalKm), 6 * Scale);
        }
        else if (Craft)
        {
            DrawText(FString::Printf(TEXT("%s  |  %.1f m/s"),
                bMoon ? TEXT("Lunar local flight") : TEXT("400 km Earth deck"), Craft->GetSpeedMps()),
                Cyan, Left, Margin + 43 * Scale, Font, 1.00f * Scale);
            DrawText(Craft->IsDocked() ? TEXT("Docked  |  G Launch  /  B Exit") : Craft->GetFlightStatus(),
                Cream, Left, Margin + 75 * Scale, Font, 0.95f * Scale);
        }
        else if (bPursuit && Fighter && Combat->GetSkyCombat())
        {
            const auto* Sky = Combat->GetSkyCombat();
            const double RangeM = FVector::Distance(Fighter->GetActorLocation(), Sky->GetRivalPosition()) * 0.01;
            const bool bLocked = Sky->HasPursuitTargetLock();
            DrawText(FString::Printf(TEXT("Ironreed %d HP   |   Rival %d HP   |   %.1f m"),
                Fighter->GetHealth(), Sky->GetRivalHealth(), RangeM), Cyan, Left, Margin + 43 * Scale, Font, 1.02f * Scale);
            const TCHAR* Tracking = bLocked ? TEXT("Locked") : Sky->IsAimAssisted() ? TEXT("Seeking") : TEXT("Q Track");
            DrawText(bFlying ? FString::Printf(TEXT("%.1f m above launch   |   %.1f m/s   |   %s"),
                Flight->GetHeightM(), Flight->GetAirspeedMps(), Tracking)
                : FString(TEXT("G Lift   |   Follow the rival to the east recovery pad")),
                Cream, Left, Margin + 75 * Scale, Font, 0.94f * Scale);
            if (bFlying && Sky->HasPursuitLineOfSight())
            {
                const FVector Screen = Project(Sky->GetRivalPosition() + FVector(0, 0, 105));
                if (Screen.Z > 0 && Screen.X > Margin && Screen.X < Canvas->SizeX - Margin
                    && Screen.Y > Margin && Screen.Y < Canvas->SizeY - Margin)
                {
                    const FLinearColor Signal = bLocked ? Cyan : Amber;
                    const float Radius = 7.f * Scale;
                    DrawLine(Screen.X - Radius, Screen.Y, Screen.X, Screen.Y + Radius, Signal, 1.8f * Scale);
                    DrawLine(Screen.X + Radius, Screen.Y, Screen.X, Screen.Y + Radius, Signal, 1.8f * Scale);
                }
            }
        }
        else if (Fighter && Combat->GetSkyCombat() && Combat->GetGroundRival())
        {
            const auto* Sky = Combat->GetSkyCombat();
            const int32 RivalHealth = bFlying ? Sky->GetRivalHealth() : Combat->GetGroundRival()->GetHealth();
            DrawText(FString::Printf(TEXT("Ironreed %d HP   |   %s partner %d HP"), Fighter->GetHealth(),
                bFlying ? TEXT("Air") : TEXT("Ground"), RivalHealth),
                Cyan, Left, Margin + 43 * Scale, Font, 1.02f * Scale);
            DrawText(bFlying ? FString::Printf(TEXT("%.1f m above launch   |   %.1f m/s   |   Aim %s"),
                Flight->GetHeightM(), Flight->GetAirspeedMps(), Sky->IsAimAssisted() ? TEXT("on") : TEXT("off"))
                : FString(TEXT("Lunar gravity 1.62 m/s^2   |   Jab and kick, then lift")), Cream, Left, Margin + 75 * Scale, Font, 0.93f * Scale);
        }
        else if (bBasePilot && !bActive)
        {
            DrawText(bFlying ? FString::Printf(TEXT("%.1f m above launch  |  %.1f m/s"),
                Flight->GetHeightM(), Flight->GetAirspeedMps()) : FString(TEXT("Surface gravity 1.62 m/s^2")),
                Cyan, Left, Margin + 43 * Scale, Font, 1.02f * Scale);
            DrawText(bFlying ? TEXT("G assists landing on clear ground")
                : TEXT("G Personal flight   |   B Boards at Kestrel berth"), Cream, Left, Margin + 75 * Scale, Font, 0.93f * Scale);
        }
        else
        {
            DrawText(TEXT("Surface gravity 1.62 m/s^2"), Cyan, Left, Margin + 43 * Scale, Font, 1.02f * Scale);
            DrawText(bPursuit && Combat->HasCompleted() ? TEXT("Pursuit complete. The Kestrel is west of the ridge.")
                : bPursuit && Lunar->HasSurfaceSample() ? TEXT("Head east past the court. Press T at the ridge gate.")
                : Combat && Combat->HasCompleted() ? TEXT("Spar complete. Return to the berth.")
                : Combat && Lunar->HasSurfaceSample() ? TEXT("Follow the cyan marks. Press T at the court.")
                : Lunar->HasSurfaceSample() ? TEXT("Gravity recorded. Return to the berth.")
                : TEXT("Walk to the amber survey station."), Cream, Left, Margin + 75 * Scale, Font, 0.93f * Scale);
        }
        const float Bottom = Canvas->SizeY - 87 * Scale;
        const float ControlPanel = FMath::Min(770 * Scale, Canvas->SizeX - 2 * Margin);
        DrawRect(Back, Margin, Bottom, ControlPanel, 65 * Scale);
        DrawText(bTransit ? TEXT("Transfer course active  |  Local controls resume at approach")
            : Craft ? (Craft->IsDocked()
                ? TEXT("Docked   |   B Exit to surface   |   G Launch")
                : TEXT("WASD Thrust   Space / C Up / down   Ctrl Brake   G Recover   O Transfer"))
                : bFlying ? TEXT("WASD Fly   Space/C Rise/descend   Shift Boost   Ctrl Brake   G Land")
                : bActive ? (bPursuit ? TEXT("WASD Move   Space Jump   G Lift   B Board at berth   R Reset")
                    : TEXT("WASD Move   J Jab   K Kick   RMB Guard   Q Partner pressure   G Lift   R Reset"))
                : TEXT("WASD Walk   E Sample   Space Jump   B Board at berth"),
            Cream, Left, Bottom + 8 * Scale, Font, 0.94f * Scale);
        const FString Feedback = Player->GetOperatorFeedback();
        if (!Feedback.IsEmpty())
        {
            DrawText(Feedback, Cyan, Left, Bottom + 34 * Scale, Font, 0.94f * Scale);
        }
        else if (Craft && !bTransit && Craft->IsManualFlight())
        {
            DrawText(TEXT("Fly 12 m clear on heading 000, then brake below 3 m/s to transfer."),
                Amber, Left, Bottom + 34 * Scale, Font, 0.94f * Scale);
        }
        else if (bFlying)
        {
            DrawText(bBasePilot && !bActive ? TEXT("Land before approaching the Kestrel berth or observatory.")
                : bPursuit && Combat->HasCompleted() ? TEXT("The Kestrel berth is west, near the amber instrument.")
                : TEXT("J Close strike   E Pulse   RMB Guard   Q Aim assist   P Partner pressure"),
                Cyan, Left, Bottom + 34 * Scale, Font, 0.94f * Scale);
        }
        if (Survey->IsAtMoonObservatory(*Player))
        {
            const float ArtWidth = FMath::Min(336 * Scale, Canvas->SizeX * 0.32f);
            const float ArtX = Canvas->SizeX - Margin - ArtWidth - 24 * Scale;
            const float ArtY = Margin + 51 * Scale;
            auto* Image = Survey->GetObservatoryImage();
            const float ArtHeight = Image ? ArtWidth * Image->GetSizeY() / Image->GetSizeX() : 110 * Scale;
            DrawRect(Back, ArtX, Margin, ArtWidth + 24 * Scale, ArtHeight + 93 * Scale);
            DrawRect(Cyan, ArtX, Margin, 3 * Scale, ArtHeight + 93 * Scale);
            DrawText(FString::Printf(TEXT("%s  |  Observatory"), Survey->GetObservatoryBody()),
                Cream, ArtX + 12 * Scale, Margin + 9 * Scale, Font, 1.15f * Scale);
            if (Image)
            {
                DrawTexture(Image, ArtX + 12 * Scale, ArtY, ArtWidth, ArtHeight, 0, 0, 1, 1);
            }
            else
            {
                DrawText(TEXT("Image unavailable"), Amber, ArtX + 12 * Scale, ArtY + 27 * Scale, Font, 1.0f * Scale);
            }
            DrawText(Survey->GetObservatoryCaption(), Cream, ArtX + 12 * Scale, ArtY + ArtHeight + 2 * Scale, Font, 0.68f * Scale);
            DrawText(TEXT("E Change view"), Cyan, ArtX + 12 * Scale, ArtY + ArtHeight + 20 * Scale, Font, 0.85f * Scale);
        }
        return;
    }
    if (Craft)
    {
        const auto* Mission = Survey->GetOrbitalMission();
        const bool bClear = Mission && Mission->HasClearedCorridor();
        DrawRect(Back, Margin, Margin, Panel, 118 * Scale);
        DrawRect(bClear ? Cyan : Amber, Margin, Margin, 3 * Scale, 118 * Scale);
        const FString Title = bAcademyOrbit ? FString::Printf(TEXT("Kestrel  |  Ironreed %d HP"), Journey->GetAcademyHealth())
            : TEXT("Kestrel Interceptor");
        DrawText(Title, Cream, Left, Margin + 8 * Scale, Font, 1.44f * Scale);
        DrawText(FString::Printf(TEXT("400 km orbital reference  |  Relative speed %.1f m/s"), Craft->GetSpeedMps()),
            Cyan, Left, Margin + 48 * Scale, Font, 0.99f * Scale);
        DrawText(Craft->GetFlightStatus(), Cream, Left, Margin + 81 * Scale, Font, 0.99f * Scale);

        const float Bottom = Canvas->SizeY - 129 * Scale;
        const float Width = FMath::Min(754 * Scale, Canvas->SizeX - 2 * Margin);
        DrawRect(Back, Margin, Bottom, Width, 106 * Scale);
        DrawRect(Cyan, Margin, Bottom, 3 * Scale, 106 * Scale);
        DrawText(TEXT("WASD Thrust   Space / C Up / down   Ctrl Brake   J Deflect   G Launch / recover   B Exit"),
            Cream, Left, Bottom + 8 * Scale, Font, 0.99f * Scale);
        const FString MissionStatus = Mission && Mission->IsActiveSortie() ? Mission->GetStatus()
            : TEXT("G launches a debris interception exercise.");
        DrawText(MissionStatus, bClear ? Cyan : Amber, Left, Bottom + 42 * Scale, Font, 1.09f * Scale);
        const FString FireCue = bAcademyOrbit && Mission ? Mission->GetSoloPilotCue() : FString();
        const FString Feedback = FireCue.IsEmpty() ? Player->GetOperatorFeedback() : FireCue;
        if (!Feedback.IsEmpty())
        {
            DrawText(Feedback, Cyan, Left, Bottom + 75 * Scale, Font, 0.98f * Scale);
        }
        if (Craft->IsAirborne())
        {
            const FVector Aim = Project(Craft->GetFireOrigin() + Craft->GetFireDirection() * 5000.0);
            if (Aim.Z > 0)
            {
                DrawLine(Aim.X - 11 * Scale, Aim.Y, Aim.X + 11 * Scale, Aim.Y, Cream, 1.5f * Scale);
                DrawLine(Aim.X, Aim.Y - 11 * Scale, Aim.X, Aim.Y + 11 * Scale, Cream, 1.5f * Scale);
            }
        }
        if (Mission && Mission->HasLiveTarget())
        {
            const FVector Target = Project(Mission->GetTargetPosition());
            if (Target.Z > 0 && Target.X > 40 && Target.Y > 40 && Target.X < Canvas->SizeX - 40 && Target.Y < Canvas->SizeY - 40)
            {
                const auto Mark = bClear ? Cyan : Amber;
                const float R = 17 * Scale;
                for (const float Side : {-1.f, 1.f})
                {
                    const float X = Target.X + Side * R;
                    DrawLine(X, Target.Y - R * 0.65f, X, Target.Y + R * 0.65f, Mark, 2.f * Scale);
                }
            }
        }
        return;
    }
    DrawRect(Back, Margin, Margin, Panel, 187 * Scale);
    DrawRect(Cyan, Margin, Margin, 3 * Scale, 187 * Scale);
    const FString DeckTitle = bAcademyOrbit ? FString::Printf(TEXT("Earth Survey  |  Ironreed %d HP"), Journey->GetAcademyHealth())
        : TEXT("Earth Survey");
    DrawText(DeckTitle, Cream, Left, Margin + 8 * Scale, Font, 1.31f * Scale);
    DrawText(TEXT("Observation deck  |  400 km  |  46.25 N, 124.10 W"), Cyan, Left, Margin + 40 * Scale, Font, 0.96f * Scale);
    DrawText(FString::Printf(TEXT("%s  |  %.0f km ellipsoid height"), Survey->GetSampleLabel(), Survey->GetHeightKm()),
        Amber, Left, Margin + 70 * Scale, Font, 1.03f * Scale);
    const FVector3d Km = Survey->GetEcefMeters() / 1000.0;
    DrawText(FString::Printf(TEXT("Earth-fixed X / Y / Z   %.1f / %.1f / %.1f km"), Km.X, Km.Y, Km.Z),
        Cream, Left, Margin + 99 * Scale, Font, 0.91f * Scale);
    DrawText(FString::Printf(TEXT("Coast-tangent up   %.1f km   |   Earth-center radius   %.1f km"),
        Survey->GetEnuMeters().Z / 1000.0, Survey->GetRadiusKm()), Cream, Left, Margin + 126 * Scale, Font, 0.88f * Scale);
    DrawText(FString::Printf(TEXT("Central gravity model   %.3f m/s^2"), Survey->GetCentralGravity()),
        Cyan, Left, Margin + 153 * Scale, Font, 0.94f * Scale);

    const float Bottom = Canvas->SizeY - 86 * Scale;
    DrawRect(Back, Margin, Bottom, Panel, 65 * Scale);
    DrawRect(Cyan, Margin, Bottom, 3 * Scale, 65 * Scale);
    DrawText(TEXT("WASD walks   |   Mouse looks"), Cream, Left, Bottom + 8 * Scale, Font, 0.94f * Scale);
    const FString Feedback = Player->GetOperatorFeedback();
    const auto* Walker = Player->GetCharacter();
    const auto* Armor = Walker ? Walker->FindComponentByClass<URiverlightKeelguard>() : nullptr;
    const bool bArmored = Armor && Armor->IsShowing();
    const TCHAR* Instruction = Survey->PlayerAtOrbitalBerth(*Player)
        ? bArmored ? TEXT("B boards the Kestrel   |   I refits Keelguard") : TEXT("B boards the Kestrel interceptor")
        : Survey->PlayerAtInstrument(*Player) ? TEXT("Q / E selects model height   |   O returns to the coast")
        : TEXT("Walk forward to survey   |   Starboard berth boards interceptor");
    DrawText(Feedback.IsEmpty() ? Instruction : Feedback, Cyan, Left, Bottom + 34 * Scale, Font, 0.90f * Scale);
    const float DockX = Canvas->SizeX - Margin - 287 * Scale;
    const bool bDebriefPending = Survey->HasPendingOrbitalDebrief();
    const float DockHeight = (bArmored ? 96.f : 70.f) * Scale;
    DrawRect(Back, DockX, Margin, 287 * Scale, DockHeight);
    DrawRect(Amber, DockX, Margin, 3 * Scale, DockHeight);
    DrawText(Lunar ? TEXT("Lunar survey berth") : TEXT("Orbital defense berth"),
        Cream, DockX + 12 * Scale, Margin + 8 * Scale, Font, 1.01f * Scale);
    DrawText(Lunar ? Lunar->HasPursuitJournal() ? TEXT("Lunar pursuit journaled")
        : Lunar->HasCombatJournal() ? TEXT("Lunar spar journaled")
        : Lunar->HasJournal() ? TEXT("Lunar survey journaled") : TEXT("Walk right to board   |   B")
        : bDebriefPending ? TEXT("B at the berth retries the debrief")
        : Survey->HasOrbitalRecord() ? TEXT("Interception lesson recorded") : TEXT("Walk right from arrival   |   B boards"),
        Cyan, DockX + 12 * Scale, Margin + 38 * Scale, Font, 0.89f * Scale);
    if (bArmored)
    {
        DrawText(Armor->IsWorn() ? TEXT("Keelguard needs an outer plate") : TEXT("Keelguard shell ready"),
            Armor->IsWorn() ? Amber : Cream, DockX + 12 * Scale, Margin + 65 * Scale, Font, 0.89f * Scale);
    }
}
