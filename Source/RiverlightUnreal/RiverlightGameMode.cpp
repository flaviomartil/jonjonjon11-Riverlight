#include "RiverlightGameMode.h"
#include "RiverlightCourtyardCombo.h"
#include "RiverlightCollegeMorning.h"
#include "RiverlightBeamGallery.h"

#include "RiverlightAircraftRange.h"
#include "RiverlightCounterCourt.h"
#include "RiverlightCounterLesson.h"
#include "RiverlightCircleSpar.h"
#include "RiverlightAcademyShelterRoute.h"
#include "RiverlightClinchLesson.h"
#include "RiverlightRisingLesson.h"
#include "RiverlightTrainingAircraft.h"
#include "RiverlightDojoCourtyard.h"
#include "RiverlightDojoFighter.h"
#include "RiverlightDojoFlight.h"
#include "RiverlightDojoWardrobe.h"
#include "RiverlightJacketCloth.h"
#include "RiverlightKeelguard.h"
#include "RiverlightKineticCourse.h"
#include "RiverlightVRoidAppearance.h"
#include "RiverlightEarthSurveyGame.h"
#include "RiverlightFormsInstructor.h"
#include "RiverlightDojoEquipmentCourt.h"
#include "RiverlightEquipmentDrill.h"
#include "RiverlightReturnTeleport.h"
#include "RiverlightFieldExhibit.h"
#include "RiverlightFlightCourt.h"
#include "RiverlightFlightSurveyor.h"
#include "RiverlightPracticeFord.h"
#include "RiverlightLaunchPursuitScene.h"
#include "RiverlightLiveCourtyard.h"
#include "RiverlightLocalHarbor.h"
#include "RiverlightAcademyView.h"
#include "RiverlightPracticeGate.h"
#include "RiverlightPracticeVerge.h"
#include "RiverlightPressureCourt.h"
#include "RiverlightPressureFront.h"
#include "RiverlightProjectedSlash.h"
#include "RiverlightRuinGate.h"
#include "RiverlightSlashCourse.h"
#include "RiverlightSkyCombat.h"
#include "RiverlightRealmTransit.h"
#include "RiverlightSunbreakMode.h"
#include "RiverlightSkyCourtScene.h"
#include "RiverlightNeonBattleCity.h"
#include "GameFramework/PlayerStart.h"
#include "RiverlightTidegate.h"
#include "RiverlightWaterfrontResident.h"
#include "RiverlightWaterfrontScene.h"
#include "RiverlightWaterCourt.h"
#include "RiverlightWaterStream.h"
#include "RiverlightWaveBench.h"
#include "RiverlightSunlitRuin.h"
#include "RiverlightCyberspace.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"
#include "Animation/AnimInstance.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerInput.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Misc/CommandLine.h"
#include "Misc/DateTime.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "SceneView.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

ARiverlightSurveyor::ARiverlightSurveyor()
{
    GetCapsuleComponent()->InitCapsuleSize(36, 94);
    bUseControllerRotationYaw = false;
    UCharacterMovementComponent* Movement = GetCharacterMovement();
    Movement->bOrientRotationToMovement = true;
    Movement->RotationRate = FRotator(0, 540, 0);
    Movement->MaxWalkSpeed = 420;
    Movement->BrakingDecelerationWalking = 2100;
    Movement->JumpZVelocity = 425;
    Movement->AirControl = 0.28f;

    Boom = CreateDefaultSubobject<USpringArmComponent>(TEXT("Boom"));
    Boom->SetupAttachment(GetRootComponent());
    Boom->TargetArmLength = 422;
    Boom->SocketOffset = FVector(0, 76, 51);
    Boom->bUsePawnControlRotation = true;
    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
    Camera->SetupAttachment(Boom, USpringArmComponent::SocketName);
    Camera->FieldOfView = 72;
    Camera->bLockToHmd = false;

    static ConstructorHelpers::FObjectFinder<USkeletalMesh> Surveyor(
        TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
    static ConstructorHelpers::FClassFinder<UAnimInstance> Locomotion(
        TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed"));
    USkeletalMeshComponent* Body = GetMesh();
    Body->SetSkeletalMesh(Surveyor.Object);
    Body->SetRelativeLocation(FVector(0, 0, -94));
    Body->SetRelativeRotation(FRotator(0, -90, 0));
    Body->SetAnimInstanceClass(Locomotion.Class);
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ARiverlightSurveyor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ARiverlightSurveyor, SharedOutfit);
}

void ARiverlightSurveyor::SetSharedOutfit(int32 Seat, uint8 Style)
{
    using namespace RiverlightCollegeMorning;
    if (HasAuthority() && (Seat == 0 || Seat == 1) && IsValidStyle(Style))
    {
        SharedOutfit = 1 + Seat * StyleCount * StyleCount + Style;
        OnRep_SharedOutfit();
        ForceNetUpdate();
    }
}

uint8 ARiverlightSurveyor::GetSharedStyle() const
{
    using namespace RiverlightCollegeMorning;
    return SharedOutfit ? (SharedOutfit - 1) % (StyleCount * StyleCount) : 0;
}

bool ARiverlightSurveyor::HasSharedOutfitMaterials() const
{
    static const FMaterialParameterInfo Paint(TEXT("Paint Tint"));
    FLinearColor Color;
    for (int32 Slot = 0; Slot < 2; ++Slot)
    {
        const auto* Material = GetMesh()->GetMaterial(Slot);
        if (!Material || !Material->GetVectorParameterValue(Paint, Color))
        {
            return false;
        }
    }
    return true;
}

void ARiverlightSurveyor::OnRep_SharedOutfit()
{
    using namespace RiverlightCollegeMorning;
    if (!SharedOutfit)
    {
        return;
    }
    const int32 Seat = (SharedOutfit - 1) / (StyleCount * StyleCount);
    const uint8 Style = GetSharedStyle();
    for (int32 Slot = 0; Slot < GetMesh()->GetNumMaterials(); ++Slot)
    {
        if (auto* Paint = GetMesh()->CreateDynamicMaterialInstance(Slot))
        {
            const bool bTrim = Slot == 1;
            const FLinearColor Color = OutfitColor(Seat, Style, bTrim);
            Paint->SetVectorParameterValue(TEXT("Paint Tint"), Color);
            if (bTrim)
            {
                static const FMaterialParameterInfo Logo(TEXT("LogoTint"));
                FLinearColor OriginalLogo;
                const auto* BodyAsset = GetMesh()->GetSkeletalMeshAsset();
                const auto* Original = BodyAsset && BodyAsset->GetMaterials().IsValidIndex(Slot)
                    ? BodyAsset->GetMaterials()[Slot].MaterialInterface.Get() : nullptr;
                if (Original && Original->GetVectorParameterValue(Logo, OriginalLogo))
                {
                    Paint->SetVectorParameterValue(Logo.Name, Style >= StyleCount ? Color : OriginalLogo);
                }
            }
        }
    }
}

void ARiverlightSurveyor::BeginPlay()
{
    Super::BeginPlay();
    const FString MapName = GetWorld()->GetMapName();
    if (MapName.EndsWith(TEXT("SunlitRuin")) || MapName.EndsWith(TEXT("QtcFieldStudio")))
    {
        // Keep the original panel textures, normal detail and shared animation rig.
        const FLinearColor Paint[] = {FLinearColor(0.075f, 0.24f, 0.29f), FLinearColor(0.14f, 0.31f, 0.33f)};
        for (int32 Slot = 0; Slot < FMath::Min(GetMesh()->GetNumMaterials(), static_cast<int32>(UE_ARRAY_COUNT(Paint))); ++Slot)
        {
            if (UMaterialInstanceDynamic* Material = GetMesh()->CreateDynamicMaterialInstance(Slot))
            {
                Material->SetVectorParameterValue(TEXT("Paint Tint"), Paint[Slot]);
                Material->SetVectorParameterValue(TEXT("LogoTint"), FLinearColor(0.95f, 0.54f, 0.19f));
            }
        }
    }
    const USkeletalMesh* SkeletonMesh = GetMesh()->GetSkeletalMeshAsset();
    if (SkeletonMesh)
    {
        UE_LOG(LogTemp, Display, TEXT("Riverlight rig mesh=%s bones=%d mesh_height_cm=%.1f capsule_radius_cm=%.1f capsule_halfheight_cm=%.1f anim=%s"),
            *SkeletonMesh->GetName(), SkeletonMesh->GetRefSkeleton().GetNum(), SkeletonMesh->GetBounds().BoxExtent.Z * 2,
            GetCapsuleComponent()->GetUnscaledCapsuleRadius(), GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight(),
            *GetNameSafe(GetMesh()->GetAnimInstance()));
    }
}

namespace
{
constexpr TCHAR SunlitCourtyardOption[] = TEXT("RiverlightSunlitCourtyard");

bool HasExplicitAcademyScenario(const TCHAR* CommandLine)
{
    // These flags select or modify a dedicated Academy route. Diagnostics and
    // journal-slot arguments do not select a scenario.
    const TCHAR* const Selectors[] = {
        TEXT("RiverlightLivingClass"), TEXT("RiverlightHarborIncident"),
        TEXT("RiverlightIronreed"), TEXT("RiverlightCircleSpar"),
        TEXT("RiverlightKineticTraining"), TEXT("RiverlightAcademyRouteDefense"),
        TEXT("RiverlightAcademyLaunchPursuit"), TEXT("RiverlightAcademyFord"),
        TEXT("RiverlightAcademyWater"), TEXT("RiverlightAcademyPressure"),
        TEXT("RiverlightAcademyProjectedSlash"), TEXT("RiverlightAcademyGrounds"),
        TEXT("RiverlightAcademyAscent"), TEXT("RiverlightAcademyInstructor"),
        TEXT("RiverlightAcademyRoster"), TEXT("RiverlightAnyaVroid"),
        TEXT("RiverlightAcademyXR"), TEXT("RiverlightAcademyTrackedHands"),
        TEXT("RiverlightAcademyViewModes"), TEXT("RiverlightAcademyHorizon"),
        TEXT("RiverlightAcademyOrbit"), TEXT("RiverlightAcademyExpedition")
    };
    for (const TCHAR* Selector : Selectors)
    {
        if (FParse::Param(CommandLine, Selector))
        {
            return true;
        }
    }
    return false;
}

void SpawnWaterfrontLesson(UWorld& World, TObjectPtr<ARiverlightWaveBench>& Bench,
    TObjectPtr<ARiverlightWaterfrontResident>& Guide)
{
    Bench = World.SpawnActor<ARiverlightWaveBench>(FVector(-3010, 0, 0), FRotator::ZeroRotator);
    Guide = World.SpawnActor<ARiverlightWaterfrontResident>(FVector(-2160, 140, 100), FRotator(0, -23, 0));
    if (Guide)
    {
        Guide->SetWaterfrontRole(true);
    }
}

const FVector DojoArrival(-430, 0, 100);
const FVector SlashArrival(-240, 505, 100);
const FVector SlashPanelBase(345, 505, 0);
const FVector PressureArrival(-240, -505, 100);
const FVector PressureCourtBase(300, -505, 0);
const FVector WaterArrival(-300, 0, 100);
const FVector WaterCourtBase(-850, 0, 0);
const FRotator WaterFacing(0, 180, 0);
const FVector DojoRivalStart(95, 0, 98);
constexpr double TerraceCounterSeparationCm = 74.0;
constexpr double TerraceCounterJoinRadiusCm = 150.0;
const FVector FordRivalStart(665, 0, 98);
const FRotator DojoRivalFacing(0, 180, 0);
const FVector FormsInstructorPosition(-335, -170, 96.15);
constexpr double WaterfrontBridgeStart = -1115.0;
constexpr double WaterfrontBridgeEnd = -1890.0;
const FVector WaterfrontRunnerPosition(-2290, -430, 100);
const FVector WaterfrontWorkshopPosition(-3780, -40, 0);

bool HasFiledHarborReadings(const ARiverlightEquipmentDrill* Journal)
{
    double Shallow = 0.0, Deep = 0.0;
    return Journal && (Journal->HasTidegateLesson() || Journal->GetWaterfrontReadings(Shallow, Deep));
}

bool HasWalkingFloor(const ACharacter& Character)
{
    const auto* Movement = Character.GetCharacterMovement();
    return Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor();
}

bool IsNearWaterCourt(const APawn* Pawn)
{
    return Pawn && Pawn->GetActorLocation().X <= -155.0 && FMath::Abs(Pawn->GetActorLocation().Y) <= 225.0;
}

void LogSkyTravel(const TCHAR* Event, const FGuid& Trip, const ACharacter& Actor, const FString& Details = FString())
{
    const FVector Position = Actor.GetActorLocation();
    UE_LOG(LogTemp, Display,
        TEXT("Riverlight sky route event=%s trip=%s grounded=1 walkable=1 x_cm=%.2f y_cm=%.2f z_cm=%.2f %s"),
        Event, *Trip.ToString(EGuidFormats::Digits), Position.X, Position.Y, Position.Z, *Details);
}

template<typename TFront, typename TCourt>
AActor* ReleaseProjectedFront(ARiverlightDojoFighter& Fighter, TCourt& Court, const FRiverlightProjectedRelease& Release,
    const FVector& Aim, TFunction<void(const TCHAR*)> OnOutcome)
{
    FActorSpawnParameters Params;
    Params.Owner = &Fighter;
    Params.Instigator = &Fighter;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Front = Fighter.GetWorld()->SpawnActor<TFront>(Release.Origin, FRotator::ZeroRotator, Params);
    if (Front)
    {
        Front->Release(Fighter, Court, Release.AttackId, Release.Origin, Aim, Release.bPowered, MoveTemp(OnOutcome));
    }
    return Front;
}
}

ARiverlightGameMode::ARiverlightGameMode()
{
    DefaultPawnClass = ARiverlightSurveyor::StaticClass();
    PlayerControllerClass = ARiverlightPlayerController::StaticClass();
    HUDClass = ARiverlightHUD::StaticClass();

    static const ConstructorHelpers::FObjectFinder<USoundBase> GuardCue(
        TEXT("/Game/Riverlight/Audio/KineticCourtyard/SW_KineticGuard.SW_KineticGuard"));
    static const ConstructorHelpers::FObjectFinder<USoundBase> LightCue(
        TEXT("/Game/Riverlight/Audio/KineticCourtyard/SW_KineticLight.SW_KineticLight"));
    static const ConstructorHelpers::FObjectFinder<USoundBase> MediumCue(
        TEXT("/Game/Riverlight/Audio/KineticCourtyard/SW_KineticMedium.SW_KineticMedium"));
    static const ConstructorHelpers::FObjectFinder<USoundBase> DownwardCue(
        TEXT("/Game/Riverlight/Audio/KineticCourtyard/SW_KineticDownward.SW_KineticDownward"));
    KineticGuardCue = GuardCue.Object;
    KineticLightCue = LightCue.Object;
    KineticMediumCue = MediumCue.Object;
    KineticDownwardCue = DownwardCue.Object;
}

void ARiverlightGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
    Super::InitGame(MapName, Options, ErrorMessage);
    UWorld& World = *GetWorld();
    if (MapName.EndsWith(TEXT("SkyCourt")))
    {
        DefaultPawnClass = ARiverlightFlightSurveyor::StaticClass();
        if (GetNetMode() == NM_Standalone && UGameplayStatics::ParseOption(Options, TEXT("NeonBattle")) == TEXT("1"))
        {
            FActorSpawnParameters Spawn;
            Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            auto* City = World.SpawnActor<ARiverlightNeonBattleCity>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
            if (City)
            {
                City->BuildCity();
                SkyCombat = World.SpawnActor<ARiverlightSkyCombat>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
                if (SkyCombat)
                {
                    SkyCombat->ConfigureNeonBattle(*City);
                    if (SkyCombat->IsNeonBattle())
                    {
                        return;
                    }
                    SkyCombat->Destroy();
                    SkyCombat = nullptr;
                }
                City->Destroy();
            }
        }
        if (!FGuid::ParseExact(UGameplayStatics::ParseOption(Options, TEXT("SkyVisit")), EGuidFormats::Digits, SkyTrip))
        {
            SkyTrip = FGuid::NewGuid();
        }
        BuildRiverlightSkyCourt(World);
        SkyCombat = World.SpawnActor<ARiverlightSkyCombat>(FVector::ZeroVector, FRotator::ZeroRotator);
        UE_LOG(LogTemp, Display, TEXT("Riverlight map=%s sky_combat=%d"), *MapName, IsValid(SkyCombat));
        return;
    }
    if (MapName.EndsWith(TEXT("AcademyDojo")))
    {
        FGuid::ParseExact(UGameplayStatics::ParseOption(Options, TEXT("SkyReturn")), EGuidFormats::Digits, SkyTrip);
        DefaultPawnClass = ARiverlightDojoFighter::StaticClass();
#if WITH_EDITOR
        const bool bEditorPlay = World.WorldType == EWorldType::PIE;
#else
        constexpr bool bEditorPlay = false;
#endif
        const TCHAR* CommandLine = FCommandLine::Get();
        const bool bSunlitCourtyard = UGameplayStatics::HasOption(Options, SunlitCourtyardOption)
            && !HasExplicitAcademyScenario(CommandLine);
        const bool bCollegeMorning = bSunlitCourtyard && GetNetMode() == NM_Standalone
            && UGameplayStatics::HasOption(Options, RiverlightCollegeMorning::Option);
        const bool bStandaloneLiveCourtyard = World.WorldType == EWorldType::Game
            && (bSunlitCourtyard || FParse::Param(CommandLine, TEXT("RiverlightAcademyLiveCourtyard")));
        UE_LOG(LogTemp, Display, TEXT("Riverlight Academy entry sunlit_option=%d ordinary=%d live_courtyard=%d pie=%d"),
            UGameplayStatics::HasOption(Options, SunlitCourtyardOption), bSunlitCourtyard,
            GetNetMode() == NM_Standalone && (bEditorPlay || bStandaloneLiveCourtyard), bEditorPlay);
        if (GetNetMode() == NM_Standalone && (bEditorPlay || bStandaloneLiveCourtyard))
        {
            const bool bCyberTraining = bSunlitCourtyard && !bCollegeMorning && World.WorldType == EWorldType::Game;
            BuildRiverlightDojoCourtyard(World, false, bCollegeMorning, false, bCyberTraining);
            FRiverlightWaterfrontFightProps WaterfrontFight;
            BuildRiverlightWaterfront(World, &WaterfrontFight, bCyberTraining);
            LiveCourtyard = World.SpawnActor<ARiverlightLiveCourtyard>();
            if (LiveCourtyard)
            {
                LiveCourtyard->SetWaterfrontProps(MoveTemp(WaterfrontFight));
                if (bCyberTraining)
                {
                    LiveCourtyard->EnableOrdinarySoloPractice();
                }
                if (bCollegeMorning)
                {
                    LiveCourtyard->EnableCollegeMorning();
                }
                UE_LOG(LogTemp, Display, TEXT("[RiverlightMorning] event=map_entry map=%s sunlit=%d morning=%d"),
                    *MapName, bSunlitCourtyard, bCollegeMorning);
                if (bSunlitCourtyard)
                {
                    ContactEffect.Prepare(*this, ERiverlightContactScene::Academy);
                    const FTransform JournalTransform = FTransform::Identity;
                    Equipment = World.SpawnActorDeferred<ARiverlightEquipmentDrill>(
                        ARiverlightEquipmentDrill::StaticClass(), JournalTransform);
                    if (Equipment)
                    {
                        Equipment->Tags.Add(TEXT("WaterfrontJournalOnly"));
                        Equipment->FinishSpawning(JournalTransform);
                        SpawnWaterfrontLesson(World, WaterfrontWaveBench, WaterfrontGuide);
                        Tidegate = World.SpawnActor<ARiverlightTidegate>(WaterfrontWorkshopPosition, FRotator::ZeroRotator);
                        if (Tidegate)
                        {
                            Tidegate->SetJournal(Equipment);
                        }
                    }
                }
            }
            return;
        }
        const bool bShelter = GetNetMode() == NM_Standalone
            && FParse::Param(FCommandLine::Get(), TEXT("RiverlightAcademyRouteDefense"));
        const bool bFootworkLane = GetNetMode() == NM_Standalone && FParse::Param(FCommandLine::Get(), TEXT("RiverlightIronreed"));
        bKineticTraining = !bShelter && GetNetMode() == NM_Standalone && FParse::Param(FCommandLine::Get(), TEXT("RiverlightKineticTraining"));
        bEnableTerraceCounter = bKineticTraining
            && FParse::Param(FCommandLine::Get(), TEXT("RiverlightKineticTerraceCounter"))
            && FParse::Param(FCommandLine::Get(), TEXT("RiverlightKineticGuardResponse"));
        bLaunchPursuit = !bShelter && (bKineticTraining || (GetNetMode() == NM_Standalone
            && FParse::Param(FCommandLine::Get(), TEXT("RiverlightAcademyLaunchPursuit"))));
        const bool bFord = !bShelter && !bLaunchPursuit && GetNetMode() == NM_Standalone
            && FParse::Param(FCommandLine::Get(), TEXT("RiverlightAcademyFord"));
        BuildRiverlightDojoCourtyard(World, bFootworkLane);
        BuildRiverlightDojoEquipmentCourt(World);
        RiverlightReturnTeleport::BuildArrivalAnchor(World);
        Equipment = World.SpawnActor<ARiverlightEquipmentDrill>(FVector::ZeroVector, FRotator::ZeroRotator);
        DojoRival = World.SpawnActor<ARiverlightDojoFighter>(bFord ? FordRivalStart : DojoRivalStart, DojoRivalFacing);
        if (DojoRival)
        {
            DojoRival->GetCharacterMovement()->bRunPhysicsWithNoController = true;
        }
        if (bShelter && DojoRival)
        {
            CircleSpar = World.SpawnActor<ARiverlightCircleSpar>();
            ShelterRoute = CircleSpar ? World.SpawnActor<ARiverlightAcademyShelterRoute>() : nullptr;
            if (!ShelterRoute && CircleSpar)
            {
                CircleSpar->Destroy();
                CircleSpar = nullptr;
            }
            UE_LOG(LogTemp, Display, TEXT("Riverlight map=%s shelter_route=%d"), *MapName, IsValid(ShelterRoute));
            return;
        }
        if (bLaunchPursuit && DojoRival)
        {
            if (bKineticTraining)
            {
                AActor* Stage = BuildRiverlightKineticCourse(World);
                if (Stage && FParse::Param(FCommandLine::Get(), TEXT("RiverlightKineticContactFX")))
                {
                    ContactEffect.Prepare(*Stage, ERiverlightContactScene::Rural);
                }
            }
            else
            {
                BuildRiverlightLaunchPursuitScene(World);
            }
            UE_LOG(LogTemp, Display, TEXT("Riverlight map=%s dojo_rival=1 launch_pursuit=1 kinetic_training=%d"), *MapName, bKineticTraining);
            return;
        }
        if (GetNetMode() == NM_Standalone)
        {
            if (DojoRival && FParse::Param(CommandLine, TEXT("RiverlightAcademyWater")))
            {
                WaterCourt = World.SpawnActor<ARiverlightWaterCourt>(WaterCourtBase, WaterFacing);
            }
            if (DojoRival && (WaterCourt || FParse::Param(CommandLine, TEXT("RiverlightAcademyPressure"))))
            {
                PressureCourt = World.SpawnActor<ARiverlightPressureCourt>(PressureCourtBase, FRotator::ZeroRotator);
            }
            if (DojoRival && (WaterCourt || PressureCourt || FParse::Param(CommandLine, TEXT("RiverlightAcademyProjectedSlash"))))
            {
                SlashCourse = World.SpawnActor<ARiverlightSlashCourse>(SlashPanelBase, FRotator::ZeroRotator);
            }
            if (DojoRival && (bFord || FParse::Param(FCommandLine::Get(), TEXT("RiverlightAcademyGrounds"))))
            {
                PracticeGate = World.SpawnActor<ARiverlightPracticeGate>(FVector(-145, 0, 0), FRotator::ZeroRotator);
                PracticeVerge = World.SpawnActor<ARiverlightPracticeVerge>(FVector(5, -72, 0), FRotator::ZeroRotator);
                DojoRival->SetPracticeGate(PracticeGate);
                if (bFord)
                {
                    PracticeFord = World.SpawnActor<ARiverlightPracticeFord>(FVector(325, 0, 0), FRotator::ZeroRotator);
                }
            }
            if (DojoRival && (WaterCourt || SlashCourse || PressureCourt || FParse::Param(CommandLine, TEXT("RiverlightAcademyAscent"))))
            {
                AcademyAscentCombat = World.SpawnActor<ARiverlightSkyCombat>();
                if (AcademyAscentCombat)
                {
                    UE_LOG(LogTemp, Display, TEXT("Riverlight map=%s academy_ascent=1"), *MapName);
                    return;
                }
            }
            if (DojoRival && FParse::Param(FCommandLine::Get(), TEXT("RiverlightCircleSpar")))
            {
                CircleSpar = World.SpawnActor<ARiverlightCircleSpar>();
            }
            if (CircleSpar)
            {
                UE_LOG(LogTemp, Display, TEXT("Riverlight map=%s circle_spar=1"), *MapName);
                return;
            }
            FormsInstructor = World.SpawnActor<ARiverlightFormsInstructor>(FormsInstructorPosition, FRotator(0, 30, 0));
            CounterCourt = World.SpawnActor<ARiverlightCounterCourt>(FVector::ZeroVector, FRotator::ZeroRotator);
            CounterLesson = World.SpawnActor<ARiverlightCounterLesson>(FVector::ZeroVector, FRotator::ZeroRotator);
            if (CounterLesson && FParse::Param(FCommandLine::Get(), TEXT("RiverlightAcademyInstructor")))
            {
                CounterLesson->UseAnyaInstructor();
            }
            RisingLesson = World.SpawnActor<ARiverlightRisingLesson>(FVector::ZeroVector, FRotator::ZeroRotator);
            ClinchLesson = World.SpawnActor<ARiverlightClinchLesson>(FVector::ZeroVector, FRotator::ZeroRotator);
            BuildRiverlightWaterfront(World);
            SpawnWaterfrontLesson(World, WaterfrontWaveBench, WaterfrontGuide);
            Tidegate = World.SpawnActor<ARiverlightTidegate>(WaterfrontWorkshopPosition, FRotator::ZeroRotator);
            if (Tidegate) { Tidegate->SetJournal(Equipment); }
            BeamGallery = World.SpawnActor<ARiverlightBeamGallery>(FVector(-540, -550, 0), FRotator::ZeroRotator);
            if (BeamGallery) { BeamGallery->SetJournal(Equipment); }
            WaterfrontRunner = World.SpawnActor<ARiverlightWaterfrontResident>(WaterfrontRunnerPosition, FRotator(0, 180, 0));
            if (WaterfrontRunner) { WaterfrontRunner->SetWaterfrontRole(false); }
        }
        UE_LOG(LogTemp, Display, TEXT("Riverlight map=%s dojo_rival=%d"), *MapName, IsValid(DojoRival));
        return;
    }
    if (MapName.EndsWith(TEXT("CoastalFlightCourt")))
    {
        DefaultPawnClass = ARiverlightFlightSurveyor::StaticClass();
        BuildRiverlightFlightCourt(World);
        RiverlightReturnTeleport::BuildDepartureAnchor(World);
        TrainingAircraft = World.SpawnActor<ARiverlightTrainingAircraft>(FVector(-4300, 430, 75), FRotator::ZeroRotator);
        AircraftRange = World.SpawnActor<ARiverlightAircraftRange>(FVector::ZeroVector, FRotator::ZeroRotator);
        UE_LOG(LogTemp, Display, TEXT("Riverlight map=%s"), *MapName);
        return;
    }
    BuildRiverlightSunlitRuin(World, RiverlightCyberspace::IsArrival(World));
    Gate = World.SpawnActor<ARiverlightRuinGate>(FVector(450, 0, 0), FRotator::ZeroRotator);
    Exhibit = World.SpawnActor<ARiverlightFieldExhibit>(FVector(635, 0, 227), FRotator::ZeroRotator);
    UE_LOG(LogTemp, Display, TEXT("Riverlight map=%s gate=%d exhibit=%d"), *MapName, IsValid(Gate), IsValid(Exhibit));
}

bool ARiverlightGameMode::StartSunbreakTravel(ARiverlightPlayerController& Player)
{
    if (!SkyCombat || !SkyCombat->IsNeonBattle())
    {
        return false;
    }
    if (!RealmTransit)
    {
        RealmTransit = GetWorld()->SpawnActor<ARiverlightRealmTransit>();
    }
    return RealmTransit && RealmTransit->BeginOutbound(Player, *SkyCombat);
}

void ARiverlightGameMode::RestartPlayer(AController* NewPlayer)
{
    if (SkyCombat && SkyCombat->IsNeonBattle())
    {
        const bool bArrivingFromSunbreak = GetWorld()->URL.HasOption(TEXT("ReturnFromSunbreak"));
        const FVector Start = bArrivingFromSunbreak
            ? ARiverlightNeonBattleCity::SpectrumSpireCenter() + FVector(0, -580, 112)
            : FVector(0, 0, 112);
        const FRotator Facing = bArrivingFromSunbreak ? FRotator(0, 90, 0) : ARiverlightFlightSurveyor::GetNeonLaunchFacing();
        RestartPlayerAtTransform(NewPlayer, FTransform(Facing, Start));
    }
    else if (LiveCourtyard && LiveCourtyard->IsCollegeMorning())
    {
        RestartPlayerAtTransform(NewPlayer, FTransform(FRotator::ZeroRotator, RiverlightCollegeMorning::ResidenceSpawn));
    }
    else
    {
        Super::RestartPlayer(NewPlayer);
    }
    if (NewPlayer && NewPlayer->IsLocalPlayerController() && RiverlightCyberspace::IsArrival(*GetWorld()))
    {
        if (auto* Surveyor = Cast<ARiverlightSurveyor>(NewPlayer->GetPawn()))
        {
            RiverlightCyberspace::FitRobot(*Surveyor, false);
        }
    }
    if (LiveCourtyard)
    {
        if (auto* Fighter = Cast<ARiverlightDojoFighter>(NewPlayer ? NewPlayer->GetPawn() : nullptr))
        {
            LiveCourtyard->BindPlayer(*Fighter);
            if (Equipment)
            {
                Equipment->BindStudent(*Fighter);
                if (LiveCourtyard->IsOrdinarySoloPractice())
                {
                    LiveCourtyard->BuildTideLampService(Equipment);
                }
                LiveCourtyard->SetGuidedSparJournal(*Equipment);
                if (Tidegate && !Tidegate->HasHarborIncident())
                {
                    Tidegate->EnableHarborIncident();
                }
            }
        }
        return;
    }
    if (SkyCombat)
    {
        if (auto* Pilot = Cast<ARiverlightFlightSurveyor>(NewPlayer ? NewPlayer->GetPawn() : nullptr))
        {
            Pilot->UseSparringCamera();
            SkyCombat->BindPilot(*Pilot);
            if (SkyCombat->IsNeonBattle())
            {
                RiverlightCyberspace::FitMeridianPilot(*Pilot);
                if (GetWorld()->URL.HasOption(TEXT("NeonVR")))
                {
                    Pilot->EnableNeonXR(*SkyCombat);
                }
            }
            else
            {
                if (auto* Player = Cast<APlayerController>(NewPlayer))
                {
                    TrackSkyArrival(*Player, true, false);
                }
            }
        }
    }
    if (DojoRival)
    {
        if (auto* Fighter = Cast<ARiverlightDojoFighter>(NewPlayer ? NewPlayer->GetPawn() : nullptr))
        {
            Fighter->SetOpponent(DojoRival, false);
            DojoRival->SetOpponent(Fighter, true);
            if (WaterCourt || SlashCourse || PressureCourt)
            {
                const FVector Start = WaterCourt ? WaterArrival : PressureCourt ? PressureArrival : SlashArrival;
                const FRotator Facing = WaterCourt ? WaterFacing : FRotator::ZeroRotator;
                Fighter->SetActorLocationAndRotation(Start, Facing,
                    false, nullptr, ETeleportType::TeleportPhysics);
                if (auto* Player = Cast<APlayerController>(NewPlayer))
                {
                    Player->SetControlRotation(Facing);
                    Player->ClientSetRotation(Facing);
                }
            }
            if (bLaunchPursuit)
            {
                Fighter->EnableLaunchPursuit();
                DojoRival->EnableLaunchPursuit();
            }
            if (bKineticTraining)
            {
                Fighter->EnableKineticTraversal();
                if (FParse::Param(FCommandLine::Get(), TEXT("RiverlightKineticStyleComparison")))
                {
                    Fighter->EnableKineticStyleComparison();
                }
                Fighter->EnableKineticAirCombat();
                DojoRival->EnableKineticAirCombat();
            }
            if (PracticeGate)
            {
                Fighter->SetPracticeGate(PracticeGate);
                PracticeGate->BindPilot(*Fighter);
            }
            if (PracticeVerge)
            {
                PracticeVerge->BindPilot(*Fighter);
            }
            if (PracticeFord)
            {
                Fighter->SetPracticeFord(PracticeFord);
                PracticeFord->BindPilot(*Fighter);
            }
            DressRiverlightDojoFighter(*Fighter, ERiverlightDojoUniform::Student);
            const bool bAnyaInstructor = CounterLesson && CounterLesson->HasAnyaInstructor();
            const TCHAR* CommandLine = FCommandLine::Get();
            const bool bNamedRoster = CircleSpar && !ShelterRoute && FParse::Param(CommandLine, TEXT("RiverlightAcademyRoster"));
            DressRiverlightDojoFighter(*DojoRival, bAnyaInstructor || bNamedRoster
                ? ERiverlightDojoUniform::AnyaSedge : ERiverlightDojoUniform::Rival);
            RiverlightReturnTeleport::CompleteArrival(*NewPlayer, OptionsString);
            if (bAnyaInstructor && FParse::Param(CommandLine, TEXT("RiverlightAnyaVroid")))
            {
                URiverlightVRoidAppearance::AttachTo(*DojoRival, ERiverlightVRoidCharacter::AnyaSedge);
            }
            const bool bRequestHeadset = FParse::Param(CommandLine, TEXT("RiverlightAcademyXR"));
            const bool bTrackedHands = FParse::Param(CommandLine, TEXT("RiverlightAcademyTrackedHands")) || bRequestHeadset;
            if (bLaunchPursuit && (bTrackedHands || FParse::Param(CommandLine, TEXT("RiverlightAcademyViewModes"))))
            {
                Fighter->EnableAcademyViewModes(bTrackedHands, bRequestHeadset);
            }
            if (auto* Flight = AcademyAscentCombat ? Fighter->GetDojoFlight() : nullptr)
            {
                GetGameInstance()->GetSubsystem<URiverlightEarthJourney>()->RestoreAcademyTraveller(*Fighter);
                AcademyAscentCombat->BindDojoPilot(*Fighter, *Flight);
            }
            if (CircleSpar && !CircleSpar->Bind(*Fighter, *DojoRival, bNamedRoster, IsValid(ShelterRoute)))
            {
                CircleSpar->Destroy();
                CircleSpar = nullptr;
            }
            if (ShelterRoute)
            {
                ARiverlightDojoFighter* const Rivals[] = {DojoRival.Get(), CircleSpar ? CircleSpar->GetSideRival() : nullptr,
                    CircleSpar ? CircleSpar->GetJammerRival() : nullptr};
                if (CircleSpar && ShelterRoute->BindParticipants(*Fighter, MakeArrayView(Rivals)))
                {
                    Fighter->SetFreeTraversal(true);
                }
                else
                {
                    ShelterRoute->Destroy();
                    ShelterRoute = nullptr;
                    if (CircleSpar)
                    {
                        CircleSpar->Destroy();
                        CircleSpar = nullptr;
                    }
                }
            }
            if (Equipment)
            {
                Equipment->BindStudent(*Fighter);
                if (Tidegate && FParse::Param(CommandLine, TEXT("RiverlightHarborIncident"))
                    && FParse::Param(CommandLine, TEXT("RiverlightLivingClass")))
                {
                    Tidegate->EnableHarborIncident();
                }
                GetGameInstance()->GetSubsystem<URiverlightEarthJourney>()->ReportAcademyJournal(
                    *Fighter, *Equipment);
                const FString Slot = URiverlightAcademyRecord::GetSlotName();
                if (URiverlightEarthJourney::IsAcademyExpeditionEnabled(*GetWorld()))
                {
                    double RoundTripKm = 0.0, ModelSeconds = 0.0;
                    bool bPursuit = false;
                    const bool bLunar = Equipment->GetLunarJournal(RoundTripKm, ModelSeconds, bPursuit);
                    const auto* Armor = Fighter->FindComponentByClass<URiverlightKeelguard>();
                    UE_LOG(LogTemp, Display,
                        TEXT("[RiverlightAcademyExpedition] event=academy_journal slot=%s pawn_id=%u health=%d armored=%d worn=%d lunar=%d lunar_pursuit=%d round_trip_km=%.3f model_s=%.3f beacon_height_m=%.3f"),
                        *Slot, Fighter->GetUniqueID(), Fighter->GetHealth(), Armor && Armor->IsShowing(),
                        Armor && Armor->IsWorn(), bLunar, bPursuit, RoundTripKm, ModelSeconds, Equipment->GetHorizonBeaconHeightMeters());
                }
                UE_LOG(LogTemp, Display,
                    TEXT("Riverlight sky route event=journal_profile slot=%s restored=%d forms=%d equipment_lessons=%d aircraft=%d"),
                    *Slot, Equipment->HasSkyCourtLesson(), Equipment->HasFormsLesson(), Equipment->GetCompletionCount(), Equipment->HasAircraftLesson());
                UE_LOG(LogTemp, Display,
                    TEXT("Riverlight orbit route event=journal_profile slot=%s orbital=%d sky=%d forms=%d equipment_lessons=%d aircraft=%d"),
                    *Slot, Equipment->HasOrbitalIntercept(), Equipment->HasSkyCourtLesson(), Equipment->HasFormsLesson(),
                    Equipment->GetCompletionCount(), Equipment->HasAircraftLesson());
                double Shallow = 0.0, Deep = 0.0;
                const bool bWaterfrontRecorded = Equipment->GetWaterfrontReadings(Shallow, Deep);
                UE_LOG(LogTemp, Display,
                    TEXT("Riverlight waterfront event=journal_profile slot=%s waterfront=%d shallow_s=%.6f deep_s=%.6f orbital=%d sky=%d forms=%d equipment_lessons=%d aircraft=%d"),
                    *Slot, bWaterfrontRecorded, Shallow, Deep, Equipment->HasOrbitalIntercept(), Equipment->HasSkyCourtLesson(),
                    Equipment->HasFormsLesson(), Equipment->GetCompletionCount(), Equipment->HasAircraftLesson());
                UE_LOG(LogTemp, Display,
                    TEXT("Riverlight counter event=journal_profile slot=%s counter=%d waterfront=%d shallow_s=%.6f deep_s=%.6f orbital=%d sky=%d forms=%d equipment_lessons=%d aircraft=%d"),
                    *Slot, Equipment->HasCounterLesson(), bWaterfrontRecorded, Shallow, Deep, Equipment->HasOrbitalIntercept(),
                    Equipment->HasSkyCourtLesson(), Equipment->HasFormsLesson(), Equipment->GetCompletionCount(), Equipment->HasAircraftLesson());
                UE_LOG(LogTemp, Display,
                    TEXT("Riverlight tidegate event=journal_profile slot=%s tidegate=%d counter=%d waterfront=%d shallow_s=%.6f deep_s=%.6f orbital=%d sky=%d forms=%d equipment_lessons=%d aircraft=%d"),
                    *Slot, Equipment->HasTidegateLesson(), Equipment->HasCounterLesson(), bWaterfrontRecorded, Shallow, Deep,
                    Equipment->HasOrbitalIntercept(), Equipment->HasSkyCourtLesson(), Equipment->HasFormsLesson(),
                    Equipment->GetCompletionCount(), Equipment->HasAircraftLesson());
                UE_LOG(LogTemp, Display,
                    TEXT("Riverlight rising event=journal_profile slot=%s rising=%d tidegate=%d counter=%d waterfront=%d shallow_s=%.6f deep_s=%.6f orbital=%d sky=%d forms=%d equipment_lessons=%d aircraft=%d convoy=%d"),
                    *Slot, Equipment->HasRisingLesson(), Equipment->HasTidegateLesson(), Equipment->HasCounterLesson(),
                    bWaterfrontRecorded, Shallow, Deep, Equipment->HasOrbitalIntercept(), Equipment->HasSkyCourtLesson(),
                    Equipment->HasFormsLesson(), Equipment->GetCompletionCount(), Equipment->HasAircraftLesson(),
                    Equipment->HasConvoyDefenseLesson());
                UE_LOG(LogTemp, Display,
                    TEXT("Riverlight beam event=journal_profile slot=%s beam=%d rising=%d tidegate=%d counter=%d waterfront=%d shallow_s=%.6f deep_s=%.6f orbital=%d sky=%d forms=%d equipment_lessons=%d aircraft=%d convoy=%d"),
                    *Slot, Equipment->HasBeamGalleryLesson(), Equipment->HasRisingLesson(), Equipment->HasTidegateLesson(),
                    Equipment->HasCounterLesson(), bWaterfrontRecorded, Shallow, Deep, Equipment->HasOrbitalIntercept(),
                    Equipment->HasSkyCourtLesson(), Equipment->HasFormsLesson(), Equipment->GetCompletionCount(),
                    Equipment->HasAircraftLesson(), Equipment->HasConvoyDefenseLesson());
            }
            if (auto* Player = Cast<APlayerController>(NewPlayer); Player && SkyTrip.IsValid())
            {
                TrackSkyArrival(*Player, false, Equipment && Equipment->HasSkyCourtLesson());
            }
            if (FormsInstructor)
            {
                FormsInstructor->BindStudent(*Fighter, Equipment);
            }
            if (CounterLesson)
            {
                CounterLesson->Bind(*Fighter, *DojoRival, Equipment, CounterCourt);
            }
            if (RisingLesson)
            {
                RisingLesson->Bind(*Fighter, *DojoRival, Equipment, CounterCourt);
            }
            if (ClinchLesson)
            {
                ClinchLesson->Bind(*Fighter, *DojoRival, Equipment, CounterCourt);
            }
        }
    }
}

void ARiverlightGameMode::TrackSkyArrival(APlayerController& Player, bool bAtCourt, bool bRestored)
{
    if (!SkyTrip.IsValid() || GetNetMode() != NM_Standalone)
    {
        return;
    }
    FTimerDelegate Arrival;
    Arrival.BindWeakLambda(&Player, [this, &Player, bAtCourt, bRestored, Attempts = 0]() mutable
    {
        if (const auto* Character = Player.GetCharacter(); Character && HasWalkingFloor(*Character))
        {
            LogSkyTravel(bAtCourt ? TEXT("court_arrive") : TEXT("academy_arrive"), SkyTrip, *Character,
                bAtCourt ? FString() : FString::Printf(TEXT("restored=%d"), bRestored));
            GetWorldTimerManager().ClearTimer(SkyArrivalTimer);
        }
        else if (++Attempts >= 40)
        {
            UE_LOG(LogTemp, Warning, TEXT("Riverlight sky route event=arrival_failed site=%s trip=%s"),
                bAtCourt ? TEXT("court") : TEXT("academy"), *SkyTrip.ToString(EGuidFormats::Digits));
            GetWorldTimerManager().ClearTimer(SkyArrivalTimer);
        }
    });
    GetWorldTimerManager().SetTimer(SkyArrivalTimer, Arrival, 0.05f, true);
}

bool ARiverlightGameMode::IsDojoLessonEngaged() const
{
    return (CounterLesson && CounterLesson->IsEngaged()) || (RisingLesson && RisingLesson->IsEngaged()) || IsClinchLessonEngaged();
}

void ARiverlightGameMode::ToggleKineticPartnerGuard(const ARiverlightDojoFighter& Player)
{
    if (!bKineticTraining || !DojoRival || !HasWalkingFloor(Player) || !HasWalkingFloor(*DojoRival))
    {
        return;
    }
    bKineticPartnerGuard = !bKineticPartnerGuard;
    DojoRival->SetGuard(bKineticPartnerGuard);
    UE_LOG(LogTemp, Display, TEXT("Riverlight kinetic course event=partner_guard held=%d"), bKineticPartnerGuard);
}

bool ARiverlightGameMode::IsClinchLessonEngaged() const
{
    return ClinchLesson && ClinchLesson->IsEngaged();
}

void ARiverlightGameMode::OfferTerraceCounter()
{
    if (bEnableTerraceCounter && TerraceCounter == ETerraceCounter::Locked)
    {
        TerraceCounter = ETerraceCounter::Offered;
        UE_LOG(LogTemp, Display, TEXT("Riverlight terrace counter event=offered after=mantle"));
    }
}

bool ARiverlightGameMode::CanJoinTerraceCounter(const ARiverlightDojoFighter& Player) const
{
    const FVector At = Player.GetActorLocation();
    return TerraceCounter == ETerraceCounter::Offered && DojoRival && HasWalkingFloor(Player) && Player.AllowsMovement()
        && FMath::Abs(At.Z - DojoArrival.Z) <= 20.0
        && FVector::DistSquared2D(At, DojoRivalStart) <= FMath::Square(TerraceCounterJoinRadiusCm);
}

const TCHAR* ARiverlightGameMode::GetTerraceCounterPrompt(const ARiverlightDojoFighter& Player) const
{
    if (TerraceCounter != ETerraceCounter::Offered)
    {
        return TEXT("");
    }
    return CanJoinTerraceCounter(Player) ? TEXT("E Join Terrace Counter") : TEXT("Terrace Counter is available at the sparring mat");
}

bool ARiverlightGameMode::TryToggleTerraceCounter(ARiverlightDojoFighter& Player)
{
    if (IsTerraceCounterActive())
    {
        ResetDojo(Player);
        return true;
    }
    if (!CanJoinTerraceCounter(Player))
    {
        return false;
    }

    ContactEffect.Clear(TEXT("reset"));
    Player.ResetDrill(FVector(DojoRivalStart.X - TerraceCounterSeparationCm, DojoRivalStart.Y, DojoArrival.Z),
        FRotator::ZeroRotator);
    DojoRival->ResetDrill(DojoRivalStart, DojoRivalFacing);
    bKineticPartnerGuard = false;
    TerraceCounter = ETerraceCounter::Active;
    UE_LOG(LogTemp, Display, TEXT("Riverlight terrace counter event=joined rival_id=%u separation_cm=%.1f player_hp=%d rival_hp=%d"),
        DojoRival->GetUniqueID(), FVector::Dist2D(Player.GetActorLocation(), DojoRival->GetActorLocation()),
        Player.GetHealth(), DojoRival->GetHealth());
    return true;
}

void ARiverlightGameMode::ResetDojo(ARiverlightDojoFighter& Player)
{
    if (DojoRival)
    {
        const bool bLeftTerraceCounter = IsTerraceCounterActive();
        TerraceCounter = ETerraceCounter::Locked;
        ContactEffect.Clear(TEXT("reset"));
        if (CounterLesson)
        {
            CounterLesson->ResetLesson();
        }
        if (RisingLesson)
        {
            RisingLesson->ResetLesson();
        }
        if (ClinchLesson)
        {
            ClinchLesson->ResetLesson();
        }
        const FVector Start = WaterCourt ? WaterArrival : PressureCourt ? PressureArrival : SlashCourse ? SlashArrival : DojoArrival;
        Player.ResetDrill(Start, WaterCourt ? WaterFacing : FRotator::ZeroRotator);
        DojoRival->ResetDrill(PracticeFord ? FordRivalStart : DojoRivalStart, DojoRivalFacing);
        bKineticPartnerGuard = false;
        if (SlashCourse)
        {
            SlashCourse->ResetCourse();
        }
        if (PressureCourt)
        {
            PressureCourt->ResetCourt();
        }
        if (WaterCourt)
        {
            WaterCourt->ResetCourt();
        }
        if (PracticeGate)
        {
            PracticeGate->ResetGate();
        }
        if (PracticeVerge)
        {
            PracticeVerge->ResetBend();
        }
        if (PracticeFord)
        {
            PracticeFord->ResetFord();
        }
        if (CircleSpar)
        {
            CircleSpar->Reset();
        }
        if (ShelterRoute)
        {
            ShelterRoute->ResetRoute();
            Player.SetFreeTraversal(true);
        }
        if (FormsInstructor)
        {
            FormsInstructor->ResetPractice();
        }
        Player.LogLaunchPursuit(TEXT("reset"));
        if (bLeftTerraceCounter)
        {
            UE_LOG(LogTemp, Display, TEXT("Riverlight terrace counter event=left rival_id=%u"), DojoRival->GetUniqueID());
        }
        UE_LOG(LogTemp, Display, TEXT("Riverlight dojo reset student_hp=%d rival_hp=%d separation_cm=%.1f"),
            Player.GetHealth(), DojoRival->GetHealth(), FVector::Dist2D(Player.GetActorLocation(), DojoRival->GetActorLocation()));
    }
}

void ARiverlightGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    ContactEffect.Clear(TEXT("end_play"));
    Super::EndPlay(EndPlayReason);
}

void ARiverlightGameMode::NotifyDojoContact(ARiverlightDojoFighter& Striker, ARiverlightDojoFighter& Receiver,
    ERiverlightDojoStrike Move, bool bBlocked, const FVector& Point, const FVector& Direction, bool bGroundedSweep)
{
    if (bKineticTraining || ShelterRoute || LiveCourtyard)
    {
        USoundBase* Cue = KineticLightCue.Get();
        if (bBlocked)
        {
            Cue = KineticGuardCue.Get();
        }
        else if (Move == ERiverlightDojoStrike::AirFinisher)
        {
            Cue = KineticDownwardCue.Get();
        }
        else if (Move == ERiverlightDojoStrike::RoundKick || Move == ERiverlightDojoStrike::RisingHand)
        {
            Cue = KineticMediumCue.Get();
        }
        if (Cue)
        {
            UGameplayStatics::PlaySoundAtLocation(&Receiver, Cue, Point, 0.82f);
            UE_LOG(LogTemp, Display, TEXT("Riverlight %s event=contact_cue cue=%s blocked=%d x_cm=%.3f y_cm=%.3f z_cm=%.3f"),
                LiveCourtyard ? TEXT("live courtyard") : (bKineticTraining ? TEXT("kinetic course") : TEXT("shelter route")),
                *Cue->GetName(), bBlocked, Point.X, Point.Y, Point.Z);
        }
    }
    if (bKineticTraining && ContactEffect.IsReady())
    {
        const FRotator StrikeFacing = (Receiver.GetActorLocation() - Striker.GetActorLocation()).GetSafeNormal2D().Rotation();
        FVector VisiblePoint = Point;
        if (const APlayerController* Viewer = GetWorld()->GetFirstPlayerController())
        {
            FVector Eye;
            FRotator ViewRotation;
            Viewer->GetPlayerViewPoint(Eye, ViewRotation);
            // Keep the sparks just in front of the touching limbs from the gameplay camera.
            VisiblePoint += (Eye - Point).GetSafeNormal() * 34.0;
        }
        // The rural fixture retains its original camera bias and facing.
        ContactEffect.Play(VisiblePoint, StrikeFacing.Vector(), bBlocked, Striker.GetUniqueID(), Receiver.GetUniqueID(), Point);
    }
    else if (bGroundedSweep && LiveCourtyard && ContactEffect.IsReady())
    {
        const auto* Controller = GetWorld()->GetFirstPlayerController();
        const APawn* Player = Controller ? Controller->GetPawn() : nullptr;
        if (Player == &Striker || Player == &Receiver)
        {
            ContactEffect.Play(Point, Direction, bBlocked, Striker.GetUniqueID(), Receiver.GetUniqueID(), Point);
        }
    }
    if (FormsInstructor)
    {
        FormsInstructor->ObserveContact(Striker, Receiver, Move, bBlocked);
    }
    if (CounterLesson)
    {
        CounterLesson->ObserveContact(Striker, Receiver, Move, bBlocked);
    }
    if (RisingLesson)
    {
        RisingLesson->ObserveContact(Striker, Receiver, Move, bBlocked);
    }
}

void ARiverlightGameMode::NotifyDojoRecovered(ARiverlightDojoFighter& Fighter)
{
    if (CounterLesson)
    {
        CounterLesson->ObserveRecovery(Fighter);
    }
    if (RisingLesson)
    {
        RisingLesson->ObserveRecovery(Fighter);
    }
    if (FormsInstructor)
    {
        FormsInstructor->ObserveRecovery(Fighter);
    }
}

DECLARE_DELEGATE_TwoParams(FRiverlightSimulatedHandAction, bool, bool);

void ARiverlightPlayerController::SetupInputComponent()
{
    Super::SetupInputComponent();
    PlayerInput->SetMouseSensitivity(1.0f);
    InputComponent->BindAxis(TEXT("Forward"), this, &ThisClass::MoveForward);
    InputComponent->BindAxis(TEXT("Right"), this, &ThisClass::MoveRight);
    InputComponent->BindAxis(TEXT("MouseX"), this, &ThisClass::MouseX);
    InputComponent->BindAxis(TEXT("MouseY"), this, &ThisClass::MouseY);
    InputComponent->BindAxis(TEXT("LookX"), this, &ThisClass::StickX);
    InputComponent->BindAxis(TEXT("LookY"), this, &ThisClass::StickY);
    InputComponent->BindAction(TEXT("Focus"), IE_Pressed, this, &ThisClass::BeginFocus);
    InputComponent->BindAction(TEXT("Focus"), IE_Released, this, &ThisClass::ReleaseFocus);
    InputComponent->BindAction(TEXT("Cancel"), IE_Pressed, this, &ThisClass::CancelFocus);
    InputComponent->BindAction(TEXT("Cancel"), IE_Released, this, &ThisClass::FinishGuard);
    InputComponent->BindAction(TEXT("Reset"), IE_Pressed, this, &ThisClass::ResetEncounter);
    InputComponent->BindAction(TEXT("ChargeIn"), IE_Pressed, this, &ThisClass::ChargeIn);
    InputComponent->BindAction(TEXT("ChargeOut"), IE_Pressed, this, &ThisClass::ChargeOut);
    InputComponent->BindAction(TEXT("Jump"), IE_Pressed, this, &ThisClass::StartJump);
    InputComponent->BindAction(TEXT("Jump"), IE_Released, this, &ThisClass::StopJump);
    InputComponent->BindAction(TEXT("ProfileFrames"), IE_Pressed, this, &ThisClass::ToggleFrameCapture);
    InputComponent->BindAction(TEXT("DojoJab"), IE_Pressed, this, &ThisClass::DojoJab);
    InputComponent->BindAction(TEXT("DojoJab"), IE_Released, this, &ThisClass::ReleaseDojoJab);
    InputComponent->BindAction(TEXT("GalleryShutter"), IE_Pressed, this, &ThisClass::ToggleGalleryShutter);
    InputComponent->BindAction(TEXT("AcademyProjectedSlash"), IE_Pressed, this, &ThisClass::BeginProjectedSlash);
    InputComponent->BindAction(TEXT("AcademyProjectedPressure"), IE_Pressed, this, &ThisClass::BeginProjectedPressure);
    InputComponent->BindAction(TEXT("AcademyProjectedWater"), IE_Pressed, this, &ThisClass::BeginProjectedWater);
    InputComponent->BindAction(TEXT("DojoKick"), IE_Pressed, this, &ThisClass::DojoKick);
    InputComponent->BindKey(EKeys::Four, IE_Pressed, this, &ThisClass::DojoCourtyardStrike);
    InputComponent->BindKey(EKeys::Five, IE_Pressed, this, &ThisClass::DojoCourtyardStrike);
    InputComponent->BindKey(EKeys::Six, IE_Pressed, this, &ThisClass::DojoCourtyardStrike);
    InputComponent->BindKey(EKeys::Seven, IE_Pressed, this, &ThisClass::DojoCourtyardStrike);
    InputComponent->BindKey(EKeys::Eight, IE_Pressed, this, &ThisClass::DojoCourtyardStrike);
    InputComponent->BindAction(TEXT("SwitchDojoTarget"), IE_Pressed, this, &ThisClass::SwitchDojoTarget);
    InputComponent->BindAction(TEXT("DojoRisingLesson"), IE_Pressed, this, &ThisClass::StartRisingLesson);
    InputComponent->BindAction(TEXT("DojoRisingStrike"), IE_Pressed, this, &ThisClass::DojoRisingStrike);
    InputComponent->BindAction(TEXT("DojoClinchLesson"), IE_Pressed, this, &ThisClass::StartClinchLesson);
    InputComponent->BindAction(TEXT("DojoClinchAction"), IE_Pressed, this, &ThisClass::DojoClinchAction);
    InputComponent->BindAction(TEXT("DojoCrouch"), IE_Pressed, this, &ThisClass::BeginDojoCrouch);
    InputComponent->BindAction(TEXT("DojoCrouch"), IE_Released, this, &ThisClass::ReleaseDojoCrouch);
    InputComponent->BindAction(TEXT("CounterSlipLeft"), IE_Pressed, this, &ThisClass::CounterSlipLeft);
    InputComponent->BindAction(TEXT("CounterSlipRight"), IE_Pressed, this, &ThisClass::CounterSlipRight);
    InputComponent->BindAction(TEXT("DojoFormsLesson"), IE_Pressed, this, &ThisClass::TalkToFormsInstructor);
    InputComponent->BindAction(TEXT("EquipBlade"), IE_Pressed, this, &ThisClass::EquipBlade);
    InputComponent->BindAction(TEXT("EquipPulse"), IE_Pressed, this, &ThisClass::EquipPulse);
    InputComponent->BindAction(TEXT("EquipPulse"), IE_Released, this, &ThisClass::ReleaseNeonChiInput);
    InputComponent->BindAction(TEXT("ClearEquipment"), IE_Pressed, this, &ThisClass::ClearEquipment);
    InputComponent->BindAction(TEXT("TravelBetweenMaps"), IE_Pressed, this, &ThisClass::TravelBetweenMaps);
    InputComponent->BindKey(EKeys::F7, IE_Pressed, this, &ThisClass::HostLocalHarbor);
    InputComponent->BindKey(EKeys::F8, IE_Pressed, this, &ThisClass::JoinLocalHarbor);
    InputComponent->BindKey(EKeys::F6, IE_Pressed, this, &ThisClass::VisitFieldGallery);
    InputComponent->BindKey(EKeys::F4, IE_Pressed, this, &ThisClass::VisitCollegeMorning);
    InputComponent->BindAction(TEXT("TravelFlightCourt"), IE_Pressed, this, &ThisClass::TravelFlightCourt);
    InputComponent->BindAction(TEXT("AcademyViewCycle"), IE_Pressed, this, &ThisClass::CycleAcademyView);
    InputComponent->BindAction(TEXT("AcademyViewCycle"), IE_Released, this, &ThisClass::ReleaseNeonChiInput);
    InputComponent->BindAction(TEXT("AcademyTrackedStep"), IE_Pressed, this, &ThisClass::StepIntoTrackedHandRange);
    InputComponent->BindAction(TEXT("AcademyTrackedStep"), IE_Released, this, &ThisClass::ReleaseTrackedPrimary);
    InputComponent->BindAction<FRiverlightSimulatedHandAction>(
        TEXT("AcademySimulatedLeft"), IE_Pressed, this, &ThisClass::SetSimulatedHand, false, true);
    InputComponent->BindAction<FRiverlightSimulatedHandAction>(
        TEXT("AcademySimulatedLeft"), IE_Released, this, &ThisClass::SetSimulatedHand, false, false);
    InputComponent->BindAction<FRiverlightSimulatedHandAction>(
        TEXT("AcademySimulatedRight"), IE_Pressed, this, &ThisClass::SetSimulatedHand, true, true);
    InputComponent->BindAction<FRiverlightSimulatedHandAction>(
        TEXT("AcademySimulatedRight"), IE_Released, this, &ThisClass::SetSimulatedHand, true, false);
    InputComponent->BindAction(TEXT("TravelWatch"), IE_Pressed, this, &ThisClass::TravelCoastalWatch);
    InputComponent->BindAction(TEXT("TravelSkyCourt"), IE_Pressed, this, &ThisClass::TravelSkyCourt);
    InputComponent->BindAction(TEXT("SkyPressure"), IE_Pressed, this, &ThisClass::ToggleSkyPressure);
    InputComponent->BindAction(TEXT("BoardAircraft"), IE_Pressed, this, &ThisClass::BoardOrExitAircraft);
    InputComponent->BindAction(TEXT("FlightToggle"), IE_Pressed, this, &ThisClass::ToggleFlight);
    if (GetWorld() && GetWorld()->URL.HasOption(TEXT("NeonBattle")))
    {
        InputComponent->BindKey(EKeys::Enter, IE_Pressed, this, &ThisClass::ToggleJumpLab);
        InputComponent->BindKey(EKeys::Gamepad_LeftShoulder, IE_Pressed, this, &ThisClass::BeginFlightDescent);
        InputComponent->BindKey(EKeys::Gamepad_LeftShoulder, IE_Released, this, &ThisClass::EndFlightDescent);
        InputComponent->BindKey(EKeys::Gamepad_LeftTrigger, IE_Pressed, this, &ThisClass::BeginFlightBoost);
        InputComponent->BindKey(EKeys::Gamepad_LeftTrigger, IE_Released, this, &ThisClass::EndFlightBoost);
        InputComponent->BindKey(EKeys::Gamepad_DPad_Down, IE_Pressed, this, &ThisClass::DojoClinchAction);
        if (GetWorld()->URL.HasOption(TEXT("NeonVR")))
        {
            InputComponent->BindKey(EKeys::ValveIndex_Right_A_Click, IE_Pressed, this, &ThisClass::StepIntoTrackedHandRange);
            InputComponent->BindKey(EKeys::ValveIndex_Right_A_Click, IE_Released, this, &ThisClass::ReleaseTrackedPrimary);
            InputComponent->BindKey(EKeys::ValveIndex_Right_Thumbstick_Click, IE_Pressed, this, &ThisClass::StepIntoTrackedHandRange);
            InputComponent->BindKey(EKeys::ValveIndex_Right_B_Click, IE_Pressed, this, &ThisClass::ResetEncounter);
            InputComponent->BindKey(EKeys::ValveIndex_Left_A_Click, IE_Pressed, this, &ThisClass::CancelFocus);
            InputComponent->BindKey(EKeys::ValveIndex_Left_A_Click, IE_Released, this, &ThisClass::FinishGuard);
        }
    }
    InputComponent->BindAction(TEXT("FlightDescent"), IE_Pressed, this, &ThisClass::BeginFlightDescent);
    InputComponent->BindAction(TEXT("FlightDescent"), IE_Released, this, &ThisClass::EndFlightDescent);
    InputComponent->BindAction(TEXT("FlightBoost"), IE_Pressed, this, &ThisClass::BeginFlightBoost);
    InputComponent->BindAction(TEXT("FlightBoost"), IE_Released, this, &ThisClass::EndFlightBoost);
    InputComponent->BindAction(TEXT("FlightBrake"), IE_Pressed, this, &ThisClass::BeginFlightBrake);
    InputComponent->BindAction(TEXT("FlightBrake"), IE_Released, this, &ThisClass::EndFlightBrake);
}

void ARiverlightPlayerController::FlushPressedKeys()
{
    if (const auto* World = GetWorld())
    {
        if (const auto* Mode = World->GetAuthGameMode<ARiverlightGameMode>(); Mode && Mode->GetBeamGallery())
        {
            Mode->GetBeamGallery()->ReleaseBeam(*this, TEXT("focus_lost"));
        }
    }
    if (bFocusing)
    {
        CancelFocus();
    }
    auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn());
    if (Fighter)
    {
        Fighter->ClearKineticGuardResponse(TEXT("focus_lost"));
        Fighter->ClearStandardDefenseInput();
    }
    FinishGuard();
    if (auto* Combat = GetSkyCombat(); Combat && Combat->IsNeonBattle())
    {
        Combat->CancelNeonGrab();
        Combat->CancelNeonChi();
    }
    NeonChiInputKey = FKey();
    if (auto* Aircraft = Cast<ARiverlightTrainingAircraft>(GetPawn()))
    {
        Aircraft->ClearFlightInput();
    }
    if (auto* Pilot = Cast<ARiverlightFlightSurveyor>(GetPawn()))
    {
        Pilot->ClearFlightInput();
    }
    if (auto* Flight = GetAcademyFlight())
    {
        Flight->ClearInput();
    }
    if (Fighter)
    {
        Fighter->CancelProjectedAttackWindup(TEXT("focus_lost"));
        Fighter->ClearDojoMovement();
        if (Fighter->GetCharacterMovement()->IsCrouching())
        {
            Fighter->SetDojoCrouch(false);
        }
    }
    if (auto* View = GetAcademyView())
    {
        View->ResetSimulatedInput();
    }
    Super::FlushPressedKeys();
}

void ARiverlightPlayerController::BuildInputStack(TArray<UInputComponent*>& InputStack)
{
    Super::BuildInputStack(InputStack);
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    const auto* Transit = Mode ? Mode->GetRealmTransit() : nullptr;
    if (Transit && Transit->IsInFlight())
    {
        InputStack.Reset();
    }
    else if (Transit && GetPawn() && GetPawn()->IsA<ARiverlightSunbreakPilot>())
    {
        InputStack.Remove(InputComponent);
    }
}

void ARiverlightPlayerController::PlayerTick(float DeltaTime)
{
    if (bFocusing)
    {
        const ULocalPlayer* Local = GetLocalPlayer();
        const FViewport* Viewport = Local && Local->ViewportClient ? Local->ViewportClient->Viewport : nullptr;
        if (!Viewport || Viewport->GetSizeXY() != FocusViewportSize)
        {
            CancelFocus();
        }
    }
    Super::PlayerTick(DeltaTime);
    if (JumpLab.bEnabled) { UpdateJumpLab(); }
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    const auto* Transit = Mode ? Mode->GetRealmTransit() : nullptr;
    if (Transit && (Transit->IsInFlight() || (GetPawn() && GetPawn()->IsA<ARiverlightSunbreakPilot>())))
    {
        return;
    }
    ObserveWaterfrontWalk();
    if (Mode && Mode->GetShelterRoute())
    {
        const bool bPressure = Mode->GetShelterRoute()->WantsPressure();
        if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()))
        {
            Fighter->SetFreeTraversal(!bPressure);
        }
        if (auto* Circle = Mode->GetCircleSpar())
        {
            Circle->SetPressureActive(bPressure);
        }
        if (!bPressure)
        {
            return;
        }
    }
    UpdateCircleSparView(DeltaTime);
}

void ARiverlightPlayerController::UpdateCircleSparView(float DeltaTime)
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    const auto* Spar = Mode ? Mode->GetCircleSpar() : nullptr;
    const auto* Target = Spar ? Spar->GetSelectedRival() : nullptr;
    const auto* Student = Cast<ARiverlightDojoFighter>(GetCharacter());
    if (!Student || !Target)
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    const FVector Bearing = Target->GetActorLocation() - Student->GetActorLocation();
    if (Bearing.SizeSquared2D() < FMath::Square(42.0))
    {
        return;
    }
    FRotator View = GetControlRotation();
    const double Error = FMath::FindDeltaAngleDegrees(View.Yaw, Bearing.Rotation().Yaw);
    if (Now >= CircleCameraHoldUntil)
    {
        const double Step = FMath::Clamp(Error * FMath::Clamp(10.0 * DeltaTime, 0.0, 1.0),
            -180.0 * DeltaTime, 180.0 * DeltaTime);
        View.Yaw = FRotator::NormalizeAxis(View.Yaw + Step);
        SetControlRotation(View);
    }
    if (Now >= NextCircleViewSample && (Student->GetVelocity().SizeSquared2D() > FMath::Square(18.0)
        || FMath::Abs(Error) > 1.0))
    {
        NextCircleViewSample = Now + 0.12;
        const FVector Position = Student->GetActorLocation();
        const FVector TargetPosition = Target->GetActorLocation();
        FVector CameraPosition;
        FRotator CameraRotation;
        GetPlayerViewPoint(CameraPosition, CameraRotation);
        UE_LOG(LogTemp, Display, TEXT("[RiverlightCircleSpar] event=sample target_id=%s player_x_cm=%.3f player_y_cm=%.3f ")
            TEXT("target_x_cm=%.3f target_y_cm=%.3f actor_yaw_deg=%.3f view_yaw_deg=%.3f camera_yaw_deg=%.3f ")
            TEXT("camera_distance_cm=%.3f grounded=%d speed_cm_s=%.3f"),
            *Target->GetGroundSparId().ToString(), Position.X, Position.Y, TargetPosition.X, TargetPosition.Y,
            Student->GetActorRotation().Yaw, View.Yaw, CameraRotation.Yaw, FVector::Dist(CameraPosition, Position),
            HasWalkingFloor(*Student), Student->GetVelocity().Size2D());
    }
}

void ARiverlightPlayerController::ObserveWaterfrontWalk()
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    auto* Student = Cast<ARiverlightDojoFighter>(GetCharacter());
    if (!Mode || !Mode->HasWaterfront() || !Student || !IsLocalController())
    {
        return;
    }
    if (!WaterfrontWalk.IsValid())
    {
        WaterfrontWalk = FGuid::NewGuid();
    }
    const FVector Position = Student->GetActorLocation();
    const int32 Zone = Position.X >= WaterfrontBridgeStart ? 0 : Position.X > WaterfrontBridgeEnd ? 1 : 2;
    Student->SetFreeTraversal(Zone != 0);
    const double Now = GetWorld()->GetTimeSeconds();
    const bool bChangedZone = Zone != LastWaterfrontZone;
    if (!bChangedZone && (Zone == 0 || Now < NextWaterfrontSample))
    {
        return;
    }
    LastWaterfrontZone = Zone;
    NextWaterfrontSample = Now + 0.20;
    const auto* Movement = Student->GetCharacterMovement();
    const TCHAR* Zones[] = {TEXT("academy"), TEXT("bridge"), TEXT("waterfront")};
    UE_LOG(LogTemp, Display,
        TEXT("Riverlight waterfront event=%s trace=%s pawn=%s zone=%s x_cm=%.3f y_cm=%.3f z_cm=%.3f floor_z_cm=%.3f grounded=%d walkable=%d speed_cm_s=%.3f yaw_deg=%.3f body_yaw_deg=%.3f move_facing_dot=%.3f"),
        bChangedZone ? TEXT("zone_enter") : TEXT("walk_sample"), *WaterfrontWalk.ToString(EGuidFormats::Digits),
        *Student->GetName(), Zones[Zone], Position.X, Position.Y, Position.Z, Movement->CurrentFloor.HitResult.ImpactPoint.Z,
        Movement->IsMovingOnGround(), Movement->CurrentFloor.IsWalkableFloor(), Student->GetVelocity().Size2D(), GetControlRotation().Yaw,
        Student->GetActorRotation().Yaw, FVector::DotProduct(Student->GetActorForwardVector(), Student->GetVelocity().GetSafeNormal2D()));
}

void ARiverlightPlayerController::MoveForward(float Value)
{
    if (IsStandingAcademyXR())
    {
        return;
    }
    if (auto* Aircraft = Cast<ARiverlightTrainingAircraft>(GetPawn()))
    {
        Aircraft->SetForward(Value);
        return;
    }
    if (auto* Pilot = Cast<ARiverlightFlightSurveyor>(GetPawn()))
    {
        Pilot->FlightAxisForward(Value);
        return;
    }
    if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()))
    {
        if (auto* Flight = Fighter->GetDojoFlight(); Flight && Flight->IsInFlight())
        {
            Flight->SetForward(Value);
        }
        else
        {
            Fighter->SubmitDojoForward(Value);
        }
    }
    else if (!bFocusing && GetPawn() && Value != 0)
    {
        GetPawn()->AddMovementInput(FRotator(0, GetControlRotation().Yaw, 0).Vector(), Value);
    }
}

void ARiverlightPlayerController::MoveRight(float Value)
{
    if (IsStandingAcademyXR())
    {
        return;
    }
    if (auto* Aircraft = Cast<ARiverlightTrainingAircraft>(GetPawn()))
    {
        Aircraft->SetSteer(Value);
        return;
    }
    if (auto* Pilot = Cast<ARiverlightFlightSurveyor>(GetPawn()))
    {
        Pilot->FlightAxisRight(Value);
        return;
    }
    if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()))
    {
        if (auto* Flight = Fighter->GetDojoFlight(); Flight && Flight->IsInFlight())
        {
            Flight->SetRight(Value);
        }
        else
        {
            Fighter->SubmitDojoRight(Value);
        }
    }
    else if (!bFocusing && GetPawn() && Value != 0)
    {
        GetPawn()->AddMovementInput(FRotator(0, GetControlRotation().Yaw + 90, 0).Vector(), Value);
    }
}

void ARiverlightPlayerController::MouseX(float Value)
{
    if (auto* View = GetAcademyView(); View && View->ApplySimulatedLook(Value * 0.17f, 0.f))
    {
        return;
    }
    if (bFocusing)
    {
        Pointer.X = FMath::Clamp(Pointer.X + Value * 1.35, FocusRect.Min.X + 2.0, FocusRect.Max.X - 2.0);
    }
    else
    {
        if (!FMath::IsNearlyZero(Value))
        {
            CircleCameraHoldUntil = GetWorld()->GetTimeSeconds() + 0.8;
        }
        AddYawInput(Value * 0.13f);
    }
}

void ARiverlightPlayerController::MouseY(float Value)
{
    if (auto* View = GetAcademyView(); View && View->ApplySimulatedLook(0.f, Value * 0.15f))
    {
        return;
    }
    if (bFocusing)
    {
        Pointer.Y = FMath::Clamp(Pointer.Y - Value * 1.35, FocusRect.Min.Y + 2.0, FocusRect.Max.Y - 2.0);
    }
    else
    {
        AddPitchInput(Value * 0.12f);
    }
}

void ARiverlightPlayerController::StickX(float Value)
{
    const float Time = GetWorld()->GetDeltaSeconds();
    if (auto* View = GetAcademyView(); View && View->ApplySimulatedLook(Value * Time * 125.f, 0.f))
    {
        return;
    }
    if (bFocusing)
    {
        MouseX(Value * Time * 520);
    }
    else
    {
        AddYawInput(Value * Time * 125);
    }
}

void ARiverlightPlayerController::StickY(float Value)
{
    const float Time = GetWorld()->GetDeltaSeconds();
    if (auto* View = GetAcademyView(); View && View->ApplySimulatedLook(0.f, Value * Time * 88.f))
    {
        return;
    }
    if (bFocusing)
    {
        MouseY(Value * Time * 520);
    }
    else
    {
        AddPitchInput(Value * Time * 88);
    }
}

bool ARiverlightPlayerController::IsJumpLabAvailable() const
{
    const auto* Pilot = Cast<ARiverlightFlightSurveyor>(GetPawn());
    const auto* Combat = GetSkyCombat();
    return Pilot && !Pilot->IsNeonXRActive() && Combat && Combat->IsNeonBattle()
        && ARiverlightNeonBattleCity::CurrentExchangeArrivalBounds().IsInsideOrOn(Pilot->GetActorLocation())
        && Combat->GetNeonHostileCount() == 0 && Combat->GetPilotHealth() > 0;
}

void ARiverlightPlayerController::ToggleJumpLab()
{
    if (JumpLab.bEnabled) { JumpLab = FJumpLab{}; }
    else if (IsJumpLabAvailable()) { JumpLab.bEnabled = true; }
}

void ARiverlightPlayerController::UpdateJumpLab()
{
    if (!IsJumpLabAvailable())
    {
        JumpLab = FJumpLab{};
        return;
    }
    if (JumpLab.StartedAt < 0.0) { return; }

    const auto* Pilot = CastChecked<ARiverlightFlightSurveyor>(GetPawn());
    const auto* Movement = Pilot->GetCharacterMovement();
    const double Elapsed = GetWorld()->GetTimeSeconds() - JumpLab.StartedAt;
    if (Elapsed <= 0.0) { return; }
    const bool bOrdinaryJump = !Pilot->IsInFlight() && !Pilot->IsNeonVaulting()
        && !Pilot->IsNeonWallRunning() && !Pilot->IsNeonLedgeTraversing()
        && !Pilot->IsNeonPursuing() && !Pilot->IsNeonBattleLaunched();
    const FVector OffsetM = (Pilot->GetActorLocation() - JumpLab.Origin) * .01;
    if (bOrdinaryJump && Movement->IsFalling())
    {
        JumpLab.PeakM = FMath::Max(JumpLab.PeakM, OffsetM.Z);
        JumpLab.InAir = FString::Printf(TEXT("In air     %.2f m up    %.2f m across    %.2f s"),
            OffsetM.Z, OffsetM.Size2D(), Elapsed);
        return;
    }
    if (bOrdinaryJump && Movement->IsMovingOnGround() && JumpLab.PeakM > 0.0)
    {
        JumpLab.Previous = MoveTemp(JumpLab.Latest);
        JumpLab.Latest = FString::Printf(TEXT("%.2f m peak    %.2f m across    %.2f s"),
            JumpLab.PeakM, OffsetM.Size2D(), Elapsed);
        UE_LOG(LogTemp, Display, TEXT("Riverlight jump lab landed peak_m=%.3f range_m=%.3f air_s=%.3f"),
            JumpLab.PeakM, OffsetM.Size2D(), Elapsed);
    }
    JumpLab.StartedAt = -1.0;
    JumpLab.InAir.Reset();
}

void ARiverlightPlayerController::AppendJumpLabLines(TArray<FString>& Lines) const
{
    if (!IsJumpLabAvailable()) { return; }
    if (!JumpLab.bEnabled)
    {
        Lines.Add(TEXT("Enter   Jump Lab   |   How does a run-up change a jump?"));
        return;
    }
    Lines.Add(TEXT("JUMP LAB   |   Game physics   |   Enter to close"));
    Lines.Add(JumpLab.Latest.IsEmpty() ? TEXT("Stand still and tap Space. Then try a running jump.")
        : TEXT("Run with W and tap Space. Which changed more, height or range?"));
    if (!JumpLab.InAir.IsEmpty()) { Lines.Add(JumpLab.InAir); }
    if (!JumpLab.Latest.IsEmpty()) { Lines.Add(TEXT("Latest       ") + JumpLab.Latest); }
    if (!JumpLab.Previous.IsEmpty()) { Lines.Add(TEXT("Previous   ") + JumpLab.Previous); }
}

void ARiverlightPlayerController::StartJump()
{
    if (IsStandingAcademyXR())
    {
        return;
    }
    if (auto* Aircraft = Cast<ARiverlightTrainingAircraft>(GetPawn()))
    {
        Aircraft->SetClimb(true);
        return;
    }
    if (auto* Pilot = Cast<ARiverlightFlightSurveyor>(GetPawn()))
    {
        if (Pilot->IsInFlight())
        {
            Pilot->SetClimbHeld(true);
            return;
        }
        if (const auto* Combat = GetSkyCombat(); Combat && Combat->IsNeonBattle())
        {
            if (!bFocusing)
            {
                if (JumpLab.bEnabled && Pilot->GetCharacterMovement()->IsMovingOnGround())
                {
                    JumpLab.Origin = Pilot->GetActorLocation();
                    JumpLab.StartedAt = GetWorld()->GetTimeSeconds();
                    JumpLab.PeakM = 0.0;
                }
                Pilot->RequestNeonJump();
            }
            return;
        }
    }
    if (auto* Flight = GetAcademyFlight())
    {
        if (Flight->IsInFlight())
        {
            Flight->SetClimbHeld(true);
            return;
        }
        const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
        const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
        const auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn());
        const auto* Rival = Court ? Court->GetPlayerTarget() : nullptr;
        if (!bFocusing && Fighter && Rival && Fighter->CanFollowRisingLaunch()
            && Court->IsOrdinaryPursuitPair(*Fighter, *Rival))
        {
            Flight->ToggleFlight();
            if (Flight->IsInFlight())
            {
                return;
            }
        }
    }
    if (ACharacter* Surveyor = GetCharacter(); Surveyor && !bFocusing)
    {
        const auto* Fighter = Cast<ARiverlightDojoFighter>(Surveyor);
        if (!Fighter || Fighter->AllowsMovement())
        {
            Surveyor->Jump();
        }
    }
}

void ARiverlightPlayerController::StopJump()
{
    if (auto* Aircraft = Cast<ARiverlightTrainingAircraft>(GetPawn()))
    {
        Aircraft->SetClimb(false);
        return;
    }
    if (auto* Pilot = Cast<ARiverlightFlightSurveyor>(GetPawn()))
    {
        Pilot->SetClimbHeld(false);
    }
    if (auto* Flight = GetAcademyFlight())
    {
        Flight->SetClimbHeld(false);
    }
    if (ACharacter* Surveyor = GetCharacter())
    {
        // A quick tap can deliver press and release in a single input frame.
        // Let movement consume the lab jump before clearing the request.
        if (JumpLab.bEnabled && JumpLab.StartedAt == GetWorld()->GetTimeSeconds()
            && Surveyor->GetCharacterMovement()->IsMovingOnGround())
        {
            GetWorldTimerManager().SetTimerForNextTick(Surveyor, &ACharacter::StopJumping);
            return;
        }
        Surveyor->StopJumping();
    }
}

void ARiverlightPlayerController::BeginFocus(FKey Key)
{
    if (auto* Combat = GetSkyCombat(); Combat && Combat->IsNeonBattle())
    {
        Combat->TryNeonTap(Key == EKeys::Gamepad_RightTrigger ? ERelayTap::HP : ERelayTap::LP);
        return;
    }
    if (Key == EKeys::Gamepad_RightTrigger && IsDesktopSoloRelay())
    {
        DojoCourtyardStrike(Key);
        return;
    }
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    if (bFocusing || !Mode || !Mode->GetGate() || Mode->GetGate()->IsCut())
    {
        return;
    }
    ACharacter* Surveyor = GetCharacter();
    ULocalPlayer* Local = GetLocalPlayer();
    FSceneViewProjectionData Projection;
    if (!Surveyor || !Surveyor->GetCharacterMovement()->IsMovingOnGround() || !Local || !Local->ViewportClient
        || !Local->ViewportClient->Viewport || !Local->GetProjectionData(Local->ViewportClient->Viewport, Projection))
    {
        Status = TEXT("Plant your feet to draw a cut.");
        return;
    }

    Surveyor->GetCharacterMovement()->StopMovementImmediately();
    FocusOrigin = Projection.ViewOrigin;
    FocusInverse = Projection.ComputeViewProjectionMatrix().InverseFast();
    FocusRect = Projection.GetConstrainedViewRect();
    FocusViewportSize = Local->ViewportClient->Viewport->GetSizeXY();
    StrokeStart = Pointer = (FVector2D(FocusRect.Min) + FVector2D(FocusRect.Max)) * 0.5;
    bFocusing = true;
    Status.Reset();
    UE_LOG(LogTemp, Display, TEXT("Riverlight focus begin player=%s camera=%s view=%dx%d"),
        *Surveyor->GetActorLocation().ToCompactString(), *FocusOrigin.ToCompactString(), FocusRect.Width(), FocusRect.Height());
}

void ARiverlightPlayerController::ReleaseFocus()
{
    if (bFocusing)
    {
        bFocusing = false;
        TryCut();
    }
}

void ARiverlightPlayerController::CancelFocus()
{
    if (auto* Combat = GetSkyCombat())
    {
        if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()))
        {
            Fighter->CancelProjectedAttackWindup(TEXT("guard"));
        }
        Combat->SetGuard(true);
        return;
    }
    if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()))
    {
        Fighter->SetGuard(true);
        return;
    }
    if (bFocusing)
    {
        bFocusing = false;
        Status = TEXT("Stroke canceled.");
        UE_LOG(LogTemp, Display, TEXT("Riverlight focus cancel gate_unchanged=1"));
    }
}

void ARiverlightPlayerController::FinishGuard()
{
    if (auto* Combat = GetSkyCombat())
    {
        Combat->SetGuard(false);
    }
    else if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()))
    {
        Fighter->SetGuard(false);
    }
}

bool ARiverlightPlayerController::TryCut()
{
    const double PixelLength = FVector2D::Distance(Pointer, StrokeStart);
    if (PixelLength < FocusRect.Height() * 0.038)
    {
        Status = TEXT("Draw a longer line across the stone.");
        UE_LOG(LogTemp, Display, TEXT("Riverlight cut reject reason=short length_px=%.1f"), PixelLength);
        return false;
    }

    auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    if (!Mode || !Mode->GetGate() || !Mode->GetExhibit())
    {
        return false;
    }

    ARiverlightRuinGate* Gate = Mode->GetGate();
    FCollisionQueryParams Params(SCENE_QUERY_STAT(RiverlightStroke), false, GetPawn());
    const int32 Samples = FMath::Clamp(FMath::CeilToInt(PixelLength / 9), 8, 80);
    int32 Hits = 0;
    FVector FirstHit = FVector::ZeroVector;
    FVector LastHit = FVector::ZeroVector;
    FVector Sum = FVector::ZeroVector;
    FVector RayStart, RayEnd, UnusedOrigin;
    FSceneView::DeprojectScreenToWorld(StrokeStart, FocusRect, FocusInverse, UnusedOrigin, RayStart);
    FSceneView::DeprojectScreenToWorld(Pointer, FocusRect, FocusInverse, UnusedOrigin, RayEnd);
    for (int32 Index = 0; Index <= Samples; ++Index)
    {
        FVector Origin, Direction;
        const FVector2D Point = FMath::Lerp(StrokeStart, Pointer, Index / static_cast<double>(Samples));
        FSceneView::DeprojectScreenToWorld(Point, FocusRect, FocusInverse, Origin, Direction);
        FHitResult Hit;
        if (GetWorld()->LineTraceSingleByChannel(Hit, Origin, Origin + Direction * 2050, ECC_Visibility, Params)
            && Hit.GetActor() == Gate)
        {
            if (Hits == 0)
            {
                FirstHit = Hit.ImpactPoint;
            }
            LastHit = Hit.ImpactPoint;
            Sum += Hit.ImpactPoint;
            ++Hits;
        }
    }

    if (Hits < 3 || FVector::Distance(FirstHit, LastHit) < 38)
    {
        Status = TEXT("The stroke missed the stone. Draw across its face.");
        UE_LOG(LogTemp, Display, TEXT("Riverlight cut reject reason=miss hits=%d samples=%d length_px=%.1f"),
            Hits, Samples + 1, PixelLength);
        return false;
    }

    const FVector Normal = FVector::CrossProduct(RayStart, RayEnd).GetSafeNormal();
    if (!Gate->Cut(FocusOrigin, Normal, Sum / Hits, FirstHit, LastHit))
    {
        Status = TEXT("Draw a shallower line through the middle of the stone.");
        UE_LOG(LogTemp, Display, TEXT("Riverlight cut reject reason=unsupported_plane normal=%s"), *Normal.ToCompactString());
        return false;
    }

    SeamUntil = GetWorld()->GetTimeSeconds() + 0.22f;
    Mode->GetExhibit()->SetRevealed(true);
    Status = TEXT("Predict what happens to the probe as the negative charge moves away.");
    CSV_EVENT_GLOBAL(TEXT("RiverlightCut"));
    return true;
}

void ARiverlightPlayerController::ResetEncounter()
{
    if (auto* Game = GetWorld()->GetAuthGameMode<ARiverlightGameMode>(); Game && Game->GetLiveCourtyard())
    {
        if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()))
        {
            Game->GetLiveCourtyard()->ResetTideLampRound(*Fighter);
            if (auto* Workshop = Game->GetTidegate(); Workshop && Workshop->ResetAtControls(*Fighter))
            {
                FeedbackUntil = -1;
                return;
            }
            Game->ClearAcademyContactEffect();
            Game->GetLiveCourtyard()->ResetPlayer(*Fighter);
        }
        return;
    }
    if (auto* Aircraft = Cast<ARiverlightTrainingAircraft>(GetPawn()))
    {
        Aircraft->ResetAircraft();
        return;
    }
    if (auto* Pilot = Cast<ARiverlightFlightSurveyor>(GetPawn()))
    {
        JumpLab = FJumpLab{};
        Pilot->ResetFlight();
        if (auto* Combat = GetSkyCombat())
        {
            Combat->ResetCombat();
        }
        Status.Reset();
        FeedbackUntil = -1;
        return;
    }
    auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()); Mode && Fighter)
    {
        if (auto* Attack = ActiveProjectedAttack.Get())
        {
            Attack->Destroy();
            ActiveProjectedAttack.Reset();
        }
        if (auto* Gallery = Mode->GetBeamGallery(); !Mode->IsClinchLessonEngaged() && Gallery && Gallery->ResetAtControls(*this))
        {
            FeedbackUntil = -1;
            return;
        }
        if (auto* Workshop = Mode->GetTidegate(); !Mode->IsClinchLessonEngaged() && Workshop
            && Workshop->IsAtControls(*Fighter) && Workshop->ResetAtControls(*Fighter))
        {
            SetTimedFeedback(TEXT("Test rig reset. Your Academy journal is kept."));
            return;
        }
        if (ARiverlightEquipmentDrill* Drill = Mode->GetEquipment())
        {
            Drill->ResetPractice();
        }
        if (auto* Flight = Fighter->GetDojoFlight())
        {
            Flight->ResetFlight();
        }
        Mode->ResetDojo(*Fighter);
        if (auto* Combat = Mode->GetAcademyAscentCombat())
        {
            Combat->ResetCombat();
        }
        SetControlRotation(Mode->GetWaterCourt() ? WaterFacing : FRotator::ZeroRotator);
        FeedbackUntil = -1;
        return;
    }
    CancelFocus();
    if (Mode && Mode->GetGate() && Mode->GetExhibit())
    {
        Mode->GetGate()->ResetGate();
        Mode->GetExhibit()->SetRevealed(false);
        SeamUntil = -1;
        Status = TEXT("Stone restored. Try another height or angle.");
        UE_LOG(LogTemp, Display, TEXT("Riverlight reset gate_intact=%d"), !Mode->GetGate()->IsCut());
        CSV_EVENT_GLOBAL(TEXT("RiverlightReset"));
    }
}

bool ARiverlightPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
    auto* RealmMode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    if (auto* Transit = RealmMode ? RealmMode->GetRealmTransit() : nullptr; Transit && Transit->IsInFlight())
    {
        if (Params.Event == IE_Pressed && (Params.Key == EKeys::Escape || Params.Key == EKeys::Gamepad_FaceButton_Right))
        {
            return Transit->Cancel();
        }
        return Super::InputKey(Params);
    }
    if (GetPawn() && GetPawn()->IsA<ARiverlightSunbreakPilot>())
    {
        return Super::InputKey(Params);
    }
    if (Params.Event == IE_Pressed)
    {
        const FVector2D Direction(
            Params.Key == EKeys::W ? 1. : Params.Key == EKeys::S ? -1. : 0.,
            Params.Key == EKeys::D ? 1. : Params.Key == EKeys::A ? -1. : 0.);
        if (!Direction.IsNearlyZero())
        {
            if (auto* Combat = GetSkyCombat(); Combat && Combat->IsNeonBattle())
            {
                Combat->OfferNeonGroundDirection(Direction);
            }
        }
    }
    if (Params.Event == IE_Pressed && (Params.Key == EKeys::F10 || Params.Key == EKeys::Gamepad_RightThumbstick)
        && GetNetMode() == NM_Standalone && GetWorld()->URL.HasOption(TEXT("NeonBattle"))
        && !GetWorld()->URL.HasOption(TEXT("NeonVR")))
    {
        const auto* Pilot = Cast<ARiverlightFlightSurveyor>(GetPawn());
        const auto* Combat = GetSkyCombat();
        const FVector Center = ARiverlightNeonBattleCity::SpectrumSpireCenter();
        if (Pilot && Combat && Combat->IsNeonBattle() && Combat->GetPilotHealth() > 0 && Pilot->CanTravel()
            && Pilot->GetActorLocation().Z < 650.0
            && FVector::DistSquared2D(Pilot->GetActorLocation(), Center) < FMath::Square(ARiverlightNeonBattleCity::SpectrumSafeRadius))
        {
            return RealmMode && RealmMode->StartSunbreakTravel(*this);
        }
    }
    if (Params.Event == IE_Pressed && (IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift)))
    {
        const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
        auto* Courtyard = Mode ? Mode->GetLiveCourtyard() : nullptr;
        if (const auto* Student = GetCharacter(); Courtyard && Student && Courtyard->TryElementBenchNumberKey(*Student, Params.Key))
        {
            return true;
        }
    }
    if (Params.Event == IE_Pressed && Params.Key == EKeys::Nine
        && !IsInputKeyDown(EKeys::LeftShift) && !IsInputKeyDown(EKeys::RightShift))
    {
        const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
        auto* Courtyard = Mode ? Mode->GetLiveCourtyard() : nullptr;
        auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn());
        FString Message;
        if (Courtyard && Fighter && Courtyard->TryCycleRobot(*Fighter, Message))
        {
            SetTimedFeedback(MoveTemp(Message));
            return true;
        }
    }
    return Super::InputKey(Params);
}

void ARiverlightPlayerController::ChargeIn()
{
    if (auto* Combat = GetSkyCombat())
    {
        if (Combat->IsNeonBattle())
        {
            if (Combat->TryNeonPursuit())
            {
                FeedbackUntil = -1;
            }
            else
            {
                SetTimedFeedback(TEXT("Launch a foe and aim toward it to pursue"));
            }
        }
        else
        {
            FeedbackUntil = -1;
            Combat->ToggleAimAssist();
        }
        return;
    }
    auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    FString Message;
    if (auto* Courtyard = Mode ? Mode->GetLiveCourtyard() : nullptr; Courtyard)
    {
        if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()); Fighter
            && Courtyard->TryCollegeWardrobe(*Fighter, false, Message))
        {
            SetTimedFeedback(MoveTemp(Message));
            return;
        }
    }
    if (auto* Courtyard = Mode ? Mode->GetLiveCourtyard() : nullptr; Courtyard && GetCharacter()
        && Courtyard->TryStepElementBench(*GetCharacter(), -1))
    {
        return;
    }
    if (Mode && GetCharacter() && Mode->TryWaterfrontDepth(*GetCharacter(), Message))
    {
        SetTimedFeedback(MoveTemp(Message));
        return;
    }
    if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()); Fighter && Fighter->CanUseRelayForms())
    {
        if (Fighter->CycleRelayForm())
        {
            SetTimedFeedback(Fighter->GetRelayFormHint());
        }
        return;
    }
    if (Mode && Mode->GetShelterRoute())
    {
        return;
    }
    if (auto* Spar = Mode ? Mode->GetCircleSpar() : nullptr)
    {
        Spar->TogglePressure();
        return;
    }
    if (Mode && Mode->GetDojoRival())
    {
        if (Mode->IsTerraceCounterActive())
        {
            Mode->GetDojoRival()->TryStrike(ERiverlightDojoStrike::RoundKick);
            return;
        }
        if (!Mode->IsDojoLessonEngaged())
        {
            Mode->GetDojoRival()->ToggleRivalPressure();
        }
    }
    else
    {
        OffsetCharge(-20);
    }
}

void ARiverlightPlayerController::SwitchDojoTarget()
{
    if (auto* Combat = GetSkyCombat(); Combat && Combat->IsNeonBattle())
    {
        Combat->TryNeonDriveKick();
        return;
    }
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    if (auto* Courtyard = Mode ? Mode->GetLiveCourtyard() : nullptr)
    {
        if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()))
        {
            if (Courtyard->ToggleTideLampFocus(*Fighter))
            {
                return;
            }
            if ((Courtyard->HasRelayGroupRound() || !Mode->IsOnWaterfrontRoute(*Fighter))
                && Courtyard->HandleChallengeFocus(*Fighter))
            {
                return;
            }
            if (!Courtyard->GetPlayerTarget() && !Mode->IsOnWaterfrontRoute(*Fighter))
            {
                Courtyard->PreparePlayerAttack(*Fighter);
            }
            Fighter->ToggleCourtyardFocus();
        }
        return;
    }
    if (Mode && Mode->GetShelterRoute() && !Mode->GetShelterRoute()->WantsPressure())
    {
        return;
    }
    if (auto* Spar = Mode ? Mode->GetCircleSpar() : nullptr)
    {
        const auto* Before = Spar->GetSelectedRival();
        Spar->SwitchTarget();
        if (Before != Spar->GetSelectedRival())
        {
            CircleCameraHoldUntil = 0.0;
        }
        else if (const auto* Student = Cast<ARiverlightDojoFighter>(GetCharacter());
            Student && Student->GetGroundSparTargetBlockReason())
        {
            SetTimedFeedback(TEXT("Finish the current action before switching."));
        }
    }
}

void ARiverlightPlayerController::ChargeOut(FKey Key)
{
    if (Key == EKeys::Gamepad_DPad_Right)
    {
        if (auto* Combat = GetSkyCombat(); Combat && Combat->IsNeonBattle())
        {
            if (IsInputKeyDown(EKeys::Gamepad_LeftShoulder))
            {
                SetTimedFeedback(Combat->ChangeNeonWeapon());
            }
            else
            {
                Combat->TryNeonTap(ERelayTap::HK);
            }
            return;
        }
    }
    FString Message;
    if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>())
    {
        if (auto* Courtyard = Mode->GetLiveCourtyard(); Courtyard)
        {
            if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()); Fighter
                && Courtyard->TryCollegeWardrobe(*Fighter, true, Message))
            {
                SetTimedFeedback(MoveTemp(Message));
                return;
            }
        }
        if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()); Fighter && Mode->TryToggleTerraceCounter(*Fighter))
        {
            SetControlRotation(FRotator::ZeroRotator);
            FeedbackUntil = -1;
            return;
        }
        if (auto* Courtyard = Mode->GetLiveCourtyard(); Courtyard && GetCharacter()
            && Courtyard->TryStepElementBench(*GetCharacter(), 1))
        {
            return;
        }
        if (auto* Courtyard = Mode->GetLiveCourtyard(); Courtyard && IsDesktopSoloRelay()
            && Courtyard->TryRelayWeightAction(*CastChecked<ARiverlightDojoFighter>(GetPawn()),
                GetControlRotation().Vector(), Message))
        {
            SetTimedFeedback(MoveTemp(Message));
            return;
        }
    }
    if (auto* Combat = GetSkyCombat())
    {
        FeedbackUntil = -1;
        Combat->TryPulse();
        return;
    }
    if (Cast<ARiverlightTrainingAircraft>(GetPawn()))
    {
        Status = TEXT("Land and leave the aircraft to use the return rings.");
        FeedbackUntil = GetWorld()->GetTimeSeconds() + 2.5;
        return;
    }
    if (Cast<ARiverlightFlightSurveyor>(GetPawn()))
    {
        RiverlightReturnTeleport::Request(*this, Status);
        FeedbackUntil = GetWorld()->GetTimeSeconds() + 2.5;
        return;
    }
    if (const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>(); Mode && GetCharacter())
    {
        if (auto* Ford = Mode->GetPracticeFord())
        {
            const bool bAtBank = Ford->CanUseSluice(*GetCharacter());
            Ford->ToggleSluice(*GetCharacter());
            SetTimedFeedback(!bAtBank ? TEXT("Use the sluice from either dry bank.")
                : Ford->IsSluiceOpen() ? TEXT("Sluice open. The ford is draining.")
                : TEXT("Sluice closed. The ford is filling."));
            return;
        }
    }
    if (const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>(); Mode && Mode->GetShelterRoute())
    {
        if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()); Fighter && Mode->GetShelterRoute()->TryInteract(*Fighter, Message))
        {
            if (Message == Mode->GetShelterRoute()->GetRoutePrompt())
            {
                FeedbackUntil = -1;
            }
            else
            {
                SetTimedFeedback(MoveTemp(Message));
            }
        }
        return;
    }
    if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>(); Mode && GetCharacter()
        && Mode->TryWaterfrontInteract(*GetCharacter(), Message))
    {
        SetTimedFeedback(MoveTemp(Message));
        return;
    }
    OffsetCharge(20);
}

bool ARiverlightGameMode::IsOnWaterfrontRoute(const ACharacter& Student) const
{
    return HasWaterfront() && Student.GetActorLocation().X < WaterfrontBridgeStart;
}

bool ARiverlightGameMode::IsInTidegateArea(const ACharacter& Student) const
{
    const FVector Position = Student.GetActorLocation();
    // The Courtyard promenade also serves the Element Bench on its south edge.
    return Tidegate && Position.X < -3200.0
        && (!LiveCourtyard || (Position.Y >= -570.0 && Position.Y <= 75.0));
}

bool ARiverlightGameMode::TryWaterfrontInteract(ACharacter& Student, FString& Message)
{
    if (IsInTidegateArea(Student))
    {
        Message = LiveCourtyard && !HasFiledHarborReadings(Equipment)
            ? TEXT("File both flume readings with Mira to start the Harbor Incident.")
            : Tidegate->Interact(Student);
        return true;
    }
    if (!IsOnWaterfrontRoute(Student))
    {
        return false;
    }
    if (WaterfrontGuide && WaterfrontGuide->CanSpeakTo(Student))
    {
        WaterfrontGuide->Greet(Student);
        const FVector Position = Student.GetActorLocation();
        const bool bFormsFieldwork = FormsInstructor && FormsInstructor->HasLivingClass()
            && Equipment && Equipment->HasFormsLesson();
        const bool bInspectionPending = (LiveCourtyard || bFormsFieldwork) && Tidegate && Tidegate->HasHarborIncident()
            && !Equipment->HasTidegateLesson();
        double Shallow = 0.0, Deep = 0.0;
        if (Equipment && Equipment->GetWaterfrontReadings(Shallow, Deep))
        {
            bWaterfrontBriefed = true;
            Message = bInspectionPending
                ? TEXT("Mira: The inspection walk is closed. Start at the yellow controls past the flume.")
                : TEXT("Mira: Your timings are filed. The flume is open for another trial.");
        }
        else if (!bWaterfrontBriefed)
        {
            bWaterfrontBriefed = true;
            Message = bFormsFieldwork
                ? TEXT("Mira: Time a crest at each depth, 20 cm and 80 cm, across four metres.")
                : TEXT("Mira: Compare a 20 cm and an 80 cm pulse across the four-metre gauges.");
            UE_LOG(LogTemp, Display,
                TEXT("Riverlight waterfront event=brief role=mira x_cm=%.3f y_cm=%.3f grounded=1"), Position.X, Position.Y);
        }
        else if (WaterfrontWaveBench->HasBothReadings())
        {
            Shallow = WaterfrontWaveBench->GetShallowTravelSeconds();
            Deep = WaterfrontWaveBench->GetDeepTravelSeconds();
            const bool bRecorded = Equipment && Equipment->RecordWaterfrontLesson(Shallow, Deep);
            UE_LOG(LogTemp, Display,
                TEXT("Riverlight waterfront event=%s role=mira slot=%s shallow_s=%.6f deep_s=%.6f x_cm=%.3f y_cm=%.3f grounded=1"),
                bRecorded ? TEXT("award") : TEXT("award_failed"), *URiverlightAcademyRecord::GetSlotName(), Shallow, Deep, Position.X, Position.Y);
            if (!bRecorded)
            {
                Message = TEXT("Mira: The journal could not save. Press E to try again.");
            }
            else if (bInspectionPending)
            {
                Message = TEXT("Mira: Readings filed. Reopen the inspection walk at the yellow controls past the flume.");
            }
            else
            {
                Message = bFormsFieldwork
                    ? TEXT("Mira: Four times the depth, twice the speed. Your Forms and flume lessons are filed.")
                    : TEXT("Mira: Four times the depth, twice the speed. Your Academy journal is updated.");
            }
        }
        else
        {
            Message = TEXT("Mira: Bring me one timed run at each depth.");
            UE_LOG(LogTemp, Display, TEXT("Riverlight waterfront event=debrief_denied reason=need_both_depths"));
        }
        return true;
    }
    if (WaterfrontRunner && WaterfrontRunner->CanSpeakTo(Student))
    {
        Message = WaterfrontRunner->Greet(Student);
        return true;
    }
    if (WaterfrontWaveBench && WaterfrontWaveBench->IsAtBench(Student))
    {
        if (bWaterfrontBriefed)
        {
            Message = WaterfrontWaveBench->LaunchPulse(Student);
        }
        else
        {
            Message = TEXT("Talk to Mira before running the flume.");
            UE_LOG(LogTemp, Display, TEXT("Riverlight waterfront event=use_denied action=pulse reason=brief_required"));
        }
        return true;
    }
    if (auto* Fighter = Cast<ARiverlightDojoFighter>(&Student);
        LiveCourtyard && Fighter && (LiveCourtyard->TryTideLampService(*Fighter, Equipment, Message)
            || LiveCourtyard->TryTideLampCalibration(*Fighter, Equipment, Message)))
    {
        return true;
    }
    const FVector Position = Student.GetActorLocation();
    UE_LOG(LogTemp, Display,
        TEXT("Riverlight waterfront event=use_denied action=interact reason=range_or_floor x_cm=%.3f y_cm=%.3f grounded=%d"),
        Position.X, Position.Y, HasWalkingFloor(Student));
    Message = TEXT("Walk up to a resident or the flume before pressing E.");
    return true;
}

bool ARiverlightGameMode::TryWaterfrontDepth(ACharacter& Student, FString& Message)
{
    if (IsInTidegateArea(Student))
    {
        Message = LiveCourtyard && !HasFiledHarborReadings(Equipment)
            ? TEXT("File both flume readings with Mira to start the Harbor Incident.")
            : Tidegate->ToggleDepth(Student);
        return true;
    }
    if (!IsOnWaterfrontRoute(Student))
    {
        return false;
    }
    if (const auto* Fighter = Cast<ARiverlightDojoFighter>(&Student); LiveCourtyard && Fighter
        && LiveCourtyard->IsTideLampCombatant(*Fighter)
        && (!WaterfrontWaveBench || !WaterfrontWaveBench->IsAtBench(Student)))
    {
        return false; // Let the controller reach its existing form selection.
    }
    if (bWaterfrontBriefed && WaterfrontWaveBench && WaterfrontWaveBench->IsAtBench(Student))
    {
        Message = WaterfrontWaveBench->ToggleDepth(Student);
    }
    else
    {
        UE_LOG(LogTemp, Display, TEXT("Riverlight waterfront event=use_denied action=depth reason=%s"),
            bWaterfrontBriefed ? TEXT("range_or_floor") : TEXT("brief_required"));
        Message = bWaterfrontBriefed ? TEXT("Use Q at the flume controls.") : TEXT("Talk to Mira before changing the flume depth.");
    }
    return true;
}

FString ARiverlightGameMode::GetWaterfrontHint(const ACharacter& Student) const
{
    if (IsInTidegateArea(Student))
    {
        if (LiveCourtyard && !HasFiledHarborReadings(Equipment))
        {
            return TEXT("File both flume readings with Mira to unlock the workshop.");
        }
        if (Tidegate->IsAtControls(Student))
        {
            const FString Hint = Tidegate->GetHint();
            return LiveCourtyard ? Hint + TEXT("   |   R  Reset") : Hint;
        }
        return TEXT("Follow the south side of the basin to the yellow controls.");
    }
    if (WaterfrontGuide && WaterfrontGuide->CanSpeakTo(Student))
    {
        return bWaterfrontBriefed ? TEXT("E   Speak to Mira about the readings") : TEXT("E   Ask Mira about the flume");
    }
    if (WaterfrontRunner && WaterfrontRunner->CanSpeakTo(Student))
    {
        return TEXT("E   Speak to Tavi");
    }
    if (WaterfrontWaveBench && WaterfrontWaveBench->IsAtBench(Student))
    {
        return bWaterfrontBriefed ? TEXT("Q   Change depth     E   Send a pulse") : TEXT("Talk to Mira before using the flume");
    }
    if (LiveCourtyard && Tidegate && HasFiledHarborReadings(Equipment) && !Equipment->HasTidegateLesson())
    {
        return TEXT("Follow the promenade past the flume to the yellow Tidegate controls.");
    }
    return Student.GetActorLocation().X > WaterfrontBridgeEnd ? TEXT("Follow the bridge to the waterfront")
        : bWaterfrontBriefed && WaterfrontWaveBench->HasBothReadings() ? TEXT("Take both readings back to Mira")
        : bWaterfrontBriefed ? TEXT("Continue to the flume at the end of the promenade") : TEXT("Find Mira by the first awning");
}

FString ARiverlightGameMode::GetWaterfrontReadout(const ACharacter& Student) const
{
    if (IsInTidegateArea(Student))
    {
        return Tidegate->IsAtControls(Student) ? Tidegate->GetReadout() : FString();
    }
    return WaterfrontWaveBench && WaterfrontWaveBench->IsAtBench(Student) ? WaterfrontWaveBench->GetReadout() : FString();
}

void ARiverlightPlayerController::DojoJab()
{
    if (IsStandingAcademyXR())
    {
        return;
    }
    if (RouteStandardLandingPalmStrike(ERiverlightDojoStrike::Jab))
    {
        return;
    }
    if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()))
    {
        const auto* Flight = Fighter->GetDojoFlight();
        const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
        if (Mode && Mode->IsLaunchPursuitEnabled() && Flight && Flight->IsInFlight())
        {
            Fighter->TryStrike(ERiverlightDojoStrike::AirHand);
            return;
        }
    }
    if (auto* Combat = GetSkyCombat())
    {
        FeedbackUntil = -1;
        Combat->TryMelee();
        return;
    }
    if (auto* Aircraft = Cast<ARiverlightTrainingAircraft>(GetPawn()))
    {
        if (const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>(); Mode && Mode->GetAircraftRange())
        {
            Mode->GetAircraftRange()->RequestPulse(*Aircraft);
        }
        return;
    }
    if (const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>())
    {
        if (Mode->IsClinchLessonEngaged())
        {
            return;
        }
        if (auto* Gallery = Mode->GetBeamGallery(); Gallery && GetCharacter() && Gallery->IsAtControls(*GetCharacter()))
        {
            SetTimedFeedback(Gallery->BeginBeam(*this));
            return;
        }
        if (auto* Drill = Mode->GetEquipment(); Drill && Drill->IsEquipmentEquipped())
        {
            Drill->Practice();
            return;
        }
    }
    if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()))
    {
        const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
        if (const auto* Rising = Mode ? Mode->GetRisingLesson() : nullptr; Rising && Rising->IsEngaged())
        {
            return;
        }
        if (Fighter->IsKineticStyleComparisonEnabled())
        {
            Fighter->TryKineticStyleAttack();
            return;
        }
        auto* Lesson = Mode ? Mode->GetCounterLesson() : nullptr;
        if (!Lesson || !Lesson->RouteStrike(*Fighter, ERiverlightDojoStrike::Jab))
        {
            if (auto* Courtyard = Mode ? Mode->GetLiveCourtyard() : nullptr)
            {
                Courtyard->RequestPlayerStrike(*Fighter, ERiverlightDojoStrike::Jab);
                return;
            }
            Fighter->TryStrike(ERiverlightDojoStrike::Jab);
        }
    }
}

void ARiverlightPlayerController::ReleaseDojoJab()
{
    if (const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>(); Mode && Mode->GetBeamGallery())
    {
        Mode->GetBeamGallery()->ReleaseBeam(*this);
    }
}

void ARiverlightPlayerController::ToggleGalleryShutter(FKey Key)
{
    if (auto* Combat = GetSkyCombat(); Key == EKeys::Gamepad_DPad_Up && Combat && Combat->IsNeonBattle())
    {
        Combat->TryNeonTap(ERelayTap::LK);
        return;
    }
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    auto* Slash = Mode ? Mode->GetSlashCourse() : nullptr;
    auto* Pressure = Mode ? Mode->GetPressureCourt() : nullptr;
    auto* Water = Mode ? Mode->GetWaterCourt() : nullptr;
    if (Water && IsNearWaterCourt(GetPawn()))
    {
        Water->ToggleCover();
        SetTimedFeedback(Water->IsCoverRaised() ? TEXT("Water shutter raised.") : TEXT("Water shutter clear."));
    }
    else if (Pressure && GetPawn() && (!Slash || GetPawn()->GetActorLocation().Y < 0.0))
    {
        Pressure->ToggleCover();
        SetTimedFeedback(Pressure->IsCoverRaised() ? TEXT("Pressure shutter raised.") : TEXT("Pressure shutter clear."));
    }
    else if (Slash)
    {
        Slash->ToggleCover();
        SetTimedFeedback(Slash->IsCoverRaised() ? TEXT("Cover raised.") : TEXT("Cover clear."));
    }
    else if (Mode && Mode->GetBeamGallery())
    {
        SetTimedFeedback(Mode->GetBeamGallery()->ToggleShutter(*this));
    }
    else if (Key == EKeys::Gamepad_DPad_Up && !Water && !Pressure && IsLocalController()
        && GetNetMode() == NM_Standalone
        && (IsDesktopSoloRelay()
            || (Cast<ARiverlightSurveyor>(GetPawn()) && RiverlightCyberspace::IsArrival(*GetWorld()))))
    {
        TravelBetweenMaps();
    }
}

FVector ARiverlightPlayerController::GetProjectedAimPoint() const
{
    FRotator Heading = GetControlRotation().GetNormalized();
    Heading.Pitch = FMath::Clamp(Heading.Pitch, -65.0, 55.0);
    Heading.Roll = 0.0;
    return GetPawn()->GetActorLocation() + FVector(0, 0, 30) + Heading.Vector() * 600.0;
}

void ARiverlightPlayerController::BeginProjectedSlash()
{
    if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()); Fighter && Fighter->IsKineticStyleComparisonEnabled())
    {
        Fighter->ToggleKineticStyle();
        return;
    }
    if (const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
        Mode && !Mode->GetSlashCourse() && IsDesktopSoloRelay())
    {
        FString Feedback;
        if (auto* Court = Mode->GetLiveCourtyard(); Court
            && Court->TryRelayGroupAction(*CastChecked<ARiverlightDojoFighter>(GetPawn()), Feedback))
        {
            if (!Feedback.IsEmpty())
            {
                SetTimedFeedback(Feedback);
            }
            return;
        }
    }
    BeginProjectedAttack(ERiverlightProjectedMove::Slash);
}

void ARiverlightPlayerController::BeginProjectedPressure(FKey Key)
{
    if (auto* Combat = GetSkyCombat(); Combat && Combat->IsNeonBattle())
    {
        if (Key == EKeys::Gamepad_Special_Right)
        {
            Combat->TryNeonRailBurst();
        }
        else
        {
            Combat->TryPulse();
        }
        return;
    }
    if (Key == EKeys::MiddleMouseButton && TryRelayGroupSweep())
    {
        return;
    }
    if (Key == EKeys::Gamepad_Special_Right && IsDesktopSoloRelay())
    {
        auto* Fighter = CastChecked<ARiverlightDojoFighter>(GetPawn());
        SetTimedFeedback(Fighter->SetRelayBladeDrawn(!Fighter->HasRelayBlade())
            ? (Fighter->HasRelayBlade() ? TEXT("Training blade drawn.") : TEXT("Training blade lowered."))
            : TEXT("Use the blade controls on the mats while grounded and ready."));
        return;
    }
    BeginProjectedAttack(ERiverlightProjectedMove::Pressure);
}

void ARiverlightPlayerController::BeginProjectedWater()
{
    BeginProjectedAttack(ERiverlightProjectedMove::Water);
}

void ARiverlightPlayerController::BeginProjectedAttack(ERiverlightProjectedMove Move)
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn());
    const bool bPressure = Move == ERiverlightProjectedMove::Pressure;
    const bool bWater = Move == ERiverlightProjectedMove::Water;
    if (!Fighter || !Mode || ActiveProjectedAttack.IsValid()
        || (bWater ? !Mode->GetWaterCourt() : bPressure ? !Mode->GetPressureCourt() : !Mode->GetSlashCourse()))
    {
        return;
    }
    if (const auto* Combat = GetSkyCombat(); Combat && !Combat->CanBeginPilotAttack())
    {
        SetTimedFeedback(TEXT("Finish the current air action before releasing."));
        return;
    }

    const FVector Aim = GetProjectedAimPoint();
    const FVector Direction = (Aim - Fighter->GetActorLocation() - FVector(0, 0, 30)).GetSafeNormal();
    const TWeakObjectPtr<ARiverlightPlayerController> Controller(this);
    const TWeakObjectPtr<ARiverlightDojoFighter> Sender(Fighter);
    if (Fighter->TryBeginProjectedAttack(Move, Direction,
        [Controller, Sender, Aim](const FRiverlightProjectedRelease& Release)
        {
            auto* Player = Controller.Get();
            auto* Source = Sender.Get();
            if (!Player || !Source || Player->GetPawn() != Source || Player->ActiveProjectedAttack.IsValid())
            {
                return;
            }
            const auto* CurrentMode = Player->GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
            if (!CurrentMode)
            {
                return;
            }
            auto OnOutcome = [Controller, Move = Release.Move](const TCHAR* Outcome)
            {
                if (auto* Local = Controller.Get())
                {
                    Local->ShowProjectedOutcome(Move, Outcome);
                }
            };
            if (Release.Move == ERiverlightProjectedMove::Water)
            {
                if (auto* Court = CurrentMode->GetWaterCourt())
                {
                    Player->ActiveProjectedAttack = ReleaseProjectedFront<ARiverlightWaterStream>(*Source, *Court, Release, Aim, OnOutcome);
                }
            }
            else if (Release.Move == ERiverlightProjectedMove::Pressure)
            {
                if (auto* Court = CurrentMode->GetPressureCourt())
                {
                    Player->ActiveProjectedAttack = ReleaseProjectedFront<ARiverlightPressureFront>(*Source, *Court, Release, Aim, OnOutcome);
                }
            }
            else if (auto* Court = CurrentMode->GetSlashCourse())
            {
                Player->ActiveProjectedAttack = ReleaseProjectedFront<ARiverlightProjectedSlash>(*Source, *Court, Release, Aim, OnOutcome);
            }
        }))
    {
        SetTimedFeedback(bWater ? TEXT("Water stream committed.")
            : bPressure ? TEXT("Pressure thrust committed.") : TEXT("Projected slash committed."));
    }
}

void ARiverlightPlayerController::ShowProjectedOutcome(ERiverlightProjectedMove Move, const TCHAR* Outcome)
{
    if (Move == ERiverlightProjectedMove::Water)
    {
        const bool bWatered = FCString::Strcmp(Outcome, TEXT("watered")) == 0;
        const bool bRange = FCString::Strcmp(Outcome, TEXT("range")) == 0;
        SetTimedFeedback(bWatered ? TEXT("The plate caught water. Watch the runoff.")
            : bRange ? TEXT("The water fell short of a surface.")
            : TEXT("The stream met a solid surface."));
        return;
    }
    if (Move == ERiverlightProjectedMove::Pressure)
    {
        const bool bCompare = FCString::Strcmp(Outcome, TEXT("compare")) == 0;
        const bool bImpulse = FCString::Strcmp(Outcome, TEXT("impulse")) == 0;
        const bool bBraced = FCString::Strcmp(Outcome, TEXT("braced")) == 0;
        const bool bRange = FCString::Strcmp(Outcome, TEXT("range")) == 0;
        SetTimedFeedback(bCompare ? TEXT("Loose sled moved. Bolted sled held.")
            : bImpulse ? TEXT("Pressure moved the loose sled.")
            : bBraced ? TEXT("The bolted sled held.")
            : bRange ? TEXT("The pressure front dissipated.")
            : TEXT("The pressure front met a solid obstacle."));
        return;
    }
    FString Result;
    if (FCString::Strcmp(Outcome, TEXT("cut")) == 0)
    {
        Result = TEXT("Panel split. The center path is open.");
    }
    else if (FCString::Strcmp(Outcome, TEXT("score")) == 0)
    {
        Result = TEXT("Stone scored. Align the ribbon across the middle.");
    }
    else if (FCString::Strcmp(Outcome, TEXT("range")) == 0)
    {
        Result = TEXT("The ribbon faded without a contact.");
    }
    else
    {
        Result = TEXT("The ribbon stopped at the first obstacle.");
    }
    SetTimedFeedback(MoveTemp(Result));
}

bool ARiverlightPlayerController::RouteStandardLandingPalmStrike(ERiverlightDojoStrike Strike)
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn());
    auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
    if (!Court || !Fighter || !Court->RoutesStandardLandingPalm(*Fighter))
    {
        return false;
    }
    Court->RequestPlayerStrike(*Fighter, Strike);
    return true;
}

void ARiverlightPlayerController::DojoKick()
{
    if (auto* Combat = GetSkyCombat(); Combat && Combat->IsNeonBattle())
    {
        Combat->TryPulse();
        return;
    }
    if (IsStandingAcademyXR())
    {
        return;
    }
    if (RouteStandardLandingPalmStrike(ERiverlightDojoStrike::RoundKick))
    {
        return;
    }
    if (const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>())
    {
        if (Mode->IsClinchLessonEngaged())
        {
            return;
        }
        if (const auto* Drill = Mode->GetEquipment(); Drill && Drill->IsEquipmentEquipped())
        {
            return;
        }
    }
    if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()))
    {
        const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
        const auto* Flight = Fighter->GetDojoFlight();
        if (Mode && Mode->IsKineticTrainingEnabled() && Flight && Flight->IsInFlight())
        {
            Fighter->TryKineticAirFinisher();
            return;
        }
        if (const auto* Rising = Mode ? Mode->GetRisingLesson() : nullptr; Rising && Rising->IsEngaged())
        {
            return;
        }
        auto* Lesson = Mode ? Mode->GetCounterLesson() : nullptr;
        if (!Lesson || !Lesson->RouteStrike(*Fighter, ERiverlightDojoStrike::RoundKick))
        {
            if (auto* Courtyard = Mode ? Mode->GetLiveCourtyard() : nullptr)
            {
                Courtyard->RequestPlayerStrike(*Fighter, ERiverlightDojoStrike::RoundKick);
                return;
            }
            Fighter->TryStrike(ERiverlightDojoStrike::RoundKick);
        }
    }
}

bool ARiverlightPlayerController::IsDesktopSoloRelay() const
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
    const auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn());
    const auto* View = GetAcademyView();
    return IsLocalController() && Fighter && Court && Court->IsAcademyClinchShovePractice(*Fighter)
        && (!View || (!View->IsStandingXR() && !View->IsSimulatedXR()));
}

void ARiverlightPlayerController::StartRisingLesson(FKey Key)
{
    if (Key == EKeys::Gamepad_DPad_Down && IsDesktopSoloRelay())
    {
        DojoClinchAction();
        return;
    }

    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    auto* Lesson = Mode ? Mode->GetRisingLesson() : nullptr;
    auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn());
    if (!Lesson || !Fighter)
    {
        return;
    }
    if (Mode->IsClinchLessonEngaged())
    {
        SetTimedFeedback(TEXT("Press R to leave clinch practice first."));
        return;
    }
    if (const auto* Counter = Mode->GetCounterLesson(); Counter && Counter->IsEngaged())
    {
        SetTimedFeedback(TEXT("Press R to leave counter practice first."));
        return;
    }
    FString Notice = Lesson->RequestTrial(*Fighter);
    if (!Notice.IsEmpty())
    {
        SetTimedFeedback(MoveTemp(Notice));
        return;
    }
    FeedbackUntil = -1;
    if (auto* Instructor = Mode->GetFormsInstructor())
    {
        Instructor->ResetPractice();
    }
}

void ARiverlightPlayerController::DojoCourtyardStrike(FKey Key)
{
    if (auto* Combat = GetSkyCombat(); Combat && Combat->IsNeonBattle())
    {
        if (Key == EKeys::Six) { Combat->TryNeonTap(ERelayTap::LK); }
        else if (Key == EKeys::Seven) { Combat->TryNeonDriveKick(); }
        else if (Key == EKeys::Eight) { Combat->TryNeonTap(ERelayTap::HK); }
        return;
    }
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn());
    if (auto* Courtyard = Mode ? Mode->GetLiveCourtyard() : nullptr; Courtyard && Fighter)
    {
        ERiverlightDojoStrike Strike;
        if (Key == EKeys::Four) { Strike = ERiverlightDojoStrike::LeftPunch; }
        else if (Key == EKeys::Five || (Key == EKeys::Gamepad_RightTrigger
            && (Courtyard->RoutesStandardLandingPalm(*Fighter) || Courtyard->UsesSelectedRelayTaps(*Fighter, true)
                || (Fighter->HasRelayBlade() && Fighter->CanShowRelayBladeControls())
                || (Fighter->HasClinchHold() && Courtyard->IsSelectedSoloClinchPair(*Fighter))
                || (Courtyard->HasRelayGroupRound() && Fighter->CanUseRelayTapStance())))) { Strike = ERiverlightDojoStrike::ChargedPunch; }
        else if (Key == EKeys::Six) { Strike = ERiverlightDojoStrike::Hook; }
        else if (Key == EKeys::Seven && !IsStandingAcademyXR()) { Strike = ERiverlightDojoStrike::FrontKick; }
        else if (Key == EKeys::Eight && !IsStandingAcademyXR()) { Strike = ERiverlightDojoStrike::SideKick; }
        else { return; }
        Courtyard->RequestPlayerStrike(*Fighter, Strike);
    }
}

void ARiverlightPlayerController::DojoRisingStrike(FKey Key)
{
    if (auto* Combat = GetSkyCombat(); Key == EKeys::I && Combat && Combat->IsNeonBattle())
    {
        Combat->TryNeonTap(ERelayTap::HP);
        return;
    }
    if (IsStandingAcademyXR())
    {
        return;
    }
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn());
    if (auto* Courtyard = Mode ? Mode->GetLiveCourtyard() : nullptr; Courtyard && Fighter)
    {
        const bool bLowKick = Key == EKeys::Gamepad_LeftShoulder && IsDesktopSoloRelay()
            && (Fighter->IsStandardRetreatActive() || Courtyard->RoutesStandardLandingPalm(*Fighter)
                || Courtyard->UsesSelectedRelayTaps(*Fighter, true) || (Courtyard->HasRelayGroupRound() && Fighter->CanUseRelayTapStance()));
        Courtyard->RequestPlayerStrike(*Fighter, bLowKick ? ERiverlightDojoStrike::FrontKick : ERiverlightDojoStrike::RisingHand);
        return;
    }
    if (Mode && Mode->IsLaunchPursuitEnabled() && Fighter)
    {
        Fighter->TryRisingHandStrike();
        return;
    }
    auto* Lesson = Mode ? Mode->GetRisingLesson() : nullptr;
    if (!Lesson || !Fighter || (Mode->GetEquipment() && Mode->GetEquipment()->IsEquipmentEquipped())
        || Mode->IsClinchLessonEngaged() || (Mode->GetCounterLesson() && Mode->GetCounterLesson()->IsEngaged()))
    {
        return;
    }
    if (!Lesson->RouteRisingStrike(*Fighter))
    {
        Fighter->TryRisingHandStrike();
    }
}

void ARiverlightPlayerController::StartClinchLesson()
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    auto* Lesson = Mode ? Mode->GetClinchLesson() : nullptr;
    auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn());
    if (!Lesson || !Fighter)
    {
        return;
    }
    if (Mode->IsDojoLessonEngaged() && !Lesson->IsEngaged())
    {
        SetTimedFeedback(TEXT("Press R to return to free practice first."));
        return;
    }
    FString Notice = Lesson->RequestTrial(*Fighter);
    if (!Notice.IsEmpty())
    {
        SetTimedFeedback(MoveTemp(Notice));
        return;
    }
    FeedbackUntil = -1;
    if (auto* Instructor = Mode->GetFormsInstructor())
    {
        Instructor->ResetPractice();
    }
}

void ARiverlightPlayerController::DojoClinchAction()
{
    if (auto* Combat = GetSkyCombat(); Combat && Combat->IsNeonBattle())
    {
        SetTimedFeedback(Combat->TryNeonGrab());
        return;
    }
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    auto* Lesson = Mode ? Mode->GetClinchLesson() : nullptr;
    auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn());
    if (auto* Courtyard = Mode ? Mode->GetLiveCourtyard() : nullptr; Courtyard && Fighter)
    {
        if (Fighter->HasRelayWeight())
        {
            SetTimedFeedback(TEXT("E / D-pad Right  Throw the relay weight to free your hand"));
            return;
        }
        if (Fighter->HasClinchHold())
        {
            Fighter->TryClinchThrow();
        }
        else
        {
            Courtyard->PreparePlayerAttack(*Fighter);
            Fighter->TryClinchReach();
        }
        return;
    }
    if (Lesson && Fighter && !Lesson->RouteClinch(*Fighter) && !Mode->IsDojoLessonEngaged())
    {
        SetTimedFeedback(TEXT("Press N on the Academy mat to start clinch practice."));
    }
}

void ARiverlightPlayerController::BeginDojoCrouch(FKey Key)
{
    if (Key == EKeys::Gamepad_LeftThumbstick)
    {
        if (const auto* Combat = GetSkyCombat(); Combat && Combat->IsNeonBattle())
        {
            const float Lateral = GetInputAnalogKeyState(EKeys::Gamepad_LeftX);
            if (FMath::Abs(Lateral) >= .6f)
            {
                CounterSlip(Lateral < 0.f ? -1 : 1);
            }
            else
            {
                ToggleFlight();
            }
            return;
        }
    }
    if (IsStandingAcademyXR())
    {
        return;
    }
    if (Key == EKeys::Gamepad_LeftThumbstick && IsDesktopSoloRelay())
    {
        // Sample the gamepad axis only on click so keyboard movement cannot select a step.
        constexpr float LateralStepThreshold = 0.6f;
        const float Lateral = GetInputAnalogKeyState(EKeys::Gamepad_LeftX);
        auto* Fighter = CastChecked<ARiverlightDojoFighter>(GetPawn());
        const int32 Side = FMath::Abs(Lateral) >= LateralStepThreshold ? (Lateral < 0.f ? -1 : 1) : 0;
        const float Forward = GetInputAnalogKeyState(EKeys::Gamepad_LeftY);
        bRelayStickStepAccepted = (Forward <= -.70f && FMath::Abs(Lateral) < .45f
            && Fighter->TryStandardRetreatInput()) || Fighter->TryRelayStickStep(Side);
        if (bRelayStickStepAccepted)
        {
            return;
        }
    }
    SetDojoCrouch(true);
}

void ARiverlightPlayerController::ReleaseDojoCrouch(FKey Key)
{
    if (Key == EKeys::Gamepad_LeftThumbstick && bRelayStickStepAccepted)
    {
        bRelayStickStepAccepted = false;
        return;
    }
    EndDojoCrouch();
}

void ARiverlightPlayerController::EndDojoCrouch()
{
    SetDojoCrouch(false);
}

void ARiverlightPlayerController::SetDojoCrouch(bool bHeld)
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    auto* Lesson = Mode ? Mode->GetRisingLesson() : nullptr;
    auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn());
    if (!Lesson || !Fighter || (bHeld && ((Mode->GetEquipment() && Mode->GetEquipment()->IsEquipmentEquipped())
        || Mode->IsClinchLessonEngaged() || (Mode->GetCounterLesson() && Mode->GetCounterLesson()->IsEngaged()))))
    {
        return;
    }
    if (!Lesson->RouteCrouch(*Fighter, bHeld))
    {
        Fighter->SetDojoCrouch(bHeld);
    }
}

void ARiverlightPlayerController::CounterSlipLeft() { CounterSlip(-1); }
void ARiverlightPlayerController::CounterSlipRight() { CounterSlip(1); }

void ARiverlightPlayerController::CounterSlip(int32 Side)
{
    if (const auto* Combat = GetSkyCombat(); Combat && Combat->IsNeonBattle())
    {
        if (auto* Pilot = Cast<ARiverlightFlightSurveyor>(GetPawn()))
        {
            Pilot->TryNeonSidestep(Side);
        }
        return;
    }
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn());
    if (Fighter && Mode && Mode->GetLiveCourtyard())
    {
        if (Side != -1 || !IsInputKeyDown(EKeys::S) || !Fighter->TryStandardRetreatInput())
        {
            Fighter->TryCounterSlip(Side);
        }
    }
    else if (Fighter && Mode && Mode->GetCounterLesson() && !Mode->IsClinchLessonEngaged())
    {
        Mode->GetCounterLesson()->Slip(*Fighter, Side);
    }
}

void ARiverlightPlayerController::TalkToFormsInstructor()
{
    if (const auto* View = GetAcademyView(); View && (View->UsesSimulatedStrikeInput() || View->IsStandingXR()))
    {
        StepIntoTrackedHandRange(EKeys::Invalid);
        return;
    }
    auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn());
    auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    if (Fighter && Mode && Mode->IsKineticTrainingEnabled())
    {
        Mode->ToggleKineticPartnerGuard(*Fighter);
        return;
    }
    if (auto* Courtyard = Mode ? Mode->GetLiveCourtyard() : nullptr;
        Fighter && Courtyard && Courtyard->ToggleGuidedSpar(*Fighter))
    {
        return;
    }
    auto* Instructor = Mode ? Mode->GetFormsInstructor() : nullptr;
    if (Fighter && Instructor && !Mode->IsDojoLessonEngaged())
    {
        Instructor->Enroll(*Fighter);
    }
}

void ARiverlightPlayerController::EquipBlade()
{
    if (auto* Combat = GetSkyCombat(); Combat && Combat->IsNeonBattle())
    {
        SetTimedFeedback(Combat->ChangeNeonWeapon());
        return;
    }
    if (IsDesktopSoloRelay())
    {
        auto* Fighter = CastChecked<ARiverlightDojoFighter>(GetPawn());
        SetTimedFeedback(Fighter->SetRelayBladeDrawn(true) ? TEXT("Training blade drawn.")
            : TEXT("Draw on the mats while grounded and ready."));
        return;
    }
    if (const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>(); Mode && Mode->GetEquipment()
        && !Mode->IsDojoLessonEngaged())
    {
        Mode->GetEquipment()->Equip(ERiverlightKit::Blade);
    }
}

bool ARiverlightPlayerController::BeginNeonChiInput(FKey Key)
{
    auto* Combat = GetSkyCombat();
    if (!Combat || !Combat->IsNeonBattle())
    {
        return false;
    }
    const auto* Pilot = Cast<ARiverlightFlightSurveyor>(GetPawn());
    if (Pilot && !Pilot->IsNeonXRActive() && !NeonChiInputKey.IsValid() && Combat->BeginNeonChi())
    {
        NeonChiInputKey = Key;
        FeedbackUntil = -1;
    }
    return true;
}

void ARiverlightPlayerController::ReleaseNeonChiInput(FKey Key)
{
    if (!NeonChiInputKey.IsValid() || Key != NeonChiInputKey)
    {
        return;
    }
    NeonChiInputKey = FKey();
    if (auto* Combat = GetSkyCombat(); Combat && Combat->IsNeonBattle() && Combat->IsNeonChiCharging())
    {
        if (const FString Result = Combat->ReleaseNeonChi(); !Result.IsEmpty())
        {
            SetTimedFeedback(Result);
        }
    }
}

void ARiverlightPlayerController::EquipPulse(FKey Key)
{
    if (BeginNeonChiInput(Key))
    {
        return;
    }
    if (const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>(); Mode && Mode->GetEquipment()
        && !Mode->IsDojoLessonEngaged())
    {
        Mode->GetEquipment()->Equip(ERiverlightKit::Pulse);
    }
}

void ARiverlightPlayerController::ClearEquipment()
{
    if (auto* Combat = GetSkyCombat(); Combat && Combat->IsNeonBattle())
    {
        SetTimedFeedback(Combat->ChangeNeonWeapon(true));
        return;
    }
    if (IsDesktopSoloRelay())
    {
        auto* Fighter = CastChecked<ARiverlightDojoFighter>(GetPawn());
        SetTimedFeedback(Fighter->SetRelayBladeDrawn(false) ? TEXT("Training blade lowered.")
            : TEXT("Lower on the mats when grounded and ready."));
        return;
    }
    if (const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>(); Mode && Mode->GetEquipment())
    {
        Mode->GetEquipment()->Equip(ERiverlightKit::None);
    }
}

void ARiverlightPlayerController::VisitCollegeMorning()
{
    if (GetNetMode() != NM_Standalone || !GetWorld()->GetMapName().EndsWith(TEXT("SunlitRuin"))
        || !Cast<ARiverlightSurveyor>(GetPawn()) || bFocusing || HasExplicitAcademyScenario(FCommandLine::Get()))
    {
        return;
    }
    const FString Options = FString(SunlitCourtyardOption) + TEXT("?") + RiverlightCollegeMorning::Option;
    UE_LOG(LogTemp, Display, TEXT("[RiverlightMorning] event=departure input=F4 options=%s"), *Options);
    UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/Maps/AcademyDojo")), true, Options);
}

void ARiverlightPlayerController::VisitFieldGallery()
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    if (GetNetMode() != NM_Standalone || !GetWorld()->GetMapName().EndsWith(TEXT("SunlitRuin")) ||
        !Mode || !Mode->GetGate() || Mode->GetGate()->IsCut() || bFocusing)
    {
        return;
    }
    UE_LOG(LogTemp, Display, TEXT("Riverlight gallery departure source=SunlitRuin input=F6"));
    UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/Maps/QtcFieldStudio")), true,
        TEXT("game=/Script/RiverlightUnreal.RiverlightQtcFieldMode"));
}

void ARiverlightPlayerController::HostLocalHarbor()
{
    EnterLocalHarbor(true);
}

void ARiverlightPlayerController::JoinLocalHarbor()
{
    EnterLocalHarbor(false);
}

void ARiverlightPlayerController::EnterLocalHarbor(bool bHost)
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    if (GetNetMode() == NM_Standalone && Mode && Mode->GetLiveCourtyard() && Mode->HasWaterfront()
        && GetWorld()->URL.HasOption(SunlitCourtyardOption) && CanLeaveAcademy())
    {
        if (auto* Harbor = GetGameInstance()->GetSubsystem<URiverlightLocalHarbor>())
        {
            Harbor->Enter(*this, bHost);
        }
    }
}

void ARiverlightPlayerController::TravelBetweenMaps()
{
    if (!CanLeaveAcademy() || Cast<ARiverlightFlightSurveyor>(GetPawn()) || Cast<ARiverlightTrainingAircraft>(GetPawn()))
    {
        return;
    }
    const bool bInDojo = Cast<ARiverlightDojoFighter>(GetPawn()) != nullptr;
    const FName Destination = bInDojo ? TEXT("/Game/Maps/SunlitRuin") : TEXT("/Game/Maps/AcademyDojo");
    const bool bFromSunlit = !bInDojo && GetNetMode() == NM_Standalone
        && GetWorld()->GetMapName().EndsWith(TEXT("SunlitRuin"));
    UGameplayStatics::OpenLevel(this, Destination, true, bFromSunlit ? SunlitCourtyardOption : TEXT(""));
}

URiverlightAcademyView* ARiverlightPlayerController::GetAcademyView() const
{
    const auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn());
    return Fighter ? Fighter->GetAcademyView() : nullptr;
}

bool ARiverlightPlayerController::TryCycleAcademyView()
{
    if (auto* View = GetAcademyView())
    {
        View->CycleMode();
        return true;
    }
    return false;
}

bool ARiverlightPlayerController::TryRelayGroupSweep()
{
    auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn());
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
    return Fighter && Court && Court->TryRelayGroupSweepInput(*Fighter);
}

void ARiverlightPlayerController::CycleAcademyView(FKey Key)
{
    if (!BeginNeonChiInput(Key) && !TryRelayGroupSweep())
    {
        TryCycleAcademyView();
    }
}

void ARiverlightPlayerController::StepIntoTrackedHandRange(FKey Key)
{
    if (auto* Pilot = Cast<ARiverlightFlightSurveyor>(GetPawn()); Pilot && Pilot->IsNeonXRActive())
    {
        if (Key == EKeys::OculusTouch_Right_Thumbstick_Click || Key == EKeys::ValveIndex_Right_Thumbstick_Click)
        {
            if (auto* Combat = GetSkyCombat())
            {
                const float LeftGrip = FMath::Max(GetInputAnalogKeyState(EKeys::OculusTouch_Left_Grip_Axis),
                    GetInputAnalogKeyState(EKeys::ValveIndex_Left_Grip_Axis));
                if (LeftGrip > .65f) { Combat->TryNeonRailBurst(); }
                else { Combat->TryPulse(); }
            }
        }
        else
        {
            Pilot->PressNeonXRPrimary(Key);
        }
        return;
    }
    auto* View = GetAcademyView();
    const bool bStepped = View && View->StepIntoHandRange();
    if (View && View->IsStandingXR())
    {
        UE_LOG(LogTemp, Display, TEXT("Riverlight PCVR step accepted=%d"), bStepped);
    }
    if (bStepped)
    {
        SetTimedFeedback(TEXT("You stepped into hand range."));
    }
}

void ARiverlightPlayerController::ReleaseTrackedPrimary(FKey Key)
{
    if (auto* Pilot = Cast<ARiverlightFlightSurveyor>(GetPawn()))
    {
        Pilot->ReleaseNeonXRPrimary(Key);
    }
}

bool ARiverlightPlayerController::IsStandingAcademyXR() const
{
    const auto* View = GetAcademyView();
    return View && View->IsStandingXR();
}

void ARiverlightPlayerController::SetSimulatedHand(bool bRight, bool bHeld)
{
    if (auto* View = GetAcademyView())
    {
        View->SetSimulatedHand(bRight, bHeld);
    }
}

void ARiverlightPlayerController::TravelFlightCourt()
{
    if (TryCycleAcademyView() || !CanLeaveAcademy())
    {
        return;
    }
    if (GetSkyCombat())
    {
        TravelSkyCourt();
        return;
    }
    const TCHAR* From = TEXT("AcademyDojo");
    const TCHAR* To = TEXT("CoastalFlightCourt");
    const TCHAR* MapPath = TEXT("/Game/Maps/CoastalFlightCourt");
    if (const auto* Pilot = Cast<ARiverlightFlightSurveyor>(GetPawn()))
    {
        if (!Pilot->CanTravel())
        {
            Status = TEXT("Land on either shore to return to the dojo.");
            FeedbackUntil = GetWorld()->GetTimeSeconds() + 2.5;
            return;
        }
        From = TEXT("CoastalFlightCourt");
        To = TEXT("AcademyDojo");
        MapPath = TEXT("/Game/Maps/AcademyDojo");
    }
    else if (!Cast<ARiverlightDojoFighter>(GetPawn()))
    {
        return;
    }
    UE_LOG(LogTemp, Display, TEXT("Riverlight flight route from=%s to=%s"), From, To);
    UGameplayStatics::OpenLevel(this, FName(MapPath));
}

void ARiverlightPlayerController::TravelCoastalWatch()
{
    auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn());
    if (Fighter && URiverlightEarthJourney::IsAcademyHorizonEnabled(*GetWorld()))
    {
        if (!GetGameInstance()->GetSubsystem<URiverlightEarthJourney>()->DepartAcademy(*Fighter))
        {
            const auto* Flight = Fighter->GetDojoFlight();
            SetTimedFeedback(URiverlightEarthJourney::IsAcademyExpeditionEnabled(*GetWorld()) && Flight && Flight->IsInFlight()
                ? TEXT("Press G to land, then H to head to Coastal Watch.")
                : TEXT("Land and finish your current action before leaving the Academy."));
        }
    }
    else if (Fighter && CanLeaveAcademy() && GetNetMode() == NM_Standalone)
    {
        UGameplayStatics::OpenLevel(this, TEXT("/Game/Maps/CoastalWatch"));
    }
}

ARiverlightSkyCombat* ARiverlightPlayerController::GetSkyCombat() const
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    if (const auto* Flight = GetAcademyFlight(); Mode && Flight && Flight->IsInFlight())
    {
        return Mode->GetAcademyAscentCombat();
    }
    return Mode ? Mode->GetSkyCombat() : nullptr;
}

URiverlightDojoFlight* ARiverlightPlayerController::GetAcademyFlight() const
{
    const auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn());
    return Fighter ? Fighter->GetDojoFlight() : nullptr;
}

bool ARiverlightPlayerController::CanLeaveAcademy()
{
    if (IsStandingAcademyXR())
    {
        return false;
    }
    if (const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>())
    {
        if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()); Fighter && Mode->GetLiveCourtyard()
            && !Mode->GetLiveCourtyard()->CanLeaveRelayGroup(*Fighter))
        {
            SetTimedFeedback(TEXT("Leave the mats or press Left Alt / LT to end the round."));
            return false;
        }
    }
    const auto* Flight = GetAcademyFlight();
    if (Flight && Flight->IsInFlight())
    {
        SetTimedFeedback(TEXT("Land before leaving the Academy."));
        return false;
    }
    return true;
}

void ARiverlightPlayerController::SetTimedFeedback(FString Message)
{
    Status = MoveTemp(Message);
    FeedbackUntil = GetWorld()->GetTimeSeconds() + 2.5;
}

void ARiverlightPlayerController::ToggleSkyPressure()
{
    if (auto* Combat = GetSkyCombat())
    {
        FeedbackUntil = -1;
        if (Combat->IsNeonBattle()) { Combat->TryNeonRailBurst(); }
        else { Combat->TogglePressure(); }
        return;
    }
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn());
    if (Fighter && Mode && Mode->GetCounterLesson())
    {
        if (Mode->IsClinchLessonEngaged())
        {
            SetTimedFeedback(TEXT("Press R to leave clinch practice first."));
            return;
        }
        if (const auto* Rising = Mode->GetRisingLesson(); Rising && Rising->IsEngaged())
        {
            SetTimedFeedback(TEXT("Press R to leave rising practice first."));
            return;
        }
        FString Notice = Mode->GetCounterLesson()->RequestTrial(*Fighter);
        if (!Notice.IsEmpty())
        {
            SetTimedFeedback(MoveTemp(Notice));
        }
        else
        {
            FeedbackUntil = -1;
            if (Mode->GetFormsInstructor())
            {
                Mode->GetFormsInstructor()->ResetPractice();
            }
        }
    }
}

void ARiverlightPlayerController::TravelSkyCourt()
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    if (const auto* Combat = Mode ? Mode->GetSkyCombat() : nullptr; Combat && Combat->IsNeonBattle())
    {
        SetTimedFeedback(TEXT("R resets the siege."));
        return;
    }
    if (GetNetMode() != NM_Standalone || !Mode || !CanLeaveAcademy())
    {
        return;
    }

    if (const auto* Combat = Mode->GetSkyCombat())
    {
        const auto* Pilot = Cast<ARiverlightFlightSurveyor>(GetPawn());
        if (!Pilot || !Pilot->CanTravel() || !HasWalkingFloor(*Pilot))
        {
            SetTimedFeedback(TEXT("Land on the Sky Court to return to the Academy."));
            UE_LOG(LogTemp, Display, TEXT("Riverlight sky route event=transfer_rejected site=course reason=airborne_or_floor"));
            return;
        }
        const bool bCompleted = Combat->HasCompletedTraining();
        const bool bRecorded = bCompleted && URiverlightAcademyRecord::RecordSkyCourtLesson();
        if (bCompleted && !bRecorded)
        {
            SetTimedFeedback(TEXT("The Academy journal could not save. Press Y to retry."));
            return;
        }
        const FGuid& Trip = Mode->GetSkyTrip();
        LogSkyTravel(TEXT("court_depart"), Trip, *Pilot,
            FString::Printf(TEXT(" completed=%d recorded=%d"), bCompleted, bRecorded));
        UGameplayStatics::OpenLevel(this, TEXT("/Game/Maps/AcademyDojo"), true,
            FString::Printf(TEXT("SkyReturn=%s"), *Trip.ToString(EGuidFormats::Digits)));
        return;
    }

    if (const auto* Fighter = Cast<ARiverlightDojoFighter>(GetPawn()); Fighter && HasWalkingFloor(*Fighter))
    {
        const FGuid Trip = FGuid::NewGuid();
        LogSkyTravel(TEXT("academy_depart"), Trip, *Fighter);
        UGameplayStatics::OpenLevel(this, TEXT("/Game/Maps/SkyCourt"), true,
            FString::Printf(TEXT("SkyVisit=%s"), *Trip.ToString(EGuidFormats::Digits)));
    }
}

void ARiverlightPlayerController::BoardOrExitAircraft()
{
    if (auto* Aircraft = Cast<ARiverlightTrainingAircraft>(GetPawn()))
    {
        Aircraft->TryDisembark(*this, Status);
    }
    else if (Cast<ARiverlightFlightSurveyor>(GetPawn()))
    {
        if (const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>(); Mode && Mode->GetTrainingAircraft())
        {
            Mode->GetTrainingAircraft()->TryBoard(*this, Status);
        }
    }
    FeedbackUntil = GetWorld()->GetTimeSeconds() + 2.5;
}

void ARiverlightPlayerController::ToggleFlight()
{
    if (IsStandingAcademyXR())
    {
        return;
    }
    if (auto* Aircraft = Cast<ARiverlightTrainingAircraft>(GetPawn()))
    {
        Aircraft->ToggleLanding();
        return;
    }
    if (auto* Pilot = Cast<ARiverlightFlightSurveyor>(GetPawn()))
    {
        Status.Reset();
        Pilot->ToggleFlight();
    }
    else if (auto* Flight = GetAcademyFlight())
    {
        FeedbackUntil = -1;
        Flight->ToggleFlight();
    }
}

void ARiverlightPlayerController::BeginFlightDescent()
{
    if (auto* Aircraft = Cast<ARiverlightTrainingAircraft>(GetPawn()))
    {
        Aircraft->SetDescent(true);
        return;
    }
    if (auto* Pilot = Cast<ARiverlightFlightSurveyor>(GetPawn()))
    {
        Pilot->SetDescentHeld(true);
        return;
    }
    if (auto* Flight = GetAcademyFlight(); Flight && Flight->IsInFlight())
    {
        Flight->SetDescentHeld(true);
        return;
    }
    BeginDojoCrouch(EKeys::Invalid);
}

void ARiverlightPlayerController::EndFlightDescent()
{
    if (auto* Aircraft = Cast<ARiverlightTrainingAircraft>(GetPawn()))
    {
        Aircraft->SetDescent(false);
        return;
    }
    if (auto* Pilot = Cast<ARiverlightFlightSurveyor>(GetPawn()))
    {
        Pilot->SetDescentHeld(false);
        return;
    }
    if (auto* Flight = GetAcademyFlight())
    {
        Flight->SetDescentHeld(false);
    }
    EndDojoCrouch();
}

void ARiverlightPlayerController::BeginFlightBoost()
{
    if (auto* Pilot = Cast<ARiverlightFlightSurveyor>(GetPawn()))
    {
        Pilot->SetBoostHeld(true);
    }
    else if (auto* Flight = GetAcademyFlight())
    {
        Flight->SetBoostHeld(true);
    }
}

void ARiverlightPlayerController::EndFlightBoost()
{
    if (auto* Pilot = Cast<ARiverlightFlightSurveyor>(GetPawn()))
    {
        Pilot->SetBoostHeld(false);
    }
    else if (auto* Flight = GetAcademyFlight())
    {
        Flight->SetBoostHeld(false);
    }
}

void ARiverlightPlayerController::BeginFlightBrake()
{
    if (auto* Aircraft = Cast<ARiverlightTrainingAircraft>(GetPawn()))
    {
        Aircraft->SetBrake(true);
        return;
    }
    if (auto* Pilot = Cast<ARiverlightFlightSurveyor>(GetPawn()))
    {
        Pilot->SetBrakeHeld(true);
    }
    else if (auto* Flight = GetAcademyFlight())
    {
        Flight->SetBrakeHeld(true);
    }
}

void ARiverlightPlayerController::EndFlightBrake()
{
    if (auto* Aircraft = Cast<ARiverlightTrainingAircraft>(GetPawn()))
    {
        Aircraft->SetBrake(false);
        return;
    }
    if (auto* Pilot = Cast<ARiverlightFlightSurveyor>(GetPawn()))
    {
        Pilot->SetBrakeHeld(false);
    }
    else if (auto* Flight = GetAcademyFlight())
    {
        Flight->SetBrakeHeld(false);
    }
}

void ARiverlightPlayerController::OffsetCharge(float Centimeters)
{
    if (const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>(); Mode && Mode->GetGate() && Mode->GetGate()->IsCut())
    {
        Mode->GetExhibit()->OffsetNegative(Centimeters);
    }
}

void ARiverlightPlayerController::ToggleFrameCapture()
{
    if (FParse::Param(FCommandLine::Get(), TEXT("RiverlightArtStills")))
    {
        FScreenshotRequest::RequestScreenshot(
            FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Screenshots/RiverlightArt.png")), true, true);
        return;
    }
#if CSV_PROFILER
    if (!FParse::Param(FCommandLine::Get(), TEXT("RiverlightProfile")))
    {
        return;
    }
    FCsvProfiler* Profiler = FCsvProfiler::Get();
    if (FCsvProfiler::IsCapturing())
    {
        Profiler->EndCapture();
    }
    else if (!Profiler->IsWritingFile())
    {
        Profiler->BeginCapture(-1, FString(), FString::Printf(TEXT("Riverlight-%s.csv"), *FDateTime::UtcNow().ToString()));
    }
#endif
}

void ARiverlightHUD::DrawHUD()
{
    Super::DrawHUD();
    const auto* Player = Cast<ARiverlightPlayerController>(GetOwningPlayerController());
    if (!Player || !Canvas)
    {
        return;
    }
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    if (const auto* Transit = Mode ? Mode->GetRealmTransit() : nullptr; Transit && Transit->IsInFlight())
    {
        Transit->DrawStatus(*this, *Canvas);
        return;
    }
    if (const auto* Pilot = Cast<ARiverlightSunbreakPilot>(Player->GetPawn()))
    {
        DrawRiverlightSunbreakHUD(*this, *Canvas, *Pilot);
        if (GEngine && Player->HasTimedFeedback())
        {
            DrawText(Player->GetStatus(), FLinearColor::White, 38.f, 124.f, GEngine->GetSmallFont());
        }
        return;
    }
    const bool bExpedition = Mode && URiverlightEarthJourney::IsAcademyExpeditionEnabled(*GetWorld());
    const bool bRevealed = Mode && Mode->GetGate() && Mode->GetGate()->IsCut();
    const bool bFocus = Player->IsFocusing();
    const float Scale = Canvas->SizeY / 1080.0f;
    const float Margin = 29 * Scale;
    const FLinearColor Cream(1.0f, 0.92f, 0.73f);
    const FLinearColor Gold(1.0f, 0.66f, 0.25f);
    const FLinearColor Teal(0.63f, 0.99f, 0.89f);
    const FLinearColor Ink(0.025f, 0.047f, 0.058f, 0.9f);
    UFont* Font = GEngine->GetLargeFont();
    if (const auto* Courtyard = Mode ? Mode->GetLiveCourtyard() : nullptr; Courtyard)
    {
        const auto* Fighter = Cast<ARiverlightDojoFighter>(Player->GetPawn());
        const FString ResidencePrompt = Fighter ? Courtyard->GetResidencePrompt(*Fighter) : FString();
        if (!ResidencePrompt.IsEmpty())
        {
            const float TextX = Margin + 14 * Scale;
            DrawRect(Ink, Margin, Margin, FMath::Min(740.f * Scale, Canvas->SizeX - 2 * Margin), 109 * Scale);
            DrawText(TEXT("College Morning"), Cream, TextX, Margin + 8 * Scale, Font, 1.4f * Scale);
            DrawText(ResidencePrompt, Teal, TextX, Margin + 37 * Scale, Font, 1.02f * Scale);
            DrawText(TEXT("F7 Host Shared College Morning locally   |   F8 Join a local host"),
                Cream, TextX, Margin + 60 * Scale, Font, 0.96f * Scale);
            DrawText(Player->HasTimedFeedback() ? Player->GetStatus() : TEXT("WASD Walk   Mouse Look   F Sunlit Ruin"),
                Gold, TextX, Margin + 82 * Scale, Font, 0.96f * Scale);
            return;
        }
    }
    if (Mode && Mode->GetLiveCourtyard() && Mode->HasWaterfront()
        && GetWorld()->WorldType == EWorldType::Game && GetWorld()->URL.HasOption(SunlitCourtyardOption))
    {
        const auto* Harbor = GetGameInstance()->GetSubsystem<URiverlightLocalHarbor>();
        const float Width = FMath::Min(670.f * Scale, Canvas->SizeX - 2 * Margin);
        const float X = Canvas->SizeX - Margin - Width;
        const float Y = Canvas->SizeY * 0.23f;
        const bool bFeedback = Harbor && !Harbor->GetFeedback().IsEmpty();
        DrawRect(Ink, X, Y, Width, (bFeedback ? 57.f : 29.f) * Scale);
        DrawText(TEXT("Shared Harbor co-op    F7 Host locally    F8 Join locally"),
            Cream, X + 12 * Scale, Y + 4 * Scale, Font, Scale);
        if (bFeedback)
        {
            DrawText(Harbor->GetFeedback(), Teal, X + 12 * Scale, Y + 31 * Scale, GEngine->GetSmallFont(), Scale);
        }
    }
    if (const auto* Courtyard = Mode ? Mode->GetLiveCourtyard() : nullptr;
        Courtyard && (!Player->GetCharacter() || !Mode->IsOnWaterfrontRoute(*Player->GetCharacter())))
    {
        const auto* Fighter = Cast<ARiverlightDojoFighter>(Player->GetPawn());
        const float TextX = Margin + 14 * Scale;
        DrawRect(Ink, Margin, Margin, 300 * Scale, 97 * Scale);
        const bool bRelay = Courtyard->IsOrdinarySoloPractice();
        const auto* View = Fighter ? Fighter->GetAcademyView() : nullptr;
        const bool bRelayPad = Fighter && Courtyard->IsAcademyClinchShovePractice(*Fighter)
            && (!View || (!View->IsStandingXR() && !View->IsSimulatedXR()));
        DrawText(bRelay ? TEXT("Relay Court") : TEXT("Academy Courtyard"), Cream, TextX, Margin + 8 * Scale, Font, 1.38f * Scale);
        DrawText(FString::Printf(TEXT("Health %d"), Fighter ? Fighter->GetHealth() : 0), Teal,
            TextX, Margin + 39 * Scale, Font, 1.05f * Scale);
        const auto* Rival = Courtyard->GetPlayerTarget();
        const bool bFocused = Fighter && Fighter->HasCourtyardFocus();
        const bool bAtResidenceWalkway = Courtyard->IsCollegeMorning() && Fighter
            && Fighter->GetActorLocation().Y < -390.0 && Fighter->GetActorLocation().X < -500.0;
        const bool bAtGroupMarker = bRelay && Fighter && !Mode->GetSlashCourse()
            && !Fighter->IsKineticStyleComparisonEnabled() && !Courtyard->HasRelayGroupRound()
            && Courtyard->IsNearRelayGroupMarker(*Fighter);
        const FString ChallengeStatus = Courtyard->GetChallengeStatus();
        const FString SparringStatus = !ChallengeStatus.IsEmpty() ? ChallengeStatus : bAtResidenceWalkway ? FString(TEXT("Follow the inlays toward Ironreed"))
            : Rival && Rival->GetHealth() > 0
            ? FString::Printf(TEXT("%s %s"), bFocused ? TEXT("Focused on") : TEXT("Sparring with"), *FName::NameToDisplayString(Rival->GetGroundSparId().ToString(), false))
            : FString(TEXT("Approach a sparring partner"));
        DrawText(bRelay && Player->HasTimedFeedback() && !Courtyard->HasRelayGroupRound() ? Player->GetStatus()
            : bAtGroupMarker ? TEXT("Left Alt / LT Start three-rival round  |  Tab / R3 Cycle rival") : SparringStatus, Gold, TextX, Margin + 64 * Scale, Font, 1.05f * Scale);
        const bool bShowGroundKicks = Fighter && Courtyard->IsAcademyClinchShovePractice(*Fighter);
        const bool bBladeDrawn = bRelayPad && Fighter->CanShowRelayBladeControls() && Fighter->HasRelayBlade();
        const TCHAR* JadeguardCue = bBladeDrawn ? Courtyard->GetJadeguardDefenseCue() : nullptr;
        const float PanelHeight = (JadeguardCue ? 151.f : bBladeDrawn ? 128.f : bShowGroundKicks ? 104.f : 80.f) * Scale;
        const float Y = Canvas->SizeY - Margin - PanelHeight;
        DrawRect(Ink, Margin, Y, FMath::Min(790 * Scale, Canvas->SizeX - 2 * Margin), PanelHeight);
        if (bShowGroundKicks)
        {
            const FString GearHint = bRelay && Courtyard->IsNearLiveCombatCamera(*Fighter)
                && Fighter->GetCharacterMovement()->IsFalling()
                ? TEXT("On descent: J / X Palm   K / RB Heel drop")
                : bRelay && Courtyard->IsNearLiveCombatCamera(*Fighter) && Fighter->GetSparringOpponent()
                ? (bRelayPad || Fighter->UsesStandardStepTaps() ? Fighter->GetRelayStepHint()
                    : TEXT("Z / X Step   Tap J / K or Xbox X / RB near the end"))
                : FString::Printf(TEXT("7 Front kick   8 Side kick   9 Armor: %s"), Courtyard->GetRobotName());
            DrawText(GearHint, Cream, TextX, Y + 79 * Scale, Font, 1.07f * Scale);
        }
        const TCHAR* AttackHint = bRelayPad && Fighter->CanShowRelayBladeControls()
            ? (Fighter->HasRelayBlade()
                ? TEXT("Quick J/X/Square   Overhead 5/RT/R2   Return K/RB/R1")
                : TEXT("J Jab   K Round kick   1 / Menu / Options Draw training blade"))
            : TEXT("J Jab   4 Left punch   5 Charged punch   6 Hook   K Round kick   I Rising hand");
        const bool bTapDuel = bRelay && Fighter && (Courtyard->UsesSelectedRelayTaps(*Fighter, true)
            || (Courtyard->HasRelayGroupRound() && Fighter->CanUseRelayTapStance()));
        if (bTapDuel)
        {
            AttackHint = TEXT("LP J / X / Square     HP 5 / RT / R2     LK 7 / LB / L1     HK K / RB / R1");
        }
        DrawText(!bTapDuel && bRelayPad && Fighter->CanUseRelayForms() ? Fighter->GetRelayFormHint() : AttackHint,
            Cream, TextX, Y + 7 * Scale, Font, 1.15f * Scale);
        DrawText(bTapDuel ? TEXT("GRB U / D-pad Down     BLK hold RMB / B / Circle     WASD Move     R Reset")
            : bRelayPad ? TEXT("WASD Move   Space Jump   RMB Guard   U / D-pad Down Grab or Throw   R Reset")
            : TEXT("WASD Move   Space Jump   RMB Guard   Z/X Sidestep   U Grab / Throw   R Reset"),
            Cream, TextX, Y + 32 * Scale, Font, 1.07f * Scale);
        if (bBladeDrawn)
        {
            DrawText(TEXT("Clean Quick links to Overhead or Return   |   Lower 0 / Menu / Options"),
                Cream, TextX, Y + 103 * Scale, Font, 1.0f * Scale);
            if (JadeguardCue)
            {
                DrawText(FString::Printf(TEXT("%s  |  Overhead opens a frontal guard"), JadeguardCue),
                    Gold, TextX, Y + 126 * Scale, Font, 1.0f * Scale);
            }
        }
        const auto* CourtyardFlight = Fighter ? Fighter->GetDojoFlight() : nullptr;
        const bool bInTraverseBay = bRelay && Fighter && Fighter->GetActorLocation().X < -550
            && Fighter->GetActorLocation().Y > 425 && !bFocused;
        const FString FootworkHint = CourtyardFlight && (CourtyardFlight->IsInFlight() || Fighter->CanFollowRisingLaunch())
            ? Fighter->GetLaunchPursuitPrompt()
            : Courtyard->HasRelayGroupRound() ? (Fighter && Courtyard->HasRelayGroupSweepScope(*Fighter)
                ? TEXT("Tab / R3 Cycle rival   Left Alt / LT End   Middle Mouse / Xbox View Group Sweep")
                : TEXT("Tab / R3 Cycle rival   Left Alt / LT End round"))
            : bShowGroundKicks && (bInTraverseBay || (bRelay && Fighter->HasRelayVaultHint())) ? Fighter->GetKineticTraversalHint()
            : !ChallengeStatus.IsEmpty()
            ? (bFocused ? TEXT("Tab / R3 Leave round   W/S Close or widen   A/D Circle")
                : TEXT("Tab / R3 Challenge nearby   T Guided Forms"))
            : bFocused ? TEXT("Tab / R3 Release   W/S Close or widen   A/D Circle")
            : TEXT("Tab / R3 Focus");
        const FString GuardSweepCue = Fighter ? Fighter->GetRelayGuardSweepCue() : FString();
        const FString WallKickoffHint = bShowGroundKicks ? Fighter->GetWallKickoffHint() : FString();
        const FString& TraversalHint = WallKickoffHint.IsEmpty() ? FootworkHint : WallKickoffHint;
        DrawText(GuardSweepCue.IsEmpty() ? TraversalHint : GuardSweepCue, Teal, TextX, Y + 55 * Scale, Font, 1.04f * Scale);
        if (const FString WeightCue = Fighter ? Courtyard->GetRelayWeightCue(*Fighter) : FString(); !WeightCue.IsEmpty())
        {
            const float CueY = Y - (Mode->HasWaterfront() ? 105.f : 69.f) * Scale;
            DrawRect(Ink, Margin, CueY, FMath::Min(500.f * Scale, Canvas->SizeX - 2 * Margin), 25 * Scale);
            DrawText(WeightCue, Teal, TextX, CueY + 4 * Scale, Font, 0.96f * Scale);
        }
        if (Mode->HasWaterfront())
        {
            const float LessonY = Y - 76 * Scale;
            DrawRect(Ink, Margin, LessonY, FMath::Min(680.f * Scale, Canvas->SizeX - 2 * Margin), 29 * Scale);
            DrawText(bRelayPad ? TEXT("Traverse bay: cyan wall / amber deck    Bridge to Mira    F / D-pad Up Return") :
                bRelay ? TEXT("Traverse bay: cyan wall / amber deck    Bridge to Mira    F Return") :
                TEXT("Cross the bridge behind the sparring court to meet Mira.    F Return to Sunlit Ruin"),
                Cream, TextX, LessonY + 5 * Scale, Font, 0.96f * Scale);
        }
        const FString GuidedPrompt = Fighter ? Courtyard->GetGuidedSparPrompt(*Fighter) : FString();
        if (!GuidedPrompt.IsEmpty())
        {
            const float GuidedY = Y - (Mode->HasWaterfront() ? 124.f : 87.f) * Scale;
            DrawRect(Ink, Margin, GuidedY, FMath::Min(790.f * Scale, Canvas->SizeX - 2 * Margin), 44 * Scale);
            DrawText(TEXT("Guided Forms  /  Ironreed"), Gold, TextX, GuidedY + 4 * Scale, Font, 0.92f * Scale);
            DrawText(GuidedPrompt, Cream, TextX, GuidedY + 22 * Scale, Font, 0.98f * Scale);
        }
        const FString HitChoices = Fighter && !bTapDuel ? Courtyard->GetHitBranchPrompt(*Fighter) : FString();
        if (Fighter)
        {
            const FString LandingCue = Courtyard->GetStandardLandingPalmCue(*Fighter);
            if (!LandingCue.IsEmpty())
            {
                const float CueY = Y - 312 * Scale;
                const float Width = FMath::Min(790.f * Scale, Canvas->SizeX - 2 * Margin);
                float TextWidth, TextHeight;
                Canvas->StrLen(Font, LandingCue, TextWidth, TextHeight);
                DrawRect(Ink, Margin, CueY, Width, 24 * Scale);
                DrawText(LandingCue, Gold, TextX, CueY + 4 * Scale, Font,
                    FMath::Min(Scale, FMath::Max(1.f, Width - 28 * Scale) / FMath::Max(1.f, TextWidth)));
            }
        }
        if (bTapDuel)
        {
            const bool bShowMixedFinishers = !Courtyard->HasRelayGroupRound();
            const float StringsY = Y - (bShowMixedFinishers ? 304.f : Mode->HasWaterfront() ? 195.f : 125.f) * Scale;
            const float StringsWidth = FMath::Min(790.f * Scale, Canvas->SizeX - 2 * Margin);
            DrawRect(Ink, Margin, StringsY, StringsWidth, (bShowMixedFinishers ? 131.f : 113.f) * Scale);
            DrawText(TEXT("Clean hits   LP LP LP   |   LP HP LP   |   HP HP HP   |   LP LP HP"), Gold, TextX, StringsY + 3 * Scale, Font, 1.03f * Scale);
            DrawText(Courtyard->HasRelayGroupRound()
                ? TEXT("LK LK LK   |   LK HK LK   |   HK HK HK   |   LK LK HK")
                : TEXT("LK LK LK   |   LK HK LK   |   HK HK HK   |   LK LK HK   |   LK LK HP Lever Uppercut"),
                Gold, TextX, StringsY + 21 * Scale, Font, 1.03f * Scale);
            DrawText(TEXT("Running HK: run at the focused rival from 120-138 cm. Tap K / RB / R1, then HK HK."),
                Cream, TextX, StringsY + 39 * Scale, Font, 0.91f * Scale);
            DrawText(TEXT("Moving HP: run toward the rival from 78-104 cm. Tap 5 / RT / R2, then HP HP."),
                Cream, TextX, StringsY + 56 * Scale, Font, 0.91f * Scale);
            const TCHAR* DefenseCue = Courtyard->HasRelayGroupRound() ? nullptr : Fighter->GetStandardDefenseCue();
            DrawText(Courtyard->HasRelayGroupRound() ? TEXT("Time a block just before contact to earn Guard Sweep.")
                : DefenseCue ? DefenseCue : TEXT("Movement entries need grounded Ready. Aim your run within 30-32 degrees."),
                Cream, TextX, StringsY + 73 * Scale, Font, 0.91f * Scale);
            if (!bShowMixedFinishers)
            {
                const TCHAR* CrossPalm = TEXT("LP LP HK  Cross Palm  |  J J K / X X RB / Square Square R1  |  Same rival, two clean hits");
                float TextWidth, TextHeight;
                Canvas->StrLen(Font, CrossPalm, TextWidth, TextHeight);
                DrawText(CrossPalm, Gold, TextX, StringsY + 91 * Scale, Font,
                    FMath::Min(1.03f * Scale, FMath::Max(1.f, StringsWidth - 28 * Scale) / FMath::Max(1.f, TextWidth)));
            }
            if (bShowMixedFinishers)
            {
                const TCHAR* MixedFinishers = TEXT("HP HP LK  Heel Check   |   HK HK LP  Low Backfist");
                float TextWidth, TextHeight;
                Canvas->StrLen(Font, MixedFinishers, TextWidth, TextHeight);
                DrawText(MixedFinishers, Gold, TextX, StringsY + 91 * Scale, Font,
                    FMath::Min(1.03f * Scale, FMath::Max(1.f, StringsWidth - 28 * Scale) / FMath::Max(1.f, TextWidth)));
                const TCHAR* FourBeat = TEXT("HP HP LP HK   Body Check > Arc Kick   |   Continue on clean hits");
                Canvas->StrLen(Font, FourBeat, TextWidth, TextHeight);
                DrawText(FourBeat, Gold, TextX, StringsY + 109 * Scale, Font,
                    FMath::Min(1.03f * Scale, FMath::Max(1.f, StringsWidth - 28 * Scale) / FMath::Max(1.f, TextWidth)));
            }
        }
        else if (!HitChoices.IsEmpty())
        {
            const float BranchY = Y - 44 * Scale;
            DrawRect(Ink, Margin, BranchY, FMath::Min(790 * Scale, Canvas->SizeX - 2 * Margin), 37 * Scale);
            DrawText(FString(TEXT("Hit  |  Keys   ")) + HitChoices,
                Gold, TextX, BranchY + 8 * Scale, Font, 1.03f * Scale);
        }
        const TCHAR* Cue = Fighter ? Fighter->GetCourtyardClinchCue() : nullptr;
        if (!Cue && Fighter && Fighter->IsGuarding())
        {
            Cue = TEXT("Guard active");
        }
        if (Cue)
        {
            const float CueY = Y - (bTapDuel && !Mode->HasWaterfront() ? 145.f : 44.f) * Scale;
            const TCHAR* StepCue = Fighter ? Fighter->GetClinchStepCue() : nullptr;
            const float Width = FMath::Min((StepCue || bRelayPad ? 790.f : 400.f) * Scale, Canvas->SizeX - 2 * Margin);
            DrawRect(Ink, Margin, CueY - (StepCue ? 22.f * Scale : 0.f), Width, (StepCue ? 59.f : 37.f) * Scale);
            if (StepCue)
            {
                float StepWidth, StepHeight;
                Canvas->StrLen(Font, StepCue, StepWidth, StepHeight);
                const float FitWidth = FMath::Max(1.f, Width - 28.f * Scale);
                DrawText(StepCue, Gold, TextX, CueY - 14 * Scale, Font,
                    FMath::Min(Scale, FitWidth / FMath::Max(1.f, StepWidth)));
                float ChoiceWidth, ChoiceHeight;
                Canvas->StrLen(Font, Cue, ChoiceWidth, ChoiceHeight);
                DrawText(Cue, Teal, TextX, CueY + 8 * Scale, Font,
                    FMath::Min(1.12f * Scale, FitWidth / FMath::Max(1.f, ChoiceWidth)));
            }
            else
            {
                DrawText(Cue, Teal, TextX, CueY + 8 * Scale, Font, 1.12f * Scale);
            }
        }
        return;
    }
    if (const auto* Aircraft = Cast<ARiverlightTrainingAircraft>(Player->GetPawn()))
    {
        const float TextX = Margin + 14 * Scale;
        DrawRect(Ink, Margin, Margin, 460 * Scale, 129 * Scale);
        DrawRect(Gold, Margin, Margin, 3 * Scale, 129 * Scale);
        DrawText(TEXT("Tideglass Trainer"), Cream, TextX, Margin + 8 * Scale, Font, 1.60f * Scale);
        DrawText(FString::Printf(TEXT("Airspeed %.1f m/s   |   Height %.1f m"), Aircraft->GetSpeedMps(),
            Aircraft->GetHeightM()), Teal, TextX, Margin + 48 * Scale, Font, 1.26f * Scale);
        DrawText(Aircraft->GetFlightStatus(), Cream, TextX, Margin + 87 * Scale, Font, 1.18f * Scale);

        const float Y = Canvas->SizeY - 111 * Scale;
        DrawRect(Ink, Margin, Y, FMath::Min(905 * Scale, Canvas->SizeX - 2 * Margin), 82 * Scale);
        DrawRect(Gold, Margin, Y, 3 * Scale, 82 * Scale);
        DrawText(TEXT("W/S  Thrust    A/D  Bank    Space/C  Climb/descend    Ctrl  Brake    G  Land    B  Exit    J  Pulse"),
            Cream, TextX, Y + 9 * Scale, Font, 1.20f * Scale);
        if (const auto* Range = Mode ? Mode->GetAircraftRange() : nullptr)
        {
            DrawText(Player->HasTimedFeedback() ? Player->GetStatus() : Range->GetStatus(*Aircraft),
                Teal, TextX, Y + 41 * Scale, Font, 1.16f * Scale);
            const FVector Sight = Project(Range->GetSightPoint(*Aircraft));
            if (!Aircraft->IsGrounded() && Sight.Z > 0)
            {
                DrawLine(Sight.X - 8 * Scale, Sight.Y, Sight.X + 8 * Scale, Sight.Y, Gold, 2 * Scale);
                DrawLine(Sight.X, Sight.Y - 8 * Scale, Sight.X, Sight.Y + 8 * Scale, Gold, 2 * Scale);
            }
        }
        return;
    }
    const auto* Pilot = Cast<ARiverlightFlightSurveyor>(Player->GetPawn());
    const auto* AscentFighter = Cast<ARiverlightDojoFighter>(Player->GetPawn());
    const auto* AscentFlight = AscentFighter ? AscentFighter->GetDojoFlight() : nullptr;
    const bool bAscentAirborne = AscentFlight && AscentFlight->IsInFlight();
    const auto* SlashCourse = Mode ? Mode->GetSlashCourse() : nullptr;
    const bool bPressureCourse = Mode && Mode->GetPressureCourt();
    const auto* WaterCourse = Mode ? Mode->GetWaterCourt() : nullptr;
    const bool bNearWater = WaterCourse && IsNearWaterCourt(Player->GetPawn());
    if (AscentFighter && (SlashCourse || bPressureCourse || WaterCourse))
    {
        const FVector Sight = Project(Player->GetProjectedAimPoint());
        if (Sight.Z > 0)
        {
            const float Arm = 8 * Scale;
            DrawLine(Sight.X - Arm, Sight.Y, Sight.X - 3 * Scale, Sight.Y, Gold, 2 * Scale);
            DrawLine(Sight.X + 3 * Scale, Sight.Y, Sight.X + Arm, Sight.Y, Gold, 2 * Scale);
            DrawLine(Sight.X, Sight.Y - 3 * Scale, Sight.X, Sight.Y + 3 * Scale, Teal, 2 * Scale);
        }
    }
    if (bNearWater)
    {
        const float Width = FMath::Min(485 * Scale, Canvas->SizeX - 4 * Margin);
        const float X = (Canvas->SizeX - Width) * 0.5f;
        DrawRect(Ink, X, Margin, Width, 41 * Scale);
        DrawLine(X, Margin, X, Margin + 41 * Scale, Teal, 3 * Scale);
        DrawText(WaterCourse->GetReadout(), Cream, X + 12 * Scale, Margin + 10 * Scale, Font, 0.98f * Scale);
    }
    if (const auto* Shelter = Mode ? Mode->GetShelterRoute() : nullptr; Shelter && AscentFighter)
    {
        const float Width = FMath::Min(640 * Scale, Canvas->SizeX - 2 * Margin);
        const float TextX = Margin + 13 * Scale;
        DrawRect(Ink, Margin, Margin, Width, 105 * Scale);
        DrawRect(Shelter->IsComplete() ? Teal : Gold, Margin, Margin, 3 * Scale, 105 * Scale);
        DrawText(FString::Printf(TEXT("Academy Shelter Route   |   You %d   Constructs %d"),
            AscentFighter->GetHealth(), Shelter->GetUnresolvedCount()), Cream, TextX, Margin + 8 * Scale, Font, 1.12f * Scale);
        DrawText(Player->HasTimedFeedback() ? Player->GetStatus() : Shelter->GetRoutePrompt(),
            Teal, TextX, Margin + 36 * Scale, Font, 0.92f * Scale);
        const auto* Circle = Mode->GetCircleSpar();
        const auto* Threat = Circle ? Circle->GetPressureRival() : nullptr;
        if (Threat)
        {
            DrawText(FString::Printf(TEXT("Incoming   %s"), Circle->GetRivalName(*Threat)), Gold,
                TextX, Margin + 57 * Scale, Font, 0.90f * Scale);
        }
        DrawText(Shelter->WantsPressure() ? TEXT("J / K Strike   RMB Guard   Tab Target   R Reset")
            : TEXT("WASD Move   E Interact   R Reset"), Cream, TextX, Margin + 80 * Scale, Font, 0.83f * Scale);
        return;
    }
    if (Mode && Mode->IsLaunchPursuitEnabled() && AscentFighter && Mode->GetDojoRival())
    {
        const auto& Rival = *Mode->GetDojoRival();
        if (Mode->IsKineticTrainingEnabled())
        {
            const float Width = FMath::Min(640 * Scale, Canvas->SizeX - 2 * Margin);
            const float TextX = Margin + 13 * Scale;
            const bool bStyleComparison = AscentFighter->IsKineticStyleComparisonEnabled();
            UTexture2D* StanceIcon = nullptr;
            if (bStyleComparison)
            {
                if (!bLoadedAcademyStanceIcons)
                {
                    bLoadedAcademyStanceIcons = true;
                    AcademyQuickHandsIcon = LoadObject<UTexture2D>(nullptr,
                        TEXT("/Game/Riverlight/Art/Academy/Textures/StanceIcons/T_AcademyQuickHands.T_AcademyQuickHands"));
                    AcademyLongKicksIcon = LoadObject<UTexture2D>(nullptr,
                        TEXT("/Game/Riverlight/Art/Academy/Textures/StanceIcons/T_AcademyLongKicks.T_AcademyLongKicks"));
                }
                StanceIcon = AscentFighter->IsKineticLongKicksSelected() ? AcademyLongKicksIcon.Get() : AcademyQuickHandsIcon.Get();
            }
            const bool bDrawStanceIcon = StanceIcon && StanceIcon->GetResource();
            const bool bTerraceCounter = Mode->IsTerraceCounterActive();
            const TCHAR* TerracePrompt = Mode->GetTerraceCounterPrompt(*AscentFighter);
            const float Height = (bDrawStanceIcon ? 180.f : bStyleComparison ? 165.f : 124.f) * Scale;
            const float PanelHeight = *TerracePrompt ? Height + 25.f * Scale : Height;
            DrawRect(Ink, Margin, Margin, Width, PanelHeight);
            DrawRect(Teal, Margin, Margin, 3 * Scale, PanelHeight);
            DrawText(FString::Printf(TEXT("%s   |   You %d   Partner %d%s"),
                bTerraceCounter ? TEXT("Terrace Counter") : TEXT("Kinetic Courtyard"), AscentFighter->GetHealth(),
                Rival.GetHealth(), Mode->IsKineticPartnerGuarding() ? TEXT("  Guarding") : TEXT("")),
                Cream, TextX, Margin + 8 * Scale, Font, 1.19f * Scale);
            const FString GuardHint = AscentFighter->GetKineticGuardResponseHint();
            const FString ActionHint = bAscentAirborne || AscentFighter->CanFollowRisingLaunch()
                ? AscentFighter->GetLaunchPursuitPrompt() : AscentFighter->GetKineticTraversalHint();
            const FString LessonHint = bTerraceCounter && !bAscentAirborne
                ? TEXT("Hold RMB to block. Tap J late in the block.") : ActionHint;
            DrawText(GuardHint.IsEmpty() ? LessonHint : GuardHint, Teal, TextX, Margin + 36 * Scale, Font, 1.00f * Scale);
            DrawText(bAscentAirborne ? TEXT("J Air strike   K Finish   G Land   WASD Fly")
                : TEXT("Space Jump twice   W + Space at a marked wall"),
                Cream, TextX, Margin + 63 * Scale, Font, 0.84f * Scale);
            DrawText(bAscentAirborne ? TEXT("Space/C Rise/lower   Ctrl Brake   R Reset")
                : bStyleComparison ? TEXT("I Launch   G Pursue   J Attack   K Kick   RMB Guard")
                : TEXT("I Launch   G Pursue   J Jab   K Kick   RMB Guard"),
                Cream, TextX, Margin + 87 * Scale, Font, 0.84f * Scale);
            if (!bAscentAirborne)
            {
                DrawText(bTerraceCounter ? TEXT("Q Request a round kick   E Leave   R Reset") : AscentFighter->IsKineticGuardResponseEnabled()
                    ? TEXT("Q Partner attacks   T Partner guard   R Reset") : TEXT("T Partner guard   R Reset"),
                    Cream, TextX, Margin + 105 * Scale, Font, 0.76f * Scale);
            }
            if (bStyleComparison)
            {
                float StyleTextX = TextX;
                if (bDrawStanceIcon)
                {
                    const float IconSize = 32.f * Scale;
                    Canvas->K2_DrawTexture(StanceIcon, FVector2D(TextX, Margin + 119.f * Scale),
                        FVector2D(IconSize, IconSize), FVector2D::ZeroVector);
                    StyleTextX += 40.f * Scale;
                }
                DrawText(AscentFighter->GetKineticStyleHint(), Teal, StyleTextX,
                    Margin + (bDrawStanceIcon ? 125.f : 122.f) * Scale, Font, Scale);
                DrawText(TEXT("Left Alt / LT Switch   J / X Attack   RMB / B Guard"),
                    Cream, TextX, Margin + (bDrawStanceIcon ? 155.f : 143.f) * Scale, Font, 0.76f * Scale);
            }
            if (*TerracePrompt)
            {
                DrawText(TerracePrompt, Teal, TextX, Margin + Height + 2.f * Scale, Font, 0.90f * Scale);
            }
            return;
        }
        const auto* View = AscentFighter->GetAcademyView();
        if (View && View->IsStandingXR())
        {
            return;
        }
        const bool bSimulatedStrikes = View && View->UsesSimulatedStrikeInput();
        const FString HeadsetStatus = View ? View->GetHeadsetStatus() : FString();
        const float Width = FMath::Min(585 * Scale, Canvas->SizeX - 2 * Margin);
        const float TextX = Margin + 13 * Scale;
        const float Height = (HeadsetStatus.IsEmpty() ? (View ? 143 : 114) : 168) * Scale;
        DrawRect(Ink, Margin, Margin, Width, Height);
        DrawRect(Gold, Margin, Margin, 3 * Scale, Height);
        const TCHAR* Title = View && View->HasTrackedHandInput() ? TEXT("Tracked Hands") : TEXT("Launch Pursuit");
        DrawText(FString::Printf(TEXT("%s   |   Ironreed %d   Partner %d"), Title,
            AscentFighter->GetHealth(), Rival.GetHealth()), Cream, TextX, Margin + 9 * Scale, Font, 1.24f * Scale);
        DrawText(bSimulatedStrikes && !bAscentAirborne
            ? TEXT("Extend either hand toward the partner") : AscentFighter->GetLaunchPursuitPrompt(),
            Teal, TextX, Margin + 39 * Scale, Font, 1.17f * Scale);
        DrawText(bAscentAirborne ? TEXT("WASD Fly   Ctrl Brake   Space/C Raise/lower   G Land")
            : bSimulatedStrikes ? TEXT("T Step into range   N/M Strike   R Reset")
            : TEXT("WASD Move   I Rising hand   G Lift   J Jab   R Reset"),
            Cream, TextX, Margin + 67 * Scale, Font, 0.86f * Scale);
        if (bAscentAirborne)
        {
            DrawText(FString::Printf(TEXT("%.1f m above mat   |   %s"), AscentFlight->GetHeightM(), *AscentFlight->GetStatus()),
                Teal, TextX, Margin + 89 * Scale, Font, 0.90f * Scale);
        }
        else if (GetWorld()->GetTimeSeconds() - AscentFighter->GetFeedbackTime() < 1.5)
        {
            DrawText(AscentFighter->GetFeedback(), Teal, TextX, Margin + 89 * Scale, Font, 0.90f * Scale);
        }
        if (View)
        {
            const TCHAR* Extra = View->IsSimulatedXR() && !bSimulatedStrikes ? TEXT("   |   N/M Extend hands") : TEXT("");
            DrawText(FString::Printf(TEXT("%s   |   V Change view%s"), View->GetLabel(), Extra),
                Cream, TextX, Margin + 116 * Scale, Font, 0.92f * Scale);
        }
        if (!HeadsetStatus.IsEmpty())
        {
            DrawText(HeadsetStatus, Teal, TextX, Margin + 141 * Scale, Font, 0.91f * Scale);
        }
        return;
    }
    if (Pilot || bAscentAirborne)
    {
        const float TextX = Margin + 14 * Scale;
        const auto* Combat = Mode ? (bAscentAirborne ? Mode->GetAcademyAscentCombat() : Mode->GetSkyCombat()) : nullptr;
        if (Combat && Combat->IsNeonBattle())
        {
            if (Pilot && Pilot->IsNeonXRActive())
            {
                return;
            }
            const float SectionWidth = FMath::Min(590.f * Scale, Canvas->SizeX - 2 * Margin);
            const bool bArrivalHelp = Player->IsJumpLabAvailable() && !Player->IsInputKeyDown(EKeys::F1);
            const float FooterHeight = (bArrivalHelp ? 75.f : 236.f) * Scale;
            const float Bottom = Canvas->SizeY - Margin - FooterHeight;
            const FLinearColor Hot(1.0f, .28f, .24f);
            const FLinearColor Frost(.22f, .92f, 1.0f);

            const int32 ImpactPercent = Pilot ? Pilot->GetNeonHostileImpactPercent() : INDEX_NONE;
            const float CardHeight = (ImpactPercent >= 0 ? 141.f : 116.f) * Scale;
            DrawRect(Ink, Margin, Margin, SectionWidth, CardHeight);
            DrawRect(Frost, Margin, Margin, 3 * Scale, CardHeight);
            DrawText(TEXT("NEON SIEGE"), Cream, TextX, Margin + 10 * Scale, Font, 1.68f * Scale);
            DrawText(FString::Printf(TEXT("Integrity %d    |    Active hostiles %d"),
                Combat->GetPilotHealth(), Combat->GetNeonHostileCount()),
                Cream, TextX, Margin + 50 * Scale, Font, 1.14f * Scale);
            DrawRect(Frost, TextX, Margin + 75 * Scale,
                FMath::Clamp(Combat->GetPilotHealth() / 100.f, 0.f, 1.f) * (SectionWidth - 28 * Scale), 5 * Scale);
            const FString HeadsetNote = Pilot ? Pilot->GetNeonXRStatus() : FString();
            const TCHAR* MoveCue = Combat->GetNeonMoveCue();
            const TCHAR* WeaponGuardCue = Combat->GetNeonWeaponGuardCue();
            const TCHAR* GroundCombatCue = Combat->GetNeonGroundCombatCue();
            const FString ChiCue = Combat->IsNeonChiCharging()
                ? FString::Printf(TEXT("Chi charge %d%%  |  Release to fire"),
                    FMath::RoundToInt(FMath::Clamp(Combat->GetNeonChiCharge(), 0.f, 1.f) * 100.f))
                : Combat->HasBufferedNeonChi() ? FString(TEXT("Chi tap buffered")) : FString();
            const TCHAR* Condition = Combat->GetPilotHealth() <= 0 ? TEXT("Signal lost  |  R / Y to restart")
                : Pilot && Pilot->IsNeonBattleLaunched() ? TEXT("Recovering from impact")
                : Pilot && Pilot->IsNeonWallRunning() ? TEXT("Wall running  |  Drive Kick to strike  |  Jump to rebound")
                : Pilot && (Pilot->IsNeonVaulting() || Pilot->IsNeonMantling())
                    ? (Combat->HasBufferedNeonTraversalStrike() ? TEXT("Strike queued for landing")
                        : Pilot->CanQueueNeonTraversalStrike() ? TEXT("Tap strike to follow up")
                        : Pilot->IsNeonVaulting() ? TEXT("Vaulting") : TEXT("Pulling up"))
                : Pilot && Pilot->IsNeonLedgeTraversing() ? TEXT("Ledge caught  |  Jump to pull up")
                : Pilot && Pilot->IsNeonPursuing() ? Pilot->GetNeonTraversalCue()
                : WeaponGuardCue ? WeaponGuardCue
                : GroundCombatCue ? GroundCombatCue
                : Combat->IsGuardHeld() ? TEXT("Guard raised")
                : Combat->HasNeonGrab() ? TEXT("Hostile held  |  Grab or smash to throw")
                : !ChiCue.IsEmpty() ? *ChiCue
                : Player->HasTimedFeedback() ? *Player->GetStatus()
                : MoveCue ? MoveCue
                : !HeadsetNote.IsEmpty() ? *HeadsetNote
                : Combat->HasNeonWeapon() ? Combat->GetNeonWeaponName()
                : Pilot ? Pilot->GetNeonTraversalCue() : TEXT("Street level");
            DrawText(Condition,
                Combat->GetPilotHealth() > 0 ? Frost : Hot,
                TextX, Margin + 89 * Scale, Font, 1.02f * Scale);
            if (ImpactPercent >= 0)
            {
                DrawText(FString::Printf(TEXT("Last hostile impact %d%%"), ImpactPercent),
                    Cream, TextX, Margin + 113 * Scale, Font, 1.04f * Scale);
            }

            if (bArrivalHelp)
            {
                const float HelpWidth = FMath::Min(725.f * Scale, Canvas->SizeX - 2 * Margin);
                DrawRect(Ink, Margin, Bottom, HelpWidth, FooterHeight);
                DrawRect(Frost, Margin, Bottom, 3 * Scale, FooterHeight);
                DrawText(TEXT("WASD   Move      Space   Jump      G   Lift      Hold F1   All controls"),
                    Cream, TextX, Bottom + 10 * Scale, Font, 1.18f * Scale);
                DrawText(TEXT("Milky Way panorama: ESO/S. Brunier  |  CC BY 4.0  |  Graded for Riverlight"),
                    Frost, TextX, Bottom + 43 * Scale, Font, .92f * Scale);
            }
            else
            {
                const float FooterWidth = FMath::Min(1050.f * Scale, Canvas->SizeX - 2 * Margin);
                DrawRect(Ink, Margin, Bottom, FooterWidth, FooterHeight);
                DrawRect(Hot, Margin, Bottom, 3 * Scale, FooterHeight);
                DrawText(Combat->HasNeonWeapon()
                    ? TEXT("J / LMB / X Weapon light    I / RT Weapon power    RMB / B Guard    U / D-pad Down Grab")
                    : TEXT("J / LMB / X Low punch    I / RT High punch    RMB / B Guard    U / D-pad Down Grab"),
                    Cream, TextX, Bottom + 10 * Scale, Font, 1.16f * Scale);
                DrawText(TEXT("WASD Move    Space / C Up / down    Shift / LT Boost    Ctrl Brake    G / L3 Lift"),
                    Frost, TextX, Bottom + 38 * Scale, Font, 1.03f * Scale);
                DrawText(Combat->HasNeonWeapon()
                    ? TEXT("6 / D-pad Up Low kick    8 / D-pad Right Weapon lift    7 / R3 Drive kick")
                    : TEXT("6 / D-pad Up Low kick    8 / D-pad Right High kick    7 / R3 Drive kick"),
                    Cream, TextX, Bottom + 65 * Scale, Font, 1.10f * Scale);
                DrawText(Combat->HasNeonWeapon()
                    ? TEXT("Hit and tap light again for a return   |   After air re-hit: I Drop / K Drive")
                    : TEXT("Direction + attack aims a fresh strike   |   J J J / J I J / J 6 I   |   6 6 6 / 6 8 6 / 6 J 8"),
                    Frost, TextX, Bottom + 89 * Scale, Font, .99f * Scale);
                DrawText(TEXT("K / E / RB Smash    Q / D-pad Left Pursue    A / LB Climb / descend    R / Y Restart"),
                    Cream, TextX, Bottom + 113 * Scale, Font, 1.03f * Scale);
                DrawText(TEXT("Boost + Jump along a wall to run    Jump toward a wall to rebound"),
                    Frost, TextX, Bottom + 139 * Scale, Font, .99f * Scale);
                DrawText(TEXT("Z / X Sidestep    |    L3 + stick left / right    |    Jump at amber hurdles and ledges"),
                    Frost, TextX, Bottom + 158 * Scale, Font, .90f * Scale);
                DrawText(TEXT("2 / View / Create Chi    Tap to fire    Hold to charge"),
                    Frost, TextX, Bottom + 177 * Scale, Font, .90f * Scale);
                DrawText(TEXT("1 / LB + D-pad Right Cycle weapon    0 Stow"),
                    Frost, TextX, Bottom + 196 * Scale, Font, .93f * Scale);
                DrawText(TEXT("Milky Way panorama: ESO/S. Brunier  |  CC BY 4.0  |  Graded for Riverlight"),
                    Cream, TextX, Bottom + 215 * Scale, Font, .86f * Scale);
            }

            TArray<FString> BattleLines;
            const FString BattleStatus = Combat->GetCombatStatus();
            BattleStatus.ParseIntoArrayLines(BattleLines, true);
            Player->AppendJumpLabLines(BattleLines);
            const float IntelWidth = FMath::Min(650.f * Scale, (Canvas->SizeX - 3 * Margin) * .49f);
            const float IntelX = Canvas->SizeX - Margin - IntelWidth;
            const float IntelHeight = (26.f + 27.f * BattleLines.Num()) * Scale;
            DrawRect(Ink, IntelX, Margin, IntelWidth, IntelHeight);
            DrawRect(Hot, IntelX + IntelWidth - 3 * Scale, Margin, 3 * Scale, IntelHeight);
            for (int32 Line = 0; Line < BattleLines.Num(); ++Line)
            {
                float Width, Height;
                Canvas->StrLen(Font, BattleLines[Line], Width, Height);
                const float Fit = FMath::Min(1.13f * Scale, (IntelWidth - 28 * Scale) / FMath::Max(Width, 1.f));
                DrawText(BattleLines[Line], Line == 0 ? Cream : Frost,
                    IntelX + 14 * Scale, Margin + (12 + 27 * Line) * Scale, Font, Fit);
            }

            const float X = Canvas->SizeX * .5f;
            const float Y = Canvas->SizeY * .5f;
            DrawLine(X - 11 * Scale, Y, X - 4 * Scale, Y, Frost, 1.5f * Scale);
            DrawLine(X + 4 * Scale, Y, X + 11 * Scale, Y, Frost, 1.5f * Scale);
            DrawLine(X, Y - 11 * Scale, X, Y - 4 * Scale, Frost, 1.5f * Scale);
            DrawLine(X, Y + 4 * Scale, X, Y + 11 * Scale, Frost, 1.5f * Scale);

            FVector DiveDirection;
            float DiveTime;
            if (Combat->TryReadNeonDiveCue(DiveDirection, DiveTime))
            {
                FVector ViewOrigin;
                FRotator ViewRotation;
                Player->GetPlayerViewPoint(ViewOrigin, ViewRotation);
                const FRotationMatrix View(ViewRotation);
                const double Facing = FVector::DotProduct(DiveDirection, View.GetUnitAxis(EAxis::X));
                if (Facing < .72)
                {
                    const double Side = FVector::DotProduct(DiveDirection, View.GetUnitAxis(EAxis::Y));
                    const double Height = FVector::DotProduct(DiveDirection, View.GetUnitAxis(EAxis::Z));
                    const FVector2D Radial = FVector2D(Side, Facing < 0.0 ? .65 - Facing * .35 : -Height)
                        .GetSafeNormal();
                    const FVector2D Perpendicular(-Radial.Y, Radial.X);
                    const FVector2D Tip = FVector2D(X, Y) + Radial * (78 * Scale);
                    const FVector2D Base = Tip - Radial * (17 * Scale);
                    const FVector2D Left = Base + Perpendicular * (10 * Scale);
                    const FVector2D Right = Base - Perpendicular * (10 * Scale);
                    const bool bCommit = DiveTime <= .18f;
                    const FLinearColor Cue = bCommit ? Hot : Gold;
                    DrawLine(Left.X, Left.Y, Tip.X, Tip.Y, Ink, 8 * Scale);
                    DrawLine(Right.X, Right.Y, Tip.X, Tip.Y, Ink, 8 * Scale);
                    DrawLine(Left.X, Left.Y, Tip.X, Tip.Y, Cue, (bCommit ? 4.f : 3.f) * Scale);
                    DrawLine(Right.X, Right.Y, Tip.X, Tip.Y, Cue, (bCommit ? 4.f : 3.f) * Scale);
                }
            }
            return;
        }
        if (Combat)
        {
            const float PanelWidth = 365 * Scale;
            const float Right = Canvas->SizeX - Margin - PanelWidth;
            const FLinearColor Vermilion(1.f, 0.48f, 0.33f);
            const auto* Armor = AscentFighter ? AscentFighter->FindComponentByClass<URiverlightKeelguard>() : nullptr;
            const bool bArmored = Armor && Armor->IsShowing();
            const float Height = (bArmored ? 143.f : 117.f) * Scale;
            DrawRect(Ink, Margin, Margin, 400 * Scale, Height);
            DrawRect(Teal, Margin, Margin, 3 * Scale, Height);
            const bool bExpeditionFlight = bExpedition && bAscentAirborne;
            DrawText(bExpeditionFlight ? TEXT("Academy Expedition") : bAscentAirborne
                ? TEXT("Academy Ascent") : TEXT("Windward Academy Sky Court"),
                Cream, TextX, Margin + 9 * Scale, Font, 1.48f * Scale);
            DrawText(FString::Printf(TEXT("%s %d  |  Airspeed %.1f m/s  |  Height %.1f m"),
                bExpeditionFlight ? TEXT("Ironreed") : TEXT("Student"), Combat->GetPilotHealth(),
                bAscentAirborne ? AscentFlight->GetAirspeedMps() : Pilot->GetAirspeedMps(),
                bAscentAirborne ? AscentFlight->GetHeightM() : Pilot->GetHeightM()),
                Cream, TextX, Margin + 46 * Scale, Font, 1.09f * Scale);
            DrawRect(Teal, TextX, Margin + 71 * Scale, Combat->GetPilotHealth() * 3.7f * Scale, 6 * Scale);
            DrawText(Combat->IsGuardHeld() ? TEXT("Guard raised") : bAscentAirborne ? AscentFlight->GetStatus() : Pilot->GetFlightStatus(),
                Teal, TextX, Margin + 87 * Scale, Font, 1.03f * Scale);
            if (bArmored)
            {
                DrawText(Armor->IsWorn() ? TEXT("Keelguard outer plate lost") : TEXT("Keelguard shell ready"),
                    Armor->IsWorn() ? Gold : Cream, TextX, Margin + 113 * Scale, Font, 1.03f * Scale);
            }

            DrawRect(Ink, Right, Margin, PanelWidth, 94 * Scale);
            DrawRect(Vermilion, Right, Margin, 3 * Scale, 94 * Scale);
            DrawText(FString::Printf(TEXT("Sparring partner   %d"), Combat->GetRivalHealth()), Cream,
                Right + 14 * Scale, Margin + 9 * Scale, Font, 1.42f * Scale);
            DrawRect(Vermilion, Right + 14 * Scale, Margin + 47 * Scale, Combat->GetRivalHealth() * 3.37f * Scale, 6 * Scale);
            DrawText(FString::Printf(TEXT("Aim assist %s   |   Partner %s"), Combat->IsAimAssisted() ? TEXT("on") : TEXT("off"),
                Combat->IsPressureActive() ? TEXT("pressuring") : TEXT("patrolling")), Teal,
                Right + 14 * Scale, Margin + 63 * Scale, Font, 1.04f * Scale);
            if (Combat->HasCompletedTraining())
            {
                DrawRect(Ink, Right, Margin + 103 * Scale, PanelWidth, 37 * Scale);
                DrawText(bAscentAirborne ? TEXT("Exchange complete. Land to resume ground sparring.")
                    : TEXT("Lesson complete. Land and press Y."), Gold,
                    Right + 14 * Scale, Margin + 110 * Scale, Font, 1.13f * Scale);
            }

            const float PanelHeight = (bExpeditionFlight || SlashCourse ? 120.f : 97.f) * Scale;
            const float PanelY = Canvas->SizeY - Margin - PanelHeight;
            DrawRect(Ink, Margin, PanelY, FMath::Min(887 * Scale, Canvas->SizeX - 2 * Margin), PanelHeight);
            DrawRect(Gold, Margin, PanelY, 3 * Scale, PanelHeight);
            DrawText(bAscentAirborne ? TEXT("WASD Fly   Space/C Up/down   Shift Boost   Ctrl Brake   G Land   R Reset")
                : TEXT("WASD Move   Space/C Up/down   Ctrl Brake   G Lift/land   Y Return   R Reset"),
                Cream, TextX, PanelY + 8 * Scale, Font, 1.22f * Scale);
            DrawText(TEXT("J Close strike   E Focus pulse   RMB Guard   Q Aim assist   P Partner pressure"),
                Cream, TextX, PanelY + 35 * Scale, Font, 1.22f * Scale);
            FString CombatHint = Combat->GetCombatStatus();
            if (bAscentAirborne && AscentFlight->IsTakingOff())
            {
                CombatHint = TEXT("Steering and air strikes engage at hover height.");
            }
            else if (bAscentAirborne && AscentFlight->IsLanding())
            {
                CombatHint = TEXT("G or Space cancels landing assist.");
            }
            DrawText(Player->HasTimedFeedback() ? Player->GetStatus() : CombatHint,
                Teal, TextX, PanelY + 65 * Scale, Font, 1.14f * Scale);
            if (bExpeditionFlight)
            {
                DrawText(TEXT("After landing, press H for Coastal Watch."),
                    Cream, TextX, PanelY + 92 * Scale, Font, 1.04f * Scale);
            }
            else if (SlashCourse)
            {
                DrawText(WaterCourse ? TEXT("3 Water   Middle mouse Thrust   Left Alt Slash   M Shutter")
                    : bPressureCourse ? TEXT("Middle mouse Thrust   Left Alt Slash   M Shutter")
                    : TEXT("Left Alt Projected slash   M Cover shutter"), Cream,
                    TextX, PanelY + 92 * Scale, Font, 1.04f * Scale);
            }

            if (bAscentAirborne || Pilot->IsInFlight())
            {
                FVector CameraPosition;
                FRotator CameraRotation;
                Player->GetPlayerViewPoint(CameraPosition, CameraRotation);
                const FVector Aim = Project(CameraPosition + CameraRotation.Vector() * 1500);
                DrawLine(Aim.X - 8 * Scale, Aim.Y, Aim.X + 8 * Scale, Aim.Y, Cream, 1.5f * Scale);
                DrawLine(Aim.X, Aim.Y - 8 * Scale, Aim.X, Aim.Y + 8 * Scale, Cream, 1.5f * Scale);
                if (Combat->IsAimAssisted() && Combat->HasRival())
                {
                    const FVector RivalPosition = Combat->GetRivalPosition();
                    const FVector ToRival = (RivalPosition - CameraPosition).GetSafeNormal();
                    const FVector Partner = Project(RivalPosition);
                    if (FVector::DotProduct(ToRival, CameraRotation.Vector()) > 0.9f && Partner.Z > 0)
                    {
                        DrawLine(Partner.X - 29 * Scale, Partner.Y - 15 * Scale,
                            Partner.X - 29 * Scale, Partner.Y + 15 * Scale, Gold, 2 * Scale);
                        DrawLine(Partner.X + 29 * Scale, Partner.Y - 15 * Scale,
                            Partner.X + 29 * Scale, Partner.Y + 15 * Scale, Gold, 2 * Scale);
                    }
                }
            }
            return;
        }
        if (!Pilot)
        {
            return;
        }

        DrawRect(Ink, Margin, Margin, 585 * Scale, 177 * Scale);
        DrawRect(Teal, Margin, Margin, 3 * Scale, 177 * Scale);
        DrawText(TEXT("Coastal Flight Court"), Cream, TextX, Margin + 8 * Scale, Font, 1.65f * Scale);
        const double Speed = Pilot->GetAirspeedMps();
        DrawText(FString::Printf(TEXT("Airspeed %.1f m/s   |   Height %.1f m"), Speed, Pilot->GetHeightM()),
            Teal, TextX, Margin + 47 * Scale, Font, 1.28f * Scale);
        const double Entry = Pilot->GetLastBrakeDistanceM() >= 0 ? Pilot->GetLastBrakeEntryMps() : Speed;
        const double Prediction = FMath::Square(Entry) / (2.0 * ARiverlightFlightSurveyor::BrakeDecelerationMps2);
        const FString Brake = Pilot->GetLastBrakeDistanceM() >= 0
            ? FString::Printf(TEXT("Brake at %.1f m/s   |   Model %.2f m   |   Measured %.2f m"),
                Entry, Prediction, Pilot->GetLastBrakeDistanceM())
            : FString::Printf(TEXT("Brake distance at current speed   |   Model %.2f m"), Prediction);
        DrawText(Brake, Cream, TextX, Margin + 79 * Scale, Font, 1.12f * Scale);
        const FString Coast = Pilot->GetLastCoastDistanceM() >= 0
            ? FString::Printf(TEXT("Coast at %.1f m/s   |   Measured %.2f m"),
                Pilot->GetLastCoastEntryMps(), Pilot->GetLastCoastDistanceM())
            : TEXT("Release steering to measure how far you coast.");
        DrawText(Coast, Cream, TextX, Margin + 109 * Scale, Font, 1.12f * Scale);
        DrawText(TEXT("Stopping distance = speed squared / (2 x deceleration)"),
            Teal, TextX, Margin + 140 * Scale, Font, 1.04f * Scale);

        const float PanelY = Canvas->SizeY - 130 * Scale;
        const float PanelWidth = FMath::Min(1055 * Scale, Canvas->SizeX - 2 * Margin);
        DrawRect(Ink, Margin, PanelY, PanelWidth, 101 * Scale);
        DrawRect(Teal, Margin, PanelY, 3 * Scale, 101 * Scale);
        DrawText(Pilot->IsInFlight()
                ? TEXT("WASD  Steer    Space / C  Up / down    Shift  Boost    Ctrl  Brake    G  Land    R  Reset")
                : TEXT("WASD  Walk    Space  Jump    G  Take off    V  Return to dojo    R  Reset"),
            Cream, TextX, PanelY + 8 * Scale, Font, 1.24f * Scale);
        const FString Hint = Player->HasTimedFeedback() ? Player->GetStatus() : Pilot->GetFlightStatus();
        DrawText(Hint, Teal, TextX, PanelY + 42 * Scale, Font, 1.17f * Scale);
        FString NextAction = RiverlightReturnTeleport::GetStatus(*Pilot);
        if (!Pilot->HasLandedOnFarSide() && Pilot->CanTravel() && Mode && Mode->GetTrainingAircraft())
        {
            const double Distance = FVector::Dist2D(Pilot->GetActorLocation(), Mode->GetTrainingAircraft()->GetActorLocation()) / 100;
            if (Distance <= 18)
            {
                NextAction = FString::Printf(TEXT("Tideglass Trainer %.1f m away   |   B  Board from beside the aircraft"), Distance);
            }
        }
        DrawText(NextAction, Cream, TextX, PanelY + 73 * Scale, Font, 1.04f * Scale);
        return;
    }
    if (const auto* Student = Player->GetCharacter(); Mode && Student && Mode->IsOnWaterfrontRoute(*Student))
    {
        const auto* Fighter = Cast<ARiverlightDojoFighter>(Student);
        const auto* Court = Mode->GetLiveCourtyard();
        const FString Climb = Court && Fighter ? Court->GetTideLampClimbHint(*Fighter) : FString();
        const FString Service = Court && Fighter ? (Climb.IsEmpty() ? Court->GetTideLampObjective(*Fighter) : Climb) : FString();
        if (!Service.IsEmpty())
        {
            const bool bEngaged = Climb.IsEmpty() && Court->IsTideLampEncounter(*Fighter);
            const float TextX = Margin + 14 * Scale;
            const float Bottom = Canvas->SizeY - 158 * Scale;
            const float Height = (bEngaged ? 130 : 77) * Scale;
            DrawRect(Ink, Margin, Bottom, FMath::Min(740.f * Scale, Canvas->SizeX - 2 * Margin), Height);
            DrawRect(Teal, Margin, Bottom, 3 * Scale, Height);
            DrawText(Service, Cream, TextX, Bottom + 7 * Scale, Font, 1.07f * Scale);
            if (bEngaged)
            {
                DrawText(TEXT("J / X / Square  Hand   K / RB / R1  Kick   RMB / B / Circle  Guard"),
                    Gold, TextX, Bottom + 32 * Scale, Font, 0.96f * Scale);
                DrawText(TEXT("Tab / R3  Lock   Z/X or side + L3  Step   R / Y / Triangle  Reset"),
                    Cream, TextX, Bottom + 53 * Scale, Font, 0.96f * Scale);
                DrawText(Fighter->GetRelayFormHint(), Teal, TextX, Bottom + 74 * Scale, Font, 0.96f * Scale);
                if (const TCHAR* Step = Fighter->GetRelayStepHint())
                {
                    DrawText(Step, Gold, TextX, Bottom + 95 * Scale, Font, 0.96f * Scale);
                }
            }
            if (Player->HasTimedFeedback())
            {
                DrawText(Player->GetStatus(), Gold, TextX, Bottom + (bEngaged ? 112 : 36) * Scale, Font, 0.94f * Scale);
            }
            return;
        }
        const bool bWorkshop = Mode->IsInTidegateArea(*Student);
        const float TextX = Margin + 14 * Scale;
        DrawRect(Ink, Margin, Margin, 397 * Scale, 75 * Scale);
        DrawRect(Teal, Margin, Margin, 3 * Scale, 75 * Scale);
        DrawText(bWorkshop ? TEXT("Tidegate Workshop") : TEXT("Academy Waterfront"), Cream, TextX, Margin + 7 * Scale, Font, 1.54f * Scale);
        DrawText(bWorkshop ? TEXT("Waterfront   |   Test basin and repair station") : TEXT("Academy footbridge   |   Harbor promenade"),
            Teal, TextX, Margin + 44 * Scale, Font, 1.01f * Scale);

        const float Bottom = Canvas->SizeY - 145 * Scale;
        DrawRect(Ink, Margin, Bottom, FMath::Min(850.f * Scale, Canvas->SizeX - 2 * Margin), 116 * Scale);
        DrawRect(Gold, Margin, Bottom, 3 * Scale, 116 * Scale);
        const FString Hint = Mode->GetWaterfrontHint(*Student);
        const FString Readout = Mode->GetWaterfrontReadout(*Student);
        DrawText(Hint, Cream, TextX, Bottom + 8 * Scale, Font, 1.16f * Scale);
        if (!Readout.IsEmpty())
        {
            DrawText(Readout, Teal, TextX, Bottom + 41 * Scale, Font, 1.08f * Scale);
        }
        if (Player->HasTimedFeedback())
        {
            DrawText(Player->GetStatus(), Gold, TextX, Bottom + (Readout.IsEmpty() ? 43 : 77) * Scale, Font, 1.08f * Scale);
        }
        return;
    }
    if (const auto* Student = Player->GetCharacter(); Mode && Student && Mode->GetBeamGallery()
        && Mode->GetBeamGallery()->IsNearGallery(*Student))
    {
        const auto* Gallery = Mode->GetBeamGallery();
        const bool bAtPad = Gallery->IsAtControls(*Student);
        const float TextX = Margin + 14 * Scale;
        const float Width = FMath::Min(910.f * Scale, Canvas->SizeX - 2 * Margin);
        DrawRect(Ink, Margin, Margin, 335 * Scale, 53 * Scale);
        DrawRect(Teal, Margin, Margin, 3 * Scale, 53 * Scale);
        DrawText(TEXT("Light Gallery"), Cream, TextX, Margin + 8 * Scale, Font, 1.48f * Scale);

        const float Bottom = Canvas->SizeY - 132 * Scale;
        DrawRect(Ink, Margin, Bottom, Width, 104 * Scale);
        DrawRect(Gold, Margin, Bottom, 3 * Scale, 104 * Scale);
        DrawText(bAtPad ? Gallery->GetHint() : TEXT("Walk onto the marked pad by the fixed emitter."),
            Cream, TextX, Bottom + 7 * Scale, Font, 1.15f * Scale);
        if (bAtPad)
        {
            DrawText(Gallery->GetReadout(), Teal, TextX, Bottom + 35 * Scale, Font, 1.08f * Scale);
            const FVector Dot = Project(Gallery->GetAimPoint(*Player));
            if (Dot.Z > 0.0 && Dot.X >= Margin && Dot.X <= Canvas->SizeX - Margin
                && Dot.Y >= Margin && Dot.Y <= Canvas->SizeY - Margin)
            {
                const float Inner = 3.0f * Scale;
                const float Outer = 9.0f * Scale;
                DrawLine(Dot.X - Outer, Dot.Y, Dot.X - Inner, Dot.Y, Gold, 1.8f * Scale);
                DrawLine(Dot.X + Inner, Dot.Y, Dot.X + Outer, Dot.Y, Gold, 1.8f * Scale);
                DrawLine(Dot.X, Dot.Y - Outer, Dot.X, Dot.Y - Inner, Gold, 1.8f * Scale);
                DrawLine(Dot.X, Dot.Y + Inner, Dot.X, Dot.Y + Outer, Gold, 1.8f * Scale);
            }
        }
        if (Player->HasTimedFeedback())
        {
            DrawText(Player->GetStatus(), Gold, TextX, Bottom + 64 * Scale, Font, 1.05f * Scale);
        }
        return;
    }
    if (const auto* Circle = Mode ? Mode->GetCircleSpar() : nullptr;
        Circle && Circle->GetFrontRival() && Circle->GetSideRival())
    {
        const auto* Student = Cast<ARiverlightDojoFighter>(Player->GetPawn());
        if (!Student)
        {
            return;
        }
        const float Width = FMath::Min(306 * Scale, Canvas->SizeX * 0.36f);
        const float Right = Canvas->SizeX - Margin - Width;
        const auto DrawFighter = [&](const ARiverlightDojoFighter& Fighter, const TCHAR* Name, float X, float Y,
            const FLinearColor& Color, bool bSelected)
        {
            DrawRect(Ink, X, Y, Width, 65 * Scale);
            if (bSelected)
            {
                DrawRect(Gold, X, Y, 3 * Scale, 65 * Scale);
            }
            DrawText(FString::Printf(TEXT("%s   %d%s"), Name, Fighter.GetHealth(), bSelected ? TEXT("   TARGET") : TEXT("")),
                bSelected ? Gold : Cream, X + 13 * Scale, Y + 7 * Scale, Font, 1.30f * Scale);
            DrawRect(Color, X + 13 * Scale, Y + 43 * Scale,
                (Width - 26 * Scale) * FMath::Clamp(Fighter.GetHealth() / 100.f, 0.f, 1.f), 7 * Scale);
        };
        const bool bNamedRoster = Circle->UsesNamedRoster();
        DrawFighter(*Student, bNamedRoster ? TEXT("Ironreed") : TEXT("Student"), Margin, Margin, Teal, false);
        const auto* Selected = Circle->GetSelectedRival();
        const FLinearColor Vermilion(1.f, 0.48f, 0.33f);
        const auto& Front = *Circle->GetFrontRival();
        const auto& Side = *Circle->GetSideRival();
        const FLinearColor Indigo(0.62f, 0.64f, 0.94f);
        DrawFighter(Front, Circle->GetRivalName(Front), Right, Margin, bNamedRoster ? Indigo : Vermilion, Selected == &Front);
        DrawFighter(Side, Circle->GetRivalName(Side), Right, Margin + 71 * Scale, Vermilion, Selected == &Side);

        const float HelpY = Margin + 72 * Scale;
        const auto* PressureRival = Circle->GetPressureRival();
        DrawRect(Ink, Margin, HelpY, FMath::Min(480 * Scale, Canvas->SizeX * 0.58f), (PressureRival ? 122 : 93) * Scale);
        DrawText(TEXT("W/S  Advance / retreat     A/D  Circle     Tab  Switch"), Cream,
            Margin + 13 * Scale, HelpY + 8 * Scale, Font, 1.0f * Scale);
        DrawText(TEXT("J/K  Strike     RMB  Guard     Q  Rival pressure     R  Reset"), Cream,
            Margin + 13 * Scale, HelpY + 32 * Scale, Font, 0.97f * Scale);
        const TCHAR* WaitingMessage = bNamedRoster && Selected == &Side
            ? TEXT("Press Q and watch for Neri's opening kick.") : TEXT("Rivals waiting.");
        const FString Status = Player->HasTimedFeedback() ? Player->GetStatus()
            : GetWorld()->GetTimeSeconds() - Student->GetFeedbackTime() < 2.1 ? Student->GetFeedback()
            : Circle->IsPressureActive() ? TEXT("Rivals alternate attacks.") : WaitingMessage;
        DrawText(Status, Teal, Margin + 13 * Scale, HelpY + 61 * Scale, Font, 1.0f * Scale);
        if (PressureRival)
        {
            const FVector Bearing = PressureRival->GetActorLocation() - Student->GetActorLocation();
            const double Angle = FMath::FindDeltaAngleDegrees(Student->GetActorRotation().Yaw, Bearing.Rotation().Yaw);
            const TCHAR* Direction = FMath::Abs(Angle) < 52.0 ? TEXT("ahead") : FMath::Abs(Angle) > 142.0
                ? TEXT("behind you") : Angle < 0.0 ? TEXT("on your left") : TEXT("on your right");
            DrawText(FString::Printf(TEXT("%s attacking %s"), Circle->GetRivalName(*PressureRival), Direction),
                Gold, Margin + 13 * Scale, HelpY + 88 * Scale, Font, 1.0f * Scale);
        }
        return;
    }
    if (const auto* Fighter = Cast<ARiverlightDojoFighter>(Player->GetPawn()); Fighter && Mode && Mode->GetDojoRival())
    {
        const ARiverlightDojoFighter* Rival = Mode->GetDojoRival();
        const float PanelWidth = 310 * Scale;
        const float Right = Canvas->SizeX - Margin - PanelWidth;
        const FLinearColor Vermilion(1.f, 0.48f, 0.33f);
        const auto* Timber = Mode->GetPracticeGate();
        const auto* Ford = Mode->GetPracticeFord();
        const auto* Counter = Mode->GetCounterLesson();
        const bool bAnyaInstructor = Counter && Counter->HasAnyaInstructor();
        const auto* Hem = bAnyaInstructor ? Rival->FindComponentByClass<URiverlightJacketCloth>() : nullptr;
        const FLinearColor RivalAccent = bAnyaInstructor ? Gold : Vermilion;
        DrawRect(Ink, Margin, Margin, PanelWidth, 70 * Scale);
        DrawRect(Ink, Right, Margin, PanelWidth, 70 * Scale);
        const bool bHorizon = URiverlightEarthJourney::IsAcademyHorizonEnabled(*GetWorld());
        DrawText(FString::Printf(TEXT("%s   %d"), bHorizon || Timber || SlashCourse || (bAnyaInstructor && Fighter->HasIronreedAppearance())
            ? TEXT("Ironreed") : TEXT("Student"), Fighter->GetHealth()), Cream,
            Margin + 13 * Scale, Margin + 7 * Scale, Font, 1.42f * Scale);
        DrawText(FString::Printf(TEXT("%s   %d"), bAnyaInstructor ? TEXT("Anya Sedge") : TEXT("Partner"), Rival->GetHealth()), Cream,
            Right + 13 * Scale, Margin + 7 * Scale, Font, 1.42f * Scale);
        DrawRect(Teal, Margin + 13 * Scale, Margin + 46 * Scale, Fighter->GetHealth() * 2.84f * Scale, 8 * Scale);
        DrawRect(RivalAccent, Right + 13 * Scale, Margin + 46 * Scale, Rival->GetHealth() * 2.84f * Scale, 8 * Scale);

        FString PracticePrompt;
        const auto* Rising = Mode->GetRisingLesson();
        const auto* Clinch = Mode->GetClinchLesson();
        const bool bRisingEngaged = Rising && Rising->IsEngaged();
        const bool bCounterEngaged = Counter && Counter->IsEngaged();
        const bool bClinchEngaged = Clinch && Clinch->IsEngaged();
        const bool bShowCounterControls = Counter && !bRisingEngaged && !bClinchEngaged;
        const bool bShowRisingControls = Rising && !bCounterEngaged && !bClinchEngaged;
        const bool bShowClinchControls = Clinch && !bRisingEngaged && !bCounterEngaged;
        bool bAnyaSpeaking = false;
        if (bClinchEngaged)
        {
            PracticePrompt = Clinch->GetPrompt();
        }
        else if (bRisingEngaged)
        {
            PracticePrompt = Rising->GetPrompt();
        }
        else if (bCounterEngaged)
        {
            PracticePrompt = Counter->GetPrompt();
            bAnyaSpeaking = bAnyaInstructor;
        }
        else if (const auto* Instructor = Mode->GetFormsInstructor())
        {
            const auto* Workshop = Mode->GetTidegate();
            PracticePrompt = Instructor->GetPrompt(*Fighter, Workshop && Workshop->HasHarborIncident());
        }
        else if (Ford && Timber && Timber->IsOpen())
        {
            const double Depth = Ford->GetDepthCm(*Fighter);
            if (Depth > 0.5)
            {
                PracticePrompt = FString::Printf(TEXT("Wading   %.0f cm   |   %.1f m/s"), Depth, Fighter->GetVelocity().Size2D() * 0.01);
            }
            else if (Ford->CanUseSluice(*Fighter))
            {
                PracticePrompt = FString::Printf(TEXT("E %s   |   Water level %.0f cm"),
                    Ford->IsSluiceOpen() ? TEXT("close sluice") : TEXT("open sluice"), Ford->GetWaterLevelCm());
            }
            else
            {
                PracticePrompt = TEXT("Cross the ford to reach the sparring partner.");
            }
        }
        else if (Timber)
        {
            PracticePrompt = Timber->IsOpen() ? TEXT("Passage open. Walk through to spar.")
                : FString::Printf(TEXT("Timber screen   %d / %d%s"), Timber->GetIntegrity(), Timber->GetFullIntegrity(),
                    Timber->GetIntegrity() < Timber->GetFullIntegrity() ? TEXT("   |   Step back to kick") : TEXT(""));
        }
        if (PracticePrompt.IsEmpty() && bAnyaInstructor && !bRisingEngaged && !bClinchEngaged)
        {
            PracticePrompt = Counter->GetPrompt();
            bAnyaSpeaking = true;
        }
        const float MiddleWidth = FMath::Min(530 * Scale, Canvas->SizeX - 2.0f * (PanelWidth + Margin + 11 * Scale));
        if (!PracticePrompt.IsEmpty() && MiddleWidth >= 225 * Scale)
        {
            const float Middle = (Canvas->SizeX - MiddleWidth) * 0.5f;
            DrawRect(Ink, Middle, Margin, MiddleWidth, 48 * Scale);
            DrawRect(Gold, Middle, Margin, 3 * Scale, 48 * Scale);
            if (bAnyaSpeaking)
            {
                DrawText(TEXT("Anya Sedge  |  Foundations"), Gold, Middle + 13 * Scale, Margin + 4 * Scale, Font, 0.85f * Scale);
            }
            DrawText(PracticePrompt, Cream, Middle + 13 * Scale, Margin + (bAnyaSpeaking ? 22 : 13) * Scale, Font, 1.02f * Scale);
        }

        const float Y = Margin + 78 * Scale;
        const float HelpWidth = FMath::Min(460 * Scale, Canvas->SizeX * 0.55f - Margin);
        const float HelpHeight = ((Mode->HasWaterfront() ? 99.f : 76.f)
            + 22.0f * (int32(bShowCounterControls) + int32(bShowRisingControls) + int32(bShowClinchControls))) * Scale;
        DrawRect(Ink, Margin, Y, HelpWidth, HelpHeight);
        DrawRect(Teal, Margin, Y, 3 * Scale, HelpHeight);
        const bool bEquipped = Mode->GetEquipment() && Mode->GetEquipment()->IsEquipmentEquipped();
        DrawText(bClinchEngaged ? TEXT("WASD   Set your distance     U   Clinch / throw     R   Reset")
                : bRisingEngaged ? TEXT("Stay on the training mat   |   R Reset")
                : bEquipped ? TEXT("J Use kit   0 Unarmed   RMB Guard   R Reset")
                : TEXT("WASD Steps   J Jab   K Kick   RMB Guard   Q Partner   R Reset"),
            Cream, Margin + 13 * Scale, Y + 7 * Scale, Font, 0.97f * Scale);
        DrawText(bNearWater ? TEXT("3 Water   M Shutter   G Lift")
            : bPressureCourse ? TEXT("Middle mouse Thrust   Left Alt Slash   M Shutter   G Lift")
            : SlashCourse ? TEXT("Left Alt Projected slash   M Cover shutter   G Lift")
            : Ford ? TEXT("J / K Strike   |   E Sluice at either bank   |   R Restore")
            : Timber ? TEXT("J / K Strike timber   |   G Lift into flight   |   R Restore")
            : bExpedition ? TEXT("G Lift into flight   |   H Depart for Coastal Watch")
            : bHorizon ? TEXT("G  Lift into flight   |   H  Coastal Watch")
            : Mode->GetAcademyAscentCombat() ? TEXT("G  Lift into the air above the Academy mat")
            : TEXT("F Ruin   V Coastal flight   H Coastal Watch   Y Sky Court"),
            Cream, Margin + 13 * Scale, Y + 26 * Scale, Font, 0.91f * Scale);
        const double Now = GetWorld()->GetTimeSeconds();
        const ARiverlightDojoFighter* Acting = Fighter->GetFeedbackTime() >= Rival->GetFeedbackTime() ? Fighter : Rival;
        const double Age = Now - Acting->GetFeedbackTime();
        const FString Hint = Player->HasTimedFeedback() ? Player->GetStatus() : Age < 2.1 ? Acting->GetFeedback() : Fighter->IsGuarding()
            ? TEXT("Guard raised   |   Face the incoming strike")
            : Rival->IsPressuring() ? TEXT("Partner attacking   |   Space out attacks or guard")
            : TEXT("Partner waiting   |   WASD steps   Space jumps");
        DrawText(Hint, Teal, Margin + 13 * Scale, Y + 48 * Scale, Font, 0.99f * Scale);
        if (Mode->HasWaterfront())
        {
            DrawText(TEXT("Waterfront   |   Walk across the bridge behind you"), Cream,
                Margin + 13 * Scale, Y + 73 * Scale, Font, 0.91f * Scale);
        }
        if (bShowCounterControls)
        {
            const TCHAR* CounterControls = Hem && Hem->IsTorn() ? TEXT("Jacket seam split   |   R Restore and reset")
                : bCounterEngaged ? TEXT("Z / X   Slip     R   Free practice") : TEXT("P   Start counter practice");
            DrawText(CounterControls, Cream,
                Margin + 13 * Scale, Y + (Mode->HasWaterfront() ? 95 : 73) * Scale, Font, 0.91f * Scale);
        }
        if (bShowRisingControls)
        {
            const float ControlsY = Y + ((Mode->HasWaterfront() ? 95.f : 73.f) + (bShowCounterControls ? 22.f : 0.f)) * Scale;
            DrawText(bRisingEngaged ? TEXT("C   Hold low     I   Rising hand     R   Free practice")
                    : TEXT("L   Duck and rise lesson     C   Crouch     I   Rising hand"),
                Cream, Margin + 13 * Scale, ControlsY, Font, 0.91f * Scale);
        }
        if (bShowClinchControls)
        {
            const float ControlsY = Y + ((Mode->HasWaterfront() ? 95.f : 73.f)
                + 22.f * (int32(bShowCounterControls) + int32(bShowRisingControls))) * Scale;
            DrawText(bClinchEngaged ? TEXT("Step in, reach, then throw once the hold settles")
                : TEXT("N   Clinch and throw lesson"), Cream, Margin + 13 * Scale, ControlsY, Font, 0.91f * Scale);
        }
        if (const ARiverlightEquipmentDrill* Drill = Mode->GetEquipment())
        {
            const float EquipmentY = Y + HelpHeight + 8 * Scale;
            DrawRect(Ink, Margin, EquipmentY, HelpWidth, 70 * Scale);
            DrawRect(Gold, Margin, EquipmentY, 3 * Scale, 70 * Scale);
            DrawText(FString::Printf(TEXT("Equipment lessons   %d / 2"), Drill->GetCompletionCount()),
                Gold, Margin + 15 * Scale, EquipmentY + 5 * Scale, Font, 1.04f * Scale);
            DrawText(Drill->ControlsHint(), Cream, Margin + 15 * Scale, EquipmentY + 24 * Scale, Font, 0.94f * Scale);
            if (Drill->HasAircraftLesson())
            {
                DrawRect(Ink, Right, Margin + 76 * Scale, PanelWidth, 36 * Scale);
                DrawText(TEXT("Aircraft lesson recorded"), Teal, Right + 13 * Scale, Margin + 82 * Scale, Font, 1.08f * Scale);
            }
            if (Drill->HasSkyCourtLesson())
            {
                const float SkyY = Margin + (Drill->HasAircraftLesson() ? 118 : 76) * Scale;
                DrawRect(Ink, Right, SkyY, PanelWidth, 36 * Scale);
                DrawText(TEXT("Sky Court lesson recorded"), Teal, Right + 13 * Scale, SkyY + 6 * Scale, Font, 1.08f * Scale);
            }
            if (Drill->HasOrbitalIntercept())
            {
                const int32 Previous = int32(Drill->HasAircraftLesson()) + int32(Drill->HasSkyCourtLesson());
                const float OrbitY = Margin + (76 + 42 * Previous) * Scale;
                double ClearanceM = 0.0, RadiusM = 0.0;
                const FString OrbitLesson = Drill->GetOrbitalDebrief(ClearanceM, RadiusM)
                    ? FString::Printf(TEXT("Orbit %.1f m clear   |   %.1f m required"), ClearanceM, RadiusM)
                    : TEXT("Earth defense lesson recorded");
                DrawRect(Ink, Right, OrbitY, PanelWidth, 36 * Scale);
                DrawText(OrbitLesson, Teal, Right + 13 * Scale, OrbitY + 6 * Scale, Font, 1.02f * Scale);
            }
            double ShallowSeconds = 0.0, DeepSeconds = 0.0;
            const bool bWaterfrontRecorded = Drill->GetWaterfrontReadings(ShallowSeconds, DeepSeconds);
            const int32 ExistingEntries = int32(Drill->HasAircraftLesson()) + int32(Drill->HasSkyCourtLesson()) + int32(Drill->HasOrbitalIntercept());
            const double BeaconHeight = Drill->GetHorizonBeaconHeightMeters();
            if (BeaconHeight > 0.0)
            {
                const float BeaconY = Margin + (76 + 42 * ExistingEntries) * Scale;
                DrawRect(Ink, Right, BeaconY, PanelWidth, 36 * Scale);
                DrawText(FString::Printf(TEXT("Upper Air survey   %.3f km"), BeaconHeight / 1000.0), Teal,
                    Right + 13 * Scale, BeaconY + 6 * Scale, Font, 1.02f * Scale);
            }
            const int32 PriorJournalEntries = ExistingEntries + int32(BeaconHeight > 0.0);
            if (bWaterfrontRecorded)
            {
                const float WharfY = Margin + (76 + 42 * PriorJournalEntries) * Scale;
                DrawRect(Ink, Right, WharfY, PanelWidth, 55 * Scale);
                DrawText(TEXT("Waterfront lesson recorded"), Teal, Right + 13 * Scale, WharfY + 5 * Scale, Font, 1.01f * Scale);
                DrawText(FString::Printf(TEXT("20 cm %.2f s   |   80 cm %.2f s"), ShallowSeconds, DeepSeconds),
                    Cream, Right + 13 * Scale, WharfY + 28 * Scale, Font, 0.96f * Scale);
            }
            if (Drill->HasCounterLesson())
            {
                const float CounterY = Margin + (76 + 42 * PriorJournalEntries + (bWaterfrontRecorded ? 61 : 0)) * Scale;
                DrawRect(Ink, Right, CounterY, PanelWidth, 36 * Scale);
                DrawText(TEXT("Counter lesson recorded"), Teal, Right + 13 * Scale, CounterY + 6 * Scale, Font, 1.02f * Scale);
            }
            if (Drill->HasTidegateLesson())
            {
                const float TidegateY = Margin + (76 + 42 * (PriorJournalEntries + int32(Drill->HasCounterLesson()))
                    + (bWaterfrontRecorded ? 61 : 0)) * Scale;
                DrawRect(Ink, Right, TidegateY, PanelWidth, 36 * Scale);
                DrawText(TEXT("Tidegate lesson recorded"), Teal, Right + 13 * Scale, TidegateY + 6 * Scale, Font, 1.02f * Scale);
            }
            if (Drill->HasRisingLesson())
            {
                const int32 Previous = PriorJournalEntries + int32(Drill->HasCounterLesson()) + int32(Drill->HasTidegateLesson());
                const float RisingY = Margin + (76 + 42 * Previous + (bWaterfrontRecorded ? 61 : 0)) * Scale;
                DrawRect(Ink, Right, RisingY, PanelWidth, 36 * Scale);
                DrawText(TEXT("Rising counter recorded"), Teal, Right + 13 * Scale, RisingY + 6 * Scale, Font, 1.02f * Scale);
            }
            if (Drill->HasBeamGalleryLesson())
            {
                const int32 Previous = PriorJournalEntries + int32(Drill->HasCounterLesson())
                    + int32(Drill->HasTidegateLesson()) + int32(Drill->HasRisingLesson());
                const float BeamY = Margin + (76 + 42 * Previous + (bWaterfrontRecorded ? 61 : 0)) * Scale;
                DrawRect(Ink, Right, BeamY, PanelWidth, 36 * Scale);
                DrawText(TEXT("Light Gallery recorded"), Teal, Right + 13 * Scale, BeamY + 6 * Scale, Font, 1.02f * Scale);
            }
            if (Drill->HasCoastalTraverseLesson())
            {
                const int32 Previous = PriorJournalEntries + int32(Drill->HasCounterLesson())
                    + int32(Drill->HasTidegateLesson()) + int32(Drill->HasRisingLesson()) + int32(Drill->HasBeamGalleryLesson());
                const float TraverseY = Margin + (76 + 42 * Previous + (bWaterfrontRecorded ? 61 : 0)) * Scale;
                DrawRect(Ink, Right, TraverseY, PanelWidth, 36 * Scale);
                DrawText(TEXT("Coastal Traverse recorded"), Teal, Right + 13 * Scale, TraverseY + 6 * Scale, Font, 1.02f * Scale);
            }
            if (Drill->HasCoastalCourierLesson())
            {
                const int32 Previous = PriorJournalEntries + int32(Drill->HasCounterLesson()) + int32(Drill->HasTidegateLesson())
                    + int32(Drill->HasRisingLesson()) + int32(Drill->HasBeamGalleryLesson()) + int32(Drill->HasCoastalTraverseLesson());
                const float CourierY = Margin + (76 + 42 * Previous + (bWaterfrontRecorded ? 61 : 0)) * Scale;
                DrawRect(Ink, Right, CourierY, PanelWidth, 36 * Scale);
                DrawText(TEXT("Coastal Courier recorded"), Teal, Right + 13 * Scale, CourierY + 6 * Scale, Font, 1.02f * Scale);
            }
            if (Drill->HasClinchLesson())
            {
                const int32 Previous = PriorJournalEntries + int32(Drill->HasCounterLesson()) + int32(Drill->HasTidegateLesson())
                    + int32(Drill->HasRisingLesson()) + int32(Drill->HasBeamGalleryLesson()) + int32(Drill->HasCoastalTraverseLesson())
                    + int32(Drill->HasCoastalCourierLesson());
                const float ClinchY = Margin + (76 + 42 * Previous + (bWaterfrontRecorded ? 61 : 0)) * Scale;
                DrawRect(Ink, Right, ClinchY, PanelWidth, 36 * Scale);
                DrawText(TEXT("Clinch lesson recorded"), Teal, Right + 13 * Scale, ClinchY + 6 * Scale, Font, 1.02f * Scale);
            }
            FVector Aim;
            if (Drill->GetAimPoint(Aim))
            {
                const FVector Dot = Project(Aim);
                if (Dot.Z > 0)
                {
                    DrawLine(Dot.X - 6 * Scale, Dot.Y, Dot.X + 6 * Scale, Dot.Y, Gold, 2.f * Scale);
                    DrawLine(Dot.X, Dot.Y - 6 * Scale, Dot.X, Dot.Y + 6 * Scale, Gold, 2.f * Scale);
                }
            }
            if (Drill->IsEquipmentEquipped() || Drill->GetCompletionCount() > 0)
            {
                DrawText(Drill->GetFeedback(), Teal, Margin + 15 * Scale, EquipmentY + 45 * Scale, Font, 0.91f * Scale);
            }
            if (bExpedition)
            {
                const float LogY = EquipmentY + 78 * Scale;
                const float TextX = Margin + 15 * Scale;
                double RoundTripKm = 0.0, ModelSeconds = 0.0;
                bool bPursuit = false;
                const bool bLunar = Drill->GetLunarJournal(RoundTripKm, ModelSeconds, bPursuit);
                const auto* Armor = Fighter->FindComponentByClass<URiverlightKeelguard>();
                const bool bArmored = Armor && Armor->IsShowing();
                const float LogHeight = (52.f + (bLunar ? 21.f : 0.f) + (bArmored ? 21.f : 0.f)) * Scale;
                DrawRect(Ink, Margin, LogY, HelpWidth, LogHeight);
                DrawRect(Teal, Margin, LogY, 3 * Scale, LogHeight);
                const TCHAR* Title = bPursuit ? TEXT("Lunar pursuit recorded")
                    : bLunar ? TEXT("Lunar survey recorded") : TEXT("Academy Expedition");
                DrawText(Title, Teal, TextX, LogY + 5 * Scale, Font, 1.14f * Scale);
                if (bLunar)
                {
                    DrawText(FString::Printf(TEXT("Modeled round trip   %.0f km   |   %.2f hours"), RoundTripKm, ModelSeconds / 3600.0),
                        Cream, TextX, LogY + 29 * Scale, Font, 0.91f * Scale);
                    DrawText(TEXT("Earth berth filed the Academy journal."), Cream, TextX, LogY + 50 * Scale, Font, 0.91f * Scale);
                }
                else
                {
                    DrawText(TEXT("Coastal terminal   |   U Upper Air survey"),
                        Cream, TextX, LogY + 29 * Scale, Font, 0.91f * Scale);
                }
                if (bArmored)
                {
                    DrawText(Armor->IsWorn() ? TEXT("Keelguard outer plate lost") : TEXT("Keelguard shell ready"),
                        Armor->IsWorn() ? Gold : Cream, TextX, LogY + (bLunar ? 71 : 50) * Scale, Font, 0.91f * Scale);
                }
            }
        }
        if (Age < 0.17 && Acting->HasContactFeedback())
        {
            const FVector Point = Project(Acting->GetContactPoint());
            if (Point.Z > 0)
            {
                const FLinearColor Flash = Acting->WasContactBlocked() ? Teal : Gold;
                const float Radius = (20 + static_cast<float>(Age) * 78) * Scale;
                for (int32 I = 0; I < 7; ++I)
                {
                    const float Angle = (2 * UE_PI / 7) * I;
                    const FVector2D Axis(FMath::Cos(Angle), FMath::Sin(Angle));
                    const FVector2D Origin(Point.X, Point.Y);
                    const FVector2D A = Origin + Axis * Radius * 0.63;
                    const FVector2D B = Origin + Axis * Radius;
                    DrawLine(A.X, A.Y, B.X, B.Y, Flash, 2.f * Scale);
                }
            }
        }
        return;
    }
    DrawRect(Ink, Margin, Margin, FMath::Min(690.f * Scale, Canvas->SizeX - 2 * Margin), 77 * Scale);
    DrawRect(Gold, Margin, Margin, 3 * Scale, 77 * Scale);
    const bool bLatchpoint = RiverlightCyberspace::IsArrival(*GetWorld());
    DrawText(bLatchpoint ? TEXT("Latchpoint") : TEXT("Sunlit Ruin"), Cream, Margin + 14 * Scale, Margin + 6 * Scale, Font, 1.8f * Scale);
    const FString RuinRoutes = FString(bRevealed ? TEXT("Electric dipole") : TEXT("F6  Field Gallery"))
        + (bLatchpoint ? TEXT("   |   F / D-pad Up  Relay Court") : TEXT("   |   F  Academy dojo"))
        + ((GetWorld()->IsNetMode(NM_Standalone) && !HasExplicitAcademyScenario(FCommandLine::Get()))
            ? TEXT("   |   F4  College Morning") : TEXT(""));
    DrawText(RuinRoutes, Teal, Margin + 14 * Scale, Margin + 44 * Scale, Font, 1.16f * Scale);

    const float PanelY = Canvas->SizeY - 100 * Scale;
    DrawRect(Ink, Margin, PanelY, 817 * Scale, 72 * Scale);
    DrawRect(bRevealed ? Teal : Gold, Margin, PanelY, 3 * Scale, 72 * Scale);
    const FString Controls = bRevealed ? TEXT("Q / E  Move negative charge    R  Reset    WASD + mouse  Walk and turn")
        : bFocus ? TEXT("Drag across the stone, then release    RMB  Cancel")
        : TEXT("WASD  Walk    Mouse  Look    Hold LMB, drag, release  Cut    R  Reset");
    DrawText(Controls, Cream, Margin + 14 * Scale, PanelY + 8 * Scale, Font, 1.42f * Scale);
    const FString Hint = Player->GetStatus().IsEmpty() ? TEXT("Aim at one end of the cut before holding LMB.") : Player->GetStatus();
    DrawText(Hint, Teal, Margin + 14 * Scale, PanelY + 39 * Scale, Font, 1.22f * Scale);

    if (bRevealed)
    {
        DrawRect(Ink, Margin, Margin + 86 * Scale, 600 * Scale, 41 * Scale);
        DrawText(Mode->GetExhibit()->GetProbeReadout(), Teal, Margin + 14 * Scale, Margin + 93 * Scale, Font, 1.45f * Scale);
    }
    const float Flash = Player->GetSeamFlash();
    if (bFocus || Flash > 0)
    {
        const FVector2D Start = Player->GetStrokeStart();
        const FVector2D End = Player->GetPointer();
        DrawLine(Start.X, Start.Y, End.X, End.Y, FLinearColor(0.12f, 0.06f, 0.015f, 0.72f), 8 * Scale);
        DrawLine(Start.X, Start.Y, End.X, End.Y, bFocus ? Gold : FLinearColor(1, 0.82f, 0.43f, Flash), (bFocus ? 3 : 5) * Scale);
        DrawRect(Cream, End.X - 2 * Scale, End.Y - 2 * Scale, 4 * Scale, 4 * Scale);
    }
    else if (!bRevealed)
    {
        const FVector2D Center(Canvas->SizeX * 0.5, Canvas->SizeY * 0.5);
        DrawRect(Cream, Center.X - 1.5 * Scale, Center.Y - 1.5 * Scale, 3 * Scale, 3 * Scale);
    }
}
