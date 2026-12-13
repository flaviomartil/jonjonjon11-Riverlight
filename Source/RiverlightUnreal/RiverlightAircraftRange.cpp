#include "RiverlightAircraftRange.h"

#include "RiverlightEquipmentDrill.h"
#include "RiverlightTrainingAircraft.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightAircraftRange, Log, All);

namespace
{
const FVector Buoy(5950, 430, 754);
const FVector Emitter(174, 0, -21);
constexpr double ContactRadius = 116;
constexpr double PulseSpeed = 3200;
constexpr double DistanceLimit = 5500;
constexpr double PulseRadius = 13;
constexpr double ChargeSeconds = 0.16;
constexpr double RecoverySeconds = 0.75;
}

ARiverlightAircraftRange::ARiverlightAircraftRange()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("AircraftRange")));
    Contact = CreateDefaultSubobject<USphereComponent>(TEXT("CoastalBuoyContact"));
    Contact->SetupAttachment(GetRootComponent());
    Contact->SetRelativeLocation(Buoy);
    Contact->SetSphereRadius(ContactRadius);
    Contact->SetCollisionObjectType(ECC_WorldDynamic);
    Contact->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Contact->SetCollisionResponseToAllChannels(ECR_Ignore);
    Contact->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    Contact->SetGenerateOverlapEvents(false);
    Pulse = CreateDefaultSubobject<USceneComponent>(TEXT("AircraftTrainingPulse"));
    Pulse->SetupAttachment(GetRootComponent());
}

void ARiverlightAircraftRange::BeginPlay()
{
    Super::BeginPlay();
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Cube || !Ball || !Cylinder || !Material)
    {
        UE_LOG(LogRiverlightAircraftRange, Error, TEXT("Aircraft training range could not load its visual meshes."));
        Contact->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        return;
    }

    const auto Shape = [&](USceneComponent* Parent, UStaticMesh* Mesh, const TCHAR* Color, const FVector& Position,
        const FVector& Size, const FRotator& Rotation)
    {
        auto* Part = NewObject<UStaticMeshComponent>(this);
        AddInstanceComponent(Part);
        Part->SetupAttachment(Parent);
        Part->SetStaticMesh(Mesh);
        Part->SetRelativeTransform(FTransform(Rotation, Position, Size / 100));
        Part->SetCollisionProfileName(TEXT("NoCollision"));
        Part->SetGenerateOverlapEvents(false);
        Part->SetCastShadow(false);
        UMaterialInstanceDynamic* Tint = UMaterialInstanceDynamic::Create(Material, Part);
        Tint->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FColor::FromHex(Color)));
        Part->SetMaterial(0, Tint);
        Part->RegisterComponent();
        return Part;
    };

    USceneComponent* Stage = GetRootComponent();
    Shape(Stage, Ball, TEXT("175866"), Buoy, FVector(228, 229, 228), FRotator::ZeroRotator);
    Shape(Stage, Cylinder, TEXT("234452"), Buoy + FVector(-102, 0, 0), FVector(156, 156, 37), FRotator(90, 0, 0));
    BeaconFace = Shape(Stage, Ball, TEXT("F1C46E"), Buoy + FVector(-106, 0, 0), FVector(35, 115, 115), FRotator::ZeroRotator);
    for (int32 Sector = 0; Sector < 16; ++Sector)
    {
        const double Angle = Sector * (360.0 / 16);
        const double Radians = FMath::DegreesToRadians(Angle);
        Shape(Stage, Cube, Sector % 4 == 0 ? TEXT("D39635") : TEXT("C2E0D6"),
            Buoy + FVector(-15, 138 * FMath::Cos(Radians), 138 * FMath::Sin(Radians)),
            FVector(40, 59, 15), FRotator(0, 0, Angle + 90));
    }
    Shape(Stage, Ball, TEXT("56847E"), FVector(Buoy.X, Buoy.Y, 11), FVector(168, 168, 19), FRotator::ZeroRotator);
    Shape(Stage, Cylinder, TEXT("4E6F66"), FVector(Buoy.X, Buoy.Y, 315), FVector(4, 4, 620), FRotator::ZeroRotator);
    Shape(Pulse, Ball, TEXT("FFF3A2"), FVector::ZeroVector, FVector(36, 32, 32), FRotator::ZeroRotator);
    Shape(Pulse, Ball, TEXT("E9A954"), FVector(-42, 0, 0), FVector(110, 18, 18), FRotator::ZeroRotator);
    Pulse->SetVisibility(false, true);
    SaveSlot = URiverlightAcademyRecord::GetSlotName();
    UE_LOG(LogRiverlightAircraftRange, Display, TEXT("Aircraft training buoy x_cm=%.1f y_cm=%.1f z_cm=%.1f radius_cm=%.1f"),
        Buoy.X, Buoy.Y, Buoy.Z, ContactRadius);
}

void ARiverlightAircraftRange::RequestPulse(ARiverlightTrainingAircraft& Aircraft)
{
    PilotId = GetNameSafe(Aircraft.GetPilot());
    const double Now = GetWorld()->GetTimeSeconds();
    if (bFiring || bCharging || Now < ReadyTime)
    {
        Record(TEXT("rejected"), TEXT("reason=busy"));
        return;
    }
    if (!Aircraft.IsOccupied() || Aircraft.IsGrounded() || Aircraft.GetHeightM() < 1.5)
    {
        Feedback = TEXT("Lift clear of the deck before firing.");
        FeedbackUntil = Now + 2.0;
        Record(TEXT("rejected"), TEXT("reason=grounded"));
        return;
    }
    Shooter = &Aircraft;
    ChargeEndTime = Now + ChargeSeconds;
    bCharging = true;
    SetActorTickEnabled(true);
    Record(TEXT("charge"), FString::Printf(TEXT("shot=%d charge_s=%.2f"), ShotNumber + 1, ChargeSeconds));
}

FTransform ARiverlightAircraftRange::GetMuzzle(const ARiverlightTrainingAircraft& Aircraft) const
{
    const FTransform Hull = Aircraft.GetVisualRoot()->GetComponentTransform();
    return FTransform(Hull.GetRotation(), Hull.TransformPosition(Emitter));
}

void ARiverlightAircraftRange::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const double Now = GetWorld()->GetTimeSeconds();
    if (bCharging && Now >= ChargeEndTime)
    {
        bCharging = false;
        ARiverlightTrainingAircraft* Aircraft = Shooter.Get();
        if (!Aircraft || !Aircraft->IsOccupied() || Aircraft->IsGrounded() || Aircraft->GetHeightM() < 1.5)
        {
            Record(TEXT("rejected"), TEXT("reason=charge_interrupted"));
        }
        else
        {
            LaunchPulse(*Aircraft);
            return;
        }
    }
    if (bFiring)
    {
        AdvancePulse(DeltaSeconds);
    }
    if (!bCharging && !bFiring)
    {
        SetActorTickEnabled(false);
    }
}

void ARiverlightAircraftRange::LaunchPulse(ARiverlightTrainingAircraft& Aircraft)
{
    const FTransform Muzzle = GetMuzzle(Aircraft);
    ShotOrigin = Muzzle.GetTranslation();
    ShotForward = Muzzle.GetRotation().GetForwardVector();
    TravelSeconds = 0;
    bFiring = true;
    ++ShotNumber;
    Pulse->SetWorldLocationAndRotation(ShotOrigin, ShotForward.Rotation());
    Pulse->SetVisibility(true, true);
    Record(TEXT("launch"), FString::Printf(TEXT("shot=%d speed_mps=%.2f x_cm=%.3f y_cm=%.3f z_cm=%.3f"),
        ShotNumber, PulseSpeed / 100, ShotOrigin.X, ShotOrigin.Y, ShotOrigin.Z));
}

void ARiverlightAircraftRange::AdvancePulse(double DeltaSeconds)
{
    const double NextTime = FMath::Min(TravelSeconds + DeltaSeconds, DistanceLimit / PulseSpeed);
    const FVector Next = ShotOrigin + ShotForward * (NextTime * PulseSpeed);
    FHitResult Hit;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(RiverlightAircraftPulse), false, Shooter.Get());
    if (GetWorld()->SweepSingleByChannel(Hit, Pulse->GetComponentLocation(), Next, FQuat::Identity, ECC_Visibility,
        FCollisionShape::MakeSphere(PulseRadius), Query))
    {
        const double Time = FMath::Lerp(TravelSeconds, NextTime, static_cast<double>(Hit.Time));
        if (Hit.GetComponent() == Contact)
        {
            const FVector Center = ShotOrigin + ShotForward * (PulseSpeed * Time);
            Record(TEXT("hit"), FString::Printf(TEXT("shot=%d target=coast_buoy distance_m=%.4f duration_s=%.4f x_cm=%.3f y_cm=%.3f z_cm=%.3f"),
                ShotNumber, Time * PulseSpeed / 100, Time, Center.X, Center.Y, Center.Z));
            if (BeaconFace)
            {
                if (auto* Tint = Cast<UMaterialInstanceDynamic>(BeaconFace->GetMaterial(0)))
                {
                    Tint->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.12f, 0.92f, 0.57f));
                }
            }
            RecordLesson();
        }
        else
        {
            Feedback = TEXT("Pulse stopped by an obstruction.");
            Record(TEXT("miss"), FString::Printf(TEXT("shot=%d reason=obstruction distance_m=%.4f duration_s=%.4f"), ShotNumber, Time * PulseSpeed / 100, Time));
        }
        bFiring = false;
    }
    else if (NextTime * PulseSpeed >= DistanceLimit - UE_SMALL_NUMBER)
    {
        Feedback = TEXT("Pulse passed outside the target range.");
        Record(TEXT("miss"), FString::Printf(TEXT("shot=%d reason=range distance_m=%.4f duration_s=%.4f"),
            ShotNumber, DistanceLimit / 100, DistanceLimit / PulseSpeed));
        bFiring = false;
    }
    else
    {
        Pulse->SetWorldLocation(Next);
        TravelSeconds = NextTime;
    }

    if (!bFiring)
    {
        Pulse->SetVisibility(false, true);
        const double Now = GetWorld()->GetTimeSeconds();
        ReadyTime = Now + RecoverySeconds;
        FeedbackUntil = Now + 3.0;
    }
}

void ARiverlightAircraftRange::RecordLesson()
{
    const bool bExisting = UGameplayStatics::DoesSaveGameExist(SaveSlot, 0);
    URiverlightAcademyRecord* Journal = bExisting
        ? Cast<URiverlightAcademyRecord>(UGameplayStatics::LoadGameFromSlot(SaveSlot, 0))
        : NewObject<URiverlightAcademyRecord>(this);
    if (Journal && Journal->bAircraftCompleted)
    {
        Feedback = TEXT("Buoy hit. Flight lesson already recorded.");
        Record(TEXT("repeat"), TEXT("lesson=aircraft completed=1"));
        return;
    }
    if (Journal)
    {
        Journal->bAircraftCompleted = true;
        if (UGameplayStatics::SaveGameToSlot(Journal, SaveSlot, 0))
        {
            Feedback = TEXT("Buoy hit. Flight lesson recorded.");
            Record(TEXT("award"), TEXT("lesson=aircraft completed=1"));
            return;
        }
    }
    Feedback = TEXT("Buoy hit. Journal could not be saved.");
    Record(TEXT("save_failed"), TEXT("lesson=aircraft"));
}

FString ARiverlightAircraftRange::GetStatus(const ARiverlightTrainingAircraft& Aircraft) const
{
    if (bCharging)
    {
        return TEXT("Charging training pulse");
    }
    if (bFiring)
    {
        return TEXT("Pulse in flight");
    }
    if (GetWorld()->GetTimeSeconds() < FeedbackUntil)
    {
        return Feedback;
    }
    if (Aircraft.IsGrounded())
    {
        return TEXT("Reach the air to use the training range.");
    }

    const FTransform Muzzle = GetMuzzle(Aircraft);
    const FVector Offset = Buoy - Muzzle.GetTranslation();
    const FVector Direction = Muzzle.GetRotation().GetForwardVector();
    const double ForwardDistance = FVector::DotProduct(Offset, Direction);
    if (ForwardDistance < 0)
    {
        return TEXT("Buoy is behind the aircraft.");
    }
    if (ForwardDistance > DistanceLimit)
    {
        return FString::Printf(TEXT("Buoy %.0f m   |   Pulse range 55 m"), Offset.Size() / 100);
    }
    const bool bAligned = (Offset - Direction * ForwardDistance).SizeSquared() <= FMath::Square(ContactRadius + PulseRadius);
    return bAligned ? TEXT("Buoy aligned   |   J  Training pulse") : TEXT("Align the sight with the buoy.");
}

FVector ARiverlightAircraftRange::GetSightPoint(const ARiverlightTrainingAircraft& Aircraft) const
{
    const FTransform Muzzle = GetMuzzle(Aircraft);
    return Muzzle.GetTranslation() + Muzzle.GetRotation().GetForwardVector() * FMath::Clamp(
        FVector::Distance(Buoy, Muzzle.GetTranslation()), 850.0, 5500.0);
}

void ARiverlightAircraftRange::Record(const TCHAR* Event, const FString& Details) const
{
    UE_LOG(LogRiverlightAircraftRange, Display, TEXT("Riverlight aircraft range event=%s pilot=%s profile=%s %s"),
        Event, *PilotId, *SaveSlot, *Details);
}
