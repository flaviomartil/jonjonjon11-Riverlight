#include "RiverlightSlashCourse.h"

#include "RiverlightRuinGate.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightSlashCourse, Log, All);

namespace
{
const FVector StoneScale(0.72, 0.48, 0.65);
const FVector CoverCenter(-225.0, 0.0, 126.0);
const FVector CoverHalfExtent(15.0, 113.0, 126.0);
constexpr double PanelHalfSpan = 190.0 * 0.48;
constexpr double PanelSampleDepth = 21.0 * 0.72;
constexpr double PanelFaceDepth = 31.0 * 0.72;
constexpr double CenterCueHeight = 125.0;
constexpr double ScoreCueHeight = 181.0;
constexpr double MissCueHeight = 285.0;
constexpr double LowestFullSeamHeight = 54.0;
constexpr double HighestFullSeamHeight = 148.0;
constexpr double SillHeight = 28.0;
constexpr double RetractStart = 0.13;
constexpr double RetractFinish = 0.58;

UMaterialInstanceDynamic* Tint(UObject& Owner, UMaterialInterface& Material, const TCHAR* Color)
{
    auto* Paint = UMaterialInstanceDynamic::Create(&Material, &Owner);
    Paint->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FColor::FromHex(Color)));
    Paint->SetScalarParameterValue(TEXT("Roughness"), 0.84f);
    return Paint;
}

UInstancedStaticMeshComponent& AddDecor(ARiverlightSlashCourse& Course, UStaticMesh& Shape,
    UMaterialInterface& Material, const TCHAR* Name, const TCHAR* Color)
{
    auto* Batch = NewObject<UInstancedStaticMeshComponent>(&Course, Name);
    Course.AddInstanceComponent(Batch);
    Batch->SetupAttachment(Course.GetRootComponent());
    Batch->SetMobility(EComponentMobility::Static);
    Batch->SetStaticMesh(&Shape);
    Batch->SetMaterial(0, Tint(*Batch, Material, Color));
    Batch->SetCollisionProfileName(TEXT("NoCollision"));
    Batch->SetCanEverAffectNavigation(false);
    Batch->SetCastShadow(false);
    Batch->RegisterComponent();
    return *Batch;
}

void Box(UInstancedStaticMeshComponent& Batch, const FVector& Center, const FVector& Size,
    double Yaw = 0.0)
{
    Batch.AddInstance(FTransform(FRotator(0.0, Yaw, 0.0), Center, Size / 100.0));
}

void Sign(ARiverlightSlashCourse& Course, const TCHAR* Name, const FText& Message, const FVector& Position,
    float Size, const TCHAR* Color)
{
    auto* Text = NewObject<UTextRenderComponent>(&Course, Name);
    Course.AddInstanceComponent(Text);
    Text->SetupAttachment(Course.GetRootComponent());
    Text->SetMobility(EComponentMobility::Static);
    Text->SetRelativeLocationAndRotation(Position, FRotator(0.0, 180.0, 0.0));
    Text->SetHorizontalAlignment(EHTA_Center);
    Text->SetVerticalAlignment(EVRTA_TextCenter);
    Text->SetTextRenderColor(FColor::FromHex(Color));
    Text->SetWorldSize(Size);
    Text->SetText(Message);
    Text->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Text->SetCastShadow(false);
    Text->RegisterComponent();
}

void DressLane(ARiverlightSlashCourse& Course, UStaticMesh& Cube, UMaterialInterface& Material)
{
    auto& Stone = AddDecor(Course, Cube, Material, TEXT("SlateLane"), TEXT("344C50"));
    auto& Brass = AddDecor(Course, Cube, Material, TEXT("PacingMarks"), TEXT("E1B565"));
    auto& Jade = AddDecor(Course, Cube, Material, TEXT("AimMarks"), TEXT("5ACEC3"));
    auto& Dark = AddDecor(Course, Cube, Material, TEXT("MarkerStone"), TEXT("302E2B"));

    Box(Stone, FVector(-295.0, 0.0, 2.9), FVector(648.0, 226.0, 2.0));
    Box(Stone, FVector(68.0, 0.0, 2.9), FVector(72.0, 220.0, 2.0));
    Box(Brass, FVector(-585.0, 0.0, 4.2), FVector(5.0, 181.0, 0.8));
    Box(Jade, FVector(-585.0, 0.0, 4.5), FVector(12.0, 12.0, 0.8), 45.0);
    for (const double Side : {-1.0, 1.0})
    {
        Box(Jade, FVector(-278.0, Side * 105.0, 4.3), FVector(606.0, 3.2, 0.8));
        for (int32 Distance = 1; Distance <= 5; ++Distance)
        {
            Box(Brass, FVector(-585.0 + Distance * 100.0, Side * 95.0, 4.2),
                FVector(3.2, 17.0, 0.8));
        }

        Box(Dark, FVector(1.0, Side * 112.0, 73.0), FVector(39.0, 17.0, 144.0));
        Box(Dark, FVector(1.0, Side * 112.0, 9.0), FVector(46.0, 27.0, 14.0));
        Box(Jade, FVector(-20.0, Side * 112.0, CenterCueHeight), FVector(4.0, 15.0, 10.0));
        Box(Brass, FVector(-24.0, Side * 128.0, ScoreCueHeight), FVector(11.0, 15.0, 6.0));
        Box(Dark, FVector(-13.0, Side * 128.0, (ScoreCueHeight + 140.0) * 0.5),
            FVector(9.0, 6.0, ScoreCueHeight - 139.0));
        Box(Jade, FVector(82.0, Side * 85.0, 4.2), FVector(35.0, 6.0, 0.8));

        const double CoverY = Side * 144.0;
        Box(Dark, FVector(CoverCenter.X, CoverY, 47.0), FVector(29.0, 27.0, 92.0));
        Box(Brass, FVector(CoverCenter.X - 16.0, CoverY, 84.0), FVector(4.0, 24.0, 8.0));
    }

    Box(Dark, FVector(1.0, -151.0, 96.0), FVector(20.0, 12.0, 187.0));
    Box(Dark, FVector(-3.0, -151.0, MissCueHeight - 36.0), FVector(10.0, 7.0, 132.0));
    Box(Jade, FVector(-12.0, -151.0, MissCueHeight), FVector(5.0, 15.0, 5.0));
    Box(Dark, FVector(-375.0, -156.0, 118.0), FVector(10.0, 136.0, 45.0));
    Box(Dark, FVector(-372.0, -156.0, 54.0), FVector(13.0, 13.0, 105.0));
    Box(Jade, FVector(-381.0, -156.0, 103.0), FVector(2.0, 127.0, 2.5));
    Sign(Course, TEXT("LaneName"), NSLOCTEXT("RiverlightSlash", "LaneName", "STONE CLEAVE"),
        FVector(-381.0, -156.0, 124.0), 14.0f, TEXT("F4E4C7"));
    Sign(Course, TEXT("LaneAction"), NSLOCTEXT("RiverlightSlash", "LaneAction", "ALT  RELEASE  |  M  COVER"),
        FVector(-381.0, -156.0, 109.0), 7.1f, TEXT("AECDCA"));
}
}

ARiverlightSlashCourse::ARiverlightSlashCourse()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickGroup = TG_PostPhysics;

    auto* Root = CreateDefaultSubobject<USceneComponent>(TEXT("CourseRoot"));
    Root->SetMobility(EComponentMobility::Static);
    SetRootComponent(Root);

    Cover = CreateDefaultSubobject<UBoxComponent>(TEXT("CoverBlock"));
    Cover->SetupAttachment(GetRootComponent());
    Cover->SetRelativeLocation(CoverCenter);
    Cover->SetBoxExtent(CoverHalfExtent);
    Cover->SetCollisionProfileName(TEXT("BlockAll"));
    Cover->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Cover->SetGenerateOverlapEvents(false);
    Cover->SetCanEverAffectNavigation(false);

    CoverFace = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CoverFace"));
    CoverFace->SetupAttachment(Cover);
    CoverFace->SetRelativeScale3D(CoverHalfExtent / 50.0);
    CoverFace->SetCollisionProfileName(TEXT("NoCollision"));

    CoverAccent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CoverAccent"));
    CoverAccent->SetupAttachment(Cover);
    CoverAccent->SetRelativeLocation(FVector(-16.0, 0.0, 69.0));
    CoverAccent->SetRelativeScale3D(FVector(0.02, 2.14, 0.075));
    CoverAccent->SetCollisionProfileName(TEXT("NoCollision"));
    CoverAccent->SetCastShadow(false);

    Score = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LastScore"));
    Score->SetupAttachment(GetRootComponent());
    Score->SetCollisionProfileName(TEXT("NoCollision"));
    Score->SetCastShadow(false);
    Score->SetVisibility(false);
}

void ARiverlightSlashCourse::BeginPlay()
{
    Super::BeginPlay();
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (Cube && Material)
    {
        DressLane(*this, *Cube, *Material);
        CoverFace->SetStaticMesh(Cube);
        CoverFace->SetMaterial(0, Tint(*CoverFace, *Material, TEXT("44525C")));
        CoverAccent->SetStaticMesh(Cube);
        CoverAccent->SetMaterial(0, Tint(*CoverAccent, *Material, TEXT("EE8C50")));
        Score->SetStaticMesh(Cube);
        Score->SetMaterial(0, Tint(*Score, *Material, TEXT("593218")));
    }
    SetCoverRaised(false);

    // The Ruin gate already validates the two cap meshes and the released convex body.
    const FTransform StoneTransform(GetActorRotation(), GetActorLocation(), StoneScale);
    Gate = GetWorld()->SpawnActorDeferred<ARiverlightRuinGate>(ARiverlightRuinGate::StaticClass(),
        StoneTransform, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (Gate)
    {
        Gate->FinishSpawning(StoneTransform);
    }
    UE_LOG(LogRiverlightSlashCourse, Display,
        TEXT("Riverlight slash course event=ready gate=%d panel_center=%s width_cm=%.2f aim_z_cm=%.2f score_z_cm=%.2f miss_z_cm=%.2f sill_top_cm=%.2f cover_x_cm=%.2f"),
        IsValid(Gate), *GetActorLocation().ToCompactString(), PanelHalfSpan * 2.0,
        GetActorLocation().Z + CenterCueHeight, GetActorLocation().Z + ScoreCueHeight,
        GetActorLocation().Z + MissCueHeight, GetActorLocation().Z + SillHeight,
        Cover->GetComponentLocation().X);
}

void ARiverlightSlashCourse::EndPlay(const EEndPlayReason::Type Reason)
{
    if (IsValid(Gate) && Reason == EEndPlayReason::Destroyed)
    {
        Gate->Destroy();
    }
    Super::EndPlay(Reason);
}

FVector ARiverlightSlashCourse::GetAimPoint() const
{
    return GetActorTransform().TransformPosition(FVector(0.0, 0.0, CenterCueHeight));
}

void ARiverlightSlashCourse::SetCoverRaised(bool bRaised)
{
    bCoverRaised = bRaised;
    Cover->SetCollisionEnabled(bRaised ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
    CoverFace->SetVisibility(bRaised);
    CoverAccent->SetVisibility(bRaised);
}

bool ARiverlightSlashCourse::PawnOccupies(const FVector& LocalCenter, const FVector& HalfExtent) const
{
    const FVector WorldCenter = GetActorTransform().TransformPosition(LocalCenter);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(SlashCourseResetClearance), false, this);
    const FCollisionObjectQueryParams Pawns(ECC_Pawn);
    return GetWorld()->OverlapAnyTestByObjectType(WorldCenter, GetActorQuat(), Pawns,
        FCollisionShape::MakeBox(HalfExtent), Query);
}

void ARiverlightSlashCourse::ToggleCover()
{
    if (!bCoverRaised && PawnOccupies(CoverCenter, CoverHalfExtent))
    {
        UE_LOG(LogRiverlightSlashCourse, Display, TEXT("Riverlight slash course event=cover_wait reason=occupied"));
        return;
    }
    SetCoverRaised(!bCoverRaised);
    UE_LOG(LogRiverlightSlashCourse, Display,
        TEXT("Riverlight slash course event=cover raised=%d blocking=%d"), bCoverRaised,
        Cover->GetCollisionEnabled() != ECollisionEnabled::NoCollision);
}

void ARiverlightSlashCourse::ResetCourse()
{
    const FVector StoneCenter(0.0, 0.0, 114.0);
    if (!Gate || PawnOccupies(StoneCenter, FVector(PanelFaceDepth, PanelHalfSpan, 114.0)))
    {
        UE_LOG(LogRiverlightSlashCourse, Display, TEXT("Riverlight slash course event=reset_wait reason=occupied"));
        return;
    }

    SetActorTickEnabled(false);
    Gate->SetActorLocation(GetActorLocation(), false, nullptr, ETeleportType::TeleportPhysics);
    Gate->ResetGate();
    SetCoverRaised(false);
    Score->SetVisibility(false);
    SillDrop = 0.0;
    OpenAge = 0.0;
    bRetractionComplete = false;
    bSawApproach = false;
    bCrossed = false;
    LastPilotPosition = FVector::ZeroVector;
    UE_LOG(LogRiverlightSlashCourse, Display,
        TEXT("Riverlight slash course event=reset intact=%d cover_raised=%d"), !Gate->IsCut(), bCoverRaised);
}

void ARiverlightSlashCourse::MarkStone(const FHitResult& Hit, const FVector& SpanAxis, double HalfSpanCm)
{
    const FVector Normal = Hit.ImpactNormal.GetSafeNormal(UE_SMALL_NUMBER, -GetActorForwardVector());
    const FVector Along = FVector::VectorPlaneProject(SpanAxis, Normal).GetSafeNormal(UE_SMALL_NUMBER, GetActorRightVector());
    const double Width = FMath::Clamp(HalfSpanCm * 0.63, 19.0, 64.0);
    const FVector Location = Hit.ImpactPoint + Normal * 1.5;
    Score->SetWorldTransform(FTransform(FRotationMatrix::MakeFromXY(Normal, Along).Rotator(),
        Location, FVector(0.030, Width / 100.0, 0.028)));
    Score->SetVisibility(true);
}

const TCHAR* ARiverlightSlashCourse::ApplySlashContact(const FHitResult& Hit, const FVector& CenterAtHit,
    const FVector& Forward, const FVector& SpanAxis, double HalfSpanCm, uint32 AttackId)
{
    if (Hit.GetComponent() == Cover)
    {
        UE_LOG(LogRiverlightSlashCourse, Display,
            TEXT("Riverlight slash course event=contact attack=%u outcome=cover intact=%d"), AttackId, Gate && !Gate->IsCut());
        return TEXT("cover");
    }
    if (!Gate || Hit.GetActor() != Gate)
    {
        return TEXT("world");
    }
    if (Gate->IsCut())
    {
        return TEXT("stone");
    }

    const FTransform CourseToWorld = GetActorTransform();
    const FVector PlaneNormal = FVector::CrossProduct(Forward, SpanAxis).GetSafeNormal();
    const FVector LocalNormal = CourseToWorld.InverseTransformVectorNoScale(PlaneNormal);
    const FVector LocalCenter = CourseToWorld.InverseTransformPosition(CenterAtHit);
    double LowSeam = TNumericLimits<double>::Max();
    double HighSeam = -TNumericLimits<double>::Max();
    double RequiredHalfSpan = 0.0;
    const auto SeamHeight = [&](double X, double Y)
    {
        return LocalCenter.Z - (LocalNormal.X * (X - LocalCenter.X) + LocalNormal.Y * (Y - LocalCenter.Y))
            / LocalNormal.Z;
    };
    const bool bCanSeparate = FMath::Abs(LocalNormal.Z) >= 0.52
        && FVector::DotProduct(Forward, GetActorForwardVector()) > 0.4;
    if (bCanSeparate)
    {
        for (const double X : {-PanelSampleDepth, PanelSampleDepth})
        {
            for (const double Y : {-PanelHalfSpan, PanelHalfSpan})
            {
                const double Z = SeamHeight(X, Y);
                LowSeam = FMath::Min(LowSeam, Z);
                HighSeam = FMath::Max(HighSeam, Z);
                const FVector Point = CourseToWorld.TransformPosition(FVector(X, Y, Z));
                RequiredHalfSpan = FMath::Max(RequiredHalfSpan, FMath::Abs(FVector::DotProduct(Point - CenterAtHit, SpanAxis)));
            }
        }
        if (LowSeam >= LowestFullSeamHeight && HighSeam <= HighestFullSeamHeight && RequiredHalfSpan <= HalfSpanCm)
        {
            const double X = -PanelFaceDepth;
            const double Rim = PanelHalfSpan * 0.93;
            const FVector SeamStart = CourseToWorld.TransformPosition(FVector(X, -Rim, SeamHeight(X, -Rim)));
            const FVector SeamEnd = CourseToWorld.TransformPosition(FVector(X, Rim, SeamHeight(X, Rim)));
            if (Gate->Cut(CenterAtHit, PlaneNormal, Hit.ImpactPoint, SeamStart, SeamEnd))
            {
                Score->SetVisibility(false);
                const auto* Stone = CastChecked<UProceduralMeshComponent>(Gate->GetRootComponent());
                const double CapTop = Stone->CalcBounds(Stone->GetComponentTransform()).GetBox().Max.Z;
                SillDrop = FMath::Max(0.0, CapTop - GetActorLocation().Z - SillHeight);
                OpenAge = 0.0;
                bRetractionComplete = false;
                bSawApproach = false;
                bCrossed = false;
                if (const auto* Controller = GetWorld()->GetFirstPlayerController(); Controller && Controller->GetPawn())
                {
                    LastPilotPosition = CourseToWorld.InverseTransformPosition(Controller->GetPawn()->GetActorLocation());
                }

                TInlineComponentArray<UProceduralMeshComponent*> Pieces(Gate);
                for (auto* Piece : Pieces)
                {
                    if (Piece != Stone && Piece->IsSimulatingPhysics())
                    {
                        Piece->SetPhysicsLinearVelocity(CourseToWorld.TransformVectorNoScale(FVector(128.0, 340.0, 125.0)));
                    }
                }
                SetActorTickEnabled(true);
                UE_LOG(LogRiverlightSlashCourse, Display,
                    TEXT("Riverlight slash course event=contact attack=%u outcome=cut span_required_cm=%.2f span_available_cm=%.2f seam_low_cm=%.2f seam_high_cm=%.2f sill_drop_cm=%.2f"),
                    AttackId, RequiredHalfSpan, HalfSpanCm, LowSeam, HighSeam, SillDrop);
                return TEXT("cut");
            }
        }
    }

    MarkStone(Hit, SpanAxis, HalfSpanCm);
    UE_LOG(LogRiverlightSlashCourse, Display,
        TEXT("Riverlight slash course event=contact attack=%u outcome=score intact=1 orientation=%d span_required_cm=%.2f span_available_cm=%.2f seam_low_cm=%.2f seam_high_cm=%.2f"),
        AttackId, bCanSeparate, RequiredHalfSpan, HalfSpanCm, bCanSeparate ? LowSeam : 0.0, bCanSeparate ? HighSeam : 0.0);
    return TEXT("score");
}

void ARiverlightSlashCourse::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!IsValid(Gate))
    {
        SetActorTickEnabled(false);
        return;
    }
    if (!bRetractionComplete)
    {
        OpenAge += DeltaSeconds;
        const double Alpha = FMath::SmoothStep(RetractStart, RetractFinish, OpenAge);
        Gate->SetActorLocation(GetActorLocation() - FVector(0.0, 0.0, SillDrop * Alpha),
            false, nullptr, ETeleportType::TeleportPhysics);
        if (OpenAge >= RetractFinish)
        {
            bRetractionComplete = true;
            const auto* Stone = CastChecked<UProceduralMeshComponent>(Gate->GetRootComponent());
            UE_LOG(LogRiverlightSlashCourse, Display,
                TEXT("Riverlight slash course event=open sill_top_cm=%.2f width_cm=%.2f separated=%d"),
                Stone->CalcBounds(Stone->GetComponentTransform()).GetBox().Max.Z - GetActorLocation().Z,
                PanelHalfSpan * 2.0, Gate->IsCut());
        }
    }
    ObserveCrossing();
}

void ARiverlightSlashCourse::ObserveCrossing()
{
    const auto* Controller = GetWorld()->GetFirstPlayerController();
    const auto* Pilot = Controller ? Cast<ACharacter>(Controller->GetPawn()) : nullptr;
    if (!Pilot)
    {
        return;
    }

    const FVector Position = GetActorTransform().InverseTransformPosition(Pilot->GetActorLocation());
    const auto* Movement = Pilot->GetCharacterMovement();
    const bool bWalking = Movement && Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor();
    const bool bNearCenter = FMath::Abs(Position.Y) < PanelHalfSpan - 32.0;
    if (!bWalking || !bNearCenter || FVector::DistSquared(LastPilotPosition, Position) > FMath::Square(80.0))
    {
        bSawApproach = false;
    }
    else if (Position.X < -PanelFaceDepth && Position.X > -175.0)
    {
        bSawApproach = true;
    }
    else if (bSawApproach && bRetractionComplete && Position.X > PanelFaceDepth + 42.0)
    {
        bCrossed = true;
        UE_LOG(LogRiverlightSlashCourse, Display,
            TEXT("Riverlight slash course event=crossed pawn_id=%u local=%s grounded=1 walkable=1"),
            Pilot->GetUniqueID(), *Position.ToCompactString());
    }
    LastPilotPosition = Position;
    if (bCrossed)
    {
        SetActorTickEnabled(false);
    }
}
