#include "RiverlightReturnTeleport.h"

#include "RiverlightFlightSurveyor.h"
#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightReturn, Log, All);

namespace
{
    const FName AcademyMap(TEXT("/Game/Maps/AcademyDojo"));
    const FVector DepartureAnchor(6600.0, 0.0, 0.0);
    const FVector ArrivalAnchor(-650.0, -360.0, 0.0);
    constexpr double DepartureRadius = 1100.0;
    constexpr double FloorGap = 2.35;
    constexpr double ExtraHeadroom = 15.0;
    constexpr double RequiredSideGap = 3.0;
    constexpr double TicketLifetime = 120.0;
    const TCHAR* TicketOption = TEXT("RiverlightReturn");

    struct FReturnEligibility
    {
        const TCHAR* Reason;
        FString Status;
        bool IsEligible() const { return Reason == nullptr; }
    };

    FReturnEligibility CheckDeparture(const ARiverlightFlightSurveyor& Pilot)
    {
        if (UGameplayStatics::GetCurrentLevelName(&Pilot) != TEXT("CoastalFlightCourt"))
        {
            return {TEXT("wrong_map"), TEXT("The Academy return begins at the far shore.")};
        }
        if (!Pilot.CanTravel())
        {
            return {TEXT("airborne"), TEXT("Land on the far runway before returning.")};
        }
        if (!Pilot.HasLandedOnFarSide())
        {
            return {TEXT("no_far_landing"), TEXT("Cross the channel and land on the far runway.")};
        }
        const double Distance = FVector::Dist2D(Pilot.GetActorLocation(), DepartureAnchor);
        if (Distance > DepartureRadius)
        {
            return {TEXT("outside_ring"), FString::Printf(TEXT("Return rings %.1f m away."), Distance * 0.01)};
        }
        if (!Pilot.GetCharacterMovement()->CurrentFloor.IsWalkableFloor())
        {
            return {TEXT("no_departure_floor"), TEXT("Stand on the runway beside the return rings.")};
        }
        return {nullptr, TEXT("E  Return to the Academy")};
    }

    FString FormatGuid(const FGuid& Id)
    {
        return Id.ToString(EGuidFormats::Digits);
    }

    void LogDepartureRejection(const TCHAR* Reason, const ARiverlightFlightSurveyor* Pilot)
    {
        const FVector Position = Pilot ? Pilot->GetActorLocation() : FVector::ZeroVector;
        UE_LOG(LogRiverlightReturn, Display,
            TEXT("Riverlight return event=rejected reason=%s stage=departure x_cm=%.2f y_cm=%.2f z_cm=%.2f grounded=%d"),
            Reason, Position.X, Position.Y, Position.Z, Pilot && Pilot->CanTravel());
    }

    struct FArrivalClearance
    {
        FVector Center = FVector::ZeroVector;
        double FloorZ = 0.0;
        double Radius = 0.0;
        FName FloorComponent;
    };

    const TCHAR* ValidateArrival(const ACharacter& Character, const FVector& Anchor, FArrivalClearance& Result)
    {
        const UWorld& World = *Character.GetWorld();
        const UCapsuleComponent& Body = *Character.GetCapsuleComponent();
        const UCharacterMovementComponent& Movement = *Character.GetCharacterMovement();
        const ECollisionChannel Channel = Body.GetCollisionObjectType();
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(RiverlightReturnAnchor), false, &Character);
        const FCollisionResponseParams Responses(Body.GetCollisionResponseToChannels());
        FHitResult Floor;
        if (!World.LineTraceSingleByChannel(Floor, Anchor + FVector(0, 0, 220), Anchor - FVector(0, 0, 18),
                Channel, Query, Responses)
            || !Movement.IsWalkable(Floor) || FMath::Abs(Floor.ImpactPoint.Z - ArrivalAnchor.Z) > 12.0)
        {
            return TEXT("no_arrival_floor");
        }

        Result.FloorZ = Floor.ImpactPoint.Z;
        Result.FloorComponent = GetFNameSafe(Floor.GetComponent());
        const double CapsuleRadius = Body.GetScaledCapsuleRadius();
        const double HalfHeight = Body.GetScaledCapsuleHalfHeight();
        Result.Center = FVector(Anchor.X, Anchor.Y, Result.FloorZ + HalfHeight + FloorGap);
        const FVector HeadroomCenter = Result.Center + FVector(0, 0, ExtraHeadroom * 0.5);
        const double HeadroomHalfHeight = HalfHeight + ExtraHeadroom * 0.5;
        const auto IsBlocked = [&](double Radius)
        {
            return World.OverlapBlockingTestByChannel(HeadroomCenter, FQuat::Identity, Channel,
                FCollisionShape::MakeCapsule(Radius, HeadroomHalfHeight), Query, Responses);
        };
        Result.Radius = CapsuleRadius + RequiredSideGap;
        if (IsBlocked(Result.Radius))
        {
            return TEXT("arrival_blocked");
        }
        for (const double TestRadius : {50.0, 65.0, 80.0})
        {
            if (TestRadius > Result.Radius && TestRadius < HalfHeight && !IsBlocked(TestRadius))
            {
                Result.Radius = TestRadius;
            }
        }

        FHitResult CapsuleSupport;
        if (!World.SweepSingleByChannel(CapsuleSupport, Result.Center, Result.Center - FVector(0, 0, 8),
                FQuat::Identity, Channel, FCollisionShape::MakeCapsule(CapsuleRadius, HalfHeight), Query, Responses)
            || CapsuleSupport.bStartPenetrating || !Movement.IsWalkable(CapsuleSupport))
        {
            return TEXT("no_arrival_floor");
        }
        return nullptr;
    }

    struct FReturnMarker
    {
        FReturnMarker(AActor& Owner, UStaticMesh& Cube, UMaterialInterface& ShapeMaterial, const FVector& Origin)
            : Actor(Owner)
        {
            Root = NewObject<USceneComponent>(&Actor, TEXT("ReturnMarker"));
            Actor.SetRootComponent(Root);
            Actor.AddInstanceComponent(Root);
            Root->RegisterComponent();
            Actor.SetActorLocation(Origin);
            Main = AddBatch(TEXT("TidewashedBronze"), Cube, ShapeMaterial, FColor::FromHex(TEXT("15494E")));
            Trim = AddBatch(TEXT("RiverGlassInlay"), Cube, ShapeMaterial, FColor::FromHex(TEXT("4AEBD6")));
            Accent = AddBatch(TEXT("BeaconBrass"), Cube, ShapeMaterial, FColor::FromHex(TEXT("F8C177")));
        }

        UInstancedStaticMeshComponent* AddBatch(const TCHAR* Name, UStaticMesh& Cube,
            UMaterialInterface& Shape, FColor Color)
        {
            auto* Batch = NewObject<UInstancedStaticMeshComponent>(&Actor, Name);
            Actor.AddInstanceComponent(Batch);
            Batch->SetupAttachment(Root);
            Batch->SetStaticMesh(&Cube);
            Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Batch->SetGenerateOverlapEvents(false);
            Batch->SetCanEverAffectNavigation(false);
            Batch->SetCastShadow(false);
            if (UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(&Shape, Batch))
            {
                Material->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(Color));
                Material->SetScalarParameterValue(TEXT("Roughness"), 0.56f);
                Batch->SetMaterial(0, Material);
            }
            Batch->RegisterComponent();
            return Batch;
        }

        void Place(UInstancedStaticMeshComponent& Batch, const FVector& Center, const FVector& Size,
            const FQuat& Rotation = FQuat::Identity)
        {
            Batch.AddInstance(FTransform(Rotation, Center, Size * 0.01));
        }

        void AddArch(double X, double Radius, double CenterHeight)
        {
            constexpr int32 Sides = 40;
            const double SegmentLength = 2.0 * Radius * FMath::Tan(PI / Sides) + 1.0;
            for (int32 Index = 0; Index < Sides; ++Index)
            {
                const double Angle = 2.0 * PI * Index / Sides;
                const FVector Centroid(X, Radius * FMath::Cos(Angle), CenterHeight + Radius * FMath::Sin(Angle));
                const FVector Tangent(0, -FMath::Sin(Angle), FMath::Cos(Angle));
                const FQuat Rotation = FRotationMatrix::MakeFromX(Tangent).ToQuat();
                Place(*Main, Centroid, FVector(SegmentLength, 29, 33), Rotation);
                Place(Index % 10 == 0 ? *Accent : *Trim, Centroid - FVector(17, 0, 0),
                    FVector(SegmentLength, 6, 11), Rotation);
            }
        }

        void AddSign()
        {
            auto* Sign = NewObject<UTextRenderComponent>(&Actor, TEXT("AcademyReturnSign"));
            Actor.AddInstanceComponent(Sign);
            Sign->SetupAttachment(Root);
            Sign->SetRelativeLocation(FVector(-134, 0, 533));
            Sign->SetRelativeRotation(FRotator(0, 180, 0));
            Sign->SetText(FText::FromString(TEXT("ACADEMY RETURN")));
            Sign->SetHorizontalAlignment(EHTA_Center);
            Sign->SetVerticalAlignment(EVRTA_TextCenter);
            Sign->SetWorldSize(45.f);
            Sign->SetTextRenderColor(FColor::FromHex(TEXT("FFF1C5")));
            if (auto* Unlit = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineMaterials/UnlitText.UnlitText")))
            {
                Sign->SetTextMaterial(Unlit);
            }
            Sign->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Sign->SetCastShadow(false);
            Sign->RegisterComponent();
        }

        AActor& Actor;
        USceneComponent* Root = nullptr;
        UInstancedStaticMeshComponent* Main = nullptr;
        UInstancedStaticMeshComponent* Trim = nullptr;
        UInstancedStaticMeshComponent* Accent = nullptr;
    };

    void BuildMarker(UWorld& World, bool bDeparture)
    {
        UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
        UMaterialInterface* Shape = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
        if (!Cube || !Shape)
        {
            UE_LOG(LogRiverlightReturn, Warning, TEXT("Riverlight return event=marker_failed reason=missing_shapes"));
            return;
        }
        AActor* Stand = World.SpawnActor<AActor>();
        if (!Stand)
        {
            return;
        }
        FReturnMarker Marker(*Stand, *Cube, *Shape, bDeparture ? DepartureAnchor : ArrivalAnchor);
        Stand->Tags.Add(bDeparture ? TEXT("RiverlightReturnDeparture") : TEXT("RiverlightReturnArrival"));
        if (bDeparture)
        {
            Marker.AddArch(-105.0, 238.0, 257.0);
            Marker.AddArch(109.0, 209.0, 257.0);
            Marker.AddSign();
            for (const double Side : {-1.0, 1.0})
            {
                Marker.Place(*Marker.Main, FVector(0, Side * 262, 19), FVector(302, 48, 31));
                Marker.Place(*Marker.Trim, FVector(0, Side * 262, 36), FVector(195, 15, 4));
                Marker.Place(*Marker.Accent, FVector(-105, Side * 262, 44), FVector(18, 18, 24));
            }
            UE_LOG(LogRiverlightReturn, Display,
                TEXT("Riverlight return event=departure_anchor x_cm=%.2f y_cm=%.2f z_cm=%.2f radius_cm=%.2f"),
                DepartureAnchor.X, DepartureAnchor.Y, DepartureAnchor.Z, DepartureRadius);
            return;
        }
        for (int32 Index = 0; Index < 24; ++Index)
        {
            const double Angle = 2.0 * PI * Index / 24.0;
            Marker.Place(Index % 6 == 0 ? *Marker.Accent : *Marker.Trim,
                FVector(100.0 * FMath::Cos(Angle), 100.0 * FMath::Sin(Angle), 4.0), FVector(25, 6, 0.7),
                FRotator(0, FMath::RadiansToDegrees(Angle) + 90.0, 0).Quaternion());
        }
    }
}

void RiverlightReturnTeleport::BuildDepartureAnchor(UWorld& World)
{
    BuildMarker(World, true);
}

void RiverlightReturnTeleport::BuildArrivalAnchor(UWorld& World)
{
    BuildMarker(World, false);
}

FString RiverlightReturnTeleport::GetStatus(const ARiverlightFlightSurveyor& Pilot)
{
    return CheckDeparture(Pilot).Status;
}

bool RiverlightReturnTeleport::Request(APlayerController& Player, FString& OutStatus)
{
    const auto* Pilot = Cast<ARiverlightFlightSurveyor>(Player.GetPawn());
    UWorld* World = Player.GetWorld();
    if (!Pilot || !World || !Player.GetLocalPlayer() || !Player.GetPlayerState<APlayerState>())
    {
        const bool bOnCoast = World && UGameplayStatics::GetCurrentLevelName(World) == TEXT("CoastalFlightCourt");
        LogDepartureRejection(bOnCoast ? TEXT("no_player") : TEXT("wrong_map"), Pilot);
        OutStatus = bOnCoast ? TEXT("Enter the coastal course to use its return rings.")
                            : TEXT("The Academy return begins at the far shore.");
        return false;
    }
    UGameInstance* Instance = World->GetGameInstance();
    if (!Instance || World->GetNetMode() != NM_Standalone || Instance->GetNumLocalPlayers() != 1)
    {
        LogDepartureRejection(TEXT("network_unsupported"), Pilot);
        OutStatus = TEXT("The coastal return is available in solo play.");
        return false;
    }
    const FReturnEligibility Eligibility = CheckDeparture(*Pilot);
    if (!Eligibility.IsEligible())
    {
        LogDepartureRejection(Eligibility.Reason, Pilot);
        OutStatus = Eligibility.Status;
        return false;
    }

    auto* Transit = Instance->GetSubsystem<URiverlightReturnTransit>();
    if (!Transit)
    {
        LogDepartureRejection(TEXT("no_player"), Pilot);
        OutStatus = TEXT("Return is temporarily unavailable.");
        return false;
    }
    const double Now = FPlatformTime::Seconds();
    if (Transit->PendingTicket.IsValid() && Now <= Transit->ExpiresAt)
    {
        LogDepartureRejection(TEXT("already_requested"), Pilot);
        OutStatus = TEXT("Returning to the Academy");
        return false;
    }

    if (!Transit->Identity.IsValid())
    {
        Transit->Identity = FGuid::NewGuid();
    }
    Transit->Initiator = Player.GetLocalPlayer();
    Transit->PassengerName = Player.GetPlayerState<APlayerState>()->GetPlayerName();
    Transit->PendingTicket = FGuid::NewGuid();
    Transit->ExpiresAt = Now + TicketLifetime;
    const FVector Position = Pilot->GetActorLocation();
    const FString Ticket = FormatGuid(Transit->PendingTicket);
    UE_LOG(LogRiverlightReturn, Display,
        TEXT("Riverlight return event=request identity=%s ticket=%s departure=CoastalFlightCourt destination=AcademyDojo x_cm=%.2f y_cm=%.2f z_cm=%.2f grounded=1"),
        *FormatGuid(Transit->Identity), *Ticket, Position.X, Position.Y, Position.Z);
    OutStatus = TEXT("Returning to the Academy");
    UGameplayStatics::OpenLevel(&Player, AcademyMap, true, FString::Printf(TEXT("%s=%s"), TicketOption, *Ticket));
    return true;
}

bool RiverlightReturnTeleport::CompleteArrival(AController& Player, const FString& TravelOptions)
{
    const FString TicketText = UGameplayStatics::ParseOption(TravelOptions, TicketOption);
    if (TicketText.IsEmpty())
    {
        return false;
    }
    FGuid Ticket;
    auto* Driver = Cast<APlayerController>(&Player);
    UWorld* World = Player.GetWorld();
    UGameInstance* Instance = World ? World->GetGameInstance() : nullptr;
    auto* Transit = Instance ? Instance->GetSubsystem<URiverlightReturnTransit>() : nullptr;
    const bool bValidTicketFormat = FGuid::ParseExact(TicketText, EGuidFormats::Digits, Ticket);
    if (bValidTicketFormat && Transit && Ticket == Transit->ConsumedTicket)
    {
        return false;
    }
    if (!Driver || !World || UGameplayStatics::GetCurrentLevelName(World) != TEXT("AcademyDojo")
        || !Transit || !bValidTicketFormat || Ticket != Transit->PendingTicket || !Transit->Initiator.IsValid()
        || Transit->Initiator.Get() != Driver->GetLocalPlayer() || FPlatformTime::Seconds() > Transit->ExpiresAt)
    {
        UE_LOG(LogRiverlightReturn, Display, TEXT("Riverlight return event=rejected reason=bad_ticket stage=arrival"));
        return false;
    }
    Transit->ConsumedTicket = Ticket;
    Transit->PendingTicket.Invalidate();
    Transit->Initiator.Reset();

    auto* Character = Cast<ACharacter>(Driver->GetPawn());
    auto* PlayerState = Driver->GetPlayerState<APlayerState>();
    if (!Character || !PlayerState)
    {
        UE_LOG(LogRiverlightReturn, Display, TEXT("Riverlight return event=rejected reason=no_player stage=arrival"));
        return false;
    }
    PlayerState->SetPlayerName(Transit->PassengerName);
    FArrivalClearance Verified;
    if (const TCHAR* Rejection = ValidateArrival(*Character, ArrivalAnchor, Verified))
    {
        UE_LOG(LogRiverlightReturn, Display,
            TEXT("Riverlight return event=rejected reason=%s stage=arrival identity=%s ticket=%s anchor_x_cm=%.2f anchor_y_cm=%.2f"),
            Rejection, *FormatGuid(Transit->Identity), *TicketText, ArrivalAnchor.X, ArrivalAnchor.Y);
        return false;
    }

    const FTransform NormalSpawn = Character->GetActorTransform();
    const FRotator ArrivalFacing(0.0, 23.0, 0.0);
    if (!Character->TeleportTo(Verified.Center, ArrivalFacing, false, false)
        || FVector::DistSquared(Character->GetActorLocation(), Verified.Center) > FMath::Square(1.0))
    {
        Character->SetActorTransform(NormalSpawn, false, nullptr, ETeleportType::TeleportPhysics);
        UE_LOG(LogRiverlightReturn, Display, TEXT("Riverlight return event=rejected reason=move_failed stage=arrival identity=%s ticket=%s"),
            *FormatGuid(Transit->Identity), *TicketText);
        return false;
    }
    Character->ConsumeMovementInputVector();
    Character->GetCharacterMovement()->StopMovementImmediately();
    Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    Driver->SetControlRotation(ArrivalFacing);
    const FVector Actual = Character->GetActorLocation();
    UE_LOG(LogRiverlightReturn, Display,
        TEXT("Riverlight return event=arrival identity=%s ticket=%s map=AcademyDojo x_cm=%.2f y_cm=%.2f z_cm=%.2f floor_z_cm=%.2f capsule_radius_cm=%.2f capsule_half_height_cm=%.2f clearance_radius_cm=%.2f headroom_cm=%.2f walkable=1 mode=walking floor_component=%s"),
        *FormatGuid(Transit->Identity), *TicketText, Actual.X, Actual.Y, Actual.Z, Verified.FloorZ,
        Character->GetCapsuleComponent()->GetScaledCapsuleRadius(), Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight(),
        Verified.Radius, ExtraHeadroom, *Verified.FloorComponent.ToString());
    return true;
}
