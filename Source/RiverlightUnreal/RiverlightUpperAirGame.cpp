#include "RiverlightUpperAirGame.h"

#include "RiverlightEarthSurveyGame.h"
#include "RiverlightUpperAirPilot.h"
#include "RiverlightUpperAirScene.h"
#include "RiverlightWatchGame.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"

ARiverlightUpperAirGameMode::ARiverlightUpperAirGameMode()
{
    DefaultPawnClass = ARiverlightUpperAirPilot::StaticClass();
    PlayerControllerClass = ARiverlightWatchController::StaticClass();
    HUDClass = ARiverlightUpperAirHUD::StaticClass();
}

void ARiverlightUpperAirGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
    Super::InitGame(MapName, Options, ErrorMessage);
    if (ErrorMessage.IsEmpty())
    {
        BuildRiverlightUpperAirScene(*GetWorld());
    }
}

void ARiverlightUpperAirGameMode::PostLogin(APlayerController* NewPlayer)
{
    Super::PostLogin(NewPlayer);
    GetGameInstance()->GetSubsystem<URiverlightEarthJourney>()->TrackArrival(*NewPlayer, ERiverlightJourneySite::UpperAir);
}

void ARiverlightUpperAirHUD::DrawHUD()
{
    Super::DrawHUD();
    const auto* Player = Cast<ARiverlightWatchController>(GetOwningPlayerController());
    const auto* Pilot = Player ? Cast<ARiverlightUpperAirPilot>(Player->GetPawn()) : nullptr;
    if (!Canvas || !Pilot)
    {
        return;
    }

    const float Scale = Canvas->SizeY / 720.f;
    const float Margin = 22 * Scale;
    const float TextX = Margin + 13 * Scale;
    const float Panel = FMath::Min(560 * Scale, Canvas->SizeX - 2 * Margin);
    const FLinearColor Background(0.018f, 0.034f, 0.054f, 0.91f);
    const FLinearColor Ink(0.92f, 0.97f, 1.0f);
    const FLinearColor Cyan(0.49f, 0.90f, 1.0f);
    const FLinearColor Amber(1.0f, 0.79f, 0.45f);
    UFont* Font = GEngine->GetLargeFont();
    const FVector Beacon = Pilot->GetBeaconPosition();
    const double HeightKm = Pilot->GetHeightM() / 1000.0;
    const double BeaconRangeKm = FVector::Dist2D(Pilot->GetActorLocation(), Beacon) / 100000.0;
    const FString Readout = FString::Printf(TEXT("Height %.3f km   |   Speed %.1f m/s   |   Beacon %.2f km along ground"),
        HeightKm, Pilot->GetSpeedMps(), BeaconRangeKm);

    DrawRect(Background, Margin, Margin, Panel, 101 * Scale);
    DrawRect(Cyan, Margin, Margin, 3 * Scale, 101 * Scale);
    const auto* Journey = GetGameInstance()->GetSubsystem<URiverlightEarthJourney>();
    const FString Title = Journey->HasAcademyTraveller() ? FString::Printf(TEXT("Upper Air Course   |   Ironreed %d HP"),
        Journey->GetAcademyHealth()) : TEXT("Upper Air Course");
    DrawText(Title, Ink, TextX, Margin + 8 * Scale, Font, 1.22f * Scale);
    DrawText(Pilot->GetFlightStatus(), Pilot->HasBeacon() ? Cyan : Amber, TextX, Margin + 37 * Scale, Font, Scale);
    DrawText(Readout, Ink, TextX, Margin + 65 * Scale, Font, 0.91f * Scale);

    const float Bottom = Canvas->SizeY - 87 * Scale;
    DrawRect(Background, Margin, Bottom, Panel, 65 * Scale);
    DrawRect(Cyan, Margin, Bottom, 3 * Scale, 65 * Scale);
    const TCHAR* Controls = Pilot->IsInFlight() ? TEXT("WASD steers   |   Space rises   |   C descends   |   Shift boosts   |   Ctrl brakes")
        : Pilot->HasReturnedToAnchor() ? TEXT("WASD walks   |   U returns from the coastal marker")
        : TEXT("G lifts into hover   |   WASD walks   |   Mouse looks");
    DrawText(Controls, Ink, TextX, Bottom + 8 * Scale, Font, 0.86f * Scale);
    const TCHAR* Task = Pilot->HasReturnedToAnchor() ? TEXT("Flight recorded. Return from this same coastal marker.")
        : Pilot->HasBeacon() ? TEXT("G engages or cancels the assisted return   |   Space takes manual control")
        : TEXT("Climb to 110 km. Fly east to the beacon, brake, then press E to record it.");
    const FString Feedback = Player->GetOperatorFeedback();
    DrawText(Feedback.IsEmpty() ? Task : Feedback, Cyan, TextX, Bottom + 34 * Scale, Font, 0.89f * Scale);

    if (!Pilot->HasBeacon() && HeightKm >= 90.0 && BeaconRangeKm > 0.2)
    {
        const FVector Screen = Project(Beacon);
        if (Screen.Z > 0 && Screen.X > 26 * Scale && Screen.X < Canvas->SizeX - 26 * Scale
            && Screen.Y > 26 * Scale && Screen.Y < Canvas->SizeY - 26 * Scale)
        {
            DrawLine(Screen.X - 14 * Scale, Screen.Y, Screen.X + 14 * Scale, Screen.Y, Cyan, 2 * Scale);
            DrawLine(Screen.X, Screen.Y - 14 * Scale, Screen.X, Screen.Y + 14 * Scale, Cyan, 2 * Scale);
            DrawText(TEXT("SURVEY BEACON"), Cyan, Screen.X + 21 * Scale, Screen.Y - 8 * Scale, Font, 0.83f * Scale);
        }
    }
}
