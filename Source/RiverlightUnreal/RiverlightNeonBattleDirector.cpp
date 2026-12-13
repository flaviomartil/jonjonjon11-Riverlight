#include "RiverlightNeonBattleDirector.h"

#include "Math/RotationMatrix.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RiverlightFlightSurveyor.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "RiverlightNeonBattleCity.h"
#include "RiverlightSkyCombat.h"
#include "Sound/SoundBase.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightNeonBattle, Log, All);

namespace
{
    constexpr int32 AllySlots = 7;
    constexpr int32 MeridianPatrolSlots = 4;
    constexpr int32 SpireGuardSlots = 3;
    constexpr double SpireGuardRadius = 1240.0;
    constexpr double CrowdSanctuaryPadding = 68.0;
    constexpr int32 EnemySlots = 204;
    constexpr int32 MaxImpactPercent = 200;
    constexpr double GroundLinkReachCm = 320.0;

    struct FMixedFinisherWindow
    {
        const TCHAR* Bone;
        float Start;
        float End;
        float ArcRadius;
        double FollowYaw;
    };

    const FMixedFinisherWindow* MixedFinisherWindow(ARiverlightNeonBattleDirector::EStrike Strike)
    {
        using EStrike = ARiverlightNeonBattleDirector::EStrike;
        static constexpr FMixedFinisherWindow Straight{TEXT("hand_r"), 6.0f / 30.0f, 10.0f / 30.0f, 43.0f, 11.0};
        static constexpr FMixedFinisherWindow SideKick{TEXT("ball_l"), .373f, .475f, 68.0f, 13.0};
        switch (Strike)
        {
        case EStrike::DrivingStraight: return &Straight;
        case EStrike::SideKickFinish: return &SideKick;
        default: return nullptr;
        }
    }

    FVector SampleFinisherLimb(const UAnimSequence& Sequence, int32 Bone, float ClipTime)
    {
        const FReferenceSkeleton& Skeleton = Sequence.GetSkeleton()->GetReferenceSkeleton();
        const FAnimExtractContext Context(static_cast<double>(ClipTime));
        FTransform Pose = FTransform::Identity;
        for (int32 Index = Bone; Index != INDEX_NONE; Index = Skeleton.GetParentIndex(Index))
        {
            FTransform Local = Skeleton.GetRefBonePose()[Index];
            Sequence.GetBoneTransform(Local, FSkeletonPoseBoneIndex(Index), Context, false);
            Pose *= Local;
        }
        return Pose.GetLocation();
    }

    double ImpactLaunchScale(int32 Percent, double MaxHorizontalGain)
    {
        return 1.0 + FMath::Clamp(Percent * .01, 0.0, 1.0) * MaxHorizontalGain;
    }

    uint8 GetBodyContactLimit(ARiverlightNeonBattleDirector::EStrike Strike)
    {
        using EStrike = ARiverlightNeonBattleDirector::EStrike;
        switch (Strike)
        {
        case EStrike::Smash:
        case EStrike::GreatOverhead:
            return 5;
        case EStrike::RailBurst:
            return 4;
        case EStrike::DriveKick:
        case EStrike::BoostKick:
        case EStrike::HighWheel:
        case EStrike::SideKickFinish:
        case EStrike::StaffWheel:
        case EStrike::SwordBreak:
        case EStrike::JuggleSlam:
        case EStrike::JuggleDrive:
            return 3;
        case EStrike::JabFinisher:
        case EStrike::DrivingStraight:
        case EStrike::GuardReturn:
        case EStrike::HeelCheck:
        case EStrike::WallRunKick:
            return 2;
        default:
            return 0;
        }
    }
    constexpr int32 CombatFlashSlots = 36;
    constexpr int32 FacadeFlashSlots = 8;
    constexpr int32 FlashSlots = CombatFlashSlots + FacadeFlashSlots;
    constexpr int32 ImpactRingSegments = 12;
    constexpr int32 ImpactRaySegments = 6;
    constexpr int32 HostileSlotEnd = AllySlots + EnemySlots;
    constexpr int32 UnitSlots = HostileSlotEnd + 1;
    constexpr int32 RivalVisualSlots = EnemySlots + 1;

    constexpr double UnitFloor = 94.0;
    constexpr double CityEdge = 17150.0;
    constexpr double CellSize = 185.0;
    constexpr float FixedStep = 1.f / 30.f;
    constexpr int32 ForegroundOutlineSlots = 8;
    constexpr int32 ForegroundOutlineParts = 4;
    constexpr double ForegroundDepthLimit = 370.0;

    struct FDesktopCrowdView
    {
        FVector Eye;
        FRotator Rotation;
        FVector Forward;
        FVector Right;
        FVector Up;
        FVector PilotFocus;

        bool ObscuresFocus(const FVector& Center, const FVector& Focus, double Width, double Height,
            double Hysteresis, bool bKeepLeadBody) const
        {
            const FVector Offset = Center - Eye;
            const FVector FocusOffset = Focus - Eye;
            const double Depth = FVector::DotProduct(Offset, Forward);
            const double FocusDepth = FVector::DotProduct(FocusOffset, Forward);
            const double MaxDepth = bKeepLeadBody ? 142.0 : ForegroundDepthLimit;
            if (FocusDepth < 52.0 || Depth + Width <= 0.0 || Depth > MaxDepth + Hysteresis
                || Depth >= FocusDepth - 22.0 + Hysteresis * .35)
            {
                return false;
            }

            // Measure the obstruction in the view plane at its own depth.
            const double Along = FMath::Clamp(Depth / FocusDepth, 0.0, 1.0);
            const FVector InPlane = Offset - FocusOffset * Along;
            const double X = FVector::DotProduct(InPlane, Right) / (Width + 57.0 * Along + Hysteresis);
            const double Y = FVector::DotProduct(InPlane, Up) / (Height + 90.0 * Along + Hysteresis);
            return X * X + Y * Y <= 1.0;
        }

        FVector ReadableMarker(const FVector& Center, double& Scale) const
        {
            const FVector Offset = Center - Eye;
            const double Depth = FVector::DotProduct(Offset, Forward);
            const double MarkerDepth = FMath::Clamp(Depth, 145.0, ForegroundDepthLimit);
            const double Ratio = MarkerDepth / FMath::Max(Depth, 86.0);
            const double X = FMath::Clamp(FVector::DotProduct(Offset, Right) * Ratio, -.61 * MarkerDepth, .61 * MarkerDepth);
            const double Y = FMath::Clamp(FVector::DotProduct(Offset, Up) * Ratio, -.33 * MarkerDepth, .33 * MarkerDepth);
            Scale = MarkerDepth / 250.0;
            return Eye + Forward * MarkerDepth + Right * X + Up * Y;
        }
    };

    TOptional<FDesktopCrowdView> ReadDesktopCrowdView(const ARiverlightFlightSurveyor& Pilot)
    {
        const UWorld* World = Pilot.GetWorld();
        const UGameInstance* Game = World ? World->GetGameInstance() : nullptr;
        const auto* Controller = Cast<APlayerController>(Pilot.GetController());
        if (!World || World->GetNetMode() != NM_Standalone || !Game || Game->GetNumLocalPlayers() != 1
            || Pilot.IsNeonXRRequested() || !Controller || !Controller->IsLocalController()
            || Controller->GetViewTarget() != &Pilot || !Controller->PlayerCameraManager
            || Controller->PlayerCameraManager->GetCameraCacheTime() <= 0.f)
        {
            return {};
        }
        const FMinimalViewInfo& View = Controller->PlayerCameraManager->GetCameraCacheView();
        const FVector Focus = Pilot.GetActorLocation() + FVector(0, 0, 36.0);
        if (View.Location.ContainsNaN() || View.Rotation.ContainsNaN() || FVector::DistSquared(View.Location, Focus) > FMath::Square(950.0))
        {
            return {};
        }
        const FQuat Basis = View.Rotation.Quaternion();
        return FDesktopCrowdView{View.Location, View.Rotation, Basis.GetForwardVector(), Basis.GetRightVector(),
            Basis.GetUpVector(), Focus};
    }

    const FTransform Hidden(FQuat::Identity, FVector(0, 0, -4100), FVector(.001));

    enum EVisualBatch
    {
        AllyFrame,
        AllyHead,
        AllyLight,
        AllyGold,
        AllyViolet,
        EnemyFrame,
        EnemyHead,
        EnemyLight,
        BulwarkLight,
        GliderLight,
        RivalTrim,
        ForegroundOutline,
        AttackCue,
        BashCue,
        DiveCue,
        Impact,
        ImpactRing,
        ImpactRays,
        FacadeRays,
        PilotShield,
        PursuitMarker,
        ChiCore,
        ChiWake,
        ChiBloom,
        PracticeFrame,
        PracticeHead,
        PracticeGlow,
        VisualBatchCount
    };

    FIntPoint CrowdCell(const FVector& Location)
    {
        return FIntPoint(FMath::FloorToInt(Location.X / CellSize), FMath::FloorToInt(Location.Y / CellSize));
    }
}

ARiverlightNeonBattleDirector::ARiverlightNeonBattleDirector()
{
    PrimaryActorTick.bCanEverTick = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("NeonBattleRoot")));
    Units.SetNum(UnitSlots);
    ForegroundRivals.SetNum(UnitSlots);
    Flashes.SetNum(FlashSlots);
}

void ARiverlightNeonBattleDirector::BeginPlay()
{
    Super::BeginPlay();
    CreatePresentation();
    JabImpact = LoadObject<USoundBase>(nullptr,
        TEXT("/Game/Riverlight/Audio/KineticCourtyard/SW_KineticMedium.SW_KineticMedium"));
    SmashImpact = LoadObject<USoundBase>(nullptr,
        TEXT("/Game/Riverlight/Audio/KineticCourtyard/SW_KineticDownward.SW_KineticDownward"));
    CityImpact = LoadObject<USoundBase>(nullptr,
        TEXT("/Game/Riverlight/Audio/KineticCourtyard/SW_KineticLight.SW_KineticLight"));
}

void ARiverlightNeonBattleDirector::Configure(ARiverlightNeonBattleCity& NewCity)
{
    if (IsValid(City.Get()))
    {
        City->OnFacadeBroken.RemoveAll(this);
    }
    City = &NewCity;
    NewCity.OnFacadeBroken.AddUObject(this, &ThisClass::RecordFacadeEffect);
}

void ARiverlightNeonBattleDirector::BindPilot(ARiverlightFlightSurveyor& NewPilot)
{
    if (Pilot.Get() != &NewPilot)
    {
        Pilot = &NewPilot;
        ResetBattle();
    }
}

void ARiverlightNeonBattleDirector::CreatePresentation()
{
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UMaterialInterface* Alloy = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Riverlight/Art/Cyberspace/M_SectorAlloy.M_SectorAlloy"));
    UMaterialInterface* Emitter = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Riverlight/Art/Cyberspace/M_SectorEmitter.M_SectorEmitter"));
    if (!Cube || !Sphere || !Alloy || !Emitter)
    {
        UE_LOG(LogRiverlightNeonBattle, Error, TEXT("Neon battle is missing cooked presentation assets."));
        return;
    }

    Meshes.SetNum(VisualBatchCount);
    Batches.SetNum(VisualBatchCount);
    CreateBatch(AllyFrame, TEXT("AllyFrames"), *Cube, *Alloy, FLinearColor(.06f, .40f, .41f), AllySlots * 5);
    CreateBatch(AllyHead, TEXT("AllyHelmets"), *Sphere, *Alloy, FLinearColor(.104f, .72f, .70f), AllySlots);
    CreateBatch(AllyLight, TEXT("AllyLight"), *Cube, *Emitter, FLinearColor(.08f, 2.6f, 1.9f), AllySlots);
    CreateBatch(AllyGold, TEXT("AllyGold"), *Cube, *Emitter, FLinearColor(2.7f, 1.5f, .12f), AllySlots);
    CreateBatch(AllyViolet, TEXT("AllyViolet"), *Cube, *Emitter, FLinearColor(1.16f, .45f, 3.2f), AllySlots);
    CreateBatch(EnemyFrame, TEXT("EnemyFrames"), *Cube, *Alloy, FLinearColor(.61f, .07f, .06f), RivalVisualSlots * 5);
    CreateBatch(EnemyHead, TEXT("EnemyHelmets"), *Sphere, *Alloy, FLinearColor(.82f, .18f, .12f), RivalVisualSlots);
    CreateBatch(EnemyLight, TEXT("EnemyLight"), *Cube, *Emitter, FLinearColor(3.4f, .12f, .09f), RivalVisualSlots);
    CreateBatch(BulwarkLight, TEXT("BulwarkLight"), *Cube, *Emitter, FLinearColor(3.2f, .72f, .06f), RivalVisualSlots);
    CreateBatch(GliderLight, TEXT("GliderLight"), *Cube, *Emitter, FLinearColor(3.15f, .10f, 1.28f), RivalVisualSlots);
    CreateBatch(RivalTrim, TEXT("RivalArmor"), *Cube, *Alloy, FLinearColor(.14f, .08f, .11f), RivalVisualSlots * 2);
    CreateBatch(ForegroundOutline, TEXT("ForegroundRivalOutline"), *Cube, *Emitter,
        FLinearColor(1.85f, .55f, .16f), ForegroundOutlineSlots * ForegroundOutlineParts);
    CreateBatch(AttackCue, TEXT("IncomingCues"), *Sphere, *Emitter, FLinearColor(3.4f, 1.35f, .05f), RivalVisualSlots);
    CreateBatch(BashCue, TEXT("IncomingHeavyCues"), *Cube, *Emitter, FLinearColor(3.2f, .58f, .05f), RivalVisualSlots);
    CreateBatch(DiveCue, TEXT("IncomingAirCues"), *Cube, *Emitter, FLinearColor(2.6f, .12f, 1.2f), RivalVisualSlots);
    CreateBatch(Impact, TEXT("KineticImpacts"), *Sphere, *Emitter, FLinearColor(.54f, 1.52f, 2.65f), FlashSlots);
    CreateBatch(ImpactRing, TEXT("ExpandingImpactRings"), *Cube, *Emitter, FLinearColor(.10f, 1.95f, 3.7f),
        CombatFlashSlots * ImpactRingSegments);
    CreateBatch(ImpactRays, TEXT("KineticImpactRays"), *Cube, *Emitter, FLinearColor(.41f, 1.39f, 2.8f),
        CombatFlashSlots * ImpactRaySegments);
    CreateBatch(FacadeRays, TEXT("FacadeRuptureShards"), *Cube, *Emitter, FLinearColor(2.7f, .98f, .16f),
        FacadeFlashSlots * ImpactRingSegments);
    CreateBatch(PilotShield, TEXT("PilotGuard"), *Sphere, *Emitter, FLinearColor(.10f, 1.3f, 2.25f), 1);
    CreateBatch(PursuitMarker, TEXT("PursuitMarker"), *Cube, *Emitter, FLinearColor(.14f, 2.4f, 5.f), 4);
    CreateBatch(ChiCore, TEXT("ChiProjectileCore"), *Sphere, *Emitter, FLinearColor(.41f, 3.65f, 5.f), ChiShotSlots);
    CreateBatch(ChiWake, TEXT("ChiProjectileWake"), *Cube, *Emitter, FLinearColor(.07f, 1.25f, 2.65f), ChiShotSlots);
    CreateBatch(ChiBloom, TEXT("ChargedChiBloom"), *Sphere, *Emitter, FLinearColor(2.90f, .45f, 5.5f), ChiShotSlots + 1);
    CreateBatch(PracticeFrame, TEXT("DojoTrainerFrame"), *Cube, *Alloy, FLinearColor(.11f, .28f, .24f), 5);
    CreateBatch(PracticeHead, TEXT("DojoTrainerHelm"), *Sphere, *Alloy, FLinearColor(.14f, .39f, .34f), 1);
    CreateBatch(PracticeGlow, TEXT("DojoTrainerJade"), *Cube, *Emitter, FLinearColor(.44f, 3.1f, 1.75f), 1);
    bAssetsReady = true;
}

void ARiverlightNeonBattleDirector::CreateBatch(int32 Batch, const TCHAR* Name, UStaticMesh& Mesh,
    UMaterialInterface& Parent, const FLinearColor& Color, int32 Count)
{
    auto* Instances = NewObject<UInstancedStaticMeshComponent>(this, FName(Name));
    AddInstanceComponent(Instances);
    Instances->SetupAttachment(GetRootComponent());
    Instances->SetMobility(EComponentMobility::Movable);
    Instances->SetStaticMesh(&Mesh);
    Instances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Instances->SetGenerateOverlapEvents(false);
    Instances->SetCanEverAffectNavigation(false);
    Instances->SetCastShadow(false);
    if (auto* Material = UMaterialInstanceDynamic::Create(&Parent, Instances))
    {
        Material->SetVectorParameterValue(TEXT("Color"), Color);
        Material->SetScalarParameterValue(TEXT("Metallic"), .42f);
        Material->SetScalarParameterValue(TEXT("Roughness"), .4f);
        Instances->SetMaterial(0, Material);
    }
    auto& Transforms = Batches[Batch].Transforms;
    Transforms.Init(Hidden, Count);
    Instances->AddInstances(Transforms, false, true);
    Instances->RegisterComponent();
    Meshes[Batch] = Instances;
}

bool ARiverlightNeonBattleDirector::IsAlly(int32 Index) const
{
    return Index < AllySlots;
}

bool ARiverlightNeonBattleDirector::IsStanding(int32 Index) const
{
    return Index != GrabbedSlot && Units.IsValidIndex(Index) && Units[Index].bPresent && Units[Index].Health > 0
        && Units[Index].LaunchClock <= 0.f && !Units[Index].bFallingFromSupport;
}

int32 ARiverlightNeonBattleDirector::GetEnemyCount() const
{
    int32 Count = 0;
    for (int32 Index = AllySlots; Index < HostileSlotEnd; ++Index)
    {
        Count += Units[Index].bPresent && Units[Index].Health > 0;
    }
    return Count;
}

FString ARiverlightNeonBattleDirector::GetStatus() const
{
    if (IsDojoTraining() && PilotHealth > 0)
    {
        return FString::Printf(TEXT("RIVERLIGHT DOJO   |   Launch drill\n%s\nClean slams %d"), GetDojoCue(), PracticeCompletions);
    }
    if (PilotHealth > 0 && IsPilotInSpectrumSanctuary())
    {
        FString Sanctuary = TEXT("CONTINUUM SPIRE   |   SANCTUARY\nTwo stairs to the crown   |   Open flight shaft");
        if (Pilot->GetActorLocation().Z < 650.0 && !GetWorld()->URL.HasOption(TEXT("NeonVR")))
        {
            Sanctuary += TEXT("\nF10 / Right Stick Click   Travel to Sunbreak Bay");
        }
        return Sanctuary;
    }
    if (!bSiegeStarted)
    {
        return TEXT("CURRENT EXCHANGE   |   Arrival plaza\nExplore the garden or train at the Dojo.\n"
            "Follow the amber exit marks or attack to start the siege.");
    }
    int32 Allies = 0;
    for (int32 Index = 0; Index < AllySlots; ++Index)
    {
        Allies += Units[Index].bPresent && Units[Index].Health > 0;
    }
    const int32 Broken = IsValid(City.Get()) ? City->GetBrokenCount() : 0;
    const int32 BrokenFrames = IsValid(City.Get()) ? City->GetBrokenFrameCount() : 0;
    const int32 Supports = IsValid(City.Get()) ? City->GetBrokenSupportCount() : 0;
    const FString FrameStatus = BrokenFrames > 0 ? FString::Printf(TEXT("   Frames %d / supports %d"), BrokenFrames, Supports) : FString();
    FString Status = FString::Printf(TEXT("%sWAVE %d   HOSTILES %d   ALLIES %d\nDown %d   Launches %d   Guarded %d   Structures broken %d%s%s\nRail Burst %d%%   P / Menu   |   Rival blocks %d"),
        PilotHealth > 0 ? TEXT("") : TEXT("DOWN | R TO RESTART\n"), Wave, GetEnemyCount(), Allies,
        Defeated, PlayerLaunches, PlayerBlocks, Broken, *FrameStatus, bGuard ? TEXT("   GUARD UP") : TEXT(""), RailCharge, RivalBlocks);
    if (LaunchBodyContacts > 0)
    {
        Status += FString::Printf(TEXT("   |   Body impacts %d"), LaunchBodyContacts);
    }
    if (IsValid(City.Get()) && IsValid(Pilot.Get()) && PilotHealth > 0)
    {
        FString Teaching = City->GetMeridianSpanCue(Pilot->GetActorLocation());
        if (Teaching.IsEmpty())
        {
            Teaching = City->GetLoadPathCue(Pilot->GetActorLocation());
        }
        if (!Teaching.IsEmpty())
        {
            Status += TEXT("\n") + Teaching;
        }
    }
    if (Juggle && ReadJuggleTarget(6.0))
    {
        Status += FString::Printf(TEXT("\n%s"), GetDojoCue());
    }
    else if (ReadLastBreach())
    {
        Status += TEXT("\nBODY BREACH   |   Q / D-pad Left to pursue through a clear opening");
    }
    else if (AirDriveCrossedCueUntil >= Elapsed)
    {
        Status += CanReachMeridianFromCanopy() && !Pilot->IsNeonXRActive()
            ? TEXT("\nOPENING CROSSED   |   Aim toward Meridian and press Q / D-pad Left to climb")
            : TEXT("\nOPENING CROSSED   |   Continue in flight");
    }
    else if (AirDriveBreachCueUntil >= Elapsed)
    {
        Status += AirDriveWeapon == ERiverlightNeonWeapon::Unarmed ? TEXT("\nAIR DRIVE") : TEXT("\nWEAPON BREACH");
        Status += AirDriveOpening && IsValid(Pilot.Get()) && !Pilot->IsNeonXRActive()
            ? TEXT("   |   Aim at the opening and press Q / D-pad Left") : TEXT("   |   Exterior opened");
    }
    return Status;
}

void ARiverlightNeonBattleDirector::ResetBattle()
{
    if (!IsValid(Pilot.Get()))
    {
        return;
    }
    CancelGrab();
    CancelJuggle();
    LastBreachSlot = INDEX_NONE;
    AirDriveLaunchSerial = 0;
    AirDriveWeapon = ERiverlightNeonWeapon::Unarmed;
    AirDriveBreachCueUntil = -1.f;
    AirDriveCrossedCueUntil = -1.f;
    AirDriveOpening.Reset();
    Pilot->CancelNeonPursuit();
    PursuitWaypoint.Reset();
    PracticeResetRemaining = PracticeCompletionRemaining = 0.f;
    PracticeFinisherSerial = 0;
    PracticeCompletions = 0;
    GrabCooldown = 0.f;
    if (IsValid(City.Get()))
    {
        City->ResetDamage();
        City->ReportCanopyCapsuleCollision(*Pilot->GetCapsuleComponent(), TEXT("reset"));
    }
    for (FUnit& Unit : Units)
    {
        Unit = FUnit{};
    }
    for (FFlash& Flash : Flashes)
    {
        Flash = FFlash{};
    }
    for (FForegroundRival& Rival : ForegroundRivals)
    {
        Rival = {};
    }
    NextForegroundViewLog = 0.f;
    LastForegroundCutawayCount = 0;
    Random.Initialize(16243);
    Accumulator = Elapsed = PilotCooldown = PendingAttackTime = GuardFlash = 0.f;
    NextUpperAirCue = 0.f;
    PilotHealth = 100;
    LastHostileImpactPercent = INDEX_NONE;
    CancelNeonChiCast();
    CancelNeonWeapon();
    ClearWeaponGroundLink();
    for (auto& Shot : ChiShots)
    {
        Shot.Remaining = 0.f;
    }
    Wave = Defeated = PlayerLaunches = PlayerBlocks = FlashCursor = FacadeFlashCursor = 0;
    bSiegeStarted = false;
    WaveClock = 0.f;
    LaunchBodyContacts = 0;
    RivalBlocks = 0;
    RailCharge = 0;
    bGuard = bRequestedAttack = false;
    bPendingTrackedTap = false;
    MixedFinisherPose.Reset();
    GuardWeapon = ERiverlightNeonWeapon::Unarmed;
    GuardRaisedAt = 0.f;
    UnarmedGuardUntil = GroundCombatCueUntil = -1.f;
    GroundCombatCue = nullptr;
    GuardReturnOffer.Reset();
    PendingGuardReturn.Reset();
    bWeaponGuardSpent = false;
    CancelWeaponCounter();
    PendingStrike = EStrike::Jab;
    PendingTapBeat = ETapBeat::None;
    bMovementAimedTap = false;
    TapTarget.Reset();
    ReinforcementClock = 5.5f;
    HitGrace = 4.f;
    RecoveryClock = 0.f;
    PursuitSlot = INDEX_NONE;
    PursuitLaunchSerial = 0;
    PursuitFollowUpUntil = -1.f;

    const FVector PilotStart = Pilot->GetActorLocation();
    for (int32 Index = 0; Index < AllySlots; ++Index)
    {
        const float Yaw = 137.5f * Index + 7.f;
        const FVector Offset = FRotator(0.0, Yaw, 0.0).Vector() * (620.0 + 81.0 * Index);
        SpawnUnit(Index, PilotStart + Offset);
    }
    if (bAssetsReady)
    {
        Present();
    }
    UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon battle reset: arrival ready allies=%d hostiles=%d."),
        AllySlots, GetEnemyCount());
}

double ARiverlightNeonBattleDirector::GroundAnchorZ(const FVector& Location) const
{
    return UnitFloor + (IsValid(City.Get()) ? City->GetCurrentExchangeSupportZ(Location) : 0.0);
}

double ARiverlightNeonBattleDirector::GetUnitGroundZ(const FUnit& Unit) const
{
    return Unit.ElevatedFloorZ > 0.0 ? Unit.ElevatedFloorZ : GroundAnchorZ(Unit.Location);
}

bool ARiverlightNeonBattleDirector::IsElevatedFighterFloor(const FHitResult& Hit) const
{
    const UPrimitiveComponent* Surface = Hit.GetComponent();
    return Hit.IsValidBlockingHit() && Hit.ImpactNormal.Z >= .68 && Surface
        && Hit.ImpactPoint.Z + UnitFloor > GroundAnchorZ(Hit.ImpactPoint) + 26.0
        && Surface->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block
        && IsValid(City.Get()) && City->IsTraversalSurfaceIntact(Surface, Hit.Item);
}

bool ARiverlightNeonBattleDirector::FindFighterFloor(FHitResult& Hit, const FVector& Foot, double Rise, double Drop) const
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NeonCrowdFloor), false, this);
    Query.AddIgnoredActor(Pilot.Get());
    return GetWorld()->LineTraceSingleByChannel(Hit, Foot + FVector(0, 0, Rise),
        Foot - FVector(0, 0, Drop), ECC_Pawn, Query) && IsElevatedFighterFloor(Hit);
}

void ARiverlightNeonBattleDirector::SetFighterFloor(FUnit& Unit, const FHitResult& Floor) const
{
    Unit.FloorSurface = Floor.GetComponent();
    Unit.FloorItem = Floor.Item;
    Unit.ElevatedFloorZ = Floor.ImpactPoint.Z + UnitFloor;
}

bool ARiverlightNeonBattleDirector::FollowFighterFloor(FUnit& Unit, FVector& Next) const
{
    FHitResult Floor;
    if (!FindFighterFloor(Floor, FVector(Next.X, Next.Y, Unit.ElevatedFloorZ - UnitFloor), 28.0, 45.0))
    {
        return false;
    }
    SetFighterFloor(Unit, Floor);
    Next.Z = Unit.ElevatedFloorZ;
    return true;
}

FVector ARiverlightNeonBattleDirector::SpectrumGuardPost(int32 Index) const
{
    const FVector Anchor = ARiverlightNeonBattleCity::SpectrumSpireCenter()
        + FRotator(0.0, 30.0 + 120.0 * Index, 0.0).Vector() * SpireGuardRadius;
    return City->GetActorTransform().TransformPosition(Anchor);
}

bool ARiverlightNeonBattleDirector::SpawnUnit(int32 Index, const FVector& Location)
{
    FUnit& Unit = Units[Index];
    Unit = FUnit{};
    const bool bAlly = IsAlly(Index);
    const int32 PatrolIndex = Index - AllySlots;
    const bool bMeridianPatrol = !bAlly && PatrolIndex < MeridianPatrolSlots && IsValid(City.Get());
    Unit.Role = bMeridianPatrol ? (PatrolIndex % 2 == 0 ? ERole::Runner : ERole::Bulwark)
        : static_cast<ERole>((Index + (bAlly ? 0 : Wave)) % 3);
    const bool bBulwark = Unit.Role == ERole::Bulwark;
    const bool bGlides = Unit.Role == ERole::Glider;
    const FVector Anchor = Index < SpireGuardSlots && IsValid(City.Get()) ? SpectrumGuardPost(Index) : Location;
    const double GlideElevation = FMath::Clamp(Anchor.Z + 330.0, UnitFloor + 170.0, 16480.0);
    FCollisionObjectQueryParams Geometry(ECC_WorldStatic);
    Geometry.AddObjectTypesToQuery(ECC_WorldDynamic);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NeonWaveSpawn), false, this);
    Query.AddIgnoredActor(Pilot.Get());
    bool bFound = false;
    if (bMeridianPatrol)
    {
        // Two bays on each approach. Derive the final height and identity from collision.
        constexpr double MeridianPostX[MeridianPatrolSlots] = {150.0, 590.0, 1910.0, 2350.0};
        const FVector Foot = City->GetActorTransform().TransformPosition(FVector(MeridianPostX[PatrolIndex], 2820.0, 2020.0));
        FHitResult Floor;
        if (FindFighterFloor(Floor, Foot, 26.0, 20.0))
        {
            const FVector At = Floor.ImpactPoint + FVector(0, 0, UnitFloor);
            constexpr double Clearance = 270.0;
            const bool bOccupied = FVector::DistSquared(At, Pilot->GetActorLocation()) < FMath::Square(Clearance)
                || Units.ContainsByPredicate([&](const FUnit& Other)
                {
                    return Other.bPresent && FVector::DistSquared(At, Other.Location) < FMath::Square(Clearance);
                });
            if (!bOccupied && !IsDojoCourtPosition(At) && !CrossesSpectrumSanctuary(At, At, CrowdSanctuaryPadding)
                && !GetWorld()->OverlapAnyTestByObjectType(At, FQuat::Identity, Geometry,
                    FCollisionShape::MakeSphere(bBulwark ? 64.f : 47.f), Query))
            {
                SetFighterFloor(Unit, Floor);
                Unit.Location = At;
                bFound = true;
            }
        }
    }
    for (int32 Attempt = 0; !bFound && Attempt < 13; ++Attempt)
    {
        const FVector Offset = FRotator(0, Index * 53.0 + Attempt * 137.5, 0).Vector() * (Attempt * 142.0);
        FVector At(FMath::Clamp(Anchor.X + Offset.X, -CityEdge, CityEdge),
            FMath::Clamp(Anchor.Y + Offset.Y, -CityEdge, CityEdge), GlideElevation);
        if (!bGlides)
        {
            At.Z = GroundAnchorZ(At);
        }
        if (!IsDojoCourtPosition(At) && !CrossesSpectrumSanctuary(At, At, CrowdSanctuaryPadding)
            && !GetWorld()->OverlapAnyTestByObjectType(At, FQuat::Identity, Geometry,
                FCollisionShape::MakeSphere(bBulwark ? 64.f : 47.f), Query))
        {
            Unit.Location = At;
            bFound = true;
            break;
        }
    }
    if (!bFound)
    {
        return false;
    }

    Unit.bPresent = true;
    Unit.SpawnSerial = ++NextUnitSpawnSerial;
    Unit.Health = bAlly ? (bBulwark ? 620 : 485) : (bBulwark ? 155 : 94);
    Unit.Phase = Random.FRandRange(0.f, 6.28f);
    Unit.bAlternateMove = (Index & 1) != 0;
    Unit.PickClock = Random.FRandRange(0.f, .25f);
    Unit.AttackClock = Random.FRandRange(.18f, 1.4f);
    return true;
}

void ARiverlightNeonBattleDirector::BeginSiege(const TCHAR* Reason)
{
    if (bSiegeStarted || !HasAuthority() || !IsValid(Pilot.Get()) || PilotHealth <= 0 || !IsValid(City.Get())
        || IsDojoTraining() || IsPilotInSpectrumSanctuary())
    {
        return;
    }
    bSiegeStarted = true;
    HitGrace = FMath::Max(HitGrace, 4.f);
    const FVector Position = Pilot->GetActorLocation();
    UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon siege started: reason=%s x=%.0f y=%.0f z=%.0f."),
        Reason, Position.X, Position.Y, Position.Z);
    SendWave();
}

void ARiverlightNeonBattleDirector::SendWave()
{
    ++Wave;
    WaveClock = 14.f;
    FVector Center = Pilot->GetActorLocation();
    if (IsPilotInSpectrumSanctuary())
    {
        Center = City->GetActorTransform().TransformPosition(ARiverlightNeonBattleCity::SpectrumSpireCenter());
    }
    const int32 Desired = Wave == 1 ? 162 : FMath::Min(74, 52 + Wave * 4);
    int32 Spawned = 0;
    int32 StreetSpawned = 0;
    const double Facing = Pilot->GetNeonCombatAim().Rotation().Yaw;
    for (int32 Index = AllySlots; Index < HostileSlotEnd && Spawned < Desired; ++Index)
    {
        if (Units[Index].bPresent)
        {
            continue;
        }
        const bool bOpeningGroup = Wave == 1 && StreetSpawned < 12;
        const int32 Entry = bOpeningGroup ? StreetSpawned % 8 : (Spawned + Wave) % 8;
        const double Yaw = (bOpeningGroup ? Facing : 0.0) + Entry * 45.0 + Random.FRandRange(-18.f, 18.f);
        const double Radius = bOpeningGroup ? 340.0 + StreetSpawned * 54.0 : Random.FRandRange(1100.f, 4650.f);
        const FVector Offset = FRotator(0.0, Yaw, 0.0).Vector() * Radius;
        if (SpawnUnit(Index, Center + Offset))
        {
            ++Spawned;
            StreetSpawned += Units[Index].ElevatedFloorZ <= 0.0;
        }
    }
    if (Spawned == 0)
    {
        --Wave;
        WaveClock = 3.f;
        return;
    }
    UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon battle wave %d spawned=%d hostiles=%d."), Wave, Spawned, GetEnemyCount());
}

const ARiverlightNeonBattleDirector::FStrikeProfile& ARiverlightNeonBattleDirector::GetStrikeProfile(EStrike Strike)
{
    static constexpr FStrikeProfile Profiles[] = {
        { .065f, .29f, 1.38f, 650.0, .46, 3230.0, 1115.0, .30, 39, 2, 64.f, TEXT("Launching strike"), TEXT("jab") },
        { .105f, .47f, 1.44f, 905.0, .28, 3770.0, 1200.0, .30, 64, 6, 74.f, TEXT("Launching finisher"), TEXT("jab finisher") },
        { .18f, 1.25f, 2.15f, 2550.0, .52, 5750.0, 1580.0, .62, 106, 24, 100.f, TEXT("Charging shockwave"), TEXT("shockwave") },
        { .13f, .48f, 1.48f, 1170.0, .68, 4530.0, 1200.0, .68, 56, 3, 82.f, TEXT("Driving kick"), TEXT("drive kick"), true },
        { .19f, .45f, 1.32f, 925.0, .13, 3650.0, 975.0, .17, 43, 8, 69.f, TEXT("High arc kick"), TEXT("high arc kick"), true, 28.0 },
        { .09375f, .69f, 1.83f, 305.0, .72, 6950.0, 1430.0, .95, 74, 1, 96.f, TEXT("Boost kick"), TEXT("boost kick"), true },
        { .071f, .27f, 1.44f, 720.0, .34, 3470.0, 1150.0, .43, 43, 3, 66.f, TEXT("Driving cross"), TEXT("driving cross"), false, -12.0 },
        { .105f, .32f, 1.51f, 840.0, .58, 3660.0, 1600.0, .60, 43, 2, 71.f, TEXT("High punch"), TEXT("high punch"), false, 38.0 },
        { .10f, .34f, 1.48f, 795.0, .15, 3840.0, 1510.0, .23, 48, 4, 73.f, TEXT("High hook"), TEXT("high hook"), false, 38.0 },
        { .142f, .56f, 1.78f, 1000.0, .48, 4100.0, 2510.0, .55, 72, 4, 87.f, TEXT("Rising uppercut"), TEXT("rising uppercut"), false, 44.0 },
        { .146f, .49f, 1.51f, 1020.0, .18, 4770.0, 1000.0, .78, 65, 5, 78.f, TEXT("Low backfist"), TEXT("low backfist"), false, -23.0 },
        { .134f, .31f, 1.35f, 790.0, .64, 3290.0, 890.0, .68, 40, 2, 62.f, TEXT("Low kick"), TEXT("low kick"), true, -49.0 },
        { .126f, .32f, 1.36f, 920.0, .51, 3750.0, 970.0, .62, 46, 3, 67.f, TEXT("Shin kick"), TEXT("shin kick"), true, -42.0 },
        { .179f, .53f, 1.58f, 1040.0, .08, 4470.0, 870.0, .34, 64, 7, 81.f, TEXT("Low sweep"), TEXT("low sweep"), true, -48.0 },
        { .187f, .55f, 1.64f, 1030.0, .52, 5140.0, 1150.0, .71, 69, 4, 85.f, TEXT("Heel check"), TEXT("heel check"), true, -39.0 },
        { .172f, .39f, 1.42f, 1085.0, .64, 4330.0, 1470.0, .69, 48, 3, 74.f, TEXT("High snap kick"), TEXT("high snap kick"), true, 42.0 },
        { .22f, .62f, 1.80f, 1270.0, .18, 5350.0, 1710.0, .49, 77, 7, 94.f, TEXT("Wheel kick finisher"), TEXT("wheel kick finisher"), true, 40.0 },
        { .25f, 1.05f, 2.35f, 5200.0, .79, 8560.0, 470.0, .97, 132, 16, 100.f, TEXT("Rail Burst"), TEXT("rail burst"), false, 23.0 },
        { .15f, .19f, .62f, 4300.0, 0.0, 1220.0, 245.0, 1.0, 10, 1, 12.f, TEXT("Chi bolt"), TEXT("chi bolt") },
        { .30f, .67f, 1.56f, 8250.0, 0.0, 5210.0, 1030.0, 1.0, 56, 1, 92.f, TEXT("Charged chi"), TEXT("charged chi") },
        { 0.f, .44f, 1.18f, 0.0, 0.0, 2680.0, 910.0, 1.0, 32, 5, 63.f, TEXT("Staff sweep"), TEXT("staff sweep") },
        { 0.f, .42f, 1.21f, 0.0, 0.0, 3620.0, 740.0, 1.0, 43, 2, 72.f, TEXT("Staff thrust"), TEXT("staff thrust") },
        { 0.f, .50f, 1.71f, 0.0, 0.0, 1250.0, 2690.0, 1.0, 33, 3, 56.f, TEXT("Staff lift"), TEXT("staff lift") },
        { 0.f, .61f, 1.73f, 0.0, 0.0, 4350.0, 1220.0, 1.0, 66, 8, 94.f, TEXT("Staff wheel"), TEXT("staff wheel") },
        { 0.f, .40f, 1.29f, 0.0, 0.0, 3190.0, 870.0, 1.0, 42, 3, 69.f, TEXT("Sword cut"), TEXT("sword cut") },
        { 0.f, .43f, 1.43f, 0.0, 0.0, 3930.0, 980.0, 1.0, 48, 3, 79.f, TEXT("Sword return"), TEXT("sword return") },
        { 0.f, .52f, 1.80f, 0.0, 0.0, 1490.0, 2980.0, 1.0, 37, 2, 64.f, TEXT("Sword rise"), TEXT("sword rise") },
        { 0.f, .62f, 1.87f, 0.0, 0.0, 5060.0, 1150.0, 1.0, 79, 3, 97.f, TEXT("Sword breaker"), TEXT("sword breaker") },
        { 0.f, .57f, 1.52f, 0.0, 0.0, 4060.0, 1090.0, 1.0, 52, 5, 79.f, TEXT("Greatsword sweep"), TEXT("greatsword sweep") },
        { 0.f, .60f, 1.65f, 0.0, 0.0, 4880.0, 1290.0, 1.0, 61, 5, 91.f, TEXT("Greatsword return"), TEXT("greatsword return") },
        { 0.f, .68f, 1.94f, 0.0, 0.0, 1840.0, 3250.0, 1.0, 49, 4, 81.f, TEXT("Greatsword rise"), TEXT("greatsword rise") },
        { 0.f, .78f, 2.23f, 0.0, 0.0, 6450.0, 1060.0, 1.0, 105, 6, 100.f, TEXT("Greatsword overhead"), TEXT("greatsword overhead") },
        { .085f, .22f, 2.00f, 525.0, 0.0, 210.0, 700.0, 1.0, 20, 1, 0.f, TEXT("Air re-hit"), TEXT("air re-hit") },
        { .15f, .66f, 3.10f, 610.0, 0.0, 1520.0, 0.0, 1.0, 89, 1, 100.f, TEXT("Heel-drop slam"), TEXT("heel-drop slam") },
        { .14f, .66f, 2.55f, 510.0, 0.0, 4400.0, 0.0, 1.0, 89, 1, 100.f, TEXT("Air drive"), TEXT("air drive") },
        { .133f, .52f, 1.75f, 510.0, .72, 4920.0, 1350.0, .86, 67, 1, 91.f, TEXT("Wall-run kick"), TEXT("wall-run kick"), true, -28.0 },
        { .17f, .49f, 1.64f, 990.0, .60, 5010.0, 1370.0, .74, 72, 3, 84.f, TEXT("Driving straight"), TEXT("driving straight"), false, 16.0 },
        { .265f, .64f, 1.76f, 1160.0, .33, 5370.0, 1450.0, .58, 75, 6, 89.f, TEXT("Side kick finisher"), TEXT("side kick finisher"), true, -14.0 },
        { .133f, .42f, 1.32f, 570.0, .56, 4660.0, 1430.0, .52, 62, 1, 78.f, TEXT("Guard return"), TEXT("guard return"), false, 38.0 },
    };
    static_assert(UE_ARRAY_COUNT(Profiles) == static_cast<int32>(EStrike::GuardReturn) + 1);
    return Profiles[static_cast<uint8>(Strike)];
}

bool ARiverlightNeonBattleDirector::HasActiveBoostKick() const
{
    return bRequestedAttack && PendingStrike == EStrike::BoostKick;
}

void ARiverlightNeonBattleDirector::CancelNeonWallRunKick()
{
    if (bRequestedAttack && PendingStrike == EStrike::WallRunKick)
    {
        bRequestedAttack = false;
    }
}

bool ARiverlightNeonBattleDirector::TryReadNeonDiveCue(FVector& Direction, float& TimeToContact) const
{
    if (!IsValid(Pilot.Get()) || PilotHealth <= 0 || !bSiegeStarted)
    {
        return false;
    }

    const FVector PilotLocation = Pilot->GetActorLocation();
    if (!HasUpperAirPressure(PilotLocation))
    {
        return false;
    }

    const FUnit* Incoming = nullptr;
    for (int32 Slot = 0; Slot < Units.Num(); ++Slot)
    {
        const FUnit& Unit = Units[Slot];
        if (Unit.Move == ERivalMove::Dive && Unit.bTargetsPilot && Unit.CueClock > 0.f
            && (!Incoming || Unit.CueClock < Incoming->CueClock) && IsStanding(Slot) && !IsPracticeUnit(Unit))
        {
            Incoming = &Unit;
        }
    }
    if (!Incoming)
    {
        return false;
    }

    Direction = (Incoming->Location - PilotLocation).GetSafeNormal();
    TimeToContact = Incoming->CueClock;
    return !Direction.IsNearlyZero();
}

bool ARiverlightNeonBattleDirector::TryGetRailWindupDirection(FVector& Direction) const
{
    if (!bRequestedAttack || PendingStrike != EStrike::RailBurst || AttackAim.SizeSquared2D() < .01)
    {
        return false;
    }
    Direction = AttackAim;
    return true;
}

FString ARiverlightNeonBattleDirector::BeginPilotStrike(EStrike Strike, const FVector& Aim, ETapBeat Beat,
    bool bMovementAim, bool bTrackedTap)
{
    if (!IsValid(Pilot.Get()) || PilotHealth <= 0)
    {
        return TEXT("Down | R to restart");
    }
    if (bGuard)
    {
        return TEXT("Release guard to attack");
    }
    if (!CanBeginAttack())
    {
        return TEXT("Recovering");
    }
    if (Strike == EStrike::RailBurst && (RailCharge < 100 || IsDojoTraining()))
    {
        return IsDojoTraining() ? TEXT("Rail Burst is reserved for city combat")
            : TEXT("Charge Rail Burst with hits and guards");
    }

    const FStrikeProfile& Profile = GetStrikeProfile(Strike);
    if (Strike == EStrike::RailBurst)
    {
        RailCharge = 0;
    }
    CancelJuggle();
    PendingStrike = Strike;
    CancelWeaponCounter();
    GuardReturnOffer.Reset();
    PendingGuardReturn.Reset();
    UnarmedGuardUntil = -1.f;
    SetGroundCombatCue(nullptr);
    PendingTapBeat = Beat;
    bPendingTrackedTap = bTrackedTap;
    MixedFinisherPose.Reset();
    bMovementAimedTap = Beat != ETapBeat::None && bMovementAim;
    if (Beat == ETapBeat::None || Beat == ETapBeat::Open)
    {
        TapTarget.Reset();
    }
    bRequestedAttack = true;
    PendingAttackTime = Profile.Startup;
    PilotCooldown = Profile.Cooldown;
    AttackAim = Aim.GetSafeNormal();
    if (AttackAim.IsNearlyZero() || AttackAim.ContainsNaN())
    {
        AttackAim = Pilot->GetNeonCombatAim();
    }
    AttackOrigin = Pilot->GetActorLocation() - FVector(0.0, 0.0, 8.0);
    BeginSiege(TEXT("strike"));
    FinishPursuit(false);
    if (Strike == EStrike::Smash)
    {
        AddFlash(AttackOrigin + AttackAim * 102.0, AttackAim, 34.f, 82.f);
    }
    if (Strike == EStrike::BoostKick)
    {
        AddFlash(AttackOrigin - AttackAim * 165.0, AttackAim, 23.f, 560.f);
    }
    if (Strike == EStrike::RailBurst)
    {
        AddFlash(AttackOrigin + AttackAim * 108.0, AttackAim, 62.f, 210.f, EFlashStyle::Rail);
    }
    return Profile.Cue;
}

bool ARiverlightNeonBattleDirector::CancelTrackedGroundTap()
{
    TapTarget.Reset();
    const bool bInterrupt = bPendingTrackedTap && bRequestedAttack;
    if (bInterrupt)
    {
        bRequestedAttack = false;
        MixedFinisherPose.Reset();
    }
    bPendingTrackedTap = false;
    return bInterrupt;
}

void ARiverlightNeonBattleDirector::ResolveReadyTrackedGroundTap()
{
    if (!bRequestedAttack || !bPendingTrackedTap || PendingAttackTime > 0.f || UsesMixedFinisherPose())
    {
        return;
    }
    if (!IsValid(Pilot.Get()) || !Pilot->IsNeonXRActive() || Pilot->IsInFlight() || Pilot->IsNeonBattleLaunched()
        || !Pilot->GetCharacterMovement()->IsMovingOnGround())
    {
        CancelTrackedGroundTap();
        return;
    }
    bRequestedAttack = bPendingTrackedTap = false;
    ResolvePilotAttack();
}

bool ARiverlightNeonBattleDirector::CanBeginAttack() const
{
    return CanBeginTraversal() && !IsPilotInSpectrumSanctuary();
}

bool ARiverlightNeonBattleDirector::CanContinueTap(EStrike Strike, const FVector& Aim) const
{
    if (!IsValid(Pilot.Get()) || Aim.IsNearlyZero() || Aim.ContainsNaN())
    {
        return false;
    }
    const FStrikeProfile& Profile = GetStrikeProfile(Strike);
    const FVector Origin = Pilot->GetActorLocation() + FVector(0., 0., Profile.ContactHeight - 8.);
    return FindTapTarget(Profile, Origin, Aim) != INDEX_NONE;
}

void ARiverlightNeonBattleDirector::SetGroundCombatCue(const TCHAR* Cue)
{
    GroundCombatCue = Cue;
    GroundCombatCueUntil = Elapsed + .74f;
}

const TCHAR* ARiverlightNeonBattleDirector::GetGroundCombatCue() const
{
    if (GuardReturnOffer && Elapsed <= GuardReturnOffer->Until && CanPilotContact(GuardReturnOffer->Slot)
        && Units[GuardReturnOffer->Slot].SpawnSerial == GuardReturnOffer->SpawnSerial)
    {
        return bGuard ? TEXT("Timed block  |  Release guard, then I / RT / R2")
            : TEXT("Guard return ready  |  I / RT / R2");
    }
    return GroundCombatCueUntil >= Elapsed ? GroundCombatCue : nullptr;
}

void ARiverlightNeonBattleDirector::ReportSpentGroundInput()
{
    if (GroundCombatCueUntil < Elapsed || !GroundCombatCue)
    {
        SetGroundCombatCue(TEXT("String ended  |  Start a fresh attack"));
    }
}

bool ARiverlightNeonBattleDirector::HasGuardReturnContact(const FGuardReturn& Return,
    const FVector& Origin, const FVector& Aim) const
{
    if (Pilot->IsInFlight() || !Pilot->GetCharacterMovement()->IsMovingOnGround()
        || !CanPilotContact(Return.Slot) || Return.Slot == GrabbedSlot)
    {
        return false;
    }
    const FUnit& Attacker = Units[Return.Slot];
    const FVector Offset = Attacker.Location - Origin;
    const auto& Profile = GetStrikeProfile(EStrike::GuardReturn);
    return Attacker.SpawnSerial == Return.SpawnSerial && Offset.SizeSquared() <= FMath::Square(Profile.Range)
        && FVector::DotProduct(Aim, Offset.GetSafeNormal()) >= Profile.MinimumDot
        && HasClearStrike(Origin, Attacker.Location);
}

bool ARiverlightNeonBattleDirector::TryBeginGuardReturn(const FVector& Aim)
{
    if (!GuardReturnOffer || GuardReturnOffer->Until < Elapsed || !CanBeginAttack())
    {
        return false;
    }
    const auto& Profile = GetStrikeProfile(EStrike::GuardReturn);
    const FVector Origin = Pilot->GetActorLocation() + FVector(0., 0., Profile.ContactHeight - 8.);
    if (!HasGuardReturnContact(*GuardReturnOffer, Origin, Aim))
    {
        return false;
    }
    const FGuardReturn Counter = *GuardReturnOffer;
    BeginPilotStrike(EStrike::GuardReturn, Aim);
    PendingGuardReturn = Counter;
    return true;
}

bool ARiverlightNeonBattleDirector::CanBeginTraversal() const
{
    return IsValid(Pilot.Get()) && PilotHealth > 0 && !bGuard && !bRequestedAttack && !Pilot->IsNeonSidestepping()
        && !HasGrabbedHostile() && !PendingChiCast && !ActiveWeapon && PilotCooldown <= 0.f;
}

bool ARiverlightNeonBattleDirector::IsPilotInSpectrumSanctuary() const
{
    return IsValid(City.Get()) && IsValid(Pilot.Get()) && City->IsSpectrumSanctuary(Pilot->GetActorLocation());
}

bool ARiverlightNeonBattleDirector::CrossesSpectrumSanctuary(const FVector& From, const FVector& To, double Padding) const
{
    return IsValid(City.Get()) && City->CrossesSpectrumSanctuary(From, To, Padding);
}

bool ARiverlightNeonBattleDirector::HasGrabbedHostile() const
{
    if (GrabbedSlot < AllySlots || !Units.IsValidIndex(GrabbedSlot))
    {
        return false;
    }
    const FUnit& Unit = Units[GrabbedSlot];
    return Unit.bPresent && Unit.Health > 0 && Unit.SpawnSerial == GrabbedSpawnSerial;
}

FRotator ARiverlightNeonBattleDirector::GetCombatYaw() const
{
    const FVector View = Pilot->GetNeonCombatAim();
    return FRotator(0, View.SizeSquared2D() > .0025 ? View.Rotation().Yaw : Pilot->GetActorRotation().Yaw, 0);
}

FVector ARiverlightNeonBattleDirector::GetGrabCarryPoint() const
{
    const FRotator Yaw = GetCombatYaw();
    const FVector Offset = bGrabbedByGrip ? GrabbedGripOffset : FVector(143.0, 30.0, 28.0);
    return Pilot->GetActorLocation() + Yaw.RotateVector(Offset);
}

bool ARiverlightNeonBattleDirector::CanMoveGrabbedBody(const FVector& Start, const FVector& End) const
{
    if (CrossesSpectrumSanctuary(Start, End, CrowdSanctuaryPadding))
    {
        return false;
    }
    if (Start.Equals(End, 1.0))
    {
        return true;
    }
    FCollisionObjectQueryParams Geometry(ECC_WorldStatic);
    Geometry.AddObjectTypesToQuery(ECC_WorldDynamic);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NeonGrabBody), false, this);
    Query.AddIgnoredActor(Pilot.Get());
    return !GetWorld()->SweepTestByObjectType(Start, End, FQuat::Identity, Geometry,
        FCollisionShape::MakeSphere(47.f), Query);
}

FString ARiverlightNeonBattleDirector::TryGrabOrThrow(const FVector& Aim, const FVector* ContactPoint)
{
    if (!IsValid(Pilot.Get()) || PilotHealth <= 0 || bGuard || IsDojoTraining() || IsPilotInSpectrumSanctuary()
        || Pilot->IsNeonBattleLaunched() || Pilot->IsNeonPursuing() || bRequestedAttack)
    {
        return TEXT("Grab unavailable");
    }
    FVector Direction = Aim.GetSafeNormal();
    if (Direction.IsNearlyZero())
    {
        Direction = Pilot->GetNeonCombatAim();
    }
    if (HasGrabbedHostile())
    {
        LaunchGrabbedHostile(Direction);
        return TEXT("Hostile thrown");
    }
    if (GrabCooldown > 0.f)
    {
        return TEXT("Recovering grip");
    }

    const FVector PilotLocation = Pilot->GetActorLocation();
    const bool bTracked = ContactPoint && !ContactPoint->ContainsNaN()
        && FVector::DistSquared(*ContactPoint, PilotLocation) <= FMath::Square(255.0);
    if (ContactPoint && !bTracked)
    {
        return TEXT("Grip out of reach");
    }
    BeginSiege(TEXT("grab"));
    const FRotator Yaw = GetCombatYaw();
    const FVector TrackedOffset = bTracked ? Yaw.UnrotateVector(*ContactPoint - PilotLocation) : FVector::ZeroVector;
    const FVector CarryOffset = bTracked ? TrackedOffset : FVector(143.0, 30.0, 28.0);
    const FVector CarryPoint = PilotLocation + Yaw.RotateVector(CarryOffset);
    const FVector Origin = bTracked ? *ContactPoint : PilotLocation;
    const double Reach = bTracked ? 142.0 : 535.0;
    int32 BestSlot = INDEX_NONE;
    double BestScore = TNumericLimits<double>::Max();
    for (int32 Index = AllySlots; Index < Units.Num(); ++Index)
    {
        const FUnit& Unit = Units[Index];
        if (!CanPilotContact(Index) || Unit.SpawnSerial == 0 || Unit.bThrownByPilot)
        {
            continue;
        }
        const FVector Offset = Unit.Location - Origin;
        const double Range = Offset.Size();
        const double Alignment = FVector::DotProduct(Direction, Offset.GetSafeNormal());
        const double Score = Range + (bTracked ? 0.0 : 180.0 * (1.0 - Alignment));
        if (Range > Reach || (!bTracked && Range > 115.0 && Alignment < .53)
            || Score >= BestScore || !CanMoveGrabbedBody(Unit.Location, CarryPoint))
        {
            continue;
        }
        BestSlot = Index;
        BestScore = Score;
    }
    if (BestSlot == INDEX_NONE)
    {
        return TEXT("No hostile in grab range");
    }

    CancelJuggle();
    FUnit& Grabbed = Units[BestSlot];
    GrabbedSlot = BestSlot;
    GrabbedSpawnSerial = Grabbed.SpawnSerial;
    GrabTimeRemaining = bTracked ? 1.55f : 1.12f;
    bGrabbedByGrip = bTracked;
    GrabbedGripOffset = TrackedOffset;
    Grabbed.Velocity = FVector::ZeroVector;
    Grabbed.LaunchClock = Grabbed.CueClock = 0.f;
    InterruptTapTarget(Grabbed);
    Grabbed.PlayerLaunchSerial = 0;
    Grabbed.BodyContactLimit = 0;
    Grabbed.BodyContactVictims.Reset();
    Grabbed.Target = INDEX_NONE;
    Grabbed.bTargetsPilot = false;
    FinishPursuit(false);
    AddFlash(Grabbed.Location, Direction, 36.f, 97.f);
    UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon grab acquired slot=%d spawn=%llu tracked=%d."),
        GrabbedSlot, GrabbedSpawnSerial, bTracked);
    return TEXT("Hostile held | Grab or smash to throw");
}

void ARiverlightNeonBattleDirector::UpdateTrackedGrabGrip(const FVector& ContactPoint)
{
    if (bGrabbedByGrip && HasGrabbedHostile() && IsValid(Pilot.Get()) && !ContactPoint.ContainsNaN())
    {
        const FVector Offset = ContactPoint - Pilot->GetActorLocation();
        const FRotator Yaw(0, Pilot->GetNeonCombatAim().Rotation().Yaw, 0);
        GrabbedGripOffset = Yaw.UnrotateVector(Offset.GetClampedToMaxSize(245.0));
    }
}

void ARiverlightNeonBattleDirector::UpdateGrab(float Seconds)
{
    if (GrabbedSlot == INDEX_NONE)
    {
        return;
    }
    GrabTimeRemaining -= Seconds;
    if (!HasGrabbedHostile() || GrabTimeRemaining <= 0.f || PilotHealth <= 0 || bGuard
        || Pilot->IsNeonBattleLaunched())
    {
        CancelGrab();
        return;
    }

    FUnit& Unit = Units[GrabbedSlot];
    FVector Goal = GetGrabCarryPoint();
    Goal.X = FMath::Clamp(Goal.X, -CityEdge, CityEdge);
    Goal.Y = FMath::Clamp(Goal.Y, -CityEdge, CityEdge);
    const FVector Next = Unit.Location + (Goal - Unit.Location).GetClampedToMaxSize(7600.0 * Seconds);
    if (!CanMoveGrabbedBody(Unit.Location, Next))
    {
        CancelGrab();
        return;
    }
    Unit.Location = Next;
    Unit.Facing = (Pilot->GetActorLocation() - Unit.Location).GetSafeNormal2D();
}

void ARiverlightNeonBattleDirector::CancelGrab()
{
    if (HasGrabbedHostile())
    {
        FUnit& Unit = Units[GrabbedSlot];
        Unit.Velocity = FVector(0.0, 0.0, -65.0);
        Unit.LaunchClock = .38f;
        Unit.StructureImpulse = 0.f;
        Unit.CueClock = 0.f;
        Unit.PickClock = 0.f;
        Unit.AttackClock = .38f;
        GrabCooldown = .25f;
    }
    GrabbedSlot = INDEX_NONE;
    GrabbedSpawnSerial = 0;
    GrabTimeRemaining = 0.f;
    bGrabbedByGrip = false;
}

void ARiverlightNeonBattleDirector::LaunchGrabbedHostile(const FVector& Direction)
{
    FUnit& Unit = Units[GrabbedSlot];
    const double ThrowScale = ImpactLaunchScale(Unit.ImpactPercent, .45);
    const double ThrowStructureScale = ImpactLaunchScale(Unit.ImpactPercent, .22);
    ApplyCleanUnitDamage(Unit, 54);
    LastHostileImpactPercent = Unit.ImpactPercent;
    Defeated += Unit.Health <= 0;
    Unit.Velocity = Direction * 6700.0 + FVector(0.0, 0.0, Direction.Z > -.29 ? 1020.0 : 140.0);
    Unit.Velocity.X *= ThrowScale;
    Unit.Velocity.Y *= ThrowScale;
    Unit.LaunchClock = 2.05f;
    Unit.StructureImpulse = 96.f * float(ThrowStructureScale);
    Unit.Breach = {};
    Unit.CueClock = 0.f;
    Unit.AttackClock = .65f;
    Unit.bThrownByPilot = true;
    Unit.BodyContactLimit = 6;
    Unit.BodyContactVictims.Reset();
    Unit.PlayerLaunchSerial = ++NextPlayerLaunchSerial;
    Unit.bPursuedThisLaunch = false;
    ++PlayerLaunches;
    AddFlash(Unit.Location, Direction, 73.f, 272.f, EFlashStyle::Contact);
    if (SmashImpact)
    {
        UGameplayStatics::PlaySoundAtLocation(this, SmashImpact.Get(), Unit.Location, .65f);
    }
    UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon grab throw slot=%d launch=%llu."),
        GrabbedSlot, Unit.PlayerLaunchSerial);

    GrabbedSlot = INDEX_NONE;
    GrabbedSpawnSerial = 0;
    GrabTimeRemaining = 0.f;
    GrabCooldown = .33f;
    bGrabbedByGrip = false;
}

void ARiverlightNeonBattleDirector::ResolveLaunchBodyContacts(FUnit& Launched, const FVector& Start,
    FVector& End, double ClearDistance)
{
    const double Travel = FVector::Dist(Start, End);
    const double MinimumSpeed = Launched.bThrownByPilot ? 1050.0 : 1800.0;
    if (Travel <= 1.0 || ClearDistance <= 0.0 || Launched.BodyContactVictims.Num() >= Launched.BodyContactLimit
        || Launched.Velocity.SizeSquared() < FMath::Square(MinimumSpeed))
    {
        return;
    }

    struct FBodyContact
    {
        int32 Slot;
        double Distance;
    };
    TArray<FBodyContact, TInlineAllocator<16>> Contacts;
    const FVector Direction = (End - Start) / Travel;
    const double Radius = Launched.bThrownByPilot ? 123.0 : 108.0;
    const double RadiusSquared = FMath::Square(Radius);
    const double SearchDistanceSquared = FMath::Square(ClearDistance + Radius);
    for (int32 Slot = AllySlots; Slot < HostileSlotEnd; ++Slot)
    {
        const FUnit& Target = Units[Slot];
        if (&Target == &Launched || !IsStanding(Slot) || Target.SpawnSerial == 0
            || Launched.BodyContactVictims.Contains(Target.SpawnSerial) || IsDojoCourtPosition(Target.Location))
        {
            continue;
        }
        const FVector Offset = Target.Location - Start;
        const double DistanceSquared = Offset.SizeSquared();
        if (DistanceSquared > SearchDistanceSquared)
        {
            continue;
        }
        const double Along = FVector::DotProduct(Offset, Direction);
        const double OffsetSquared = FMath::Max(0.0, DistanceSquared - FMath::Square(Along));
        if (Along <= 0.0 || OffsetSquared > RadiusSquared)
        {
            continue;
        }
        const double Entry = FMath::Max(0.0, Along - FMath::Sqrt(RadiusSquared - OffsetSquared));
        if (Entry <= ClearDistance)
        {
            Contacts.Add({Slot, Entry});
        }
    }
    Contacts.Sort([](const FBodyContact& A, const FBodyContact& B)
    {
        return A.Distance == B.Distance ? A.Slot < B.Slot : A.Distance < B.Distance;
    });

    double RemainingTravel = Travel;
    bool bPlayedImpact = false;
    for (const FBodyContact& Contact : Contacts)
    {
        const double Speed = FVector::DotProduct(Launched.Velocity, Direction);
        if (Contact.Distance > RemainingTravel || Speed < MinimumSpeed
            || Launched.BodyContactVictims.Num() >= Launched.BodyContactLimit)
        {
            break;
        }
        FUnit& Target = Units[Contact.Slot];
        const FVector At = Start + Direction * Contact.Distance;
        if (!CanMoveGrabbedBody(At, Target.Location))
        {
            continue;
        }

        Launched.BodyContactVictims.Add(Target.SpawnSerial);
        const double Power = FMath::Clamp((Speed - MinimumSpeed) / 6300.0, 0.0, 1.0);
        const double RecoilScale = ImpactLaunchScale(Target.ImpactPercent, .22);
        const int32 Damage = FMath::RoundToInt(FMath::Lerp(23.0, 54.0, Power));
        ApplyCleanUnitDamage(Target, Damage);
        Defeated += Target.Health <= 0;
        ++LaunchBodyContacts;
        Target.Velocity = Direction * FMath::Clamp(Speed * .56 * RecoilScale, 1250.0, 4750.0)
            + FVector::UpVector * FMath::Lerp(420.0, 820.0, Power);
        Target.LaunchClock = float(FMath::Lerp(.95, 1.45, Power));
        Target.StructureImpulse = FMath::Min(102.f, 14.f + Launched.StructureImpulse * float(.51 + .21 * Power));
        Target.Breach = {};
        Target.CueClock = Target.RecoveryPoseClock = 0.f;
        InterruptTapTarget(Target);
        Target.PlayerLaunchSerial = 0;
        Target.AttackClock = .55f;
        Target.Facing = Direction.GetSafeNormal2D(UE_SMALL_NUMBER, Target.Facing);
        const bool bHardHit = Power >= .48;
        AddFlash(At, Direction, bHardHit ? 52.f : 39.f, bHardHit ? 163.f : 117.f, EFlashStyle::Contact);
        if (!bPlayedImpact && SmashImpact)
        {
            UGameplayStatics::PlaySoundAtLocation(this, SmashImpact.Get(), At, bHardHit ? .5f : .32f);
            bPlayedImpact = true;
        }

        const double Retained = bHardHit ? .84 : .90;
        RemainingTravel = Contact.Distance + (RemainingTravel - Contact.Distance) * Retained;
        Launched.Velocity *= Retained;
        Launched.StructureImpulse *= .89f;
    }
    End = Start + Direction * RemainingTravel;
}

bool ARiverlightNeonBattleDirector::TryTakeAirDriveOpening(const FVector& Aim, FVector& Entry, FVector& Exit)
{
    if (!AirDriveOpening || Elapsed > AirDriveBreachCueUntil || !IsValid(Pilot.Get()) || PilotHealth <= 0
        || bGuard || bRequestedAttack || ActiveWeapon || PendingChiCast || HasGrabbedHostile()
        || IsDojoTraining() || IsPilotInSpectrumSanctuary())
    {
        return false;
    }
    const auto& Opening = *AirDriveOpening;
    const FVector Start = Pilot->GetActorLocation();
    const FVector ToOpening = Opening.Impact - Start;
    const FVector Forward = Opening.Direction.GetSafeNormal2D();
    if (Forward.IsNearlyZero() || ToOpening.SizeSquared() > FMath::Square(2500.0)
        || FVector::DotProduct(Aim.GetSafeNormal(), ToOpening.GetSafeNormal()) < .57
        || FVector::DotProduct(ToOpening, Forward) < 80.0)
    {
        return false;
    }

    const auto* Capsule = Pilot->GetCapsuleComponent();
    const double Radius = Capsule->GetScaledCapsuleRadius();
    const double HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
    const FBox CrossBounds = Opening.RemovedBounds.ExpandBy(FVector(Radius, Radius, HalfHeight - 8.0));
    const FVector Ray = Forward * (CrossBounds.GetSize().Size2D() + 100.0);
    const auto ClearLeg = [&](const FVector& From, const FVector& To)
    {
        return CanAdvancePursuit(From, To) && Pilot->HasNeonPursuitRoom(From, To);
    };
    // A rival can graze a bay's edge. Also check a ray through the same bay's wider center.
    const FVector Midpoint = Opening.RemovedBounds.GetCenter();
    const FVector PassCenters[] = {Opening.Impact, FVector(Midpoint.X, Midpoint.Y, Opening.Impact.Z)};
    for (int32 Pass = 0; Pass < UE_ARRAY_COUNT(PassCenters); ++Pass)
    {
        for (const double HeightOffset : {0.0, -48.0, 48.0, -92.0, 92.0})
        {
            const FVector Center = PassCenters[Pass] + FVector(0, 0, HeightOffset);
            if (!CrossBounds.IsInsideOrOn(Center) || Center.Z < HalfHeight + 8.0 || Center.Z > HalfHeight + 16500.0)
            {
                continue;
            }
            FVector Normal;
            float Fraction;
            if (!FMath::LineExtentBoxIntersection(CrossBounds, Center - Ray, Center + Ray, FVector::ZeroVector,
                    Entry, Normal, Fraction)
                || !FMath::LineExtentBoxIntersection(CrossBounds, Center + Ray, Center - Ray, FVector::ZeroVector,
                    Exit, Normal, Fraction))
            {
                continue;
            }
            Entry -= Forward * 14.0;
            Exit += Forward * 14.0;
            if (FVector::DotProduct(Entry - Start, Forward) < 0.0 || !ClearLeg(Start, Entry) || !ClearLeg(Entry, Exit))
            {
                continue;
            }
            UE_LOG(LogRiverlightNeonBattle, Display,
                TEXT("Neon opening claimed hit=%s bounds=%s entry=%s exit=%s weapon=%u center=%d."),
                *Opening.Impact.ToCompactString(), *Opening.RemovedBounds.ToString(), *Entry.ToCompactString(), *Exit.ToCompactString(),
                static_cast<uint32>(AirDriveWeapon), Pass != 0);
            AirDriveOpening.Reset();
            AirDriveBreachCueUntil = -1.f;
            CancelJuggle();
            FinishPursuit(false);
            AddFlash(Entry, Forward, 47.f, 190.f, EFlashStyle::Contact);
            return true;
        }
    }
    return false;
}

void ARiverlightNeonBattleDirector::FinishAirDriveOpening(bool bCrossed)
{
    if (bCrossed && IsValid(Pilot.Get()))
    {
        AirDriveCrossedCueUntil = Elapsed + (CanReachMeridianFromCanopy() ? 5.0f : 2.1f);
        AddFlash(Pilot->GetActorLocation(), Pilot->GetNeonCombatAim(), 47.f, 290.f, EFlashStyle::Contact);
    }
}

bool ARiverlightNeonBattleDirector::IsMeridianAscentApproach(const FVector& Position) const
{
    static const FBox CanopyApproach(FVector(640.0, 1075.0, 340.0), FVector(1790.0, 1750.0, 1040.0));
    return IsValid(City.Get())
        && CanopyApproach.IsInsideOrOn(City->GetActorTransform().InverseTransformPosition(Position));
}

bool ARiverlightNeonBattleDirector::CanReachMeridianFromCanopy() const
{
    return IsValid(Pilot.Get()) && Pilot->IsInFlight() && IsMeridianAscentApproach(Pilot->GetActorLocation());
}

bool ARiverlightNeonBattleDirector::TryBeginMeridianAscent(const FVector& Aim,
    TArray<FVector, TInlineAllocator<5>>& Waypoints, FHitResult& Landing)
{
    if (Elapsed > AirDriveCrossedCueUntil || !CanReachMeridianFromCanopy() || PilotHealth <= 0
        || bGuard || bRequestedAttack || ActiveWeapon || PendingChiCast || HasGrabbedHostile())
    {
        return false;
    }
    const FTransform CityTransform = City->GetActorTransform();
    const FVector Start = Pilot->GetActorLocation();
    const double HalfHeight = Pilot->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const auto ClearLeg = [&](const FVector& From, const FVector& To)
    {
        return CanAdvancePursuit(From, To) && Pilot->HasNeonPursuitRoom(From, To);
    };
    // The inner bays give a view along the deck. A damaged bay is skipped using its own physical floor.
    for (const double BayX : {1470.0, 1030.0, 1910.0, 590.0, 2350.0})
    {
        const double DeckY = 2780.0;
        const FVector Foot = CityTransform.TransformPosition(FVector(BayX, DeckY, 2020.0));
        if (FVector::DotProduct(Aim.GetSafeNormal2D(), (Foot - Start).GetSafeNormal2D()) < .48
            || !FindFighterFloor(Landing, Foot, 24.0, 18.0) || !City->IsIntactMeridianDeck(Landing))
        {
            continue;
        }
        const double CrossingZ = Landing.ImpactPoint.Z + HalfHeight + 171.0;
        FVector BeforeRail = CityTransform.TransformPosition(FVector(BayX, 2470.0, 0.0));
        BeforeRail.Z = CrossingZ;
        const FVector OverDeck(Foot.X, Foot.Y, CrossingZ);
        const FVector DeckContact = Landing.ImpactPoint + FVector(0, 0, HalfHeight);
        if (!ClearLeg(BeforeRail, OverDeck) || !ClearLeg(OverDeck, DeckContact + FVector(0, 0, 7)))
        {
            continue;
        }
        // If a ridge survives, move back within the fractured roof's approach before rising.
        for (const double Backoff : {0.0, 65.0, 130.0, 195.0})
        {
            const FVector Takeoff = Start + CityTransform.TransformVectorNoScale(FVector(0, -Backoff, 0));
            const FVector ClearRoof(Takeoff.X, Takeoff.Y, FMath::Max(Takeoff.Z, Foot.Z - 1180.0));
            if ((Backoff > 0.0 && !ClearLeg(Start, Takeoff)) || !ClearLeg(Takeoff, ClearRoof) || !ClearLeg(ClearRoof, BeforeRail))
            {
                continue;
            }
            Waypoints.Reset();
            if (Backoff > 0.0) { Waypoints.Add(Takeoff); }
            Waypoints.Add(ClearRoof);
            Waypoints.Add(BeforeRail);
            Waypoints.Add(OverDeck);
            Waypoints.Add(DeckContact - FVector(0, 0, 10));
            AirDriveCrossedCueUntil = -1.f;
            CancelJuggle();
            FinishPursuit(false);
            UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon Meridian ascent selected bay=%.0f floor=%s roof=%s."),
                BayX, *Landing.ImpactPoint.ToCompactString(), *ClearRoof.ToCompactString());
            return true;
        }
    }
    return false;
}

bool ARiverlightNeonBattleDirector::TryBeginMeridianGridApproach(const FVector& Aim,
    TArray<FVector, TInlineAllocator<5>>& Waypoints, FHitResult& Landing)
{
    if (!IsValid(Pilot.Get()) || !IsValid(City.Get()) || PilotHealth <= 0
        || bGuard || bRequestedAttack || ActiveWeapon || PendingChiCast || HasGrabbedHostile())
    {
        return false;
    }

    const FVector Start = Pilot->GetActorLocation();
    const FTransform Transform = City->GetActorTransform();
    const FVector LocalStart = Transform.InverseTransformPosition(Start);
    // This check is reached by the same key used for rival pursuit elsewhere in the city.
    if (LocalStart.Y < 2570.0 || LocalStart.Y > 3070.0 || LocalStart.Z < 2090.0 || LocalStart.Z > 2140.0
        || LocalStart.X < -520.0 || LocalStart.X > 2790.0)
    {
        return false;
    }

    const double HalfHeight = Pilot->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    FVector Foot;
    FHitResult LaunchFloor;
    const bool bLaunchDeck = FindFighterFloor(LaunchFloor, Start - FVector(0.0, 0.0, HalfHeight), 16.0, 22.0)
        && City->IsIntactMeridianDeck(LaunchFloor);
    const bool bWestLanding = City->GetMeridianGridWestApproach(Foot) && FindFighterFloor(Landing, Foot, 24.0, 18.0)
        && City->IsIntactMeridianGridLanding(Landing);
    if (!bLaunchDeck || !bWestLanding)
    {
        UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon East Grid approach floor unavailable origin=%d landing=%d from=%s."),
            bLaunchDeck, bWestLanding, *Start.ToCompactString());
        return false;
    }

    const double Alignment = FVector::DotProduct(Aim.GetSafeNormal2D(), (Foot - Start).GetSafeNormal2D());
    if (Alignment < .88)
    {
        return false;
    }

    const FVector Contact = Landing.ImpactPoint + FVector(0.0, 0.0, HalfHeight);
    const auto ClearLeg = [&](const FVector& From, const FVector& To)
    {
        return CanAdvancePursuit(From, To) && Pilot->HasNeonPursuitRoom(From, To);
    };

    // First try above the north rail. The east landing can provide a path around a surviving arch.
    const FVector EastLanding = Transform.TransformPosition(FVector(3030.0, LocalStart.Y, LocalStart.Z));
    for (const FVector& Gate : {Start, EastLanding})
    {
        const bool bViaEastLanding = Gate != Start;
        if (bViaEastLanding && !ClearLeg(Start, Gate))
        {
            continue;
        }
        for (const double Rise : {188.0, 420.0, 690.0})
        {
            const FVector Takeoff = Gate + FVector(0.0, 0.0, Rise);
            const FVector OverLanding(Foot.X, Foot.Y, Takeoff.Z);
            if (!ClearLeg(Gate, Takeoff) || !ClearLeg(Takeoff, OverLanding)
                || !ClearLeg(OverLanding, Contact + FVector(0.0, 0.0, 7.0)))
            {
                continue;
            }
            Waypoints = {Takeoff, OverLanding, Contact - FVector(0.0, 0.0, 10.0)};
            if (bViaEastLanding)
            {
                Waypoints.Insert(Gate, 0);
            }
            CancelJuggle();
            FinishPursuit(false);
            UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon East Grid approach from=%s floor=%s rise=%.0f east_gate=%d."),
                *Start.ToCompactString(), *Landing.ImpactPoint.ToCompactString(), Rise, bViaEastLanding);
            return true;
        }
    }
    UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon East Grid approach obstructed from=%s floor=%s."),
        *Start.ToCompactString(), *Landing.ImpactPoint.ToCompactString());
    return false;
}

bool ARiverlightNeonBattleDirector::TryBeginMeridianRoofApproach(const FVector& Aim,
    TArray<FVector, TInlineAllocator<5>>& Waypoints, FHitResult& Landing)
{
    if (!IsValid(Pilot.Get()) || !IsValid(City.Get()) || PilotHealth <= 0 || Aim.Z < .16
        || bGuard || bRequestedAttack || ActiveWeapon || PendingChiCast || HasGrabbedHostile()
        || !Pilot->GetCharacterMovement()->IsMovingOnGround())
    {
        return false;
    }

    const FVector Start = Pilot->GetActorLocation();
    const double HalfHeight = Pilot->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    FVector RoofFoot;
    FHitResult LaunchFloor;
    if (!Pilot->GetCharacterMovement()->CurrentFloor.IsWalkableFloor()
        || !FindFighterFloor(LaunchFloor, Start - FVector(0, 0, HalfHeight), 16.0, 22.0)
        || !City->IsIntactMeridianGridEastExit(LaunchFloor)
        || !City->GetMeridianEastRoofApproach(RoofFoot)
        || FVector::DotProduct(Aim.GetSafeNormal2D(), (RoofFoot - Start).GetSafeNormal2D()) < .83
        || !FindFighterFloor(Landing, RoofFoot, 28.0, 20.0) || !City->IsIntactMeridianEastRoof(Landing))
    {
        return false;
    }

    const FVector Contact = Landing.ImpactPoint + FVector(0, 0, HalfHeight);
    const FVector Rise(Start.X, Start.Y, Contact.Z + 340.0);
    const FVector AboveRoof(RoofFoot.X, RoofFoot.Y, Rise.Z);
    const auto ClearLeg = [&](const FVector& From, const FVector& To)
    {
        return CanAdvancePursuit(From, To) && Pilot->HasNeonPursuitRoom(From, To);
    };
    if (!ClearLeg(Start, Rise) || !ClearLeg(Rise, AboveRoof)
        || !ClearLeg(AboveRoof, Contact + FVector(0, 0, 7)))
    {
        UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon East Grid roof approach blocked from=%s floor=%s."),
            *Start.ToCompactString(), *Landing.ImpactPoint.ToCompactString());
        return false;
    }

    Waypoints = {Rise, AboveRoof, Contact - FVector(0, 0, 10)};
    CancelJuggle();
    FinishPursuit(false);
    UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon East Grid supported roof approach from=%s floor=%s item=%d."),
        *Start.ToCompactString(), *Landing.ImpactPoint.ToCompactString(), Landing.Item);
    return true;
}

bool ARiverlightNeonBattleDirector::TryRedirectMeridianLanding(const FVector& From, const FVector& FormerDeck,
    TArray<FVector, TInlineAllocator<5>>& Waypoints, FHitResult& Landing) const
{
    if (!IsValid(City.Get()) || !IsValid(Pilot.Get()))
    {
        return false;
    }

    const FTransform Transform = City->GetActorTransform();
    const double HalfHeight = Pilot->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const double PreviousBay = Transform.InverseTransformPosition(FormerDeck).X;
    for (const double Offset : {-440.0, 440.0, -880.0, 880.0})
    {
        const double Bay = PreviousBay + Offset;
        if (Bay < 589.0 || Bay > 2351.0)
        {
            continue;
        }
        const FVector Foot = Transform.TransformPosition(FVector(Bay, 2780.0, 2020.0));
        if (!FindFighterFloor(Landing, Foot, 24.0, 18.0) || !City->IsIntactMeridianDeck(Landing))
        {
            continue;
        }
        const FVector Contact = Landing.ImpactPoint + FVector(0, 0, HalfHeight);
        const double CrossingZ = Contact.Z + 171.0;
        const FVector Rise(From.X, From.Y, FMath::Max(From.Z, CrossingZ));
        const FVector OverDeck(Foot.X, Foot.Y, Rise.Z);
        if (!CanAdvancePursuit(From, Rise) || !Pilot->HasNeonPursuitRoom(From, Rise)
            || !CanAdvancePursuit(Rise, OverDeck) || !Pilot->HasNeonPursuitRoom(Rise, OverDeck)
            || !Pilot->HasNeonPursuitRoom(OverDeck, Contact + FVector(0, 0, 7)))
        {
            continue;
        }

        Waypoints = {Rise, OverDeck, Contact - FVector(0, 0, 10)};
        UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon Meridian ascent redirected bay=%.0f floor=%s."),
            Bay, *Landing.ImpactPoint.ToCompactString());
        return true;
    }
    return false;
}

bool ARiverlightNeonBattleDirector::BeginPursuit(const FVector& Aim, ERiverlightNeonWeapon Weapon)
{
    if (!IsValid(Pilot.Get()) || bGuard || PilotHealth <= 0 || bRequestedAttack || ActiveWeapon
        || PendingChiCast || HasGrabbedHostile())
    {
        return false;
    }

    const FVector Start = Pilot->GetActorLocation();
    const FVector Facing = Aim.GetSafeNormal();
    PursuitWaypoint.Reset();
    if (Juggle && Juggle->Phase == EJugglePhase::Loft)
    {
        if (Juggle->LoftWeapon != ERiverlightNeonWeapon::Unarmed && Juggle->LoftWeapon != Weapon)
        {
            return false;
        }
        if (const auto* Unit = ReadJuggleTarget(16.0))
        {
            const FVector Offset = Unit->Location - Start;
            if (Offset.SizeSquared() <= FMath::Square(2200.0)
                && FVector::DotProduct(Facing, Offset.GetSafeNormal()) >= .27
                && CanAdvancePursuit(Start, Unit->Location) && HasClearStrike(Start, Unit->Location))
            {
                PursuitSlot = Juggle->Slot;
                PursuitWeapon = Weapon;
                PursuitLaunchSerial = Juggle->LaunchSerial;
                PursuitFollowUpUntil = -1.f;
                Units[PursuitSlot].bPursuedThisLaunch = true;
                Juggle->Phase = EJugglePhase::Pursuit;
                Juggle->Until = FMath::Max(Juggle->Until, Elapsed + .58f);
                AddFlash(Start + Facing * 100.0, Facing, 47.f, 320.f);
                return true;
            }
            return false;
        }
    }
    int32 BestSlot = INDEX_NONE;
    double BestScore = TNumericLimits<double>::Max();
    bool bBestThroughBreach = false;
    TOptional<FVector> BestWaypoint;
    for (int32 Slot = AllySlots; Slot < Units.Num(); ++Slot)
    {
        const FUnit& Unit = Units[Slot];
        if (!CanPilotContact(Slot) || Unit.PlayerLaunchSerial == 0
            || Unit.bPursuedThisLaunch || Unit.LaunchClock < .12f)
        {
            continue;
        }
        const bool bBreach = IsBreachReady(Unit);
        const FVector Offset = Unit.Location - Start;
        const double Distance = Offset.Size();
        const double Alignment = FVector::DotProduct(Facing, Offset.GetSafeNormal());
        const double Score = Distance + 2400.0 * (1.0 - Alignment) - (bBreach ? 1250.0 : 0.0);
        if (Distance < (bBreach ? 240.0 : 300.0) || Distance > (bBreach ? 6200.0 : 4300.0)
            || Alignment < (bBreach ? .48 : .57) || Score >= BestScore)
        {
            continue;
        }
        TOptional<FVector> CandidateWaypoint;
        const bool bClear = bBreach ? FindBreachPursuitPath(Unit, Start, CandidateWaypoint)
            : CanAdvancePursuit(Start, Unit.Location) && HasClearStrike(Start, Unit.Location);
        if (bClear)
        {
            BestSlot = Slot;
            BestScore = Score;
            bBestThroughBreach = bBreach;
            BestWaypoint = CandidateWaypoint;
        }
    }
    if (BestSlot == INDEX_NONE)
    {
        return false;
    }

    CancelJuggle();
    auto& Target = Units[BestSlot];
    PursuitSlot = BestSlot;
    PursuitWeapon = Weapon;
    PursuitLaunchSerial = Target.PlayerLaunchSerial;
    Target.bPursuedThisLaunch = true;
    PursuitFollowUpUntil = -1.f;
    PursuitWaypoint = BestWaypoint;
    if (bBestThroughBreach)
    {
        Juggle.Emplace(FJuggleWindow{BestSlot, Target.SpawnSerial, Target.PlayerLaunchSerial,
            EJugglePhase::Pursuit, Elapsed + FMath::Min(.94f, Target.LaunchClock), true});
    }
    AddFlash(Start + Facing * 120.0, Facing, 49.f, 370.f);
    return true;
}

bool ARiverlightNeonBattleDirector::ReadPursuit(FVector& Location, FVector& Velocity) const
{
    if (PilotHealth <= 0 || !CanPilotContact(PursuitSlot) || PursuitLaunchSerial == 0)
    {
        return false;
    }
    const FUnit& Unit = Units[PursuitSlot];
    if (!Unit.bPresent || Unit.Health <= 0 || Unit.LaunchClock <= 0.f || Unit.PlayerLaunchSerial != PursuitLaunchSerial)
    {
        return false;
    }
    if (IsJugglePursuit() && !ReadJuggleTarget(9.0))
    {
        return false;
    }
    Location = Unit.Location;
    Velocity = Unit.Velocity;
    return true;
}

void ARiverlightNeonBattleDirector::FinishPursuit(bool bReachedRange)
{
    PursuitWaypoint.Reset();
    if (bReachedRange && IsValid(Pilot.Get()))
    {
        PursuitFollowUpUntil = Elapsed + .32f;
        if (IsJugglePursuit())
        {
            if (ReadJuggleTarget(42.0))
            {
                Juggle->Phase = EJugglePhase::Rehit;
                Juggle->Until = Elapsed + (Juggle->bThroughBreach ? .78f : .54f);
                PursuitFollowUpUntil = Juggle->Until;
            }
            else
            {
                CancelJuggle();
            }
        }
        else if (CanPilotContact(PursuitSlot))
        {
            const auto& Target = Units[PursuitSlot];
            const bool bBreach = IsBreachReady(Target);
            const bool bOpenAir = PursuitWeapon == ERiverlightNeonWeapon::Unarmed && !IsPracticeUnit(Target)
                && Target.LaunchClock >= .12f && Target.Location.Z >= GetUnitGroundZ(Target) + 42.0;
            if (PursuitLaunchSerial != 0 && Target.PlayerLaunchSerial == PursuitLaunchSerial && (bBreach || bOpenAir)
                && HasJuggleFlightClearance() && HasPursuitCatchClearance(Target.Location))
            {
                Juggle.Emplace(FJuggleWindow{PursuitSlot, Target.SpawnSerial, PursuitLaunchSerial,
                    EJugglePhase::Rehit, Elapsed + (bBreach ? .78f : .68f), bBreach});
                PursuitFollowUpUntil = Juggle->Until;
            }
        }
        if (Juggle && Juggle->Phase == EJugglePhase::Rehit && Juggle->LaunchSerial == PursuitLaunchSerial
            && !IsDojoTraining())
        {
            UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon air catch spawn=%llu launch=%llu breach=%d."),
                Juggle->SpawnSerial, Juggle->LaunchSerial, Juggle->bThroughBreach);
        }
        PilotCooldown = FMath::Min(PilotCooldown, .035f);
        const FVector Facing = Pilot->GetNeonCombatAim();
        AddFlash(Pilot->GetActorLocation() + Facing * 105.0, Facing, 37.f, 170.f);
    }
    else
    {
        if (IsJugglePursuit()) { CancelJuggle(); }
        PursuitSlot = INDEX_NONE;
        PursuitWeapon = ERiverlightNeonWeapon::Unarmed;
        PursuitLaunchSerial = 0;
        PursuitFollowUpUntil = -1.f;
    }
}

FVector ARiverlightNeonBattleDirector::GetPursuitFollowUpAim(const FVector& Aim) const
{
    FVector Location, Velocity;
    if (!IsValid(Pilot.Get()) || Elapsed > PursuitFollowUpUntil || !ReadPursuit(Location, Velocity)
        || !HasPursuitCatchClearance(Location))
    {
        return Aim;
    }
    const FVector ToTarget = Location - Pilot->GetActorLocation();
    if (ToTarget.SizeSquared() <= FMath::Square(780.0)
        && FVector::DotProduct(Aim, ToTarget.GetSafeNormal()) >= .35)
    {
        return (ToTarget + Velocity * .045).GetSafeNormal();
    }
    return Aim;
}

void ARiverlightNeonBattleDirector::SetGuard(bool bHeld, ERiverlightNeonWeapon Weapon)
{
    const bool bWasGuarding = bGuard;
    bGuard = bHeld && PilotHealth > 0;
    if (bGuard && bWasGuarding && Weapon != GuardWeapon)
    {
        CancelWeaponCounter();
        GuardReturnOffer.Reset();
        UnarmedGuardUntil = -1.f;
    }
    GuardWeapon = bGuard ? Weapon : ERiverlightNeonWeapon::Unarmed;
    if (bGuard && !bWasGuarding)
    {
        GuardRaisedAt = Elapsed;
        UnarmedGuardUntil = Weapon == ERiverlightNeonWeapon::Unarmed ? Elapsed + .22f : -1.f;
        GuardReturnOffer.Reset();
        PendingGuardReturn.Reset();
        bWeaponGuardSpent = false;
        CancelWeaponCounter();
        if (bRequestedAttack || TapTarget)
        {
            SetGroundCombatCue(TEXT("Guard raised  |  String ended"));
        }
        TapTarget.Reset();
        bRequestedAttack = false;
        CancelNeonWeapon(TEXT("guard_raised"));
        ClearWeaponGroundLink();
        CancelJuggle();
        FinishPursuit(false);
        CancelGrab();
        if (IsDojoTraining())
        {
            TryArmDojoGuardDrill();
        }
    }
}

void ARiverlightNeonBattleDirector::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!IsValid(Pilot.Get()))
    {
        return;
    }
    if (IsValid(City.Get()))
    {
        City->UpdateLearningFields(Pilot->GetActorLocation(), DeltaSeconds);
    }
    Accumulator += FMath::Min(DeltaSeconds, .10f);
    bool bSimulated = false;
    while (Accumulator >= FixedStep)
    {
        Step(FixedStep);
        Accumulator -= FixedStep;
        bSimulated = true;
    }
    if (bAssetsReady && bSimulated)
    {
        Present();
    }
}

void ARiverlightNeonBattleDirector::Step(float Seconds)
{
    Elapsed += Seconds;
    WaveClock -= Seconds;
    ReinforcementClock -= Seconds;
    PilotCooldown -= Seconds;
    HitGrace -= Seconds;
    GuardFlash -= Seconds;
    GrabCooldown -= Seconds;
    const FVector PilotLocation = Pilot->GetActorLocation();
    if (!bSiegeStarted && IsValid(City.Get())
        && !ARiverlightNeonBattleCity::CurrentExchangeArrivalBounds().IsInsideOrOn(
            City->GetActorTransform().InverseTransformPosition(PilotLocation)))
    {
        BeginSiege(TEXT("left_arrival"));
    }
    if (IsPilotInSpectrumSanctuary())
    {
        bRequestedAttack = false;
        GuardReturnOffer.Reset();
        PendingGuardReturn.Reset();
        UnarmedGuardUntil = -1.f;
        CancelGrab();
        CancelNeonChiCast();
        CancelNeonWeapon(TEXT("sanctuary"));
        ClearWeaponGroundLink();
        CancelWeaponCounter();
        CancelJuggle();
        FinishPursuit(false);
    }
    UpdateDojoTarget(Seconds);
    if (Juggle && !ReadJuggleTarget(0.0)) { CancelJuggle(); }
    UpdateGrab(Seconds);
    AdvanceChi(Seconds);
    if (PilotHealth > 0 && PilotHealth < 100 && HitGrace < -3.75f)
    {
        RecoveryClock += Seconds;
        if (RecoveryClock >= .65f)
        {
            ++PilotHealth;
            RecoveryClock -= .65f;
        }
    }
    for (FFlash& Flash : Flashes)
    {
        Flash.Life -= Seconds;
    }

    if (HasActiveBoostKick())
    {
        if (!Pilot->CanUseNeonBoostKick(AttackAim))
        {
            bRequestedAttack = false;
        }
    }
    else if (bRequestedAttack && !UsesMixedFinisherPose() && (PendingAttackTime -= Seconds) <= 0.f && !bPendingTrackedTap)
    {
        bRequestedAttack = false;
        bPendingTrackedTap = false;
        ResolvePilotAttack();
    }
    if (bSiegeStarted && PilotHealth > 0 && (WaveClock <= 0.f || (Wave > 0 && GetEnemyCount() < 18)))
    {
        SendWave();
    }
    if (PilotHealth > 0 && ReinforcementClock <= 0.f)
    {
        ReinforcementClock = 5.5f;
        int32 Restored = 0;
        for (int32 Index = 0; Index < AllySlots && Restored < 3; ++Index)
        {
            if (!Units[Index].bPresent)
            {
                const FVector Offset = FRotator(0.0, Index * 137.5, 0.0).Vector() * 1150.0;
                Restored += SpawnUnit(Index, Pilot->GetActorLocation() + Offset);
            }
        }
    }

    CrowdCells.Reset();
    // The upper lanes have no ground swarm to share launch pressure. Let waiting Gliders
    // circle while one commits, without retracting strikes already in motion.
    const bool bUpperAirPressure = HasUpperAirPressure(PilotLocation);
    int32 PilotCues = 0;
    int32 PilotAirCues = 0;
    for (int32 Index = 0; Index < UnitSlots; ++Index)
    {
        const FUnit& Unit = Units[Index];
        if (IsStanding(Index) && !IsPracticeUnit(Unit))
        {
            CrowdCells.Add(CrowdCell(Unit.Location), Index);
            const bool bCue = Unit.bTargetsPilot && Unit.CueClock > 0.f;
            PilotCues += bCue;
            PilotAirCues += bCue && Unit.Role == ERole::Glider;
        }
    }
    for (int32 Index = 0; Index < UnitSlots; ++Index)
    {
        const FUnit& Unit = Units[Index];
        const bool bHadPilotCue = IsStanding(Index) && !IsPracticeUnit(Unit) && Unit.bTargetsPilot && Unit.CueClock > 0.f;
        const bool bMayCuePilotAir = !bUpperAirPressure || (PilotAirCues == 0 && Elapsed >= NextUpperAirCue);
        UpdateUnit(Index, PilotLocation, Seconds, PilotCues < 5, bMayCuePilotAir);
        const bool bHasPilotCue = IsStanding(Index) && !IsPracticeUnit(Unit) && Unit.bTargetsPilot && Unit.CueClock > 0.f;
        const int32 CueDelta = static_cast<int32>(bHasPilotCue) - static_cast<int32>(bHadPilotCue);
        PilotCues += CueDelta;
        if (Unit.Role == ERole::Glider)
        {
            PilotAirCues += CueDelta;
            if (bUpperAirPressure && CueDelta != 0)
            {
                if (CueDelta > 0)
                {
                    UE_LOG(LogRiverlightNeonBattle, Display,
                        TEXT("Neon upper air cue spawn=%llu move=%u active=%d."), Unit.SpawnSerial,
                        static_cast<uint32>(Unit.Move), PilotAirCues);
                }
                else
                {
                    NextUpperAirCue = FMath::Max(NextUpperAirCue, Elapsed + .48f);
                }
            }
        }
    }
}


void ARiverlightNeonBattleDirector::PickTarget(int32 Index, const FVector& PilotLocation)
{
    FUnit& Unit = Units[Index];
    Unit.Target = INDEX_NONE;
    const FVector ToPilot = PilotLocation - Unit.Location;
    const bool bGlides = Unit.Role == ERole::Glider;
    const bool bCanReachPilot = !IsDojoTraining() && !IsPilotInSpectrumSanctuary()
        && (bGlides || FMath::Abs(ToPilot.Z) < 240.0);
    const bool bInPursuitRange = bGlides
        ? ToPilot.SizeSquared2D() < FMath::Square(4700.0) && FMath::Abs(ToPilot.Z) < 14600.0
        : ToPilot.SizeSquared() < FMath::Square(4050.0);
    Unit.bTargetsPilot = !IsAlly(Index) && PilotHealth > 0 && bCanReachPilot && bInPursuitRange
        && ((Index / 3 + Wave) % 4 < 2 || ToPilot.SizeSquared() < FMath::Square(690.0));
    if (Unit.bTargetsPilot)
    {
        return;
    }

    const bool bSpireGuard = Index < SpireGuardSlots && IsValid(City.Get());
    const FVector Post = bSpireGuard ? SpectrumGuardPost(Index) : FVector::ZeroVector;
    double Closest = TNumericLimits<double>::Max();
    const int32 First = IsAlly(Index) ? AllySlots : 0;
    const int32 End = IsAlly(Index) ? HostileSlotEnd : AllySlots;
    for (int32 Other = First; Other < End; ++Other)
    {
        if (!IsStanding(Other) || IsDojoCourtPosition(Units[Other].Location)
            || (Unit.ElevatedFloorZ > 0.0 && FMath::Abs(Units[Other].Location.Z - Unit.Location.Z) >= 240.0)
            || (bSpireGuard && FVector::DistSquared2D(Units[Other].Location, Post) > FMath::Square(1800.0)))
        {
            continue;
        }
        const FVector Delta = Units[Other].Location - Unit.Location;
        const double Distance = Delta.SizeSquared2D() + Delta.Z * Delta.Z * (Unit.Role == ERole::Glider ? .7 : 4.0);
        if (Distance < Closest)
        {
            Closest = Distance;
            Unit.Target = Other;
        }
    }
    if (!IsAlly(Index) && Unit.Target == INDEX_NONE && PilotHealth > 0 && bCanReachPilot)
    {
        Unit.bTargetsPilot = true;
    }
}

FVector ARiverlightNeonBattleDirector::FindSpacing(const FUnit& Unit) const
{
    FVector Push = FVector::ZeroVector;
    const FIntPoint Cell = CrowdCell(Unit.Location);
    for (int32 Y = -1; Y <= 1; ++Y)
    {
        for (int32 X = -1; X <= 1; ++X)
        {
            const int32* Index = CrowdCells.Find(Cell + FIntPoint(X, Y));
            if (!Index || &Unit == &Units[*Index])
            {
                continue;
            }
            const FVector Away = Unit.Location - Units[*Index].Location;
            const double Distance = Away.Size2D();
            if (Distance > 1.0 && Distance < 105.0 && FMath::Abs(Away.Z) < 140.0)
            {
                Push += Away.GetSafeNormal2D() * (105.0 - Distance) * 7.0;
            }
        }
    }
    return Push.GetClampedToMaxSize(390.0);
}

const ARiverlightNeonBattleDirector::FRivalAttack& ARiverlightNeonBattleDirector::GetRivalAttack(ERivalMove Move)
{
    static constexpr FRivalAttack Attacks[] = {
        { .31f, .34f, 185.0, 206.0, .59, 0.0, 9, 0.0 },
        { .45f, .44f, 346.0, 189.0, .71, 970.0, 13, 0.0 },
        { .49f, .40f, 290.0, 205.0, .63, 540.0, 13, 0.0 },
        { .73f, .66f, 255.0, 300.0, .28, 180.0, 20, 4820.0 },
        { .54f, .49f, 457.0, 223.0, .56, 1370.0, 16, 3670.0 },
        { .41f, .43f, 240.0, 270.0, .19, 0.0, 12, 0.0 },
    };
    static_assert(UE_ARRAY_COUNT(Attacks) == static_cast<int32>(ERivalMove::AirSweep) + 1);
    return Attacks[static_cast<uint8>(Move)];
}

void ARiverlightNeonBattleDirector::AdvanceRivalStrike(FUnit& Unit, const FRivalAttack& Attack, float Seconds)
{
    constexpr float DriveTime = .18f;
    const float Advance = FMath::Clamp(Unit.CueClock, 0.f, DriveTime)
        - FMath::Clamp(Unit.CueClock - Seconds, 0.f, DriveTime);
    const double StepDistance = FMath::Min(Attack.AdvanceSpeed * Advance, Unit.StrikeTravelRemaining);
    if (StepDistance <= 0.0)
    {
        return;
    }

    const FVector Direction = Unit.Role == ERole::Glider ? Unit.StrikeDirection : Unit.Facing;
    FVector Next = Unit.Location + Direction * StepDistance;
    Next.X = FMath::Clamp(Next.X, -CityEdge, CityEdge);
    Next.Y = FMath::Clamp(Next.Y, -CityEdge, CityEdge);
    Next.Z = Unit.Role == ERole::Glider ? FMath::Clamp(Next.Z, UnitFloor + 24.0, 16600.0)
        : Unit.ElevatedFloorZ > 0.0 ? Unit.ElevatedFloorZ : GroundAnchorZ(Next);
    if (FMath::Abs(Next.Z - Unit.Location.Z) > 100.0 || IsDojoCourtPosition(Next)
        || CrossesSpectrumSanctuary(Unit.Location, Next, CrowdSanctuaryPadding))
    {
        Unit.StrikeTravelRemaining = 0.0;
        return;
    }

    FCollisionObjectQueryParams Geometry(ECC_WorldStatic);
    Geometry.AddObjectTypesToQuery(ECC_WorldDynamic);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NeonRivalAdvance), false, this);
    Query.AddIgnoredActor(Pilot.Get());
    FHitResult Wall;
    if (GetWorld()->SweepSingleByObjectType(Wall, Unit.Location, Next, FQuat::Identity, Geometry,
        FCollisionShape::MakeSphere(Unit.Role == ERole::Bulwark ? 47.f : 36.f), Query))
    {
        FVector Stop = Wall.Location;
        if (!Wall.bStartPenetrating && !CrossesSpectrumSanctuary(Unit.Location, Stop, CrowdSanctuaryPadding)
            && (Unit.ElevatedFloorZ <= 0.0 || FollowFighterFloor(Unit, Stop)))
        {
            Unit.Location = Stop;
        }
        Unit.StrikeTravelRemaining = 0.0;
        return;
    }
    if (Unit.ElevatedFloorZ > 0.0 && !FollowFighterFloor(Unit, Next))
    {
        Unit.StrikeTravelRemaining = 0.0;
        return;
    }
    Unit.Location = Next;
    Unit.StrikeTravelRemaining -= StepDistance;
}

void ARiverlightNeonBattleDirector::UpdateUnit(int32 Index, const FVector& PilotLocation,
    float Seconds, bool bMayCuePilot, bool bMayCuePilotAir)
{
    FUnit& Unit = Units[Index];
    if (!Unit.bPresent || Index == GrabbedSlot)
    {
        return;
    }
    if (Unit.LaunchClock > 0.f || Unit.bFallingFromSupport)
    {
        Unit.CueClock = Unit.RecoveryPoseClock = 0.f;
        UpdateLaunched(Unit, Seconds);
        return;
    }
    if (Unit.Health <= 0)
    {
        Unit.bPresent = false;
        return;
    }
    if (IsPracticeUnit(Unit))
    {
        return;
    }
    if (Unit.ElevatedFloorZ > 0.0 && (!IsValid(City.Get())
        || !City->IsTraversalSurfaceIntact(Unit.FloorSurface.Get(), Unit.FloorItem)))
    {
        Unit.bFallingFromSupport = true;
        Unit.CueClock = Unit.RecoveryPoseClock = 0.f;
        Unit.StrikeTravelRemaining = 0.0;
        Unit.Velocity = FVector::ZeroVector;
        UpdateLaunched(Unit, Seconds);
        return;
    }
    if (Unit.bTargetsPilot && (IsDojoTraining() || IsPilotInSpectrumSanctuary()))
    {
        Unit.bTargetsPilot = false;
        Unit.CueClock = Unit.PickClock = 0.f;
    }
    if (Unit.CueClock > 0.f)
    {
        AdvanceRivalStrike(Unit, GetRivalAttack(Unit.Move), Seconds);
        Unit.CueClock -= Seconds;
        if (Unit.CueClock <= 0.f)
        {
            ResolveSwing(Index, PilotLocation);
        }
        return;
    }

    Unit.AttackClock -= Seconds;
    if (Unit.RecoveryPoseClock > 0.f)
    {
        Unit.RecoveryPoseClock -= Seconds;
        return;
    }
    Unit.PickClock -= Seconds;
    if (Unit.PickClock <= 0.f)
    {
        Unit.PickClock = Random.FRandRange(.30f, .62f);
        PickTarget(Index, PilotLocation);
    }

    FVector Goal = Unit.Location;
    if (Unit.bTargetsPilot && PilotHealth > 0)
    {
        Goal = PilotLocation;
    }
    else if (IsStanding(Unit.Target))
    {
        Goal = Units[Unit.Target].Location;
    }
    else if (Index < SpireGuardSlots && IsValid(City.Get()))
    {
        Goal = SpectrumGuardPost(Index);
    }

    const FVector ToGoal = Goal - Unit.Location;
    const bool bGlides = Unit.Role == ERole::Glider;
    const double Range = Unit.Role == ERole::Bulwark ? 188.0 : 157.0;
    const FVector Forward = ToGoal.GetSafeNormal2D();
    if (!Forward.IsNearlyZero())
    {
        Unit.Facing = FMath::VInterpNormalRotationTo(Unit.Facing, Forward, Seconds, 380.f);
    }

    const bool bHasOpponent = Unit.bTargetsPilot ? PilotHealth > 0 : IsStanding(Unit.Target);
    const bool bCircleAirLane = bGlides && Unit.bTargetsPilot && !bMayCuePilotAir;
    if (Unit.AttackClock <= 0.f && bHasOpponent && (!Unit.bTargetsPilot || bMayCuePilot) && !bCircleAirLane)
    {
        ERivalMove Move;
        if (Unit.Role == ERole::Bulwark)
        {
            Move = Unit.bAlternateMove ? ERivalMove::Slam : ERivalMove::Bash;
        }
        else if (bGlides)
        {
            Move = ToGoal.Z < -66.0 && (!Unit.bAlternateMove || ToGoal.SizeSquared() > FMath::Square(220.0))
                ? ERivalMove::Dive : ERivalMove::AirSweep;
        }
        else
        {
            Move = Unit.bAlternateMove || ToGoal.SizeSquared() > FMath::Square(182.0)
                ? ERivalMove::Lunge : ERivalMove::Jab;
        }
        const auto& Attack = GetRivalAttack(Move);
        const bool bInRange = ToGoal.SizeSquared() <= FMath::Square(Attack.EntryRange);
        if (bInRange && HasClearStrike(Unit.Location, Goal))
        {
            Unit.Move = Move;
            Unit.bAlternateMove = !Unit.bAlternateMove;
            Unit.StrikeDirection = ToGoal.GetSafeNormal();
            Unit.Facing = Unit.StrikeDirection.GetSafeNormal2D(UE_SMALL_NUMBER, Unit.Facing);
            Unit.StrikeTargetSerial = Unit.bTargetsPilot ? 0 : Units[Unit.Target].SpawnSerial;
            Unit.StrikeTravelRemaining = FMath::Max(0.0,
                (bGlides ? ToGoal.Size() : ToGoal.Size2D()) - Attack.Reach * .58);
            Unit.CueClock = Attack.Windup;
            Unit.Velocity = FVector::ZeroVector;
            return;
        }
    }

    const double Speed = bGlides ? 1550.0 : (Unit.Role == ERole::Bulwark ? 430.0 : 690.0);
    FVector Wanted = FindSpacing(Unit);
    if (bCircleAirLane && !Forward.IsNearlyZero())
    {
        const double Side = Index % 2 == 0 ? 1.0 : -1.0;
        const double RadialSpeed = FMath::Clamp((ToGoal.Size2D() - 420.0) * 3.0, -570.0, Speed);
        Wanted += Forward * RadialSpeed + FVector(-Forward.Y, Forward.X, 0.0) * Side * 385.0;
    }
    else if (ToGoal.SizeSquared2D() > FMath::Square(Range * .73))
    {
        FVector Steering = Forward;
        if (CrossesSpectrumSanctuary(Unit.Location, Goal, CrowdSanctuaryPadding))
        {
            const FVector Center = City->GetActorTransform().TransformPosition(ARiverlightNeonBattleCity::SpectrumSpireCenter());
            const FVector Outward = (Unit.Location - Center).GetSafeNormal2D();
            const FVector Tangent(-Outward.Y, Outward.X, 0.0);
            const double Side = FVector::DotProduct(Tangent, Forward) >= 0.0 ? 1.0 : -1.0;
            Steering = (Tangent * Side + Outward * .32).GetSafeNormal2D();
        }
        Wanted += Steering * Speed;
    }
    else if (Unit.bTargetsPilot && !Forward.IsNearlyZero())
    {
        const double Side = Index % 2 == 0 ? 1.0 : -1.0;
        Wanted += FVector(-Forward.Y, Forward.X, 0.0) * Side * 160.0;
    }
    if (bGlides)
    {
        const double GoalZ = FMath::Clamp(Goal.Z + (Unit.bTargetsPilot ? 147.0 : 104.0), UnitFloor + 30.0, 16600.0);
        Wanted.Z = FMath::Clamp((GoalZ - Unit.Location.Z) * 3.3, -1060.0, 1370.0);
    }
    Unit.Velocity = FMath::VInterpTo(Unit.Velocity, Wanted, Seconds, 5.f);
    FVector Next = Unit.Location + Unit.Velocity * Seconds;
    Next.X = FMath::Clamp(Next.X, -CityEdge, CityEdge);
    Next.Y = FMath::Clamp(Next.Y, -CityEdge, CityEdge);
    Next.Z = bGlides ? FMath::Max(UnitFloor + 30.0, Next.Z)
        : Unit.ElevatedFloorZ > 0.0 ? Unit.ElevatedFloorZ : GroundAnchorZ(Next);

    // Keep street fighters out of the teaching court and use actual walls in the wider city.
    if (IsDojoCourtPosition(Next) && !IsDojoCourtPosition(Unit.Location))
    {
        Next = Unit.Location;
        Unit.Velocity = FVector::ZeroVector;
    }
    if (Next.SizeSquared2D() > FMath::Square(2700.0))
    {
        FHitResult Wall;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(NeonCrowdWall), false, this);
        Query.AddIgnoredActor(Pilot.Get());
        if (GetWorld()->LineTraceSingleByChannel(Wall, Unit.Location, Next, ECC_WorldStatic, Query))
        {
            const FVector AlongWall = FVector::VectorPlaneProject(Next - Unit.Location, Wall.ImpactNormal);
            if (Wall.bStartPenetrating)
            {
                Next = Unit.Location + Wall.ImpactNormal * 10.0;
            }
            else
            {
                Next = Unit.Location + AlongWall;
            }
        }
    }
    if (CrossesSpectrumSanctuary(Unit.Location, Next, CrowdSanctuaryPadding))
    {
        Unit.Velocity = FVector::ZeroVector;
        return;
    }
    if (Unit.ElevatedFloorZ > 0.0 && !Next.Equals(Unit.Location, .01) && !FollowFighterFloor(Unit, Next))
    {
        Unit.Velocity = FVector::ZeroVector;
        return;
    }
    Unit.Location = Next;
}

bool ARiverlightNeonBattleDirector::TryBlockRivalStrike(int32 Slot, const FVector& PilotLocation, bool bHeavy)
{
    FUnit& Attacker = Units[Slot];
    const FVector Threat = (Attacker.Location - PilotLocation).GetSafeNormal();
    const double Facing = FVector::DotProduct(Pilot->GetNeonCombatAim(), Threat);
    const bool bTimed = UnarmedGuardUntil >= Elapsed && GuardWeapon == ERiverlightNeonWeapon::Unarmed
        && !bHeavy && !Pilot->IsInFlight() && Pilot->GetCharacterMovement()->IsMovingOnGround()
        && CanPilotContact(Slot) && Facing >= .54;
    const bool bHeld = bGuard && Facing >= (GuardWeapon == ERiverlightNeonWeapon::Staff ? -.04 : .12);
    if (!bTimed && !bHeld)
    {
        if (bGuard)
        {
            UE_LOG(LogRiverlightNeonBattle, Display,
                TEXT("Neon guard flanked weapon=%u spawn=%llu facing=%.2f threat=%s."),
                static_cast<uint32>(GuardWeapon), Attacker.SpawnSerial, Facing, *Threat.ToCompactString());
        }
        return false;
    }
    if (!IsPracticeUnit(Attacker))
    {
        ++PlayerBlocks;
        ChargeRailBurst(13);
    }
    GuardFlash = .29f;
    const FVector Contact = PilotLocation + Threat * 54.;
    AddFlash(Contact, Threat, bTimed ? 52.f : 41.f, bTimed ? 143.f : 68.f);
    if (bTimed)
    {
        constexpr float ReturnWindow = .90f;
        UnarmedGuardUntil = -1.f;
        GuardReturnOffer = FGuardReturn{Slot, Attacker.SpawnSerial, Elapsed + ReturnWindow};
        Attacker.AttackClock = FMath::Max(Attacker.AttackClock, ReturnWindow);
        PilotCooldown = FMath::Min(PilotCooldown, .09f);
        UGameplayStatics::PlaySoundAtLocation(this, JabImpact, Contact, .64f, 1.22f);
    }
    else
    {
        RecordWeaponBlock(Slot, Facing, bHeavy, Contact);
        SetGroundCombatCue(TEXT("Guard blocked the strike"));
    }
    UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon player block spawn=%llu timed=%d practice=%d integrity=%d."),
        Attacker.SpawnSerial, bTimed, IsPracticeUnit(Attacker), PilotHealth);
    return true;
}

void ARiverlightNeonBattleDirector::ResolveSwing(int32 Index, const FVector& PilotLocation)
{
    FUnit& Unit = Units[Index];
    const bool bAlly = IsAlly(Index);
    const bool bBulwark = Unit.Role == ERole::Bulwark;
    const auto& Attack = GetRivalAttack(Unit.Move);
    Unit.CueClock = 0.f;
    Unit.RecoveryPoseClock = Attack.Recovery;
    Unit.AttackClock = Attack.Recovery + (bAlly ? .23f : .43f) + Random.FRandRange(0.f, .24f);
    const int32 Damage = bAlly ? (bBulwark ? 67 : 43) : Attack.Damage;
    const auto Reaches = [&](const FVector& Target)
    {
        const FVector Delta = Target - Unit.Location;
        return Delta.SizeSquared() <= FMath::Square(Attack.Reach)
            && (Delta.IsNearlyZero(24.0) || FVector::DotProduct(Unit.StrikeDirection, Delta.GetSafeNormal()) >= Attack.MinimumDot)
            && HasClearStrike(Unit.Location, Target);
    };

    if (Unit.bTargetsPilot)
    {
        const FVector ToPilot = PilotLocation - Unit.Location;
        const bool bPractice = IsPracticeUnit(Unit);
        const auto LogDiveResult = [&](const TCHAR* Result)
        {
            if (Unit.Move == ERivalMove::Dive && !bPractice)
            {
                const double Forward = FVector::DotProduct(Unit.StrikeDirection, ToPilot);
                const double Lateral = (ToPilot - Unit.StrikeDirection * Forward).Size();
                UE_LOG(LogRiverlightNeonBattle, Verbose,
                    TEXT("Neon dive resolved spawn=%llu result=%s forward_cm=%.2f lateral_cm=%.2f reach_cm=%.2f minimum_dot=%.2f."),
                    Unit.SpawnSerial, Result, Forward, Lateral, Attack.Reach, Attack.MinimumDot);
            }
        };
        if (PilotHealth <= 0 || (!bPractice && HitGrace > 0.f) || bPractice != IsDojoTraining() || IsPilotInSpectrumSanctuary())
        {
            LogDiveResult(TEXT("ineligible"));
            return;
        }
        if (!Reaches(PilotLocation))
        {
            LogDiveResult(TEXT("miss"));
            return;
        }
        if (TryBlockRivalStrike(Index, PilotLocation, Attack.LaunchSpeed > 0.0))
        {
            LogDiveResult(TEXT("guard"));
            return;
        }
        if (bPractice)
        {
            SetGroundCombatCue(TEXT("Trainer stopped short  |  Tap guard as the strike arrives"));
            return;
        }
        else
        {
            LogDiveResult(TEXT("hit"));
            const bool bInterrupted = bRequestedAttack || TapTarget.IsSet();
            ++DamageInterruptSerial;
            bRequestedAttack = false;
            PendingTapBeat = ETapBeat::None;
            TapTarget.Reset();
            GuardReturnOffer.Reset();
            PendingGuardReturn.Reset();
            UnarmedGuardUntil = -1.f;
            SetGroundCombatCue(bGuard ? TEXT("Hit from outside guard  |  Face the attacker")
                : bInterrupted ? TEXT("Rival interrupted the string") : TEXT("Hit  |  Recovering"));
            PilotHealth = FMath::Max(0, PilotHealth - Damage);
            CancelWeaponCounter();
            CancelNeonWeapon(TEXT("rival_hit"));
            CancelJuggle();
            CancelGrab();
            const bool bLaunch = Attack.LaunchSpeed > 0.0;
            PilotCooldown = FMath::Max(bLaunch ? .30f : .24f, PilotCooldown);
            HitGrace = bLaunch ? 1.18f : .48f;
            AddFlash(PilotLocation, ToPilot.GetSafeNormal(), bLaunch ? 72.f : 47.f, bLaunch ? 213.f : 94.f);
            if (bLaunch)
            {
                const FVector Away = ToPilot.GetSafeNormal2D();
                const FVector Direction = Away.IsNearlyZero() ? Unit.Facing : Away;
                Pilot->ApplyNeonBattleLaunch(Direction * Attack.LaunchSpeed + FVector(0, 0, 900.0), 1.01f);
                UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon pilot launched by rival move=%u health=%d."),
                    static_cast<uint32>(Unit.Move), PilotHealth);
            }
            if (PilotHealth <= 0)
            {
                bGuard = false;
                bRequestedAttack = false;
                UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon battle pilot down wave=%d defeated=%d."),
                    Wave, Defeated);
            }
        }
        return;
    }

    if (!IsStanding(Unit.Target) || IsPracticeUnit(Units[Unit.Target])
        || IsDojoCourtPosition(Units[Unit.Target].Location) || Units[Unit.Target].SpawnSerial != Unit.StrikeTargetSerial)
    {
        return;
    }
    FUnit& Target = Units[Unit.Target];
    const FVector ToTarget = Target.Location - Unit.Location;
    if (Reaches(Target.Location))
    {
        ApplyCleanUnitDamage(Target, Damage);
        AddFlash(Target.Location + FVector(0, 0, 24.0), ToTarget.GetSafeNormal(), 21.f, 49.f);
        const bool bAllySmash = bAlly && Attack.LaunchSpeed > 0.0;
        if (Target.Health <= 0 || bAllySmash)
        {
            Defeated += bAlly && Target.Health <= 0;
            Target.CueClock = Target.RecoveryPoseClock = 0.f;
            Target.Velocity = ToTarget.GetSafeNormal() * (bAllySmash ? 3010.0 : 470.0)
                + FVector(0, 0, bAllySmash ? 1040.0 : 255.0);
            Target.LaunchClock = bAllySmash ? 1.24f : .41f;
            Target.StructureImpulse = bAllySmash ? 67.f : 0.f;
            Target.BodyContactLimit = 0;
            Target.BodyContactVictims.Reset();
            Target.Breach = {};
            InterruptTapTarget(Target);
            Target.PlayerLaunchSerial = 0;
        }
    }
}

bool ARiverlightNeonBattleDirector::HasClearStrike(const FVector& From, const FVector& To) const
{
    if (CrossesSpectrumSanctuary(From, To))
    {
        return false;
    }
    FCollisionObjectQueryParams Geometry(ECC_WorldStatic);
    Geometry.AddObjectTypesToQuery(ECC_WorldDynamic);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NeonStrikeSight), false, this);
    Query.AddIgnoredActor(Pilot.Get());
    return !GetWorld()->LineTraceTestByObjectType(From, To, Geometry, Query);
}

bool ARiverlightNeonBattleDirector::TryBraceAgainst(FUnit& Unit, const FVector& Origin, EStrike Strike)
{
    const FVector Toward = (Origin - Unit.Location).GetSafeNormal();
    if (Unit.Move != ERivalMove::Bash || Unit.CueClock <= .10f || Unit.LaunchClock > 0.f
        || FMath::Abs(Toward.Z) > .53 || FVector::DotProduct(Unit.Facing, Toward) < .62)
    {
        return false;
    }
    if (GetStrikeProfile(Strike).Damage >= 60)
    {
        SetGroundCombatCue(TEXT("Heavy strike broke guard"));
        UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon rival guard broken spawn=%llu."), Unit.SpawnSerial);
        return false;
    }
    ++RivalBlocks;
    const bool bChi = Strike == EStrike::ChiTap || Strike == EStrike::ChiCharged;
    SetGroundCombatCue(bChi ? TEXT("Rival blocked chi") : TEXT("Rival blocked  |  String ended"));
    AddFlash(Unit.Location + Toward * 54.0 + FVector(0, 0, 28), Toward, 46.f, 117.f, EFlashStyle::Contact);
    return true;
}

void ARiverlightNeonBattleDirector::ChargeRailBurst(int32 Amount)
{
    RailCharge = FMath::Clamp(RailCharge + Amount, 0, 100);
}

void ARiverlightNeonBattleDirector::PresentRailBurst(const FVector& Origin, const FVector& Aim, const FStrikeProfile& Profile)
{
    const FVector Limit = Origin + Aim * Profile.Range;
    FCollisionObjectQueryParams Geometry(ECC_WorldStatic);
    Geometry.AddObjectTypesToQuery(ECC_WorldDynamic);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NeonRailBurst), false, this);
    Query.AddIgnoredActor(Pilot.Get());
    FHitResult Wall;
    const bool bWall = GetWorld()->LineTraceSingleByObjectType(Wall, Origin, Limit, Geometry, Query);
    const FVector End = bWall ? Wall.ImpactPoint : Limit;
    const double Length = FVector::Distance(Origin, End);
    StrikeStructure(Origin, End + Aim * 22.0, Aim, Profile.CityStrength);
    if (Length > 100.0)
    {
        AddFlash(FMath::Lerp(Origin, End, .5), Aim, 66.f, static_cast<float>(Length), EFlashStyle::Rail);
        AddFlash(Origin + Aim * FMath::Min(290.0, Length * .22), Aim, 97.f, 410.f, EFlashStyle::Smash);
    }
    if (SmashImpact)
    {
        UGameplayStatics::PlaySoundAtLocation(this, SmashImpact.Get(), Origin, .96f, .50f);
    }
}

bool ARiverlightNeonBattleDirector::StrikeStructure(const FVector& From, const FVector& Toward,
    const FVector& Direction, float Strength)
{
    if (IsDojoTraining() || IsPilotInSpectrumSanctuary() || IsDojoCourtPosition(From) || !IsValid(City.Get())
        || !City->BreakAlong(From, Toward, Strength))
    {
        return false;
    }
    AddFlash(Toward, Direction, 44.f, 116.f);
    if (CityImpact)
    {
        UGameplayStatics::PlaySoundAtLocation(this, CityImpact.Get(), Toward, .72f);
    }
    return true;
}

void ARiverlightNeonBattleDirector::ApplyCleanUnitDamage(FUnit& Unit, int32 Damage)
{
    Unit.Health = FMath::Max(0, Unit.Health - Damage);
    const int32 Slot = static_cast<int32>(&Unit - Units.GetData());
    if (!IsAlly(Slot))
    {
        Unit.ImpactPercent = FMath::Min(MaxImpactPercent, Unit.ImpactPercent + Damage);
    }
}

bool ARiverlightNeonBattleDirector::ApplyPilotHit(FUnit& Unit, const FVector& Origin, const FVector& Direction,
    EStrike Strike, bool bDiveSmash, bool bShortRecoil, bool bCanStartJuggle, bool bWeaponCounter, int32 DamageOverride)
{
    const FStrikeProfile& Profile = GetStrikeProfile(Strike);
    FVector Away = (Unit.Location - Origin).GetSafeNormal();
    if (Away.IsNearlyZero())
    {
        Away = Direction;
    }
    const FVector Push = (Away * (1.0 - Profile.AimBias) + Direction * Profile.AimBias).GetSafeNormal();
    const bool bPractice = IsPracticeUnit(Unit);
    const bool bGroundedTarget = !Unit.bFallingFromSupport && Unit.Location.Z <= GetUnitGroundZ(Unit) + 35.0;
    const double MaxHorizontalGain = Strike == EStrike::Smash || Strike == EStrike::GreatOverhead
        || Strike == EStrike::JuggleSlam || Strike == EStrike::JuggleDrive ? .85
        : Strike == EStrike::RailBurst || Strike == EStrike::SwordBreak || Strike == EStrike::StaffWheel ? .65
        : Strike == EStrike::WallRunKick ? .52 : .28;
    const double HorizontalScale = ImpactLaunchScale(Unit.ImpactPercent, MaxHorizontalGain);
    const uint8 BodyContactLimit = bPractice || bShortRecoil ? 0 : GetBodyContactLimit(Strike);
    const double StructureScale = BodyContactLimit > 0 ? ImpactLaunchScale(Unit.ImpactPercent, .28) : 1.0;
    const double Speed = Profile.LaunchSpeed * (bWeaponCounter ? 1.22 : 1.0);
    const FVector Planar = Push.GetSafeNormal2D();
    const bool bJab = Strike == EStrike::Jab || Strike == EStrike::JabFinisher || Strike == EStrike::Cross;

    const int32 Damage = DamageOverride > 0 ? DamageOverride : Profile.Damage;
    ApplyCleanUnitDamage(Unit, Damage + (bWeaponCounter ? 18 : 0));
    const bool bDefeated = Unit.Health <= 0;
    Defeated += bDefeated && !bPractice;
    PlayerLaunches += !bPractice;
    Unit.CueClock = Unit.RecoveryPoseClock = 0.f;
    Unit.AttackClock = .7f;
    Unit.LaunchClock = Profile.LaunchSeconds;
    Unit.bFallingFromSupport = false;
    Unit.bThrownByPilot = false;
    Unit.BodyContactLimit = BodyContactLimit;
    Unit.BodyContactVictims.Reset();
    Unit.PlayerLaunchSerial = ++NextPlayerLaunchSerial;
    Unit.bPursuedThisLaunch = false;
    if (bJab)
    {
        // Contact grazing the floor still lifts into a pursuit. An upswing adds lift.
        const double PlanarSpeed = Speed * FMath::Max(.875, Push.Size2D());
        Unit.Velocity = Planar * PlanarSpeed + FVector(0.0, 0.0, Profile.Lift + FMath::Max(0.0, Push.Z) * Speed * .43);
    }
    else
    {
        Unit.Velocity = Push * Speed + FVector(0.0, 0.0, bDiveSmash ? -560.0 : Profile.Lift);
    }
    Unit.Velocity.X *= HorizontalScale;
    Unit.Velocity.Y *= HorizontalScale;
    if (bShortRecoil && !bDefeated)
    {
        const bool bTracked = Pilot->IsNeonXRActive();
        const double Lift = bTracked ? FMath::Clamp(Unit.Velocity.Z, 85.0, 145.0)
            : FMath::Clamp(Unit.Velocity.Z, 345.0, 585.0);
        const FVector Recoil = FVector(Unit.Velocity.X, Unit.Velocity.Y, 0.0).GetClampedToMaxSize(bTracked ? 235.0 : 1030.0);
        Unit.Velocity = Recoil + FVector(0.0, 0.0, Lift);
    }
    if (bCanStartJuggle && bGroundedTarget && !bDefeated && !Pilot->IsInFlight()
        && Pilot->GetCharacterMovement()->IsMovingOnGround())
    {
        SeedJuggle(Unit, Direction);
    }
    else if (bPractice)
    {
        Unit.Velocity = Unit.Velocity.GetClampedToMaxSize(840.0);
        Unit.LaunchClock = 1.6f;
    }
    Unit.Facing = Planar.IsNearlyZero() ? Unit.Facing : Planar;
    Unit.StructureImpulse = Profile.CityStrength * float(StructureScale);
    Unit.Breach = {};
    const bool bLarge = Profile.LaunchSpeed >= 4500.0;
    const EFlashStyle Style = Profile.bKick ? EFlashStyle::Kick : EFlashStyle::Contact;
    AddFlash(Unit.Location, Push, bLarge ? 63.f : 42.f, bLarge ? 188.f : 142.f, Style);
    return bDefeated;
}

void ARiverlightNeonBattleDirector::SampleBoostKick(const FVector& From, const FVector& To, bool bBlocked, double Seconds)
{
    if (!HasActiveBoostKick())
    {
        return;
    }
    const FStrikeProfile& Profile = GetStrikeProfile(EStrike::BoostKick);
    if (PilotHealth <= 0 || !Pilot->CanUseNeonBoostKick(AttackAim) || From.Equals(To, 0.1))
    {
        bRequestedAttack = false;
        return;
    }

    constexpr double ActiveSeconds = 1.0 / 12.0;
    const double TimeUntilContact = PendingAttackTime;
    PendingAttackTime -= static_cast<float>(Seconds);
    if (PendingAttackTime > 0.f)
    {
        bRequestedAttack = !bBlocked;
        return;
    }

    const double StartAlpha = FMath::Clamp(TimeUntilContact / Seconds, 0.0, 1.0);
    const double EndAlpha = FMath::Clamp((TimeUntilContact + ActiveSeconds) / Seconds, StartAlpha, 1.0);
    const FVector Advance = (To - From).GetSafeNormal();
    const FVector Start = FMath::Lerp(From, To, StartAlpha) + FVector(0, 0, -18.0);
    const FVector Tip = FMath::Lerp(From, To, EndAlpha) + FVector(0, 0, -18.0) + Advance * Profile.Range;
    FCollisionObjectQueryParams Geometry(ECC_WorldStatic);
    Geometry.AddObjectTypesToQuery(ECC_WorldDynamic);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NeonBoostKick), false, this);
    Query.AddIgnoredActor(Pilot.Get());
    FHitResult Wall;
    const bool bWall = GetWorld()->SweepSingleByObjectType(Wall, Start, Tip, FQuat::Identity, Geometry,
        FCollisionShape::MakeSphere(42.f), Query);
    if (bWall && Wall.bStartPenetrating)
    {
        bRequestedAttack = false;
        return;
    }

    const FVector End = bWall ? Wall.Location : Tip;
    double FirstDistance = FVector::DotProduct(End - Start, Advance);
    FUnit* First = nullptr;
    for (int32 Index = AllySlots; Index < Units.Num(); ++Index)
    {
        FUnit& Unit = Units[Index];
        const FVector Offset = Unit.Location - Start;
        const double Along = FVector::DotProduct(Offset, Advance);
        if (!CanPilotContact(Index) || Index == GrabbedSlot || Along < 0.0 || Along >= FirstDistance)
        {
            continue;
        }
        const FVector Contact = FMath::ClosestPointOnSegment(Unit.Location, Start, End);
        if (FVector::DistSquared(Contact, Unit.Location) <= FMath::Square(154.0)
            && !CrossesSpectrumSanctuary(Start, Contact) && HasClearStrike(Contact, Unit.Location))
        {
            First = &Unit;
            FirstDistance = Along;
        }
    }
    if (First)
    {
        const FVector Contact = First->Location;
        ApplyPilotHit(*First, Contact - Advance * 90.0, Advance, EStrike::BoostKick);
        LastHostileImpactPercent = First->ImpactPercent;
        if (!IsDojoTraining()) { ChargeRailBurst(14); }
        AddFlash(Contact + Advance * 165.0, Advance, 56.f, 420.f, EFlashStyle::Smash);
        if (SmashImpact)
        {
            UGameplayStatics::PlaySoundAtLocation(this, SmashImpact.Get(), Contact, .76f, 1.14f);
        }
    }
    const bool bBrokeStructure = !First && bWall
        && StrikeStructure(Start, Wall.ImpactPoint + Advance * 24.0, Advance, Profile.CityStrength);
    if (First || bWall || bBlocked || PendingAttackTime <= -ActiveSeconds)
    {
        bRequestedAttack = false;
        UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon boost kick hit=%d structure=%d wall=%d."),
            First != nullptr, bBrokeStructure, bWall || bBlocked);
    }
}

ARiverlightNeonBattleDirector::ETrackedStrikeResult ARiverlightNeonBattleDirector::ResolveTrackedGroundContact(
    int32 Slot, const FVector& From, const FVector& Contact, const FVector& Direction, ARiverlightSkyCombat& Combat)
{
    FUnit& Rival = Units[Slot];
    const bool bHigh = Direction.Z > .38;
    const bool bLiveLead = TapTarget && CanPilotContact(TapTarget->Slot)
        && TapTarget->SpawnSerial == Units[TapTarget->Slot].SpawnSerial
        && TapTarget->LaunchSerial == Units[TapTarget->Slot].PlayerLaunchSerial;
    const auto Choice = Combat.ChooseTrackedGroundContact(bHigh, bLiveLead, bLiveLead && TapTarget->Slot == Slot);
    if (!Choice)
    {
        Combat.CancelTrackedGroundChain();
        SetGroundCombatCue(TEXT("String lost its rival  |  Draw back to strike"));
        UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon tracked ground missed expected rival actual_spawn=%llu."), Rival.SpawnSerial);
        return ETrackedStrikeResult::Spent;
    }

    const auto Strike = Choice->Strike;
    const auto Beat = Choice->Beat;
    const auto& Profile = GetStrikeProfile(Strike);
    PilotCooldown = Profile.Cooldown;
    if (TryBraceAgainst(Rival, From, Strike))
    {
        Combat.CancelTrackedGroundChain();
        AddFlash(Contact, Direction, 35.f, 130.f);
        return ETrackedStrikeResult::Impact;
    }

    const uint64 IncomingLaunch = Rival.PlayerLaunchSerial;
    const bool bContinue = Beat != ETapBeat::Finish;
    const bool bLift = bHigh && Beat == ETapBeat::Open;
    ApplyPilotHit(Rival, Contact - Direction * 62.0, Direction, Strike, false, bContinue, bLift);
    LastHostileImpactPercent = Rival.ImpactPercent;
    if (!IsDojoTraining())
    {
        ChargeRailBurst(11);
    }
    if (JabImpact)
    {
        UGameplayStatics::PlaySoundAtLocation(this, JabImpact.Get(), Contact, .87f, .88f);
    }
    SetGroundCombatCue(Profile.Cue);
    if (bContinue && Rival.Health > 0)
    {
        TapTarget = FTapTarget{Slot, Rival.SpawnSerial, Rival.PlayerLaunchSerial};
        Combat.ConfirmTrackedGroundContact(bHigh, Beat, Direction);
    }
    else
    {
        Combat.CancelTrackedGroundChain();
    }
    UE_LOG(LogRiverlightNeonBattle, Display,
        TEXT("Neon tracked ground contact move=%s beat=%u spawn=%llu from_launch=%llu launch=%llu hand=%s."),
        Profile.Name, static_cast<uint32>(Beat), Rival.SpawnSerial, IncomingLaunch, Rival.PlayerLaunchSerial, *Contact.ToCompactString());
    return ETrackedStrikeResult::Impact;
}

ARiverlightNeonBattleDirector::ETrackedStrikeResult ARiverlightNeonBattleDirector::TryTrackedStrike(
    const FVector& From, const FVector& To, const FVector& ViewForward, double SpeedCmS, ARiverlightSkyCombat& Combat)
{
    if (!CanBeginAttack() || Pilot->IsNeonBattleLaunched() || Pilot->IsNeonPursuing()
        || From.ContainsNaN() || To.ContainsNaN() || ViewForward.ContainsNaN()
        || !FMath::IsFinite(SpeedCmS) || SpeedCmS < 115.0 || SpeedCmS > 3600.0)
    {
        return ETrackedStrikeResult::Ignored;
    }
    const bool bGrounded = !Pilot->IsInFlight() && Pilot->GetCharacterMovement()->IsMovingOnGround();
    if (bGrounded && !Combat.CanAcceptTrackedGroundContact())
    {
        return ETrackedStrikeResult::Ignored;
    }
    const FVector Travel = To - From;
    const double TravelLength = Travel.Size();
    const FVector PilotLocation = Pilot->GetActorLocation();
    if (TravelLength < 1.0 || TravelLength > 175.0
        || FVector::DistSquared(From, PilotLocation) > FMath::Square(330.0)
        || FVector::DistSquared(To, PilotLocation) > FMath::Square(330.0))
    {
        return ETrackedStrikeResult::Ignored;
    }

    const FVector Direction = Travel / TravelLength;
    const FVector View = ViewForward.GetSafeNormal();
    const FVector RequestedEnd = To + Direction * 102.0;
    FCollisionObjectQueryParams Geometry(ECC_WorldStatic);
    Geometry.AddObjectTypesToQuery(ECC_WorldDynamic);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NeonTrackedFist), false, this);
    Query.AddIgnoredActor(Pilot.Get());
    FHitResult Wall;
    const bool bWall = GetWorld()->SweepSingleByObjectType(Wall, From, RequestedEnd, FQuat::Identity, Geometry,
        FCollisionShape::MakeSphere(33.f), Query);
    if (bWall && Wall.bStartPenetrating)
    {
        if (bGrounded)
        {
            Combat.CancelTrackedGroundChain();
            return ETrackedStrikeResult::Spent;
        }
        return ETrackedStrikeResult::Ignored;
    }
    const FVector End = bWall ? Wall.Location : RequestedEnd;
    const double ClearLength = FVector::DotProduct(End - From, Direction);
    BeginSiege(TEXT("tracked_strike"));

    struct FContact
    {
        int32 Slot;
        double Entry;
    };
    TArray<FContact, TInlineAllocator<8>> Contacts;
    for (int32 Slot = AllySlots; Slot < Units.Num(); ++Slot)
    {
        const FUnit& Unit = Units[Slot];
        if (!CanPilotContact(Slot))
        {
            continue;
        }
        const FVector Offset = Unit.Location - From;
        const double Along = FVector::DotProduct(Offset, Direction);
        const FVector Contact = FMath::ClosestPointOnSegment(Unit.Location, From, End);
        if (Along < -54.0 || (!bGrounded && Along > ClearLength + (bWall ? 0.0 : 57.0))
            || FVector::DistSquared(Contact, Unit.Location) > FMath::Square(94.0)
            || (!View.IsNearlyZero() && FVector::DotProduct(View, (Unit.Location - PilotLocation).GetSafeNormal()) < -.32)
            || CrossesSpectrumSanctuary(From, Contact, 33.0)
            || !HasClearStrike(Contact, Unit.Location))
        {
            continue;
        }
        const double Chord = FMath::Sqrt(FMath::Max(0.0, FMath::Square(94.0) - (Offset - Direction * Along).SizeSquared()));
        const double Entry = bGrounded ? FMath::Max(0.0, Along - Chord) : Along;
        if (!bGrounded || (Along + Chord >= 0.0 && Entry < ClearLength))
        {
            Contacts.Add({Slot, Entry});
        }
    }
    Contacts.Sort([](const FContact& A, const FContact& B) { return A.Entry == B.Entry ? A.Slot < B.Slot : A.Entry < B.Entry; });
    if (!Contacts.IsEmpty())
    {
        const int32 FirstSlot = Contacts[0].Slot;
        const FVector Touch = bGrounded ? From + Direction * Contacts[0].Entry
            : FMath::ClosestPointOnSegment(Units[FirstSlot].Location, From, End);
        if (TryTrackedJuggleRehit(FirstSlot, Touch))
        {
            Combat.CancelTrackedGroundChain();
            return ETrackedStrikeResult::Impact;
        }
        CancelJuggle();
        if (bGrounded)
        {
            return ResolveTrackedGroundContact(FirstSlot, From, Touch, Direction, Combat);
        }
    }

    const EStrike TrackedStrike = Direction.Z > .38 ? EStrike::HighPunch : EStrike::Jab;
    const FStrikeProfile& Profile = GetStrikeProfile(TrackedStrike);
    if (bGrounded)
    {
        if (!bWall)
        {
            return ETrackedStrikeResult::SeekingContact;
        }
        Combat.CancelTrackedGroundChain();
        if (CrossesSpectrumSanctuary(From, Wall.Location, 33.0))
        {
            return ETrackedStrikeResult::Spent;
        }
        const bool bBroke = !IsDojoTraining() && !IsDojoCourtPosition(Wall.ImpactPoint)
            && IsValid(City.Get()) && City->BreakContact(Wall, Direction, Profile.CityStrength);
        PilotCooldown = Profile.Cooldown;
        AddFlash(Wall.ImpactPoint, Direction, 36.f, bBroke ? 146.f : 88.f);
        UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon tracked ground solid item=%d broke=%d."), Wall.Item, bBroke);
        return ETrackedStrikeResult::Impact;
    }
    const int32 Attempts = FMath::Min(Profile.MaxHits, Contacts.Num());
    int32 Hits = 0;
    int32 Blocks = 0;
    for (int32 Index = 0; Index < Attempts; ++Index)
    {
        FUnit& Unit = Units[Contacts[Index].Slot];
        // In a hook or uppercut the tracked travel controls the direction.
        if (TryBraceAgainst(Unit, From, TrackedStrike))
        {
            ++Blocks;
        }
        else
        {
            ApplyPilotHit(Unit, Unit.Location - Direction * 80.0, Direction, TrackedStrike, false, false,
                TrackedStrike == EStrike::HighPunch && Hits == 0);
            if (Hits == 0)
            {
                LastHostileImpactPercent = Unit.ImpactPercent;
            }
            ++Hits;
        }
    }
    const FVector StructureEnd = bWall ? Wall.ImpactPoint + Direction * 25.0 : RequestedEnd;
    const bool bBrokeStructure = StrikeStructure(From, StructureEnd, Direction, Profile.CityStrength);
    if (Hits == 0 && Blocks == 0 && !bBrokeStructure)
    {
        return ETrackedStrikeResult::SeekingContact;
    }
    if (Hits > 0 && !IsDojoTraining())
    {
        ChargeRailBurst(FMath::Min(17, 7 + Hits * 4));
    }

    PilotCooldown = Profile.Cooldown;
    FinishPursuit(false);
    AddFlash(End, Direction, 36.f, 178.f);
    if (Hits > 0 && JabImpact)
    {
        UGameplayStatics::PlaySoundAtLocation(this, JabImpact.Get(), End, .87f, .88f);
    }
    UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon tracked strike speed=%.0f hits=%d structure=%d launches=%d."),
        SpeedCmS, Hits, bBrokeStructure, PlayerLaunches);
    return ETrackedStrikeResult::Impact;
}

void ARiverlightNeonBattleDirector::InterruptTapTarget(const FUnit& Unit)
{
    if (TapTarget && TapTarget->SpawnSerial == Unit.SpawnSerial)
    {
        TapTarget.Reset();
    }
}

bool ARiverlightNeonBattleDirector::UsesMixedFinisherPose() const
{
    return bRequestedAttack && PendingTapBeat == ETapBeat::Finish && MixedFinisherWindow(PendingStrike) != nullptr;
}

void ARiverlightNeonBattleDirector::BindMixedFinisherPose(UAnimSequence* Sequence, UAnimMontage* Montage)
{
    if (!UsesMixedFinisherPose())
    {
        return;
    }
    if (!Sequence || !Montage || !Sequence->GetSkeleton() || !TapTarget
        || Sequence->GetSkeleton()->GetReferenceSkeleton().FindBoneIndex(MixedFinisherWindow(PendingStrike)->Bone) == INDEX_NONE)
    {
        FinishMixedFinisher(TEXT("lost"), TEXT("String lost its contact pose  |  Recovering"), TapTarget ? TapTarget->SpawnSerial : 0);
        return;
    }
    MixedFinisherPose.Emplace(FMixedFinisherPose{Sequence, Montage, Pilot->GetMesh()->GetComponentTransform()});
    UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon mixed finisher armed move=%s clip=%s spawn=%llu link=%llu."),
        GetStrikeProfile(PendingStrike).Name, *Sequence->GetName(), TapTarget->SpawnSerial, TapTarget->LaunchSerial);
}

void ARiverlightNeonBattleDirector::FinishMixedFinisher(const TCHAR* Result, const TCHAR* Cue, uint64 Spawn)
{
    SetGroundCombatCue(Cue);
    UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon combo move=%s beat=%d spawn=%llu result=%s."),
        GetStrikeProfile(PendingStrike).Name, static_cast<int32>(PendingTapBeat), Spawn, Result);
    MixedFinisherPose.Reset();
    TapTarget.Reset();
    bRequestedAttack = false;
    bPendingTrackedTap = false;
}

void ARiverlightNeonBattleDirector::AdvanceMixedFinisherPose()
{
    if (!UsesMixedFinisherPose())
    {
        MixedFinisherPose.Reset();
        return;
    }
    if (!MixedFinisherPose)
    {
        FinishMixedFinisher(TEXT("lost"), TEXT("String lost its contact pose  |  Recovering"), 0);
        return;
    }
    auto& Pose = *MixedFinisherPose;
    const auto* Mesh = IsValid(Pilot.Get()) ? Pilot->GetMesh() : nullptr;
    const auto* Animation = Mesh ? Mesh->GetAnimInstance() : nullptr;
    const auto* Sequence = Pose.Sequence.Get();
    const auto* Montage = Pose.Montage.Get();
    if (!Animation || !Sequence || !Montage || !Animation->Montage_IsPlaying(Montage)
        || Pilot->IsInFlight() || Pilot->IsNeonBattleLaunched() || !Pilot->GetCharacterMovement()->IsMovingOnGround()
        || !TapTarget || !CanPilotContact(TapTarget->Slot) || TapTarget->Slot == GrabbedSlot
        || Units[TapTarget->Slot].SpawnSerial != TapTarget->SpawnSerial
        || Units[TapTarget->Slot].PlayerLaunchSerial != TapTarget->LaunchSerial)
    {
        FinishMixedFinisher(TEXT("lost"), TEXT("String lost its target or stance  |  Recovering"), TapTarget ? TapTarget->SpawnSerial : 0);
        return;
    }

    const auto& Window = *MixedFinisherWindow(PendingStrike);
    const float NewTime = Animation->Montage_GetPosition(Montage);
    const FTransform& CurrentMeshTransform = Mesh->GetComponentTransform();
    if (NewTime >= Window.Start && Pose.ClipTime < Window.End && NewTime > Pose.ClipTime)
    {
        const float Start = FMath::Max(Pose.ClipTime, Window.Start);
        const float End = FMath::Min(NewTime, Window.End);
        const auto& Skeleton = Sequence->GetSkeleton()->GetReferenceSkeleton();
        const int32 Bone = Skeleton.FindBoneIndex(Window.Bone);
        // Sample the active interval even when one frame crosses the start or end.
        const int32 Samples = FMath::Max(1, FMath::CeilToInt((End - Start) * 90.0f));
        for (int32 Sample = 0; Sample <= Samples; ++Sample)
        {
            const float ClipTime = FMath::Lerp(Start, End, Sample / static_cast<float>(Samples));
            FTransform MeshAtContact;
            MeshAtContact.Blend(Pose.PreviousMeshTransform, CurrentMeshTransform, (ClipTime - Pose.ClipTime) / (NewTime - Pose.ClipTime));
            const FVector Limb = MeshAtContact.TransformPosition(SampleFinisherLimb(*Sequence, Bone, ClipTime));
            const FVector Center = Pilot->GetActorLocation() + MeshAtContact.GetLocation() - CurrentMeshTransform.GetLocation();
            if (SweepMixedFinisher(Center, Limb, ClipTime))
            {
                return;
            }
        }
    }
    Pose.ClipTime = NewTime;
    Pose.PreviousMeshTransform = CurrentMeshTransform;
    if (NewTime >= Window.End)
    {
        FinishMixedFinisher(TEXT("missed"), TEXT("Finisher missed  |  Recovering"), TapTarget->SpawnSerial);
    }
}

bool ARiverlightNeonBattleDirector::SweepMixedFinisher(const FVector& Center, const FVector& Limb, float ClipTime)
{
    const auto& Window = *MixedFinisherWindow(PendingStrike);
    const auto& Profile = GetStrikeProfile(PendingStrike);
    auto& Rival = Units[TapTarget->Slot];
    const FVector Aim = AttackAim.GetSafeNormal2D();
    if (Limb.ContainsNaN() || Aim.IsNearlyZero() || !HasClearStrike(Center, Limb))
    {
        return false;
    }

    const FVector Offset = Rival.Location - Limb;
    const double AlongAim = FVector::DotProduct(Offset, Aim);
    const FVector Right = FVector::CrossProduct(FVector::UpVector, Aim);
    const double Lateral = FVector::DotProduct(Offset, Right);
    const double TargetYaw = FMath::RadiansToDegrees(FMath::Atan2(Lateral, AlongAim));
    const double FollowYaw = bMovementAimedTap ? 0.0 : FMath::Clamp(TargetYaw, -Window.FollowYaw, Window.FollowYaw);
    const double Lift = FMath::Clamp(Offset.Z / FMath::Max(Offset.Size2D(), 80.0), -.16, .38);
    const FVector Direction = (Aim.RotateAngleAxis(FollowYaw, FVector::UpVector) + FVector(0, 0, Lift)).GetSafeNormal();

    // The hard-light pulse begins at the animated limb. Its range is measured from the fighter.
    const double Reach = Profile.Range + GroundLinkReachCm - FVector::DotProduct(Limb - Center, Direction);
    const FVector End = Limb + Direction * Reach;
    FCollisionObjectQueryParams Geometry(ECC_WorldStatic);
    Geometry.AddObjectTypesToQuery(ECC_WorldDynamic);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NeonMixedFinisher), false, this);
    Query.AddIgnoredActor(Pilot.Get());
    FHitResult Wall;
    const bool bWorld = GetWorld()->SweepSingleByObjectType(Wall, Limb, End, FQuat::Identity,
        Geometry, FCollisionShape::MakeSphere(Window.ArcRadius), Query);
    const double WorldDistance = bWorld ? Wall.Time * Reach : Reach;

    constexpr double RivalRadius = 56.0;
    const double Along = FVector::DotProduct(Offset, Direction);
    const double ChordSquared = FMath::Square(Window.ArcRadius + RivalRadius) - (Offset - Direction * Along).SizeSquared();
    if (FMath::IsNearlyEqual(ClipTime, Window.Start))
    {
        UE_LOG(LogRiverlightNeonBattle, Verbose,
            TEXT("Neon mixed finisher aim move=%s spawn=%llu yaw=%.1f correction=%.1f rise_cm=%.1f lead_cm=%.1f clearance_cm=%.1f."),
            Profile.Name, Rival.SpawnSerial, TargetYaw, FollowYaw, Offset.Z, Along, (Offset - Direction * Along).Size());
    }
    if (ChordSquared >= 0.0)
    {
        const double HalfChord = FMath::Sqrt(ChordSquared);
        const double Entry = FMath::Max(0.0, Along - HalfChord);
        const FVector Contact = Limb + Direction * Entry;
        if (Along + HalfChord >= 0.0 && Entry < WorldDistance
            && !CrossesSpectrumSanctuary(Limb, Contact, Window.ArcRadius) && HasClearStrike(Contact, Rival.Location))
        {
            const uint64 Spawn = Rival.SpawnSerial;
            const uint64 SourceLaunch = Rival.PlayerLaunchSerial;
            const bool bBlocked = TryBraceAgainst(Rival, Limb, PendingStrike);
            if (!bBlocked)
            {
                ApplyPilotHit(Rival, Limb, Direction, PendingStrike);
                LastHostileImpactPercent = Rival.ImpactPercent;
                if (!IsDojoTraining())
                {
                    ChargeRailBurst(10);
                }
                if (JabImpact)
                {
                    UGameplayStatics::PlaySoundAtLocation(this, JabImpact, Contact, .85f, Profile.bKick ? .78f : .88f);
                }
            }
            AddFlash((Limb + Contact) * .5, Direction, Profile.bKick ? 88.f : 47.f,
                FMath::Max(120.0, Entry), Profile.bKick ? EFlashStyle::Kick : EFlashStyle::Trail);
            UE_LOG(LogRiverlightNeonBattle, Display,
                TEXT("Neon mixed finisher pose move=%s bone=%s time=%.4f spawn=%llu link=%llu contact_cm=%.1f blocked=%d limb=%s hit=%s."),
                Profile.Name, Window.Bone, ClipTime, Spawn, SourceLaunch, Entry, bBlocked, *Limb.ToCompactString(), *Contact.ToCompactString());
            FinishMixedFinisher(bBlocked ? TEXT("blocked") : TEXT("ended"),
                bBlocked ? TEXT("Finisher guarded") : Profile.Name, Spawn);
            return true;
        }
    }

    if (bWorld && !CrossesSpectrumSanctuary(Limb, Wall.Location, Window.ArcRadius))
    {
        const bool bBroke = !Wall.bStartPenetrating && !IsDojoTraining() && !IsDojoCourtPosition(Wall.ImpactPoint)
            && IsValid(City.Get()) && City->BreakContact(Wall, Direction, Profile.CityStrength);
        AddFlash(Wall.ImpactPoint, Direction, bBroke ? 66.f : 37.f, bBroke ? 146.f : 84.f);
        if (CityImpact)
        {
            UGameplayStatics::PlaySoundAtLocation(this, CityImpact.Get(), Wall.ImpactPoint, bBroke ? .72f : .42f);
        }
        UE_LOG(LogRiverlightNeonBattle, Display,
            TEXT("Neon mixed finisher world move=%s bone=%s time=%.4f spawn=%llu item=%d broke=%d stop_cm=%.1f component=%s."),
            Profile.Name, Window.Bone, ClipTime, Rival.SpawnSerial, Wall.Item, bBroke, WorldDistance, *GetNameSafe(Wall.GetComponent()));
        FinishMixedFinisher(TEXT("missed"), TEXT("Finisher stopped by the city  |  Recovering"), Rival.SpawnSerial);
        return true;
    }
    return false;
}

int32 ARiverlightNeonBattleDirector::FindTapTarget(const FStrikeProfile& Profile,
    const FVector& Origin, const FVector& Aim) const
{
    if (!TapTarget || Pilot->IsInFlight() || !Pilot->GetCharacterMovement()->IsMovingOnGround()
        || !CanPilotContact(TapTarget->Slot) || TapTarget->Slot == GrabbedSlot)
    {
        return INDEX_NONE;
    }
    const FUnit& Unit = Units[TapTarget->Slot];
    const FVector Offset = Unit.Location - Origin;
    if (Unit.SpawnSerial != TapTarget->SpawnSerial || Unit.PlayerLaunchSerial != TapTarget->LaunchSerial
        || Offset.SizeSquared() > FMath::Square(Profile.Range + GroundLinkReachCm)
        || FVector::DotProduct(Aim, Offset.GetSafeNormal()) < FMath::Max(.36, Profile.MinimumDot)
        || !HasClearStrike(Origin, Unit.Location))
    {
        return INDEX_NONE;
    }
    return TapTarget->Slot;
}

void ARiverlightNeonBattleDirector::ResolveGuardReturn()
{
    if (!PendingGuardReturn)
    {
        return;
    }
    const FGuardReturn Return = *PendingGuardReturn;
    PendingGuardReturn.Reset();
    const auto& Profile = GetStrikeProfile(EStrike::GuardReturn);
    const FVector Origin = Pilot->GetActorLocation() + FVector(0., 0., Profile.ContactHeight - 8.);
    if (!HasGuardReturnContact(Return, Origin, AttackAim))
    {
        SetGroundCombatCue(TEXT("Guard return missed  |  Attacker out of reach"));
        UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon guard return missed spawn=%llu."), Return.SpawnSerial);
        return;
    }
    FUnit& Attacker = Units[Return.Slot];
    ApplyPilotHit(Attacker, Origin, AttackAim, EStrike::GuardReturn);
    LastHostileImpactPercent = Attacker.ImpactPercent;
    if (!IsPracticeUnit(Attacker))
    {
        ChargeRailBurst(12);
    }
    SetGroundCombatCue(TEXT("Guard return connected"));
    UGameplayStatics::PlaySoundAtLocation(this, JabImpact, Attacker.Location, .90f, .74f);
    UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon guard return hit spawn=%llu practice=%d integrity=%d."),
        Return.SpawnSerial, IsPracticeUnit(Attacker), PilotHealth);
}

void ARiverlightNeonBattleDirector::ResolvePilotAttack()
{
    if (IsPilotInSpectrumSanctuary())
    {
        return;
    }
    if (PendingStrike == EStrike::GuardReturn)
    {
        ResolveGuardReturn();
        return;
    }
    if (PendingStrike == EStrike::JuggleRehit || PendingStrike == EStrike::JuggleSlam || PendingStrike == EStrike::JuggleDrive)
    {
        HitJuggleFollowUp(PendingStrike, Pilot->GetActorLocation());
        return;
    }
    const bool bWallKick = PendingStrike == EStrike::WallRunKick;
    if (bWallKick && (!Pilot->GetCharacterMovement()->IsFalling() || Pilot->IsInFlight() || Pilot->IsNeonBattleLaunched()))
    {
        return;
    }
    const FStrikeProfile& Profile = GetStrikeProfile(PendingStrike);
    AttackOrigin = Pilot->GetActorLocation() + FVector(0.0, 0.0, Profile.ContactHeight - 8.0);
    const bool bPower = PendingStrike == EStrike::Smash;
    const bool bRail = PendingStrike == EStrike::RailBurst;
    const bool bDiveSmash = bPower && Pilot->IsInFlight() && AttackAim.Z < -.58;
    const bool bFollowsTap = PendingTapBeat == ETapBeat::Link || PendingTapBeat == ETapBeat::Finish;
    const bool bTapCanContinue = PendingTapBeat == ETapBeat::Open || PendingTapBeat == ETapBeat::Link;
    const uint64 ExpectedSpawn = bFollowsTap && TapTarget ? TapTarget->SpawnSerial : 0;
    const int32 RequiredSlot = bFollowsTap ? FindTapTarget(Profile, AttackOrigin, AttackAim) : INDEX_NONE;
    TapTarget.Reset();
    if (bFollowsTap && RequiredSlot == INDEX_NONE)
    {
        SetGroundCombatCue(TEXT("String lost its target  |  Recovering"));
        UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon combo move=%s beat=%d spawn=%llu result=lost."),
            Profile.Name, static_cast<int32>(PendingTapBeat), ExpectedSpawn);
        return;
    }
    struct FContact
    {
        int32 Index;
        double Score;
    };
    TArray<FContact, TInlineAllocator<EnemySlots>> Contacts;
    for (int32 Index = AllySlots; Index < UnitSlots; ++Index)
    {
        const FUnit& Unit = Units[Index];
        if (!CanPilotContact(Index) || Index == GrabbedSlot)
        {
            continue;
        }
        const FVector ToUnit = Unit.Location - AttackOrigin;
        const double Distance = ToUnit.Size();
        const double Alignment = FVector::DotProduct(AttackAim, ToUnit.GetSafeNormal());
        const bool bLinked = Index == RequiredSlot;
        const bool bNearNeutral = !bMovementAimedTap && !bWallKick && Distance < 115.0;
        if (bLinked || (Distance <= Profile.Range && (Alignment >= Profile.MinimumDot || bNearNeutral)))
        {
            Contacts.Add({Index, bLinked ? -1.0 : Distance + Profile.Range * .35 * (1.0 - Alignment)});
        }
    }
    Contacts.Sort([](const FContact& A, const FContact& B) { return A.Score < B.Score; });

    int32 Hits = 0;
    int32 Blocks = 0;
    int32 Knockouts = 0;
    uint64 LeadSpawn = 0;
    for (const FContact& Contact : Contacts)
    {
        if (Hits + Blocks >= Profile.MaxHits)
        {
            break;
        }
        FUnit& Unit = Units[Contact.Index];
        if (!HasClearStrike(AttackOrigin, Unit.Location))
        {
            continue;
        }
        if (TryBraceAgainst(Unit, AttackOrigin, PendingStrike))
        {
            ++Blocks;
            if (Contact.Index == RequiredSlot)
            {
                UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon combo move=%s beat=%d spawn=%llu result=blocked."),
                    Profile.Name, static_cast<int32>(PendingTapBeat), Unit.SpawnSerial);
                return;
            }
            continue;
        }
        const bool bLead = bTapCanContinue && (bFollowsTap ? Contact.Index == RequiredSlot : Hits == 0 && Blocks == 0);
        Knockouts += ApplyPilotHit(Unit, AttackOrigin, AttackAim, PendingStrike, bDiveSmash, bLead,
            PendingStrike == EStrike::HighPunch && !bFollowsTap && Hits == 0);
        if (Hits == 0)
        {
            LeadSpawn = Unit.SpawnSerial;
            LastHostileImpactPercent = Unit.ImpactPercent;
            FHitResult RivalFloor;
            if (Unit.ElevatedFloorZ > 0.0 && Pilot->GetCharacterMovement()->IsMovingOnGround()
                && FindFighterFloor(RivalFloor, Unit.Location - FVector(0, 0, UnitFloor), 18.0, 31.0)
                && City->IsIntactMeridianDeck(RivalFloor))
            {
                UE_LOG(LogRiverlightNeonBattle, Display,
                    TEXT("Neon Meridian melee move=%s spawn=%llu pilot=%s floor=%s."), Profile.Name,
                    Unit.SpawnSerial, *Pilot->GetActorLocation().ToCompactString(), *RivalFloor.ImpactPoint.ToCompactString());
            }
        }
        if (bLead && Unit.Health > 0 && !Pilot->IsInFlight() && Pilot->GetCharacterMovement()->IsMovingOnGround())
        {
            TapTarget = FTapTarget{Contact.Index, Unit.SpawnSerial, Unit.PlayerLaunchSerial};
        }
        ++Hits;
    }

    if (!bRail && Hits > 0 && !IsDojoTraining())
    {
        ChargeRailBurst(FMath::Min(23, 6 + Hits * 4));
    }
    if (bRail)
    {
        PresentRailBurst(AttackOrigin, AttackAim, Profile);
    }
    else if (bPower)
    {
        if (Knockouts > 0)
        {
            PilotHealth = FMath::Min(100, PilotHealth + FMath::Min(12, Knockouts * 2));
        }
        UGameplayStatics::PlaySoundAtLocation(this, SmashImpact, AttackOrigin, .87f, bDiveSmash ? .62f : .73f);
        AddFlash(AttackOrigin + AttackAim * 500.0, AttackAim, 105.f, 910.f, EFlashStyle::Smash);
        AddFlash(AttackOrigin + AttackAim * 1130.0, AttackAim, 144.f, 1140.f, EFlashStyle::Smash);
        if (!IsDojoTraining() && IsValid(City.Get()))
        {
            const FVector CityAim = !Pilot->IsInFlight() && AttackAim.Z > -.22 && AttackAim.Z < .045
                ? AttackAim.GetSafeNormal2D() : AttackAim;
            const FVector Side = FVector::CrossProduct(FVector::UpVector, CityAim).GetSafeNormal();
            const FVector StrikeEnd = AttackOrigin + CityAim * 7900.0;
            City->BreakAlong(AttackOrigin, StrikeEnd, 100.f);
            for (const double Lane : {-930.0, -420.0, 420.0, 930.0})
            {
                City->BreakAlong(AttackOrigin, StrikeEnd + Side * Lane, 70.f);
            }
            AddFlash(AttackOrigin + CityAim * 3200.0, CityAim, 124.f, 3210.f, EFlashStyle::Smash);
            AddFlash(AttackOrigin + CityAim * 6060.0, CityAim, 95.f, 2620.f, EFlashStyle::Smash);
        }
    }
    else
    {
        const bool bJab = PendingStrike == EStrike::Jab;
        const bool bDrive = PendingStrike == EStrike::DriveKick || bWallKick;
        const bool bSweep = PendingStrike == EStrike::SweepKick || PendingStrike == EStrike::SideKickFinish;
        const FVector CityAim = !bWallKick && !Pilot->IsInFlight() && FMath::Abs(AttackAim.Z) < .24
            ? AttackAim.GetSafeNormal2D() : AttackAim;
        StrikeStructure(AttackOrigin, AttackOrigin + CityAim * (Profile.Range * .84), CityAim, Profile.CityStrength);
        if (bSweep)
        {
            const FVector Side = FVector::CrossProduct(FVector::UpVector, CityAim).GetSafeNormal();
            for (const double Offset : {-490.0, 490.0})
            {
                const FVector Arc = AttackOrigin + CityAim * 605.0 + Side * Offset;
                StrikeStructure(AttackOrigin, Arc, (Arc - AttackOrigin).GetSafeNormal(), Profile.CityStrength);
            }
        }
        if (Hits > 0 && JabImpact)
        {
            UGameplayStatics::PlaySoundAtLocation(this, JabImpact.Get(), AttackOrigin + AttackAim * 140.0,
                .85f, bDrive ? .68f : bSweep ? .78f : .88f);
        }
        AddFlash(AttackOrigin + AttackAim * (bWallKick ? 195.0 : bDrive ? 340.0 : 180.0), AttackAim,
            bJab ? 40.f : bSweep ? 125.f : 67.f, bJab ? 295.f : bWallKick ? 360.f : bDrive ? 690.f : 450.f,
            Profile.bKick ? EFlashStyle::Kick : EFlashStyle::Trail);
    }
    UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon attack type=%s hits=%d blocks=%d launches=%d."),
        Profile.Name, Hits, Blocks, PlayerLaunches);
    if (PendingTapBeat != ETapBeat::None)
    {
        if (Hits == 0 && Blocks == 0)
        {
            SetGroundCombatCue(TEXT("No rival contact  |  Recovering"));
        }
        const TCHAR* Result = TapTarget ? TEXT("confirmed") : Hits > 0 ? TEXT("ended")
            : Blocks > 0 ? TEXT("blocked") : TEXT("missed");
        UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon combo move=%s beat=%d spawn=%llu result=%s."),
            Profile.Name, static_cast<int32>(PendingTapBeat), LeadSpawn, Result);
        if (bMovementAimedTap)
        {
            UE_LOG(LogRiverlightNeonBattle, Display,
                TEXT("Neon movement strike beat=%d spawn=%llu hits=%d aim_yaw=%.1f camera_yaw=%.1f."),
                static_cast<int32>(PendingTapBeat), LeadSpawn, Hits, AttackAim.Rotation().Yaw,
                Pilot->GetNeonCombatAim().Rotation().Yaw);
        }
    }
}


bool ARiverlightNeonBattleDirector::TryBreakAlongPilotLaunch(const FVector& Start, const FVector& End, float SpeedCmPerSecond)
{
    if (IsDojoCourtPosition(Start) || !IsValid(City.Get()) || SpeedCmPerSecond < 1650.f)
    {
        return false;
    }
    const FVector Direction = (End - Start).GetSafeNormal();
    if (Direction.IsNearlyZero())
    {
        return false;
    }

    const float Strength = FMath::Clamp(SpeedCmPerSecond / 52.f, 43.f, 100.f);
    const FVector Before = Start - Direction * 22.0;
    const FVector Ahead = End + Direction * 47.0;
    const FVector Shoulder = FVector::CrossProduct(FVector::UpVector, Direction).GetSafeNormal() * 39.0;
    const bool bCenter = City->BreakAlong(Before, Ahead, Strength);
    const bool bRight = City->BreakAlong(Before + Shoulder, Ahead + Shoulder, Strength);
    const bool bLeft = City->BreakAlong(Before - Shoulder, Ahead - Shoulder, Strength);
    if (bCenter || bRight || bLeft)
    {
        UGameplayStatics::PlaySoundAtLocation(this, CityImpact, Start, .67f, .74f);
        AddFlash(End, Direction, 89.f, 209.f);
        UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon pilot launch hit city speed=%.0f broken=%d."),
            SpeedCmPerSecond, City->GetBrokenCount());
        return true;
    }
    return false;
}

void ARiverlightNeonBattleDirector::UpdateLaunched(FUnit& Unit, float Seconds)
{
    const FVector Last = Unit.Location;
    Unit.LaunchClock = FMath::Max(0.f, Unit.LaunchClock - Seconds);
    Unit.Velocity.Z -= 1680.0 * Seconds;
    FVector Next = Last + Unit.Velocity * Seconds;
    const bool bTrainingUnit = IsPracticeUnit(Unit);
    const bool bCanUseElevatedFloor = !bTrainingUnit && Unit.Role != ERole::Glider;
    FHitResult ElevatedFloor;
    TOptional<FVector> ClearedContact;
    FVector ClearedDirection = FVector::ZeroVector;
    if (!bTrainingUnit && !IsDojoCourtPosition(Last) && IsDojoCourtPosition(Next))
    {
        Next.X = Last.X;
        Next.Y = Last.Y;
        Unit.Velocity.X *= -.22;
        Unit.Velocity.Y *= -.22;
        Unit.Breach.bOpen = false;
        if (Juggle && Juggle->LaunchSerial == Unit.PlayerLaunchSerial) { CancelJuggle(); }
    }
    if (CrossesSpectrumSanctuary(Last, Next, CrowdSanctuaryPadding))
    {
        Next = Last;
        Unit.Velocity *= -.25;
        Unit.Breach.bOpen = false;
        if (Juggle && Juggle->LaunchSerial == Unit.PlayerLaunchSerial) { CancelJuggle(); }
    }
    const bool bAtFloor = Next.Z <= UnitFloor && Unit.Velocity.Z < 0.0;
    if (bAtFloor)
    {
        Next.Z = UnitFloor;
    }

    if ((Unit.StructureImpulse > 0.f || Unit.PlayerLaunchSerial != 0 || Unit.bFallingFromSupport
        || Unit.ElevatedFloorZ > 0.0 || Next.SizeSquared2D() > FMath::Square(2700.0))
        && !Last.Equals(Next, .1))
    {
        FCollisionObjectQueryParams Geometry(ECC_WorldStatic);
        Geometry.AddObjectTypesToQuery(ECC_WorldDynamic);
        FCollisionQueryParams Query(SCENE_QUERY_STAT(NeonLaunchedUnit), false, this);
        Query.AddIgnoredActor(Pilot.Get());
        const FCollisionShape Body = FCollisionShape::MakeSphere(Unit.bThrownByPilot ? 41.f : 34.f);
        const auto Sweep = [&](FHitResult& Hit, const FVector& From, const FVector& To)
        {
            return GetWorld()->SweepSingleByObjectType(Hit, From, To, FQuat::Identity, Geometry, Body, Query);
        };

        FHitResult Wall;
        FVector SegmentStart = Last;
        bool bBlocked = Sweep(Wall, SegmentStart, Next);
        constexpr int32 MaxBrokenSurfacesPerStep = 3;
        constexpr double MomentumRetained = .91;
        for (int32 BrokenSurfaces = 0; ; ++BrokenSurfaces)
        {
            if (!bTrainingUnit && Unit.BodyContactLimit > 0 && (!bBlocked || !Wall.bStartPenetrating))
            {
                // Resolve bodies against the part of this sweep that was clear before any wall is removed.
                const double ClearDistance = bBlocked ? FVector::Dist(SegmentStart, Wall.Location)
                    : FVector::Dist(SegmentStart, Next);
                ResolveLaunchBodyContacts(Unit, SegmentStart, Next, ClearDistance);
                bBlocked = bBlocked && FVector::Dist(SegmentStart, Next) >= ClearDistance - .01;
            }
            if (!bBlocked || BrokenSurfaces >= MaxBrokenSurfacesPerStep || bTrainingUnit || Wall.bStartPenetrating
                || !IsValid(City.Get()) || Unit.StructureImpulse < 8.f)
            {
                break;
            }
            const double IntoSurface = -FVector::DotProduct(Unit.Velocity, Wall.ImpactNormal);
            if (IntoSurface < 1150.0)
            {
                break;
            }
            const float Strength = Unit.StructureImpulse *
                float(FMath::Lerp(.56, 1.0, FMath::Clamp((IntoSurface - 1150.0) / 4450.0, 0.0, 1.0)));
            const FVector Direction = Unit.Velocity.GetSafeNormal();
            const bool bAirDrive = Unit.PlayerLaunchSerial != 0 && Unit.PlayerLaunchSerial == AirDriveLaunchSerial;
            FBox RemovedBounds(ForceInit);
            if (bAirDrive)
            {
                City->ReportCanopyCapsuleCollision(*Pilot->GetCapsuleComponent(), TEXT("before"), &Wall);
            }
            const bool bBrokeSurface = City->BreakContact(Wall, Direction, Strength, bAirDrive ? &RemovedBounds : nullptr);
            if (Unit.PlayerLaunchSerial != 0 && Unit.PlayerLaunchSerial == Unit.StaffWheelLaunchSerial)
            {
                UE_LOG(LogRiverlightNeonBattle, Display,
                    TEXT("Neon staff body contact spawn=%llu launch=%llu collider=%s item=%d strength=%.1f broke=%d."),
                    Unit.SpawnSerial, Unit.PlayerLaunchSerial, *GetNameSafe(Wall.GetComponent()), Wall.Item,
                    Strength, bBrokeSurface);
            }
            if (!bBrokeSurface)
            {
                break;
            }
            if (bAirDrive)
            {
                City->ReportCanopyCapsuleCollision(*Pilot->GetCapsuleComponent(), TEXT("after"), &Wall);
            }

            const FVector ContactLocation = Wall.Location;
            const FVector RemainingEnd = ContactLocation + (Next - ContactLocation) * MomentumRetained;
            FHitResult FollowingWall;
            const bool bFollowing = !ContactLocation.Equals(RemainingEnd, .01)
                && Sweep(FollowingWall, ContactLocation, RemainingEnd);
            if (bFollowing && FollowingWall.GetComponent() == Wall.GetComponent() && FollowingWall.Item == Wall.Item)
            {
                break;
            }
            AddFlash(Wall.ImpactPoint, Direction, 70.f, 155.f, EFlashStyle::Contact);
            const FVector ClearedEnd = bFollowing ? FollowingWall.Location : RemainingEnd;
            if (bAirDrive && RemovedBounds.IsValid && FVector::DotProduct(ClearedEnd - ContactLocation, Direction) > .5)
            {
                AirDriveBreachCueUntil = Elapsed + 3.0f;
                AirDriveOpening.Emplace(FAirDriveOpening{Wall.ImpactPoint, Direction, RemovedBounds});
                RecordFacadeEffect(Wall.ImpactPoint, Direction, false);
                if (CityImpact)
                {
                    UGameplayStatics::PlaySoundAtLocation(this, CityImpact.Get(), Wall.ImpactPoint, .67f, .74f);
                }
                UE_LOG(LogRiverlightNeonBattle, Display,
                    TEXT("Neon air drive breach spawn=%llu launch=%llu component=%s item=%d broken=%d at=%s weapon=%u."),
                    Unit.SpawnSerial, Unit.PlayerLaunchSerial, *GetNameSafe(Wall.GetComponent()), Wall.Item,
                    City->GetBrokenCount(), *Wall.ImpactPoint.ToCompactString(), static_cast<uint32>(AirDriveWeapon));
                AirDriveLaunchSerial = 0;
            }
            ClearedContact = ContactLocation;
            ClearedDirection = Direction;
            Unit.Velocity *= MomentumRetained;
            Unit.StructureImpulse *= .92f;
            SegmentStart = ContactLocation;
            Next = RemainingEnd;
            Wall = FollowingWall;
            bBlocked = bFollowing;
        }
        if (bBlocked)
        {
            const FVector Foot(Wall.Location.X, Wall.Location.Y, Wall.ImpactPoint.Z);
            FHitResult Floor;
            if (bCanUseElevatedFloor && Unit.Velocity.Z < 0.0 && IsElevatedFighterFloor(Wall)
                && FindFighterFloor(Floor, Foot, 14.0, 14.0))
            {
                ElevatedFloor = Floor;
                Next = FVector(Foot.X, Foot.Y, Floor.ImpactPoint.Z + UnitFloor);
            }
            else
            {
                Next = Wall.bStartPenetrating ? Wall.TraceStart : Wall.Location + Wall.ImpactNormal * 3.0;
                const FVector Normal = Wall.ImpactNormal.GetSafeNormal();
                Unit.Velocity = FMath::GetReflectionVector(Unit.Velocity, Normal) * .34;
            }
            ClearedContact.Reset();
            Unit.Breach.bOpen = false;
            if (Juggle && Juggle->LaunchSerial == Unit.PlayerLaunchSerial) { CancelJuggle(); }
        }
    }
    bool bTouchingStreet = bAtFloor && Next.Z <= UnitFloor;
    Next.X = FMath::Clamp(Next.X, -CityEdge, CityEdge);
    Next.Y = FMath::Clamp(Next.Y, -CityEdge, CityEdge);
    const double SupportZ = GroundAnchorZ(Next);
    bool bAtRaisedFloor = SupportZ > UnitFloor && Unit.Velocity.Z < 0.0
        && Last.Z >= SupportZ && Next.Z <= SupportZ;
    if (SupportZ > UnitFloor && (bAtRaisedFloor || bTouchingStreet))
    {
        Next.Z = SupportZ;
    }
    if (!Last.Equals(Next, .1) && CrossesSpectrumSanctuary(Last, Next, CrowdSanctuaryPadding))
    {
        Next = Last;
        Unit.Velocity *= -.25;
        ClearedContact.Reset();
        Unit.Breach.bOpen = false;
        ElevatedFloor = FHitResult{};
        bAtRaisedFloor = bTouchingStreet = false;
    }
    Unit.Location = Next;
    if (ClearedContact && Unit.PlayerLaunchSerial != 0 && Unit.Health > 0
        && FVector::DotProduct(Next - *ClearedContact, ClearedDirection) > .5)
    {
        if (Unit.Breach.Until < 0.f)
        {
            Unit.Breach.Until = Elapsed + FMath::Min(1.15f, Unit.LaunchClock);
        }
        if (Elapsed <= Unit.Breach.Until)
        {
            LastBreachSlot = static_cast<int32>(&Unit - Units.GetData());
            Unit.Breach.Exit = *ClearedContact + ClearedDirection * 136.0;
            Unit.Breach.Direction = ClearedDirection;
            Unit.Breach.bOpen = true;
        }
    }
    const bool bLanded = bTouchingStreet || bAtRaisedFloor || ElevatedFloor.bBlockingHit;
    if (bLanded || Unit.LaunchClock <= 0.f)
    {
        if (bLanded && Unit.Velocity.SizeSquared() > FMath::Square(690.0))
        {
            AddFlash(Unit.Location - FVector(0, 0, 60), Unit.Velocity.GetSafeNormal2D(), 39.f, 115.f);
        }
        if (bLanded) { FinishPracticeLanding(Unit); }
        const bool bKeepFalling = bCanUseElevatedFloor && !bLanded && Unit.Health > 0
            && (Unit.bFallingFromSupport || Unit.ElevatedFloorZ > 0.0 || Next.Z > SupportZ + 550.0);
        Unit.bFallingFromSupport = bKeepFalling;
        if (!bKeepFalling)
        {
            Unit.Velocity = FVector::ZeroVector;
            Unit.FloorSurface.Reset();
            Unit.FloorItem = INDEX_NONE;
            Unit.ElevatedFloorZ = 0.0;
            if (ElevatedFloor.bBlockingHit)
            {
                SetFighterFloor(Unit, ElevatedFloor);
            }
        }
        Unit.LaunchClock = 0.f;
        if (TapTarget && TapTarget->SpawnSerial == Unit.SpawnSerial
            && TapTarget->LaunchSerial == Unit.PlayerLaunchSerial)
        {
            if (bLanded)
            {
                TapTarget->LaunchSerial = 0;
            }
            else
            {
                TapTarget.Reset();
            }
        }
        // A grounded staff return may follow the lead's shallow recoil after it lands.
        // Carry the identity forward only across the matching landing.
        if (WeaponGroundLink && WeaponGroundLink->Spawn == Unit.SpawnSerial
            && WeaponGroundLink->Launch == Unit.PlayerLaunchSerial)
        {
            if (bLanded)
            {
                WeaponGroundLink->Launch = 0;
            }
            else
            {
                ClearWeaponGroundLink();
            }
        }
        if (bLanded && ActiveWeapon && ActiveWeapon->GroundFollowUpSpawn == Unit.SpawnSerial
            && ActiveWeapon->GroundFollowUpLaunch == Unit.PlayerLaunchSerial)
        {
            ActiveWeapon->GroundFollowUpLaunch = 0;
        }
        Unit.PlayerLaunchSerial = 0;
        Unit.StructureImpulse = 0.f;
        Unit.Breach = {};
        Unit.bThrownByPilot = false;
        Unit.BodyContactLimit = 0;
        Unit.BodyContactVictims.Reset();
        Unit.bPresent = Unit.Health > 0;
        Unit.PickClock = 0.f;
    }
}

#include "RiverlightNeonImpactPresentation.inl"

const ARiverlightNeonBattleDirector::FUnit* ARiverlightNeonBattleDirector::FindCrowdViewLead() const
{
    if (const FUnit* AirborneLead = ReadJuggleTarget(3.0))
    {
        return AirborneLead;
    }
    if (CanPilotContact(PursuitSlot) && Units[PursuitSlot].PlayerLaunchSerial == PursuitLaunchSerial
        && (Pilot->IsNeonPursuing() || (PursuitFollowUpUntil >= 0.f && Elapsed <= PursuitFollowUpUntil)))
    {
        return &Units[PursuitSlot];
    }
    if (WeaponGroundLink && Elapsed <= WeaponGroundLink->Until && CanPilotContact(WeaponGroundLink->Slot))
    {
        const FUnit& Target = Units[WeaponGroundLink->Slot];
        if (Target.SpawnSerial == WeaponGroundLink->Spawn && Target.PlayerLaunchSerial == WeaponGroundLink->Launch)
        {
            return &Target;
        }
    }
    if (TapTarget && CanPilotContact(TapTarget->Slot))
    {
        const FUnit& Target = Units[TapTarget->Slot];
        if (Target.SpawnSerial == TapTarget->SpawnSerial && Target.PlayerLaunchSerial == TapTarget->LaunchSerial)
        {
            return &Target;
        }
    }
    return nullptr;
}

void ARiverlightNeonBattleDirector::Present()
{
    for (FBatch& Batch : Batches)
    {
        for (FTransform& Instance : Batch.Transforms)
        {
            Instance = Hidden;
        }
    }

    const auto View = bSiegeStarted ? ReadDesktopCrowdView(*Pilot) : TOptional<FDesktopCrowdView>{};
    const FUnit* Lead = View ? FindCrowdViewLead() : nullptr;
    const FVector LeadFocus = Lead ? Lead->Location + FVector(0, 0, 29.0) : FVector::ZeroVector;
    int32 Cutaways = 0;
    int32 CompactTells = 0;
    bool bLeadCutaway = false;
    for (int32 Index = 0; Index < UnitSlots; ++Index)
    {
        const FUnit& Unit = Units[Index];
        if (!Unit.bPresent)
        {
            continue;
        }
        const bool bAlly = IsAlly(Index);
        const bool bPractice = IsPracticeUnit(Unit);
        const int32 Slot = bPractice ? 0 : bAlly ? Index : Index - AllySlots;
        auto& Frame = Batches[bPractice ? PracticeFrame : bAlly ? AllyFrame : EnemyFrame].Transforms;
        auto& Helmets = Batches[bPractice ? PracticeHead : bAlly ? AllyHead : EnemyHead].Transforms;
        const bool bBulwark = Unit.Role == ERole::Bulwark;
        const bool bGlider = Unit.Role == ERole::Glider;
        const int32 VisorBatch = bPractice ? PracticeGlow : bAlly ? (bBulwark ? AllyGold : bGlider ? AllyViolet : AllyLight)
            : (bBulwark ? BulwarkLight : bGlider ? GliderLight : EnemyLight);
        auto& Visors = Batches[VisorBatch].Transforms;
        const bool bLaunched = Unit.LaunchClock > 0.f;
        const bool bHeld = Index == GrabbedSlot;
        const bool bWindingUp = !bLaunched && !bHeld && Unit.CueClock > 0.f;
        const auto& Attack = GetRivalAttack(Unit.Move);
        const double Progress = bWindingUp ? FMath::Clamp(1.0 - Unit.CueClock / Attack.Windup, 0.0, 1.0) : 1.0;
        const double Wind = bWindingUp ? FMath::SmoothStep(0.0, .58, Progress)
            * (1.0 - FMath::SmoothStep(.62, 1.0, Progress)) : 0.0;
        const double Extend = bWindingUp ? FMath::SmoothStep(.61, 1.0, Progress)
            : !bLaunched && !bHeld
                ? FMath::Square(FMath::Clamp(static_cast<double>(Unit.RecoveryPoseClock / Attack.Recovery), 0.0, 1.0))
                : 0.0;
        const bool bSlam = Unit.Move == ERivalMove::Slam;
        const bool bBash = Unit.Move == ERivalMove::Bash;
        const bool bDive = Unit.Move == ERivalMove::Dive;
        const bool bAirSweep = Unit.Move == ERivalMove::AirSweep;
        const double Size = (bBulwark ? 1.24 : (bGlider ? .87 : 1.0)) * (bAlly ? 1.15 : 1.0);
        FForegroundRival& Foreground = ForegroundRivals[Index];
        const bool bWasCutaway = Foreground.SpawnSerial == Unit.SpawnSerial && Foreground.bCutaway;
        const bool bLead = &Unit == Lead;
        const FVector OccludingCenter = Unit.Location + FVector(0, 0, 12.0 * Size);
        const double Width = (bBulwark ? 90.0 : 76.0) * Size;
        const double Height = (bGlider ? 104.0 : 97.0) * Size;
        const double Margin = bWasCutaway ? 23.0 : 0.0;
        const bool bCutaway = View && !bAlly && !bPractice && !bHeld
            && (View->ObscuresFocus(OccludingCenter, View->PilotFocus, Width, Height, Margin, bLead)
                || (Lead && !bLead && View->ObscuresFocus(OccludingCenter, LeadFocus, Width, Height, Margin, false)));
        Foreground = {Unit.SpawnSerial, bCutaway};
        if (bCutaway)
        {
            double Scale = 1.0;
            const FVector At = View->ReadableMarker(OccludingCenter, Scale);
            const FQuat Rotation = View->Rotation.Quaternion();
            Visors[Slot] = FTransform(Rotation, At + View->Up * (8.0 * Scale), FVector(.012, .18, .036) * Scale);
            if (Cutaways < ForegroundOutlineSlots)
            {
                // A thin, view-facing silhouette marks the rival without filling the lens.
                auto& Outline = Batches[ForegroundOutline].Transforms;
                const int32 Offset = Cutaways * ForegroundOutlineParts;
                const FVector Right = View->Right * (19.0 * Scale);
                const FVector Up = View->Up * (22.0 * Scale);
                Outline[Offset] = FTransform(Rotation, At - Right, FVector(.012, .012, .44) * Scale);
                Outline[Offset + 1] = FTransform(Rotation, At + Right, FVector(.012, .012, .44) * Scale);
                Outline[Offset + 2] = FTransform(Rotation, At - Up, FVector(.012, .38, .012) * Scale);
                Outline[Offset + 3] = FTransform(Rotation, At + Up, FVector(.012, .38, .012) * Scale);
            }
            if (bWindingUp)
            {
                const int32 Batch = bBulwark ? BashCue : bGlider ? DiveCue : AttackCue;
                Batches[Batch].Transforms[Slot] = FTransform(Rotation, At + View->Up * (30.0 * Scale),
                    FVector(.022, .12 + .10 * Progress, .062) * Scale);
                ++CompactTells;
            }
            ++Cutaways;
            bLeadCutaway |= bLead;
            continue;
        }
        const double Speed = FMath::Clamp(Unit.Velocity.Size2D() / 540.0, 0.0, 1.0);
        const double Gait = FMath::Sin(Elapsed * 13.0 + Unit.Phase) * Speed;
        const double AttackLean = bDive ? 12.0 * Wind - 36.0 * Extend : bSlam ? 21.0 * Wind - 27.0 * Extend
            : bBash ? -4.0 * Wind - 18.0 * Extend : bAirSweep ? -5.0 * Wind + 7.0 * Extend : -13.0 * Extend;
        const double Pitch = bHeld ? -43.0 : bLaunched ? Elapsed * 240.0 + Unit.Phase * 28.0
            : (bGlider ? -15.0 - 10.0 * Speed : -9.0 * Speed) + AttackLean;
        const double Yaw = Unit.Facing.Rotation().Yaw;
        const double AttackRoll = bAirSweep ? 21.0 * Extend : bDive ? -8.0 * Wind : 0.0;
        const FQuat Basis = FRotator(Pitch, Yaw, bLaunched ? Elapsed * 183.0 : 5.0 * Gait + AttackRoll).Quaternion();
        const FVector Base = Unit.Location + FVector(0.0, 0.0, bGlider ? FMath::Sin(Elapsed * 6.0 + Unit.Phase) * 11.0
            : FMath::Abs(Gait) * 5.0);
        const auto Part = [&Basis, &Base, Size](const FVector& Offset, const FVector& Shape, double JointAngle = 0.0)
        {
            return FTransform(Basis * FRotator(JointAngle, 0.0, 0.0).Quaternion(),
                Base + Basis.RotateVector(Offset * Size), Shape * Size);
        };

        Frame[Slot * 5] = Part(FVector(0, 0, 11), FVector(.46, bBulwark ? .84 : .59, bGlider ? .45 : .63));
        const double Kick = bGlider ? Extend : 0.0;
        const double Braced = bBash ? Wind : 0.0;
        const double Overhead = bSlam ? Wind : 0.0;
        const double LeftDrive = bBash || bSlam ? Extend : 0.0;
        const double RightDrive = bGlider || bBash ? 0.0 : Extend;
        Frame[Slot * 5 + 1] = Part(FVector(15 * Gait - 12 * Kick, -15, -48 + 16 * Kick),
            FVector(.27, .24, .64), 36.0 * Gait + 34.0 * Kick);
        Frame[Slot * 5 + 2] = Part(FVector(-15 * Gait + 48 * Kick, 15 + (bAirSweep ? 27 * Kick : 0.0), -48 + 37 * Kick),
            FVector(.27, .24, .64), -36.0 * Gait - 103.0 * Kick);
        Frame[Slot * 5 + 3] = Part(FVector(-13 * Gait + 34 * Braced + 49 * LeftDrive, -37, -3 + 64 * Overhead + 22 * LeftDrive),
            FVector(.30, .25, .57), -37.0 * Gait - 75.0 * Braced + 145.0 * Overhead - 108.0 * LeftDrive);
        Frame[Slot * 5 + 4] = Part(FVector(13 * Gait - 24 * Wind + 52 * RightDrive, 37, -3 + 62 * Overhead + 21 * RightDrive),
            FVector(.30, .25, .57), 37.0 * Gait + 52.0 * Wind + 91.0 * Overhead - 106.0 * RightDrive);
        Helmets[Slot] = Part(FVector(2, 0, 54), FVector(.36, .40, .40));
        Visors[Slot] = Part(FVector(21, 0, 56), FVector(.052, .30, bBulwark ? .13 : .09));
        if (!bAlly && !bPractice)
        {
            auto& Armor = Batches[RivalTrim].Transforms;
            const double Side = bBulwark ? 54.0 : bGlider ? 51.0 : 29.0;
            const FVector TrimShape = bBulwark ? FVector(.68, .40, .39)
                : bGlider ? FVector(.66, .43, .11) : FVector(.34, .17, .12);
            Armor[Slot * 2] = Part(FVector(bBulwark ? 1 + 28 * Braced : -13, -Side, 26), TrimShape, bGlider ? 17.0 : 0.0);
            Armor[Slot * 2 + 1] = Part(FVector(bBulwark ? 1 + 28 * Braced : -13, Side, 26), TrimShape, bGlider ? 17.0 : 0.0);
            if (bWindingUp)
            {
                const FVector CueCenter = Unit.Location + Unit.StrikeDirection * (52.0 + Progress * 52.0)
                    + FVector(0, 0, bSlam ? 100.0 : bGlider ? 25.0 : 62.0);
                const int32 Batch = bBulwark ? BashCue : bGlider ? DiveCue : AttackCue;
                const FVector Shape = bBulwark ? FVector(.12, .42 + .43 * Progress, bSlam ? .43 : .22)
                    : bGlider ? FVector(.73 + .54 * Progress, .13, .12)
                    : FVector(.24 + .53 * Progress, .20, .21);
                Batches[Batch].Transforms[Slot] = FTransform(Unit.StrikeDirection.Rotation(), CueCenter, Shape);
            }
        }
    }

    for (int32 Index = 0; Index < FlashSlots; ++Index)
    {
        const FFlash& Flash = Flashes[Index];
        if (Flash.Life > 0.f)
        {
            PresentImpact(Index, Flash);
        }
    }
    if (bGuard)
    {
        const FVector Forward = Pilot->GetNeonCombatAim();
        const double Scale = GuardFlash > 0.f ? 1.23 : .84;
        Batches[PilotShield].Transforms[0] = FTransform(Forward.Rotation(), Pilot->GetActorLocation() + Forward * 95.0,
            FVector(.08, 1.26, 1.3) * Scale);
    }
    FVector MarkedLocation, MarkedVelocity;
    const bool bPursuingTarget = (Pilot->IsNeonPursuing() || (PursuitFollowUpUntil >= 0.f && Elapsed <= PursuitFollowUpUntil))
        && ReadPursuit(MarkedLocation, MarkedVelocity);
    const FUnit* Marked = ReadJuggleTarget(24.0);
    if (!Marked && !bPursuingTarget)
    {
        Marked = ReadLastBreach();
    }
    if (Marked || bPursuingTarget)
    {
        if (Marked) { MarkedLocation = Marked->Location; }
        const FVector Up(0, 0, 101);
        const FVector Right = Pilot->GetNeonCombatAim().Rotation().RotateVector(FVector::RightVector) * 37.0;
        auto& Marker = Batches[PursuitMarker].Transforms;
        Marker[0] = FTransform(FQuat::Identity, MarkedLocation + Up - Right, FVector(.055, .055, .32));
        Marker[1] = FTransform(FQuat::Identity, MarkedLocation + Up + Right, FVector(.055, .055, .32));
        const FQuat Frame = Pilot->GetNeonCombatAim().ToOrientationQuat();
        Marker[2] = FTransform(Frame, MarkedLocation + Up + FVector(0, 0, 16), FVector(.055, .74, .055));
        Marker[3] = FTransform(Frame, MarkedLocation + Up - FVector(0, 0, 16), FVector(.055, .74, .055));
    }

    if (Cutaways > 0 && (LastForegroundCutawayCount == 0 || Elapsed >= NextForegroundViewLog))
    {
        NextForegroundViewLog = Elapsed + 1.0f;
        UE_LOG(LogRiverlightNeonBattle, Display,
            TEXT("Neon desktop crowd view cutaway=%d active_hostiles=%d tells=%d lead=%llu lead_cutaway=%d."),
            Cutaways, GetEnemyCount(), CompactTells, Lead ? Lead->SpawnSerial : uint64(0), bLeadCutaway);
    }
    else if (Cutaways == 0 && LastForegroundCutawayCount > 0)
    {
        UE_LOG(LogRiverlightNeonBattle, Display, TEXT("Neon desktop crowd view restored active_hostiles=%d."), GetEnemyCount());
    }
    LastForegroundCutawayCount = Cutaways;
    PresentChi();
    for (int32 Batch = 0; Batch < VisualBatchCount; ++Batch)
    {
        Meshes[Batch]->BatchUpdateInstancesTransforms(0, Batches[Batch].Transforms, true, true, true);
    }
}

