#include "RiverlightBeamGalleryScene.h"

#include "Components/BoxComponent.h"
#include "Components/LineBatchComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "SceneManagement.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightBeamScene, Log, All);

namespace
{
const FVector GalleryEmitter(85.0, 0.0, 112.0);
const FVector Shutter(240.0, 0.0, 112.0);
const FVector Shield(410.0, 0.0, 112.0);
const FVector Receiver(485.0, 0.0, 112.0);
const FVector ShutterHalfSize(8.0, 58.0, 57.0);
const FVector ShieldHalfSize(8.0, 54.0, 53.0);
const FVector ReceiverHalfSize(8.0, 39.0, 41.0);
constexpr double ShutterRaiseCm = 160.0;
constexpr int32 GaugeBars = 4;

const FName ColorParameter(TEXT("Color"));

FLinearColor GalleryColor(const TCHAR* Hex)
{
    return FLinearColor::FromSRGBColor(FColor::FromHex(Hex));
}

void PlaceSegment(UStaticMeshComponent& Mesh, const FVector& Start, const FVector& End, double WidthCm, double HeightCm)
{
    const FVector Segment = End - Start;
    const FBox Bounds = Mesh.GetStaticMesh()->GetBoundingBox();
    const FQuat Direction = Segment.Rotation().Quaternion();
    const FVector Scale = FVector(Segment.Length(), WidthCm, HeightCm) / Bounds.GetSize();
    const FVector Center = (Start + End) * 0.5 - Direction.RotateVector(Scale * Bounds.GetCenter());
    Mesh.SetWorldTransform(FTransform(Direction, Center, Scale));
}

void SetGauge(const TArray<TObjectPtr<UStaticMeshComponent>>& Bars, double Fraction)
{
    const int32 Visible = FMath::CeilToInt(Fraction * Bars.Num());
    for (int32 Index = 0; Index < Bars.Num(); ++Index)
    {
        Bars[Index]->SetVisibility(Index < Visible);
    }
}
}

ARiverlightBeamGalleryScene::ARiverlightBeamGalleryScene()
{
    PrimaryActorTick.bCanEverTick = false;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("GalleryRoot")));
    GetRootComponent()->SetMobility(EComponentMobility::Static);
    BeamRibbon = CreateDefaultSubobject<ULineBatchComponent>(TEXT("BeamRibbon"));
    BeamRibbon->SetupAttachment(GetRootComponent());
    BeamRibbon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    BeamRibbon->SetCanEverAffectNavigation(false);
    BeamRibbon->PrimaryComponentTick.bStartWithTickEnabled = false;
    Cube = ConstructorHelpers::FObjectFinder<UStaticMesh>(TEXT("/Engine/BasicShapes/Cube.Cube")).Object;
    Cylinder = ConstructorHelpers::FObjectFinder<UStaticMesh>(TEXT("/Engine/BasicShapes/Cylinder.Cylinder")).Object;
    SurfaceMaterial = ConstructorHelpers::FObjectFinder<UMaterialInterface>(
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")).Object;
}

void ARiverlightBeamGalleryScene::BeginPlay()
{
    Super::BeginPlay();
    if (!Cube || !Cylinder || !SurfaceMaterial)
    {
        UE_LOG(LogRiverlightBeamScene, Error, TEXT("Riverlight beam_scene event=unavailable reason=primitives"));
        return;
    }

    BuildLane();
    BuildEmitter();
    BuildShutter();
    BuildTargets();
    BuildBeam();
    SetShieldFraction(1.0);
    SetReceiverFraction(0.0);
    bReady = true;
    UE_LOG(LogRiverlightBeamScene, Display,
        TEXT("Riverlight beam_scene event=ready emitter=%s shutter=%s shield=%s receiver=%s shutter_half=%s shield_half=%s receiver_half=%s raised_cm=%.1f"),
        *GetEmitterLocation().ToCompactString(), *ShutterCollider->GetComponentLocation().ToCompactString(),
        *ShieldCollider->GetComponentLocation().ToCompactString(), *ReceiverCollider->GetComponentLocation().ToCompactString(),
        *ShutterHalfSize.ToCompactString(), *ShieldHalfSize.ToCompactString(), *ReceiverHalfSize.ToCompactString(), ShutterRaiseCm);
}

UStaticMeshComponent* ARiverlightBeamGalleryScene::Shape(const TCHAR* Name, UStaticMesh& Mesh, const FVector& Center,
    const FVector& Size, const TCHAR* Color, const FRotator& Rotation, USceneComponent* Parent, bool bMovable)
{
    auto* Part = NewObject<UStaticMeshComponent>(this, FName(Name));
    AddInstanceComponent(Part);
    Part->SetupAttachment(Parent ? Parent : GetRootComponent());
    Part->SetMobility(bMovable ? EComponentMobility::Movable : EComponentMobility::Static);
    Part->SetStaticMesh(&Mesh);
    Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetGenerateOverlapEvents(false);
    Part->SetCanEverAffectNavigation(false);
    Part->SetCastShadow(!bMovable);
    Part->SetRelativeTransform(FTransform(Rotation, Center, Size / 100.0));
    auto& Tint = Paint.FindOrAdd(FName(Color));
    if (!Tint)
    {
        Tint = UMaterialInstanceDynamic::Create(SurfaceMaterial, this);
        if (Tint)
        {
            Tint->SetVectorParameterValue(ColorParameter, GalleryColor(Color));
            Tint->SetScalarParameterValue(TEXT("Roughness"), 0.55f);
        }
    }
    Part->SetMaterial(0, Tint ? static_cast<UMaterialInterface*>(Tint.Get()) : SurfaceMaterial.Get());
    Part->RegisterComponent();
    return Part;
}

UBoxComponent* ARiverlightBeamGalleryScene::TraceBox(const TCHAR* Name, USceneComponent& Parent,
    const FVector& Center, const FVector& HalfSize)
{
    auto* Box = NewObject<UBoxComponent>(this, FName(Name));
    AddInstanceComponent(Box);
    Box->SetupAttachment(&Parent);
    Box->SetMobility(EComponentMobility::Movable);
    Box->SetRelativeLocation(Center);
    Box->SetBoxExtent(HalfSize);
    Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Box->SetCollisionObjectType(ECC_WorldDynamic);
    Box->SetCollisionResponseToAllChannels(ECR_Ignore);
    Box->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    Box->SetGenerateOverlapEvents(false);
    Box->SetCanEverAffectNavigation(false);
    Box->RegisterComponent();
    return Box;
}

void ARiverlightBeamGalleryScene::Sign(const TCHAR* Name, const FText& Label, const FVector& Center,
    float Size, const FColor& Color)
{
    auto* Text = NewObject<UTextRenderComponent>(this, FName(Name));
    AddInstanceComponent(Text);
    Text->SetupAttachment(GetRootComponent());
    Text->SetRelativeLocation(Center);
    Text->SetRelativeRotation(FRotator(0.0, 180.0, 0.0));
    Text->SetHorizontalAlignment(EHTA_Center);
    Text->SetVerticalAlignment(EVRTA_TextCenter);
    Text->SetWorldSize(Size);
    Text->SetTextRenderColor(Color);
    Text->SetText(Label);
    Text->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Text->SetCastShadow(false);
    Text->SetCanEverAffectNavigation(false);
    Text->RegisterComponent();
}

void ARiverlightBeamGalleryScene::BuildLane()
{
    Shape(TEXT("GalleryLane"), *Cube, FVector(275, 0, 1.4), FVector(517, 142, 2.1), TEXT("394F55"));
    Shape(TEXT("OperatorStone"), *Cube, FVector(0, 0, 2.5), FVector(126, 145, 2.5), TEXT("526F73"));
    for (int32 Side : {-1, 1})
    {
        Shape(*FString::Printf(TEXT("TraceLaneEdge%d"), Side + 1), *Cube, FVector(286, Side * 69, 3),
            FVector(498, 2.4, 1), TEXT("9EA68B"));
        Shape(*FString::Printf(TEXT("OperatorFootmark%d"), Side + 1), *Cube, FVector(2, Side * 18, 4),
            FVector(35, 5, 1), TEXT("AFE4DA"));
        Shape(*FString::Printf(TEXT("OperatorPadEdge%d"), Side + 1), *Cube, FVector(Side * 60, 0, 4),
            FVector(3, 135, 1), TEXT("DDB878"));
    }

    for (int32 Index = 1; Index <= 4; ++Index)
    {
        const double X = GalleryEmitter.X + Index * 90.0;
        Shape(*FString::Printf(TEXT("RangeInlay%d"), Index), *Cube, FVector(X, 59, 2.9),
            FVector(2, 16, 0.8), TEXT("ECC38A"));
    }

    Shape(TEXT("MarqueeFoot"), *Cube, FVector(17, -114, 12), FVector(35, 146, 24), TEXT("9D987D"));
    for (int32 Side : {-1, 1})
    {
        Shape(*FString::Printf(TEXT("MarqueeUpright%d"), Side + 1), *Cube, FVector(16, -114 + Side * 58, 58),
            FVector(12, 10, 90), TEXT("40575B"));
    }
    Shape(TEXT("GalleryMarquee"), *Cube, FVector(16, -114, 108), FVector(13, 148, 53), TEXT("263E41"));
    Shape(TEXT("MarqueeGoldEdge"), *Cube, FVector(8.6, -114, 91), FVector(2.5, 144, 2.0), TEXT("DAB376"));
    Sign(TEXT("GalleryName"), NSLOCTEXT("RiverlightBeamGallery", "GalleryName", "LIGHT GALLERY"),
        FVector(8.4, -114, 113), 15.0f, FColor(246, 237, 205));
}

void ARiverlightBeamGalleryScene::BuildEmitter()
{
    Shape(TEXT("SourceStone"), *Cube, FVector(63, 0, 10), FVector(56, 74, 20), TEXT("9C9C86"));
    Shape(TEXT("SourceColumn"), *Cube, FVector(63, 0, 58), FVector(33, 34, 96), TEXT("314D54"));
    Shape(TEXT("SourceMount"), *Cube, FVector(63, 0, 88), FVector(49, 47, 14), TEXT("BF935C"));
    const FRotator Aim(90, 0, 0);
    Shape(TEXT("SourceDrum"), *Cylinder, FVector(57, 0, GalleryEmitter.Z), FVector(43, 43, 48), TEXT("2C4049"), Aim);
    Shape(TEXT("SourceBrace"), *Cylinder, FVector(62, 0, GalleryEmitter.Z), FVector(46, 46, 9), TEXT("9CB0AC"), Aim);
    Shape(TEXT("SourceLensRing"), *Cylinder, FVector(79, 0, GalleryEmitter.Z), FVector(35, 35, 9), TEXT("CAA263"), Aim);
    Shape(TEXT("SourceLens"), *Cylinder, FVector(83, 0, GalleryEmitter.Z), FVector(26, 26, 4), TEXT("C8FFF4"), Aim);
}

void ARiverlightBeamGalleryScene::BuildShutter()
{
    ShutterSlide = NewObject<USceneComponent>(this, TEXT("ShutterSlide"));
    AddInstanceComponent(ShutterSlide);
    ShutterSlide->SetupAttachment(GetRootComponent());
    ShutterSlide->SetMobility(EComponentMobility::Movable);
    ShutterSlide->SetRelativeLocation(Shutter);
    ShutterSlide->RegisterComponent();
    ShutterCollider = TraceBox(TEXT("LightShutter"), *ShutterSlide, FVector::ZeroVector, ShutterHalfSize);
    Shape(TEXT("ShutterBlade"), *Cube, FVector::ZeroVector, ShutterHalfSize * 2.0, TEXT("563C27"),
        FRotator::ZeroRotator, ShutterSlide, true)->SetCastShadow(true);
    Shape(TEXT("ShutterLowerBand"), *Cube, FVector(-7.6, 0, -47), FVector(0.8, 103, 5), TEXT("DFA76A"),
        FRotator::ZeroRotator, ShutterSlide, true);
    Shape(TEXT("ShutterUpperBand"), *Cube, FVector(-7.6, 0, 47), FVector(0.8, 103, 5), TEXT("DFA76A"),
        FRotator::ZeroRotator, ShutterSlide, true);
    for (int32 Side : {-1, 1})
    {
        Shape(*FString::Printf(TEXT("ShutterFaceInset%d"), Side + 1), *Cube,
            FVector(-7.6, Side * 43, 0), FVector(0.8, 7, 83), TEXT("B2784B"),
            FRotator::ZeroRotator, ShutterSlide, true);
        Shape(*FString::Printf(TEXT("ShutterGuide%d"), Side + 1), *Cube,
            FVector(Shutter.X, Side * 64, 158), FVector(23, 12, 300), TEXT("36515C"));
        Shape(*FString::Printf(TEXT("ShutterBrassTrack%d"), Side + 1), *Cube,
            FVector(Shutter.X - 12, Side * 64, 161), FVector(3, 4, 286), TEXT("D7A66C"));
    }
    Shape(TEXT("ShutterCrown"), *Cube, FVector(Shutter.X, 0, 335), FVector(24, 146, 20), TEXT("304D55"));
    Sign(TEXT("ShutterName"), NSLOCTEXT("RiverlightBeamGallery", "Shutter", "SHUTTER"),
        FVector(Shutter.X - 13, 0, 333), 12.0f, FColor(247, 213, 153));
}

void ARiverlightBeamGalleryScene::BuildTargets()
{
    ShieldCollider = TraceBox(TEXT("ChargedShield"), *GetRootComponent(), Shield, ShieldHalfSize);
    ReceiverCollider = TraceBox(TEXT("LightReceiver"), *GetRootComponent(), Receiver, ReceiverHalfSize);
    ShieldPanel = Shape(TEXT("ShieldChargePlate"), *Cube, Shield, ShieldHalfSize * 2.0, TEXT("5CDADC"),
        FRotator::ZeroRotator, nullptr, true);
    auto* ReceiverPanel = Shape(TEXT("ReceiverPlate"), *Cube, Receiver, ReceiverHalfSize * 2.0, TEXT("8E562D"),
        FRotator::ZeroRotator, nullptr, true);
    ShieldMaterial = ShieldPanel->CreateDynamicMaterialInstance(0, SurfaceMaterial);
    ReceiverMaterial = ReceiverPanel->CreateDynamicMaterialInstance(0, SurfaceMaterial);

    for (int32 Side : {-1, 1})
    {
        Shape(*FString::Printf(TEXT("ShieldUpright%d"), Side + 1), *Cube, FVector(Shield.X, Side * 58, 87),
            FVector(20, 8, 174), TEXT("45646D"));
        Shape(*FString::Printf(TEXT("ShieldOutline%d"), Side + 1), *Cube, FVector(Shield.X - 10, Side * 58, 110),
            FVector(3, 3, 102), TEXT("68B5B9"));
        Shape(*FString::Printf(TEXT("ReceiverUpright%d"), Side + 1), *Cube, FVector(Receiver.X + 4, Side * 45, 80),
            FVector(20, 10, 158), TEXT("93673B"));
    }
    Shape(TEXT("ShieldFrameTop"), *Cube, FVector(Shield.X, 0, 171), FVector(20, 119, 10), TEXT("426775"));
    Shape(TEXT("ReceiverFrameTop"), *Cube, FVector(Receiver.X + 3, 0, 158), FVector(20, 97, 9), TEXT("D5A369"));
    Shape(TEXT("ReceiverFoundation"), *Cube, FVector(Receiver.X + 3, 0, 9), FVector(39, 112, 18), TEXT("AAA186"));

    Shape(TEXT("ShieldGaugeHousing"), *Cube, FVector(Shield.X, 0, 208), FVector(15, 111, 46), TEXT("2C5059"));
    Shape(TEXT("ReceiverGaugeHousing"), *Cube, FVector(Receiver.X, 0, 259), FVector(15, 105, 46), TEXT("523D36"));
    Shape(TEXT("ReceiverGaugeColumn"), *Cube, FVector(Receiver.X + 4, 0, 200), FVector(12, 17, 109), TEXT("AD8451"));
    Sign(TEXT("ShieldName"), NSLOCTEXT("RiverlightBeamGallery", "Shield", "SHIELD"),
        FVector(Shield.X - 8, 0, 216), 13.0f, FColor(212, 248, 240));
    Sign(TEXT("ReceiverName"), NSLOCTEXT("RiverlightBeamGallery", "Receiver", "RECEIVER"),
        FVector(Receiver.X - 8, 0, 267), 12.0f, FColor(255, 224, 164));
    for (int32 Index = 0; Index < GaugeBars; ++Index)
    {
        const double Y = (Index - 1.5) * 22.0;
        ShieldGauge.Add(Shape(*FString::Printf(TEXT("ShieldGauge%d"), Index), *Cube,
            FVector(Shield.X - 8, Y, 197), FVector(2, 17, 5), TEXT("99EEDD"),
            FRotator::ZeroRotator, nullptr, true));
        ReceiverGauge.Add(Shape(*FString::Printf(TEXT("ReceiverGauge%d"), Index), *Cube,
            FVector(Receiver.X - 8, Y, 248), FVector(2, 17, 5), TEXT("FFBA5D"),
            FRotator::ZeroRotator, nullptr, true));
    }
}

void ARiverlightBeamGalleryScene::BuildBeam()
{
    Glint = Shape(TEXT("BeamContactGlint"), *Cube, GalleryEmitter, FVector(2), TEXT("E7FFF5"), FRotator::ZeroRotator, nullptr, true);
    EndpointLight = NewObject<UPointLightComponent>(this, TEXT("BeamContactLight"));
    AddInstanceComponent(EndpointLight);
    EndpointLight->SetupAttachment(GetRootComponent());
    EndpointLight->SetMobility(EComponentMobility::Movable);
    EndpointLight->SetCastShadows(false);
    EndpointLight->SetAttenuationRadius(125.0f);
    EndpointLight->SetIntensity(1450.0f);
    EndpointLight->SetLightColor(FLinearColor(0.26f, 1.0f, 0.84f));
    EndpointLight->RegisterComponent();
    HideBeam();
}

FVector ARiverlightBeamGalleryScene::GetEmitterLocation() const
{
    return GetActorTransform().TransformPosition(GalleryEmitter);
}

UPrimitiveComponent* ARiverlightBeamGalleryScene::GetShutterCollider() const { return ShutterCollider.Get(); }
UPrimitiveComponent* ARiverlightBeamGalleryScene::GetShieldCollider() const { return ShieldCollider.Get(); }
UPrimitiveComponent* ARiverlightBeamGalleryScene::GetReceiverCollider() const { return ReceiverCollider.Get(); }

void ARiverlightBeamGalleryScene::SetShutterOpen(bool bOpen)
{
    if (ShutterSlide)
    {
        ShutterSlide->SetRelativeLocation(Shutter + FVector::UpVector * (bOpen ? ShutterRaiseCm : 0.0));
    }
}

void ARiverlightBeamGalleryScene::SetShieldFraction(double Fraction)
{
    if (!ShieldPanel || !ShieldCollider)
    {
        return;
    }
    Fraction = FMath::Clamp(Fraction, 0.0, 1.0);
    const bool bCharged = Fraction > UE_SMALL_NUMBER;
    const auto CollisionMode = bCharged ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision;
    if (ShieldCollider->GetCollisionEnabled() != CollisionMode)
    {
        ShieldCollider->SetCollisionEnabled(CollisionMode);
    }
    ShieldPanel->SetVisibility(bCharged);
    if (ShieldMaterial)
    {
        ShieldMaterial->SetVectorParameterValue(ColorParameter,
            FMath::Lerp(GalleryColor(TEXT("286671")), GalleryColor(TEXT("5CDADC")), static_cast<float>(Fraction)));
    }
    SetGauge(ShieldGauge, Fraction);
}

void ARiverlightBeamGalleryScene::SetReceiverFraction(double Fraction)
{
    Fraction = FMath::Clamp(Fraction, 0.0, 1.0);
    if (ReceiverMaterial)
    {
        ReceiverMaterial->SetVectorParameterValue(ColorParameter,
            FMath::Lerp(GalleryColor(TEXT("8E562D")), GalleryColor(TEXT("FFBC62")), static_cast<float>(Fraction)));
    }
    SetGauge(ReceiverGauge, Fraction);
}

void ARiverlightBeamGalleryScene::DrawBeam(const FVector& Origin, const FVector& End, bool bHasHit)
{
    const FVector Delta = End - Origin;
    if (!bReady || Delta.ContainsNaN() || Delta.IsNearlyZero())
    {
        HideBeam();
        return;
    }

    FVector PreviousStart;
    FVector PreviousEnd;
    if (!GetDrawnSegment(PreviousStart, PreviousEnd)
        || !PreviousStart.Equals(Origin, 0.005) || !PreviousEnd.Equals(End, 0.005))
    {
        BeamRibbon->Flush();
        FBatchedLine RibbonLayers[] = {
            {Origin, End, FLinearColor(0.055f, 0.82f, 0.72f, 0.68f), -1.0f, 11.5f, SDPG_World},
            {Origin, End, FLinearColor(0.64f, 1.0f, 0.93f, 1.0f), -1.0f, 4.5f, SDPG_World},
        };
        BeamRibbon->DrawLines(RibbonLayers);
    }
    if (bHasHit)
    {
        const FVector Bearing = Delta.GetSafeNormal();
        const double CapLength = FMath::Min(3.0, Delta.Length());
        PlaceSegment(*Glint, End - Bearing * CapLength, End, 17.0, 17.0);
        EndpointLight->SetWorldLocation(End - Bearing * FMath::Min(8.0, Delta.Length()));
    }
    Glint->SetVisibility(bHasHit);
    EndpointLight->SetVisibility(bHasHit);
}

void ARiverlightBeamGalleryScene::HideBeam()
{
    BeamRibbon->Flush();
    if (Glint && EndpointLight)
    {
        Glint->SetVisibility(false);
        EndpointLight->SetVisibility(false);
    }
}

bool ARiverlightBeamGalleryScene::GetDrawnSegment(FVector& Start, FVector& End) const
{
    if (!BeamRibbon->BatchedLines.Num())
    {
        return false;
    }
    const FBatchedLine& Line = BeamRibbon->BatchedLines.Last();
    Start = Line.Start;
    End = Line.End;
    return true;
}
