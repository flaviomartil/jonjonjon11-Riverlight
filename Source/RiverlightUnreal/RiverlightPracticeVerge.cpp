#include "RiverlightPracticeVerge.h"

#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/RandomStream.h"
#include "ProceduralMeshComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightPracticeVerge, Log, All);

namespace
{
    constexpr double ContactFringeCm = 17.0;
    constexpr double SpringRate = 7.2;
    constexpr double MaxBendDegrees = 56.0;
    constexpr double ReleaseDegrees = 0.65;
    constexpr double MinWalkCmPerSecond = 22.0;
}

ARiverlightPracticeVerge::ARiverlightPracticeVerge()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    Plants = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("VergePlants"));
    SetRootComponent(Plants);
    Plants->SetMobility(EComponentMobility::Movable);
    Plants->SetCollisionProfileName(TEXT("NoCollision"));
    Plants->SetGenerateOverlapEvents(false);
    Plants->SetCanEverAffectNavigation(false);
}

void ARiverlightPracticeVerge::FMeshSection::AddFace(const FVector& A, const FVector& B, const FVector& C, const FVector& D)
{
    const FVector Normal = FVector::CrossProduct(C - A, B - A).GetSafeNormal();
    const int32 First = RestPositions.Num();
    RestPositions.Append({A, B, C, D, A, D, C, B});
    RestNormals.Append({Normal, Normal, Normal, Normal, -Normal, -Normal, -Normal, -Normal});
    Triangles.Append({First, First + 1, First + 2, First, First + 2, First + 3,
        First + 4, First + 5, First + 6, First + 4, First + 6, First + 7});
}

void ARiverlightPracticeVerge::FMeshSection::AddTriangle(const FVector& A, const FVector& B, const FVector& C)
{
    const FVector Normal = FVector::CrossProduct(C - A, B - A).GetSafeNormal();
    const int32 First = RestPositions.Num();
    RestPositions.Append({A, B, C});
    RestNormals.Append({Normal, Normal, Normal});
    Triangles.Append({First, First + 1, First + 2});
}

void ARiverlightPracticeVerge::BeginPlay()
{
    Super::BeginPlay();
    BuildVerge();
    SetActorTickEnabled(Pilot.IsValid());
}

void ARiverlightPracticeVerge::BindPilot(ACharacter& Character)
{
    if (Pilot.Get() == &Character)
    {
        return;
    }
    if (auto* OldPilot = Pilot.Get())
    {
        RemoveTickPrerequisiteActor(OldPilot);
    }
    Pilot = &Character;
    AddTickPrerequisiteActor(&Character);
    LastCapsuleCenter = Character.GetCapsuleComponent()->GetComponentLocation();
    SetActorTickEnabled(true);
}

void ARiverlightPracticeVerge::BuildVerge()
{
    auto* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Base)
    {
        UE_LOG(LogRiverlightPracticeVerge, Warning, TEXT("[RiverlightPracticeVerge] event=unavailable reason=material"));
        return;
    }
    auto PutSection = [this, Base](int32 Index, FMeshSection& Section, const TCHAR* Color)
    {
        Plants->CreateMeshSection_LinearColor(Index, Section.RestPositions, Section.Triangles, Section.RestNormals, {}, {}, {}, false);
        auto* Material = UMaterialInstanceDynamic::Create(Base, Plants);
        Material->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FColor::FromHex(Color)));
        Material->SetScalarParameterValue(TEXT("Roughness"), 0.84f);
        Plants->SetMaterial(Index, Material);
    };

    // The green and earth tones follow a low irregular edge around the rooted plants.
    FMeshSection Earth;
    FMeshSection Groundcover;
    const FVector Bed(-14, 34, 3.0);
    constexpr int32 EdgeSegments = 22;
    auto Edge = [&Bed](int32 Index, double Width)
    {
        const double Azimuth = -2.0 * UE_PI * Index / EdgeSegments;
        const double Variation = 1.0 + 0.07 * FMath::Sin(Azimuth * 5.0);
        return Bed + FVector(88.0 * FMath::Cos(Azimuth), 39.0 * FMath::Sin(Azimuth), 0) * (Width * Variation);
    };
    for (int32 Segment = 0; Segment < EdgeSegments; ++Segment)
    {
        const FVector A = Edge(Segment, 1.0);
        const FVector B = Edge(Segment + 1, 1.0);
        const FVector C = Edge(Segment + 1, 0.93) + FVector(0, 0, 0.65);
        const FVector D = Edge(Segment, 0.93) + FVector(0, 0, 0.65);
        Earth.AddFace(A, B, C, D);
        const FVector Center = Bed + FVector(0, 0, 1.8);
        Groundcover.AddTriangle(Center, D, C);
    }

    Clumps = {{FVector(-77, 18, 5), 56.0}, {FVector(-60, 29, 5), 68.0}, {FVector(-38, 54, 5), 77.0},
        {FVector(-10, 66, 5), 83.0}, {FVector(23, 50, 5), 75.0}, {FVector(50, 27, 5), 63.0}};
    FRandomStream Variation(6481);
    for (FClump& Clump : Clumps)
    {
        for (int32 Section = 0; Section < UE_ARRAY_COUNT(LeafSections); ++Section)
        {
            Clump.FirstVertex[Section] = LeafSections[Section].RestPositions.Num();
        }
        for (int32 Leaf = 0; Leaf < 12; ++Leaf)
        {
            const bool bSeedStem = Leaf >= 9;
            const double Bearing = 2.0 * UE_PI * Leaf / 12.0 + Variation.FRandRange(-0.2f, 0.2f);
            const FVector Out(FMath::Cos(Bearing), FMath::Sin(Bearing), 0.0);
            const FVector Side(-Out.Y, Out.X, 0.0);
            const double Height = Clump.Height * (bSeedStem ? Variation.FRandRange(0.91f, 1.03f) : Variation.FRandRange(0.60f, 0.92f));
            const double Reach = bSeedStem ? Variation.FRandRange(5.f, 12.f) : Variation.FRandRange(18.f, 31.f);
            const double LeafWidth = bSeedStem ? 0.75 : Variation.FRandRange(2.1f, 3.8f);
            const FVector Root = Clump.Root + Out * Variation.FRandRange(0.5f, 3.5f);
            auto Blade = [&](double Fraction, int32 Axis)
            {
                const double Arch = bSeedStem ? Fraction : Fraction * (1.24 - 0.24 * Fraction * Fraction);
                const double Width = LeafWidth * (bSeedStem ? 1.0 : 0.06 + 0.94 * FMath::Sin(UE_PI * Fraction));
                const FVector Middle = Root + Out * (Reach * Fraction * Fraction) + FVector(0, 0, Height * Arch);
                return Middle + (Axis == 0 ? Out * (Width * 0.32) : Side * (Axis * Width));
            };
            FMeshSection& Stem = LeafSections[Leaf % 2];
            constexpr int32 BladeSegments = 5;
            for (int32 Segment = 0; Segment < BladeSegments; ++Segment)
            {
                const double T0 = static_cast<double>(Segment) / BladeSegments;
                const double T1 = static_cast<double>(Segment + 1) / BladeSegments;
                Stem.AddFace(Blade(T0, -1), Blade(T0, 0), Blade(T1, 0), Blade(T1, -1));
                Stem.AddFace(Blade(T0, 0), Blade(T0, 1), Blade(T1, 1), Blade(T1, 0));
            }
            if (bSeedStem)
            {
                FMeshSection& Seeds = LeafSections[2];
                const FVector Cap = Blade(1, 0);
                for (const FVector& WidthAxis : {Side, Out})
                {
                    Seeds.AddFace(Cap - FVector(0, 0, 10.0), Cap - WidthAxis * 2.7 - FVector(0, 0, 3.5),
                        Cap + FVector(0, 0, 7.0), Cap + WidthAxis * 2.7 - FVector(0, 0, 3.5));
                }
            }
        }
        for (int32 Section = 0; Section < UE_ARRAY_COUNT(LeafSections); ++Section)
        {
            Clump.LastVertex[Section] = LeafSections[Section].RestPositions.Num();
        }
    }

    const TCHAR* LeafColors[] = {TEXT("486938"), TEXT("739047"), TEXT("B4A460")};
    int32 MovingVertices = 0;
    for (int32 Section = 0; Section < UE_ARRAY_COUNT(LeafSections); ++Section)
    {
        FMeshSection& Mesh = LeafSections[Section];
        PutSection(Section, Mesh, LeafColors[Section]);
        Mesh.BentPositions = Mesh.RestPositions;
        Mesh.BentNormals = Mesh.RestNormals;
        MovingVertices += Mesh.RestPositions.Num();
    }
    PutSection(3, Earth, TEXT("594639"));
    PutSection(4, Groundcover, TEXT("536A41"));
    UE_LOG(LogRiverlightPracticeVerge, Display,
        TEXT("[RiverlightPracticeVerge] event=ready clumps=%d moving_vertices=%d collision=disabled"),
        Clumps.Num(), MovingVertices);
}

void ARiverlightPracticeVerge::ResetBend()
{
    for (FClump& Clump : Clumps)
    {
        Clump.Bend = Clump.BendVelocity = FVector2D::ZeroVector;
    }
    bBendEpisode = false;
    PeakAngleDeg = 0.0;
    if (const auto* Character = Pilot.Get())
    {
        LastCapsuleCenter = Character->GetCapsuleComponent()->GetComponentLocation();
    }
    PublishBend();
}

void ARiverlightPracticeVerge::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const ACharacter* Character = Pilot.Get();
    if (!Character || DeltaSeconds <= 0.0 || Clumps.IsEmpty())
    {
        return;
    }

    const auto* Capsule = Character->GetCapsuleComponent();
    const auto* Movement = Character->GetCharacterMovement();
    const FVector Start = LastCapsuleCenter;
    const FVector End = Capsule->GetComponentLocation();
    LastCapsuleCenter = End;
    const FVector Step = End - Start;
    const double SpeedCm = Step.Size2D() / DeltaSeconds;
    const double RadiusCm = Capsule->GetScaledCapsuleRadius();
    const double CoreHalfHeight = Capsule->GetScaledCapsuleHalfHeight() - RadiusCm;
    // Grounded capsule sweeps influence foliage. A reset or travel warp skips contact.
    const bool bMovingOnFloor = Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor()
        && Step.SizeSquared() <= FMath::Square(350.0) && SpeedCm >= MinWalkCmPerSecond;
    const double Decay = FMath::Exp(-SpringRate * DeltaSeconds);
    double NearestCm = TNumericLimits<double>::Max();
    double MaximumAngle = 0.0;
    bool bContact = false;
    for (FClump& Clump : Clumps)
    {
        const FVector Probe = GetActorTransform().TransformPosition(Clump.Root + FVector(0, 0, Clump.Height * 0.62));
        const FVector2D TowardProbe(Probe - Start);
        const FVector2D Travel(Step);
        const double Fraction = Travel.IsNearlyZero() ? 1.0
            : FMath::Clamp(FVector2D::DotProduct(TowardProbe, Travel) / Travel.SizeSquared(), 0.0, 1.0);
        const FVector SweptCenter = bMovingOnFloor ? FMath::Lerp(Start, End, Fraction) : End;
        const FVector Offset = Probe - SweptCenter;
        const double OutsideAxis = FMath::Max(0.0, FMath::Abs(Offset.Z) - CoreHalfHeight);
        const double DistanceCm = FMath::Sqrt(Offset.SizeSquared2D() + FMath::Square(OutsideAxis));
        NearestCm = FMath::Min(NearestCm, DistanceCm);

        const double Pressure = bMovingOnFloor ? FMath::Clamp(1.0 - (DistanceCm - RadiusCm) / ContactFringeCm, 0.0, 1.0) : 0.0;
        bContact |= Pressure > 0.0;
        const FVector Push = Offset.GetSafeNormal2D() + Step.GetSafeNormal2D() * 0.75;
        const FVector2D LocalPush(GetActorTransform().InverseTransformVectorNoScale(Push.GetSafeNormal2D()));
        const FVector2D Target = LocalPush * (Pressure * MaxBendDegrees);
        // Closed-form critically damped spring, with motion easing into and out of contact.
        const FVector2D Error = Clump.Bend - Target;
        const FVector2D Temp = (Clump.BendVelocity + SpringRate * Error) * DeltaSeconds;
        Clump.Bend = Target + (Error + Temp) * Decay;
        Clump.BendVelocity = (Clump.BendVelocity - SpringRate * Temp) * Decay;
        MaximumAngle = FMath::Max(MaximumAngle, Clump.Bend.Size());
    }

    PublishBend();
    PeakAngleDeg = FMath::Max(PeakAngleDeg, MaximumAngle);
    if (!bBendEpisode && bContact && MaximumAngle >= 9.0)
    {
        double TipDisplacementCm = 0.0;
        for (const FClump& Clump : Clumps)
        {
            TipDisplacementCm = FMath::Max(TipDisplacementCm, Clump.PublishedTipDisplacementCm);
        }
        bBendEpisode = true;
        LogBend(TEXT("bent"), *Character, MaximumAngle, NearestCm, RadiusCm, SpeedCm, TipDisplacementCm);
    }
    else if (!bContact && MaximumAngle <= ReleaseDegrees && (bBendEpisode || PeakAngleDeg > 0.0))
    {
        for (FClump& Clump : Clumps)
        {
            Clump.Bend = Clump.BendVelocity = FVector2D::ZeroVector;
        }
        PublishBend();
        if (bBendEpisode)
        {
            LogBend(TEXT("restored"), *Character, 0.0, NearestCm, RadiusCm, SpeedCm, 0.0);
        }
        bBendEpisode = false;
        PeakAngleDeg = 0.0;
    }
}

void ARiverlightPracticeVerge::PublishBend()
{
    bool bChanged = false;
    for (FClump& Clump : Clumps)
    {
        if (Clump.PublishedBend.Equals(Clump.Bend, Clump.Bend.IsNearlyZero() ? UE_SMALL_NUMBER : 0.15))
        {
            continue;
        }
        bChanged = true;
        Clump.PublishedBend = Clump.Bend;
        Clump.PublishedTipDisplacementCm = 0.0;
        const FVector Axis = FVector::CrossProduct(FVector::UpVector,
            FVector(Clump.Bend.X, Clump.Bend.Y, 0).GetSafeNormal());
        const double Radians = FMath::DegreesToRadians(Clump.Bend.Size());
        for (int32 Section = 0; Section < UE_ARRAY_COUNT(LeafSections); ++Section)
        {
            FMeshSection& Mesh = LeafSections[Section];
            for (int32 Vertex = Clump.FirstVertex[Section]; Vertex < Clump.LastVertex[Section]; ++Vertex)
            {
                const FVector Rest = Mesh.RestPositions[Vertex] - Clump.Root;
                const double Fraction = FMath::Clamp(Rest.Z / Clump.Height, 0.0, 1.0);
                const FQuat Rotation = Radians > UE_SMALL_NUMBER ? FQuat(Axis, Radians * Fraction * Fraction) : FQuat::Identity;
                const FVector Bent = Rotation.RotateVector(Rest);
                Mesh.BentPositions[Vertex] = Clump.Root + Bent;
                Mesh.BentNormals[Vertex] = Rotation.RotateVector(Mesh.RestNormals[Vertex]);
                Clump.PublishedTipDisplacementCm = FMath::Max(Clump.PublishedTipDisplacementCm, FVector::Dist2D(Rest, Bent));
            }
        }
    }
    if (bChanged)
    {
        for (int32 Section = 0; Section < UE_ARRAY_COUNT(LeafSections); ++Section)
        {
            const FMeshSection& Mesh = LeafSections[Section];
            Plants->UpdateMeshSection_LinearColor(Section, Mesh.BentPositions, Mesh.BentNormals, {}, {}, {});
        }
    }
}

void ARiverlightPracticeVerge::LogBend(const TCHAR* Event, const ACharacter& Character, double AngleDeg,
    double DistanceCm, double CapsuleRadiusCm, double SpeedCm, double TipDisplacementCm) const
{
    const FVector Center = Character.GetActorLocation();
    const auto* Movement = Character.GetCharacterMovement();
    UE_LOG(LogRiverlightPracticeVerge, Display,
        TEXT("[RiverlightPracticeVerge] event=%s pawn_id=%u angle_deg=%.3f peak_angle_deg=%.3f distance_cm=%.3f clearance_cm=%.3f capsule_radius_cm=%.3f speed_cm_s=%.3f tip_displacement_cm=%.3f pawn_x_cm=%.3f pawn_y_cm=%.3f pawn_z_cm=%.3f grounded=%d"),
        Event, Character.GetUniqueID(), AngleDeg, PeakAngleDeg, DistanceCm, DistanceCm - CapsuleRadiusCm, CapsuleRadiusCm,
        SpeedCm, TipDisplacementCm, Center.X, Center.Y, Center.Z,
        Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor());
}
