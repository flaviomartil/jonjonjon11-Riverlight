#include "RiverlightPracticeFord.h"

#include "RiverlightPracticeFordScene.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightPracticeFord, Log, All);

namespace
{
constexpr double BankReachCm = 160.0;
constexpr double SluiceRateCmPerSecond = 19.0;
constexpr double WakeLifetimeSeconds = 0.82;
constexpr double GravityCmPerSecondSquared = 980.665;
const FName FootBones[] = {TEXT("ball_l"), TEXT("ball_r")};

bool HasFloor(const ACharacter& Character)
{
    const auto* Movement = Character.GetCharacterMovement();
    return Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor();
}
}

ARiverlightPracticeFord::ARiverlightPracticeFord()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("FordRoot")));
    Surface = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FordWaterSurface"));
    Surface->SetupAttachment(RootComponent);
    Surface->SetCollisionProfileName(TEXT("NoCollision"));
    Surface->SetCastShadow(false);
    WakeMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("FordWakes"));
    WakeMesh->SetupAttachment(RootComponent);
    WakeMesh->SetCollisionProfileName(TEXT("NoCollision"));
    WakeMesh->SetCastShadow(false);
}

void ARiverlightPracticeFord::BeginPlay()
{
    Super::BeginPlay();
    BuildRiverlightPracticeFordScene(*this, *RootComponent);
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Cube || !Base)
    {
        UE_LOG(LogRiverlightPracticeFord, Error, TEXT("[RiverlightPracticeFord] event=build_failed"));
        return;
    }
    Surface->SetStaticMesh(Cube);
    auto* WaterMaterial = UMaterialInstanceDynamic::Create(Base, this);
    WaterMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.012, 0.132, 0.18));
    WaterMaterial->SetScalarParameterValue(TEXT("Roughness"), 0.22f);
    WaterMaterial->SetScalarParameterValue(TEXT("Metallic"), 0.17f);
    Surface->SetMaterial(0, WaterMaterial);
    auto* WakeMaterial = UMaterialInstanceDynamic::Create(Base, this);
    WakeMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.83, 0.94, 0.88));
    WakeMaterial->SetScalarParameterValue(TEXT("Roughness"), 0.48f);
    WakeMesh->SetMaterial(0, WakeMaterial);

    WakeVertices.Init(FVector::ZeroVector, WakeCapacity * RingVertices);
    WakeNormals.Init(FVector::UpVector, WakeVertices.Num());
    TArray<int32> Faces;
    for (int32 Index = 0; Index < WakeCapacity; ++Index)
    {
        for (int32 Side = 0; Side < RingSides; ++Side)
        {
            const int32 First = (Index * RingVertices) + Side * 2;
            Faces.Append({First, First + 2, First + 1, First + 1, First + 2, First + 3,
                First + 1, First + 2, First, First + 3, First + 2, First + 1});
        }
    }
    WakeMesh->CreateMeshSection_LinearColor(0, WakeVertices, Faces, WakeNormals, {}, {}, {}, false);
    WakeMesh->SetVisibility(false);
    UpdateWaterSurface();
    UE_LOG(LogRiverlightPracticeFord, Display, TEXT("[RiverlightPracticeFord] event=ready x_min_cm=%.3f x_max_cm=%.3f half_width_cm=%.3f full_depth_cm=%.3f wake_capacity=%d"),
        GetActorLocation().X - HalfLength, GetActorLocation().X + HalfLength, HalfWidth, FullWaterDepth, WakeCapacity);
}

void ARiverlightPracticeFord::BindPilot(ACharacter& Character)
{
    if (ACharacter* Previous = Pilot.Get())
    {
        RemoveTickPrerequisiteActor(Previous);
    }
    Pilot = &Character;
    AddTickPrerequisiteActor(&Character);
    bHasFeet = false;
}

double ARiverlightPracticeFord::GetDepthCm(const ACharacter& Character) const
{
    const FVector Local = GetActorTransform().InverseTransformPosition(Character.GetActorLocation());
    if (FMath::Abs(Local.X) > HalfLength || FMath::Abs(Local.Y) > HalfWidth || !HasFloor(Character))
    {
        return 0.0;
    }
    const double FloorZ = Character.GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z;
    return FMath::Max(0.0, GetActorLocation().Z + WaterLevelCm - FloorZ);
}

bool ARiverlightPracticeFord::CanUseSluice(const ACharacter& Character) const
{
    const FVector Local = GetActorTransform().InverseTransformPosition(Character.GetActorLocation());
    const double BankDistance = FMath::Abs(Local.X) - HalfLength;
    return HasFloor(Character) && BankDistance >= 0.0 && BankDistance <= BankReachCm
        && FMath::Abs(Local.Y) <= HalfWidth + 35.0;
}

void ARiverlightPracticeFord::ToggleSluice(const ACharacter& Character)
{
    if (!CanUseSluice(Character))
    {
        Log(TEXT("sluice_denied"), Character, TEXT("reason=bank_range_or_floor"));
        return;
    }
    bSluiceOpen = !bSluiceOpen;
    Log(bSluiceOpen ? TEXT("drain_start") : TEXT("fill_start"), Character,
        GetActorTransform().InverseTransformPosition(Character.GetActorLocation()).X < 0.0 ? TEXT("bank=near") : TEXT("bank=far"));
}

void ARiverlightPracticeFord::ResetFord()
{
    WaterLevelCm = FullWaterDepth;
    bSluiceOpen = bHasFeet = bWasWet = false;
    SampleCooldown = StepCooldown = WakeRenderCooldown = 0.0;
    for (FWake& Wake : Wakes)
    {
        Wake = {};
    }
    UpdateWaterSurface();
    WakeMesh->SetVisibility(false);
    if (const ACharacter* Character = Pilot.Get())
    {
        Log(TEXT("reset"), *Character);
    }
}

void ARiverlightPracticeFord::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const double Target = bSluiceOpen ? 0.0 : FullWaterDepth;
    ACharacter* Character = Pilot.Get();
    if (WaterLevelCm != Target)
    {
        const double Change = SluiceRateCmPerSecond * DeltaSeconds;
        WaterLevelCm += FMath::Clamp(Target - WaterLevelCm, -Change, Change);
        UpdateWaterSurface();
        if (WaterLevelCm == Target && Character)
        {
            Log(bSluiceOpen ? TEXT("drained") : TEXT("filled"), *Character);
        }
    }
    if (Character && DeltaSeconds > 0.0f)
    {
        ObserveWalking(*Character, DeltaSeconds);
    }
    for (FWake& Wake : Wakes)
    {
        if (Wake.Age >= 0.0)
        {
            Wake.Age += DeltaSeconds;
            if (Wake.Age >= WakeLifetimeSeconds || WaterLevelCm <= 1.0)
            {
                Wake.Age = -1.0;
            }
        }
    }
    WakeRenderCooldown -= DeltaSeconds;
    if (WakeRenderCooldown <= 0.0)
    {
        UpdateWakeMesh();
        WakeRenderCooldown = 1.0 / 60.0;
    }
}

void ARiverlightPracticeFord::UpdateWaterSurface()
{
    Surface->SetVisibility(WaterLevelCm > 0.5);
    Surface->SetRelativeLocation(FVector(0, 0, WaterLevelCm * 0.5));
    Surface->SetRelativeScale3D(FVector(HalfLength * 0.02, HalfWidth * 0.02, FMath::Max(0.003, WaterLevelCm * 0.01)));
}

void ARiverlightPracticeFord::ObserveWalking(ACharacter& Character, double DeltaSeconds)
{
    const auto* Movement = Character.GetCharacterMovement();
    const FVector Local = GetActorTransform().InverseTransformPosition(Character.GetActorLocation());
    const bool bWet = GetDepthCm(Character) > 1.0;
    if (bWet != bWasWet)
    {
        Log(bWet ? TEXT("enter") : TEXT("exit"), Character);
        bWasWet = bWet;
    }
    SampleCooldown -= DeltaSeconds;
    if (SampleCooldown <= 0.0 && FMath::Abs(Local.X) < HalfLength + 190.0 && FMath::Abs(Local.Y) < 200.0)
    {
        Log(TEXT("sample"), Character);
        SampleCooldown = 0.085;
    }
    const FVector Left = Character.GetMesh()->GetBoneLocation(FootBones[0]);
    const FVector Right = Character.GetMesh()->GetBoneLocation(FootBones[1]);
    const FVector Current[] = {Left, Right};
    const double FloorZ = Movement->CurrentFloor.HitResult.ImpactPoint.Z;
    const bool bWalking = bWet && Character.GetVelocity().SizeSquared2D() > FMath::Square(50.0)
        && Movement->GetCurrentAcceleration().SizeSquared2D() > FMath::Square(10.0);
    StepCooldown -= DeltaSeconds;
    for (int32 Index = 0; Index < 2; ++Index)
    {
        auto& Foot = Feet[Index];
        const double Height = Current[Index].Z - FloorZ;
        if (Height >= 4.0)
        {
            Foot.bRaised = true;
        }
        if (Height <= 2.3 && Foot.bRaised)
        {
            const double Descent = (Foot.Previous.Z - Current[Index].Z) / DeltaSeconds;
            const FVector Contact = GetActorTransform().InverseTransformPosition(Current[Index]);
            if (bHasFeet && bWalking && StepCooldown <= 0.0 && Descent > 8.0
                && Current[Index].Z <= GetActorLocation().Z + WaterLevelCm
                && FMath::Abs(Contact.X) <= HalfLength && FMath::Abs(Contact.Y) <= HalfWidth)
            {
                AddWake(Character, Current[Index], Index == 0 ? TEXT("L") : TEXT("R"), Descent);
                StepCooldown = 0.12;
            }
            Foot.bRaised = false;
        }
        Foot.Previous = Current[Index];
    }
    bHasFeet = true;
}

void ARiverlightPracticeFord::AddWake(const ACharacter& Character, const FVector& Foot, const TCHAR* Name, double Descent)
{
    FWake* Slot = &Wakes[0];
    for (FWake& Wake : Wakes)
    {
        if (Wake.Age < 0.0)
        {
            Slot = &Wake;
            break;
        }
        if (Wake.Age > Slot->Age)
        {
            Slot = &Wake;
        }
    }
    Slot->Center = FVector2D(GetActorTransform().InverseTransformPosition(Foot));
    Slot->Heading = FVector2D(GetActorTransform().InverseTransformVectorNoScale(Character.GetVelocity()).GetSafeNormal2D());
    Slot->Age = 0.0;
    Slot->WaveSpeed = FMath::Sqrt(GravityCmPerSecondSquared * GetDepthCm(Character));
    Slot->Strength = FMath::Clamp(Descent / 180.0, 0.4, 1.0);
    WakeRenderCooldown = 0.0;
    Log(TEXT("step"), Character, FString::Printf(TEXT("foot=%s foot_x_cm=%.3f foot_y_cm=%.3f foot_z_cm=%.3f surface_z_cm=%.3f descending_cm_s=%.3f wave_cm_s=%.3f"),
        Name, Foot.X, Foot.Y, Foot.Z, GetActorLocation().Z + WaterLevelCm, Descent, Slot->WaveSpeed));
}

int32 ARiverlightPracticeFord::CountWakes() const
{
    int32 Count = 0;
    for (const FWake& Wake : Wakes)
    {
        Count += Wake.Age >= 0.0;
    }
    return Count;
}

void ARiverlightPracticeFord::UpdateWakeMesh()
{
    const bool bVisible = CountWakes() > 0;
    WakeMesh->SetVisibility(bVisible);
    if (!bVisible)
    {
        return;
    }
    for (int32 Index = 0; Index < WakeCapacity; ++Index)
    {
        const FWake& Wake = Wakes[Index];
        const double Age = FMath::Max(0.0, Wake.Age);
        const double Radius = Wake.Age >= 0.0 ? 6.0 + Age * Wake.WaveSpeed : 0.0;
        const double Width = Wake.Age >= 0.0 ? (5.2 + Wake.Strength) * (1.0 - Age / WakeLifetimeSeconds) : 0.0;
        const FVector2D Side(-Wake.Heading.Y, Wake.Heading.X);
        for (int32 Segment = 0; Segment <= RingSides; ++Segment)
        {
            const double Angle = 2.0 * UE_PI * Segment / RingSides;
            const FVector2D Direction = Wake.Heading * FMath::Cos(Angle) + Side * (FMath::Sin(Angle) * 0.84);
            for (int32 Edge = 0; Edge < 2; ++Edge)
            {
                const FVector2D Position = Wake.Center - Wake.Heading * (Age * 13.0) + Direction * (Radius + Edge * Width);
                WakeVertices[Index * RingVertices + Segment * 2 + Edge] = FVector(
                    FMath::Clamp(Position.X, -HalfLength + 0.5, HalfLength - 0.5),
                    FMath::Clamp(Position.Y, -HalfWidth + 0.5, HalfWidth - 0.5),
                    WaterLevelCm + 0.45);
            }
        }
    }
    WakeMesh->UpdateMeshSection_LinearColor(0, WakeVertices, WakeNormals, {}, {}, {});
}

void ARiverlightPracticeFord::Log(const TCHAR* Event, const ACharacter& Character, const FString& Details) const
{
    const auto* Movement = Character.GetCharacterMovement();
    const FVector Position = Character.GetActorLocation();
    UE_LOG(LogRiverlightPracticeFord, Display,
        TEXT("[RiverlightPracticeFord] event=%s pawn_id=%u x_cm=%.3f y_cm=%.3f z_cm=%.3f depth_cm=%.3f water_level_cm=%.3f speed_cm_s=%.3f cap_cm_s=%.3f floor_z_cm=%.3f grounded=%d walkable=%d active_wakes=%d %s"),
        Event, Character.GetUniqueID(), Position.X, Position.Y, Position.Z, GetDepthCm(Character), WaterLevelCm,
        Character.GetVelocity().Size2D(), Movement->MaxWalkSpeed, Movement->CurrentFloor.HitResult.ImpactPoint.Z,
        Movement->IsMovingOnGround(), Movement->CurrentFloor.IsWalkableFloor(), CountWakes(), *Details);
}
