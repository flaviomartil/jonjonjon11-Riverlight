#include "RiverlightSunbreakMode.h"

#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

#include "RiverlightCyberspace.h"
#include "RiverlightRealmTransit.h"

namespace
{
    using FTrial = FRiverlightSunbreakTrial;
    using ETrialPhase = FTrial::EPhase;

    const FVector BayArrival(300, -48, 105);
    const FVector BayReturn(300, -45, 100);
    const FVector BayPit(420, 2050, 97);
    const FVector PitReturn(505, 2086, 106);
    constexpr double InteractionRange = 325.0;
    constexpr double RoadBodyHeight = 114.0;
    constexpr double RaceMaxSpeed = 1275.0;
    constexpr double OffRoadMaxSpeed = 465.0;
    const FLinearColor Mint(.52, .98, .85);

    bool IsNearby(const FVector& At, const FVector& Point)
    {
        return FVector::DistSquared2D(At, Point) <= FMath::Square(InteractionRange)
            && FMath::Abs(At.Z - Point.Z) < 160.0;
    }

    double DistanceToCourseSquared(const FVector& Point)
    {
        static const TArray<FVector> Course = []
        {
            TArray<FVector> Points;
            Points.Reserve(120);
            for (int32 Index = 0; Index < 120; ++Index)
            {
                FVector Road = FTrial::TrackPoint(Index);
                Road.Z = 0;
                Points.Add(Road);
            }
            return Points;
        }();
        const FVector Flat(Point.X, Point.Y, 0);
        double Best = TNumericLimits<double>::Max();
        for (int32 Index = 0; Index < Course.Num(); ++Index)
        {
            const FVector Nearest = FMath::ClosestPointOnSegment(Flat, Course[Index], Course[(Index + 1) % Course.Num()]);
            Best = FMath::Min(Best, FVector::DistSquared(Nearest, Flat));
        }
        return Best;
    }
}

ARiverlightSunbreakPilot::ARiverlightSunbreakPilot()
{
    PrimaryActorTick.bCanEverTick = true;
    VehicleRoot = CreateDefaultSubobject<USceneComponent>(TEXT("ARHoverRig"));
    VehicleRoot->SetupAttachment(GetRootComponent());
    VehicleRoot->SetVisibility(false, true);
}

void ARiverlightSunbreakPilot::BeginPlay()
{
    Super::BeginPlay();
    RiverlightCyberspace::FitMeridianPilot(*this);

    const auto AddChassisPart = [this](UStaticMesh* Cube, UMaterialInterface* Material, FName Label,
        const FVector& Location, const FVector& Size, double Yaw)
    {
        auto* Piece = NewObject<UStaticMeshComponent>(this, Label);
        AddInstanceComponent(Piece);
        Piece->SetupAttachment(VehicleRoot);
        Piece->SetStaticMesh(Cube);
        if (Material)
        {
            Piece->SetMaterial(0, Material);
        }
        Piece->SetRelativeLocationAndRotation(Location, FRotator(0, Yaw, 0));
        Piece->SetRelativeScale3D(Size * .01);
        Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Piece->SetVisibility(false);
        Piece->RegisterComponent();
    };
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Alloy = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Riverlight/Art/Cyberspace/M_SectorAlloy.M_SectorAlloy"));
    auto* Emitter = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Riverlight/Art/Cyberspace/M_SectorEmitter.M_SectorEmitter"));
    if (Cube)
    {
        auto* Shell = Alloy ? UMaterialInstanceDynamic::Create(Alloy, this) : nullptr;
        auto* Light = Emitter ? UMaterialInstanceDynamic::Create(Emitter, this) : nullptr;
        if (Shell)
        {
            Shell->SetVectorParameterValue(TEXT("Color"), FLinearColor(.06, .42, .43));
        }
        if (Light)
        {
            Light->SetVectorParameterValue(TEXT("Color"), FLinearColor(.28, 2.8, 1.55));
        }
        AddChassisPart(Cube, Shell, TEXT("BayGliderBody"), {3, 0, -81}, {111, 54, 22}, 0);
        AddChassisPart(Cube, Shell, TEXT("BayGliderNose"), {56, 0, -83}, {46, 33, 16}, 0);
        for (int32 Side : {-1, 1})
        {
            const FName RailName = Side < 0 ? TEXT("BayGliderLeftRail") : TEXT("BayGliderRightRail");
            const FName WingName = Side < 0 ? TEXT("BayGliderLeftWing") : TEXT("BayGliderRightWing");
            AddChassisPart(Cube, Shell, WingName, {-26, Side * 32.0, -81}, {52, 25, 11}, Side * 13.0);
            AddChassisPart(Cube, Light, RailName, {0, Side * 28.0, -79}, {108, 3, 4}, 0);
        }
    }
    Checkpoint = NewObject<UTextRenderComponent>(this, TEXT("ActiveRaceCheckpoint"));
    AddInstanceComponent(Checkpoint);
    Checkpoint->SetupAttachment(GetRootComponent());
    Checkpoint->SetAbsolute(true, true, false);
    Checkpoint->SetHorizontalAlignment(EHTA_Center);
    Checkpoint->SetVerticalAlignment(EVRTA_TextCenter);
    Checkpoint->SetTextRenderColor(FColor(140, 255, 209));
    Checkpoint->SetWorldSize(31);
    Checkpoint->SetVisibility(false);
    Checkpoint->RegisterComponent();
}

void ARiverlightSunbreakPilot::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    Input->BindKey(EKeys::E, IE_Pressed, this, &ThisClass::Confirm);
    Input->BindKey(EKeys::Gamepad_FaceButton_Bottom, IE_Pressed, this, &ThisClass::Confirm);
    Input->BindKey(EKeys::R, IE_Pressed, this, &ThisClass::ResetVehicle);
    Input->BindKey(EKeys::Gamepad_FaceButton_Left, IE_Pressed, this, &ThisClass::ResetVehicle);
    Input->BindKey(EKeys::F, IE_Pressed, this, &ThisClass::TravelBack);
    Input->BindKey(EKeys::Gamepad_FaceButton_Top, IE_Pressed, this, &ThisClass::TravelBack);
    Input->BindKey(EKeys::Gamepad_FaceButton_Right, IE_Pressed, this, &ThisClass::ExitRace);
    Input->BindAxisKey(EKeys::MouseX, this, &ThisClass::MouseYaw);
    Input->BindAxisKey(EKeys::MouseY, this, &ThisClass::MousePitch);
    Input->BindKey(EKeys::SpaceBar, IE_Pressed, this, &ACharacter::Jump);
    Input->BindKey(EKeys::SpaceBar, IE_Released, this, &ACharacter::StopJumping);
}

void ARiverlightSunbreakPilot::MouseYaw(float Value)
{
    if (Trial.GetPhase() == ETrialPhase::Idle)
    {
        AddControllerYawInput(Value);
    }
}

void ARiverlightSunbreakPilot::MousePitch(float Value)
{
    if (Trial.GetPhase() == ETrialPhase::Idle)
    {
        AddControllerPitchInput(-Value);
    }
}

FVector ARiverlightSunbreakPilot::BoardwalkArrival()
{
    return BayArrival;
}

void ARiverlightSunbreakPilot::SetRealmRoute(const FVector& Origin, ARiverlightRealmTransit& Route)
{
    RealmOrigin = Origin;
    RealmRoute = &Route;
}

void ARiverlightSunbreakPilot::Confirm()
{
    if (Trial.GetPhase() != ETrialPhase::Idle)
    {
        ExitRace();
    }
    else if (IsNearby(GetActorLocation(), RealmOrigin + BayPit) && Trial.Stage())
    {
        SetVehicle(true);
        ResetVehicle();
    }
}

void ARiverlightSunbreakPilot::SetVehicle(bool bEnabled)
{
    VehicleRoot->SetVisibility(bEnabled, true);
    auto* Movement = GetCharacterMovement();
    Movement->StopMovementImmediately();
    Movement->SetMovementMode(bEnabled ? MOVE_None : MOVE_Walking);
    Boom->TargetArmLength = bEnabled ? 352 : 422;
    Boom->SocketOffset = bEnabled ? FVector(0, 0, 32) : FVector(0, 76, 51);
    GetMesh()->SetVisibility(!bEnabled, true);
    Speed = 0;
    Drift = FVector::ZeroVector;
    ShowCheckpoint();
}

void ARiverlightSunbreakPilot::ResetVehicle()
{
    const auto Phase = Trial.GetPhase();
    if (Phase != ETrialPhase::Staged && Phase != ETrialPhase::Running)
    {
        return;
    }
    const FTransform Pose = Trial.ResetPose(RoadBodyHeight);
    SteeringYaw = Pose.Rotator().Yaw;
    SetActorLocationAndRotation(RealmOrigin + Pose.GetLocation(), FRotator(0, SteeringYaw, 0),
        false, nullptr, ETeleportType::TeleportPhysics);
    Trial.DiscardNextSweep();
    Speed = 0;
    Drift = FVector::ZeroVector;
    if (Controller)
    {
        Controller->SetControlRotation(FRotator(-9, SteeringYaw, 0));
    }
    ShowCheckpoint();
}

void ARiverlightSunbreakPilot::ExitRace()
{
    if (Trial.GetPhase() == ETrialPhase::Idle)
    {
        return;
    }
    Trial.Leave();
    SetActorLocationAndRotation(RealmOrigin + PitReturn, FRotator(0, -87, 0),
        false, nullptr, ETeleportType::TeleportPhysics);
    SetVehicle(false);
    if (Controller)
    {
        Controller->SetControlRotation(FRotator(-9, -87, 0));
    }
}

void ARiverlightSunbreakPilot::TravelBack()
{
    if (Trial.GetPhase() == ETrialPhase::Idle && IsNearby(GetActorLocation(), RealmOrigin + BayReturn))
    {
        if (ARiverlightRealmTransit* Route = RealmRoute.Get())
        {
            if (auto* Player = Cast<ARiverlightPlayerController>(Controller);
                Player && GetCharacterMovement()->IsMovingOnGround())
            {
                Route->BeginReturn(*Player);
            }
            return;
        }
        UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/Maps/SkyCourt")), true,
            TEXT("NeonBattle=1?ReturnFromSunbreak=1"));
    }
}

void ARiverlightSunbreakPilot::Tick(float Seconds)
{
    Super::Tick(Seconds);
    auto* Player = Cast<APlayerController>(Controller);
    if (!Player || !Player->IsLocalController() || (RealmRoute.IsValid() && RealmRoute->IsInFlight()))
    {
        return;
    }
    const auto Axis = [Player](const FKey& Positive, const FKey& Negative, const FKey& Analog)
    {
        const double Keys = static_cast<int32>(Player->IsInputKeyDown(Positive))
            - static_cast<int32>(Player->IsInputKeyDown(Negative));
        const double Stick = Player->GetInputAnalogKeyState(Analog);
        return FMath::Clamp(Keys + (FMath::Abs(Stick) >= .14 ? Stick : 0.0), -1.0, 1.0);
    };
    const double Forward = Axis(EKeys::W, EKeys::S, EKeys::Gamepad_LeftY);
    const double Right = Axis(EKeys::D, EKeys::A, EKeys::Gamepad_LeftX);
    if (Trial.GetPhase() == ETrialPhase::Idle)
    {
        const FRotator Heading(0, Player->GetControlRotation().Yaw, 0);
        AddMovementInput(Heading.Vector(), Forward);
        AddMovementInput(FRotationMatrix(Heading).GetUnitAxis(EAxis::Y), Right);
        AddControllerYawInput(Player->GetInputAnalogKeyState(EKeys::Gamepad_RightX) * Seconds * 77.0);
        AddControllerPitchInput(Player->GetInputAnalogKeyState(EKeys::Gamepad_RightY) * Seconds * 65.0);
        return;
    }
    if (Trial.GetPhase() == ETrialPhase::Finished)
    {
        return;
    }
    const double Triggers = Player->GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis)
        - Player->GetInputAnalogKeyState(EKeys::Gamepad_LeftTriggerAxis);
    const double Gas = FMath::Clamp(Forward + Triggers, -1.0, 1.0);
    const double Brake = Player->IsInputKeyDown(EKeys::SpaceBar) ? 1.0 : FMath::Max(0.0, -Gas);
    const double Simulation = FMath::Min(static_cast<double>(Seconds), .125);
    double Remaining = Simulation;
    while (Remaining > UE_SMALL_NUMBER && Trial.GetPhase() != ETrialPhase::Finished)
    {
        const double Step = FMath::Min(Remaining, 1.0 / 90.0);
        Drive(Step, FMath::Max(0.0, Gas), Right, Brake);
        Remaining -= Step;
    }
    if (Seconds > Simulation && Trial.GetPhase() == ETrialPhase::Running)
    {
        const FVector At = GetActorLocation() - RealmOrigin;
        Trial.Update(At, At, Seconds - Simulation);
    }
    Player->SetControlRotation(FMath::RInterpTo(Player->GetControlRotation(), FRotator(-9, SteeringYaw, 0), Seconds, 7.f));
    ShowCheckpoint();
}

void ARiverlightSunbreakPilot::Drive(float Seconds, double Throttle, double Turn, double Brake)
{
    const FVector Old = GetActorLocation();
    const FVector LocalOld = Old - RealmOrigin;
    const double Limit = DistanceToCourseSquared(LocalOld) <= FMath::Square(119.0) ? RaceMaxSpeed : OffRoadMaxSpeed;
    const double Acceleration = Throttle * 1420.0 - Brake * 2980.0 - Speed * .68;
    Speed = FMath::Clamp(Speed + Acceleration * Seconds, 0.0, Limit);
    const double SpeedRatio = FMath::Clamp(Speed / RaceMaxSpeed, 0.0, 1.0);
    SteeringYaw = FRotator::NormalizeAxis(SteeringYaw
        + Turn * FMath::Lerp(137.0, 101.0, SpeedRatio) * FMath::Min(1.0, Speed / 135.0) * Seconds);
    const FRotator Facing(0, SteeringYaw, 0);
    Drift = FMath::VInterpTo(Drift, Facing.Vector() * Speed, Seconds, 10.f);
    FHitResult Hit;
    SetActorLocationAndRotation(Old + Drift * Seconds, Facing, true, &Hit);
    if (Hit.bBlockingHit)
    {
        Speed *= .35;
        Drift *= .35;
    }
    const FVector LocalNow = GetActorLocation() - RealmOrigin;
    if (DistanceToCourseSquared(LocalNow) > FMath::Square(290.0))
    {
        Trial.Update(LocalOld, LocalOld, Seconds);
        ResetVehicle();
        return;
    }
    Trial.Update(LocalOld, LocalNow, Seconds);
    if (Trial.GetPhase() == ETrialPhase::Finished)
    {
        Speed = 0;
        Drift = FVector::ZeroVector;
    }
}

void ARiverlightSunbreakPilot::ShowCheckpoint()
{
    const auto Phase = Trial.GetPhase();
    if (Checkpoint)
    {
        const bool bDriving = Phase == ETrialPhase::Staged || Phase == ETrialPhase::Running;
        Checkpoint->SetVisibility(bDriving);
        if (bDriving)
        {
            const auto Gate = Trial.ExpectedGate();
            const FVector Marker = RealmOrigin + Gate.Center + FVector(0, 0, 153);
            const FVector ToPilot = (GetActorLocation() - Marker).GetSafeNormal2D();
            Checkpoint->SetWorldLocationAndRotation(Marker, ToPilot.Rotation());
            FString Label = FString::Printf(TEXT("GATE %02d"), Trial.GetPassedGateCount() + 1);
            if (Phase == ETrialPhase::Staged) { Label = TEXT("START"); }
            else if (Trial.GetPassedGateCount() + 1 == FTrial::GateCount) { Label = TEXT("FINISH"); }
            Checkpoint->SetText(FText::FromString(Label));
        }
    }
}

FString ARiverlightSunbreakPilot::GetLocalPrompt() const
{
    if (IsNearby(GetActorLocation(), RealmOrigin + BayPit))
    {
        return TEXT("E / A  Join the Bay Circuit time trial");
    }
    if (IsNearby(GetActorLocation(), RealmOrigin + BayReturn))
    {
        return TEXT("F / Y  Return to Current Exchange");
    }
    return TEXT("Walk to the circuit gate to start the time trial.");
}

void ARiverlightSunbreakHUD::DrawHUD()
{
    Super::DrawHUD();
    if (const auto* Pilot = Cast<ARiverlightSunbreakPilot>(GetOwningPawn()); Canvas && Pilot)
    {
        DrawRiverlightSunbreakHUD(*this, *Canvas, *Pilot);
    }
}

void DrawRiverlightSunbreakHUD(AHUD& HUD, const UCanvas& Canvas, const ARiverlightSunbreakPilot& Pilot)
{
    if (!GEngine)
    {
        return;
    }
    const auto& Trial = Pilot.GetTrial();
    const auto Phase = Trial.GetPhase();
    const bool bPublic = Phase == ETrialPhase::Idle;
    const bool bComplete = Phase == ETrialPhase::Finished;
    const float PanelWidth = FMath::Clamp(Canvas.SizeX - 42.f, 280.f, 604.f);
    HUD.DrawRect(FLinearColor(.015, .031, .058, .91), 22.f, 25.f, PanelWidth, bPublic ? 88.f : 138.f);
    HUD.DrawRect(FLinearColor(.31, .82, .61, 1.0), 22.f, 25.f, 3.f, bPublic ? 88.f : 138.f);
    HUD.DrawText(bPublic ? TEXT("SUNBREAK BAY  /  PUBLIC WATERFRONT") : TEXT("SUNBREAK BAY  /  AR TIME TRIAL"),
        Mint, 38, 39, GEngine->GetMediumFont(), 1.0f);
    if (bPublic)
    {
        HUD.DrawText(Pilot.GetLocalPrompt(), FLinearColor::White, 38, 73, GEngine->GetSmallFont(), 1.15f);
        return;
    }
    FString Result = FString::Printf(TEXT("%.2f s"), Trial.GetElapsedSeconds());
    if (Trial.HasBestTime())
    {
        Result += FString::Printf(TEXT("    Session best %.2f s"), Trial.GetBestSeconds());
    }
    HUD.DrawText(Phase == ETrialPhase::Staged ? TEXT("CROSS THE START LINE") :
        bComplete ? FString(TEXT("LAP COMPLETE    ")) + Result :
        FString::Printf(TEXT("%d / %d  gates    %s    %.0f km/h"), Trial.GetPassedGateCount(),
            FTrial::GateCount, *Result, Pilot.GetRaceSpeed() * .036),
        FLinearColor::White, 38, 74, GEngine->GetMediumFont(), 1.0f);
    const TCHAR* DrivePrompt = TEXT("WASD / Stick or triggers  Drive    S / Space / LT  Brake    R / X  Reset    E / B  Leave");
    if (Trial.GetLastRejection() == FTrial::ERejection::WrongWay) { DrivePrompt = TEXT("Wrong direction. R / X returns to your last checkpoint."); }
    if (Trial.GetLastRejection() == FTrial::ERejection::EarlyFinish) { DrivePrompt = TEXT("Clear every gate before the finish. R / X returns to your last checkpoint."); }
    HUD.DrawText(bComplete ? TEXT("E / A / B  Return to the pit") : DrivePrompt,
        FLinearColor::White, 38, 119, GEngine->GetSmallFont(), 1.02f);
}

ARiverlightSunbreakMode::ARiverlightSunbreakMode()
{
    DefaultPawnClass = ARiverlightSunbreakPilot::StaticClass();
    HUDClass = ARiverlightSunbreakHUD::StaticClass();
}

void ARiverlightSunbreakMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
    Super::InitGame(MapName, Options, ErrorMessage);
    BuildBay();
}

void ARiverlightSunbreakMode::RestartPlayer(AController* Player)
{
    RestartPlayerAtTransform(Player, FTransform(FRotator(0, 74, 0), BayArrival));
    if (Player)
    {
        Player->SetControlRotation(FRotator(-8, 74, 0));
    }
}

#include "RiverlightSunbreakScene.inl"
