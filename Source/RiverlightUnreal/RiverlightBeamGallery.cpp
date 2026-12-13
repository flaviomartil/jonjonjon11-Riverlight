#include "RiverlightBeamGallery.h"

#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "RiverlightBeamGalleryScene.h"
#include "RiverlightEquipmentDrill.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightBeam, Log, All);

namespace
{
constexpr double Capacity = 120.0;
constexpr double Power = 60.0;
constexpr double RechargeRate = 84.0;
constexpr double Cooldown = 0.28;
constexpr double ShieldCapacity = 36.0;
constexpr double ReceiverCapacity = 24.0;
constexpr double ShutterThreshold = 12.0;
constexpr double Reach = 125.0;
constexpr double BeamRange = 750.0;
constexpr double SampleInterval = 0.09;
const FName Air(TEXT("air"));
const FName Shutter(TEXT("shutter"));
const FName Shield(TEXT("shield"));
const FName Receiver(TEXT("receiver"));
const FName WorldSurface(TEXT("world"));
}

ARiverlightBeamGallery::ARiverlightBeamGallery()
    : Charge(Capacity), ShieldLeft(ShieldCapacity)
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("GalleryRoot")));
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
}

void ARiverlightBeamGallery::BeginPlay()
{
    Super::BeginPlay();
    if (!HasAuthority() || GetNetMode() != NM_Standalone)
    {
        return;
    }
    FActorSpawnParameters Params;
    Params.Owner = this;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Scene = GetWorld()->SpawnActor<ARiverlightBeamGalleryScene>(GetActorLocation(), GetActorRotation(), Params);
    if (!Scene || !Scene->IsReady())
    {
        Log(TEXT("fault"), TEXT("reason=scene_start"));
        return;
    }
    Log(TEXT("ready"), FString::Printf(
        TEXT("capacity_j=%.0f power_j_s=%.0f recharge_j_s=%.0f recharge_delay_s=%.2f shield_capacity_j=%.0f receiver_capacity_j=%.0f shutter_threshold_j=%.0f reach_cm=%.0f range_cm=%.0f"),
        Capacity, Power, RechargeRate, Cooldown, ShieldCapacity, ReceiverCapacity, ShutterThreshold, Reach, BeamRange));
}

void ARiverlightBeamGallery::SetJournal(ARiverlightEquipmentDrill* InJournal)
{
    Journal = InJournal;
}

bool ARiverlightBeamGallery::IsNearGallery(const ACharacter& Visitor) const
{
    return IsValid(Scene) && Scene->IsReady() && FVector::DistSquared2D(Visitor.GetActorLocation(), GetActorLocation()) <= FMath::Square(195.0);
}

bool ARiverlightBeamGallery::IsAtControls(const ACharacter& Visitor) const
{
    const auto* Movement = Visitor.GetCharacterMovement();
    return IsValid(Scene) && Scene->IsReady() && Movement && Movement->IsMovingOnGround()
        && Movement->CurrentFloor.IsWalkableFloor() && FMath::Abs(Movement->CurrentFloor.HitResult.ImpactPoint.Z - GetActorLocation().Z) <= 15.0
        && FVector::DistSquared2D(Visitor.GetActorLocation(), GetActorLocation()) <= FMath::Square(Reach);
}

bool ARiverlightBeamGallery::CanUse(const APlayerController& Player) const
{
    return HasAuthority() && Player.GetCharacter() && IsAtControls(*Player.GetCharacter())
        && Journal && !Journal->IsEquipmentEquipped();
}

FString ARiverlightBeamGallery::BeginBeam(APlayerController& Player)
{
    const bool bCanUse = CanUse(Player);
    if (!bCanUse || bHeld || Charge <= UE_SMALL_NUMBER)
    {
        LogInput(Player, TEXT("j"), TEXT("down"), false, bCanUse ? TEXT("held_or_empty") : TEXT("stand_or_kit"));
        return TEXT("Stand on the light pad without equipment. Release J to recharge.");
    }
    if (bSaveFailed)
    {
        RecordLesson();
        return bRecorded ? TEXT("Light Gallery recorded.") : TEXT("Journal is unavailable. Press J to retry.");
    }
    Operator = &Player;
    bHeld = true;
    ++Shot;
    LastSurface = NAME_None;
    NextSample = 0.0;
    SetActorTickEnabled(true);
    LogInput(Player, TEXT("j"), TEXT("down"), true, TEXT("channel"));
    return FString();
}

void ARiverlightBeamGallery::ReleaseBeam(APlayerController& Player, const TCHAR* Reason)
{
    if (bHeld && Operator.Get() == &Player)
    {
        LogInput(Player, TEXT("j"), TEXT("up"), true, Reason);
        StopBeam(Reason);
    }
}

void ARiverlightBeamGallery::StopBeam(const TCHAR* Reason)
{
    bHeld = false;
    Operator.Reset();
    RechargeDelay = Cooldown;
    if (IsValid(Scene))
    {
        Scene->HideBeam();
    }
    SetActorTickEnabled(Charge < Capacity);
    Log(TEXT("stopped"), FString::Printf(TEXT("reason=%s hidden=1"), Reason));
}

FString ARiverlightBeamGallery::ToggleShutter(APlayerController& Player)
{
    const bool bCanUse = CanUse(Player);
    if (!bCanUse || bHeld || (!bOpen && ShutterEnergy < ShutterThreshold))
    {
        const TCHAR* Reason = !bCanUse ? TEXT("stand_or_kit") : bHeld ? TEXT("beam_held") : TEXT("needs_shutter_test");
        LogInput(Player, TEXT("m"), TEXT("down"), false, Reason);
        if (!bCanUse)
        {
            return TEXT("Stand on the Light Gallery pad without equipment.");
        }
        return bHeld ? TEXT("Release J before moving the shutter.") : TEXT("First hold the beam against the closed shutter.");
    }
    bOpen = !bOpen;
    Scene->SetShutterOpen(bOpen);
    LogInput(Player, TEXT("m"), TEXT("down"), true, bOpen ? TEXT("open") : TEXT("close"));
    return FString();
}

bool ARiverlightBeamGallery::ResetAtControls(APlayerController& Player)
{
    if (!Player.GetCharacter() || !IsAtControls(*Player.GetCharacter()))
    {
        return false;
    }
    LogInput(Player, TEXT("r"), TEXT("down"), true, TEXT("reset"));
    if (bHeld)
    {
        StopBeam(TEXT("reset"));
    }
    ++Trial;
    Shot = 0;
    Charge = Capacity;
    ShieldLeft = ShieldCapacity;
    Emitted = Restored = ShutterEnergy = ReceiverEnergy = Lost = RechargeDelay = 0.0;
    bRecorded = bOpen = bSaveFailed = false;
    Scene->SetShutterOpen(false);
    Scene->SetShieldFraction(1.0);
    Scene->SetReceiverFraction(0.0);
    Scene->HideBeam();
    SetActorTickEnabled(false);
    Log(TEXT("reset"), FString::Printf(TEXT("filed=%d"), Journal && Journal->HasBeamGalleryLesson()));
    return true;
}

FHitResult ARiverlightBeamGallery::Trace(const APlayerController& Player) const
{
    const FVector Origin = Scene->GetEmitterLocation();
    const FVector End = Origin + BeamRange * Player.GetControlRotation().Vector();
    FHitResult Hit(ForceInit);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RiverlightGalleryBeam), false, Player.GetPawn());
    GetWorld()->LineTraceSingleByChannel(Hit, Origin, End, ECC_Visibility, Query);
    Hit.TraceStart = Origin;
    Hit.TraceEnd = End;
    return Hit;
}

FVector ARiverlightBeamGallery::GetAimPoint(const APlayerController& Player) const
{
    const FHitResult Hit = Trace(Player);
    return Hit.bBlockingHit ? Hit.ImpactPoint : Hit.TraceEnd;
}

void ARiverlightBeamGallery::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bHeld)
    {
        auto* Player = Operator.Get();
        if (!Player || !CanUse(*Player))
        {
            StopBeam(TEXT("left_controls"));
        }
        else if (Charge > UE_SMALL_NUMBER)
        {
            TransferEnergy(*Player, DeltaSeconds);
        }
        return;
    }

    const double Delayed = FMath::Min(RechargeDelay, static_cast<double>(DeltaSeconds));
    RechargeDelay -= Delayed;
    const double Refill = FMath::Min(Capacity - Charge, (DeltaSeconds - Delayed) * RechargeRate);
    Charge += Refill;
    Restored += Refill;
    if (Charge >= Capacity)
    {
        SetActorTickEnabled(false);
        Log(TEXT("charged"));
    }
}

void ARiverlightBeamGallery::TransferEnergy(APlayerController& Player, double DeltaSeconds)
{
    const FHitResult Hit = Trace(Player);
    const FVector End = Hit.bBlockingHit ? Hit.ImpactPoint : Hit.TraceEnd;
    const UPrimitiveComponent* Body = Hit.GetComponent();
    FName Surface = Hit.bBlockingHit ? WorldSurface : Air;
    const double ShotEnergy = FMath::Min(Charge, Power * DeltaSeconds);
    double Absorbed = 0.0;
    bool bDroppedShield = false;
    if (Body == Scene->GetShutterCollider())
    {
        Surface = Shutter;
        Absorbed = ShotEnergy;
        ShutterEnergy += Absorbed;
    }
    else if (Body == Scene->GetShieldCollider())
    {
        Surface = Shield;
        Absorbed = FMath::Min(ShieldLeft, ShotEnergy);
        ShieldLeft -= Absorbed;
        bDroppedShield = ShieldLeft <= UE_SMALL_NUMBER;
        Scene->SetShieldFraction(bDroppedShield ? 0.0 : ShieldLeft / ShieldCapacity);
    }
    else if (Body == Scene->GetReceiverCollider())
    {
        Surface = Receiver;
        Absorbed = FMath::Min(ReceiverCapacity - ReceiverEnergy, ShotEnergy);
        ReceiverEnergy += Absorbed;
        Scene->SetReceiverFraction(ReceiverEnergy / ReceiverCapacity);
    }
    Charge -= ShotEnergy;
    Emitted += ShotEnergy;
    Lost += ShotEnergy - Absorbed;
    Scene->DrawBeam(Hit.TraceStart, End, Hit.bBlockingHit);
    const double Now = GetWorld()->GetTimeSeconds();
    if (LastSurface != Surface || Now >= NextSample || bDroppedShield || Charge <= UE_SMALL_NUMBER)
    {
        FVector DrawStart = FVector::ZeroVector;
        FVector DrawEnd = FVector::ZeroVector;
        const bool bRendered = Scene->GetDrawnSegment(DrawStart, DrawEnd);
        Log(TEXT("sample"), FString::Printf(
            TEXT("surface=%s impact=%d render=%d ox_cm=%.4f oy_cm=%.4f oz_cm=%.4f ex_cm=%.4f ey_cm=%.4f ez_cm=%.4f draw_ox_cm=%.4f draw_oy_cm=%.4f draw_oz_cm=%.4f draw_ex_cm=%.4f draw_ey_cm=%.4f draw_ez_cm=%.4f distance_cm=%.4f"),
            *Surface.ToString(), Hit.bBlockingHit, bRendered, Hit.TraceStart.X, Hit.TraceStart.Y, Hit.TraceStart.Z, End.X, End.Y,
            End.Z, DrawStart.X, DrawStart.Y, DrawStart.Z, DrawEnd.X, DrawEnd.Y, DrawEnd.Z, FVector::Dist(Hit.TraceStart, End)));
        LastSurface = Surface;
        NextSample = Now + SampleInterval;
    }
    if (bDroppedShield)
    {
        Log(TEXT("shield_down"));
    }
    if (ReceiverEnergy >= ReceiverCapacity && !bRecorded && !bSaveFailed)
    {
        RecordLesson();
    }
    if (Charge <= UE_SMALL_NUMBER)
    {
        Scene->HideBeam();
        Log(TEXT("exhausted"), TEXT("hidden=1"));
    }
}

void ARiverlightBeamGallery::RecordLesson()
{
    bRecorded = Journal && Journal->RecordBeamGalleryLesson();
    bSaveFailed = !bRecorded;
    Log(bRecorded ? TEXT("award") : TEXT("save_failed"), FString::Printf(TEXT("slot=%s"), *URiverlightAcademyRecord::GetSlotName()));
}

FString ARiverlightBeamGallery::GetHint() const
{
    if (bSaveFailed)
    {
        return TEXT("Receiver calibrated   |   Release J, then press J to retry saving");
    }
    if (bRecorded)
    {
        return TEXT("Light Gallery recorded   |   R Reset the station");
    }
    if (Charge <= UE_SMALL_NUMBER)
    {
        return TEXT("Capacitor empty   |   Release J to recharge");
    }
    if (!bOpen)
    {
        return ShutterEnergy < ShutterThreshold ? TEXT("Aim at the closed shutter   |   Hold J")
            : TEXT("Shutter stopped the beam   |   Release J, then M to open");
    }
    return ShieldLeft > UE_SMALL_NUMBER ? TEXT("Aim at the blue shield   |   Hold J to drain the shield")
        : TEXT("Shield down   |   Keep J on the receiver to calibrate it");
}

FString ARiverlightBeamGallery::GetReadout() const
{
    return FString::Printf(TEXT("Capacitor %.1f / %.0f J    |    Shield %.1f J    |    Receiver %.1f / %.0f J"),
        Charge, Capacity, ShieldLeft, ReceiverEnergy, ReceiverCapacity);
}

void ARiverlightBeamGallery::LogInput(const APlayerController& Player, const TCHAR* Action, const TCHAR* Verb,
    bool bAccepted, const TCHAR* Reason) const
{
    const ACharacter* Visitor = Player.GetCharacter();
    const auto* Movement = Visitor ? Visitor->GetCharacterMovement() : nullptr;
    const FVector Position = Visitor ? Visitor->GetActorLocation() : FVector::ZeroVector;
    Log(TEXT("input"), FString::Printf(
        TEXT("action=%s verb=%s accepted=%d reason=%s grounded=%d walkable=%d x_cm=%.3f y_cm=%.3f z_cm=%.3f floor_z_cm=%.3f"),
        Action, Verb, bAccepted, Reason, Movement && Movement->IsMovingOnGround(),
        Movement && Movement->CurrentFloor.IsWalkableFloor(), Position.X, Position.Y, Position.Z,
        Movement ? Movement->CurrentFloor.HitResult.ImpactPoint.Z : 0.0));
}

void ARiverlightBeamGallery::Log(const TCHAR* Event, const FString& Detail) const
{
    UE_LOG(LogRiverlightBeam, Display,
        TEXT("Riverlight beam event=%s trial=%d shot=%d cap_j=%.6f emitted_j=%.6f recharged_j=%.6f shutter_j=%.6f shield_left_j=%.6f receiver_j=%.6f lost_j=%.6f open=%d held=%d recorded=%d %s"),
        Event, Trial, Shot, Charge, Emitted, Restored, ShutterEnergy, ShieldLeft, ReceiverEnergy, Lost,
        bOpen, bHeld, bRecorded, *Detail);
}
