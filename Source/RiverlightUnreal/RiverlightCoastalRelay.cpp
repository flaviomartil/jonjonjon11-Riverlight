#include "RiverlightCoastalRelay.h"

#include "RiverlightCoastalTraverseCoordinates.h"
#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/TextRenderComponent.h"
#include "CoreGlobals.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInstanceDynamic.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightCoastalRelay, Log, All);

namespace
{
    constexpr double DepartureReachCm = 350.0;
    constexpr double ArrivalToleranceCm = 125.0;
    constexpr double FloorToleranceCm = 12.0;
    constexpr double FloorGapCm = 2.15;
    constexpr double HeadroomCm = 15.0;
    constexpr double SideMarginCm = 3.0;
    constexpr double ChargeSeconds = 0.8;
    constexpr double ConfirmSeconds = 6.0;
    constexpr int32 RequiredGroundedFrames = 2;
    const FRotator ArrivalFacing(0, 90, 0);

    bool HasGround(const ACharacter& Character, const FVector& Anchor, double Range)
    {
        const UCharacterMovementComponent& Movement = *Character.GetCharacterMovement();
        return Movement.IsMovingOnGround() && Movement.CurrentFloor.IsWalkableFloor()
            && FVector::DistSquared2D(Character.GetActorLocation(), Anchor) <= FMath::Square(Range)
            && FMath::Abs(Movement.CurrentFloor.HitResult.ImpactPoint.Z - Anchor.Z) <= FloorToleranceCm;
    }

    const TCHAR* FindArrival(const ACharacter& Character, const FVector& Anchor, FVector& Center, double& FloorZ)
    {
        const UWorld& World = *Character.GetWorld();
        const UCapsuleComponent& Body = *Character.GetCapsuleComponent();
        const UCharacterMovementComponent& Movement = *Character.GetCharacterMovement();
        const auto Channel = Body.GetCollisionObjectType();
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(RiverlightCoastalRelayArrival), false, &Character);
        const FCollisionResponseParams Response(Body.GetCollisionResponseToChannels());
        FHitResult Floor;
        if (!World.LineTraceSingleByChannel(Floor, Anchor + FVector(0, 0, 230), Anchor - FVector(0, 0, 18),
                Channel, Query, Response)
            || !Movement.IsWalkable(Floor) || FMath::Abs(Floor.ImpactPoint.Z - Anchor.Z) > FloorToleranceCm)
        {
            return TEXT("arrival_floor_unavailable");
        }

        const double Radius = Body.GetScaledCapsuleRadius();
        const double HalfHeight = Body.GetScaledCapsuleHalfHeight();
        FloorZ = Floor.ImpactPoint.Z;
        Center = FVector(Anchor.X, Anchor.Y, FloorZ + HalfHeight + FloorGapCm);
        if (World.OverlapBlockingTestByChannel(Center + FVector(0, 0, HeadroomCm / 2.0), FQuat::Identity, Channel,
                FCollisionShape::MakeCapsule(Radius + SideMarginCm, HalfHeight + HeadroomCm / 2.0), Query, Response))
        {
            return TEXT("arrival_blocked");
        }

        FHitResult Support;
        if (!World.SweepSingleByChannel(Support, Center, Center - FVector(0, 0, 8), FQuat::Identity, Channel,
                FCollisionShape::MakeCapsule(Radius, HalfHeight), Query, Response)
            || Support.bStartPenetrating || !Movement.IsWalkable(Support) || Support.GetComponent() != Floor.GetComponent())
        {
            return TEXT("arrival_capsule_unsupported");
        }
        return nullptr;
    }

    void RefreshWalkingFloor(ACharacter& Character)
    {
        Character.ConsumeMovementInputVector();
        UCharacterMovementComponent& Movement = *Character.GetCharacterMovement();
        Movement.StopMovementImmediately();
        Movement.SetMovementMode(MOVE_Walking);
        Movement.FindFloor(Character.GetActorLocation(), Movement.CurrentFloor, false);
        Movement.SetBaseFromFloor(Movement.CurrentFloor);
    }

    FLinearColor SignalColor(bool bDeparture, float Level)
    {
        return (bDeparture ? FLinearColor(1.f, 0.53f, 0.11f) : FLinearColor(0.08f, 0.88f, 0.80f)) * Level;
    }
}

ARiverlightCoastalRelay::ARiverlightCoastalRelay()
{
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("RelayRoot"));
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
}

void ARiverlightCoastalRelay::BeginPlay()
{
    Super::BeginPlay();
    BuildMarkers();
}

FVector ARiverlightCoastalRelay::GetDepartureFloor() const
{
    return RiverlightCoastalTraverseCoordinates::Floor(1) + FVector(-1550, 500, 0);
}

FVector ARiverlightCoastalRelay::GetArrivalFloor() const
{
    return RiverlightCoastalTraverseCoordinates::Floor(0) + FVector(850, 0, 0);
}

bool ARiverlightCoastalRelay::IsAtDeparture(const ACharacter& Character) const
{
    return Character.GetWorld() == GetWorld() && HasGround(Character, GetDepartureFloor(), DepartureReachCm);
}

FString ARiverlightCoastalRelay::GetStatus() const
{
    switch (Phase)
    {
    case EPhase::Armed:
        return GetWorld()->GetTimeSeconds() - ArmedAt < ChargeSeconds
            ? TEXT("Relay charging. Stay on the gold pad.") : TEXT("T  Confirm return to Saltwind Point");
    case EPhase::Settling:
        return TEXT("Checking the Saltwind Point arrival deck");
    case EPhase::Arrived:
        return TEXT("Teleport complete. Saltwind Point arrival verified.");
    default:
        return TEXT("T  Arm return relay to Saltwind Point");
    }
}

FString ARiverlightCoastalRelay::ConfirmReturn(APlayerController& Player)
{
    if (Phase == EPhase::Settling || Phase == EPhase::Arrived)
    {
        return GetStatus();
    }
    ACharacter* Character = Player.GetCharacter();
    if (!Character || GetNetMode() != NM_Standalone || !IsAtDeparture(*Character))
    {
        if (IsCharging())
        {
            Cancel(TEXT("left_departure"));
        }
        LogEvent(TEXT("relay_denied"), Character, Character ? Character->GetActorLocation() : GetDepartureFloor(),
            1, TEXT("reason=grounded_departure_required"));
        return TEXT("Stand on the gold return pad at Tideglass Head.");
    }

    const double Now = GetWorld()->GetTimeSeconds();
    if (!IsCharging())
    {
        Token = FGuid::NewGuid();
        Passenger = Character;
        Controller = &Player;
        ArmedAt = Now;
        bShownReady = false;
        Phase = EPhase::Armed;
        SetActorTickEnabled(true);
        RefreshMarker();
        LogEvent(TEXT("relay_armed"), Character, Character->GetActorLocation(), 1, TEXT("grounded=1"));
        return GetStatus();
    }
    if (Passenger.Get() != Character || Controller.Get() != &Player || Now - ArmedAt > ConfirmSeconds)
    {
        Cancel(TEXT("confirmation_expired"));
        return TEXT("Relay reset. Press T to charge again.");
    }

    const double ElapsedCharge = Now - ArmedAt;
    if (ElapsedCharge < ChargeSeconds)
    {
        LogEvent(TEXT("relay_early"), Character, Character->GetActorLocation(), 1,
            FString::Printf(TEXT("charge_s=%.3f reason=charging"), ElapsedCharge));
        return GetStatus();
    }

    FVector Destination;
    double FloorZ = 0.0;
    if (const TCHAR* Reason = FindArrival(*Character, GetArrivalFloor(), Destination, FloorZ))
    {
        LogEvent(TEXT("relay_denied"), Character, Character->GetActorLocation(), 1,
            FString::Printf(TEXT("reason=%s"), Reason));
        return TEXT("Saltwind Point arrival is unavailable. Wait here and retry.");
    }

    DepartureTransform = Character->GetActorTransform();
    DepartureView = Player.GetControlRotation();
    MovedAt = FPlatformTime::Seconds();
    const double DepartureFloorZ = Character->GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z;
    Character->GetCharacterMovement()->StopMovementImmediately();
    if (!Character->TeleportTo(Destination, ArrivalFacing, false, false)
        || FVector::DistSquared(Character->GetActorLocation(), Destination) > FMath::Square(2.0))
    {
        RestoreDeparture(*Character, Player);
        Cancel(TEXT("transfer_move_failed"));
        return TEXT("Transfer could not place you. Press T to retry from Tideglass Head.");
    }

    RefreshWalkingFloor(*Character);
    Player.SetControlRotation(ArrivalFacing);
    MoveFrame = GFrameCounter;
    GroundedFrames = 0;
    Phase = EPhase::Settling;
    LogEvent(TEXT("relay_depart"), Character, DepartureTransform.GetLocation(), 1,
        FString::Printf(TEXT("charge_s=%.3f floor_z_cm=%.3f arrival_floor_z_cm=%.3f grounded=1 prechecked=1"),
            ElapsedCharge, DepartureFloorZ, FloorZ));
    return GetStatus();
}

void ARiverlightCoastalRelay::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    ACharacter* Character = Passenger.Get();
    APlayerController* Driver = Controller.Get();
    if (!Character || !Driver || Driver->GetCharacter() != Character)
    {
        Cancel(TEXT("identity_changed"));
        return;
    }
    if (Phase == EPhase::Armed)
    {
        const bool bAtDeparture = IsAtDeparture(*Character);
        const double Age = GetWorld()->GetTimeSeconds() - ArmedAt;
        if (!bAtDeparture || Age > ConfirmSeconds)
        {
            Cancel(bAtDeparture ? TEXT("confirmation_expired") : TEXT("left_departure"));
            return;
        }
        if (!bShownReady && Age >= ChargeSeconds)
        {
            bShownReady = true;
            RefreshMarker();
        }
        return;
    }
    if (Phase != EPhase::Settling || GFrameCounter == MoveFrame)
    {
        return;
    }
    if (!HasGround(*Character, GetArrivalFloor(), ArrivalToleranceCm))
    {
        RestoreDeparture(*Character, *Driver);
        Cancel(TEXT("arrival_ground_lost"));
        return;
    }
    if (++GroundedFrames < RequiredGroundedFrames)
    {
        return;
    }

    const double FloorZ = Character->GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z;
    LogEvent(TEXT("relay_arrived"), Character, Character->GetActorLocation(), 0,
        FString::Printf(TEXT("floor_z_cm=%.3f grounded=1 walkable=1 clear=1 frames=%d load_ms=0.000 transfer_ms=%.3f steering_yaw=%.3f"),
            FloorZ, GroundedFrames, (FPlatformTime::Seconds() - MovedAt) * 1000.0, Driver->GetControlRotation().Yaw));
    Phase = EPhase::Arrived;
    Passenger.Reset();
    Controller.Reset();
    RefreshMarker();
    SetActorTickEnabled(false);
    OnArrived.Broadcast();
}

void ARiverlightCoastalRelay::RestoreDeparture(ACharacter& Character, APlayerController& Driver) const
{
    Character.SetActorTransform(DepartureTransform, false, nullptr, ETeleportType::TeleportPhysics);
    RefreshWalkingFloor(Character);
    Driver.SetControlRotation(DepartureView);
}

void ARiverlightCoastalRelay::Cancel(const TCHAR* Reason)
{
    ACharacter* Character = Passenger.Get();
    LogEvent(TEXT("relay_cancelled"), Character, Character ? Character->GetActorLocation() : GetDepartureFloor(),
        1, FString::Printf(TEXT("reason=%s"), Reason));
    Phase = EPhase::Idle;
    Token.Invalidate();
    Passenger.Reset();
    Controller.Reset();
    RefreshMarker();
    SetActorTickEnabled(false);
}

void ARiverlightCoastalRelay::LogEvent(const TCHAR* Event, const ACharacter* Character, const FVector& Position,
    int32 Site, const FString& Extra) const
{
    UE_LOG(LogRiverlightCoastalRelay, Display,
        TEXT("[RiverlightCoastalCourier] event=%s pawn=%u token=%s world=%s world_id=%u site=%d x_cm=%.3f y_cm=%.3f z_cm=%.3f elapsed=%.3f %s"),
        Event, Character ? Character->GetUniqueID() : 0u, *Token.ToString(EGuidFormats::Digits), *GetWorld()->GetName(),
        GetWorld()->GetUniqueID(), Site, Position.X, Position.Y, Position.Z, GetWorld()->GetTimeSeconds(), *Extra);
}

void ARiverlightCoastalRelay::BuildMarkers()
{
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    auto* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    UMaterialInterface* Emissive = GEngine ? GEngine->EmissiveMeshMaterial.Get() : nullptr;
    if (!Cube || !Cylinder || !Base || !Emissive)
    {
        UE_LOG(LogRiverlightCoastalRelay, Warning, TEXT("Coastal relay markers could not load their meshes or materials."));
        return;
    }

    auto AddBatch = [&](FName Name, UStaticMesh& Mesh, UMaterialInterface& Material, const FLinearColor& Color)
    {
        auto* Batch = NewObject<UInstancedStaticMeshComponent>(this, Name);
        AddInstanceComponent(Batch);
        Batch->SetupAttachment(RootComponent);
        Batch->SetStaticMesh(&Mesh);
        Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Batch->SetGenerateOverlapEvents(false);
        Batch->SetCastShadow(false);
        Batch->SetCanEverAffectNavigation(false);
        if (auto* Paint = Batch->CreateDynamicMaterialInstance(0, &Material))
        {
            Paint->SetVectorParameterValue(TEXT("Color"), Color);
        }
        Batch->RegisterComponent();
        return Batch;
    };
    auto Place = [](UInstancedStaticMeshComponent& Batch, const FVector& At, const FVector& Size, double Yaw = 0.0)
    {
        Batch.AddInstance(FTransform(FRotator(0, Yaw, 0), At, Size / 100.0));
    };
    auto* Plates = AddBatch(TEXT("RelayMetalFloors"), *Cylinder, *Base, FLinearColor(0.035f, 0.065f, 0.075f));
    auto* Posts = AddBatch(TEXT("RelayFrame"), *Cube, *Base, FLinearColor(0.045f, 0.075f, 0.085f));
    Posts->SetCollisionProfileName(TEXT("BlockAll"));
    for (const bool bDeparture : {false, true})
    {
        const FVector Floor = bDeparture ? GetDepartureFloor() : GetArrivalFloor();
        UInstancedStaticMeshComponent* Lamps = AddBatch(bDeparture ? TEXT("DepartureAmber") : TEXT("ArrivalAqua"),
            *Cube, *Emissive, SignalColor(bDeparture, 3100.f));
        if (bDeparture)
        {
            DepartureGlow = Cast<UMaterialInstanceDynamic>(Lamps->GetMaterial(0));
        }
        Place(*Plates, Floor + FVector(0, 0, 2), FVector(344, 344, 3));
        for (int32 Index = 0; Index < 16; ++Index)
        {
            const double Yaw = Index * 22.5;
            const FVector Rim = FRotator(0, Yaw, 0).Vector() * 170.0;
            Place(*Lamps, Floor + Rim + FVector(0, 0, 4.5), FVector(10, 49, 2.5), Yaw);
        }

        const FVector Panel = Floor + FVector(-245, bDeparture ? -70 : 245, 108);
        const double Yaw = bDeparture ? 0.0 : -90.0;
        const FVector PanelNormal = FRotator(0, Yaw, 0).Vector();
        Place(*Posts, Panel, FVector(22, 196, 122), Yaw);
        Place(*Posts, Panel - FVector(0, 0, 76), FVector(22, 20, 64), Yaw);
        Place(*Lamps, Panel + PanelNormal * 12 + FVector(0, 0, 48), FVector(4, 185, 5), Yaw);
        auto* Label = NewObject<UTextRenderComponent>(this, bDeparture ? TEXT("DepartureRelayLabel") : TEXT("ArrivalRelayLabel"));
        AddInstanceComponent(Label);
        Label->SetupAttachment(RootComponent);
        Label->SetRelativeLocation(Panel + PanelNormal * 14);
        Label->SetRelativeRotation(FRotator(0, Yaw, 0));
        Label->SetHorizontalAlignment(EHTA_Center);
        Label->SetVerticalAlignment(EVRTA_TextCenter);
        Label->SetWorldSize(15.f);
        Label->SetTextRenderColor(bDeparture ? FColor(255, 224, 145) : FColor(171, 248, 230));
        Label->SetText(FText::FromString(bDeparture ? TEXT("SALTWIND RETURN<br>T  ARM RELAY") : TEXT("SALTWIND POINT<br>RELAY ARRIVAL")));
        Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Label->RegisterComponent();
        if (bDeparture)
        {
            DepartureLabel = Label;
        }
    }
}

void ARiverlightCoastalRelay::RefreshMarker()
{
    const bool bCharging = IsCharging() && GetWorld()->GetTimeSeconds() - ArmedAt < ChargeSeconds;
    const TCHAR* Caption = TEXT("SALTWIND RETURN<br>T  ARM RELAY");
    float Level = 3100.f;
    if (IsCharging())
    {
        Caption = bCharging ? TEXT("SALTWIND RETURN<br>CHARGING") : TEXT("SALTWIND RETURN<br>T  CONFIRM");
        Level = bCharging ? 4600.f : 6100.f;
    }
    else if (HasArrived())
    {
        Caption = TEXT("SALTWIND RETURN<br>TRANSFER COMPLETE");
        Level = 1600.f;
    }
    if (DepartureGlow)
    {
        DepartureGlow->SetVectorParameterValue(TEXT("Color"), SignalColor(true, Level));
    }
    if (DepartureLabel)
    {
        DepartureLabel->SetText(FText::FromString(Caption));
    }
}
