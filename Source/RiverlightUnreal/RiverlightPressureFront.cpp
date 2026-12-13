#include "RiverlightPressureFront.h"

#include "RiverlightDojoFighter.h"
#include "RiverlightPressureCourt.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RotationMatrix.h"
#include "ProceduralMeshComponent.h"
#include "ProfilingDebugging/CsvProfiler.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightPressureFront, Log, All);

namespace
{
constexpr double HalfDepthCm = 24.0;
constexpr double HalfSpanCm = 146.0;
constexpr double HalfHeightCm = 56.0;
constexpr double SpeedCmPerSecond = 1800.0;
constexpr double RangeCm = 1200.0;
constexpr double NearImpulseNs = 125.0;
constexpr double FarImpulseNs = 65.0;
constexpr float ImpactFadeSeconds = 0.16f;
constexpr int32 SegmentCount = 32;
constexpr int32 CrossSectionCount = 8;
const FName ColorParameter(TEXT("Color"));

struct FPressureBand
{
    double ForwardOffset;
    double Scale;
    double TubeRadius;
    FLinearColor Color;
};

const FPressureBand Bands[] = {
    {16.0, 1.00, 6.4, FLinearColor(1.0f, 0.66f, 0.23f)},
    {-25.0, 0.86, 4.4, FLinearColor(0.87f, 0.29f, 0.064f)},
    {-75.0, 0.69, 3.4, FLinearColor(0.56f, 0.13f, 0.048f)},
};

FCollisionObjectQueryParams PressureObjects()
{
    FCollisionObjectQueryParams Objects(ECC_WorldStatic);
    Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
    Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
    Objects.AddObjectTypesToQuery(ECC_Destructible);
    return Objects;
}

FCollisionShape PressureShape()
{
    return FCollisionShape::MakeBox(FVector(HalfDepthCm, HalfSpanCm, HalfHeightCm));
}
}

ARiverlightPressureFront::ARiverlightPressureFront()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    FrontMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("PressureBands"));
    SetRootComponent(FrontMesh);
    FrontMesh->SetCollisionProfileName(TEXT("NoCollision"));
    FrontMesh->SetGenerateOverlapEvents(false);
    FrontMesh->SetCanEverAffectNavigation(false);
    FrontMesh->SetCastShadow(false);
}

void ARiverlightPressureFront::Release(ARiverlightDojoFighter& Fighter, ARiverlightPressureCourt& Court,
    uint32 AttackId, const FVector& Hand, const FVector& Aim, bool bAirborne, TFunction<void(const TCHAR*)> OnOutcome)
{
    Source = &Fighter;
    Receiver = &Court;
    ActionId = AttackId;
    SourceId = Fighter.GetUniqueID();
    bPowered = bAirborne;
    Start = Hand;
    Direction = (Aim - Hand).GetSafeNormal();
    Report = MoveTemp(OnOutcome);

    const FVector Side = FVector::CrossProduct(FVector::UpVector, Direction).GetSafeNormal();
    if (Hand.ContainsNaN() || Aim.ContainsNaN() || Direction.IsNearlyZero() || Side.IsNearlyZero())
    {
        Finish(TEXT("invalid_aim"));
        return;
    }

    const FQuat Orientation = FRotationMatrix::MakeFromXY(Direction, Side).ToQuat();
    SetActorLocationAndRotation(Hand, Orientation);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RiverlightPressureRelease), false, &Fighter);
    Query.AddIgnoredActor(this);
    const FCollisionObjectQueryParams Objects = PressureObjects();
    const FVector Shoulder = Fighter.GetActorLocation() + FVector(0, 0, 48);
    FHitResult Collision;
    if (GetWorld()->SweepSingleByObjectType(Collision, Shoulder, Hand, FQuat::Identity, Objects,
            FCollisionShape::MakeSphere(5.0), Query)
        || GetWorld()->SweepSingleByObjectType(Collision, Hand, Hand + Direction, Orientation, Objects, PressureShape(), Query))
    {
        Finish(TEXT("release_blocked"), &Collision);
        return;
    }

    BuildFront();
    SetActorTickEnabled(true);
    CSV_EVENT_GLOBAL(TEXT("RiverlightPressureFrontLaunch"));
    LogEvent(TEXT("launch"), TEXT("none"), 0.0);
}

void ARiverlightPressureFront::BuildFront()
{
    UMaterialInterface* Material = GEngine ? GEngine->EmissiveMeshMaterial.Get() : nullptr;
    if (Material)
    {
        RadianceScale = 1800.0f;
    }
    else
    {
        Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    }

    // The leading rim fits inside the sweep. Two smaller bands trail the rolling front.
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Bands); ++Index)
    {
        const FPressureBand& Band = Bands[Index];
        TArray<FVector> Positions;
        TArray<FVector> Normals;
        TArray<int32> Triangles;
        Positions.Reserve(SegmentCount * CrossSectionCount);
        Normals.Reserve(SegmentCount * CrossSectionCount);
        Triangles.Reserve(SegmentCount * CrossSectionCount * 6);
        for (int32 Segment = 0; Segment < SegmentCount; ++Segment)
        {
            const double Angle = Segment * UE_DOUBLE_TWO_PI / SegmentCount;
            const double Y = FMath::Cos(Angle);
            const double Z = FMath::Sin(Angle);
            const double Ripple = 1.2 * FMath::Sin(3.0 * Angle) + 1.1 * FMath::Cos(5.0 * Angle);
            const FVector Center(Band.ForwardOffset + Ripple, Y * (HalfSpanCm - 7.0) * Band.Scale,
                Z * (HalfHeightCm - 7.0) * Band.Scale);
            for (int32 Point = 0; Point < CrossSectionCount; ++Point)
            {
                const double Phase = Point * UE_DOUBLE_TWO_PI / CrossSectionCount;
                const double Radial = FMath::Cos(Phase);
                const FVector Offset(FMath::Sin(Phase), Y * Radial, Z * Radial);
                Positions.Add(Center + Offset * Band.TubeRadius);
                Normals.Add(Offset);

                const int32 Next = (Point + 1) % CrossSectionCount;
                const int32 Row = Segment * CrossSectionCount;
                const int32 NextRow = ((Segment + 1) % SegmentCount) * CrossSectionCount;
                Triangles.Append({Row + Point, Row + Next, NextRow + Point, Row + Next, NextRow + Next, NextRow + Point});
            }
        }

        FrontMesh->CreateMeshSection_LinearColor(Index, Positions, Triangles, Normals, {}, {}, {}, false);
        UMaterialInstanceDynamic* Paint = Material ? UMaterialInstanceDynamic::Create(Material, this) : nullptr;
        BandMaterials.Add(Paint);
        FrontMesh->SetMaterial(Index, Paint);
    }
    SetBrightness(1.0f);
}

void ARiverlightPressureFront::SetBrightness(float Weight)
{
    for (int32 Index = 0; Index < BandMaterials.Num(); ++Index)
    {
        if (auto* Paint = BandMaterials[Index].Get())
        {
            Paint->SetVectorParameterValue(ColorParameter, Bands[Index].Color * (RadianceScale * Weight));
        }
    }
}

void ARiverlightPressureFront::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (FadeSeconds >= 0.0f)
    {
        FadeSeconds += DeltaSeconds;
        SetBrightness(FMath::Clamp(1.0f - FadeSeconds / ImpactFadeSeconds, 0.0f, 1.0f));
        if (FadeSeconds >= ImpactFadeSeconds)
        {
            Destroy();
        }
        return;
    }

    ARiverlightPressureCourt* Court = Receiver.Get();
    if (!Source.IsValid() || !Court)
    {
        Finish(TEXT("course_ended"));
        return;
    }

    const double Step = FMath::Min(DeltaSeconds * SpeedCmPerSecond, RangeCm - TraveledCm);
    const FVector Next = Start + Direction * (TraveledCm + Step);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RiverlightPressureSweep), false, Source.Get());
    Query.AddIgnoredActor(this);
    TArray<FHitResult> Collisions;
    GetWorld()->SweepMultiByObjectType(Collisions, GetActorLocation(), Next, GetActorQuat(), PressureObjects(), PressureShape(), Query);

    // The object query returns each candidate even if several meet the front in the same frame.
    // Resolve the solid first so an occluded receiver can never consume pressure.
    const FHitResult* Blocking = nullptr;
    double StopTime = 1.0;
    for (const FHitResult& Collision : Collisions)
    {
        if (Collision.Time <= StopTime && !Court->IsPressureReceiver(Collision.GetComponent()))
        {
            Blocking = &Collision;
            StopTime = Collision.Time;
        }
    }
    for (const FHitResult& Collision : Collisions)
    {
        UPrimitiveComponent* Component = Collision.GetComponent();
        const TWeakObjectPtr<UPrimitiveComponent> ContactKey(Component);
        if (Collision.bStartPenetrating || (Blocking && Collision.Time >= StopTime)
            || !Court->IsPressureReceiver(Component) || Contacted.Contains(ContactKey))
        {
            continue;
        }

        Contacted.Add(ContactKey);
        const double ArrivalCm = TraveledCm + Step * Collision.Time;
        const double ImpulseNs = FMath::Lerp(NearImpulseNs, FarImpulseNs, ArrivalCm / RangeCm);
        if (Court->ApplyPressureContact(Collision, Direction, ImpulseNs, ActionId, SourceId, ArrivalCm, bPowered))
        {
            const bool bBolted = Court->IsBoltedPressureReceiver(Component);
            bHitBolted |= bBolted;
            bHitLoose |= !bBolted;
            LogEvent(TEXT("contact"), bBolted ? TEXT("braced") : TEXT("loose"), ArrivalCm, &Collision, ImpulseNs);
        }
    }

    TraveledCm += Step * StopTime;
    SetActorLocation(Start + Direction * TraveledCm);
    if (Blocking)
    {
        Finish(TEXT("blocked"), Blocking);
    }
    else if (TraveledCm >= RangeCm)
    {
        Finish(TEXT("range"));
    }
    else if (TraveledCm >= NextLogCm)
    {
        LogEvent(TEXT("travel"), TEXT("none"), TraveledCm);
        NextLogCm = TraveledCm + 180.0;
    }
}

void ARiverlightPressureFront::Finish(const TCHAR* Terminal, const FHitResult* Contact)
{
    const TCHAR* Outcome = bHitLoose && bHitBolted ? TEXT("compare")
        : bHitLoose ? TEXT("impulse") : bHitBolted ? TEXT("braced") : Terminal;
    if (FrontMesh->GetNumSections() > 0)
    {
        CSV_EVENT_GLOBAL(TEXT("RiverlightPressureFrontEnd"));
    }
    LogEvent(TEXT("end"), Outcome, TraveledCm, Contact, 0.0, Terminal);
    if (Report)
    {
        Report(Outcome);
    }
    if (TraveledCm > 0.0 && FrontMesh->GetNumSections() > 0)
    {
        FadeSeconds = 0.0f;
    }
    else
    {
        Destroy();
    }
}

void ARiverlightPressureFront::LogEvent(const TCHAR* Event, const TCHAR* Outcome, double DistanceCm,
    const FHitResult* Contact, double ImpulseNs, const TCHAR* Terminal) const
{
    const FVector Center = Start + Direction * DistanceCm;
    const FVector Impact = Contact ? Contact->ImpactPoint : Center;
    const auto* Fighter = Source.Get();
    const auto* Controller = Fighter ? Fighter->GetController() : nullptr;
    const FRotator View = Controller ? Controller->GetControlRotation().GetNormalized() : FRotator::ZeroRotator;
    UE_LOG(LogRiverlightPressureFront, Display, TEXT("[RiverlightPressureFront] event=%s attack_id=%u pawn_id=%u mode=%s ")
        TEXT("outcome=%s terminal=%s travel_cm=%.2f age_ms=%.2f x_cm=%.2f y_cm=%.2f z_cm=%.2f ")
        TEXT("dir_x=%.5f dir_y=%.5f dir_z=%.5f impulse_ns=%.3f impact_x_cm=%.2f impact_y_cm=%.2f impact_z_cm=%.2f ")
        TEXT("receiver=%s component=%s view_yaw_deg=%.3f view_pitch_deg=%.3f span_cm=%.1f height_cm=%.1f depth_cm=%.1f"),
        Event, ActionId, SourceId, bPowered ? TEXT("air") : TEXT("ground"), Outcome, Terminal,
        DistanceCm, 1000.0 * DistanceCm / SpeedCmPerSecond, Center.X, Center.Y, Center.Z,
        Direction.X, Direction.Y, Direction.Z, ImpulseNs, Impact.X, Impact.Y, Impact.Z,
        *GetNameSafe(Contact ? Contact->GetActor() : nullptr), *GetNameSafe(Contact ? Contact->GetComponent() : nullptr),
        View.Yaw, View.Pitch, 2.0 * HalfSpanCm, 2.0 * HalfHeightCm, 2.0 * HalfDepthCm);
}
