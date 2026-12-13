#include "RiverlightLiveCourtyard.h"

#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RiverlightAcademyView.h"
#include "RiverlightCyberspace.h"
#include "RiverlightDojoFighter.h"
#include "RiverlightEquipmentDrill.h"

namespace
{
const FVector ServiceConsole(-3220, 515, 0);
const FName ServiceMachineId(TEXT("TideLampServiceMachine"));
constexpr double ConsoleUseRadius = 85.0;

bool OnServiceFloor(const ARiverlightDojoFighter& Fighter)
{
    const auto& Move = *Fighter.GetCharacterMovement();
    return Move.IsMovingOnGround() && Move.CurrentFloor.IsWalkableFloor()
        && FMath::Abs(Move.CurrentFloor.HitResult.ImpactPoint.Z) <= 6.;
}

bool AtServiceConsole(const ARiverlightDojoFighter& Fighter)
{
    return Fighter.GetActorLocation().Y <= 550.0 && OnServiceFloor(Fighter)
        && FVector::DistSquared2D(Fighter.GetActorLocation(), ServiceConsole) <= FMath::Square(ConsoleUseRadius);
}

bool IsDesktopPilot(const ARiverlightDojoFighter& Fighter)
{
    const auto* View = Fighter.GetAcademyView();
    return Fighter.IsLocallyControlled() && (!View || (!View->IsStandingXR() && !View->IsSimulatedXR()));
}

bool InServiceBay(const FVector& P)
{
    return P.X >= -3480. && P.X <= -3040. && P.Y >= 555. && P.Y <= 990.
        && P.Z >= 65. && P.Z <= 260.;
}
}

void ARiverlightLiveCourtyard::BuildTideLampService(const ARiverlightEquipmentDrill* Journal)
{
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Alloy = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Riverlight/Art/Cyberspace/M_SectorAlloy.M_SectorAlloy"));
    auto* Emitter = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Riverlight/Art/Cyberspace/M_SectorEmitter.M_SectorEmitter"));
    if (!bOrdinarySoloPractice || !Cube || !Alloy || !Emitter || TideLampFixture.IsValid())
    {
        return;
    }

    FActorSpawnParameters Spawn;
    Spawn.Owner = this;
    auto* Fixture = GetWorld()->SpawnActor<AActor>(Spawn);
    if (!Fixture)
    {
        return;
    }
    auto* Root = NewObject<USceneComponent>(Fixture, TEXT("ServiceConsoleRoot"));
    Fixture->AddInstanceComponent(Root);
    Fixture->SetRootComponent(Root);
    Root->SetWorldLocation(ServiceConsole);
    Root->RegisterComponent();

    auto* Body = UMaterialInstanceDynamic::Create(Alloy, Fixture);
    Body->SetVectorParameterValue(TEXT("Color"), FLinearColor(.045f, .065f, .08f));
    auto* Signal = UMaterialInstanceDynamic::Create(Emitter, Fixture);
    const auto Place = [&](const TCHAR* Name, const FVector& Local, const FVector& Size,
        UMaterialInterface& Material, const FRotator& Rotation = FRotator::ZeroRotator)
    {
        auto* Part = NewObject<UStaticMeshComponent>(Fixture, FName(Name));
        Fixture->AddInstanceComponent(Part);
        Part->SetupAttachment(Root);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
        Part->SetCanEverAffectNavigation(false);
        Part->SetStaticMesh(Cube);
        Part->SetMaterial(0, &Material);
        Part->SetRelativeTransform(FTransform(Rotation, Local, Size / 100.));
        Part->RegisterComponent();
    };
    Place(TEXT("Foot"), {0, 0, 8}, {53, 35, 16}, *Body);
    Place(TEXT("Post"), {0, 4, 54}, {29, 24, 88}, *Body);
    Place(TEXT("Terminal"), {0, -1, 105}, {64, 38, 32}, *Body, FRotator(0, 0, -17));
    Place(TEXT("StatusStrip"), {0, -23, 110}, {52, 4, 7}, *Signal);
    Place(TEXT("BeaconCollar"), FVector(-3835, 780, 0) - ServiceConsole + FVector(0, 0, 438),
        {172, 172, 9}, *Signal, FRotator(0, 45, 0));

    auto* Label = NewObject<UTextRenderComponent>(Fixture, TEXT("TideLampStatus"));
    Fixture->AddInstanceComponent(Label);
    Label->SetupAttachment(Root);
    Label->SetRelativeLocationAndRotation(FVector(0, -24, 151), FRotator(0, -90, 0));
    Label->SetWorldSize(15.f);
    Label->SetHorizontalAlignment(EHTA_Center);
    Label->SetCastShadow(false);
    Label->RegisterComponent();

    TideLampFixture = Fixture;
    TideLampSignal = Signal;
    TideLampLabel = Label;
    const bool bRestored = Journal && Journal->HasTideLampService();
    TideLampState = bRestored ? ETideLampState::Restored : ETideLampState::Fault;
    RefreshTideLampSignal(bRestored);
    BuildTideLampClimb(*Root, *Cube, *Alloy, *Emitter, Journal);
}

void ARiverlightLiveCourtyard::RefreshTideLampSignal(bool bRestored)
{
    if (auto* Signal = TideLampSignal.Get())
    {
        Signal->SetVectorParameterValue(TEXT("Color"), bRestored
            ? FLinearColor(.055f, 1.65f, 1.28f) : FLinearColor(2.35f, .028f, .016f));
    }
    if (auto* Label = TideLampLabel.Get())
    {
        Label->SetTextRenderColor(bRestored ? FColor(112, 255, 221) : FColor(255, 121, 99));
        Label->SetText(FText::FromString(bRestored ? TEXT("TIDE LAMP ONLINE") : TEXT("TIDE LAMP FAULT")));
    }
}

ARiverlightDojoFighter* ARiverlightLiveCourtyard::SpawnTideLampMachine(const ARiverlightDojoFighter& Student)
{
    const auto* Capsule = GetDefault<ARiverlightDojoFighter>()->GetCapsuleComponent();
    const FCollisionShape Shape = FCollisionShape::MakeCapsule(Capsule->GetUnscaledCapsuleRadius(),
        Capsule->GetUnscaledCapsuleHalfHeight());
    FCollisionQueryParams Query(SCENE_QUERY_STAT(TideLampSpawn));
    UWorld& World = *GetWorld();
    // All candidates are on the existing north annex deck, away from the commons and lamp footings.
    const FVector Sites[] = {{-3260, 760, 0}, {-3315, 785, 0}, {-3195, 785, 0}};
    for (const FVector& Site : Sites)
    {
        FHitResult Floor;
        const double Half = Capsule->GetUnscaledCapsuleHalfHeight();
        if (!World.SweepSingleByProfile(Floor, Site + FVector(0, 0, Half + 100.), Site + FVector(0, 0, Half - 16.),
            FQuat::Identity, Capsule->GetCollisionProfileName(), Shape, Query)
            || Floor.bStartPenetrating || FMath::Abs(Floor.ImpactPoint.Z) > 4.
            || Floor.ImpactNormal.Z < GetDefault<ARiverlightDojoFighter>()->GetCharacterMovement()->GetWalkableFloorZ())
        {
            continue;
        }
        const FVector Center = Floor.Location + FVector(0, 0, 2.2);
        if (World.OverlapBlockingTestByProfile(Center, FQuat::Identity, Capsule->GetCollisionProfileName(), Shape, Query))
        {
            continue;
        }
        FActorSpawnParameters Spawn;
        Spawn.Owner = this;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
        auto* Machine = World.SpawnActor<ARiverlightDojoFighter>(Center,
            (Student.GetActorLocation() - Center).GetSafeNormal2D().Rotation(), Spawn);
        if (!Machine)
        {
            continue;
        }
        auto& Move = *Machine->GetCharacterMovement();
        Move.bRunPhysicsWithNoController = true;
        FFindFloorResult WalkFloor;
        Move.FindFloor(Center, WalkFloor, false);
        if (!WalkFloor.IsWalkableFloor() || FMath::Abs(WalkFloor.HitResult.ImpactPoint.Z) > 4.
            || !RiverlightCyberspace::FitRobot(*Machine, true, true))
        {
            Machine->Destroy();
            continue;
        }
        Move.SetMovementMode(MOVE_Walking);
        Machine->SetGroundSparId(ServiceMachineId);
        Machine->EnableLiveCourtyardCombat();
        return Machine;
    }
    return nullptr;
}

bool ARiverlightLiveCourtyard::IsTideLampEncounter(const ARiverlightDojoFighter& Fighter) const
{
    return TideLampState == ETideLampState::Engaged && Player.Get() == &Fighter;
}

bool ARiverlightLiveCourtyard::IsTideLampCombatant(const ARiverlightDojoFighter& Fighter) const
{
    const auto* Machine = TideLampMachine.Get();
    return IsTideLampEncounter(Fighter) && IsDesktopPilot(Fighter) && bChallengeLive && ChallengeEnd.IsEmpty()
        && Machine && PlayerTarget.Get() == Machine && Fighter.GetSparringOpponent() == Machine
        && Machine->GetSparringOpponent() == &Fighter && Fighter.GetHealth() > 0 && Machine->GetHealth() > 0
        && InServiceBay(Fighter.GetActorLocation()) && InServiceBay(Machine->GetActorLocation());
}

bool ARiverlightLiveCourtyard::AllowsTideLampContact(const ARiverlightDojoFighter& Attacker,
    const ARiverlightDojoFighter& Defender) const
{
    const auto* Machine = TideLampMachine.Get();
    if (!Machine || (&Attacker != Machine && &Defender != Machine))
    {
        return true;
    }
    return Player.IsValid() && (&Attacker == Player.Get() || &Defender == Player.Get())
        && IsTideLampCombatant(*Player);
}

void ARiverlightLiveCourtyard::ResetTideLampRound(ARiverlightDojoFighter& Fighter)
{
    if (TideLampMantlePilot.Get() == &Fighter)
    {
        TideLampMantlePilot.Reset();
    }
    if (IsTideLampEncounter(Fighter) && CheckTideLampRound(Fighter))
    {
        EndTideLampRound(false);
    }
}

bool ARiverlightLiveCourtyard::ToggleTideLampFocus(ARiverlightDojoFighter& Fighter)
{
    if (!IsTideLampEncounter(Fighter))
    {
        return false;
    }
    if (IsTideLampCombatant(Fighter))
    {
        Fighter.ToggleCourtyardFocus();
    }
    return true;
}

bool ARiverlightLiveCourtyard::TryTideLampService(ARiverlightDojoFighter& Fighter,
    ARiverlightEquipmentDrill* Journal, FString& Message)
{
    if (!TideLampFixture.IsValid() || Player.Get() != &Fighter || !IsDesktopPilot(Fighter) || !AtServiceConsole(Fighter))
    {
        return false;
    }
    if (IsTideLampEncounter(Fighter))
    {
        CheckTideLampRound(Fighter);
        if (IsTideLampEncounter(Fighter))
        {
            EndTideLampRound(false);
            Message = TEXT("Service call cancelled. The fault is ready to retry.");
            return true;
        }
    }
    if (TideLampState == ETideLampState::Restored)
    {
        Message = TEXT("Tide Lamp online. Academy journal filed.");
    }
    else if (TideLampState == ETideLampState::AwaitingRestore)
    {
        if (bTideLampReturnRequired || !Fighter.AllowsMovement() || Fighter.IsClinchBusy())
        {
            Message = TEXT("Clear the bay, then return to the pedestal on foot to restore the lamp.");
        }
        else if (Journal && Journal->RecordTideLampService())
        {
            TideLampState = ETideLampState::Restored;
            RefreshTideLampSignal(true);
            Message = TEXT("Tide Lamp restored. Service logged in the Academy journal.");
        }
        else
        {
            Message = TEXT("Journal write failed. Tide Lamp still in fault. Use the pedestal to retry.");
        }
    }
    else if (Fighter.GetHealth() <= 0 || !Fighter.AllowsMovement() || Fighter.HasRelayRoundMotion()
        || Fighter.HasRelayBlade() || Fighter.HasRelayWeight() || bRelayGroupRound || bChallengeLive || IsGuidedSparActive())
    {
        Message = TEXT("Stand ready with empty hands to acknowledge the call. Reset if down.");
    }
    else if (!Journal)
    {
        Message = TEXT("Academy journal unavailable. Service call remains open.");
    }
    else if (auto* Machine = SpawnTideLampMachine(Fighter))
    {
        ReleasePlayerTarget();
        TideLampMachine = Machine;
        PlayerTarget = Machine;
        Machine->SetOpponent(&Fighter, true);
        Fighter.SetOpponent(Machine, false);
        Fighter.SetPracticeGate(nullptr);
        ChallengeEnd.Reset();
        bChallengeLive = true;
        TideLampState = ETideLampState::Engaged;
        NextChallengeAction = GetWorld()->GetTimeSeconds() + 1.3;
        Message = TEXT("Call acknowledged. Enter the north bay and disable the failed machine.");
    }
    else
    {
        Message = TEXT("Machine launch blocked. Clear the bay and retry at the pedestal.");
    }
    return true;
}

bool ARiverlightLiveCourtyard::CheckTideLampRound(ARiverlightDojoFighter& Student)
{
    const auto* Machine = TideLampMachine.Get();
    if (Machine && Machine->GetHealth() <= 0 && Machine->GroundSparLastAttackerId == Student.GetGroundSparId())
    {
        bTideLampReturnRequired = AtServiceConsole(Student);
        EndTideLampRound(true);
        return false;
    }

    const FVector P = Student.GetActorLocation();
    if (!Machine || PlayerTarget.Get() != Machine || Student.GetSparringOpponent() != Machine
        || Machine->GetSparringOpponent() != &Student || Student.GetHealth() <= 0 || Machine->GetHealth() <= 0
        || !IsDesktopPilot(Student)
        || P.X < -3480. || P.X > -3040. || P.Y < 424. || P.Y > 990. || P.Z < 35. || P.Z > 370.
        || !InServiceBay(Machine->GetActorLocation()))
    {
        EndTideLampRound(false);
        return false;
    }
    return true;
}

void ARiverlightLiveCourtyard::EndTideLampRound(bool bDisabled)
{
    if (TideLampState != ETideLampState::Engaged)
    {
        return;
    }
    TideLampState = bDisabled ? ETideLampState::AwaitingRestore : ETideLampState::Fault;
    bTideLampGuard = false;
    auto* Machine = TideLampMachine.Get();
    if (auto* Fighter = Player.Get(); Fighter && Fighter->GroundSparStrikeTarget.Get() == Machine)
    {
        Fighter->GroundSparStrikeTarget.Reset();
    }
    ReleasePlayerTarget();
    TideLampMachine.Reset();
    if (Machine)
    {
        Machine->GroundSparStrikeTarget.Reset();
        Machine->Destroy();
    }
}

void ARiverlightLiveCourtyard::UpdateTideLampReturn(const ARiverlightDojoFighter* Student)
{
    if (bTideLampReturnRequired && Student
        && FVector::DistSquared2D(Student->GetActorLocation(), ServiceConsole) > FMath::Square(ConsoleUseRadius))
    {
        bTideLampReturnRequired = false;
    }
}

FString ARiverlightLiveCourtyard::GetTideLampObjective(const ARiverlightDojoFighter& Fighter) const
{
    if (!TideLampFixture.IsValid() || Player.Get() != &Fighter || !IsDesktopPilot(Fighter))
    {
        return {};
    }
    if (IsTideLampEncounter(Fighter))
    {
        return FString(IsTideLampCombatant(Fighter) ? TEXT("Disable the machine   |   ") : TEXT("Enter the north bay   |   "))
            + GetChallengeStatus();
    }
    if (FVector::DistSquared2D(Fighter.GetActorLocation(), ServiceConsole) > FMath::Square(190.)
        || FMath::Abs(Fighter.GetActorLocation().Z - 100.) > 100.)
    {
        return {};
    }
    if (TideLampState == ETideLampState::AwaitingRestore)
    {
        return AtServiceConsole(Fighter) && !bTideLampReturnRequired
            ? TEXT("Machine disabled   |   E / D-pad Right  Restore Tide Lamp")
            : TEXT("Machine disabled   |   Return to the Tide Lamp pedestal");
    }
    if (TideLampState == ETideLampState::Restored)
    {
        return TEXT("Tide Lamp online   |   Academy journal filed");
    }
    return AtServiceConsole(Fighter) ? TEXT("Tide Lamp fault   |   E / D-pad Right  Acknowledge call")
        : TEXT("Tide Lamp fault   |   Approach the red pedestal in the north annex");
}

void ARiverlightLiveCourtyard::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (SelectedRival.Pawn.IsValid())
    {
        ReleasePlayerTarget();
    }
    EndTideLampRound(false);
    if (auto* Fixture = TideLampFixture.Get())
    {
        Fixture->Destroy();
    }
    Super::EndPlay(EndPlayReason);
}

namespace
{
constexpr double ClimbLaneX = -3630.0;
constexpr double DeckTopZ = 200.0;
const FVector CalibrationPad(ClimbLaneX, 715, DeckTopZ);
}

void ARiverlightLiveCourtyard::BuildTideLampClimb(USceneComponent& Root, UStaticMesh& Cube,
    UMaterialInterface& Alloy, UMaterialInterface& Emitter, const ARiverlightEquipmentDrill* Journal)
{
    AActor* Fixture = Root.GetOwner();
    const auto Finish = [Fixture](UMaterialInterface& Parent, const FLinearColor& Color)
    {
        auto* Material = UMaterialInstanceDynamic::Create(&Parent, Fixture);
        Material->SetVectorParameterValue(TEXT("Color"), Color);
        return Material;
    };
    auto* Ceramic = Finish(Alloy, FLinearColor(.48f, .38f, .26f));
    auto* Frame = Finish(Alloy, FLinearColor(.045f, .085f, .091f));
    auto* Guide = Finish(Emitter, FLinearColor(.06f, .78f, .92f));
    auto* Signal = Finish(Emitter, FLinearColor(.94f, .36f, .05f));

    const auto Piece = [&](FName Name, const FVector& Position, const FVector& Size,
        UMaterialInterface& Material, bool bBlocking = false, FName Tag = NAME_None, double Yaw = 0.0)
    {
        auto* Part = NewObject<UStaticMeshComponent>(Fixture, Name);
        Fixture->AddInstanceComponent(Part);
        Part->SetupAttachment(&Root);
        Part->SetStaticMesh(&Cube);
        Part->SetMaterial(0, &Material);
        Part->SetRelativeTransform(FTransform(FRotator(0, Yaw, 0), Position - Root.GetComponentLocation(), Size / 100.0));
        Part->SetCollisionProfileName(bBlocking ? TEXT("BlockAll") : TEXT("NoCollision"));
        Part->SetGenerateOverlapEvents(false);
        Part->SetCanEverAffectNavigation(false);
        if (!Tag.IsNone())
        {
            Part->ComponentTags.Add(Tag);
        }
        Part->RegisterComponent();
        return Part;
    };
    const auto Sign = [&](FName Name, const TCHAR* Text, const FVector& Position, double Yaw, float Size)
    {
        auto* Label = NewObject<UTextRenderComponent>(Fixture, Name);
        Fixture->AddInstanceComponent(Label);
        Label->SetupAttachment(&Root);
        Label->SetRelativeLocationAndRotation(Position - Root.GetComponentLocation(), FRotator(0, Yaw, 0));
        Label->SetHorizontalAlignment(EHTA_Center);
        Label->SetVerticalAlignment(EVRTA_TextCenter);
        Label->SetTextRenderColor(FColor(215, 250, 243));
        Label->SetText(FText::FromString(Text));
        Label->SetWorldSize(Size);
        Label->SetCastShadow(false);
        Label->RegisterComponent();
        return Label;
    };

    Piece(TEXT("TideLampVault"), {ClimbLaneX, 965, 26}, {120, 22, 52}, *Ceramic, true, TEXT("RiverlightRelayVault"));
    Piece(TEXT("VaultCrown"), {ClimbLaneX, 965, 52}, {100, 20, 1}, *Guide);
    Piece(TEXT("VaultFaceBand"), {ClimbLaneX, 976, 29}, {110, 1, 11}, *Frame);
    Sign(TEXT("VaultSign"), TEXT("MAINTENANCE / VAULT"), {ClimbLaneX, 977, 30}, 90, 10.f);
    for (const double Side : {-1.0, 1.0})
    {
        Piece(NAME_None, {ClimbLaneX + Side * 22, 1030, .5}, {4, 44, 1}, *Guide);
        Piece(NAME_None, {ClimbLaneX + Side * 11, 1010, .5}, {4, 29, 1}, *Guide, false, NAME_None, Side * 45);
    }

    TideLampDeck = Piece(TEXT("TideLampMaintenanceDeck"), {ClimbLaneX, 715, 100}, {120, 170, 200},
        *Ceramic, true, TEXT("RiverlightWallClimb"));
    Piece(TEXT("DeckFacePlate"), {ClimbLaneX, 800, 123}, {103, 1, 36}, *Frame);
    Sign(TEXT("DeckClimbSign"), TEXT("HOLD JUMP / CLIMB"), {ClimbLaneX, 801, 126}, 90, 10.f);
    Piece(TEXT("LedgeStrip"), {ClimbLaneX, 800, 193}, {104, 1, 4}, *Guide);
    for (const double Side : {-1.0, 1.0})
    {
        Piece(NAME_None, {ClimbLaneX + Side * 51, 800, 88}, {6, 1, 166}, *Frame);
        Piece(NAME_None, {ClimbLaneX + Side * 54, 715, 200}, {5, 150, 1}, *Guide);
    }
    Piece(TEXT("CalibrationPad"), CalibrationPad, {42, 46, 1}, *Frame);
    Piece(TEXT("CalibrationPadLine"), CalibrationPad + FVector(0, 0, 1), {36, 3, 1}, *Signal);
    Piece(TEXT("CalibrationColumn"), {ClimbLaneX + 57, 715, 238}, {6, 38, 76}, *Frame);
    Piece(TEXT("CalibrationHead"), {ClimbLaneX + 56, 715, 278}, {8, 52, 20}, *Ceramic);
    Piece(TEXT("CalibrationLens"), {ClimbLaneX + 51, 715, 278}, {2, 43, 9}, *Signal);
    TideLampCalibrationLabel = Sign(TEXT("CalibrationStatus"), TEXT(""), {ClimbLaneX + 49, 715, 307}, 180, 10.f);
    TideLampCalibrationSignal = Signal;
    RefreshTideLampCalibration(Journal && Journal->HasTideLampCalibration());

    for (int32 Index = 0; Index < 4; ++Index)
    {
        const double Top = 160.0 - 40.0 * Index;
        const double Y = 605.0 - 50.0 * Index;
        Piece(NAME_None, {ClimbLaneX, Y, Top / 2.0}, {120, 50, Top}, *Ceramic, true);
        Piece(NAME_None, {ClimbLaneX, Y - 22, Top}, {104, 4, 1}, *Guide);
    }
    Sign(TEXT("MaintenanceDescentSign"), TEXT("SOUTH STEPS"), {ClimbLaneX, 629, 181}, -90, 10.f);
}

void ARiverlightLiveCourtyard::RefreshTideLampCalibration(bool bCalibrated)
{
    bTideLampCalibrated = bCalibrated;
    if (auto* Signal = TideLampCalibrationSignal.Get())
    {
        Signal->SetVectorParameterValue(TEXT("Color"), bCalibrated
            ? FLinearColor(.46f, .21f, 2.0f) : FLinearColor(.94f, .36f, .05f));
    }
    if (auto* Label = TideLampCalibrationLabel.Get())
    {
        Label->SetText(FText::FromString(bCalibrated ? TEXT("CALIBRATION FILED") : TEXT("LAMP CALIBRATION")));
        Label->SetTextRenderColor(bCalibrated ? FColor(198, 166, 255) : FColor(255, 205, 132));
    }
}

bool ARiverlightLiveCourtyard::IsAtTideLampVaultApproach(const ARiverlightDojoFighter& Fighter) const
{
    const FVector Position = Fighter.GetActorLocation();
    return TideLampDeck.IsValid() && IsDesktopPilot(Fighter) && IsAcademyClinchShovePractice(Fighter)
        && FMath::Abs(Position.X - ClimbLaneX) <= 55.0 && Position.Y >= 1011.0 && Position.Y <= 1080.0
        && OnServiceFloor(Fighter);
}

void ARiverlightLiveCourtyard::ObserveTideLampLanding(ARiverlightDojoFighter& Fighter,
    const FHitResult& Hit, const FVector& MantleNormal)
{
    if (TideLampMantlePilot.Get() == &Fighter)
    {
        TideLampMantlePilot.Reset();
    }
    // Landed precedes Walking; traversal has already validated the mantle and the landing hit.
    if (TideLampState == ETideLampState::Restored && !bTideLampCalibrated
        && TideLampDeck.IsValid() && Hit.GetComponent() == TideLampDeck.Get()
        && MantleNormal.Y >= .95 && IsDesktopPilot(Fighter) && IsAcademyClinchShovePractice(Fighter))
    {
        TideLampMantlePilot = &Fighter;
    }
}

bool ARiverlightLiveCourtyard::HasTideLampDeckSupport(const ARiverlightDojoFighter& Fighter) const
{
    const auto& Move = *Fighter.GetCharacterMovement();
    return TideLampDeck.IsValid() && Move.IsMovingOnGround() && Move.CurrentFloor.IsWalkableFloor()
        && Move.CurrentFloor.HitResult.GetComponent() == TideLampDeck.Get()
        && FMath::Abs(Move.CurrentFloor.HitResult.ImpactPoint.Z - DeckTopZ) <= 4.0;
}

bool ARiverlightLiveCourtyard::TryTideLampCalibration(ARiverlightDojoFighter& Fighter,
    ARiverlightEquipmentDrill* Journal, FString& Message)
{
    const FVector Position = Fighter.GetActorLocation();
    if (!IsDesktopPilot(Fighter) || !IsAcademyClinchShovePractice(Fighter) || !HasTideLampDeckSupport(Fighter)
        || FMath::Abs(Position.X - CalibrationPad.X) > 12.0 || FMath::Abs(Position.Y - CalibrationPad.Y) > 25.0)
    {
        return false;
    }

    if (bTideLampCalibrated)
    {
        Message = TEXT("Calibration already filed. Take the south steps.");
    }
    else if (TideLampState != ETideLampState::Restored)
    {
        Message = TEXT("Restore the lamp at the ground pedestal first.");
    }
    else if (TideLampMantlePilot.Get() != &Fighter)
    {
        Message = TEXT("Climb and mantle the north face to earn calibration.");
    }
    else if (!Fighter.AllowsMovement() || Fighter.IsClinchBusy())
    {
        Message = TEXT("Regain your footing, then calibrate.");
    }
    else if (Journal && Journal->RecordTideLampCalibration())
    {
        RefreshTideLampCalibration(true);
        TideLampMantlePilot.Reset();
        Message = TEXT("Calibration filed. Take the south steps.");
    }
    else
    {
        Message = TEXT("Journal write failed. Press E / D-pad Right to retry.");
    }
    return true;
}

FString ARiverlightLiveCourtyard::GetTideLampClimbHint(const ARiverlightDojoFighter& Fighter) const
{
    const FVector P = Fighter.GetActorLocation();
    if (!TideLampDeck.IsValid() || !IsDesktopPilot(Fighter) || !IsAcademyClinchShovePractice(Fighter)
        || FMath::Abs(P.X - ClimbLaneX) > 64.0 || P.Y < 419.0 || P.Y > 1110.0
        || IsTideLampEncounter(Fighter))
    {
        return FString();
    }
    if (HasTideLampDeckSupport(Fighter))
    {
        if (bTideLampCalibrated)
        {
            return TEXT("Calibration filed   |   Walk down the south steps");
        }
        if (TideLampState != ETideLampState::Restored)
        {
            return TEXT("Restore the lamp at ground level   |   South steps down");
        }
        return TideLampMantlePilot.Get() == &Fighter
            ? TEXT("At the marked pad: E / D-pad Right   |   South steps down")
            : TEXT("North-face mantle required   |   South steps down");
    }
    if (P.Y < 646.0)
    {
        return TEXT("South steps   |   Follow the blue tread strips to the annex");
    }
    if (P.Y >= 979.0)
    {
        return TEXT("Move south between the strips   |   Tap Space / A / Cross to vault");
    }
    return TEXT("Hold jump into the deck   |   On the ledge, release and tap jump");
}
