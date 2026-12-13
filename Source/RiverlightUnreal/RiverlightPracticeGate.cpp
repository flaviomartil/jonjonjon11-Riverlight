#include "RiverlightPracticeGate.h"

#include "PhysicsEngine/BodyInstance.h"

#include "Algo/Reverse.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "UObject/UObjectGlobals.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightPracticeGate, Log, All);

namespace
{
constexpr double OpeningHalfWidthCm = 114.0;
constexpr double ScreenHalfHeightCm = 101.0;
constexpr double ScreenHalfDepthCm = 11.0;
constexpr int32 PieceCount = 8;

struct FTimberSurface
{
    TArray<FVector> Positions;
    TArray<int32> Triangles;
    TArray<FVector> Normals;
    TArray<FVector2D> UVs;

    void AddFace(TArray<FVector> Face, const FVector& Facing)
    {
        FVector Normal = FVector::CrossProduct(Face[1] - Face[0], Face[2] - Face[0]).GetSafeNormal();
        if (FVector::DotProduct(Normal, Facing) < 0.0)
        {
            Algo::Reverse(Face);
            Normal = -Normal;
        }
        const int32 First = Positions.Num();
        for (const FVector& Point : Face)
        {
            Positions.Add(Point);
            Normals.Add(Normal);
            UVs.Emplace((Point.X + Point.Y) * 0.01, Point.Z * 0.01);
        }
        for (int32 Index = 2; Index < Face.Num(); ++Index)
        {
            Triangles.Append({First, First + Index - 1, First + Index});
        }
    }

    void Build(UProceduralMeshComponent& Mesh, int32 Section) const
    {
        Mesh.CreateMeshSection_LinearColor(Section, Positions, Triangles, Normals, UVs, {}, {}, false);
    }
};

void BuildBoard(UProceduralMeshComponent& Mesh, const TArray<FVector2D>& Profile, const FVector2D& Center)
{
    TArray<FVector> Rings[4];
    TArray<FVector> Hull;
    constexpr double Depths[] = {-10.0, -7.5, 7.5, 10.0};
    for (int32 Ring = 0; Ring < 4; ++Ring)
    {
        const double Bevel = Ring == 0 || Ring == 3 ? 0.955 : 1.0;
        for (const FVector2D& Corner : Profile)
        {
            const FVector2D Local = (Corner - Center) * Bevel;
            const FVector Vertex(Depths[Ring], Local.X, Local.Y);
            Rings[Ring].Add(Vertex);
            Hull.Add(Vertex);
        }
    }
    FTimberSurface Face;
    FTimberSurface Edge;
    Face.AddFace(Rings[0], -FVector::ForwardVector);
    Face.AddFace(Rings[3], FVector::ForwardVector);
    for (int32 Ring = 0; Ring < 3; ++Ring)
    {
        for (int32 Index = 0; Index < Profile.Num(); ++Index)
        {
            const int32 Next = (Index + 1) % Profile.Num();
            const FVector2D Out = (Profile[Index] + Profile[Next]) * 0.5 - Center;
            Edge.AddFace({Rings[Ring][Index], Rings[Ring + 1][Index], Rings[Ring + 1][Next], Rings[Ring][Next]},
                FVector(0.0, Out.X, Out.Y));
        }
    }
    Face.Build(Mesh, 0);
    Edge.Build(Mesh, 1);
    Mesh.SetCollisionConvexMeshes({Hull});
}
}

ARiverlightPracticeGate::ARiverlightPracticeGate()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickGroup = TG_PostPhysics;

    Frame = CreateDefaultSubobject<USceneComponent>(TEXT("TimberFrame"));
    SetRootComponent(Frame);
    ScreenSkin = CreateDefaultSubobject<USceneComponent>(TEXT("ScreenSkin"));
    ScreenSkin->SetupAttachment(Frame);
    ScreenBlocker = CreateDefaultSubobject<UBoxComponent>(TEXT("ScreenBlocker"));
    ScreenBlocker->SetupAttachment(Frame);
    ScreenBlocker->SetRelativeLocation(FVector(0.0, 0.0, ScreenHalfHeightCm));
    ScreenBlocker->InitBoxExtent(FVector(ScreenHalfDepthCm, OpeningHalfWidthCm, ScreenHalfHeightCm));
    ScreenBlocker->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    ScreenBlocker->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    ScreenBlocker->SetGenerateOverlapEvents(false);
}

void ARiverlightPracticeGate::SetCourtyardProp(bool bLowBarrier)
{
    bCourtyardProp = true;
    bCourtyardLowBarrier = bLowBarrier;
}

void ARiverlightPracticeGate::BeginPlay()
{
    Super::BeginPlay();
    BuildScreen();
    UE_LOG(LogRiverlightPracticeGate, Display,
        TEXT("[RiverlightPracticeGate] event=ready integrity=%d blocker=%d pieces=%d collider=%s x_cm=%.2f y_cm=%.2f z_cm=%.2f width_cm=%.2f height_cm=%.2f depth_cm=%.2f"),
        Integrity, ScreenBlocker->K2_IsQueryCollisionEnabled(), Pieces.Num(), *ScreenBlocker->GetName(),
        GetActorLocation().X, GetActorLocation().Y, GetActorLocation().Z,
        OpeningHalfWidthCm * 2.0, ScreenHalfHeightCm * 2.0, ScreenHalfDepthCm * 2.0);
}

void ARiverlightPracticeGate::BuildScreen()
{
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Cube || !Base)
    {
        ScreenBlocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        UE_LOG(LogRiverlightPracticeGate, Error, TEXT("[RiverlightPracticeGate] event=build_failed"));
        return;
    }

    const auto Paint = [this, Base](const TCHAR* Hex)
    {
        UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Base, this);
        Material->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FColor::FromHex(Hex)));
        Material->SetScalarParameterValue(TEXT("Roughness"), 0.83f);
        return Material;
    };
    UMaterialInterface* FrameWood = Paint(TEXT("493B35"));
    UMaterialInterface* TrimWood = Paint(TEXT("30645C"));
    UMaterialInterface* Stone = Paint(TEXT("777E79"));
    UMaterialInterface* Bronze = Paint(TEXT("A98853"));
    UMaterialInterface* Engraving = Paint(TEXT("917250"));
    UMaterialInterface* FreshSplit = Paint(TEXT("C6975E"));
    UMaterialInterface* PanelPaint[] = {
        Paint(TEXT("715542")), Paint(TEXT("805E46")), Paint(TEXT("735041")), Paint(TEXT("8D6549"))
    };

    const auto PlaceBox = [this, Cube](const TCHAR* Name, USceneComponent& Parent, UMaterialInterface* Material,
        const FVector& Position, const FVector& Size, bool bCollision = false, const FRotator& Rotation = FRotator::ZeroRotator)
    {
        const FName UniqueName = MakeUniqueObjectName(this, UStaticMeshComponent::StaticClass(), FName(Name));
        UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(this, UniqueName);
        AddInstanceComponent(Component);
        Component->SetupAttachment(&Parent);
        Component->SetStaticMesh(Cube);
        Component->SetMaterial(0, Material);
        Component->SetRelativeLocationAndRotation(Position, Rotation);
        Component->SetRelativeScale3D(Size * 0.01);
        Component->SetCollisionProfileName(bCollision && !bCourtyardProp ? TEXT("BlockAll") : TEXT("NoCollision"));
        if (bCourtyardProp && &Parent == Frame.Get())
        {
            // The cube's simple collision follows the opaque frame's exact transform.
            // Actor collision is disabled with visibility when the screen is stowed.
            Component->SetCollisionObjectType(ECC_WorldDynamic);
            Component->SetCollisionResponseToAllChannels(ECR_Ignore);
            Component->SetCollisionResponseToChannel(ECC_Camera, ECR_Block);
            Component->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        }
        Component->SetGenerateOverlapEvents(false);
        Component->RegisterComponent();
        return Component;
    };
    if (!bCourtyardLowBarrier)
    {
        for (const int32 Side : {-1, 1})
        {
            const double Y = Side * 133.0;
            PlaceBox(TEXT("ScreenStoneFoot"), *Frame, Stone, FVector(0.0, Y, 12.0), FVector(61.0, 35.0, 24.0), true);
            PlaceBox(TEXT("ScreenFramePost"), *Frame, FrameWood, FVector(0.0, Y, 117.0), FVector(35.0, 34.0, 222.0), true);
            PlaceBox(TEXT("ScreenPostBand"), *Frame, Bronze, FVector(0.0, Y, 186.0), FVector(37.0, 36.0, 6.0));
            PlaceBox(TEXT("ScreenPostCrown"), *Frame, TrimWood, FVector(0.0, Y, 231.0), FVector(45.0, 44.0, 12.0));
            PlaceBox(TEXT("ScreenApproachStripe"), *Frame, Bronze, FVector(-77.0, Side * 94.0, 3.9),
                FVector(62.0, 4.0, 0.8));
        }
        PlaceBox(TEXT("ScreenLintel"), *Frame, FrameWood, FVector(0.0, 0.0, 223.0), FVector(43.0, 316.0, 28.0), true);
        PlaceBox(TEXT("ScreenLintelTrim"), *Frame, TrimWood, FVector(0.0, 0.0, 239.0), FVector(48.0, 329.0, 8.0));
        PlaceBox(TEXT("ScreenPlaque"), *Frame, TrimWood, FVector(-24.0, 0.0, 222.0), FVector(8.0, 113.0, 22.0));

        UTextRenderComponent* Label = NewObject<UTextRenderComponent>(this, TEXT("ScreenName"));
        AddInstanceComponent(Label);
        Label->SetupAttachment(Frame);
        Label->SetRelativeLocationAndRotation(FVector(-29.0, 0.0, 222.0), FRotator(0.0, 180.0, 0.0));
        Label->SetHorizontalAlignment(EHTA_Center);
        Label->SetVerticalAlignment(EVRTA_TextCenter);
        Label->SetWorldSize(11.0f);
        Label->SetTextRenderColor(FColor(242, 221, 174));
        Label->SetText(NSLOCTEXT("RiverlightPracticeGate", "ScreenName", "TIMBER SCREEN"));
        Label->SetCastShadow(false);
        Label->RegisterComponent();
    }

    DamageMark = NewObject<USceneComponent>(this, TEXT("VisibleSplit"));
    AddInstanceComponent(DamageMark);
    DamageMark->SetupAttachment(ScreenSkin);
    DamageMark->RegisterComponent();

    constexpr double CutLeft[] = {101.0, 115.0, 84.0, 105.0};
    constexpr double CutRight[] = {115.0, 84.0, 105.0, 92.0};
    for (int32 Column = 0; Column < 4; ++Column)
    {
        const double MinY = -112.0 + Column * 56.5;
        const double MaxY = MinY + 54.5;
        const double MidY = (MinY + MaxY) * 0.5;
        const double MidZ = (CutLeft[Column] + CutRight[Column]) * 0.5;
        for (const bool bTop : {false, true})
        {
            const TArray<FVector2D> Profile = bTop
                ? TArray<FVector2D>{{MinY, CutLeft[Column] + 1.0}, {MaxY, CutRight[Column] + 1.0},
                    {MaxY, 200.0}, {MinY, 200.0}}
                : TArray<FVector2D>{{MinY, 4.0}, {MaxY, 4.0}, {MaxY, CutRight[Column] - 1.0}, {MinY, CutLeft[Column] - 1.0}};
            const FVector2D Center(MidY, bTop ? (MidZ + 200.0) * 0.5 : (MidZ + 4.0) * 0.5);
            UProceduralMeshComponent* Piece = NewObject<UProceduralMeshComponent>(this);
            AddInstanceComponent(Piece);
            Piece->SetupAttachment(ScreenSkin);
            Piece->SetRelativeLocation(FVector(0.0, Center.X, Center.Y));
            Piece->bUseComplexAsSimpleCollision = false;
            Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Piece->SetCollisionObjectType(ECC_PhysicsBody);
            Piece->SetCollisionResponseToAllChannels(ECR_Ignore);
            Piece->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
            Piece->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
            Piece->SetGenerateOverlapEvents(false);
            Piece->SetCanEverAffectNavigation(false);
            Piece->SetLinearDamping(0.7f);
            Piece->SetAngularDamping(2.4f);
            BuildBoard(*Piece, Profile, Center);
            Piece->SetMaterial(0, PanelPaint[Column]);
            Piece->SetMaterial(1, FreshSplit);
            Piece->RegisterComponent();
            Piece->SetNotifyRigidBodyCollision(true);
            Piece->OnComponentHit.AddDynamic(this, &ThisClass::OnPieceHit);
            Pieces.Add(Piece);
            AnchoredTransforms.Add(Piece->GetRelativeTransform());
        }

        for (const double Stripe : {-11.0, 9.0})
        {
            GrainMarks.Add(PlaceBox(TEXT("ScreenGrain"), *ScreenSkin, Engraving,
                FVector(-10.2, MidY + Stripe, MidZ * 0.5), FVector(0.7, 0.8, MidZ * 0.61)));
            GrainMarks.Add(PlaceBox(TEXT("ScreenGrain"), *ScreenSkin, Engraving,
                FVector(-10.2, MidY - Stripe, (MidZ + 196.0) * 0.5), FVector(0.7, 0.8, (196.0 - MidZ) * 0.61)));
        }
        const double SplitRise = CutRight[Column] - CutLeft[Column];
        const double SplitRun = MaxY - MinY;
        PlaceBox(TEXT("ScreenFractureScar"), *DamageMark, FreshSplit, FVector(-10.9, MidY, MidZ),
            FVector(1.1, FVector2D(SplitRun, SplitRise).Size(), 5.0), false,
            FRotator(0.0, 0.0, -FMath::RadiansToDegrees(FMath::Atan2(SplitRise, SplitRun))));
    }
    FloorContactCounts.SetNumZeroed(Pieces.Num());
    ReleasedPositions.SetNum(Pieces.Num());
    DamageMark->SetVisibility(false, true);
}

void ARiverlightPracticeGate::BindPilot(ACharacter& Player)
{
    Pilot = &Player;
    bApproachedOpening = false;
    bCrossed = false;
}

bool ARiverlightPracticeGate::BlocksGuidedAirLane(const FVector& Launch, const FVector& Student, double FloorZ) const
{
    if (!GetActorEnableCollision() || IsHidden())
    {
        return false;
    }

    // Include the receiver's launch, hook recoil, spike travel and space to recover on foot.
    // The student's pursuit and manual descent can approach that area from either side.
    TInlineComponentArray<UPrimitiveComponent*> Components(this);
    for (const UPrimitiveComponent* Component : Components)
    {
        if (!Component->IsQueryCollisionEnabled() || Component->GetCollisionResponseToChannel(ECC_Pawn) != ECR_Block)
        {
            continue;
        }
        const FBox Bounds = Component->Bounds.GetBox();
        if (Bounds.Max.Z <= FloorZ + 4.0 || Bounds.Min.Z > FloorZ + 430.0)
        {
            continue;
        }
        const auto DistanceSquared2D = [&Bounds](const FVector& Point)
        {
            const FVector Projected(Point.X, Point.Y, Bounds.GetCenter().Z);
            return Bounds.ComputeSquaredDistanceToPoint(Projected);
        };
        if (DistanceSquared2D(Launch) <= FMath::Square(310.0)
            || DistanceSquared2D(Student) <= FMath::Square(220.0))
        {
            return true;
        }
    }
    return false;
}

void ARiverlightPracticeGate::StowForGuidedAir()
{
    if (bStowedForGuidedAir)
    {
        return;
    }
    bStowedForGuidedAir = true;
    SetActorEnableCollision(false);
    SetActorHiddenInGame(true);
    UE_LOG(LogTemp, Display, TEXT("[RiverlightGuidedAir] event=screen_stowed screen_id=%u at=%s"),
        GetUniqueID(), *GetActorLocation().ToCompactString());
}

bool ARiverlightPracticeGate::RestoreWhenGuidedAirLaneClear()
{
    if (!bStowedForGuidedAir)
    {
        return true;
    }

    // Use the component collision settings because actor collision is disabled while stowed.
    // The extra space covers a standing capsule and an airborne approach above the top.
    TInlineComponentArray<UPrimitiveComponent*> Components(this);
    for (const UPrimitiveComponent* Component : Components)
    {
        const FBodyInstance* Body = Component->GetBodyInstance();
        if (!Body || Body->GetCollisionEnabled(false) == ECollisionEnabled::NoCollision
            || Component->GetCollisionResponseToChannel(ECC_Pawn) != ECR_Block)
        {
            continue;
        }
        const FBox Bounds = Component->Bounds.GetBox();
        const FBox Clearance(Bounds.Min - FVector(8, 8, 45), Bounds.Max + FVector(8, 8, 350));
        if (GetWorld()->OverlapAnyTestByObjectType(Clearance.GetCenter(), FQuat::Identity,
            FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeBox(Clearance.GetExtent())))
        {
            return false;
        }
    }
    SetActorHiddenInGame(false);
    SetActorEnableCollision(true);
    bStowedForGuidedAir = false;
    UE_LOG(LogTemp, Display, TEXT("[RiverlightGuidedAir] event=screen_restored screen_id=%u at=%s"),
        GetUniqueID(), *GetActorLocation().ToCompactString());
    return true;
}

bool ARiverlightPracticeGate::SweepStrike(const FVector& Start, const FVector& End, double Radius, FHitResult& Hit)
{
    if (bStowedForGuidedAir || IsOpen() || !ScreenBlocker->K2_IsQueryCollisionEnabled())
    {
        return false;
    }
    const FCollisionShape Shape = FCollisionShape::MakeSphere(static_cast<float>(Radius));
    if (ScreenBlocker->SweepComponent(Hit, Start, End, FQuat::Identity, Shape))
    {
        return true;
    }
    if (!ScreenBlocker->OverlapComponent(Start, FQuat::Identity, Shape))
    {
        return false;
    }
    const FTransform Transform = ScreenBlocker->GetComponentTransform();
    const FVector Local = Transform.InverseTransformPosition(Start);
    const FVector Extent = ScreenBlocker->GetUnscaledBoxExtent();
    const FVector Point(FMath::Clamp(Local.X, -Extent.X, Extent.X), FMath::Clamp(Local.Y, -Extent.Y, Extent.Y),
        FMath::Clamp(Local.Z, -Extent.Z, Extent.Z));
    const FVector WorldPoint = Transform.TransformPosition(Point);
    const FVector Normal = (Start - WorldPoint).GetSafeNormal(UE_SMALL_NUMBER, -GetActorForwardVector());
    Hit = FHitResult(this, ScreenBlocker, WorldPoint, Normal);
    Hit.Location = Start;
    Hit.Time = 0.0f;
    Hit.bBlockingHit = true;
    Hit.bStartPenetrating = true;
    return true;
}

bool ARiverlightPracticeGate::IsGateBlocker(const UPrimitiveComponent* Component) const
{
    return Component && Component == ScreenBlocker;
}

void ARiverlightPracticeGate::ApplyStrike(const ACharacter& Striker, const TCHAR* Move, int32 Damage,
    const FHitResult& Hit, double Seconds, FVector SweepPoint, double VisibleErrorCm, double RadiusCm)
{
    if (IsOpen() || Damage <= 0 || Pieces.Num() != PieceCount)
    {
        return;
    }
    const int32 Before = Integrity;
    Integrity = FMath::Max(0, Integrity - Damage);
    UE_LOG(LogRiverlightPracticeGate, Display,
        TEXT("[RiverlightPracticeGate] event=strike move=%s integrity_before=%d integrity_after=%d damage=%d pawn_id=%u grounded=%d elapsed_ms=%.3f collider=%s hit_x_cm=%.3f hit_y_cm=%.3f hit_z_cm=%.3f sweep_x_cm=%.3f sweep_y_cm=%.3f sweep_z_cm=%.3f visual_error_cm=%.3f radius_cm=%.3f"),
        Move, Before, Integrity, Damage, Striker.GetUniqueID(), Striker.GetCharacterMovement()->IsMovingOnGround(),
        Seconds * 1000.0, *ScreenBlocker->GetName(), Hit.ImpactPoint.X, Hit.ImpactPoint.Y, Hit.ImpactPoint.Z,
        SweepPoint.X, SweepPoint.Y, SweepPoint.Z, VisibleErrorCm, RadiusCm);
    if (IsOpen())
    {
        Fracture(Striker);
    }
    else
    {
        FlexAge = 0.0;
        ScreenSkin->SetRelativeRotation(FRotator(-3.35, 0.0, 0.0));
        DamageMark->SetVisibility(true, true);
        SetActorTickEnabled(true);
    }
}

void ARiverlightPracticeGate::Fracture(const ACharacter& Striker)
{
    ScreenBlocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    DamageMark->SetVisibility(false, true);
    for (UStaticMeshComponent* Grain : GrainMarks)
    {
        Grain->SetVisibility(false);
    }
    DebrisAge = SlowDebrisAge = 0.0;
    NextDebrisSample = 0.15;
    bSettled = false;
    const FTransform GateTransform = GetActorTransform();
    int32 Simulating = 0;
    for (int32 Index = 0; Index < Pieces.Num(); ++Index)
    {
        UProceduralMeshComponent& Piece = *Pieces[Index];
        FloorContactCounts[Index] = 0;
        ReleasedPositions[Index] = Piece.GetComponentLocation();
        Piece.SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        Piece.SetSimulatePhysics(true);
        if (Piece.IsSimulatingPhysics())
        {
            const double Side = Index < PieceCount / 2 ? -1.0 : 1.0;
            const double Upper = Index % 2 == 0 ? 0.0 : 1.0;
            Piece.SetPhysicsLinearVelocity(GateTransform.TransformVectorNoScale(
                FVector(133.0 + 9.0 * Index + 41.0 * Upper, Side * (26.0 + Index * 3.0), 20.0 + 28.0 * Upper)));
            Piece.SetPhysicsAngularVelocityInDegrees(GateTransform.TransformVectorNoScale(
                FVector(Side * 18.0, 122.0 + 13.0 * Index, Side * (19.0 + 4.0 * Index))));
            ++Simulating;
        }
    }
    if (Simulating != Pieces.Num())
    {
        UE_LOG(LogRiverlightPracticeGate, Error,
            TEXT("[RiverlightPracticeGate] event=fracture_failed pieces=%d simulating=%d"), Pieces.Num(), Simulating);
        ResetGate();
        return;
    }
    UE_LOG(LogRiverlightPracticeGate, Display,
        TEXT("[RiverlightPracticeGate] event=fracture pawn_id=%u integrity=%d pieces=%d simulating=%d blocker=%d bounded=1"),
        Striker.GetUniqueID(), Integrity, Pieces.Num(), Simulating, ScreenBlocker->K2_IsQueryCollisionEnabled());
    SetActorTickEnabled(true);
    ObserveCrossing();
}

void ARiverlightPracticeGate::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!IsOpen())
    {
        FlexAge += DeltaSeconds;
        const double Rack = -0.7 - 2.65 * FMath::Exp(-8.0 * FlexAge) * FMath::Cos(19.0 * FlexAge);
        ScreenSkin->SetRelativeRotation(FRotator(Rack, 0.0, 0.0));
        if (FlexAge >= 0.65)
        {
            ScreenSkin->SetRelativeRotation(FRotator(-0.7, 0.0, 0.0));
            SetActorTickEnabled(false);
        }
        return;
    }
    if (!bSettled)
    {
        ReadDebris(DeltaSeconds);
    }
    if (!bCrossed)
    {
        ObserveCrossing();
    }
    if (bSettled && (bCrossed || !Pilot.IsValid()))
    {
        SetActorTickEnabled(false);
    }
}

void ARiverlightPracticeGate::ObserveCrossing()
{
    const ACharacter* Player = Pilot.Get();
    if (!Player)
    {
        return;
    }
    const FVector World = Player->GetActorLocation();
    const FVector Local = GetActorTransform().InverseTransformPosition(World);
    const UCharacterMovementComponent* Movement = Player->GetCharacterMovement();
    const double Radius = Player->GetSimpleCollisionRadius();
    const bool bWalkingInLane = FMath::Abs(Local.Y) + Radius < OpeningHalfWidthCm
        && Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor();
    if (!bWalkingInLane)
    {
        bApproachedOpening = false;
        return;
    }
    const double BodyEdge = ScreenHalfDepthCm + Radius;
    if (!bApproachedOpening && Local.X <= -BodyEdge + 1.0)
    {
        ApproachLocalX = Local.X;
        bApproachedOpening = true;
    }
    const double ForwardSpeed = FVector::DotProduct(Player->GetVelocity(), GetActorForwardVector());
    if (bApproachedOpening && Local.X > BodyEdge && ForwardSpeed > 5.0)
    {
        bCrossed = true;
        UE_LOG(LogRiverlightPracticeGate, Display,
            TEXT("[RiverlightPracticeGate] event=passage_crossed pawn_id=%u integrity=%d pieces=%d blocker=%d grounded=1 walkable=1 x_cm=%.3f y_cm=%.3f z_cm=%.3f local_x_cm=%.3f from_local_x_cm=%.3f speed_cm_s=%.3f"),
            Player->GetUniqueID(), Integrity, Pieces.Num(), ScreenBlocker->K2_IsQueryCollisionEnabled(),
            World.X, World.Y, World.Z, Local.X, ApproachLocalX, ForwardSpeed);
    }
}

void ARiverlightPracticeGate::OnPieceHit(UPrimitiveComponent* HitComponent, AActor* OtherActor,
    UPrimitiveComponent* OtherComponent, FVector NormalImpulse, const FHitResult& Hit)
{
    if (!IsOpen() || OtherActor == this || !OtherComponent || OtherComponent->GetCollisionObjectType() != ECC_WorldStatic
        || FMath::Abs(Hit.ImpactNormal.Z) < 0.6)
    {
        return;
    }
    for (int32 Index = 0; Index < Pieces.Num(); ++Index)
    {
        if (Pieces[Index] == HitComponent)
        {
            ++FloorContactCounts[Index];
            return;
        }
    }
}

void ARiverlightPracticeGate::ReadDebris(float DeltaSeconds)
{
    DebrisAge += DeltaSeconds;
    double MaxSpeed = 0.0;
    double MaxAngularSpeed = 0.0;
    double MaxDisplacement = 0.0;
    int32 FloorContacts = 0;
    int32 Simulating = 0;
    bool bBounded = true;
    for (int32 Index = 0; Index < Pieces.Num(); ++Index)
    {
        const UProceduralMeshComponent& Piece = *Pieces[Index];
        const FVector World = Piece.GetComponentLocation();
        const FVector Local = GetActorTransform().InverseTransformPosition(World);
        MaxSpeed = FMath::Max(MaxSpeed, Piece.GetPhysicsLinearVelocity().Size());
        MaxAngularSpeed = FMath::Max(MaxAngularSpeed, Piece.GetPhysicsAngularVelocityInDegrees().Size());
        MaxDisplacement = FMath::Max(MaxDisplacement, FVector::Distance(ReleasedPositions[Index], World));
        bBounded &= FMath::Abs(Local.X) <= 720.0 && FMath::Abs(Local.Y) <= 530.0 && Local.Z >= -20.0 && Local.Z <= 320.0;
        FloorContacts += FloorContactCounts[Index] > 0;
        Simulating += Piece.IsSimulatingPhysics();
    }
    SlowDebrisAge = FloorContacts == Pieces.Num() && MaxSpeed <= 9.0 && MaxAngularSpeed <= 24.0
        ? SlowDebrisAge + DeltaSeconds : 0.0;
    bSettled = SlowDebrisAge >= 0.25;
    if (bSettled || DebrisAge >= NextDebrisSample)
    {
        UE_LOG(LogRiverlightPracticeGate, Display,
            TEXT("[RiverlightPracticeGate] event=%s pieces=%d simulating=%d floor_contacts=%d max_speed_cm_s=%.3f max_angular_deg_s=%.3f max_displacement_cm=%.3f bounded=%d elapsed_s=%.3f"),
            bSettled ? TEXT("settled") : TEXT("debris_sample"), Pieces.Num(), Simulating, FloorContacts,
            MaxSpeed, MaxAngularSpeed, MaxDisplacement, bBounded, DebrisAge);
        NextDebrisSample += DebrisAge < 2.0 ? 0.25 : 0.80;
    }
}

void ARiverlightPracticeGate::ResetGate()
{
    if (Pieces.Num() != PieceCount)
    {
        return;
    }
    Integrity = FullIntegrity;
    bSettled = bCrossed = bApproachedOpening = false;
    ScreenSkin->SetRelativeRotation(FRotator::ZeroRotator);
    int32 Attached = 0;
    int32 Simulating = 0;
    for (int32 Index = 0; Index < Pieces.Num(); ++Index)
    {
        UProceduralMeshComponent& Piece = *Pieces[Index];
        Piece.SetSimulatePhysics(false);
        Piece.SetCollisionEnabled(ECollisionEnabled::NoCollision);
        if (Piece.GetAttachParent() != ScreenSkin)
        {
            Piece.AttachToComponent(ScreenSkin, FAttachmentTransformRules::KeepWorldTransform);
        }
        Piece.SetRelativeTransform(AnchoredTransforms[Index], false, nullptr, ETeleportType::TeleportPhysics);
        Attached += Piece.GetAttachParent() == ScreenSkin && Piece.GetRelativeTransform().Equals(AnchoredTransforms[Index], 0.01);
        Simulating += Piece.IsSimulatingPhysics();
    }
    for (UStaticMeshComponent* Grain : GrainMarks)
    {
        Grain->SetVisibility(true);
    }
    DamageMark->SetVisibility(false, true);
    ScreenBlocker->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    SetActorTickEnabled(false);
    UE_LOG(LogRiverlightPracticeGate, Display,
        TEXT("[RiverlightPracticeGate] event=restored integrity=%d blocker=%d pieces=%d simulating=%d attached=%d walk_clear_cm=%.3f"),
        Integrity, ScreenBlocker->K2_IsQueryCollisionEnabled(), Pieces.Num(), Simulating, Attached, OpeningHalfWidthCm * 2.0);
}
