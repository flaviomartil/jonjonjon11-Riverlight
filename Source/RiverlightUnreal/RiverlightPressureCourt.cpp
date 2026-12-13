#include "RiverlightPressureCourt.h"

#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightPressureCourt, Log, All);

namespace
{
const FVector LooseStart(0, -77, 64.2);
const FVector BracedStart(0, 77, 64.2);
const FVector BodyScale(0.70, 0.72, 1.28);
const FVector CoverCenter(-190, 0, 192);
const FVector CoverExtent(17, 172, 192);
constexpr float LooseMassKg = 38.0f;
constexpr double MaxImpulseNs = 115.0;
constexpr double ObserveSeconds = 0.72;
constexpr double CentimetresPerMetre = 100.0;

UMaterialInstanceDynamic* Tint(UObject& Owner, UMaterialInterface& Base, const TCHAR* Color)
{
    auto* Surface = UMaterialInstanceDynamic::Create(&Base, &Owner);
    Surface->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FColor::FromHex(Color)));
    Surface->SetScalarParameterValue(TEXT("Roughness"), 0.83f);
    return Surface;
}

UInstancedStaticMeshComponent& AddBatch(AActor& Court, UStaticMesh& Cube, UMaterialInterface& Material,
    const TCHAR* Name, const TCHAR* Color)
{
    auto* Mesh = NewObject<UInstancedStaticMeshComponent>(&Court, Name);
    Court.AddInstanceComponent(Mesh);
    Mesh->SetupAttachment(Court.GetRootComponent());
    Mesh->SetMobility(EComponentMobility::Static);
    Mesh->SetStaticMesh(&Cube);
    Mesh->SetMaterial(0, Tint(*Mesh, Material, Color));
    Mesh->SetCollisionProfileName(TEXT("NoCollision"));
    Mesh->SetCanEverAffectNavigation(false);
    Mesh->RegisterComponent();
    return *Mesh;
}

void Box(UInstancedStaticMeshComponent& Mesh, const FVector& Center, const FVector& Size,
    const FRotator& Rotation = FRotator::ZeroRotator)
{
    Mesh.AddInstance(FTransform(Rotation, Center, Size / CentimetresPerMetre));
}

void AddSign(AActor& Court, const TCHAR* Name, FText Message, const FVector& Center, float Height, const TCHAR* Color)
{
    auto* Sign = NewObject<UTextRenderComponent>(&Court, Name);
    Court.AddInstanceComponent(Sign);
    Sign->SetupAttachment(Court.GetRootComponent());
    Sign->SetRelativeLocationAndRotation(Center, FRotator(0, 180, 0));
    Sign->SetMobility(EComponentMobility::Static);
    Sign->SetHorizontalAlignment(EHTA_Center);
    Sign->SetVerticalAlignment(EVRTA_TextCenter);
    Sign->SetWorldSize(Height);
    Sign->SetTextRenderColor(FColor::FromHex(Color));
    Sign->SetText(MoveTemp(Message));
    Sign->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Sign->SetCastShadow(false);
    Sign->RegisterComponent();
}

void AddBodyMark(AActor& Court, UStaticMeshComponent& Body, UStaticMesh& Cube,
    UMaterialInterface& Base, const TCHAR* Name, const TCHAR* Color)
{
    auto* Face = NewObject<UStaticMeshComponent>(&Court, Name);
    Court.AddInstanceComponent(Face);
    Face->SetupAttachment(&Body);
    Face->SetMobility(EComponentMobility::Movable);
    Face->SetRelativeLocation(FVector(-50.7, 0, 4));
    Face->SetRelativeRotation(FRotator(45, 0, 0));
    Face->SetRelativeScale3D(FVector(0.012, 0.42, 0.35));
    Face->SetStaticMesh(&Cube);
    Face->SetMaterial(0, Tint(*Face, Base, Color));
    Face->SetCollisionProfileName(TEXT("NoCollision"));
    Face->SetCastShadow(false);
    Face->RegisterComponent();
}

void AddCatchRail(AActor& Court, const TCHAR* Name, const FVector& Center, const FVector& HalfSize)
{
    auto* BoxComponent = NewObject<UBoxComponent>(&Court, Name);
    Court.AddInstanceComponent(BoxComponent);
    BoxComponent->SetupAttachment(Court.GetRootComponent());
    BoxComponent->SetRelativeLocation(Center);
    BoxComponent->SetMobility(EComponentMobility::Static);
    BoxComponent->SetBoxExtent(HalfSize);
    BoxComponent->SetCollisionObjectType(ECC_WorldStatic);
    BoxComponent->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
    BoxComponent->SetCollisionResponseToAllChannels(ECR_Ignore);
    BoxComponent->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
    BoxComponent->SetGenerateOverlapEvents(false);
    BoxComponent->SetCanEverAffectNavigation(false);
    BoxComponent->RegisterComponent();
}

void DressCourt(AActor& Court, UStaticMesh& Cube, UMaterialInterface& Base)
{
    auto& Slate = AddBatch(Court, Cube, Base, TEXT("PressureLanePaving"), TEXT("384A4B"));
    auto& Water = AddBatch(Court, Cube, Base, TEXT("LooseWitnessMarks"), TEXT("68CBDA"));
    auto& Brass = AddBatch(Court, Cube, Base, TEXT("BracedWitnessMarks"), TEXT("E9B76A"));
    auto& Struts = AddBatch(Court, Cube, Base, TEXT("PressureLaneStructure"), TEXT("302C2A"));

    Box(Slate, FVector(-263, 0, 2.2), FVector(575, 318, 1.4));
    Box(Slate, FVector(130, 0, 2.25), FVector(218, 318, 1.4));
    Box(Water, FVector(-540, 0, 3.3), FVector(4, 300, 0.8));
    Box(Water, FVector(-540, 0, 4.1), FVector(16, 16, 0.9), FRotator(0, 45, 0));
    Box(Water, FVector(-220, -151, 3.35), FVector(650, 3.5, 0.8));
    Box(Brass, FVector(-220, 151, 3.35), FVector(650, 3.5, 0.8));

    for (int32 Mark = 0; Mark <= 4; ++Mark)
    {
        const double X = Mark * 50 - 40;
        Box(Water, FVector(X, -77, 3.42), FVector(3, Mark == 0 ? 87 : 66, 0.8));
        Box(Brass, FVector(X, 77, 3.42), FVector(3, Mark == 0 ? 87 : 66, 0.8));
    }

    Box(Struts, FVector(32, 77, 5), FVector(113, 95, 8));
    for (const double Side : {-1.0, 1.0})
    {
        Box(Struts, FVector(50, 77 + Side * 34, 35), FVector(14, 14, 76), FRotator(28, 0, 0));
        Box(Brass, FVector(59, 77 + Side * 34, 5.8), FVector(18, 18, 4.5));
        Box(Struts, FVector(150, Side * 156, 28), FVector(274, 9, 51));
        Box(Brass, FVector(150, Side * 156, 55), FVector(274, 10, 3));
    }
    Box(Struts, FVector(293, 0, 24), FVector(14, 321, 46));
    Box(Brass, FVector(293, 0, 47), FVector(16, 321, 2));
    AddCatchRail(Court, TEXT("PressureRearCatch"), FVector(293, 0, 40), FVector(7, 160, 40));
    AddCatchRail(Court, TEXT("PressureLeftCatch"), FVector(150, -156, 40), FVector(137, 5, 40));
    AddCatchRail(Court, TEXT("PressureRightCatch"), FVector(150, 156, 40), FVector(137, 5, 40));

    Box(Struts, FVector(-421, -134, 117), FVector(8, 207, 49));
    Box(Struts, FVector(-417, -134, 55), FVector(12, 10, 113));
    Box(Water, FVector(-426, -134, 95), FVector(3, 199, 2.3));
    AddSign(Court, TEXT("PressureLaneLabel"), NSLOCTEXT("RiverlightPressure", "Lane", "PRESSURE COURT"),
        FVector(-426, -134, 126), 13.3f, TEXT("D7EDE9"));
    AddSign(Court, TEXT("PressureLooseLabel"), NSLOCTEXT("RiverlightPressure", "Loose", "LOOSE  38 kg"),
        FVector(-36, -77, 149), 12.1f, TEXT("D2F5FF"));
    AddSign(Court, TEXT("PressureBracedLabel"), NSLOCTEXT("RiverlightPressure", "Braced", "BRACED"),
        FVector(-36, 77, 149), 12.1f, TEXT("FCEBC1"));
}
}

ARiverlightPressureCourt::ARiverlightPressureCourt()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    auto* Root = CreateDefaultSubobject<USceneComponent>(TEXT("PressureCourtRoot"));
    Root->SetMobility(EComponentMobility::Static);
    SetRootComponent(Root);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    LooseBody = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LooseWitnessBody"));
    LooseBody->SetupAttachment(Root);
    LooseBody->SetMobility(EComponentMobility::Movable);
    LooseBody->SetStaticMesh(Cube.Object);
    LooseBody->SetRelativeLocation(LooseStart);
    LooseBody->SetRelativeScale3D(BodyScale);
    LooseBody->SetCollisionProfileName(TEXT("PhysicsActor"));
    LooseBody->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    LooseBody->SetGenerateOverlapEvents(false);
    LooseBody->SetCanEverAffectNavigation(false);
    LooseBody->SetLinearDamping(0.25f);
    LooseBody->SetAngularDamping(1.7f);

    BracedBody = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BracedWitnessBody"));
    BracedBody->SetupAttachment(Root);
    BracedBody->SetMobility(EComponentMobility::Static);
    BracedBody->SetStaticMesh(Cube.Object);
    BracedBody->SetRelativeLocation(BracedStart);
    BracedBody->SetRelativeScale3D(BodyScale);
    BracedBody->SetCollisionProfileName(TEXT("BlockAll"));
    BracedBody->SetGenerateOverlapEvents(false);
    BracedBody->SetCanEverAffectNavigation(false);

    Cover = CreateDefaultSubobject<UBoxComponent>(TEXT("PressureShutterBlocker"));
    Cover->SetupAttachment(Root);
    Cover->SetMobility(EComponentMobility::Static);
    Cover->SetRelativeLocation(CoverCenter);
    Cover->SetBoxExtent(CoverExtent);
    Cover->SetCollisionProfileName(TEXT("BlockAll"));
    Cover->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Cover->SetGenerateOverlapEvents(false);
    Cover->SetCanEverAffectNavigation(false);

    CoverFace = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PressureShutterFace"));
    CoverFace->SetupAttachment(Cover);
    CoverFace->SetMobility(EComponentMobility::Static);
    CoverFace->SetStaticMesh(Cube.Object);
    CoverFace->SetRelativeScale3D(CoverExtent / 50.0);
    CoverFace->SetCollisionProfileName(TEXT("NoCollision"));

    CoverEmblem = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PressureShutterStripe"));
    CoverEmblem->SetupAttachment(Cover);
    CoverEmblem->SetMobility(EComponentMobility::Static);
    CoverEmblem->SetStaticMesh(Cube.Object);
    CoverEmblem->SetRelativeLocation(FVector(-18, 0, 11));
    CoverEmblem->SetRelativeScale3D(FVector(0.021, 3.32, 0.085));
    CoverEmblem->SetCollisionProfileName(TEXT("NoCollision"));
    CoverEmblem->SetCastShadow(false);
}

void ARiverlightPressureCourt::BeginPlay()
{
    Super::BeginPlay();
    UStaticMesh* Cube = LooseBody->GetStaticMesh();
    auto* Material = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (Cube && Material)
    {
        DressCourt(*this, *Cube, *Material);
        LooseBody->SetMaterial(0, Tint(*LooseBody, *Material, TEXT("466C73")));
        BracedBody->SetMaterial(0, Tint(*BracedBody, *Material, TEXT("756045")));
        CoverFace->SetMaterial(0, Tint(*CoverFace, *Material, TEXT("404B56")));
        CoverEmblem->SetMaterial(0, Tint(*CoverEmblem, *Material, TEXT("F2A369")));
        AddBodyMark(*this, *LooseBody, *Cube, *Material, TEXT("LooseFaceMark"), TEXT("8CE6EE"));
        AddBodyMark(*this, *BracedBody, *Cube, *Material, TEXT("BracedFaceMark"), TEXT("FFD685"));
    }
    PlaceTargets();
    SetCoverRaised(false);
    const FVector Center = GetActorLocation();
    UE_LOG(LogRiverlightPressureCourt, Display, TEXT("[RiverlightPressureCourt] event=ready x_cm=%.3f y_cm=%.3f z_cm=%.3f ")
        TEXT("loose_mass_kg=%.3f loose_sim=%d braced_sim=%d cover_raised=0 receiver_offset_cm=77.0 cover_x_cm=%.3f cover_height_cm=384.0"),
        Center.X, Center.Y, Center.Z, LooseBody->GetMass(), LooseBody->IsSimulatingPhysics(),
        BracedBody->IsSimulatingPhysics(), Cover->GetComponentLocation().X);
}

bool ARiverlightPressureCourt::IsPressureReceiver(const UPrimitiveComponent* Component) const
{
    return Component && (Component == LooseBody || Component == BracedBody);
}

bool ARiverlightPressureCourt::IsBoltedPressureReceiver(const UPrimitiveComponent* Component) const
{
    return Component && Component == BracedBody;
}

void ARiverlightPressureCourt::PlaceTargets()
{
    if (!LooseBody->GetStaticMesh())
    {
        return;
    }
    LooseBody->SetSimulatePhysics(false);
    const FVector Origin = GetActorTransform().TransformPosition(LooseStart);
    LooseBody->SetWorldLocationAndRotation(Origin, GetActorQuat(), false, nullptr, ETeleportType::TeleportPhysics);
    LooseBody->SetSimulatePhysics(true);
    LooseBody->SetMassOverrideInKg(NAME_None, LooseMassKg, true);
    LooseBody->SetPhysicsLinearVelocity(FVector::ZeroVector);
    LooseBody->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
    LooseBody->PutRigidBodyToSleep();
}

void ARiverlightPressureCourt::SetCoverRaised(bool bRaised)
{
    bCoverRaised = bRaised;
    Cover->SetCollisionEnabled(bRaised ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
    CoverFace->SetVisibility(bRaised);
    CoverEmblem->SetVisibility(bRaised);
}

void ARiverlightPressureCourt::ToggleCover()
{
    const FCollisionObjectQueryParams Movers(FCollisionObjectQueryParams::InitType::AllDynamicObjects);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RiverlightPressureCover), false, this);
    if (!bCoverRaised && GetWorld()->OverlapAnyTestByObjectType(Cover->GetComponentLocation(), Cover->GetComponentQuat(), Movers,
        FCollisionShape::MakeBox(Cover->GetScaledBoxExtent()), Query))
    {
        UE_LOG(LogRiverlightPressureCourt, Display, TEXT("[RiverlightPressureCourt] event=cover_wait reason=occupied"));
        return;
    }
    SetCoverRaised(!bCoverRaised);
    UE_LOG(LogRiverlightPressureCourt, Display,
        TEXT("[RiverlightPressureCourt] event=cover raised=%d blocking=%d"),
        bCoverRaised, Cover->GetCollisionEnabled() != ECollisionEnabled::NoCollision);
}

bool ARiverlightPressureCourt::ApplyPressureContact(const FHitResult& Contact, const FVector& Forward, double ImpulseNs,
    uint32 AttackId, uint32 SourceId, double TravelCm, bool bAirborne)
{
    const auto* HitBody = Contact.GetComponent();
    const FVector Direction = Forward.GetSafeNormal2D();
    if (!IsPressureReceiver(HitBody) || Direction.IsNearlyZero() || !FMath::IsFinite(ImpulseNs) || ImpulseNs <= 0.0)
    {
        return false;
    }
    const bool bBraced = IsBoltedPressureReceiver(HitBody);
    UStaticMeshComponent& Body = bBraced ? *BracedBody : *LooseBody;
    FMotionObservation& Sample = bBraced ? BracedObservation : LooseObservation;
    const TCHAR* Receiver = bBraced ? TEXT("braced") : TEXT("loose");
    if (Sample.AttackId == AttackId && Sample.SourceId == SourceId)
    {
        return false;
    }
    if (Sample.bLive)
    {
        ObserveMotion(Sample, Body, Receiver, true);
    }
    const bool bSimulating = Body.IsSimulatingPhysics();
    if (!bBraced && !bSimulating)
    {
        return false;
    }

    Sample = {};
    Sample.AttackId = AttackId;
    Sample.SourceId = SourceId;
    Sample.Origin = Body.GetComponentLocation();
    Sample.AppliedDirection = Direction;
    Sample.bAirborne = bAirborne;
    Sample.bLive = true;
    const double AppliedNs = bBraced ? 0.0 : FMath::Min(ImpulseNs, MaxImpulseNs);
    if (AppliedNs > 0.0)
    {
        Body.WakeRigidBody();
        Body.AddImpulse(Direction * (AppliedNs * CentimetresPerMetre));
    }
    const FVector Point = Contact.bStartPenetrating ? Body.GetComponentLocation() : FVector(Contact.ImpactPoint);
    UE_LOG(LogRiverlightPressureCourt, Display, TEXT("[RiverlightPressureCourt] event=contact attack_id=%u pawn_id=%u mode=%s receiver=%s ")
        TEXT("mass_kg=%.3f requested_ns=%.3f applied_ns=%.3f applied_dir_x=%.6f applied_dir_y=%.6f applied_dir_z=%.6f ")
        TEXT("travel_cm=%.3f x_cm=%.3f y_cm=%.3f z_cm=%.3f simulating=%d"),
        AttackId, SourceId, bAirborne ? TEXT("air") : TEXT("ground"), Receiver,
        Body.GetMass(), ImpulseNs, AppliedNs, Direction.X, Direction.Y, Direction.Z,
        TravelCm, Point.X, Point.Y, Point.Z, bSimulating);
    SetActorTickEnabled(true);
    return true;
}

void ARiverlightPressureCourt::ObserveMotion(FMotionObservation& Sample, const UStaticMeshComponent& Body,
    const TCHAR* Receiver, bool bInterrupted) const
{
    const FVector Offset = Body.GetComponentLocation() - Sample.Origin;
    const double DistanceCm = Offset.Size();
    const double SpeedMps = Body.IsSimulatingPhysics() ? Body.GetPhysicsLinearVelocity().Size() / CentimetresPerMetre : 0.0;
    Sample.MaxDistanceCm = FMath::Max(Sample.MaxDistanceCm, DistanceCm);
    Sample.PeakSpeedMps = FMath::Max(Sample.PeakSpeedMps, SpeedMps);
    if (bInterrupted || Sample.Time >= ObserveSeconds)
    {
        UE_LOG(LogRiverlightPressureCourt, Display, TEXT("[RiverlightPressureCourt] event=aftereffect attack_id=%u pawn_id=%u mode=%s ")
            TEXT("receiver=%s elapsed_s=%.3f displacement_cm=%.3f planar_cm=%.3f along_cm=%.3f speed_mps=%.3f ")
            TEXT("sample_max_cm=%.3f peak_speed_mps=%.3f interrupted=%d"),
            Sample.AttackId, Sample.SourceId, Sample.bAirborne ? TEXT("air") : TEXT("ground"), Receiver,
            Sample.Time, DistanceCm, Offset.Size2D(), FVector::DotProduct(Offset, Sample.AppliedDirection), SpeedMps,
            Sample.MaxDistanceCm, Sample.PeakSpeedMps, bInterrupted);
        Sample.bLive = false;
    }
}

void ARiverlightPressureCourt::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (LooseObservation.bLive)
    {
        LooseObservation.Time += DeltaSeconds;
        ObserveMotion(LooseObservation, *LooseBody, TEXT("loose"), false);
    }
    if (BracedObservation.bLive)
    {
        BracedObservation.Time += DeltaSeconds;
        ObserveMotion(BracedObservation, *BracedBody, TEXT("braced"), false);
    }
    SetActorTickEnabled(LooseObservation.bLive || BracedObservation.bLive);
}

void ARiverlightPressureCourt::ResetCourt()
{
    const FTransform& Transform = GetActorTransform();
    const FVector LooseOrigin = Transform.TransformPosition(LooseStart);
    const FVector BracedOrigin = Transform.TransformPosition(BracedStart);
    const double PriorLooseCm = FVector::Dist(LooseOrigin, LooseBody->GetComponentLocation());
    const double PriorBracedCm = FVector::Dist(BracedOrigin, BracedBody->GetComponentLocation());
    if (LooseObservation.bLive)
    {
        ObserveMotion(LooseObservation, *LooseBody, TEXT("loose"), true);
    }
    if (BracedObservation.bLive)
    {
        ObserveMotion(BracedObservation, *BracedBody, TEXT("braced"), true);
    }
    LooseObservation = {};
    BracedObservation = {};
    SetActorTickEnabled(false);
    SetCoverRaised(false);
    PlaceTargets();
    UE_LOG(LogRiverlightPressureCourt, Display, TEXT("[RiverlightPressureCourt] event=reset prior_loose_cm=%.3f prior_braced_cm=%.3f ")
        TEXT("loose_displacement_cm=%.3f braced_displacement_cm=%.3f cover_raised=0"),
        PriorLooseCm, PriorBracedCm, FVector::Dist(LooseOrigin, LooseBody->GetComponentLocation()),
        FVector::Dist(BracedOrigin, BracedBody->GetComponentLocation()));
}
