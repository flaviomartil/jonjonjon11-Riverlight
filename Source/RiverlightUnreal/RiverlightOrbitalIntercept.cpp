#include "RiverlightOrbitalIntercept.h"

#include "RiverlightOrbitalCraft.h"
#include "CollisionQueryParams.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightOrbitalIntercept, Log, All);

namespace
{
constexpr double CmToM = 0.01;
constexpr double FireRangeCm = 9500.0;
constexpr double FireConeDegrees = 22.0;
constexpr double ChargeSeconds = 0.24;
constexpr double PulseSpeedCm = 35000.0;
constexpr double PulseRadiusCm = 70.0;
constexpr double StandardPulseLifetime = 12000.0 / PulseSpeedCm;
constexpr double LargeBodyPulseLifetime = 18500.0 / PulseSpeedCm;
constexpr double TargetRadiusCm = 410.0;
constexpr double LargeBodyRadiusCm = 2600.0;
constexpr double LargeBodyFireRangeCm = 15500.0;
constexpr double LargeBodyDeflectionCmS = 130.0;
constexpr double ContactFlashSeconds = 0.48;
constexpr double SafetyRadiusCm = 1100.0;
constexpr double DeflectionSpeedCm = 275.0;
const FVector StartingOffset(12800, 300, 280);
const FVector ApproachVelocity(-560, -10, -8);
const FVector LargeBodyStartingOffset(21300, 480, 420);
const FVector LargeBodyApproachVelocity(-760, -14, -13);
const FLinearColor UncorrectedRock(0.37f, 0.115f, 0.042f);
const FLinearColor DivertedRock(0.078f, 0.39f, 0.35f);
const FLinearColor LargeRock(0.30f, 0.195f, 0.128f);
const FLinearColor AdjustedRock(0.32f, 0.25f, 0.16f);
const FLinearColor DivertedLargeRock(0.13f, 0.31f, 0.27f);

struct FOrbitalContactSeed
{
    FVector StartingOffset;
    FVector ApproachVelocity;
    double DeflectionVelocityY;
    FLinearColor Color;
};

const FOrbitalContactSeed OrbitalContactSeeds[] = {
    {FVector(10000, 480, 300), FVector(-560, -14, -10), DeflectionSpeedCm, FLinearColor(0.82f, 0.29f, 0.045f)},
    {FVector(13000, -620, 460), FVector(-560, 12, -11), -DeflectionSpeedCm, FLinearColor(0.07f, 0.27f, 0.69f)},
    {FVector(15700, 620, -560), FVector(-560, -13, 11), DeflectionSpeedCm, FLinearColor(0.52f, 0.12f, 0.57f)},
};

const FOrbitalContactSeed* FindOrbitalContactSeed(int32 Index)
{
    return Index >= 0 && Index < UE_ARRAY_COUNT(OrbitalContactSeeds) ? &OrbitalContactSeeds[Index] : nullptr;
}

FLinearColor OrbitalDebrisColor(int32 Index, bool bDeflected)
{
    const auto* Seed = FindOrbitalContactSeed(Index);
    return bDeflected ? DivertedRock : Seed ? Seed->Color : UncorrectedRock;
}

FString WorldPosition(const TCHAR* Prefix, const FVector& Point)
{
    return FString::Printf(TEXT("%s_x_cm=%.4f %s_y_cm=%.4f %s_z_cm=%.4f"),
        Prefix, Point.X, Prefix, Point.Y, Prefix, Point.Z);
}

FVector LeadDirection(const FVector& Offset, const FVector& TargetVelocity)
{
    const double A = TargetVelocity.SquaredLength() - FMath::Square(PulseSpeedCm);
    const double B = 2.0 * FVector::DotProduct(Offset, TargetVelocity);
    const double C = Offset.SquaredLength();
    const double Time = (-B - FMath::Sqrt(FMath::Max(0.0, B * B - 4.0 * A * C))) / (2.0 * A);
    return (Offset + TargetVelocity * Time).GetSafeNormal();
}

// Solve the first time the moving pulse sphere touches the moving target sphere.
double FirstContactTime(const FVector& Separation, const FVector& RelativeVelocity, double ContactRadiusCm, double WindowSeconds)
{
    const double C = Separation.SquaredLength() - FMath::Square(ContactRadiusCm);
    if (C <= 0.0)
    {
        return 0.0;
    }
    const double A = RelativeVelocity.SquaredLength();
    const double HalfB = FVector::DotProduct(Separation, RelativeVelocity);
    const double Discriminant = FMath::Square(HalfB) - A * C;
    if (A <= UE_DOUBLE_SMALL_NUMBER || HalfB >= 0.0 || Discriminant < 0.0)
    {
        return -1.0;
    }
    // This form of the near root remains stable for a small contact distance.
    const double Time = C / (-HalfB + FMath::Sqrt(Discriminant));
    return Time <= WindowSeconds ? Time : -1.0;
}

double RadialDistance(const FVector& Point, const FVector& Plane)
{
    return FVector2D(Point.Y - Plane.Y, Point.Z - Plane.Z).Size();
}
}

ARiverlightOrbitalIntercept::ARiverlightOrbitalIntercept()
{
    bReplicates = true;
    bAlwaysRelevant = true;
    SetNetUpdateFrequency(40.0f);
    SetMinNetUpdateFrequency(20.0f);
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("OrbitalEncounterRoot")));
}

void ARiverlightOrbitalIntercept::BeginPlay()
{
    Super::BeginPlay();
    if (GetNetMode() == NM_DedicatedServer)
    {
        return;
    }
    auto* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Sphere || !Cube || !Material)
    {
        UE_LOG(LogRiverlightOrbitalIntercept, Error, TEXT("Orbital intercept could not load its presentation meshes."));
        return;
    }

    TargetVisual = NewObject<USceneComponent>(this, TEXT("OrbitalDebrisVisual"));
    AddInstanceComponent(TargetVisual);
    TargetVisual->SetupAttachment(GetRootComponent());
    TargetVisual->RegisterComponent();

    TargetBody = CreateVisualShape(*TargetVisual, *Sphere, *Material, TEXT("DebrisBody"), FVector::ZeroVector,
        FVector(6.9, 5.6, 6.5), FRotator(27, 34, -18), OrbitalDebrisColor(ContactIndex, bDeflected));
    TargetTint = Cast<UMaterialInstanceDynamic>(TargetBody->GetMaterial(0));
    CreateVisualShape(*TargetVisual, *Cube, *Material, TEXT("DebrisFaultFace"), FVector(-145, 68, 54), FVector(1.6, 4.0, 3.2),
        FRotator(32, 56, -26), FLinearColor(0.54f, 0.22f, 0.09f));
    CreateVisualShape(*TargetVisual, *Sphere, *Material, TEXT("DebrisSpur"), FVector(154, 98, -80), FVector(3.5, 3.1, 3.7),
        FRotator(-33, 74, 42), FLinearColor(0.22f, 0.077f, 0.045f));
    CreateVisualShape(*TargetVisual, *Sphere, *Material, TEXT("DebrisSpurBack"), FVector(-108, -120, 91), FVector(4.0, 2.7, 3.3),
        FRotator(33, 101, -42), FLinearColor(0.28f, 0.087f, 0.048f));
    PulseBody = CreateVisualShape(*GetRootComponent(), *Sphere, *Material, TEXT("DeflectionPulseBody"), FVector::ZeroVector,
        FVector(1.35), FRotator::ZeroRotator, FLinearColor(0.60f, 1.0f, 0.97f));
    PulseTrail = CreateVisualShape(*GetRootComponent(), *Sphere, *Material, TEXT("DeflectionPulseTrail"), FVector::ZeroVector,
        FVector(7.6, 0.48, 0.48), FRotator::ZeroRotator, FLinearColor(0.038f, 0.65f, 0.90f));
    ContactFlash = CreateVisualShape(*GetRootComponent(), *Sphere, *Material, TEXT("DeflectionContactFlash"), FVector::ZeroVector,
        FVector(1.0), FRotator::ZeroRotator, FLinearColor(0.18f, 0.98f, 0.84f));

    RefreshContactAppearance();
    UpdatePresentation();
}

UStaticMeshComponent* ARiverlightOrbitalIntercept::CreateVisualShape(USceneComponent& Parent, UStaticMesh& Asset,
    UMaterialInterface& Material, FName Name, const FVector& Offset, const FVector& Scale,
    const FRotator& Rotation, const FLinearColor& Color)
{
    auto* Mesh = NewObject<UStaticMeshComponent>(this, Name);
    AddInstanceComponent(Mesh);
    Mesh->SetupAttachment(&Parent);
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetStaticMesh(&Asset);
    Mesh->SetRelativeTransform(FTransform(Rotation, Offset, Scale));
    Mesh->SetCollisionProfileName(TEXT("NoCollision"));
    Mesh->SetGenerateOverlapEvents(false);
    Mesh->SetCanEverAffectNavigation(false);
    Mesh->SetCastShadow(false);
    if (auto* Tint = UMaterialInstanceDynamic::Create(&Material, Mesh))
    {
        Tint->SetVectorParameterValue(TEXT("Color"), Color);
        Tint->SetScalarParameterValue(TEXT("Roughness"), 0.78f);
        Mesh->SetMaterial(0, Tint);
    }
    Mesh->RegisterComponent();
    return Mesh;
}

void ARiverlightOrbitalIntercept::RefreshContactAppearance()
{
    if (bLargeBody)
    {
        if (TargetVisual && !LargeBodyDetails)
        {
            BuildLargeBodyDetails();
        }
        if (TargetTint)
        {
            const bool bClearCourse = Phase == EPhase::Diverted || Phase == EPhase::Clear;
            TargetTint->SetVectorParameterValue(TEXT("Color"), bClearCourse ? DivertedLargeRock : bDeflected ? AdjustedRock : LargeRock);
        }
        return;
    }
    if (TargetTint)
    {
        TargetTint->SetVectorParameterValue(TEXT("Color"), OrbitalDebrisColor(ContactIndex, bDeflected));
    }
    const auto* Seed = FindOrbitalContactSeed(ContactIndex);
    if (!Seed || !TargetVisual || FormationVisual)
    {
        return;
    }
    auto* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    auto* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Sphere || !Material)
    {
        return;
    }
    FormationVisual = NewObject<USceneComponent>(this, TEXT("OrbitalFormationVisual"));
    AddInstanceComponent(FormationVisual);
    FormationVisual->SetupAttachment(GetRootComponent());
    FormationVisual->RegisterComponent();
    CreateVisualShape(*FormationVisual, *Sphere, *Material, TEXT("FormationChipLeading"), FVector(-290, -460, 200),
        FVector(1.8, 1.4, 1.3), FRotator(23, 51, 40), Seed->Color * 0.85f);
    CreateVisualShape(*FormationVisual, *Sphere, *Material, TEXT("FormationChipTrailing"), FVector(410, 580, -230),
        FVector(1.45, 1.7, 1.0), FRotator(-34, 11, 15), Seed->Color * 0.72f);
    CreateVisualShape(*FormationVisual, *Sphere, *Material, TEXT("FormationChipLower"), FVector(560, -280, -590),
        FVector(0.85, 1.2, 1.15), FRotator(49, 12, 60), Seed->Color * 0.61f);
}

void ARiverlightOrbitalIntercept::BuildLargeBodyDetails()
{
    TargetVisual->SetRelativeScale3D(FVector(LargeBodyRadiusCm / TargetRadiusCm));
    TargetBody->SetRelativeScale3D(FVector(7.9, 7.5, 7.7));

    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Cube || !Material)
    {
        return;
    }
    LargeBodyDetails = NewObject<USceneComponent>(this, TEXT("LargeBodyRockFaces"));
    AddInstanceComponent(LargeBodyDetails);
    LargeBodyDetails->SetupAttachment(TargetVisual);
    LargeBodyDetails->RegisterComponent();

    // Thin plates at different angles break up the spherical visual while staying inside the swept radius.
    const FVector FaceOffsets[] = {
        FVector(-279, -215, 106), FVector(-271, 54, -235), FVector(108, -327, -121),
        FVector(303, 45, 197), FVector(-167, 297, 129), FVector(65, 171, -310),
    };
    const FLinearColor FaceTints[] = {
        FLinearColor(0.39f, 0.26f, 0.16f), FLinearColor(0.22f, 0.16f, 0.12f), FLinearColor(0.18f, 0.19f, 0.19f),
        FLinearColor(0.43f, 0.30f, 0.19f), FLinearColor(0.39f, 0.33f, 0.28f), FLinearColor(0.23f, 0.20f, 0.16f),
    };
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(FaceOffsets); ++Index)
    {
        const FVector Offset = FaceOffsets[Index];
        FRotator Facing = Offset.Rotation();
        Facing.Roll = 27.f * Index;
        CreateVisualShape(*LargeBodyDetails, *Cube, *Material, FName(*FString::Printf(TEXT("RockFace_%d"), Index)),
            Offset, FVector(0.62, 1.35 + 0.07 * Index, 1.38 - 0.09 * Index), Facing, FaceTints[Index]);
    }
}

void ARiverlightOrbitalIntercept::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ARiverlightOrbitalIntercept, Emitter);
    DOREPLIFETIME(ARiverlightOrbitalIntercept, CrewFrame);
    DOREPLIFETIME(ARiverlightOrbitalIntercept, ContactIndex);
    DOREPLIFETIME(ARiverlightOrbitalIntercept, bLargeBody);
}

void ARiverlightOrbitalIntercept::ConfigureConvoyContact(int32 InContactIndex)
{
    if (!HasAuthority() || bLargeBody || ContactIndex != INDEX_NONE || IsActiveSortie() || !FindOrbitalContactSeed(InContactIndex))
    {
        return;
    }
    ContactIndex = InContactIndex;
    RefreshContactAppearance();
    UpdatePresentation();
    ForceNetUpdate();
}

void ARiverlightOrbitalIntercept::ConfigureLargeBody()
{
    if (!HasAuthority() || bLargeBody || ContactIndex != INDEX_NONE || IsActiveSortie())
    {
        return;
    }
    bLargeBody = true;
    OnRep_LargeBody();
    ForceNetUpdate();
}

void ARiverlightOrbitalIntercept::OnRep_LargeBody()
{
    RefreshContactAppearance();
    UpdatePresentation();
}

void ARiverlightOrbitalIntercept::OnRep_ContactIndex()
{
    RefreshContactAppearance();
    UpdatePresentation();
}

void ARiverlightOrbitalIntercept::BindEmitter(ARiverlightOrbitalCraft& Craft)
{
    if (!HasAuthority() || Emitter.Get() == &Craft)
    {
        return;
    }
    if (auto* Previous = Emitter.Get())
    {
        RemoveTickPrerequisiteActor(Previous);
    }
    Emitter = &Craft;
    AddTickPrerequisiteActor(&Craft);
}

void ARiverlightOrbitalIntercept::SetCrewPaused(bool bPaused)
{
    if (!HasAuthority() || bCrewPaused == bPaused)
    {
        return;
    }
    bCrewPaused = bPaused;
    if (IsActiveSortie())
    {
        LogOrbit(bPaused ? TEXT("sortie_pause") : TEXT("sortie_resume"),
            FString::Printf(TEXT("pulse_age_s=%.6f"), PulseAge));
    }
    PublishCrewFrame(true);
}

void ARiverlightOrbitalIntercept::BeginSortie(FVector LaunchOrigin)
{
    if (!HasAuthority() || bCrewPaused || IsActiveSortie() || LaunchOrigin.ContainsNaN())
    {
        return;
    }
    Sortie = FGuid::NewGuid();
    Phase = EPhase::Tracking;
    SafetyPlane = LaunchOrigin - FVector(1200, 0, 0);
    const auto* Seed = FindOrbitalContactSeed(ContactIndex);
    if (bLargeBody)
    {
        TargetPosition = LaunchOrigin + LargeBodyStartingOffset;
        TargetVelocity = LargeBodyApproachVelocity;
    }
    else
    {
        TargetPosition = LaunchOrigin + (Seed ? Seed->StartingOffset : StartingOffset);
        TargetVelocity = Seed ? Seed->ApproachVelocity : ApproachVelocity;
    }
    RequestedOrigin = LaunchOrigin;
    RequestedDirection = FVector::ForwardVector;
    PulsePosition = LaunchOrigin;
    PulseDirection = FVector::ForwardVector;
    SimSeconds = ChargeRemaining = PulseAge = 0.0;
    NextTargetSample = 0.25;
    FlashEndsAt = CrossingClearanceMeters = -1.0;
    PulseId = 0;
    DeflectionContactCount = 0;
    bPulseActive = bDeflected = false;
    RefreshContactAppearance();
    SetActorTickEnabled(true);
    UpdatePresentation();
    PublishCrewFrame(true);
    LogOrbit(TEXT("sortie_begin"), FString::Printf(TEXT("%s target_radius_m=%.3f range_limit_m=%.3f cone_deg=%.3f"),
        *WorldPosition(TEXT("origin"), LaunchOrigin), GetTargetRadiusM(), FireRange() * CmToM, FireConeDegrees));
}

void ARiverlightOrbitalIntercept::EndSortie()
{
    if (!HasAuthority() || !IsActiveSortie())
    {
        return;
    }
    if (bPulseActive)
    {
        FinishPulse(TEXT("pulse_cancelled"), TEXT("reason=sortie_end"));
    }
    LogOrbit(TEXT("sortie_end"), FString::Printf(TEXT("deflected=%d cleared=%d result=%s"),
        bDeflected, HasClearedCorridor(), Phase == EPhase::Clear ? TEXT("clear") : Phase == EPhase::Failed ? TEXT("failed") : TEXT("aborted")));
    Phase = EPhase::Idle;
    ChargeRemaining = 0.0;
    FlashEndsAt = -1.0;
    UpdatePresentation();
    PublishCrewFrame(true);
    SetActorTickEnabled(false);
}

bool ARiverlightOrbitalIntercept::IsActiveSortie() const
{
    return Phase != EPhase::Idle;
}

bool ARiverlightOrbitalIntercept::WasDeflected() const
{
    return bDeflected;
}

bool ARiverlightOrbitalIntercept::HasClearedCorridor() const
{
    return bDeflected && Phase == EPhase::Clear;
}

bool ARiverlightOrbitalIntercept::HasFailedCorridor() const
{
    return Phase == EPhase::Failed;
}

double ARiverlightOrbitalIntercept::TargetRadius() const
{
    return bLargeBody ? LargeBodyRadiusCm : TargetRadiusCm;
}

double ARiverlightOrbitalIntercept::FireRange() const
{
    return bLargeBody ? LargeBodyFireRangeCm : FireRangeCm;
}

double ARiverlightOrbitalIntercept::PulseLifetime() const
{
    return bLargeBody ? LargeBodyPulseLifetime : StandardPulseLifetime;
}

double ARiverlightOrbitalIntercept::GetTargetRadiusM() const
{
    return TargetRadius() * CmToM;
}

double ARiverlightOrbitalIntercept::GetProtectedRadiusM() const
{
    return SafetyRadiusCm * CmToM;
}

double ARiverlightOrbitalIntercept::GetProjectedRimClearanceM() const
{
    return ProjectedClearanceMeters() - GetTargetRadiusM();
}

bool ARiverlightOrbitalIntercept::HasEnoughCorridorClearance(double CenterClearanceM) const
{
    const double RequiredCenterClearanceM = GetProtectedRadiusM() + (bLargeBody ? GetTargetRadiusM() : 0.0);
    return CenterClearanceM >= RequiredCenterClearanceM;
}

double ARiverlightOrbitalIntercept::GetCrossingETA() const
{
    return Phase == EPhase::Tracking || Phase == EPhase::Diverted
        ? FMath::Max(0.0, CrossingEta() - ReplicaLeadSeconds()) : -1.0;
}

double ARiverlightOrbitalIntercept::ReplicaLeadSeconds() const
{
    return HasAuthority() || bCrewPaused ? 0.0 : FMath::Min(ReplicaSampleAge, 0.04);
}

FVector ARiverlightOrbitalIntercept::GetTargetPosition() const
{
    return TargetPosition + TargetVelocity * ReplicaLeadSeconds();
}

double ARiverlightOrbitalIntercept::GetTrackingRangeM() const
{
    const auto* Craft = Emitter.Get();
    return IsActiveSortie() && Craft ? FVector::Dist(Craft->GetFireOrigin(), GetTargetPosition()) * CmToM : -1.0;
}

bool ARiverlightOrbitalIntercept::GetPulsePosition(FVector& OutPosition) const
{
    if (!bPulseActive)
    {
        return false;
    }
    const double Lead = FMath::Min(ReplicaLeadSeconds(), FMath::Max(0.0, PulseLifetime() - PulseAge));
    OutPosition = PulsePosition + PulseDirection * (PulseSpeedCm * Lead);
    return true;
}

const TCHAR* ARiverlightOrbitalIntercept::GetFireDenial(const FVector& Origin, const FVector& AimForward,
    double& RangeMeters, double& ConeDot) const
{
    if (Phase == EPhase::Diverted)
    {
        return TEXT("already_diverted");
    }
    if (Phase != EPhase::Tracking)
    {
        return TEXT("inactive");
    }
    if (Origin.ContainsNaN() || AimForward.ContainsNaN() || AimForward.IsNearlyZero())
    {
        return TEXT("invalid_aim");
    }
    const FVector Offset = TargetPosition - Origin;
    RangeMeters = Offset.Length() * CmToM;
    ConeDot = FVector::DotProduct(Offset.GetSafeNormal(), AimForward.GetSafeNormal());
    if (RangeMeters > FireRange() * CmToM)
    {
        return TEXT("out_of_range");
    }
    if (bLargeBody && Offset.SizeSquared() <= FMath::Square(TargetRadius() + PulseRadiusCm))
    {
        return TEXT("emitter_inside_body");
    }
    return ConeDot >= FMath::Cos(FMath::DegreesToRadians(FireConeDegrees)) ? nullptr : TEXT("out_of_cone");
}

FString ARiverlightOrbitalIntercept::TryFire(const FVector& Origin, const FVector& AimForward)
{
    if (!HasAuthority())
    {
        return TEXT("Waiting for flight authority.");
    }
    if (bCrewPaused)
    {
        return TEXT("Flight is paused. Both crew seats are required.");
    }
    if (IsPulseBusy())
    {
        LogOrbit(TEXT("fire_rejected"), TEXT("reason=emitter_busy stage=input"));
        return TEXT("One pulse at a time.");
    }
    double Range = 0.0;
    double Cone = 0.0;
    if (const TCHAR* Denial = GetFireDenial(Origin, AimForward, Range, Cone))
    {
        LogOrbit(TEXT("fire_rejected"), FString::Printf(TEXT("reason=%s stage=input range_m=%.4f cone_dot=%.6f %s"),
            Denial, Range, Cone, *WorldPosition(TEXT("origin"), Origin)));
        if (Phase == EPhase::Diverted)
        {
            return TEXT("Track the diverted debris until it crosses the corridor.");
        }
        if (Phase != EPhase::Tracking)
        {
            return TEXT("Launch the interceptor to begin a sortie.");
        }
        if (Range > FireRange() * CmToM)
        {
            return FString::Printf(TEXT("Debris out of range. Close within %.0f m."), FireRange() * CmToM);
        }
        if (FCString::Strcmp(Denial, TEXT("emitter_inside_body")) == 0)
        {
            return TEXT("Back away until the emitter is clear of the body.");
        }
        return TEXT("Face the debris to charge the pulse.");
    }
    RequestedOrigin = Origin;
    RequestedDirection = AimForward.GetSafeNormal();
    ChargeRemaining = ChargeSeconds;
    PulseAge = 0.0;
    PulsePosition = Origin;
    ++PulseId;
    LogPulse(TEXT("pulse_charge"), FString::Printf(TEXT("charge_s=%.3f range_m=%.4f cone_dot=%.6f %s"),
        ChargeSeconds, Range, Cone, *WorldPosition(TEXT("origin"), Origin)));
    PublishCrewFrame(true);
    return FString();
}

void ARiverlightOrbitalIntercept::LaunchPulse()
{
    const auto* Craft = Emitter.Get();
    const FVector Origin = Craft ? Craft->GetFireOrigin() : RequestedOrigin;
    const FVector Aim = Craft ? Craft->GetFireDirection() : RequestedDirection;
    double Range = 0.0;
    double Cone = 0.0;
    if (const TCHAR* Denial = GetFireDenial(Origin, Aim, Range, Cone))
    {
        LogOrbit(TEXT("fire_rejected"), FString::Printf(TEXT("reason=%s stage=release pulse_id=%d range_m=%.4f cone_dot=%.6f %s"),
            Denial, PulseId, Range, Cone, *WorldPosition(TEXT("origin"), Origin)));
        return;
    }
    PulsePosition = Origin;
    PulseDirection = LeadDirection(TargetPosition - Origin, TargetVelocity);
    if (PulseDirection.IsNearlyZero())
    {
        PulseDirection = Aim.GetSafeNormal();
    }
    PulseAge = 0.0;
    NextPulseSample = 0.046;
    bPulseActive = true;
    LogPulse(TEXT("pulse_launch"), FString::Printf(TEXT("range_m=%.4f cone_dot=%.6f dir_x=%.8f dir_y=%.8f dir_z=%.8f"),
        Range, Cone, PulseDirection.X, PulseDirection.Y, PulseDirection.Z));
}

void ARiverlightOrbitalIntercept::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!HasAuthority())
    {
        ReplicaSampleAge += DeltaSeconds;
        UpdatePresentation();
        return;
    }
    if (!IsActiveSortie() || bCrewPaused || DeltaSeconds <= 0.0f)
    {
        return;
    }
    double Remaining = DeltaSeconds;
    if (ChargeRemaining > 0.0)
    {
        const double Slice = FMath::Min(Remaining, ChargeRemaining);
        Advance(Slice);
        const bool bChargeStillActive = ChargeRemaining > 0.0;
        ChargeRemaining = FMath::Max(0.0, ChargeRemaining - Slice);
        Remaining -= Slice;
        if (bChargeStillActive && ChargeRemaining <= UE_DOUBLE_SMALL_NUMBER)
        {
            ChargeRemaining = 0.0;
            LaunchPulse();
        }
    }
    Advance(Remaining);
    if (SimSeconds >= NextTargetSample)
    {
        NextTargetSample = SimSeconds + 0.25;
        LogOrbit(TEXT("target_sample"));
    }
    UpdatePresentation();
    PublishCrewFrame();
}

void ARiverlightOrbitalIntercept::Advance(double DeltaSeconds)
{
    if (DeltaSeconds <= 0.0)
    {
        return;
    }
    const bool bBeforeCrossing = Phase == EPhase::Tracking || Phase == EPhase::Diverted;
    const double UntilCrossing = bBeforeCrossing ? CrossingEta() : DeltaSeconds;
    const double Step = FMath::Min(UntilCrossing, DeltaSeconds);
    if (bPulseActive)
    {
        AdvancePulse(Step);
    }
    else
    {
        IntegrateTarget(Step);
    }
    if (bBeforeCrossing && UntilCrossing <= DeltaSeconds)
    {
        ResolveCrossing();
        IntegrateTarget(DeltaSeconds - Step);
    }
}

void ARiverlightOrbitalIntercept::IntegrateTarget(double Seconds)
{
    TargetPosition += TargetVelocity * Seconds;
    SimSeconds += Seconds;
}

void ARiverlightOrbitalIntercept::AdvancePulse(double Seconds)
{
    const double Lifetime = PulseLifetime();
    const double TimeInFlight = FMath::Min(Seconds, FMath::Max(0.0, Lifetime - PulseAge));
    const FVector PulseVelocity = PulseDirection * PulseSpeedCm;
    const double TargetHit = FirstContactTime(PulsePosition - TargetPosition, PulseVelocity - TargetVelocity,
        TargetRadius() + PulseRadiusCm, TimeInFlight);
    FHitResult Cover;
    const FCollisionQueryParams Params(SCENE_QUERY_STAT(RiverlightOrbitalPulse), false, Emitter.Get());
    const bool bBlocked = TimeInFlight > UE_DOUBLE_SMALL_NUMBER && GetWorld()->SweepSingleByObjectType(Cover,
        PulsePosition, PulsePosition + PulseVelocity * TimeInFlight, FQuat::Identity,
        FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(PulseRadiusCm), Params);
    const double CoverHit = bBlocked ? Cover.Time * TimeInFlight : TimeInFlight;
    const bool bTargetFirst = TargetHit >= 0.0 && TargetHit <= CoverHit;
    const double UntilStop = bTargetFirst ? TargetHit : CoverHit;
    PulsePosition += PulseVelocity * UntilStop;
    PulseAge += UntilStop;
    IntegrateTarget(UntilStop);
    if (bTargetFirst)
    {
        RegisterContact();
    }
    else if (bBlocked)
    {
        FinishPulse(TEXT("pulse_blocked"), FString::Printf(TEXT("collision=%s"), *GetNameSafe(Cover.GetComponent())));
    }
    else if (PulseAge >= Lifetime - UE_DOUBLE_SMALL_NUMBER)
    {
        FinishPulse(TEXT("pulse_expired"), TEXT("reason=flight_limit"));
    }
    else if (PulseAge >= NextPulseSample)
    {
        NextPulseSample = PulseAge + 0.046;
        LogPulse(TEXT("pulse_sample"));
    }
    IntegrateTarget(Seconds - UntilStop);
}

void ARiverlightOrbitalIntercept::RegisterContact()
{
    const double Before = ProjectedClearanceMeters();
    const double HitDistance = FVector::Dist(PulsePosition, TargetPosition) * CmToM;
    ++DeflectionContactCount;
    FinishPulse(TEXT("pulse_hit"), FString::Printf(
        TEXT("collision=orbital_debris_swept_sphere target_radius_m=%.3f pulse_radius_m=%.3f hit_distance_m=%.5f"),
        GetTargetRadiusM(), PulseRadiusCm * CmToM, HitDistance));

    FlashPosition = PulsePosition;
    FlashEndsAt = SimSeconds + ContactFlashSeconds;
    bDeflected = true;
    const auto* Seed = FindOrbitalContactSeed(ContactIndex);
    const double Deflection = bLargeBody ? LargeBodyDeflectionCmS : (Seed ? Seed->DeflectionVelocityY : DeflectionSpeedCm);
    TargetVelocity.Y += Deflection;
    const double After = ProjectedClearanceMeters();
    const bool bSafeForecast = HasEnoughCorridorClearance(After);
    if (bSafeForecast)
    {
        Phase = EPhase::Diverted;
    }
    RefreshContactAppearance();
    LogOrbit(bSafeForecast ? TEXT("diversion_confirmed") : TEXT("diversion_adjusted"), FString::Printf(
        TEXT("pulse_id=%d before_clearance_m=%.5f after_clearance_m=%.5f delta_vy_cm_s=%.3f"),
        PulseId, Before, After, Deflection));
}

void ARiverlightOrbitalIntercept::ResolveCrossing()
{
    TargetPosition.X = SafetyPlane.X;
    CrossingClearanceMeters = RadialDistance(TargetPosition, SafetyPlane) * CmToM;
    const bool bSafe = HasEnoughCorridorClearance(CrossingClearanceMeters);
    Phase = bSafe ? EPhase::Clear : EPhase::Failed;
    if (bLargeBody)
    {
        RefreshContactAppearance();
    }
    if (bPulseActive)
    {
        FinishPulse(TEXT("pulse_cancelled"), TEXT("reason=corridor_crossing"));
    }
    ChargeRemaining = 0.0;
    LogOrbit(bSafe ? TEXT("clearance_crossing") : TEXT("corridor_breach"),
        FString::Printf(TEXT("clearance_m=%.5f safe=%d deflected=%d"), CrossingClearanceMeters, bSafe, bDeflected));
}

void ARiverlightOrbitalIntercept::FinishPulse(const TCHAR* Event, const FString& Detail)
{
    LogPulse(Event, Detail);
    bPulseActive = false;
}

double ARiverlightOrbitalIntercept::CrossingEta() const
{
    return TargetVelocity.X < -UE_DOUBLE_SMALL_NUMBER ? FMath::Max(0.0, (SafetyPlane.X - TargetPosition.X) / TargetVelocity.X) : 0.0;
}

double ARiverlightOrbitalIntercept::ProjectedClearanceMeters() const
{
    return CrossingClearanceMeters >= 0.0 ? CrossingClearanceMeters :
        RadialDistance(TargetPosition + TargetVelocity * CrossingEta(), SafetyPlane) * CmToM;
}

FString ARiverlightOrbitalIntercept::GetStatus() const
{
    if (bCrewPaused && IsActiveSortie())
    {
        return TEXT("Sortie paused for the returning crew member");
    }
    const double SecondsToCrossing = GetCrossingETA();
    switch (Phase)
    {
    case EPhase::Clear:
        return bLargeBody ? TEXT("Large body passed outside the protected corridor.") :
            FString::Printf(TEXT("Corridor clear. Debris missed the center by %.1f m."), CrossingClearanceMeters);
    case EPhase::Failed:
        return bLargeBody ? TEXT("Large body crossed inside the corridor. Return to the berth.") :
            TEXT("Debris crossed the protected corridor. Dock to try another sortie.");
    case EPhase::Diverted:
        return bLargeBody ? FString::Printf(TEXT("Course corrected. Confirm crossing in %.1f s."), SecondsToCrossing) :
            FString::Printf(TEXT("Course changed. Projected clearance %.1f m in %.1f s."), ProjectedClearanceMeters(), SecondsToCrossing);
    case EPhase::Tracking:
        if (ChargeRemaining > 0.0)
        {
            return TEXT("Deflection pulse charging.");
        }
        if (bPulseActive)
        {
            return TEXT("Pulse in flight.");
        }
        if (bLargeBody)
        {
            return FString::Printf(TEXT("Large body on approach  |  Crossing in %.1f s"), SecondsToCrossing);
        }
        if (const double Range = GetTrackingRangeM(); Range >= 0.0)
        {
            return FString::Printf(TEXT("Debris %.0f m away   |   Corridor crossing in %.1f s"),
                Range, SecondsToCrossing);
        }
        return FString::Printf(TEXT("Debris tracked   |   Corridor crossing in %.1f s"), SecondsToCrossing);
    default:
        return TEXT("Launch from the orbital deck to protect the corridor.");
    }
}

FString ARiverlightOrbitalIntercept::GetSoloPilotCue() const
{
    const auto* Craft = Emitter.Get();
    if (!Craft || !Craft->IsAirborne() || Phase != EPhase::Tracking || bCrewPaused || IsPulseBusy())
    {
        return FString();
    }

    double RangeMeters = 0.0;
    double ConeDot = 0.0;
    const TCHAR* Denial = GetFireDenial(Craft->GetFireOrigin(), Craft->GetFireDirection(), RangeMeters, ConeDot);
    if (!Denial)
    {
        return TEXT("J charges the deflection pulse");
    }
    if (FCString::Strcmp(Denial, TEXT("out_of_range")) == 0)
    {
        return FString::Printf(TEXT("Close within %.0f m to fire"), FireRange() * CmToM);
    }
    if (FCString::Strcmp(Denial, TEXT("out_of_cone")) == 0)
    {
        return TEXT("Point the Kestrel toward the debris");
    }
    if (FCString::Strcmp(Denial, TEXT("emitter_inside_body")) == 0)
    {
        return TEXT("Back away from the debris before firing");
    }
    return FString();
}

void ARiverlightOrbitalIntercept::UpdatePresentation()
{
    if (!TargetVisual)
    {
        return;
    }
    const bool bShowTarget = IsActiveSortie();
    const double Lead = ReplicaLeadSeconds();
    const double PresentedSimSeconds = SimSeconds + Lead;
    TargetVisual->SetHiddenInGame(!bShowTarget, true);
    if (bShowTarget)
    {
        const double TumbleScale = bLargeBody ? 0.22 : 1.0;
        const double RotationTime = PresentedSimSeconds * TumbleScale;
        TargetVisual->SetWorldLocationAndRotation(GetTargetPosition(),
            FRotator(RotationTime * 14.0, RotationTime * 9.0, RotationTime * 19.0));
    }
    if (FormationVisual)
    {
        FormationVisual->SetHiddenInGame(!bShowTarget, true);
        if (bShowTarget)
        {
            FormationVisual->SetWorldLocationAndRotation(GetTargetPosition(),
                FRotator(0.0, 0.0, ContactIndex * 53.0 + PresentedSimSeconds * 3.0));
        }
    }

    const bool bCharging = ChargeRemaining > 0.0;
    PulseBody->SetHiddenInGame(!bPulseActive && !bCharging);
    PulseTrail->SetHiddenInGame(!bPulseActive);
    FVector VisiblePulsePosition;
    if (GetPulsePosition(VisiblePulsePosition))
    {
        PulseBody->SetWorldLocation(VisiblePulsePosition);
        PulseBody->SetWorldScale3D(FVector(1.35));
        const double VisibleTrailCm = FMath::Min(760.0, PulseSpeedCm * (PulseAge + Lead));
        PulseTrail->SetWorldLocationAndRotation(VisiblePulsePosition - PulseDirection * (VisibleTrailCm * 0.5), PulseDirection.Rotation());
        PulseTrail->SetWorldScale3D(FVector(FMath::Max(0.1, VisibleTrailCm * CmToM), 0.50, 0.50));
    }
    else if (bCharging)
    {
        const auto* Craft = Emitter.Get();
        PulseBody->SetWorldLocation(Craft ? Craft->GetFireOrigin() : RequestedOrigin);
        PulseBody->SetWorldScale3D(FVector(0.36 + 0.80 * (1.0 - ChargeRemaining / ChargeSeconds)));
    }
    ContactFlash->SetHiddenInGame(PresentedSimSeconds >= FlashEndsAt);
    if (PresentedSimSeconds < FlashEndsAt)
    {
        const double Progress = 1.0 - FMath::Clamp((FlashEndsAt - PresentedSimSeconds) / ContactFlashSeconds, 0.0, 1.0);
        ContactFlash->SetWorldLocation(FlashPosition);
        const double FlashScale = bLargeBody ? 2.2 : 1.0;
        ContactFlash->SetWorldScale3D(FVector(FlashScale * (2.4 + 10.0 * Progress * (1.0 - Progress))));
    }
}

void ARiverlightOrbitalIntercept::PublishCrewFrame(bool bForce)
{
    if (GetNetMode() == NM_Standalone)
    {
        return;
    }
    CrewFrame.Sortie = Sortie;
    CrewFrame.Phase = Phase;
    CrewFrame.TargetPosition = TargetPosition;
    CrewFrame.TargetVelocity = TargetVelocity;
    CrewFrame.SafetyPlane = SafetyPlane;
    CrewFrame.PulsePosition = PulsePosition;
    CrewFrame.PulseDirection = PulseDirection;
    CrewFrame.FlashPosition = FlashPosition;
    CrewFrame.SimSeconds = SimSeconds;
    CrewFrame.ChargeRemaining = static_cast<float>(ChargeRemaining);
    CrewFrame.PulseAge = static_cast<float>(PulseAge);
    CrewFrame.FlashEndsAt = static_cast<float>(FlashEndsAt);
    CrewFrame.CrossingClearanceMeters = static_cast<float>(CrossingClearanceMeters);
    CrewFrame.DeflectionContactCount = DeflectionContactCount;
    CrewFrame.bPulseActive = bPulseActive;
    CrewFrame.bDeflected = bDeflected;
    CrewFrame.bPaused = bCrewPaused;
    if (bForce)
    {
        ForceNetUpdate();
    }
}

void ARiverlightOrbitalIntercept::OnRep_CrewFrame()
{
    const bool bChanged = Sortie != CrewFrame.Sortie || Phase != CrewFrame.Phase
        || bPulseActive != CrewFrame.bPulseActive || bDeflected != CrewFrame.bDeflected || bCrewPaused != CrewFrame.bPaused
        || DeflectionContactCount != CrewFrame.DeflectionContactCount;
    const bool bTintChanged = bDeflected != CrewFrame.bDeflected || (bLargeBody && Phase != CrewFrame.Phase);
    Sortie = CrewFrame.Sortie;
    Phase = CrewFrame.Phase;
    TargetPosition = CrewFrame.TargetPosition;
    TargetVelocity = CrewFrame.TargetVelocity;
    SafetyPlane = CrewFrame.SafetyPlane;
    PulsePosition = CrewFrame.PulsePosition;
    PulseDirection = CrewFrame.PulseDirection;
    FlashPosition = CrewFrame.FlashPosition;
    SimSeconds = CrewFrame.SimSeconds;
    ChargeRemaining = CrewFrame.ChargeRemaining;
    PulseAge = CrewFrame.PulseAge;
    FlashEndsAt = CrewFrame.FlashEndsAt;
    CrossingClearanceMeters = CrewFrame.CrossingClearanceMeters;
    DeflectionContactCount = CrewFrame.DeflectionContactCount;
    bPulseActive = CrewFrame.bPulseActive;
    bDeflected = CrewFrame.bDeflected;
    bCrewPaused = CrewFrame.bPaused;
    ReplicaSampleAge = 0.0;
    SetActorTickEnabled(IsActiveSortie());
    if (bTintChanged)
    {
        RefreshContactAppearance();
    }
    UpdatePresentation();
    if (Sortie.IsValid() && (bChanged || SimSeconds >= NextReplicaLog))
    {
        NextReplicaLog = SimSeconds + 0.25;
        LogReplicaPose();
    }
}

FString ARiverlightOrbitalIntercept::LargeBodyMeasurements() const
{
    if (!bLargeBody)
    {
        return FString();
    }
    return FString::Printf(
        TEXT(" scenario=large_body body_radius_m=%.3f required_rim_m=%.3f center_clearance_m=%.5f rim_clearance_m=%.5f deflection_contacts=%d"),
        GetTargetRadiusM(), GetProtectedRadiusM(), ProjectedClearanceMeters(), GetProjectedRimClearanceM(), DeflectionContactCount);
}

void ARiverlightOrbitalIntercept::LogReplicaPose() const
{
    const FString Contact = ContactIndex == INDEX_NONE ? FString() : FString::Printf(TEXT(" contact=%d"), ContactIndex);
    UE_LOG(LogRiverlightOrbitalIntercept, Display,
        TEXT("Riverlight orbit replica event=mission_pose sortie=%s sim_s=%.6f phase=%s %s %s firing=%d paused=%d clearance_m=%.5f pulse_age_s=%.6f%s%s"),
        *Sortie.ToString(EGuidFormats::Digits), SimSeconds, GetPhaseName(), *WorldPosition(TEXT("target"), TargetPosition),
        *WorldPosition(TEXT("pulse"), PulsePosition), bPulseActive, bCrewPaused, CrossingClearanceMeters, PulseAge, *Contact,
        *LargeBodyMeasurements());
}

const TCHAR* ARiverlightOrbitalIntercept::GetPhaseName() const
{
    switch (Phase)
    {
    case EPhase::Tracking: return TEXT("tracking");
    case EPhase::Diverted: return TEXT("diverted");
    case EPhase::Clear: return TEXT("clear");
    case EPhase::Failed: return TEXT("failed");
    default: return TEXT("idle");
    }
}

void ARiverlightOrbitalIntercept::LogOrbit(const TCHAR* Event, const FString& Detail) const
{
    const FString Contact = ContactIndex == INDEX_NONE ? FString() : FString::Printf(TEXT("contact=%d "), ContactIndex);
    const auto* Craft = Emitter.Get();
    UE_LOG(LogRiverlightOrbitalIntercept, Display,
        TEXT("Riverlight orbit event=%s sortie=%s sim_s=%.6f phase=%s %s %s target_vx_cm_s=%.4f target_vy_cm_s=%.4f target_vz_cm_s=%.4f corridor_m=%.4f crossing_eta_s=%.6f predicted_clearance_m=%.5f %s%s%s craft_id=%u"),
        Event, *Sortie.ToString(EGuidFormats::Digits), SimSeconds, GetPhaseName(),
        *WorldPosition(TEXT("target"), TargetPosition), *WorldPosition(TEXT("plane"), SafetyPlane),
        TargetVelocity.X, TargetVelocity.Y, TargetVelocity.Z, GetProtectedRadiusM(), CrossingEta(), ProjectedClearanceMeters(),
        *Contact, *Detail, *LargeBodyMeasurements(), Craft ? Craft->GetUniqueID() : 0u);
}

void ARiverlightOrbitalIntercept::LogPulse(const TCHAR* Event, const FString& Detail) const
{
    LogOrbit(Event, FString::Printf(TEXT("pulse_id=%d %s pulse_speed_mps=%.4f elapsed_s=%.6f travel_m=%.5f %s"),
        PulseId, *WorldPosition(TEXT("pulse"), PulsePosition), PulseSpeedCm * CmToM, PulseAge,
        PulseAge * PulseSpeedCm * CmToM, *Detail));
}
