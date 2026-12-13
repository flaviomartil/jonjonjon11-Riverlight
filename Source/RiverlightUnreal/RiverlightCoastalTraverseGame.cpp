#include "RiverlightCoastalTraverseGame.h"

#include "RiverlightCoastalCourier.h"
#include "RiverlightCoastalRelay.h"
#include "RiverlightCoastalTraverseCoordinates.h"
#include "RiverlightCoastalTraversePilot.h"
#include "RiverlightCoastalTraverseScene.h"
#include "RiverlightEarthSurveyGame.h"
#include "RiverlightEquipmentDrill.h"
#include "RiverlightWatchGame.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightCoastalCourse, Log, All);

void ARiverlightCoastalTraverseMode::LogJournal(const TCHAR* Event, const URiverlightAcademyRecord& Record, bool bCourier)
{
    UE_LOG(LogRiverlightCoastalCourse, Display,
        TEXT("[Riverlight%s] event=%s slot=%s courier=%d traverse=%d beam=%d rising=%d tidegate=%d counter=%d waterfront=%d shallow_s=%.6f deep_s=%.6f orbital=%d sky=%d forms=%d equipment_lessons=%d blade=%d pulse=%d aircraft=%d convoy=%d"),
        bCourier ? TEXT("CoastalCourier") : TEXT("CoastalTraverse"), Event, *URiverlightAcademyRecord::GetSlotName(),
        Record.bCoastalCourierCompleted, Record.bCoastalTraverseCompleted, Record.bBeamGalleryCompleted, Record.bRisingLessonCompleted,
        Record.bTidegateCompleted, Record.bCounterCompleted, Record.WaterfrontDeepSeconds > 0.0,
        Record.WaterfrontShallowSeconds, Record.WaterfrontDeepSeconds, Record.bOrbitalInterceptCompleted,
        Record.bSkyCourtCompleted, Record.bFormsCompleted, static_cast<int32>(Record.bBladeCompleted) + Record.bPulseCompleted,
        Record.bBladeCompleted, Record.bPulseCompleted, Record.bAircraftCompleted, Record.bConvoyDefenseCompleted);
}

ARiverlightCoastalTraverseMode::ARiverlightCoastalTraverseMode()
{
    DefaultPawnClass = ARiverlightCoastalTraversePilot::StaticClass();
    PlayerControllerClass = ARiverlightWatchController::StaticClass();
    HUDClass = ARiverlightCoastalTraverseHUD::StaticClass();
}

void ARiverlightCoastalTraverseMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
    Super::InitGame(MapName, Options, ErrorMessage);
    if (!ErrorMessage.IsEmpty())
    {
        return;
    }
    using namespace RiverlightCoastalTraverseCoordinates;
    const FRouteDatum& Route = Datum();
    if (!Route.bValid || !GetWorld()->IsNetMode(NM_Standalone))
    {
        ErrorMessage = TEXT("The Coastal Traverse needs a valid local route.");
        return;
    }
    BuildRiverlightCoastalTraverseScene(*GetWorld());
    CreateCourierStations();
    UE_LOG(LogRiverlightCoastalCourse, Display,
        TEXT("[RiverlightCoastalTraverse] event=route_ready start_lat_deg=%.6f end_lat_deg=%.6f lon_deg=%.6f ellipsoid_m=%.3f east_m=%.6f north_m=%.6f up_m=%.6f round_trip_m=%.9f"),
        Stations[0].LatitudeDegrees, Stations[1].LatitudeDegrees, Stations[0].LongitudeDegrees, Stations[0].HeightMeters,
        Route.TideglassEnuMeters.X, Route.TideglassEnuMeters.Y, Route.TideglassEnuMeters.Z, Route.RoundTripMeters);
}

void ARiverlightCoastalTraverseMode::PostLogin(APlayerController* NewPlayer)
{
    Super::PostLogin(NewPlayer);
    GetGameInstance()->GetSubsystem<URiverlightEarthJourney>()->TrackArrival(*NewPlayer, ERiverlightJourneySite::CoastalTraverse);
    if (const auto* Record = URiverlightAcademyRecord::LoadCurrent())
    {
        bHasArchivedTraverse = Record->bCoastalTraverseCompleted;
        bHasArchivedCourier = Record->bCoastalCourierCompleted;
        if (bHasArchivedTraverse)
        {
            LogJournal(TEXT("journal_restored"), *Record, false);
        }
        if (bHasArchivedCourier)
        {
            LogJournal(TEXT("journal_restored"), *Record, true);
        }
    }
}

bool ARiverlightCoastalTraverseMode::FileJournal()
{
    if (bHasArchivedTraverse)
    {
        return true;
    }
    if (URiverlightAcademyRecord::RecordCoastalTraverse())
    {
        if (const auto* Record = URiverlightAcademyRecord::LoadCurrent(); Record && Record->bCoastalTraverseCompleted)
        {
            bHasArchivedTraverse = true;
            LogJournal(TEXT("journal_saved"), *Record, false);
            return true;
        }
    }
    UE_LOG(LogRiverlightCoastalCourse, Warning, TEXT("[RiverlightCoastalTraverse] event=journal_save_failed"));
    return false;
}

void ARiverlightCoastalTraverseHUD::DrawHUD()
{
    Super::DrawHUD();
    const auto* Player = Cast<ARiverlightWatchController>(GetOwningPlayerController());
    const auto* Pilot = Player ? Cast<ARiverlightCoastalTraversePilot>(Player->GetPawn()) : nullptr;
    const auto* Courier = Player ? Cast<ARiverlightCoastalCourier>(Player->GetPawn()) : nullptr;
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightCoastalTraverseMode>();
    if (!Canvas || (!Pilot && !Courier) || !Mode)
    {
        return;
    }

    using namespace RiverlightCoastalTraverseCoordinates;
    const float Scale = Canvas->SizeY / 720.f;
    const float Margin = 22.f * Scale;
    const float Left = Margin + 15.f * Scale;
    const float Width = FMath::Min(614.f * Scale, Canvas->SizeX - 2.f * Margin);
    const FLinearColor Back(0.022f, 0.045f, 0.063f, 0.94f);
    const FLinearColor Ink(0.93f, 0.96f, 0.95f);
    const FLinearColor Aqua(0.46f, 0.91f, 0.89f);
    const FLinearColor Gold(1.0f, 0.79f, 0.44f);
    UFont* Font = GEngine->GetLargeFont();
    const auto* Relay = Mode->GetRelay();
    const bool bCourierOnFoot = Pilot && Mode->IsCourierStudent(*Pilot) && Relay;
    const bool bCourierReturned = bCourierOnFoot && Relay->HasArrived();
    const FVector DestinationFloor = Courier ? Courier->GetDestinationFloor() : Pilot->GetDestinationFloor();
    const int32 Site = Courier ? Courier->GetDestinationSite()
        : bCourierOnFoot ? (bCourierReturned ? 0 : 1) : Pilot->GetDestinationSite();
    const double Range = Courier ? Courier->GetDestinationRangeM()
        : bCourierOnFoot ? FVector::Dist2D(Pilot->GetActorLocation(),
            bCourierReturned ? Relay->GetArrivalFloor() : Relay->GetDepartureFloor()) * 0.01
        : Pilot->GetDestinationRangeM();
    const auto& Destination = Stations[Site];

    DrawRect(Back, Margin, Margin, Width, 105.f * Scale);
    DrawRect(Aqua, Margin, Margin, 3.f * Scale, 105.f * Scale);
    DrawText(Courier || bCourierOnFoot ? TEXT("Coastal Courier") : TEXT("Coastal Traverse"),
        Ink, Left, Margin + 8.f * Scale, Font, 1.26f * Scale);
    const FString Station = FString::Printf(TEXT("%s   |   %.2f km   |   %.2f N, %.2f W"), SiteName(Site),
        Range / 1000.0, Destination.LatitudeDegrees, -Destination.LongitudeDegrees);
    DrawText(Station, Aqua, Left, Margin + 39.f * Scale, Font, Scale);
    const TCHAR* Journal = Mode->HasArchivedCourier() ? TEXT("Courier journal filed")
        : Mode->HasArchivedTraverse() ? TEXT("Traverse journal filed") : TEXT("Survey pending");
    const FString Readings = FString::Printf(TEXT("%.0f m over route reference   |   %.0f m/s   |   %s"),
        Courier ? Courier->GetHeightM() : Pilot->GetHeightM(), Courier ? Courier->GetSpeedMps() : Pilot->GetSpeedMps(), Journal);
    DrawText(Readings, Ink, Left, Margin + 70.f * Scale, Font, 0.92f * Scale);

    const float Bottom = Canvas->SizeY - 93.f * Scale;
    DrawRect(Back, Margin, Bottom, Width, 72.f * Scale);
    DrawRect(Aqua, Margin, Bottom, 3.f * Scale, 72.f * Scale);
    const TCHAR* Controls = TEXT("WASD Walk    G Lift    B Board the parked courier");
    FString Status;
    const bool bAirborne = Courier ? Courier->IsAirborne() : Pilot->IsInFlight();
    if (Courier)
    {
        Controls = bAirborne ? TEXT("W Thrust    A/D Bank    Q Align    Space/C Lift/Descend    Ctrl Brake")
            : TEXT("G Lift    B Disembark");
        Status = Courier->GetStatus();
        if (bAirborne)
        {
            Status += Courier->IsApproaching() ? TEXT("   |   R Cancel assist") : TEXT("   |   R Assist inside 1.8 km");
        }
    }
    else if (bCourierOnFoot)
    {
        Controls = bCourierReturned ? TEXT("WASD Walk    U Return to Coastal Watch")
            : TEXT("WASD Walk    E Record delivery    T Confirm return relay");
        Status = Mode->GetCourierStatus();
    }
    else if (bAirborne)
    {
        Controls = TEXT("WASD Steer    Space/C Rise/Descend    Shift Boost    Ctrl Brake");
        Status = Pilot->GetStatus() + (Pilot->IsApproaching() ? TEXT("   |   R Cancel assist") : TEXT("   |   R Assist inside 1.6 km"));
    }
    else if (Pilot->HasCompletedRoute())
    {
        Controls = TEXT("WASD Walk    E File journal    U Return to Coastal Watch");
        Status = Pilot->GetStatus();
    }
    else
    {
        Status = Pilot->HasRecordedOutbound() || Site == 1 && Range < 15.0
            ? TEXT("Near the center mark, E records the station. Q faces the next station.") : Pilot->GetStatus();
    }
    DrawText(Controls, Ink, Left, Bottom + 10.f * Scale, Font, 0.91f * Scale);
    const FString Feedback = Player->GetOperatorFeedback();
    DrawText(Feedback.IsEmpty() ? Status : Feedback, Gold, Left, Bottom + 39.f * Scale, Font, 0.93f * Scale);

    if (bAirborne && Range > 25.0)
    {
        const FVector Marker = Project(DestinationFloor + FVector(0, 0, 2800.0));
        if (Marker.Z > 0 && Marker.X > 36.f * Scale && Marker.X < Canvas->SizeX - 200.f * Scale
            && Marker.Y > 137.f * Scale && Marker.Y < Bottom - 16.f * Scale)
        {
            constexpr float Inner = 4.f;
            constexpr float Outer = 12.f;
            DrawLine(Marker.X - Outer * Scale, Marker.Y, Marker.X - Inner * Scale, Marker.Y, Aqua, 2.f * Scale);
            DrawLine(Marker.X + Inner * Scale, Marker.Y, Marker.X + Outer * Scale, Marker.Y, Aqua, 2.f * Scale);
            DrawText(SiteName(Site), Aqua, Marker.X + 18.f * Scale, Marker.Y - 11.f * Scale, Font, 0.91f * Scale);
        }
    }
}
