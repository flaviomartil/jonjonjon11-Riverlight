#include "RiverlightTidegate.h"

#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "RiverlightEquipmentDrill.h"
#include "RiverlightTidegateScene.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightTidegate, Log, All);

namespace
{
    const FVector ControlPoint(145.0, -315.0, 0.0);
    constexpr double ReachCm = 200.0;
    constexpr double LowHeadM = 0.30;
    constexpr double HighHeadM = 0.90;
    constexpr double DensityKgM3 = 1000.0;
    constexpr double GravityMS2 = 9.81;
    constexpr double GateWidthM = 1.60;
    constexpr double OriginalCapacityN = 2200.0;
    constexpr double BracedCapacityN = 8200.0;
    constexpr double BasinAreaM2 = 4.8;
    constexpr double EffectiveOpeningM2 = 0.38;
    constexpr double FillSeconds = 0.70;
    constexpr double HoldSeconds = 0.90;
    constexpr double DrainSeconds = 0.65;
    constexpr double SettlingTimeoutSeconds = 6.0;
    constexpr double SpillStopHeadM = 0.025;
    constexpr double SpillSampleSeconds = 0.20;
}

ARiverlightTidegate::ARiverlightTidegate()
{
    USceneComponent* Base = CreateDefaultSubobject<USceneComponent>(TEXT("TidegateOrigin"));
    SetRootComponent(Base);
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
}

void ARiverlightTidegate::BeginPlay()
{
    Super::BeginPlay();
    if (!HasAuthority() || (GetNetMode() != NM_Standalone && !(bSharedHarbor && GetNetMode() == NM_ListenServer)))
    {
        return;
    }

    FActorSpawnParameters Params;
    Params.Owner = this;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Scene = GetWorld()->SpawnActor<ARiverlightTidegateScene>(GetActorLocation(), GetActorRotation(), Params);
    if (!Scene)
    {
        SetStage(EStage::Fault);
        LogEvent(TEXT("fault"), TEXT("reason=scene_spawn"));
        return;
    }

    Scene->RestoreGate(false);
    PublishWater();
    if (!Scene->HasIntactGate(false))
    {
        SetStage(EStage::Fault);
        LogEvent(TEXT("fault"), TEXT("reason=original_panel"));
        return;
    }
    LogEvent(TEXT("ready"), FString::Printf(TEXT("width_m=%.2f area_m2=%.2f rho_kg_m3=%.1f gravity_m_s2=%.2f opening_m2=%.2f reach_cm=%.1f"),
        GateWidthM, BasinAreaM2, DensityKgM3, GravityMS2, EffectiveOpeningM2, ReachCm));
    if (bSharedHarbor)
    {
        if (!Scene->BuildInspectionWalk(true))
        {
            SetStage(EStage::Fault);
            return;
        }
        if (bRestoreSharedProof)
        {
            Scene->RestoreGate(true);
            if (!Scene->HasIntactGate(true))
            {
                SetStage(EStage::Fault);
                return;
            }
            bBraced = bHighPreset = bLowHeld = true;
            SetStage(EStage::Complete);
            Scene->SetInspectionWalkOpen(true);
        }
        return;
    }
    InitializeInspectionWalk();
}

void ARiverlightTidegate::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (EndPlayReason == EEndPlayReason::Destroyed && IsValid(Scene))
    {
        Scene->Destroy();
    }
    Super::EndPlay(EndPlayReason);
}

bool ARiverlightTidegate::IsAtControls(const ACharacter& Visitor) const
{
    return IsValid(Scene) && IsGroundedAtControls(Visitor, GetActorTransform());
}

bool ARiverlightTidegate::IsGroundedAtControls(const ACharacter& Visitor, const FTransform& Workshop)
{
    const UCharacterMovementComponent* Movement = Visitor.GetCharacterMovement();
    const FVector Center = Workshop.TransformPosition(ControlPoint);
    return Movement && Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor()
        && FMath::Abs(Movement->CurrentFloor.HitResult.ImpactPoint.Z - Center.Z) <= 16.0
        && FVector::DistSquared2D(Center, Visitor.GetActorLocation()) <= FMath::Square(ReachCm);
}

FString ARiverlightTidegate::Interact(ACharacter& Visitor)
{
    if (!HasAuthority() || !IsAtControls(Visitor))
    {
        LogInput(Visitor, TEXT("e"), false, TEXT("out_of_range"));
        return TEXT("Stand beside the tidegate controls.");
    }

    switch (Stage)
    {
    case EStage::Ready:
        if (!Scene->HasIntactGate(bBraced))
        {
            LogInput(Visitor, TEXT("e"), false, TEXT("panel_missing"));
            SetStage(EStage::Fault);
            LogEvent(TEXT("fault"), TEXT("reason=panel_missing"));
            return TEXT("The gate panel needs a workshop reset.");
        }
        if (bHighPreset && !bLowHeld)
        {
            LogInput(Visitor, TEXT("e"), false, TEXT("need_low_first"));
            return TEXT("Test the original panel at the low level first.");
        }
        LogInput(Visitor, TEXT("e"), true, TEXT("test"));
        BeginTest();
        return FString();
    case EStage::RepairReady:
        if (UpstreamM > UE_SMALL_NUMBER || DownstreamM > UE_SMALL_NUMBER || !Scene->HasDebrisSettled())
        {
            LogInput(Visitor, TEXT("e"), false, TEXT("await_dry_settled"));
            return TEXT("Wait for dry basins and settled pieces.");
        }
        LogInput(Visitor, TEXT("e"), true, TEXT("repair"));
        Scene->RestoreGate(true);
        if (!Scene->HasIntactGate(true))
        {
            SetStage(EStage::Fault);
            LogEvent(TEXT("fault"), TEXT("reason=brace_install"));
            return TEXT("The brace could not be installed. Press R to reset.");
        }
        bBraced = true;
        bHighPreset = true;
        SetStage(EStage::Ready);
        LogEvent(TEXT("repair"), TEXT("debris_settled=1"));
        return FString();
    case EStage::SaveReady:
        LogInput(Visitor, TEXT("e"), true, TEXT("retry_record"));
        SaveProof();
        return Stage == EStage::Complete ? TEXT("Tidegate lesson recorded.") : TEXT("Journal unavailable. Press E to retry.");
    case EStage::Complete:
        LogInput(Visitor, TEXT("e"), false, TEXT("complete"));
        return TEXT("Proof complete. Press R to reset the workshop.");
    case EStage::Fault:
        LogInput(Visitor, TEXT("e"), false, TEXT("fault"));
        return TEXT("Press R to reset the workshop.");
    default:
        LogInput(Visitor, TEXT("e"), false, TEXT("busy"));
        return TEXT("Wait for the test to finish.");
    }
}

FString ARiverlightTidegate::ToggleDepth(ACharacter& Visitor)
{
    if (!HasAuthority() || !IsAtControls(Visitor))
    {
        LogInput(Visitor, TEXT("q"), false, TEXT("out_of_range"));
        return TEXT("Stand beside the tidegate controls.");
    }
    if (Stage != EStage::Ready || bBraced)
    {
        LogInput(Visitor, TEXT("q"), false, bBraced ? TEXT("proof_requires_high") : TEXT("stage_locked"));
        return bBraced ? TEXT("Use the same high level for the braced proof.") : TEXT("The preset is locked during this step.");
    }

    LogInput(Visitor, TEXT("q"), true, TEXT("select"));
    bHighPreset = !bHighPreset;
    ++SharedRevision;
    LogEvent(TEXT("preset"));
    return FString();
}

bool ARiverlightTidegate::ResetAtControls(ACharacter& Visitor)
{
    if (bSharedHarbor || !HasAuthority() || !IsAtControls(Visitor))
    {
        return false;
    }

    LogInput(Visitor, TEXT("r"), true, TEXT("reset"));
    ++Trial;
    Run = 0;
    bHighPreset = bBraced = bLowHeld = false;
    UpstreamM = DownstreamM = FlowM3S = 0.0;
    SpillInitialM3 = SpilledM3 = DrainedM3 = ConservationErrorM3 = 0.0;
    Scene->RestoreGate(false);
    const bool bOriginalRestored = Scene->HasIntactGate(false);
    if (bHarborIncident)
    {
        Scene->SetInspectionWalkOpen(false);
    }
    SetStage(bOriginalRestored ? EStage::Ready : EStage::Fault);
    PublishWater();
    if (!bOriginalRestored)
    {
        LogEvent(TEXT("fault"), TEXT("reason=original_panel"));
        return true;
    }
    LogEvent(TEXT("reset"), FString::Printf(TEXT("filed=%d"), Journal && Journal->HasTidegateLesson()));
    return true;
}

void ARiverlightTidegate::SetJournal(ARiverlightEquipmentDrill* InJournal)
{
    Journal = InJournal;
}

void ARiverlightTidegate::EnableHarborIncident()
{
    if (!bHarborIncident)
    {
        bHarborIncident = true;
        InitializeInspectionWalk();
    }
}

void ARiverlightTidegate::InitializeInspectionWalk()
{
    if (!bHarborIncident || !IsValid(Scene) || !Journal || !Scene->BuildInspectionWalk())
    {
        return;
    }
    if (Journal->HasTidegateLesson())
    {
        Scene->RestoreGate(true);
        if (Scene->HasIntactGate(true))
        {
            bBraced = bHighPreset = true;
            SetStage(EStage::Complete);
            Scene->SetInspectionWalkOpen(true);
            LogEvent(TEXT("inspection_restored"), FString::Printf(TEXT("slot=%s"), *URiverlightAcademyRecord::GetSlotName()));
            return;
        }
        SetStage(EStage::Fault);
    }
    Scene->SetInspectionWalkOpen(false);
}

void ARiverlightTidegate::BeginTest()
{
    ++Run;
    FlowM3S = 0.0;
    SpillInitialM3 = SpilledM3 = DrainedM3 = ConservationErrorM3 = 0.0;
    SetStage(EStage::Filling);
    LogEvent(TEXT("fill_start"));
}

void ARiverlightTidegate::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!IsValid(Scene))
    {
        SetStage(EStage::Fault);
        LogEvent(TEXT("fault"), TEXT("reason=scene_lost"));
        return;
    }
    StageAge += DeltaSeconds;

    switch (Stage)
    {
    case EStage::Filling:
        UpstreamM = FMath::Lerp(StageStartUpstreamM, SelectedDepthM(), FMath::Min(1.0, StageAge / FillSeconds));
        PublishWater();
        if (StageAge >= FillSeconds)
        {
            ReachTestLevel();
        }
        break;
    case EStage::Holding:
        if (StageAge >= HoldSeconds)
        {
            FinishHold();
        }
        break;
    case EStage::Spilling:
        UpdateSpill();
        break;
    case EStage::Draining:
        UpdateDrain();
        break;
    case EStage::Settling:
        if (Scene->HasDebrisSettled())
        {
            SetStage(EStage::RepairReady);
            LogEvent(TEXT("repair_ready"), TEXT("debris_settled=1"));
        }
        else if (StageAge >= SettlingTimeoutSeconds)
        {
            SetStage(EStage::Fault);
            LogEvent(TEXT("fault"), TEXT("reason=unsettled_debris"));
        }
        break;
    default:
        break;
    }
}

void ARiverlightTidegate::ReachTestLevel()
{
    LogEvent(TEXT("load"));
    if (LoadN() <= CapacityN())
    {
        SetStage(EStage::Holding);
        return;
    }

    if (!Scene->BreakGate())
    {
        SetStage(EStage::Fault);
        LogEvent(TEXT("fault"), TEXT("reason=gate_release"));
        return;
    }

    SpillInitialM3 = (UpstreamM + DownstreamM) * BasinAreaM2;
    SpilledM3 = DrainedM3 = ConservationErrorM3 = 0.0;
    NextSpillSample = SpillSampleSeconds;
    FlowM3S = EffectiveOpeningM2 * FMath::Sqrt(2.0 * GravityMS2 * (UpstreamM - DownstreamM));
    SetStage(EStage::Spilling);
    PublishWater();
    LogEvent(TEXT("break"), TEXT("scene_release=1"));
    LogEvent(TEXT("spill_start"));
}

void ARiverlightTidegate::FinishHold()
{
    if (!Scene->HasIntactGate(bBraced))
    {
        SetStage(EStage::Fault);
        LogEvent(TEXT("fault"), TEXT("reason=panel_missing_during_hold"));
        return;
    }
    const double Held = StageAge;
    if (!bBraced)
    {
        bLowHeld = true;
        LogEvent(TEXT("low_hold"), FString::Printf(TEXT("held_s=%.4f"), Held));
        SetStage(EStage::Ready);
        return;
    }

    LogEvent(TEXT("high_hold"), FString::Printf(TEXT("held_s=%.4f"), Held));
    SaveProof();
}

void ARiverlightTidegate::UpdateSpill()
{
    // For equal basin areas, the square root of the head difference declines linearly during discharge.
    const double InitialHead = StageStartUpstreamM - StageStartDownstreamM;
    const double HeadRate = EffectiveOpeningM2 * FMath::Sqrt(2.0 * GravityMS2) / BasinAreaM2;
    const double RootHead = FMath::Max(FMath::Sqrt(SpillStopHeadM), FMath::Sqrt(InitialHead) - HeadRate * StageAge);
    const double RemainingHead = FMath::Square(RootHead);
    SpilledM3 = (InitialHead - RemainingHead) * BasinAreaM2 * 0.5;
    UpstreamM = StageStartUpstreamM - SpilledM3 / BasinAreaM2;
    DownstreamM = StageStartDownstreamM + SpilledM3 / BasinAreaM2;
    FlowM3S = EffectiveOpeningM2 * FMath::Sqrt(2.0 * GravityMS2 * RemainingHead);
    AuditSpillVolume();

    const bool bAtDrainHead = RemainingHead <= SpillStopHeadM + UE_SMALL_NUMBER;
    if (StageAge >= NextSpillSample || bAtDrainHead)
    {
        LogEvent(TEXT("spill_sample"));
        NextSpillSample += SpillSampleSeconds;
    }
    if (bAtDrainHead)
    {
        LogEvent(TEXT("spill_end"));
        FlowM3S = 0.0;
        SetStage(EStage::Draining);
    }
    PublishWater();
}

void ARiverlightTidegate::UpdateDrain()
{
    const double RemainingFraction = 1.0 - FMath::Min(1.0, StageAge / DrainSeconds);
    UpstreamM = StageStartUpstreamM * RemainingFraction;
    DownstreamM = StageStartDownstreamM * RemainingFraction;
    DrainedM3 = ((StageStartUpstreamM - UpstreamM) + (StageStartDownstreamM - DownstreamM)) * BasinAreaM2;
    AuditSpillVolume();
    PublishWater();

    if (StageAge >= DrainSeconds)
    {
        LogEvent(TEXT("drained"));
        SetStage(EStage::Settling);
    }
}

void ARiverlightTidegate::SaveProof()
{
    if (bSharedHarbor)
    {
        const bool bSaved = FileSharedProof.IsBound() && FileSharedProof.Execute();
        SetStage(bSaved ? EStage::Complete : EStage::SaveReady);
        if (bSaved)
        {
            Scene->SetInspectionWalkOpen(true);
        }
        return;
    }

    const bool bAlreadyFiled = Journal && Journal->HasTidegateLesson();
    if (!Journal || !Journal->RecordTidegateLesson())
    {
        SetStage(EStage::SaveReady);
        LogEvent(TEXT("award_failed"), TEXT("reason=journal"));
        return;
    }

    SetStage(EStage::Complete);
    LogEvent(bAlreadyFiled ? TEXT("replay_complete") : TEXT("award"),
        FString::Printf(TEXT("slot=%s"), *URiverlightAcademyRecord::GetSlotName()));
    if (bHarborIncident)
    {
        Scene->SetInspectionWalkOpen(true);
    }
}

void ARiverlightTidegate::SetStage(EStage NextStage)
{
    ++SharedRevision;
    Stage = NextStage;
    StageAge = 0.0;
    StageStartUpstreamM = UpstreamM;
    StageStartDownstreamM = DownstreamM;
    SetActorTickEnabled(Stage == EStage::Filling || Stage == EStage::Holding || Stage == EStage::Spilling
        || Stage == EStage::Draining || Stage == EStage::Settling);
}

void ARiverlightTidegate::PublishWater()
{
    Scene->SetWater(UpstreamM, DownstreamM, FlowM3S);
}

void ARiverlightTidegate::AuditSpillVolume()
{
    ConservationErrorM3 = (UpstreamM + DownstreamM) * BasinAreaM2 + DrainedM3 - SpillInitialM3;
}

double ARiverlightTidegate::SelectedDepthM() const
{
    return bHighPreset ? HighHeadM : LowHeadM;
}

double ARiverlightTidegate::LoadN() const
{
    return 0.5 * DensityKgM3 * GravityMS2 * GateWidthM * FMath::Max(0.0, FMath::Square(UpstreamM) - FMath::Square(DownstreamM));
}

double ARiverlightTidegate::CapacityN() const
{
    return bBraced ? BracedCapacityN : OriginalCapacityN;
}

const TCHAR* ARiverlightTidegate::StageLabel() const
{
    switch (Stage)
    {
    case EStage::Ready: return TEXT("ready");
    case EStage::Filling: return TEXT("filling");
    case EStage::Holding: return TEXT("holding");
    case EStage::Spilling: return TEXT("spilling");
    case EStage::Draining: return TEXT("draining");
    case EStage::Settling: return TEXT("settling");
    case EStage::RepairReady: return TEXT("repair_ready");
    case EStage::SaveReady: return TEXT("save_ready");
    case EStage::Complete: return TEXT("complete");
    default: return TEXT("fault");
    }
}

void ARiverlightTidegate::ConfigureSharedHarbor(bool bRestoreProof, TDelegate<bool()> InFileProof)
{
    check(!HasActorBegunPlay());
    bSharedHarbor = true;
    bRestoreSharedProof = bRestoreProof;
    FileSharedProof = MoveTemp(InFileProof);
}

FString ARiverlightTidegate::UseSharedHarbor(ACharacter& Visitor, int32 Seat, bool bDepth, int32 ExpectedRevision)
{
    if (!bSharedHarbor || !HasAuthority() || GetNetMode() != NM_ListenServer || !IsAtControls(Visitor))
    {
        return TEXT("Stand beside the yellow controls.");
    }
    if (ExpectedRevision != SharedRevision)
    {
        LogInput(Visitor, bDepth ? TEXT("q") : TEXT("e"), false, TEXT("stale_harbor"));
        return TEXT("The workshop changed. Check the current prompt.");
    }
    if (bDepth && (Seat != 0 || Stage != EStage::Ready || !bLowHeld || bHighPreset || bBraced))
    {
        LogInput(Visitor, TEXT("q"), false, TEXT("harbor_preset_locked"));
        return TEXT("Mooring selects high once the low test holds.");
    }
    if (!bDepth)
    {
        const bool bMooringStep = (Stage == EStage::Ready && (!bLowHeld || bHighPreset)) || Stage == EStage::SaveReady;
        const bool bBeaconStep = Stage == EStage::RepairReady;
        if (!(Seat == 0 && bMooringStep) && !(Seat == 1 && bBeaconStep))
        {
            FRiverlightHarborView View;
            ReadSharedHarbor(View);
            View.bBothFiled = true;
            LogInput(Visitor, TEXT("e"), false, TEXT("harbor_role_or_stage"));
            return View.Prompt(Seat);
        }
    }
    return bDepth ? ToggleDepth(Visitor) : Interact(Visitor);
}

void ARiverlightTidegate::ReadSharedHarbor(FRiverlightHarborView& View) const
{
    View.Revision = SharedRevision;
    View.Stage = Stage;
    View.bHighPreset = bHighPreset;
    View.bLowHeld = bLowHeld;
    View.bBraced = bBraced;
    View.bOpen = Stage == EStage::Complete;
    View.UpM = UpstreamM;
    View.DownM = DownstreamM;
    View.Flow = FlowM3S;
    if (Scene)
    {
        Scene->ReadBrokenPanels(View.BrokenPanels);
    }
}

FString FRiverlightHarborView::Prompt(int32 Seat) const
{
    using EStage = ERiverlightTidegateStage;
    if (Stage == EStage::Complete)
    {
        return TEXT("Inspection walk open. Proof filed for both seats.");
    }
    if (Stage == EStage::Fault)
    {
        return TEXT("Workshop fault. Inspection walk closed.");
    }
    if (!bBothFiled)
    {
        return TEXT("Both seats must file both flume readings with Mira.");
    }
    switch (Stage)
    {
    case EStage::Ready:
        if (bBraced)
        {
            return Seat == 0 ? TEXT("E   Run the braced high proof") : TEXT("Brace installed. Mooring runs the high proof.");
        }
        if (!bLowHeld)
        {
            return Seat == 0 ? TEXT("E   Run the low test at 0.30 m") : TEXT("Mooring runs the low test first.");
        }
        if (bHighPreset)
        {
            return Seat == 0 ? TEXT("E   Run the overload at 0.90 m") : TEXT("Mooring runs the overload.");
        }
        return Seat == 0 ? TEXT("Q   Select the high preset") : TEXT("Mooring selects the high preset.");
    case EStage::Filling: return TEXT("Filling to the selected level.");
    case EStage::Holding: return TEXT("Holding the test load.");
    case EStage::Spilling: return TEXT("Panel failed. Water is entering the catch basin.");
    case EStage::Draining: return TEXT("Draining both basins.");
    case EStage::Settling: return TEXT("Waiting for the broken panels to settle.");
    case EStage::RepairReady:
        return Seat == 1 ? TEXT("E   Install the brace") : TEXT("Basins dry and panels settled. Beacon installs the brace.");
    case EStage::SaveReady:
        return Seat == 0 ? TEXT("E   Retry filing both journals") : TEXT("Proof held. Mooring can retry the journal save.");
    default: return FString();
    }
}

FString ARiverlightTidegate::GetHint() const
{
    switch (Stage)
    {
    case EStage::Ready:
        if (bBraced)
        {
            return TEXT("E  Test the braced panel at the same high level");
        }
        if (bHighPreset)
        {
            return bLowHeld ? TEXT("E  Test the original panel at 0.90 m") : TEXT("Q  Select the low preset first");
        }
        return bLowHeld ? TEXT("Low proof held   |   Q  Select the high preset") : TEXT("E  Test the original panel at 0.30 m");
    case EStage::Filling: return TEXT("Filling to the selected head");
    case EStage::Holding: return TEXT("Holding the load for the proof");
    case EStage::Spilling: return TEXT("Gate released   |   Water is moving into the receiving basin");
    case EStage::Draining: return TEXT("Draining both basins before repair");
    case EStage::Settling: return TEXT("Waiting for the gate pieces to settle");
    case EStage::RepairReady: return TEXT("Basins dry   |   E  Install the braced panel");
    case EStage::SaveReady: return TEXT("Proof held   |   E  Retry the journal save");
    case EStage::Complete: return bHarborIncident
        ? TEXT("Inspection walk open   |   Braced panel verified")
        : TEXT("Braced panel held   |   Academy journal updated   R  Reset");
    default: return TEXT("Tidegate paused   |   R  Reset the workshop");
    }
}

FString ARiverlightTidegate::GetReadout() const
{
    if (Stage == EStage::Spilling || Stage == EStage::Draining || Stage == EStage::Settling)
    {
        return FString::Printf(TEXT("Up %.2f m   Down %.2f m   |   Flow %.2f m3/s"), UpstreamM, DownstreamM, FlowM3S);
    }
    return FString::Printf(TEXT("Set %.2f m   |   Water %.2f m   |   Load %.2f / %.2f kN"),
        SelectedDepthM(), UpstreamM, LoadN() / 1000.0, CapacityN() / 1000.0);
}

void ARiverlightTidegate::LogEvent(const TCHAR* Event, const FString& Details) const
{
    UE_LOG(LogRiverlightTidegate, Display,
        TEXT("Riverlight tidegate event=%s trial=%d run=%d state=%s braced=%d selected_m=%.3f upstream_m=%.6f downstream_m=%.6f load_n=%.3f capacity_n=%.1f flow_m3_s=%.6f spilled_m3=%.6f drained_m3=%.6f conserved_error_m3=%.9f elapsed_s=%.4f %s"),
        Event, Trial, Run, StageLabel(), bBraced, SelectedDepthM(), UpstreamM, DownstreamM, LoadN(), CapacityN(), FlowM3S,
        SpilledM3, DrainedM3, ConservationErrorM3, StageAge, *Details);
}

void ARiverlightTidegate::LogInput(const ACharacter& Visitor, const TCHAR* Action, bool bAccepted, const TCHAR* Reason) const
{
    const FVector Position = Visitor.GetActorLocation();
    const UCharacterMovementComponent* Movement = Visitor.GetCharacterMovement();
    LogEvent(TEXT("input"), FString::Printf(TEXT("action=%s accepted=%d reason=%s pawn=%s x_cm=%.2f y_cm=%.2f z_cm=%.2f grounded=%d walkable=%d floor_z_cm=%.2f distance_cm=%.2f"),
        Action, bAccepted, Reason, *Visitor.GetName(), Position.X, Position.Y, Position.Z, Movement && Movement->IsMovingOnGround(),
        Movement && Movement->CurrentFloor.IsWalkableFloor(), Movement ? Movement->CurrentFloor.HitResult.ImpactPoint.Z : 0.0,
        FVector::Dist2D(GetActorTransform().TransformPosition(ControlPoint), Position)));
}
