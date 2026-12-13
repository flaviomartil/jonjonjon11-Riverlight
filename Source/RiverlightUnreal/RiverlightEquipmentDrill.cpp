#include "RiverlightEquipmentDrill.h"

#include "RiverlightDojoEquipmentCourt.h"
#include "RiverlightDojoFighter.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightEquipment, Log, All);

namespace
{
const FName RightHand(TEXT("hand_r"));
constexpr double BladeLength = 99.0;
constexpr double SwingSeconds = 0.78;
constexpr double ActiveStart = 0.21;
constexpr double ActiveEnd = 0.49;
constexpr double PulseSpeedCmS = 800.0;
constexpr double PulseRangeCm = 750.0;

const TCHAR* KitName(ERiverlightKit Kit)
{
    switch (Kit)
    {
    case ERiverlightKit::Blade:
        return TEXT("blade");
    case ERiverlightKit::Pulse:
        return TEXT("pulse");
    default:
        return TEXT("none");
    }
}

URiverlightAcademyRecord* OpenJournalForWrite(const FString& Slot)
{
    return UGameplayStatics::DoesSaveGameExist(Slot, 0)
        ? Cast<URiverlightAcademyRecord>(UGameplayStatics::LoadGameFromSlot(Slot, 0))
        : NewObject<URiverlightAcademyRecord>();
}

bool IsOrbitalDebriefValid(double CrossingClearanceMeters, double ProtectedRadiusMeters)
{
    return FMath::IsFinite(CrossingClearanceMeters) && FMath::IsFinite(ProtectedRadiusMeters)
        && ProtectedRadiusMeters > 0.0 && CrossingClearanceMeters >= ProtectedRadiusMeters;
}

}

FString URiverlightAcademyRecord::GetSlotName()
{
#if !UE_BUILD_SHIPPING
    FString TestSlot;
    if (FParse::Value(FCommandLine::Get(), TEXT("RiverlightTrainingSlot="), TestSlot)
        && !TestSlot.IsEmpty() && TestSlot.Len() <= 48)
    {
        for (const TCHAR Character : TestSlot)
        {
            if (!(FChar::IsAlnum(Character) || Character == '-' || Character == '_'))
            {
                return TEXT("RiverlightAcademy");
            }
        }
        return TestSlot;
    }
#endif
    return TEXT("RiverlightAcademy");
}

bool URiverlightAcademyRecord::RecordSkyCourtLesson()
{
    return RecordLesson(&URiverlightAcademyRecord::bSkyCourtCompleted);
}

bool URiverlightAcademyRecord::RecordOrbitalIntercept()
{
    return RecordLesson(&URiverlightAcademyRecord::bOrbitalInterceptCompleted);
}

bool URiverlightAcademyRecord::RecordOrbitalDebrief(double CrossingClearanceMeters, double ProtectedRadiusMeters)
{
    if (!IsOrbitalDebriefValid(CrossingClearanceMeters, ProtectedRadiusMeters))
    {
        return false;
    }
    const FString Slot = GetSlotName();
    auto* Record = OpenJournalForWrite(Slot);
    if (!Record)
    {
        return false;
    }
    if (Record->bOrbitalInterceptCompleted && Record->OrbitalCrossingClearanceMeters == CrossingClearanceMeters
        && Record->OrbitalProtectedRadiusMeters == ProtectedRadiusMeters)
    {
        return true;
    }
    Record->bOrbitalInterceptCompleted = true;
    Record->OrbitalCrossingClearanceMeters = CrossingClearanceMeters;
    Record->OrbitalProtectedRadiusMeters = ProtectedRadiusMeters;
    return UGameplayStatics::SaveGameToSlot(Record, Slot, 0);
}

bool URiverlightAcademyRecord::RecordCoastalTraverse()
{
    return RecordLesson(&URiverlightAcademyRecord::bCoastalTraverseCompleted);
}

bool URiverlightAcademyRecord::RecordCoastalCourier()
{
    return RecordLesson(&URiverlightAcademyRecord::bCoastalCourierCompleted);
}

bool URiverlightAcademyRecord::RecordHorizonSurvey(double BeaconHeightMeters)
{
    if (!FMath::IsFinite(BeaconHeightMeters) || BeaconHeightMeters <= 0.0)
    {
        return false;
    }
    const FString Slot = GetSlotName();
    auto* Record = OpenJournalForWrite(Slot);
    if (!Record)
    {
        return false;
    }
    if (Record->HorizonBeaconHeightMeters == BeaconHeightMeters)
    {
        return true;
    }
    Record->HorizonBeaconHeightMeters = BeaconHeightMeters;
    return UGameplayStatics::SaveGameToSlot(Record, Slot, 0);
}

bool URiverlightAcademyRecord::RecordLunarSurvey(double RoundTripKm, double ModelSeconds, bool bCombatCompleted, bool bPursuitCompleted)
{
    if (!FMath::IsFinite(RoundTripKm) || RoundTripKm <= 0.0
        || !FMath::IsFinite(ModelSeconds) || ModelSeconds <= 0.0)
    {
        return false;
    }
    const FString Slot = GetSlotName();
    auto* Record = OpenJournalForWrite(Slot);
    if (!Record)
    {
        return false;
    }
    if (Record->bLunarSurveyCompleted && Record->LunarRoundTripKm == RoundTripKm && Record->LunarModelSeconds == ModelSeconds
        && (!bCombatCompleted || Record->bLunarCombatCompleted)
        && (!bPursuitCompleted || Record->bLunarPursuitCompleted))
    {
        return true;
    }
    Record->bLunarSurveyCompleted = true;
    Record->bLunarCombatCompleted |= bCombatCompleted;
    Record->bLunarPursuitCompleted |= bPursuitCompleted;
    Record->LunarRoundTripKm = RoundTripKm;
    Record->LunarModelSeconds = ModelSeconds;
    return UGameplayStatics::SaveGameToSlot(Record, Slot, 0);
}

URiverlightAcademyRecord* URiverlightAcademyRecord::LoadCurrent()
{
    const FString Slot = GetSlotName();
    return UGameplayStatics::DoesSaveGameExist(Slot, 0)
        ? Cast<URiverlightAcademyRecord>(UGameplayStatics::LoadGameFromSlot(Slot, 0)) : nullptr;
}

bool URiverlightAcademyRecord::RecordLesson(bool URiverlightAcademyRecord::* Flag)
{
    const FString Slot = GetSlotName();
    auto* Record = OpenJournalForWrite(Slot);
    if (!Record)
    {
        return false;
    }
    if (Record->*Flag)
    {
        return true;
    }
    Record->*Flag = true;
    return UGameplayStatics::SaveGameToSlot(Record, Slot, 0);
}

ARiverlightEquipmentDrill::ARiverlightEquipmentDrill()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("EquipmentRoot")));
    Blade = CreateDefaultSubobject<USceneComponent>(TEXT("TrainingBlade"));
    Blade->SetupAttachment(GetRootComponent());
    Caster = CreateDefaultSubobject<USceneComponent>(TEXT("PulseCaster"));
    Caster->SetupAttachment(GetRootComponent());
    PulseOrb = CreateDefaultSubobject<USceneComponent>(TEXT("PulseOrb"));
    PulseOrb->SetupAttachment(GetRootComponent());

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Box(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Ball(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Tube(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Surface(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    Cube = Box.Object;
    Round = Ball.Object;
    Cylinder = Tube.Object;
    BaseMaterial = Surface.Object;
}

UStaticMeshComponent* ARiverlightEquipmentDrill::AddShape(const FName Name, UStaticMesh* Mesh, const TCHAR* Color,
    USceneComponent& Parent, const FVector& Location, const FVector& Size, const FRotator& Rotation)
{
    UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this, Name);
    AddInstanceComponent(Part);
    Part->SetupAttachment(&Parent);
    Part->SetStaticMesh(Mesh);
    Part->SetRelativeTransform(FTransform(Rotation, Location, Size / 100.0));
    Part->SetCollisionProfileName(TEXT("NoCollision"));
    Part->SetGenerateOverlapEvents(false);
    if (BaseMaterial)
    {
        UMaterialInstanceDynamic* Tint = UMaterialInstanceDynamic::Create(BaseMaterial, Part);
        Tint->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FColor::FromHex(Color)));
        Part->SetMaterial(0, Tint);
    }
    Part->RegisterComponent();
    return Part;
}

USphereComponent* ARiverlightEquipmentDrill::AddTarget(const FName Name, const FVector& Center, double Radius)
{
    USphereComponent* Target = NewObject<USphereComponent>(this, Name);
    AddInstanceComponent(Target);
    Target->SetupAttachment(GetRootComponent());
    Target->SetRelativeLocation(Center);
    Target->SetSphereRadius(Radius);
    Target->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Target->SetCollisionObjectType(ECC_WorldDynamic);
    Target->SetCollisionResponseToAllChannels(ECR_Ignore);
    Target->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    Target->SetGenerateOverlapEvents(false);
    Target->RegisterComponent();
    return Target;
}

void ARiverlightEquipmentDrill::BeginPlay()
{
    Super::BeginPlay();
    if (ActorHasTag(TEXT("WaterfrontJournalOnly")))
    {
        return;
    }
    AddShape(TEXT("BladeGrip"), Cylinder, TEXT("282A32"), *Blade, FVector(-7, 0, 0), FVector(7, 7, 24), FRotator(90, 0, 0));
    AddShape(TEXT("BladeCrossguard"), Cube, TEXT("AC8A51"), *Blade, FVector(7, 0, 0), FVector(6, 30, 8));
    AddShape(TEXT("BladeBody"), Cube, TEXT("64A3AC"), *Blade, FVector(49, 0, 0), FVector(82, 9, 7));
    AddShape(TEXT("RoundedTip"), Round, TEXT("CAE9DF"), *Blade, FVector(90, 0, 0), FVector(18, 9, 7));
    AddShape(TEXT("CasterGuard"), Cube, TEXT("343B40"), *Caster, FVector(13, 0, 0), FVector(38, 19, 17));
    AddShape(TEXT("CasterCore"), Round, TEXT("E0B86A"), *Caster, FVector(25, 0, 1), FVector(26, 15, 14));
    AddShape(TEXT("CasterEmitter"), Cylinder, TEXT("D49449"), *Caster, FVector(41, 0, 0), FVector(14, 14, 12), FRotator(90, 0, 0));
    AddShape(TEXT("PulseCore"), Round, TEXT("FFF2A4"), *PulseOrb, FVector(0, 0, 0), FVector(21, 20, 20));
    AddShape(TEXT("PulseStreak"), Round, TEXT("D99E49"), *PulseOrb, FVector(-22, 0, 0), FVector(49, 12, 12));

    const FVector B = RiverlightEquipmentCourt::MeleeTarget;
    const FVector P = RiverlightEquipmentCourt::PulseTarget;
    BladeTarget = AddTarget(TEXT("BladeDummyContact"), B, 47);
    BladeTarget->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
    PulseTarget = NewObject<UBoxComponent>(this, TEXT("PulsePlateContact"));
    AddInstanceComponent(PulseTarget);
    PulseTarget->SetupAttachment(GetRootComponent());
    PulseTarget->SetRelativeLocation(P + FVector(-3, 0, 0));
    PulseTarget->SetBoxExtent(FVector(12, 43, 43));
    PulseTarget->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    PulseTarget->SetCollisionObjectType(ECC_WorldDynamic);
    PulseTarget->SetCollisionResponseToAllChannels(ECR_Ignore);
    PulseTarget->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    PulseTarget->SetGenerateOverlapEvents(false);
    PulseTarget->RegisterComponent();

    const FVector Foot(B.X, B.Y, 0);
    AddShape(TEXT("DummyStand"), Cylinder, TEXT("333B42"), *GetRootComponent(), Foot + FVector(0, 0, 59), FVector(18, 18, 100));
    AddShape(TEXT("DummyBase"), Cylinder, TEXT("635E50"), *GetRootComponent(), Foot + FVector(0, 0, 9), FVector(64, 64, 18));
    AddShape(TEXT("DummyPad"), Round, TEXT("356266"), *GetRootComponent(), B, FVector(90, 94, 94));
    BladeIndicator = AddShape(TEXT("DummyFace"), Round, TEXT("B8C3A7"), *GetRootComponent(), B + FVector(-42, 0, 0), FVector(15, 51, 51));
    AddShape(TEXT("PlateMount"), Cylinder, TEXT("505052"), *GetRootComponent(), P + FVector(0, 0, -60), FVector(18, 18, 79));
    AddShape(TEXT("PlateBase"), Cylinder, TEXT("716144"), *GetRootComponent(), P + FVector(0, 0, -91), FVector(65, 65, 19));
    AddShape(TEXT("PlateBacking"), Cylinder, TEXT("593F2D"), *GetRootComponent(), P, FVector(89, 89, 18), FRotator(90, 0, 0));
    PulseIndicator = AddShape(TEXT("PlateFace"), Cylinder, TEXT("E2AD5F"), *GetRootComponent(), P + FVector(-10, 0, 0), FVector(62, 62, 10), FRotator(90, 0, 0));
    Blade->SetVisibility(false, true);
    Caster->SetVisibility(false, true);
    PulseOrb->SetVisibility(false, true);
}

void ARiverlightEquipmentDrill::BindStudent(ARiverlightDojoFighter& InStudent)
{
    if (Student == &InStudent)
    {
        return;
    }
    if (Student)
    {
        RemoveTickPrerequisiteActor(Student);
    }
    Student = &InStudent;
    AddTickPrerequisiteActor(Student);
    SaveSlot = URiverlightAcademyRecord::GetSlotName();
    const bool bExisting = UGameplayStatics::DoesSaveGameExist(SaveSlot, 0);
    Journal = bExisting ? Cast<URiverlightAcademyRecord>(UGameplayStatics::LoadGameFromSlot(SaveSlot, 0)) : nullptr;
    bCanSave = !bExisting || Journal != nullptr;
    if (!Journal)
    {
        Journal = NewObject<URiverlightAcademyRecord>(this);
    }
    Feedback = bCanSave ? TEXT("Walk to either equipment court to practice.") : TEXT("This training record could not be opened.");
    Record(TEXT("load"), FString::Printf(TEXT("restored=%d readable=%d"), bExisting && bCanSave, bCanSave));
    if (HasClinchLesson())
    {
        LogClinchJournal(TEXT("journal_restored"));
    }
    SetActorTickEnabled(BladeTarget != nullptr);
}

void ARiverlightEquipmentDrill::Equip(ERiverlightKit Requested)
{
    if (!BladeTarget)
    {
        return;
    }
    if (!IsValid(Student) || !Student->AllowsMovement() || bPulseInFlight)
    {
        Record(TEXT("rejected"), FString::Printf(TEXT("kit=%s reason=state"), KitName(Requested)));
        return;
    }
    Kit = Requested;
    Student->SetEquipmentReady(Kit != ERiverlightKit::None);
    Blade->SetVisibility(Kit == ERiverlightKit::Blade, true);
    Caster->SetVisibility(Kit == ERiverlightKit::Pulse, true);
    Feedback = Requested == ERiverlightKit::None ? TEXT("Unarmed practice selected.")
        : Requested == ERiverlightKit::Blade ? TEXT("Blade equipped. Use J beside the teal dummy.")
        : TEXT("Caster equipped. Face the amber plate and press J.");
    Record(TEXT("equip"), FString::Printf(TEXT("kit=%s"), KitName(Kit)));
}

bool ARiverlightEquipmentDrill::AtStation() const
{
    const FVector Center = Kit == ERiverlightKit::Blade ? RiverlightEquipmentCourt::MeleeOrigin : RiverlightEquipmentCourt::PulseOrigin;
    const FVector Offset = Student->GetActorLocation() - Center;
    const double NearEdge = Kit == ERiverlightKit::Blade ? -68 : -51;
    const double FarEdge = Kit == ERiverlightKit::Blade ? 109 : 185;
    return Offset.X >= NearEdge && Offset.X <= FarEdge && FMath::Abs(Offset.Y) <= 106;
}

void ARiverlightEquipmentDrill::Practice()
{
    if (Kit == ERiverlightKit::None || !IsValid(Student))
    {
        return;
    }
    if (!Student->GetCharacterMovement()->IsMovingOnGround() || !Student->AllowsMovement() || bPulseInFlight)
    {
        Feedback = TEXT("Finish the current action on the ground.");
        Record(TEXT("rejected"), FString::Printf(TEXT("kit=%s reason=state"), KitName(Kit)));
        return;
    }
    const FVector Position = Student->GetActorLocation();
    if (!AtStation())
    {
        Feedback = TEXT("Stand near the pale foot marks of this kit's court.");
        Record(TEXT("rejected"), FString::Printf(TEXT("kit=%s reason=station x_cm=%.2f y_cm=%.2f z_cm=%.2f"),
            KitName(Kit), Position.X, Position.Y, Position.Z));
        return;
    }
    const bool bBlade = Kit == ERiverlightKit::Blade;
    if (!Student->BeginEquipmentAction(bBlade, bBlade ? SwingSeconds : 0.52))
    {
        Record(TEXT("rejected"), FString::Printf(TEXT("kit=%s reason=pose"), KitName(Kit)));
        return;
    }
    Record(TEXT("begin"), FString::Printf(TEXT("kit=%s x_cm=%.2f y_cm=%.2f z_cm=%.2f yaw_deg=%.2f"),
        KitName(Kit), Position.X, Position.Y, Position.Z, Student->GetActorRotation().Yaw));
    if (bBlade)
    {
        BladeTime = 0;
        bSwinging = true;
        bBladeResolved = false;
        MoveBlade(BladeTime);
        PreviousGrip = Blade->GetComponentLocation();
        PreviousTip = PreviousGrip + Blade->GetForwardVector() * BladeLength;
        Feedback = TEXT("Training swing.");
    }
    else
    {
        BeginPulse();
    }
}

FVector ARiverlightEquipmentDrill::Hand() const
{
    return Student->GetMesh()->GetBoneLocation(RightHand);
}

FRotator ARiverlightEquipmentDrill::BladeRotation(double Seconds) const
{
    const double Facing = Student->GetActorRotation().Yaw;
    if (!bSwinging)
    {
        return FRotator(-48, Facing + 18, 0);
    }
    const double Progress = FMath::Clamp((Seconds - 0.11) / 0.44, 0.0, 1.0);
    const double Sweep = FMath::InterpEaseInOut(82.0, -84.0, Progress, 1.3f);
    return FRotator(FMath::Lerp(-5.0, -17.0, Progress), Facing + Sweep, 0);
}

void ARiverlightEquipmentDrill::MoveBlade(double Seconds)
{
    Blade->SetWorldLocationAndRotation(Hand(), BladeRotation(Seconds));
}

void ARiverlightEquipmentDrill::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!IsValid(Student))
    {
        SetActorTickEnabled(false);
        return;
    }
    if (Kit == ERiverlightKit::Blade)
    {
        if (bSwinging && Student->IsUsingEquipment())
        {
            TickBlade(DeltaSeconds);
        }
        else if (bSwinging)
        {
            if (!bBladeResolved)
            {
                Miss(TEXT("interrupted"));
            }
            bSwinging = false;
            MoveBlade(0);
            const double Gap = FVector::Dist2D(Student->GetActorLocation(), BladeTarget->GetComponentLocation())
                - Student->GetCapsuleComponent()->GetScaledCapsuleRadius() - BladeTarget->GetScaledSphereRadius();
            Record(TEXT("recover"), FString::Printf(TEXT("kit=blade body_gap_cm=%.2f"), Gap));
        }
        else
        {
            MoveBlade(0);
        }
    }
    else if (Kit == ERiverlightKit::Pulse)
    {
        const FRotator Aim = Student->GetController() ? Student->GetController()->GetControlRotation() : Student->GetActorRotation();
        Caster->SetWorldLocationAndRotation(Hand() + FVector(0, 0, 6), Aim);
        if (bPulseInFlight)
        {
            TickPulse(DeltaSeconds);
        }
    }
}

void ARiverlightEquipmentDrill::TickBlade(double DeltaSeconds)
{
    const double Before = BladeTime;
    BladeTime += DeltaSeconds;
    MoveBlade(BladeTime);
    const FVector Grip = Blade->GetComponentLocation();
    const FVector Tip = Grip + Blade->GetForwardVector() * BladeLength;
    static const bool bTrace = FParse::Param(FCommandLine::Get(), TEXT("RiverlightEquipmentTrace"));
    if (bTrace && BladeTime <= ActiveEnd && FMath::FloorToInt(Before * 30) != FMath::FloorToInt(BladeTime * 30))
    {
        UE_LOG(LogRiverlightEquipment, Display, TEXT("Riverlight blade trace t=%.4f grip=%s tip=%s"),
            BladeTime, *Grip.ToCompactString(), *Tip.ToCompactString());
    }
    if (!bBladeResolved && BladeTime >= ActiveStart && Before <= ActiveEnd)
    {
        const double From = FMath::Max(0.0, (ActiveStart - Before) / DeltaSeconds);
        const double To = FMath::Min(1.0, (ActiveEnd - Before) / DeltaSeconds);
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(RiverlightPracticeBlade), false, Student);
        for (const double Fraction : {0.35, 0.60, 0.85, 1.00})
        {
            const FVector Last = FMath::Lerp(PreviousGrip, PreviousTip, Fraction);
            const FVector Next = FMath::Lerp(Grip, Tip, Fraction);
            FHitResult Hit;
            if (!GetWorld()->SweepSingleByChannel(Hit, FMath::Lerp(Last, Next, From), FMath::Lerp(Last, Next, To),
                FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(8), Query))
            {
                continue;
            }
            bBladeResolved = true;
            if (Hit.GetComponent() == BladeTarget)
            {
                StrikeTarget(FVector::Dist(Grip, Hit.ImpactPoint) / 100, Before + DeltaSeconds * FMath::Lerp(From, To, Hit.Time));
            }
            else
            {
                Miss(TEXT("blocked"));
            }
            break;
        }
    }
    PreviousGrip = Grip;
    PreviousTip = Tip;
    if (BladeTime >= ActiveEnd && !bBladeResolved)
    {
        bBladeResolved = true;
        Miss(TEXT("no_contact"));
    }
}

void ARiverlightEquipmentDrill::BeginPulse()
{
    const FRotator Aim = Student->GetController() ? Student->GetController()->GetControlRotation() : Student->GetActorRotation();
    ShotDirection = Aim.Vector();
    ShotOrigin = Hand() + FVector(0, 0, 6) + ShotDirection * 46;
    PulseTime = 0;
    bPulseInFlight = true;
    PulseOrb->SetWorldLocationAndRotation(ShotOrigin, Aim);
    PulseOrb->SetVisibility(true, true);
    Record(TEXT("launch"), FString::Printf(TEXT("kit=pulse speed_mps=%.2f x_cm=%.2f y_cm=%.2f z_cm=%.2f"),
        PulseSpeedCmS / 100, ShotOrigin.X, ShotOrigin.Y, ShotOrigin.Z));
    Feedback = TEXT("Pulse in flight.");
}

void ARiverlightEquipmentDrill::TickPulse(double DeltaSeconds)
{
    const double NextTime = FMath::Min(PulseTime + DeltaSeconds, PulseRangeCm / PulseSpeedCmS);
    const FVector Next = ShotOrigin + ShotDirection * (NextTime * PulseSpeedCmS);
    const FVector Previous = PulseOrb->GetComponentLocation();
    FHitResult Hit;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(RiverlightPracticePulse), false, Student);
    if (GetWorld()->SweepSingleByChannel(Hit, Previous, Next, FQuat::Identity, ECC_Visibility,
        FCollisionShape::MakeSphere(8), Query))
    {
        const double ContactTime = FMath::Lerp(PulseTime, NextTime, static_cast<double>(Hit.Time));
        if (Hit.GetComponent() == PulseTarget)
        {
            StrikeTarget(ContactTime * PulseSpeedCmS / 100, ContactTime);
        }
        else
        {
            Miss(TEXT("blocked"));
        }
        EndPulse();
        return;
    }
    PulseOrb->SetWorldLocation(Next);
    PulseTime = NextTime;
    if (NextTime * PulseSpeedCmS >= PulseRangeCm - UE_SMALL_NUMBER)
    {
        Miss(TEXT("range"));
        EndPulse();
    }
}

void ARiverlightEquipmentDrill::EndPulse()
{
    bPulseInFlight = false;
    PulseOrb->SetVisibility(false, true);
}

void ARiverlightEquipmentDrill::StrikeTarget(double DistanceMeters, double DurationSeconds)
{
    const bool bBlade = Kit == ERiverlightKit::Blade;
    const TCHAR* Target = bBlade ? TEXT("blade_dummy") : TEXT("pulse_plate");
    const FString KitField = FString::Printf(TEXT("kit=%s"), KitName(Kit));
    Record(TEXT("contact"), FString::Printf(TEXT("%s target=%s distance_m=%.4f duration_s=%.4f"),
        *KitField, Target, DistanceMeters, DurationSeconds));
    UStaticMeshComponent* Indicator = bBlade ? BladeIndicator.Get() : PulseIndicator.Get();
    if (UMaterialInstanceDynamic* Tint = Cast<UMaterialInstanceDynamic>(Indicator->GetMaterial(0)))
    {
        Tint->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.65f, 1.0f, 0.73f));
    }
    if (bBlade ? Journal->bBladeCompleted : Journal->bPulseCompleted)
    {
        Feedback = TEXT("Clean contact. This lesson is already recorded.");
        Record(TEXT("repeat"), KitField);
        return;
    }
    URiverlightAcademyRecord* Updated = DuplicateObject<URiverlightAcademyRecord>(Journal, this);
    Updated->bBladeCompleted = Journal->bBladeCompleted || bBlade;
    Updated->bPulseCompleted = Journal->bPulseCompleted || !bBlade;
    if (!bCanSave || !UGameplayStatics::SaveGameToSlot(Updated, SaveSlot, 0))
    {
        Feedback = TEXT("Clean contact. The training record could not be saved.");
        Record(TEXT("save_failed"), KitField);
        return;
    }
    Journal = Updated;
    Feedback = FString::Printf(TEXT("Lesson recorded   |   %d of 2 complete"), GetCompletionCount());
    Record(TEXT("award"), KitField);
}

bool ARiverlightEquipmentDrill::RecordFormsLesson()
{
    return RecordLessonFlag(&URiverlightAcademyRecord::bFormsCompleted);
}

bool ARiverlightEquipmentDrill::RecordGuidedSparLesson()
{
    if (!Journal || !bCanSave || SaveSlot.IsEmpty())
    {
        return false;
    }
    if (Journal->bGuidedSparCompleted && Journal->bFormsCompleted)
    {
        return true;
    }
    auto* Updated = DuplicateObject<URiverlightAcademyRecord>(Journal, this);
    Updated->bGuidedSparCompleted = true;
    Updated->bFormsCompleted = true;
    if (!UGameplayStatics::SaveGameToSlot(Updated, SaveSlot, 0))
    {
        UE_LOG(LogRiverlightEquipment, Warning, TEXT("[RiverlightGuidedSpar] event=journal_save_failed slot=%s"), *SaveSlot);
        return false;
    }
    Journal = Updated;
    UE_LOG(LogRiverlightEquipment, Display, TEXT("[RiverlightGuidedSpar] event=journal_saved slot=%s forms=1 guided_spar=1"), *SaveSlot);
    return true;
}

bool ARiverlightEquipmentDrill::RecordCounterLesson()
{
    return RecordLessonFlag(&URiverlightAcademyRecord::bCounterCompleted);
}

bool ARiverlightEquipmentDrill::RecordTidegateLesson()
{
    return RecordLessonFlag(&URiverlightAcademyRecord::bTidegateCompleted);
}

bool ARiverlightEquipmentDrill::RecordRisingLesson()
{
    return RecordLessonFlag(&URiverlightAcademyRecord::bRisingLessonCompleted);
}

bool ARiverlightEquipmentDrill::RecordBeamGalleryLesson()
{
    return RecordLessonFlag(&URiverlightAcademyRecord::bBeamGalleryCompleted);
}

bool ARiverlightEquipmentDrill::RecordClinchLesson()
{
    if (HasClinchLesson())
    {
        return true;
    }
    if (!RecordLessonFlag(&URiverlightAcademyRecord::bClinchLessonCompleted))
    {
        return false;
    }
    LogClinchJournal(TEXT("journal_saved"));
    return true;
}

void ARiverlightEquipmentDrill::LogClinchJournal(const TCHAR* Event) const
{
    double Shallow = 0.0;
    double Deep = 0.0;
    const bool bWaterfront = GetWaterfrontReadings(Shallow, Deep);
    UE_LOG(LogRiverlightEquipment, Display,
        TEXT("[RiverlightClinch] event=%s slot=%s clinch=%d courier=%d traverse=%d beam=%d rising=%d tidegate=%d counter=%d waterfront=%d shallow_s=%.6f deep_s=%.6f orbital=%d sky=%d forms=%d equipment_lessons=%d aircraft=%d convoy=%d"),
        Event, *SaveSlot, HasClinchLesson(), HasCoastalCourierLesson(), HasCoastalTraverseLesson(), HasBeamGalleryLesson(),
        HasRisingLesson(), HasTidegateLesson(), HasCounterLesson(), bWaterfront, Shallow, Deep, HasOrbitalIntercept(),
        HasSkyCourtLesson(), HasFormsLesson(), GetCompletionCount(), HasAircraftLesson(), HasConvoyDefenseLesson());
}

bool ARiverlightEquipmentDrill::RecordLessonFlag(bool URiverlightAcademyRecord::* Flag)
{
    if (!Journal || !bCanSave || SaveSlot.IsEmpty())
    {
        return false;
    }
    if (Journal.Get()->*Flag)
    {
        return true;
    }
    auto* Updated = DuplicateObject<URiverlightAcademyRecord>(Journal, this);
    Updated->*Flag = true;
    if (!UGameplayStatics::SaveGameToSlot(Updated, SaveSlot, 0))
    {
        return false;
    }
    Journal = Updated;
    return true;
}

double ARiverlightEquipmentDrill::GetHorizonBeaconHeightMeters() const
{
    const double HeightMeters = Journal ? Journal->HorizonBeaconHeightMeters : 0.0;
    return FMath::IsFinite(HeightMeters) && HeightMeters > 0.0 ? HeightMeters : 0.0;
}

bool ARiverlightEquipmentDrill::GetOrbitalDebrief(double& CrossingClearanceMeters, double& ProtectedRadiusMeters) const
{
    if (!HasOrbitalIntercept() || !IsOrbitalDebriefValid(Journal->OrbitalCrossingClearanceMeters, Journal->OrbitalProtectedRadiusMeters))
    {
        return false;
    }
    CrossingClearanceMeters = Journal->OrbitalCrossingClearanceMeters;
    ProtectedRadiusMeters = Journal->OrbitalProtectedRadiusMeters;
    return true;
}

bool ARiverlightEquipmentDrill::GetLunarJournal(double& RoundTripKm, double& ModelSeconds, bool& bPursuit) const
{
    const bool bValid = Journal && Journal->bLunarSurveyCompleted && FMath::IsFinite(Journal->LunarRoundTripKm)
        && Journal->LunarRoundTripKm > 0.0 && FMath::IsFinite(Journal->LunarModelSeconds) && Journal->LunarModelSeconds > 0.0;
    RoundTripKm = bValid ? Journal->LunarRoundTripKm : 0.0;
    ModelSeconds = bValid ? Journal->LunarModelSeconds : 0.0;
    bPursuit = bValid && Journal->bLunarPursuitCompleted;
    return bValid;
}

bool ARiverlightEquipmentDrill::GetWaterfrontReadings(double& ShallowSeconds, double& DeepSeconds) const
{
    if (!Journal || !FMath::IsFinite(Journal->WaterfrontShallowSeconds) || !FMath::IsFinite(Journal->WaterfrontDeepSeconds)
        || Journal->WaterfrontShallowSeconds <= Journal->WaterfrontDeepSeconds || Journal->WaterfrontDeepSeconds <= 0.0)
    {
        return false;
    }
    ShallowSeconds = Journal->WaterfrontShallowSeconds;
    DeepSeconds = Journal->WaterfrontDeepSeconds;
    return true;
}

bool ARiverlightEquipmentDrill::RecordWaterfrontLesson(double ShallowSeconds, double DeepSeconds)
{
    if (!Journal || !bCanSave || SaveSlot.IsEmpty() || !FMath::IsFinite(ShallowSeconds)
        || !FMath::IsFinite(DeepSeconds) || ShallowSeconds <= DeepSeconds || DeepSeconds <= 0.0)
    {
        return false;
    }
    double ExistingShallow = 0.0;
    double ExistingDeep = 0.0;
    if (GetWaterfrontReadings(ExistingShallow, ExistingDeep))
    {
        return true;
    }
    auto* Updated = DuplicateObject<URiverlightAcademyRecord>(Journal, this);
    Updated->WaterfrontShallowSeconds = ShallowSeconds;
    Updated->WaterfrontDeepSeconds = DeepSeconds;
    if (!UGameplayStatics::SaveGameToSlot(Updated, SaveSlot, 0))
    {
        return false;
    }
    Journal = Updated;
    return true;
}

void ARiverlightEquipmentDrill::Miss(const TCHAR* Reason)
{
    Feedback = TEXT("No target contact. Check your range and alignment.");
    Record(TEXT("miss"), FString::Printf(TEXT("kit=%s reason=%s"), KitName(Kit), Reason));
}

void ARiverlightEquipmentDrill::ResetPractice()
{
    bSwinging = false;
    EndPulse();
    Kit = ERiverlightKit::None;
    if (Student)
    {
        Student->SetEquipmentReady(false);
    }
    Blade->SetVisibility(false, true);
    Caster->SetVisibility(false, true);
    Feedback = TEXT("Practice reset. Recorded lessons stay in your journal.");
    Record(TEXT("reset"), TEXT("kit=none"));
}

int32 ARiverlightEquipmentDrill::GetCompletionCount() const
{
    return Journal ? static_cast<int32>(Journal->bBladeCompleted) + static_cast<int32>(Journal->bPulseCompleted) : 0;
}

bool ARiverlightEquipmentDrill::GetAimPoint(FVector& Point) const
{
    if (Kit != ERiverlightKit::Pulse || !IsValid(Student) || !Student->GetController())
    {
        return false;
    }
    const FVector Direction = bPulseInFlight ? ShotDirection : Student->GetController()->GetControlRotation().Vector();
    const FVector Start = bPulseInFlight ? ShotOrigin : Hand() + FVector(0, 0, 6) + Direction * 46;
    Point = Start + Direction * 325;
    return true;
}

FString ARiverlightEquipmentDrill::ControlsHint() const
{
    if (Kit == ERiverlightKit::Blade)
    {
        return TEXT("Blade  |  Teal court on the left  |  Face its padded dummy");
    }
    if (Kit == ERiverlightKit::Pulse)
    {
        return TEXT("Pulse  |  Amber court on the right  |  Face its plate");
    }
    return TEXT("1  Training blade    2  Pulse caster    J  Use kit    0  Unarmed");
}

void ARiverlightEquipmentDrill::Record(const TCHAR* Event, const FString& Detail) const
{
    UE_LOG(LogRiverlightEquipment, Display, TEXT("Riverlight equipment event=%s profile=%s total=%d blade=%d pulse=%d aircraft=%d %s"),
        Event, *SaveSlot, GetCompletionCount(), Journal && Journal->bBladeCompleted, Journal && Journal->bPulseCompleted, HasAircraftLesson(), *Detail);
}
