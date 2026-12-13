#include "RiverlightWaterfrontResident.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "ReferenceSkeleton.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightWaterfrontResident, Log, All);

namespace
{
constexpr double ConversationReachCm = 185.0;
constexpr double ConversationTurnSpeed = 310.0;
constexpr double PatrolLengthCm = 290.0;

bool ResidentHasFloor(const ACharacter& Character)
{
    const UCharacterMovementComponent* Movement = Character.GetCharacterMovement();
    return Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor();
}

FTransform ResidentReferenceBone(const USkeletalMeshComponent& Mesh, const FReferenceSkeleton& Rig, int32 Index)
{
    const TArray<FTransform>& Local = Rig.GetRefBonePose();
    FTransform Result = Local[Index];
    for (int32 Parent = Rig.GetParentIndex(Index); Parent != INDEX_NONE; Parent = Rig.GetParentIndex(Parent))
    {
        Result = Result * Local[Parent];
    }
    return Result * Mesh.GetRelativeTransform();
}

FLinearColor ResidentDye(const TCHAR* Hex)
{
    return FLinearColor::FromSRGBColor(FColor::FromHex(Hex));
}
}

ARiverlightWaterfrontResident::ARiverlightWaterfrontResident()
{
    AutoPossessAI = EAutoPossessAI::Disabled;
    bReplicates = true;
    SetReplicateMovement(true);
    SetNetUpdateFrequency(25.f);
    SetMinNetUpdateFrequency(8.f);
    PrimaryActorTick.bCanEverTick = true;
    UCharacterMovementComponent* Movement = GetCharacterMovement();
    Movement->bRunPhysicsWithNoController = true;
    Movement->MaxWalkSpeed = 112.f;
    Movement->MaxAcceleration = 380.f;
    Movement->BrakingDecelerationWalking = 420.f;
    Movement->RotationRate = FRotator(0, 265, 0);
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);

    NameSign = CreateDefaultSubobject<UTextRenderComponent>(TEXT("ResidentName"));
    NameSign->SetupAttachment(GetRootComponent());
    NameSign->SetRelativeLocation(FVector(0, 0, 126));
    NameSign->SetUsingAbsoluteRotation(true);
    NameSign->SetHorizontalAlignment(EHTA_Center);
    NameSign->SetVerticalAlignment(EVRTA_TextCenter);
    NameSign->SetWorldSize(17.f);
    NameSign->SetTextRenderColor(FColor(253, 239, 200));
    NameSign->SetCastShadow(false);
}

void ARiverlightWaterfrontResident::BeginPlay()
{
    Super::BeginPlay();
    ApplyRoleAppearance();
}

void ARiverlightWaterfrontResident::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ARiverlightWaterfrontResident, ResidentRole);
}

void ARiverlightWaterfrontResident::SetWaterfrontRole(bool bAsMira)
{
    if (!HasAuthority() || ResidentRole != ERiverlightWaterfrontRole::Unassigned)
    {
        return;
    }
    ResidentRole = bAsMira ? ERiverlightWaterfrontRole::Mira : ERiverlightWaterfrontRole::Tavi;
    RouteStart = GetActorLocation();
    WaitUntil = GetWorld()->GetTimeSeconds() + 0.8;
    SetActorRotation(FRotator(0, bAsMira ? -18.0 : 180.0, 0));
    OnRep_WaterfrontRole();
    ForceNetUpdate();
    LogResident(TEXT("resident_ready"), FString::Printf(TEXT("role_patrol=%d route_cm=%.1f speak_reach_cm=%.1f"),
        !bAsMira, bAsMira ? 0.0 : PatrolLengthCm, ConversationReachCm));
}

void ARiverlightWaterfrontResident::SetShelterRole()
{
    if (HasAuthority() && ResidentRole == ERiverlightWaterfrontRole::Unassigned)
    {
        ResidentRole = ERiverlightWaterfrontRole::ShelterTavi;
        OnRep_WaterfrontRole();
        ForceNetUpdate();
    }
}

void ARiverlightWaterfrontResident::OnRep_WaterfrontRole()
{
    if (HasActorBegunPlay())
    {
        ApplyRoleAppearance();
    }
}

void ARiverlightWaterfrontResident::ApplyRoleAppearance()
{
    if (ResidentRole == ERiverlightWaterfrontRole::Unassigned || bRoleAppearanceBuilt)
    {
        return;
    }
    bRoleAppearanceBuilt = true;
    NameSign->SetText(IsMira() ? NSLOCTEXT("RiverlightWaterfrontResident", "MiraName", "Mira")
        : NSLOCTEXT("RiverlightWaterfrontResident", "TaviName", "Tavi"));
    BuildAppearance();
    if (!HasAuthority())
    {
        LogResident(TEXT("resident_proxy_ready"), FString::Printf(TEXT("anim=%s"), *GetNameSafe(GetMesh()->GetAnimInstance())));
    }
}

void ARiverlightWaterfrontResident::BuildAppearance()
{
    USkeletalMeshComponent* Body = GetMesh();
    for (int32 Slot = 0; Slot < Body->GetNumMaterials(); ++Slot)
    {
        if (auto* Paint = Body->CreateDynamicMaterialInstance(Slot))
        {
            Paint->SetVectorParameterValue(TEXT("Paint Tint"), ResidentDye(IsMira() ? TEXT("51AC9E") : TEXT("AD5D40")));
        }
    }

    const USkeletalMesh* Asset = Body->GetSkeletalMeshAsset();
    auto* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Canvas = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Asset || !Sphere || !Cube || !Canvas)
    {
        return;
    }
    const FReferenceSkeleton& Rig = Asset->GetRefSkeleton();
    const auto BonePosition = [&](const TCHAR* Bone)
    {
        const int32 Index = Rig.FindBoneIndex(FName(Bone));
        return Index == INDEX_NONE ? FVector::ZeroVector : ResidentReferenceBone(*Body, Rig, Index).GetTranslation();
    };
    const auto AddPart = [&](const TCHAR* Name, const TCHAR* Bone, UStaticMesh* Shape, const TCHAR* Color,
        const FVector& Center, const FVector& Dimensions, const FRotator& Rotation = FRotator::ZeroRotator)
    {
        const int32 Index = Rig.FindBoneIndex(FName(Bone));
        if (Index == INDEX_NONE)
        {
            return;
        }
        auto* Part = NewObject<UStaticMeshComponent>(this, FName(Name));
        AddInstanceComponent(Part);
        Part->SetupAttachment(Body, FName(Bone));
        Part->SetMobility(EComponentMobility::Movable);
        Part->SetStaticMesh(Shape);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
        Part->SetCanEverAffectNavigation(false);
        const FTransform Desired(Rotation, Center, Dimensions / 100.0);
        Part->SetRelativeTransform(Desired.GetRelativeTransform(ResidentReferenceBone(*Body, Rig, Index)));
        auto* Paint = UMaterialInstanceDynamic::Create(Canvas, Part);
        Paint->SetVectorParameterValue(TEXT("Color"), ResidentDye(Color));
        Paint->SetScalarParameterValue(TEXT("Roughness"), 0.83f);
        Part->SetMaterial(0, Paint);
        Part->RegisterComponent();
    };

    const FVector Hip = BonePosition(TEXT("pelvis"));
    const FVector Chest = BonePosition(TEXT("spine_03"));
    if (IsMira())
    {
        AddPart(TEXT("MiraFieldCase"), TEXT("pelvis"), Sphere, TEXT("4D624F"),
            Hip + FVector(-4, 22, -7), FVector(23, 15, 28));
        AddPart(TEXT("MiraCaseFlap"), TEXT("pelvis"), Cube, TEXT("8A744F"),
            Hip + FVector(-1, 27, 1), FVector(19, 5, 12), FRotator(0, 0, -14));
        AddPart(TEXT("MiraLapelSeal"), TEXT("spine_03"), Sphere, TEXT("E7CA89"),
            Chest + FVector(16, -10, 7), FVector(3, 9, 9));
    }
    else
    {
        const FVector Head = BonePosition(TEXT("head"));
        AddPart(TEXT("TaviCanvasCap"), TEXT("head"), Sphere, TEXT("354C62"),
            Head + FVector(0, 0, 15), FVector(24, 22, 11));
        AddPart(TEXT("TaviCapVisor"), TEXT("head"), Cube, TEXT("61778A"),
            Head + FVector(9, 0, 12), FVector(20, 20, 3), FRotator(-9, 0, 0));
        AddPart(TEXT("TaviToolWrap"), TEXT("pelvis"), Sphere, TEXT("AE8051"),
            Hip + FVector(-2, -22, -6), FVector(25, 14, 28));
        AddPart(TEXT("TaviToolLoop"), TEXT("pelvis"), Cube, TEXT("5E4536"),
            Hip + FVector(-3, -27, 0), FVector(24, 6, 6));
    }
}

bool ARiverlightWaterfrontResident::CanSpeakTo(const ACharacter& Player) const
{
    // A simulated resident's local floor cache is optional. The host checks both floors before accepting a greeting.
    return ResidentRole != ERiverlightWaterfrontRole::Unassigned && ResidentHasFloor(Player) && (!HasAuthority() || ResidentHasFloor(*this))
        && FMath::Abs(Player.GetActorLocation().Z - GetActorLocation().Z) <= 60.0
        && FVector::DistSquared2D(Player.GetActorLocation(), GetActorLocation()) <= FMath::Square(ConversationReachCm);
}

FString ARiverlightWaterfrontResident::Greet(ACharacter& Player)
{
    if (!HasAuthority() || !CanSpeakTo(Player))
    {
        return {};
    }
    ConversationPartner = &Player;
    ConversationUntil = GetWorld()->GetTimeSeconds() + 3.2;
    bReportedFacing = false;
    GetCharacterMovement()->StopMovementImmediately();
    ForceNetUpdate();
    const FVector Position = Player.GetActorLocation();
    LogResident(TEXT("resident_greet"), FString::Printf(TEXT("player_grounded=1 player_x_cm=%.2f player_y_cm=%.2f player_z_cm=%.2f distance_cm=%.2f player=%s"),
        Position.X, Position.Y, Position.Z, FVector::Dist2D(Position, GetActorLocation()), *Player.GetName()));
    return IsMira() ? TEXT("Mira: The two gauges measure how long a crest takes to travel four metres.")
        : TEXT("Tavi: I check the moorings and the walkway. Mira is running the wave bench today.");
}

void ARiverlightWaterfrontResident::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (ResidentRole == ERiverlightWaterfrontRole::Unassigned)
    {
        return;
    }
    if (const auto* Viewer = GetWorld()->GetFirstPlayerController(); Viewer && Viewer->IsLocalController() && Viewer->GetPawn())
    {
        const FVector Direction = Viewer->GetPawn()->GetActorLocation() - GetActorLocation();
        if (Direction.SizeSquared2D() > 1.0 && Direction.SizeSquared2D() < FMath::Square(1900.0))
        {
            NameSign->SetWorldRotation(FRotator(0, Direction.Rotation().Yaw, 0));
        }
    }
    if (!HasAuthority())
    {
        // Character Movement receives replicated velocity for the locomotion graph.
        const bool bWalking = GetVelocity().SizeSquared2D() > FMath::Square(8.0);
        if (bWalking != bProxyWasWalking)
        {
            bProxyWasWalking = bWalking;
            LogResident(TEXT("resident_proxy_motion"), FString::Printf(TEXT("moving=%d"), bWalking));
        }
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (const ACharacter* Partner = ConversationPartner.Get(); Partner && Now < ConversationUntil
        && FVector::DistSquared2D(Partner->GetActorLocation(), GetActorLocation()) < FMath::Square(250.0))
    {
        FaceConversationPartner(*Partner, DeltaSeconds);
        return;
    }
    ConversationPartner.Reset();
    if (ResidentRole == ERiverlightWaterfrontRole::Tavi && Now >= WaitUntil && ResidentHasFloor(*this))
    {
        WalkRounds(Now);
    }
}

void ARiverlightWaterfrontResident::WalkRounds(double Now)
{
    const FVector Target = RouteStart + FVector(bHeadingWest ? -PatrolLengthCm : 0.0, 0, 0);
    const FVector Direction = Target - GetActorLocation();
    const double Distance = Direction.Size2D();
    if (Distance <= 12.0)
    {
        GetCharacterMovement()->StopMovementImmediately();
        if (bWalkingLeg)
        {
            LogResident(TEXT("resident_arrive"), FString::Printf(TEXT("waypoint=%s leg_cm=%.2f"),
                bHeadingWest ? TEXT("west") : TEXT("east"), FVector::Dist2D(LegStart, GetActorLocation())));
        }
        bHeadingWest = !bHeadingWest;
        bWalkingLeg = false;
        WaitUntil = Now + 1.05;
        return;
    }
    if (!bWalkingLeg)
    {
        bWalkingLeg = true;
        LegStart = GetActorLocation();
        LogResident(TEXT("resident_depart"), FString::Printf(TEXT("waypoint=%s target_x_cm=%.2f target_y_cm=%.2f"),
            bHeadingWest ? TEXT("west") : TEXT("east"), Target.X, Target.Y));
    }
    AddMovementInput(Direction.GetSafeNormal2D(), static_cast<float>(FMath::Clamp(Distance / 58.0, 0.25, 1.0)), true);
}

void ARiverlightWaterfrontResident::FaceConversationPartner(const ACharacter& Player, float DeltaSeconds)
{
    const FVector Direction = (Player.GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
    if (Direction.IsNearlyZero())
    {
        return;
    }
    const FRotator Facing(0, Direction.Rotation().Yaw, 0);
    SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), Facing, DeltaSeconds, ConversationTurnSpeed));
    const double FacingDot = FVector::DotProduct(GetActorForwardVector(), Direction);
    if (!bReportedFacing && FacingDot >= 0.96)
    {
        bReportedFacing = true;
        LogResident(TEXT("resident_face"), FString::Printf(TEXT("facing_dot=%.4f"), FacingDot));
    }
}

void ARiverlightWaterfrontResident::LogResident(const TCHAR* Event, const FString& Details) const
{
    const FVector Position = GetActorLocation();
    UE_LOG(LogRiverlightWaterfrontResident, Display,
        TEXT("Riverlight waterfront event=%s role=%s x_cm=%.2f y_cm=%.2f z_cm=%.2f grounded=%d speed_cm_s=%.2f%s%s"),
        Event, IsMira() ? TEXT("mira") : TEXT("tavi"), Position.X, Position.Y, Position.Z,
        ResidentHasFloor(*this), GetVelocity().Size2D(), Details.IsEmpty() ? TEXT("") : TEXT(" "), *Details);
}
