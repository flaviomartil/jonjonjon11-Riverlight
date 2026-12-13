#include "RiverlightRealmTransit.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"

#include "RiverlightGameMode.h"
#include "RiverlightNeonBattleCity.h"
#include "RiverlightFlightSurveyor.h"
#include "RiverlightSkyCombat.h"
#include "RiverlightSunbreakMode.h"
#include "RiverlightRealmRibbon.inl"

namespace
{
    const FVector BayOrigin(82000, -26000, 0);
    const FRotator ArrivalView(-8, 74, 0);
    const FLinearColor Mint(.63, .99, .89);

    double RouteEase(double Start, double End, double Progress)
    {
        return FMath::SmoothStep(Start, End, Progress);
    }
}

ARiverlightRealmTransit::ARiverlightRealmTransit()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    RouteRoot = CreateDefaultSubobject<USceneComponent>(TEXT("RealmRibbon"));
    SetRootComponent(RouteRoot);
}

bool ARiverlightRealmTransit::BuildRoute()
{
    if (IsValid(BayScene))
    {
        return IsValid(BayPilot) && IsValid(Camera);
    }

    FActorSpawnParameters Spawn;
    Spawn.Owner = this;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    UWorld& World = *GetWorld();
    BayScene = RiverlightSunbreakArt::BuildBay(World, BayOrigin, BayEnvironment);
    if (BayScene)
    {
        BayScene->SetActorHiddenInGame(true);
        RiverlightSunbreakArt::SetRealmEnvironment(BayEnvironment, false);
        BayPilot = World.SpawnActor<ARiverlightSunbreakPilot>(
            BayOrigin + ARiverlightSunbreakPilot::BoardwalkArrival(), FRotator(0, 74, 0), Spawn);
    }
    if (BayPilot)
    {
        BayPilot->SetRealmRoute(BayOrigin, *this);
        BayPilot->SetActorHiddenInGame(true);
        Camera = World.SpawnActor<ACameraActor>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
    }
    if (!BayPilot || !Camera)
    {
        if (BayPilot)
        {
            BayPilot->Destroy();
            BayPilot = nullptr;
        }
        if (BayScene)
        {
            BayScene->Destroy();
            BayScene = nullptr;
        }
        for (const auto& Actor : BayEnvironment)
        {
            if (Actor.IsValid())
            {
                Actor->Destroy();
            }
        }
        BayEnvironment.Reset();
        return false;
    }

    for (TActorIterator<AActor> It(&World); It; ++It)
    {
        AActor* Candidate = *It;
        if (Candidate->GetOwner() == City.Get()
            && (Candidate->IsA<AExponentialHeightFog>() || Candidate->IsA<APostProcessVolume>()))
        {
            CityEnvironment.Add(Candidate);
        }
    }
    TInlineComponentArray<USceneComponent*> Components;
    City->GetComponents(Components);
    for (USceneComponent* Component : Components)
    {
        if (Component->IsVisible()
            && (Component->IsA<UDirectionalLightComponent>() || Component->GetFName() == TEXT("MeridianNightSky")))
        {
            CitySkyComponents.Add(Component);
        }
    }

    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Emitter = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Riverlight/Art/Cyberspace/M_SectorEmitter.M_SectorEmitter"));
    if (Cube && Emitter)
    {
        const FVector CityStation = ARiverlightNeonBattleCity::SpectrumSpireCenter() + FVector(0, -580, 250);
        RiverlightRealmRibbon::BuildDressing(*this, *RouteRoot, *Cube, *Emitter, CityStation,
            BayPilot->GetActorLocation() + FVector(0, 0, 120));
    }
    SetActorHiddenInGame(true);
    return true;
}

bool ARiverlightRealmTransit::HasLanding(const ACharacter& Pawn, const AActor& Ground) const
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RealmLanding), false, &Pawn);
    FHitResult Hit;
    const FVector Center = Pawn.GetActorLocation();
    return GetWorld()->LineTraceSingleByChannel(Hit, Center + FVector(0, 0, 14), Center - FVector(0, 0, 185),
        ECC_Visibility, Query) && Hit.GetActor() == &Ground && Hit.ImpactNormal.Z >= .65;
}

bool ARiverlightRealmTransit::BeginOutbound(ARiverlightPlayerController& Player, ARiverlightSkyCombat& Combat)
{
    auto* Pilot = Cast<ARiverlightFlightSurveyor>(Player.GetPawn());
    auto* EncounterCity = Combat.GetNeonCity();
    if (bInFlight || !Pilot || !EncounterCity || !Pilot->CanTravel())
    {
        return false;
    }
    CityPilot = Pilot;
    CityCombat = &Combat;
    City = EncounterCity;
    if (!BuildRoute() || !HasLanding(*BayPilot, *BayScene) || !HasLanding(*Pilot, *City))
    {
        Player.SetTimedFeedback(TEXT("The crossing needs a clear landing at both stations. Try again from the base of the Spire."));
        return true;
    }
    Player.GetPlayerViewPoint(CityView, CityRotation);
    BayRotation = ArrivalView;
    BayView = BayPilot->GetActorLocation() + BayRotation.RotateVector(FVector(-422, 76, 51));
    StartFlight(Player, true);
    return true;
}

bool ARiverlightRealmTransit::BeginReturn(ARiverlightPlayerController& Player)
{
    if (bInFlight || !IsValid(BayPilot) || Player.GetPawn() != BayPilot)
    {
        return false;
    }
    if (!City.IsValid() || !CityPilot.IsValid() || !HasLanding(*CityPilot, *City))
    {
        Player.SetTimedFeedback(TEXT("The Spire landing is unavailable. Sunbreak Bay remains open."));
        return true;
    }
    Player.GetPlayerViewPoint(BayView, BayRotation);
    StartFlight(Player, false);
    return true;
}

void ARiverlightRealmTransit::StopPilot(ACharacter& Pilot) const
{
    Pilot.StopJumping();
    Pilot.ConsumeMovementInputVector();
    Pilot.GetCharacterMovement()->StopMovementImmediately();
}

void ARiverlightRealmTransit::StartFlight(ARiverlightPlayerController& Player, bool bOutbound)
{
    if (bOutbound)
    {
        Player.FlushPressedKeys();
    }
    FlightPlayer = &Player;
    bInFlight = true;
    bTowardsBay = bOutbound;
    bCancelling = false;
    RouteProgress = bOutbound ? 0.0 : 1.0;
    RouteSpeed = .12;
    Lane = 0.0;
    StopPilot(*Player.GetCharacter());
    CityCombat->SetRealmTravelSuspended(true);
    FVector View;
    FRotator Rotation;
    Player.GetPlayerViewPoint(View, Rotation);
    Camera->SetActorLocationAndRotation(View, Rotation);
    if (Player.PlayerCameraManager)
    {
        Camera->GetCameraComponent()->SetFieldOfView(Player.PlayerCameraManager->GetFOVAngle());
    }
    Player.SetViewTarget(Camera);
    SetActorHiddenInGame(false);
    SetActorTickEnabled(true);
}

bool ARiverlightRealmTransit::Cancel()
{
    if (!bInFlight)
    {
        return false;
    }
    if (!bCancelling)
    {
        bCancelling = true;
        bTowardsBay = !bTowardsBay;
    }
    return true;
}

void ARiverlightRealmTransit::SetBayLighting(bool bEnabled)
{
    if (bEnabled == bBayLighting)
    {
        return;
    }
    bBayLighting = bEnabled;
    RiverlightSunbreakArt::SetRealmEnvironment(CityEnvironment, !bEnabled);
    for (const auto& Component : CitySkyComponents)
    {
        if (Component.IsValid())
        {
            Component->SetVisibility(!bEnabled);
        }
    }
    BayScene->SetActorHiddenInGame(!bEnabled);
    RiverlightSunbreakArt::SetRealmEnvironment(BayEnvironment, bEnabled);
}

void ARiverlightRealmTransit::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    auto* Player = FlightPlayer.Get();
    if (!Player)
    {
        FinishFlight();
        return;
    }

    const double Brake = FMath::Max(Player->IsInputKeyDown(EKeys::S) ? 1.0 : 0.0,
        double(Player->GetInputAnalogKeyState(EKeys::Gamepad_LeftTriggerAxis)));
    const double Boost = FMath::Max(Player->IsInputKeyDown(EKeys::W) ? 1.0 : 0.0,
        double(Player->GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis)));
    const double Steering = FMath::Clamp(double(Player->IsInputKeyDown(EKeys::D))
        - double(Player->IsInputKeyDown(EKeys::A))
        + double(Player->GetInputAnalogKeyState(EKeys::Gamepad_LeftX)), -1.0, 1.0);
    const double DesiredSpeed = bCancelling ? .30 : FMath::Clamp(.166 + .16 * Boost - .10 * Brake, .06, .33);
    RouteSpeed = FMath::FInterpTo(RouteSpeed, DesiredSpeed, double(DeltaSeconds), 2.0);
    Lane = FMath::FInterpTo(Lane, bCancelling ? 0.0 : Steering * 1500.0, double(DeltaSeconds), 2.6);
    RouteProgress = FMath::Clamp(RouteProgress + RouteSpeed * DeltaSeconds * (bTowardsBay ? 1 : -1), 0.0, 1.0);

    const FVector Location = RiverlightRealmRibbon::FlightPosition(CityView, BayView, RouteProgress, Lane);
    FVector Heading = RiverlightRealmRibbon::FlightTangent(CityView, BayView, RouteProgress, Lane);
    if (!bTowardsBay)
    {
        Heading *= -1;
    }
    FRotator Aim = Heading.Rotation();
    Aim.Pitch = FMath::Clamp(Aim.Pitch - 12.0, -25.0, 32.0);
    const double CityBlend = RouteEase(.0, .14, RouteProgress);
    const double BayBlend = RouteEase(.0, .14, 1.0 - RouteProgress);
    Aim = FQuat::Slerp(CityRotation.Quaternion(), Aim.Quaternion(), CityBlend).Rotator();
    Aim = FQuat::Slerp(BayRotation.Quaternion(), Aim.Quaternion(), BayBlend).Rotator();
    if (bCancelling && RouteProgress > 0.0 && RouteProgress < 1.0)
    {
        Aim = FMath::RInterpTo(Camera->GetActorRotation(), Aim, DeltaSeconds, 5.0f);
    }
    Camera->SetActorLocationAndRotation(Location, Aim);
    if (Player->PlayerCameraManager)
    {
        const double Fade = 1.0 - RouteEase(0.0, .13, FMath::Abs(RouteProgress - .50));
        Player->PlayerCameraManager->SetManualCameraFade(float(Fade * .88), FLinearColor(.024, .031, .073), false);
    }
    // Match the lighting switch to the darkest point of the passage.
    SetBayLighting(RouteProgress >= .5);
    if ((bTowardsBay && RouteProgress >= 1.0) || (!bTowardsBay && RouteProgress <= 0.0))
    {
        FinishFlight();
    }
}

void ARiverlightRealmTransit::FinishFlight()
{
    auto* Player = FlightPlayer.Get();
    const bool bLandedAtBay = Player && bTowardsBay;
    bInFlight = false;
    SetActorTickEnabled(false);
    SetActorHiddenInGame(true);
    SetBayLighting(bLandedAtBay);
    if (CityCombat.IsValid())
    {
        CityCombat->SetRealmTravelSuspended(bLandedAtBay);
    }
    if (!Player)
    {
        return;
    }
    if (Player->PlayerCameraManager)
    {
        Player->PlayerCameraManager->StopCameraFade();
    }
    ACharacter* Destination = bLandedAtBay ? static_cast<ACharacter*>(BayPilot.Get()) : CityPilot.Get();
    if (!IsValid(Destination))
    {
        return;
    }

    BayPilot->SetActorHiddenInGame(!bLandedAtBay);
    if (CityPilot.IsValid())
    {
        CityPilot->SetActorHiddenInGame(bLandedAtBay);
    }
    if (Player->GetPawn() != Destination)
    {
        Player->Possess(Destination);
    }
    Player->SetControlRotation(bLandedAtBay ? BayRotation : CityRotation);
    Player->SetViewTarget(Camera);
    Player->SetViewTargetWithBlend(Destination, .35f, VTBlend_Cubic);
    FlightPlayer.Reset();
}

void ARiverlightRealmTransit::DrawStatus(AHUD& HUD, const UCanvas& Canvas) const
{
    if (!GEngine)
    {
        return;
    }
    const float Width = FMath::Min(660.f, Canvas.SizeX - 52.f);
    const float X = (Canvas.SizeX - Width) * .5f;
    const float Y = Canvas.SizeY - 118.f;
    HUD.DrawRect(FLinearColor(.011, .025, .054, .94), X, Y, Width, 86.f);
    HUD.DrawRect(Mint, X, Y, 3.f, 86.f);
    const TCHAR* Destination = bTowardsBay ? TEXT("Sunbreak Bay") : TEXT("Current Exchange");
    const int32 Percent = FMath::RoundToInt(100.0 * (bTowardsBay ? RouteProgress : 1.0 - RouteProgress));
    HUD.DrawText(FString::Printf(TEXT("%s %s   %d%%"), bCancelling ? TEXT("Turning back to") : TEXT("Crossing to"),
        Destination, Percent), Mint, X + 15.f, Y + 12.f, GEngine->GetMediumFont());
    HUD.DrawText(TEXT("W / RT  Boost     S / LT  Brake     A D / Stick  Steer     Esc / B  Turn back"),
        FLinearColor::White, X + 15.f, Y + 44.f, GEngine->GetSmallFont());
}
