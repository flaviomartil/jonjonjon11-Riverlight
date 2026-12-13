#include "RiverlightProjectedSlash.h"

#include "RiverlightDojoFighter.h"
#include "RiverlightSlashCourse.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RotationMatrix.h"
#include "ProceduralMeshComponent.h"
#include "ProfilingDebugging/CsvProfiler.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightProjectedSlash, Log, All);

namespace
{
constexpr double HalfSpanCm = 110.0;
constexpr double HalfThicknessCm = 6.0;
constexpr double SpeedCmPerSecond = 2400.0;
constexpr double RangeCm = 1600.0;
constexpr float ImpactFadeSeconds = 0.12f;
const FName TintParameter(TEXT("Color"));
const FLinearColor EdgeColor(0.035f, 0.55f, 0.82f);
const FLinearColor CoreColor(0.64f, 0.91f, 1.0f);
}

ARiverlightProjectedSlash::ARiverlightProjectedSlash()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    Ribbon = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("SlashRibbon"));
    SetRootComponent(Ribbon);
    Ribbon->SetCollisionProfileName(TEXT("NoCollision"));
    Ribbon->SetCastShadow(false);
    Ribbon->SetCanEverAffectNavigation(false);
    Ribbon->SetGenerateOverlapEvents(false);
}

void ARiverlightProjectedSlash::Release(ARiverlightDojoFighter& Fighter, ARiverlightSlashCourse& Course,
    uint32 AttackId, const FVector& Hand, const FVector& Aim, bool bAirborne, TFunction<void(const TCHAR*)> OnOutcome)
{
    Source = &Fighter;
    Receiver = &Course;
    Report = MoveTemp(OnOutcome);
    ActionId = AttackId;
    SourceId = Fighter.GetUniqueID();
    bPowered = bAirborne;
    Start = ContactCenter = Hand;
    Forward = (Aim - Hand).GetSafeNormal();
    Span = FVector::CrossProduct(FVector::UpVector, Forward).GetSafeNormal();
    if (Forward.IsNearlyZero() || Span.IsNearlyZero())
    {
        Finish(TEXT("invalid_aim"));
        return;
    }

    const FQuat Orientation = FRotationMatrix::MakeFromXY(Forward, Span).ToQuat();
    SetActorLocationAndRotation(Hand, Orientation);

    FCollisionQueryParams Query(SCENE_QUERY_STAT(RiverlightSlashRelease), false, &Fighter);
    Query.AddIgnoredActor(this);
    const FVector Shoulder = Fighter.GetActorLocation() + FVector(0, 0, 48);
    FHitResult Contact;
    const FCollisionShape Blade = FCollisionShape::MakeBox(FVector(HalfThicknessCm, HalfSpanCm, HalfThicknessCm));
    if (GetWorld()->SweepSingleByChannel(Contact, Shoulder, Hand, FQuat::Identity, ECC_Visibility,
            FCollisionShape::MakeSphere(5.0), Query)
        || GetWorld()->SweepSingleByChannel(Contact, Hand, Hand + Forward, Orientation, ECC_Visibility, Blade, Query))
    {
        Finish(TEXT("release_blocked"), &Contact);
        return;
    }

    BuildRibbon();
    SetActorTickEnabled(true);
    CSV_EVENT_GLOBAL(TEXT("RiverlightProjectedSlashLaunch"));
    LogFlight(TEXT("launch"), TEXT("none"));
}

void ARiverlightProjectedSlash::BuildRibbon()
{
    UMaterialInterface* Material = GEngine ? GEngine->EmissiveMeshMaterial.Get() : nullptr;
    const bool bEmissive = Material != nullptr;
    if (!Material)
    {
        Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    }
    if (Material)
    {
        Edge = UMaterialInstanceDynamic::Create(Material, this);
        Core = UMaterialInstanceDynamic::Create(Material, this);
        Edge->SetVectorParameterValue(TintParameter, EdgeColor * (bEmissive ? 2200.0f : 1.0f));
        Core->SetVectorParameterValue(TintParameter, CoreColor * (bEmissive ? 3700.0f : 1.0f));
        Ribbon->SetMaterial(0, Edge);
        Ribbon->SetMaterial(1, Core);
    }

    // The front edge fits inside the sweep. The tapered tails show the direction of travel.
    constexpr int32 Segments = 20;
    for (int32 Layer = 0; Layer < 2; ++Layer)
    {
        TArray<FVector> Positions;
        TArray<int32> Indices;
        const double Extent = Layer == 0 ? HalfSpanCm : HalfSpanCm * 0.91;
        const double TailLength = Layer == 0 ? 48.0 : 13.0;
        const double Height = Layer == 0 ? 3.5 : 5.9;
        for (int32 Segment = 0; Segment <= Segments; ++Segment)
        {
            const double Side = Segment * (2.0 / Segments) - 1.0;
            const double Arc = 1.0 - Side * Side;
            const double Tip = HalfThicknessCm - FMath::Square(FMath::Abs(Side)) * 11.0;
            const double Width = 0.15 + 0.85 * Arc;
            Positions.Emplace(Tip - TailLength * Width, Side * Extent, 0.0);
            Positions.Emplace(Tip, Side * Extent, Height * Width);
            Positions.Emplace(Tip - TailLength * Width, Side * Extent, 0.0);
            Positions.Emplace(Tip, Side * Extent, -Height * Width);
            if (Segment != Segments)
            {
                const int32 Base = Segment * 4;
                Indices.Append({Base, Base + 4, Base + 1, Base + 1, Base + 4, Base + 5,
                    Base + 2, Base + 3, Base + 6, Base + 3, Base + 7, Base + 6});
            }
        }
        Ribbon->CreateMeshSection_LinearColor(Layer, Positions, Indices, {}, {}, {}, {}, false);
    }
}

void ARiverlightProjectedSlash::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (FadeSeconds >= 0.0f)
    {
        FadeSeconds += DeltaSeconds;
        const float Brightness = FMath::Clamp(1.0f - FadeSeconds / ImpactFadeSeconds, 0.0f, 1.0f);
        if (Edge && Core)
        {
            Edge->SetVectorParameterValue(TintParameter, EdgeColor * (2200.0f * Brightness));
            Core->SetVectorParameterValue(TintParameter, CoreColor * (3700.0f * Brightness));
        }
        if (FadeSeconds >= ImpactFadeSeconds)
        {
            Destroy();
        }
        return;
    }

    ARiverlightSlashCourse* Course = Receiver.Get();
    if (!Course || !Source.IsValid())
    {
        Finish(TEXT("course_ended"));
        return;
    }

    const double Step = FMath::Min(DeltaSeconds * SpeedCmPerSecond, RangeCm - TraveledCm);
    const FVector Next = Start + Forward * (TraveledCm + Step);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RiverlightSlashSweep), false, Source.Get());
    Query.AddIgnoredActor(this);
    const FCollisionShape Blade = FCollisionShape::MakeBox(FVector(HalfThicknessCm, HalfSpanCm, HalfThicknessCm));
    FHitResult Contact;
    if (GetWorld()->SweepSingleByChannel(Contact, GetActorLocation(), Next, GetActorQuat(), ECC_Visibility, Blade, Query))
    {
        TraveledCm += Step * Contact.Time;
        ContactCenter = Start + Forward * TraveledCm;
        SetActorLocation(ContactCenter);
        const TCHAR* Outcome = Contact.bStartPenetrating ? TEXT("obstructed")
            : Course->ApplySlashContact(Contact, ContactCenter, Forward, Span, HalfSpanCm, ActionId);
        Finish(Outcome, &Contact);
        return;
    }

    TraveledCm += Step;
    ContactCenter = Next;
    SetActorLocation(Next);
    if (TraveledCm >= RangeCm)
    {
        Finish(TEXT("range"));
    }
    else if (TraveledCm >= NextLogCm)
    {
        LogFlight(TEXT("travel"), TEXT("none"));
        NextLogCm = TraveledCm + 180.0;
    }
}

void ARiverlightProjectedSlash::Finish(const TCHAR* Outcome, const FHitResult* Contact)
{
    CSV_EVENT_GLOBAL(TEXT("RiverlightProjectedSlashEnd"));
    LogFlight(TEXT("end"), Outcome, Contact);
    if (Report)
    {
        Report(Outcome);
    }
    if (Contact && TraveledCm > 0.0 && Ribbon->GetNumSections() > 0)
    {
        FadeSeconds = 0.0f;
    }
    else
    {
        Destroy();
    }
}

void ARiverlightProjectedSlash::LogFlight(const TCHAR* Event, const TCHAR* Outcome, const FHitResult* Contact) const
{
    const FVector Impact = Contact ? Contact->ImpactPoint : ContactCenter;
    const auto* Pilot = Source.Get();
    const auto* Controller = Pilot ? Pilot->GetController() : nullptr;
    const FRotator View = Controller ? Controller->GetControlRotation().GetNormalized() : FRotator::ZeroRotator;
    UE_LOG(LogRiverlightProjectedSlash, Display, TEXT("[RiverlightProjectedSlash] event=%s attack_id=%u pawn_id=%u mode=%s outcome=%s ")
        TEXT("travel_cm=%.2f age_ms=%.2f x_cm=%.2f y_cm=%.2f z_cm=%.2f dir_x=%.5f dir_y=%.5f dir_z=%.5f ")
        TEXT("impact_x_cm=%.2f impact_y_cm=%.2f impact_z_cm=%.2f receiver=%s view_yaw_deg=%.3f view_pitch_deg=%.3f"),
        Event, ActionId, SourceId, bPowered ? TEXT("air") : TEXT("ground"), Outcome,
        TraveledCm, 1000.0 * TraveledCm / SpeedCmPerSecond, ContactCenter.X, ContactCenter.Y, ContactCenter.Z,
        Forward.X, Forward.Y, Forward.Z, Impact.X, Impact.Y, Impact.Z, *GetNameSafe(Contact ? Contact->GetActor() : nullptr),
        View.Yaw, View.Pitch);
}
