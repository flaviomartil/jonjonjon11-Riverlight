#include "RiverlightWaterCourt.h"

#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightWaterCourt, Log, All);

namespace
{
const FVector PlateCenter(0, 0, 127);
const FVector PlateExtent(12, 95, 84);
const FVector CoverCenter(-190, 0, 160);
const FVector CoverExtent(13, 108, 160);
constexpr double MetreCm = 100.0;
constexpr double StartTempC = 76.0;
constexpr double WaterTempC = 20.0;
constexpr double MaxFilmLitres = 0.22;
constexpr double DrainLitresPerSecond = 0.038;
constexpr double EvaporationLitresPerSecond = 0.012;
constexpr double WaterHeatCapacityKJPerLitreC = 4.184;
constexpr double PlateHeatCapacityKJPerC = 2.15;
constexpr double ExchangeFraction = 0.72;
constexpr double SampleIntervalSeconds = 0.25;
const FName ColorParameter(TEXT("Color"));
const FName RoughnessParameter(TEXT("Roughness"));

FLinearColor PaintColor(const TCHAR* Hex)
{
    return FLinearColor::FromSRGBColor(FColor::FromHex(Hex));
}

UMaterialInstanceDynamic* MakePaint(UObject& Owner, UMaterialInterface& Base, const TCHAR* Hex, float Roughness)
{
    auto* Paint = UMaterialInstanceDynamic::Create(&Base, &Owner);
    Paint->SetVectorParameterValue(ColorParameter, PaintColor(Hex));
    Paint->SetScalarParameterValue(RoughnessParameter, Roughness);
    return Paint;
}

UInstancedStaticMeshComponent& AddBatch(AActor& Court, UStaticMesh& Cube, UMaterialInterface& Base,
    const TCHAR* Name, const TCHAR* Color)
{
    auto* Batch = NewObject<UInstancedStaticMeshComponent>(&Court, Name);
    Court.AddInstanceComponent(Batch);
    Batch->SetupAttachment(Court.GetRootComponent());
    Batch->SetMobility(EComponentMobility::Static);
    Batch->SetStaticMesh(&Cube);
    Batch->SetMaterial(0, MakePaint(*Batch, Base, Color, 0.82f));
    Batch->SetCollisionProfileName(TEXT("NoCollision"));
    Batch->SetCanEverAffectNavigation(false);
    Batch->SetCastShadow(false);
    Batch->RegisterComponent();
    return *Batch;
}

void Place(UInstancedStaticMeshComponent& Batch, const FVector& Center, const FVector& Size,
    const FRotator& Rotation = FRotator::ZeroRotator)
{
    Batch.AddInstance(FTransform(Rotation, Center, Size / MetreCm));
}

void AddSign(AActor& Court, const TCHAR* Name, const FText& Message, const FVector& Center, float Height, const TCHAR* Color)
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
    Sign->SetText(Message);
    Sign->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Sign->SetCastShadow(false);
    Sign->RegisterComponent();
}

void DressCourt(AActor& Court, UStaticMesh& Cube, UMaterialInterface& Base)
{
    auto& Slate = AddBatch(Court, Cube, Base, TEXT("CoolingLaneSlate"), TEXT("344B52"));
    auto& Silver = AddBatch(Court, Cube, Base, TEXT("CoolingPlateFrame"), TEXT("556C76"));
    auto& Dark = AddBatch(Court, Cube, Base, TEXT("CoolingCourtStructure"), TEXT("282A2C"));
    auto& Blue = AddBatch(Court, Cube, Base, TEXT("CoolingLaneMarks"), TEXT("6FD6EA"));
    auto& Amber = AddBatch(Court, Cube, Base, TEXT("CoolingWarmMarks"), TEXT("E7AB55"));

    Place(Slate, FVector(-289, 0, 1.95), FVector(554, 242, 1.5));
    Place(Blue, FVector(-550, 0, 3.65), FVector(3.5, 239, 0.9));
    Place(Blue, FVector(-550, 0, 4.95), FVector(16, 16, 0.9), FRotator(0, 45, 0));
    for (const double Side : {-1.0, 1.0})
    {
        Place(Blue, FVector(-288, Side * 117, 3.6), FVector(534, 3, 0.8));
        Place(Silver, FVector(-4, Side * 99, 125), FVector(28, 8, 181));
        Place(Amber, FVector(-14, Side * 97, 129), FVector(5, 5, 29));
        Place(Dark, FVector(-188, Side * 110, 43), FVector(27, 16, 84));
        Place(Silver, FVector(-100, Side * 68, 11), FVector(144, 8, 19));
    }
    for (const double Distance : {100.0, 200.0, 300.0, 400.0})
    {
        for (const double Side : {-1.0, 1.0})
        {
            Place(Blue, FVector(-550 + Distance, Side * 106, 3.87), FVector(2.8, 15, 0.7));
        }
    }

    Place(Dark, FVector(6, 0, 23), FVector(56, 218, 43));
    Place(Silver, FVector(-2, 0, 215), FVector(32, 209, 8));
    Place(Dark, FVector(-101, 0, 8), FVector(145, 131, 10));
    Place(Silver, FVector(-172, 0, 11), FVector(8, 144, 18));
    Place(Silver, FVector(-31, 0, 11), FVector(8, 144, 18));
    Place(Dark, FVector(-17, 0, 32), FVector(31, 53, 10));
    Place(Blue, FVector(-32, 0, 36), FVector(4, 49, 3));
    Place(Dark, FVector(-408, -154, 112), FVector(8, 185, 43));
    Place(Dark, FVector(-408, -155, 56), FVector(9, 10, 111));
    Place(Blue, FVector(-414, -154, 93), FVector(2.8, 172, 2.1));
    AddSign(Court, TEXT("CoolingCourtTitle"), NSLOCTEXT("RiverlightWater", "Court", "COOLING COURT"),
        FVector(-414, -154, 119), 13.5f, TEXT("DBF5FF"));
    AddSign(Court, TEXT("CoolingPlateTitle"), NSLOCTEXT("RiverlightWater", "Plate", "HEATED PLATE"),
        FVector(-17, 0, 231), 13.4f, TEXT("FFE2B1"));
}
}

ARiverlightWaterCourt::ARiverlightWaterCourt()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    PrimaryActorTick.TickInterval = 1.0f / 30.0f;

    auto* Root = CreateDefaultSubobject<USceneComponent>(TEXT("CoolingCourtRoot"));
    Root->SetMobility(EComponentMobility::Static);
    SetRootComponent(Root);

    Plate = CreateDefaultSubobject<UBoxComponent>(TEXT("WaterWitnessPlate"));
    Plate->SetupAttachment(Root);
    Plate->SetMobility(EComponentMobility::Static);
    Plate->SetRelativeLocation(PlateCenter);
    Plate->SetBoxExtent(PlateExtent);
    Plate->SetCollisionProfileName(TEXT("BlockAll"));
    Plate->SetGenerateOverlapEvents(false);
    Plate->SetCanEverAffectNavigation(false);

    Cover = CreateDefaultSubobject<UBoxComponent>(TEXT("WaterShutterBlocker"));
    Cover->SetupAttachment(Root);
    Cover->SetMobility(EComponentMobility::Static);
    Cover->SetRelativeLocation(CoverCenter);
    Cover->SetBoxExtent(CoverExtent);
    Cover->SetCollisionProfileName(TEXT("BlockAll"));
    Cover->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Cover->SetGenerateOverlapEvents(false);
    Cover->SetCanEverAffectNavigation(false);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    const auto Dress = [&](const TCHAR* Name, USceneComponent& Parent, const FVector& Center, const FVector& Size,
        bool bChangesSize = false)
    {
        auto* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Name);
        Mesh->SetupAttachment(&Parent);
        Mesh->SetMobility(bChangesSize ? EComponentMobility::Movable : EComponentMobility::Static);
        Mesh->SetRelativeLocation(Center);
        Mesh->SetRelativeScale3D(Size / MetreCm);
        Mesh->SetStaticMesh(Cube.Object);
        Mesh->SetCollisionProfileName(TEXT("NoCollision"));
        Mesh->SetCastShadow(false);
        return Mesh;
    };
    PlateFace = Dress(TEXT("HeatedSurface"), *Plate, FVector::ZeroVector, PlateExtent * 2.0);
    WetFilm = Dress(TEXT("WettingFilm"), *Plate, FVector(-12.65, 0, -14), FVector(1.05, 2, 79), true);
    Trickle = Dress(TEXT("RunoffStream"), *Root, FVector(-35, 0, 24), FVector(2, 2, 18), true);
    CatchWater = Dress(TEXT("CollectedRunoff"), *Root, FVector(-101, 0, 13.5), FVector(2, 2, 1.8), true);
    CoverFace = Dress(TEXT("CoolingShutterFace"), *Cover, FVector::ZeroVector, CoverExtent * 2.0);
    CoverBand = Dress(TEXT("CoolingShutterBand"), *Cover, FVector(-14, 0, -12), FVector(2.5, 208, 8));
}

void ARiverlightWaterCourt::BeginPlay()
{
    Super::BeginPlay();

    UStaticMesh* Cube = PlateFace->GetStaticMesh();
    auto* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (Cube && Base)
    {
        DressCourt(*this, *Cube, *Base);
        PlatePaint = MakePaint(*PlateFace, *Base, TEXT("BC7846"), 0.74f);
        PlateFace->SetMaterial(0, PlatePaint);
        WetFilm->SetMaterial(0, MakePaint(*WetFilm, *Base, TEXT("367B91"), 0.19f));
        Trickle->SetMaterial(0, MakePaint(*Trickle, *Base, TEXT("7CC4D7"), 0.17f));
        CatchWater->SetMaterial(0, MakePaint(*CatchWater, *Base, TEXT("4DABC6"), 0.14f));
        CoverFace->SetMaterial(0, MakePaint(*CoverFace, *Base, TEXT("405662"), 0.82f));
        CoverBand->SetMaterial(0, MakePaint(*CoverBand, *Base, TEXT("EBAC65"), 0.68f));
    }

    PlateTempC = StartTempC;
    SetCoverRaised(false);
    UpdatePresentation();
    const FVector Origin = GetActorLocation();
    LogState(TEXT("ready"), FString::Printf(
        TEXT("x_cm=%.3f y_cm=%.3f z_cm=%.3f plate_height_cm=168.0 plate_width_cm=190.0 cover_height_cm=320.0 ")
        TEXT("max_film_l=%.3f drain_lps=%.3f evap_lps=%.3f supply_temp_c=%.3f plate_capacity_kj_per_c=%.3f exchange_fraction=%.3f"),
        Origin.X, Origin.Y, Origin.Z, MaxFilmLitres, DrainLitresPerSecond, EvaporationLitresPerSecond,
        WaterTempC, PlateHeatCapacityKJPerC, ExchangeFraction));
}

bool ARiverlightWaterCourt::ApplyWaterContact(const FHitResult& Contact, double OfferedLitres, uint32 AttackId,
    uint32 SourceId, uint32 PacketIndex, double TravelCm, bool bAirborne)
{
    if (Contact.GetComponent() != Plate || Contact.bStartPenetrating || !FMath::IsFinite(OfferedLitres) || OfferedLitres <= 0.0)
    {
        return false;
    }
    if (AttackId != CurrentAttack || SourceId != CurrentSource)
    {
        CurrentAttack = AttackId;
        CurrentSource = SourceId;
        AcceptedPackets.Reset();
    }
    if (AcceptedPackets.Contains(PacketIndex))
    {
        return false;
    }

    AcceptedPackets.Add(PacketIndex);
    bLastAirborne = bAirborne;
    DepositedLitres += OfferedLitres;
    RetainedLitres += OfferedLitres;
    const double Overflow = FMath::Max(0.0, RetainedLitres - MaxFilmLitres);
    RunoffLitres += Overflow;
    RetainedLitres -= Overflow;

    // Each accepted parcel takes a bounded fraction of its equilibrium heat exchange with the plate.
    const double BeforeTempC = PlateTempC;
    const double ParcelHeatCapacity = WaterHeatCapacityKJPerLitreC * OfferedLitres;
    const double MixWeight = ParcelHeatCapacity / (ParcelHeatCapacity + PlateHeatCapacityKJPerC);
    PlateTempC -= (PlateTempC - WaterTempC) * MixWeight * ExchangeFraction;
    WaterHeatKJ += (BeforeTempC - PlateTempC) * PlateHeatCapacityKJPerC;

    SetActorTickEnabled(true);
    UpdatePresentation();
    const FVector Point(Contact.ImpactPoint);
    LogState(TEXT("deposit"), FString::Printf(
        TEXT("packet_index=%u offered_l=%.6f accepted_l=%.6f overflow_l=%.6f plate_temp_before_c=%.6f travel_cm=%.3f x_cm=%.3f y_cm=%.3f z_cm=%.3f"),
        PacketIndex, OfferedLitres, OfferedLitres, Overflow, BeforeTempC, TravelCm, Point.X, Point.Y, Point.Z));
    return true;
}

void ARiverlightWaterCourt::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const double TotalLossRate = DrainLitresPerSecond + EvaporationLitresPerSecond;
    const double Removed = FMath::Min(RetainedLitres, TotalLossRate * DeltaSeconds);
    const double Evaporated = Removed * (EvaporationLitresPerSecond / TotalLossRate);
    EvaporatedLitres += Evaporated;
    RunoffLitres += Removed - Evaporated;
    RetainedLitres -= Removed;
    SampleElapsed += DeltaSeconds;
    UpdatePresentation();

    const bool bDry = RetainedLitres <= 0.0;
    if (SampleElapsed >= SampleIntervalSeconds || bDry)
    {
        LogState(TEXT("sample"), FString::Printf(TEXT("interval_s=%.6f dry=%d"), SampleElapsed, bDry));
        SampleElapsed = 0.0;
    }
    if (bDry)
    {
        SetActorTickEnabled(false);
    }
}

void ARiverlightWaterCourt::ToggleCover()
{
    const FCollisionObjectQueryParams Movers(FCollisionObjectQueryParams::InitType::AllDynamicObjects);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(WaterCourtCover), false, this);
    if (!bCoverRaised && GetWorld()->OverlapAnyTestByObjectType(Cover->GetComponentLocation(), Cover->GetComponentQuat(),
        Movers, FCollisionShape::MakeBox(Cover->GetScaledBoxExtent()), Query))
    {
        LogState(TEXT("cover_wait"), TEXT("reason=occupied"));
        return;
    }

    SetCoverRaised(!bCoverRaised);
    LogState(TEXT("cover"), FString::Printf(TEXT("raised=%d blocking=%d"), bCoverRaised,
        Cover->GetCollisionEnabled() != ECollisionEnabled::NoCollision));
}

void ARiverlightWaterCourt::SetCoverRaised(bool bRaised)
{
    bCoverRaised = bRaised;
    Cover->SetCollisionEnabled(bRaised ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
    CoverFace->SetVisibility(bRaised);
    CoverBand->SetVisibility(bRaised);
}

void ARiverlightWaterCourt::ResetCourt()
{
    const double BeforeDepositedLitres = DepositedLitres;
    AcceptedPackets.Reset();
    CurrentAttack = CurrentSource = 0;
    PlateTempC = StartTempC;
    DepositedLitres = RetainedLitres = RunoffLitres = EvaporatedLitres = WaterHeatKJ = SampleElapsed = 0.0;
    bLastAirborne = false;
    SetActorTickEnabled(false);
    SetCoverRaised(false);
    UpdatePresentation();
    LogState(TEXT("reset"), FString::Printf(TEXT("before_deposited_l=%.6f"), BeforeDepositedLitres));
}

void ARiverlightWaterCourt::UpdatePresentation()
{
    const double Wetness = RetainedLitres / MaxFilmLitres;
    const double Heat = FMath::Clamp((PlateTempC - WaterTempC) / (StartTempC - WaterTempC), 0.0, 1.0);
    if (PlatePaint)
    {
        static const FLinearColor ColdColor = PaintColor(TEXT("625558"));
        static const FLinearColor HotColor = PaintColor(TEXT("BC7846"));
        static const FLinearColor WetColor = PaintColor(TEXT("3C6777"));
        const FLinearColor DryColor = FMath::Lerp(ColdColor, HotColor, Heat);
        PlatePaint->SetVectorParameterValue(ColorParameter, FMath::Lerp(DryColor, WetColor, Wetness * 0.83));
        PlatePaint->SetScalarParameterValue(RoughnessParameter, static_cast<float>(0.74 - Wetness * 0.43));
    }
    WetFilm->SetVisibility(Wetness > 0.008);
    WetFilm->SetRelativeScale3D(FVector(1.05, 12 + 108 * Wetness, 45 + 77 * Wetness) / MetreCm);
    Trickle->SetVisibility(Wetness > 0.008);
    Trickle->SetRelativeScale3D(FVector(2, 1.5 + 22 * Wetness, 18) / MetreCm);
    const double CatchFill = FMath::Clamp(RunoffLitres / 0.52, 0.0, 1.0);
    CatchWater->SetVisibility(CatchFill > 0.005);
    CatchWater->SetRelativeScale3D(FVector(20 + 116 * CatchFill, 16 + 102 * CatchFill, 1.8) / MetreCm);
}

FString ARiverlightWaterCourt::GetReadout() const
{
    return FString::Printf(TEXT("Plate %.1f °C   |   Film %.3f L / %.0f%%   |   Runoff %.3f L"),
        PlateTempC, RetainedLitres, RetainedLitres / MaxFilmLitres * 100.0, RunoffLitres);
}

void ARiverlightWaterCourt::LogState(const TCHAR* Event, const FString& Details) const
{
    const double Difference = DepositedLitres - RetainedLitres - RunoffLitres - EvaporatedLitres;
    UE_LOG(LogRiverlightWaterCourt, Display,
        TEXT("[RiverlightWaterCourt] event=%s attack_id=%u pawn_id=%u mode=%s deposited_l=%.6f retained_l=%.6f ")
        TEXT("runoff_l=%.6f evap_l=%.6f plate_temp_c=%.6f wetness=%.6f conservation_l=%.6f water_heat_kj=%.6f cover_raised=%d %s"),
        Event, CurrentAttack, CurrentSource, bLastAirborne ? TEXT("air") : TEXT("ground"), DepositedLitres,
        RetainedLitres, RunoffLitres, EvaporatedLitres, PlateTempC, RetainedLitres / MaxFilmLitres,
        Difference, WaterHeatKJ, bCoverRaised, *Details);
}
