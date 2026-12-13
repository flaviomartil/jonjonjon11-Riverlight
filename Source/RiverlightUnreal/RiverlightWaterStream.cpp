#include "RiverlightWaterStream.h"

#include "RiverlightDojoFighter.h"
#include "RiverlightWaterCourt.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightWaterStream, Log, All);

namespace
{
constexpr int32 PacketCount = 8;
constexpr double PacketLitres = 0.075;
constexpr double EmissionInterval = 0.066;
constexpr double NominalSpeedCmS = 2100.0;
constexpr double RangeCm = 1000.0;
constexpr double SweepRadiusCm = 12.0;
constexpr double TraceStepSeconds = 1.0 / 60.0;
constexpr double VisibleTailCm = 110.0;
constexpr double SplashLifetime = 0.16;
constexpr int32 PacketSegments = 3;
constexpr int32 SplashCapacity = PacketCount * 3;
constexpr double SphereRadiusCm = 50.0;
const FVector GravityCmS2(0, 0, -980);
const FName ColorParameter(TEXT("Color"));

void ConfigureWaterVisual(UInstancedStaticMeshComponent& Component)
{
    Component.SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Component.SetGenerateOverlapEvents(false);
    Component.SetCanEverAffectNavigation(false);
    Component.SetCastShadow(false);
}

void SetWaterColor(UInstancedStaticMeshComponent& Component, const FLinearColor& Color)
{
    // The cooked Basic Shapes material includes the instanced-mesh shader.
    UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (Material)
    {
        auto* Paint = UMaterialInstanceDynamic::Create(Material, &Component);
        Paint->SetVectorParameterValue(ColorParameter, Color);
        Paint->SetScalarParameterValue(TEXT("Roughness"), 0.14f);
        Component.SetMaterial(0, Paint);
    }
}

FTransform StretchBead(const FVector& Back, const FVector& Front, double RadiusCm, double PaddingCm)
{
    const FVector Axis = Front - Back;
    return FTransform(Axis.Rotation(), (Back + Front) * 0.5,
        FVector((0.5 * Axis.Size() + PaddingCm) / SphereRadiusCm, RadiusCm / SphereRadiusCm, RadiusCm / SphereRadiusCm));
}
}

ARiverlightWaterStream::ARiverlightWaterStream()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    WaterBodies = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("WaterPackets"));
    SetRootComponent(WaterBodies);
    ConfigureWaterVisual(*WaterBodies);

    WaterGleams = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("WaterHighlightsAndDrops"));
    WaterGleams->SetupAttachment(WaterBodies);
    ConfigureWaterVisual(*WaterGleams);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Bead(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    WaterBodies->SetStaticMesh(Bead.Object);
    WaterGleams->SetStaticMesh(Bead.Object);
}

FVector ARiverlightWaterStream::LaunchVelocity(const FVector& Hand) const
{
    const FVector Offset = AimPoint - Hand;
    const double TargetTime = Offset.Size() / NominalSpeedCmS;
    if (TargetTime <= UE_DOUBLE_SMALL_NUMBER || Offset.ContainsNaN())
    {
        return FVector::ZeroVector;
    }

    // Hit the captured world aim at the nominal flight time, then let gravity continue the arc.
    return Offset / TargetTime - GravityCmS2 * (0.5 * TargetTime);
}

FVector ARiverlightWaterStream::PacketPosition(const FWaterPacket& Packet, double Time) const
{
    return Packet.Origin + Packet.Velocity * Time + GravityCmS2 * (0.5 * Time * Time);
}

bool ARiverlightWaterStream::TraceOutlet(const FVector& Hand, const FVector& Velocity, FHitResult& Hit) const
{
    const ARiverlightDojoFighter* Fighter = Source.Get();
    if (!Fighter)
    {
        return false;
    }
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RiverlightWaterOutlet), false, Fighter);
    Query.AddIgnoredActor(this);
    const FVector Shoulder = Fighter->GetActorLocation() + FVector(0, 0, 48);
    return GetWorld()->SweepSingleByChannel(Hit, Shoulder, Hand, FQuat::Identity, ECC_Visibility,
            FCollisionShape::MakeSphere(4.0), Query)
        || GetWorld()->SweepSingleByChannel(Hit, Hand, Hand + Velocity.GetSafeNormal() * 2.0, FQuat::Identity, ECC_Visibility,
            FCollisionShape::MakeSphere(SweepRadiusCm), Query);
}

void ARiverlightWaterStream::Release(ARiverlightDojoFighter& Fighter, ARiverlightWaterCourt& Court,
    uint32 AttackId, const FVector& Hand, const FVector& Aim, bool bAirborne, TFunction<void(const TCHAR*)> OnOutcome)
{
    Source = &Fighter;
    Receiver = &Court;
    ActionId = AttackId;
    SourceId = Fighter.GetUniqueID();
    bPowered = bAirborne;
    LaunchHand = Hand;
    AimPoint = Aim;
    Report = MoveTemp(OnOutcome);

    const FVector Velocity = LaunchVelocity(Hand);
    if (Hand.ContainsNaN() || Aim.ContainsNaN() || Velocity.ContainsNaN() || Velocity.IsNearlyZero())
    {
        Finish(TEXT("invalid_aim"));
        return;
    }
    if (FHitResult Hit; TraceOutlet(Hand, Velocity, Hit))
    {
        Finish(TEXT("release_blocked"), &Hit);
        return;
    }

    SetActorLocation(Hand);
    AddTickPrerequisiteActor(&Fighter);
    Packets.Reserve(PacketCount);
    Splashes.Reserve(SplashCapacity);
    InitializeVisuals();
    SetActorTickEnabled(true);
    CSV_EVENT_GLOBAL(TEXT("RiverlightWaterStreamLaunch"));
    LogEvent(TEXT("launch"), TEXT("none"));
    FVector Sample;
    EmitPacket(Hand, Fighter.GetAcademyVisibleHand(Sample) ? TEXT("vroid_r_hand") : TEXT("native_r_hand"));
    UpdateVisuals();
}

void ARiverlightWaterStream::EmitPacket(const FVector& Hand, const TCHAR* HandSource)
{
    FWaterPacket& Packet = Packets.Emplace_GetRef();
    Packet.Number = Packets.Num();
    Packet.EmittedAt = (Packet.Number - 1) * EmissionInterval;
    Packet.Origin = Hand;
    Packet.Position = Hand;
    Packet.Velocity = LaunchVelocity(Hand);
    LogEvent(TEXT("packet"), TEXT("emitted"), &Packet, nullptr, HandSource);

    if (FHitResult Hit; Packet.Number > 1 && TraceOutlet(Hand, Packet.Velocity, Hit))
    {
        // A wrist obstructed after launch still spends this packet at the obstruction.
        // An overlapping outlet cannot directly dose a receiving surface.
        ResolveContact(Packet, Hit, true);
    }
}

void ARiverlightWaterStream::AdvancePacket(FWaterPacket& Packet)
{
    const double TargetTime = CastAge - Packet.EmittedAt;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RiverlightWaterPath), false, Source.Get());
    Query.AddIgnoredActor(this);

    while (Packet.bActive && Packet.Age < TargetTime)
    {
        const double Step = FMath::Min(TraceStepSeconds, TargetTime - Packet.Age);
        const FVector Intended = PacketPosition(Packet, Packet.Age + Step);
        const double Chord = FVector::Dist(Packet.Position, Intended);
        const double Remaining = RangeCm - Packet.Distance;
        const double Fraction = Chord > Remaining ? Remaining / Chord : 1.0;
        const FVector Destination = FMath::Lerp(Packet.Position, Intended, Fraction);

        FHitResult Hit;
        if (GetWorld()->SweepSingleByChannel(Hit, Packet.Position, Destination, FQuat::Identity, ECC_Visibility,
               FCollisionShape::MakeSphere(SweepRadiusCm), Query))
        {
            Packet.Position = FMath::Lerp(Packet.Position, Destination, Hit.Time);
            Packet.Distance += Chord * Fraction * Hit.Time;
            Packet.Age += Step * Fraction * Hit.Time;
            ResolveContact(Packet, Hit);
            return;
        }

        Packet.Position = Destination;
        Packet.Distance += Chord * Fraction;
        Packet.Age += Step * Fraction;
        if (Packet.Distance >= RangeCm - UE_DOUBLE_SMALL_NUMBER)
        {
            Packet.Distance = RangeCm;
            Packet.bActive = false;
            ++Missed;
            LogEvent(TEXT("contact"), TEXT("range"), &Packet);
        }
    }
}

void ARiverlightWaterStream::ResolveContact(FWaterPacket& Packet, const FHitResult& Hit, bool bOutletObstructed)
{
    Packet.bActive = false;
    ARiverlightWaterCourt* Court = Receiver.Get();
    const bool bAccepted = !bOutletObstructed && !Hit.bStartPenetrating && Court
        && Court->ApplyWaterContact(Hit, PacketLitres, ActionId, SourceId, Packet.Number, Packet.Distance, bPowered);
    if (bAccepted)
    {
        ++Deposited;
    }
    else
    {
        ++Blocked;
    }
    LogEvent(TEXT("contact"), bAccepted ? TEXT("deposited") : TEXT("blocked"), &Packet, &Hit);

    if (!bOutletObstructed && !Hit.bStartPenetrating)
    {
        const FVector Normal = FVector(Hit.ImpactNormal).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, -Packet.Velocity.GetSafeNormal());
        const FVector Side = FVector::CrossProduct(FVector::UpVector, Normal).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector::RightVector);
        for (int32 Drop = -1; Drop <= 1 && Splashes.Num() < SplashCapacity; ++Drop)
        {
            const FVector Position = FVector(Hit.ImpactPoint) + Normal * 3.5;
            const FVector Velocity = Normal * 69.0 + Side * (Drop * 113.0) + FVector::UpVector * (82.0 + Drop * 19);
            Splashes.Add({Position, Velocity, CastAge});
        }
    }
}

void ARiverlightWaterStream::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    CastAge += DeltaSeconds;
    if (!bFinished)
    {
        const ARiverlightDojoFighter* Fighter = Source.Get();
        if (!Fighter || !Receiver.IsValid())
        {
            Finish(TEXT("course_ended"));
        }
        else
        {
            if (Packets.Num() < PacketCount && !bFeedStopped && !Fighter->IsProjectedAttackActive())
            {
                bFeedStopped = true;
                LogEvent(TEXT("feed_stop"), TEXT("interrupted"));
            }
            while (!bFeedStopped && Packets.Num() < PacketCount && Packets.Num() * EmissionInterval <= CastAge)
            {
                FVector Wrist;
                const bool bVisible = Fighter->GetAcademyVisibleHand(Wrist);
                if (!bVisible)
                {
                    Wrist = Fighter->GetMesh()->GetBoneLocation(TEXT("hand_r"));
                }
                EmitPacket(Wrist, bVisible ? TEXT("vroid_r_hand") : TEXT("native_r_hand"));
            }
            for (FWaterPacket& Packet : Packets)
            {
                if (Packet.bActive)
                {
                    AdvancePacket(Packet);
                }
            }
            if ((bFeedStopped || Packets.Num() == PacketCount) && Deposited + Blocked + Missed == Packets.Num())
            {
                Finish(Deposited > 0 ? TEXT("watered") : Blocked > 0 ? TEXT("blocked") : TEXT("range"));
            }
        }
    }
    UpdateVisuals();
    if (bFinished && Splashes.IsEmpty())
    {
        Destroy();
    }
}

void ARiverlightWaterStream::Finish(const TCHAR* Outcome, const FHitResult* Hit)
{
    if (bFinished)
    {
        return;
    }
    bFinished = true;
    for (FWaterPacket& Packet : Packets)
    {
        if (Packet.bActive)
        {
            Packet.bActive = false;
            ++Discarded;
        }
    }
    if (!Packets.IsEmpty())
    {
        CSV_EVENT_GLOBAL(TEXT("RiverlightWaterStreamEnd"));
    }
    LogEvent(TEXT("end"), Outcome, nullptr, Hit);
    if (Report)
    {
        Report(Outcome);
    }
    if (Splashes.IsEmpty())
    {
        Destroy();
    }
}

void ARiverlightWaterStream::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (!bFinished && ActionId != 0)
    {
        Report = nullptr;
        Discarded = Packets.Num() - Deposited - Blocked - Missed;
        LogEvent(TEXT("end"), TEXT("cancelled"));
    }
    Super::EndPlay(EndPlayReason);
}

void ARiverlightWaterStream::InitializeVisuals()
{
    SetWaterColor(*WaterBodies, FLinearColor(0.035f, 0.43f, 0.81f));
    SetWaterColor(*WaterGleams, FLinearColor(0.50f, 0.95f, 1.0f));
    const FTransform Hidden(FQuat::Identity, LaunchHand, FVector::ZeroVector);
    BodyTransforms.Init(Hidden, PacketCount * PacketSegments);
    GleamTransforms.Init(Hidden, PacketCount + SplashCapacity);
    WaterBodies->AddInstances(BodyTransforms, false, true, false);
    WaterGleams->AddInstances(GleamTransforms, false, true, false);
}

void ARiverlightWaterStream::UpdateVisuals()
{
    const FTransform Hidden(FQuat::Identity, LaunchHand, FVector::ZeroVector);
    for (FTransform& Transform : BodyTransforms)
    {
        Transform = Hidden;
    }
    for (FTransform& Transform : GleamTransforms)
    {
        Transform = Hidden;
    }
    for (const FWaterPacket& Packet : Packets)
    {
        if (!Packet.bActive)
        {
            continue;
        }
        const int32 Index = Packet.Number - 1;
        const double TailAge = FMath::Min(Packet.Age, VisibleTailCm / NominalSpeedCmS);
        for (int32 Segment = 0; Segment < PacketSegments; ++Segment)
        {
            const double StartTime = Packet.Age - TailAge * (1.0 - static_cast<double>(Segment) / PacketSegments);
            const double EndTime = StartTime + TailAge / PacketSegments;
            const FVector Front = Segment + 1 == PacketSegments ? Packet.Position : PacketPosition(Packet, EndTime);
            const double Width = 5.2 + 2.5 * Segment + 0.65 * FMath::Sin(24.0 * Packet.Age + Packet.Number);
            BodyTransforms[Index * PacketSegments + Segment] = StretchBead(PacketPosition(Packet, StartTime), Front, Width, 6.0);
        }
        const FVector UpperEdge(0, 0, 6.0);
        const FVector HighlightBack = PacketPosition(Packet, Packet.Age - TailAge * 0.50) + UpperEdge;
        GleamTransforms[Index] = StretchBead(HighlightBack, Packet.Position + UpperEdge, 2.7, 2.5);
    }

    Splashes.RemoveAll([this](const FSplash& Splash) { return CastAge - Splash.StartTime >= SplashLifetime; });
    for (int32 Index = 0; Index < Splashes.Num(); ++Index)
    {
        const FSplash& Splash = Splashes[Index];
        const double Age = CastAge - Splash.StartTime;
        const double Radius = 3.4 * (1.0 - Age / SplashLifetime);
        const FVector Position = Splash.Origin + Splash.Velocity * Age + GravityCmS2 * (0.25 * Age * Age);
        GleamTransforms[PacketCount + Index] = FTransform(FQuat::Identity, Position, FVector(Radius / SphereRadiusCm));
    }
    WaterBodies->BatchUpdateInstancesTransforms(0, BodyTransforms, true, true, true);
    WaterGleams->BatchUpdateInstancesTransforms(0, GleamTransforms, true, true, true);
}

void ARiverlightWaterStream::LogEvent(const TCHAR* Event, const TCHAR* Outcome, const FWaterPacket* Packet,
    const FHitResult* Hit, const TCHAR* HandSource) const
{
    const FVector Origin = Packet ? Packet->Origin : LaunchHand;
    const FVector Position = Packet ? Packet->Position : Origin;
    const FVector Direction = Packet ? Packet->Velocity.GetSafeNormal() : LaunchVelocity(Origin).GetSafeNormal();
    const FVector Impact = Hit ? FVector(Hit->ImpactPoint) : Position;
    const auto* Fighter = Source.Get();
    const auto* Controller = Fighter ? Fighter->GetController() : nullptr;
    const FRotator View = Controller ? Controller->GetControlRotation().GetNormalized() : FRotator::ZeroRotator;
    UE_LOG(LogRiverlightWaterStream, Display, TEXT("[RiverlightWaterStream] event=%s attack_id=%u pawn_id=%u mode=%s outcome=%s ")
        TEXT("packet_index=%d packet_count=%d emitted_packets=%d hand=%s cast_age_ms=%.3f age_ms=%.3f travel_cm=%.3f ")
        TEXT("planned_l=%.3f offered_l=%.3f emitted_l=%.3f accepted_l=%.3f blocked_l=%.3f missed_l=%.3f discarded_l=%.3f unemitted_l=%.3f ")
        TEXT("origin_x_cm=%.3f origin_y_cm=%.3f origin_z_cm=%.3f x_cm=%.3f y_cm=%.3f z_cm=%.3f ")
        TEXT("aim_x_cm=%.3f aim_y_cm=%.3f aim_z_cm=%.3f dir_x=%.6f dir_y=%.6f dir_z=%.6f ")
        TEXT("impact_x_cm=%.3f impact_y_cm=%.3f impact_z_cm=%.3f receiver=%s component=%s view_yaw_deg=%.3f view_pitch_deg=%.3f ")
        TEXT("range_cm=%.1f nominal_cm_s=%.1f gravity_cm_s2=%.1f"),
        Event, ActionId, SourceId, bPowered ? TEXT("air") : TEXT("ground"), Outcome,
        Packet ? Packet->Number : 0, PacketCount, Packets.Num(), HandSource,
        CastAge * 1000.0, Packet ? Packet->Age * 1000.0 : 0.0, Packet ? Packet->Distance : 0.0,
        PacketCount * PacketLitres, Packet ? PacketLitres : 0.0, Packets.Num() * PacketLitres, Deposited * PacketLitres,
        Blocked * PacketLitres, Missed * PacketLitres, Discarded * PacketLitres, (PacketCount - Packets.Num()) * PacketLitres,
        Origin.X, Origin.Y, Origin.Z, Position.X, Position.Y, Position.Z,
        AimPoint.X, AimPoint.Y, AimPoint.Z, Direction.X, Direction.Y, Direction.Z, Impact.X, Impact.Y, Impact.Z,
        *GetNameSafe(Hit ? Hit->GetActor() : nullptr), *GetNameSafe(Hit ? Hit->GetComponent() : nullptr), View.Yaw, View.Pitch,
        RangeCm, NominalSpeedCmS, GravityCmS2.Z);
}
