#include "RiverlightCircleSpar.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "RiverlightDojoFighter.h"
#include "RiverlightDojoWardrobe.h"
#include "RiverlightVRoidAppearance.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightCircleSpar, Log, All);

namespace
{
const FVector FrontHome(95.0, 0.0, 98.0);
const FVector SideHome(-280.0, 240.0, 98.0);
const FVector JammerHome(318.0, -310.0, 98.0);
const FRotator FrontFacing(0.0, 180.0, 0.0);
const FRotator SideFacing(0.0, -122.0, 0.0);
const FRotator JammerFacing(0.0, 157.5, 0.0);
constexpr int32 ShelterFrontHealth = 24;
constexpr int32 ShelterFlankHealth = 24;
constexpr int32 ShelterJammerHealth = 32;
constexpr float PressureWarmupSeconds = 0.65f;
constexpr double BetweenTurnsSeconds = 0.36;
constexpr double PursuitLimitSeconds = 4.0;
constexpr double FocusMarkerHeight = 111.0;
constexpr double PressureMarkerHeight = 136.0;

bool IsStriking(const ARiverlightDojoFighter& Rival)
{
    return FCString::Strcmp(Rival.GetSparringPhase(), TEXT("striking")) == 0;
}

bool IsInsideCourt(const FVector& Location)
{
    return FMath::Abs(Location.X) <= 680.0 && FMath::Abs(Location.Y) <= 760.0;
}

void PaintMarker(UStaticMeshComponent& Marker, const TCHAR* Color)
{
    if (UMaterialInstanceDynamic* Material = Marker.CreateDynamicMaterialInstance(0))
    {
        Material->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FColor::FromHex(Color)));
        Material->SetScalarParameterValue(TEXT("Roughness"), 0.6f);
    }
}
}

ARiverlightCircleSpar::ARiverlightCircleSpar()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("CircleSparRoot")));

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Engine/BasicShapes/Cone.Cone"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Paint(
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

    FocusMarker = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SelectedDiamond"));
    FocusMarker->SetStaticMesh(Cube.Object);
    FocusMarker->SetRelativeScale3D(FVector(0.14));
    FocusMarker->SetRelativeRotation(FRotator(30.0, 25.0, 37.0));

    PressureMarker = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PressurePointer"));
    PressureMarker->SetStaticMesh(Cone.Object);
    PressureMarker->SetRelativeScale3D(FVector(0.23, 0.23, 0.24));
    PressureMarker->SetRelativeRotation(FRotator(180.0, 0.0, 0.0));

    for (UStaticMeshComponent* Marker : {FocusMarker.Get(), PressureMarker.Get()})
    {
        Marker->SetupAttachment(GetRootComponent());
        Marker->SetMaterial(0, Paint.Object);
        Marker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Marker->SetGenerateOverlapEvents(false);
        Marker->SetCastShadow(false);
        Marker->SetVisibility(false);
    }
}

bool ARiverlightCircleSpar::Bind(ARiverlightDojoFighter& Player, ARiverlightDojoFighter& Front,
    bool bUseNamedRoster, bool bUseShelterRoute)
{
    if (!GetWorld() || GetNetMode() != NM_Standalone)
    {
        return false;
    }
    if (Student.Get() == &Player && FrontRival.Get() == &Front && SideRival.IsValid())
    {
        return bShelterRoute == bUseShelterRoute && (!bShelterRoute || JammerRival.IsValid());
    }
    if ((bShelterRoute || bUseShelterRoute) && (Student.IsValid() || FrontRival.IsValid() || SideRival.IsValid()))
    {
        return false;
    }
    if (!SideRival.IsValid())
    {
        FActorSpawnParameters Spawn;
        Spawn.Owner = this;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
        SideRival = GetWorld()->SpawnActor<ARiverlightDojoFighter>(SideHome, SideFacing, Spawn);
        if (!SideRival.IsValid())
        {
            UE_LOG(LogRiverlightCircleSpar, Warning, TEXT("[RiverlightCircleSpar] event=unavailable reason=side_spawn_blocked"));
            return false;
        }
        if (bUseShelterRoute)
        {
            JammerRival = GetWorld()->SpawnActor<ARiverlightDojoFighter>(JammerHome, JammerFacing, Spawn);
            if (!JammerRival.IsValid())
            {
                SideRival->Destroy();
                SideRival.Reset();
                UE_LOG(LogRiverlightCircleSpar, Warning, TEXT("[RiverlightCircleSpar] event=unavailable reason=jammer_spawn_blocked"));
                return false;
            }
            JammerRival->GetCharacterMovement()->bRunPhysicsWithNoController = true;
        }
        SideRival->GetCharacterMovement()->bRunPhysicsWithNoController = true;
        PaintMarker(*FocusMarker, TEXT("63F4E2"));
        PaintMarker(*PressureMarker, TEXT("FFAC49"));
    }

    Student = &Player;
    FrontRival = &Front;
    bShelterRoute = bUseShelterRoute;
    Player.SetGroundSparId(FName(TEXT("student")));
    Front.SetGroundSparId(FName(TEXT("front")));
    SideRival->SetGroundSparId(bShelterRoute ? FName(TEXT("flank")) : FName(TEXT("side")));
    Front.SetOpponent(&Player, true);
    SideRival->SetOpponent(&Player, true);
    DressRiverlightDojoFighter(*SideRival, ERiverlightDojoUniform::Rival);
    if (bShelterRoute)
    {
        JammerRival->SetGroundSparId(FName(TEXT("jammer")));
        JammerRival->SetOpponent(&Player, true);
        DressRiverlightDojoFighter(*JammerRival, ERiverlightDojoUniform::Rival);
    }
    bNamedRoster = bUseNamedRoster && !bShelterRoute;
    if (bNamedRoster)
    {
        URiverlightVRoidAppearance::AttachTo(Front, ERiverlightVRoidCharacter::AnyaSedge);
        URiverlightVRoidAppearance::AttachTo(*SideRival, ERiverlightVRoidCharacter::NeriPike);
        SideRival->EnableCompactStudentStyle();
        UE_LOG(LogRiverlightCircleSpar, Display, TEXT("[RiverlightAcademyRoster] event=ready student_id=%u front_id=%u side_id=%u"),
            Player.GetUniqueID(), Front.GetUniqueID(), SideRival->GetUniqueID());
    }
    Reset();
    SetActorTickEnabled(true);
    if (bShelterRoute)
    {
        UE_LOG(LogRiverlightCircleSpar, Display, TEXT("[RiverlightCircleSpar] event=shelter_ready front_id=%u flank_id=%u jammer_id=%u jammer_home=%s"),
            Front.GetUniqueID(), SideRival->GetUniqueID(), JammerRival->GetUniqueID(), *JammerHome.ToCompactString());
    }
    UE_LOG(LogRiverlightCircleSpar, Display,
        TEXT("[RiverlightCircleSpar] event=ready selected=front student=%s front=%s side=%s"),
        *Player.GetActorLocation().ToCompactString(), *Front.GetActorLocation().ToCompactString(),
        *SideRival->GetActorLocation().ToCompactString());
    return true;
}

void ARiverlightCircleSpar::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (EndPlayReason == EEndPlayReason::Destroyed)
    {
        if (ARiverlightDojoFighter* Jammer = JammerRival.Get())
        {
            Jammer->Destroy();
        }
        if (ARiverlightDojoFighter* Side = SideRival.Get())
        {
            Side->Destroy();
        }
        if (ARiverlightDojoFighter* Front = FrontRival.Get())
        {
            Front->SetGroundSparRivalPressure(false, 0.0f);
            if (bShelterRoute)
            {
                Front->SetGroundSparPracticeHealth(100);
            }
            Front->SetGroundSparId(NAME_None);
            if (ARiverlightDojoFighter* Player = Student.Get())
            {
                Player->SetOpponent(Front, false);
                Player->SetGroundSparId(NAME_None);
            }
        }
    }
    Super::EndPlay(EndPlayReason);
}

ARiverlightDojoFighter* ARiverlightCircleSpar::OtherThan(const ARiverlightDojoFighter* Rival) const
{
    return Rival == FrontRival.Get() ? SideRival.Get() : FrontRival.Get();
}

ARiverlightDojoFighter* ARiverlightCircleSpar::GetSelectedRival() const
{
    ARiverlightDojoFighter* Selected = SelectedRival.Get();
    return bShelterRoute && Selected && Selected->GetHealth() <= 0 ? nullptr : Selected;
}

ARiverlightDojoFighter* ARiverlightCircleSpar::GetOtherRival() const
{
    return bShelterRoute ? FindShelterRival(SelectedRival.Get(), false) : OtherThan(SelectedRival.Get());
}

ARiverlightDojoFighter* ARiverlightCircleSpar::FindShelterRival(const ARiverlightDojoFighter* Pivot, bool bIncludePivot) const
{
    ARiverlightDojoFighter* Rivals[] = {FrontRival.Get(), SideRival.Get(), JammerRival.Get()};
    constexpr int32 Count = UE_ARRAY_COUNT(Rivals);
    int32 Start = 0;
    if (Pivot)
    {
        for (int32 Index = 0; Index < Count; ++Index)
        {
            if (Rivals[Index] == Pivot)
            {
                Start = bIncludePivot ? Index : Index + 1;
                break;
            }
        }
    }
    for (int32 Offset = 0; Offset < Count; ++Offset)
    {
        ARiverlightDojoFighter* Rival = Rivals[(Start + Offset) % Count];
        if (Rival && (bIncludePivot || Rival != Pivot) && Rival->IsGroundSparTargetAvailable())
        {
            return Rival;
        }
    }
    return nullptr;
}

bool ARiverlightCircleSpar::HasShelterStrike(const ARiverlightDojoFighter* Except) const
{
    for (const ARiverlightDojoFighter* Rival : {FrontRival.Get(), SideRival.Get(), JammerRival.Get()})
    {
        if (Rival && Rival != Except && IsStriking(*Rival))
        {
            return true;
        }
    }
    return false;
}

const TCHAR* ARiverlightCircleSpar::GetRivalName(const ARiverlightDojoFighter& Fighter) const
{
    const bool bFront = &Fighter == FrontRival.Get();
    if (bShelterRoute)
    {
        if (&Fighter == JammerRival.Get())
        {
            return TEXT("Route Jammer");
        }
        return bFront ? TEXT("Front Construct") : TEXT("Flank Construct");
    }
    if (bNamedRoster)
    {
        return bFront ? TEXT("Anya Sedge") : TEXT("Neri Pike");
    }
    return bFront ? TEXT("Rival 1") : TEXT("Rival 2");
}

void ARiverlightCircleSpar::SetMarker(UStaticMeshComponent& Marker, ARiverlightDojoFighter* Rival, double Height)
{
    Marker.SetVisibility(Rival != nullptr);
    if (Rival)
    {
        Marker.AttachToComponent(Rival->GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);
        Marker.SetRelativeLocation(FVector(0.0, 0.0, Height));
    }
    else
    {
        Marker.AttachToComponent(GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);
    }
}

void ARiverlightCircleSpar::Select(ARiverlightDojoFighter& Rival)
{
    SelectedRival = &Rival;
    SetMarker(*FocusMarker, &Rival, FocusMarkerHeight);
}

void ARiverlightCircleSpar::SwitchTarget()
{
    ARiverlightDojoFighter* Player = Student.Get();
    ARiverlightDojoFighter* Next = GetOtherRival();
    if (!Player || !Next)
    {
        return;
    }
    if (!Player->TrySetGroundSparTarget(*Next))
    {
        if (bShelterRoute && bPressureActive && !GetSelectedRival())
        {
            ShelterTargetQueueUntil = GetWorld()->GetTimeSeconds() + 0.55;
            UE_LOG(LogRiverlightCircleSpar, Display, TEXT("[RiverlightCircleSpar] event=target_buffered candidate=%s"),
                *Next->GetGroundSparId().ToString());
        }
        UE_LOG(LogRiverlightCircleSpar, Display, TEXT("[RiverlightCircleSpar] event=target_rejected candidate=%s phase=%s"),
            *Next->GetGroundSparId().ToString(), Player->GetSparringPhase());
        return;
    }

    Select(*Next);
    ShelterTargetQueueUntil = 0.0;
    const FVector Offset = Next->GetActorLocation() - Player->GetActorLocation();
    const double Bearing = Offset.Rotation().Yaw;
    UE_LOG(LogRiverlightCircleSpar, Display,
        TEXT("[RiverlightCircleSpar] event=target selected=%s bearing_deg=%.1f turn_deg=%.1f distance_cm=%.1f"),
        *Next->GetGroundSparId().ToString(), Bearing,
        FMath::FindDeltaAngleDegrees(Player->GetActorRotation().Yaw, Bearing), Offset.Size2D());
}

void ARiverlightCircleSpar::Reset()
{
    ARiverlightDojoFighter* Player = Student.Get();
    ARiverlightDojoFighter* Front = FrontRival.Get();
    ARiverlightDojoFighter* Side = SideRival.Get();
    if (!Player || !Front || !Side)
    {
        return;
    }

    bPressureActive = false;
    ShelterTargetQueueUntil = 0.0;
    FinishTurn(GetWorld()->GetTimeSeconds(), TEXT("reset"));
    Front->SetGroundSparRivalPressure(false, 0.0f);
    if (bShelterRoute)
    {
        ResetShelterOpponents();
    }
    else
    {
        // ResetDrill uses the fighter's neutral mesh offset from BeginPlay.
        bSideResetPending = !Side->HasActorBegunPlay();
        if (!bSideResetPending)
        {
            Side->ResetDrill(SideHome, SideFacing);
        }
        Side->SetGroundSparRivalPressure(false, 0.0f);
    }
    Player->SetOpponent(Front, false);
    Select(*Front);
    NextPressureRival = Front;
    Turn = 0;
    UE_LOG(LogRiverlightCircleSpar, Display,
        TEXT("[RiverlightCircleSpar] event=reset selected=front pressure=0 student_hp=%d front_hp=%d side_hp=%d"),
        Player->GetHealth(), Front->GetHealth(), Side->GetHealth());
    if (const ARiverlightDojoFighter* Jammer = JammerRival.Get(); bShelterRoute && Jammer)
    {
        UE_LOG(LogRiverlightCircleSpar, Display,
            TEXT("[RiverlightCircleSpar] event=shelter_reset front_hp=%d flank_hp=%d jammer_hp=%d ")
            TEXT("front_id=%u flank_id=%u jammer_id=%u pressure=0 pending_home_reset=%d"),
            Front->GetHealth(), Side->GetHealth(), Jammer->GetHealth(), Front->GetUniqueID(), Side->GetUniqueID(),
            Jammer->GetUniqueID(), bShelterResetPending);
    }
}

void ARiverlightCircleSpar::ResetShelterOpponents()
{
    ARiverlightDojoFighter* Front = FrontRival.Get();
    ARiverlightDojoFighter* Flank = SideRival.Get();
    ARiverlightDojoFighter* Jammer = JammerRival.Get();
    if (!Front || !Flank || !Jammer)
    {
        bShelterResetPending = false;
        return;
    }

    bShelterResetPending = !Front->HasActorBegunPlay() || !Flank->HasActorBegunPlay() || !Jammer->HasActorBegunPlay();
    if (!bShelterResetPending)
    {
        Front->ResetDrill(FrontHome, FrontFacing);
        Flank->ResetDrill(SideHome, SideFacing);
        Jammer->ResetDrill(JammerHome, JammerFacing);
    }
    Front->SetGroundSparPracticeHealth(ShelterFrontHealth);
    Flank->SetGroundSparPracticeHealth(ShelterFlankHealth);
    Jammer->SetGroundSparPracticeHealth(ShelterJammerHealth);
    Flank->SetGroundSparRivalPressure(false, 0.0f);
    Jammer->SetGroundSparRivalPressure(false, 0.0f);
}

void ARiverlightCircleSpar::TogglePressure()
{
    if (!Student.IsValid() || !FrontRival.IsValid() || !SideRival.IsValid())
    {
        return;
    }
    SetPressureActive(!bPressureActive);
}

void ARiverlightCircleSpar::SetPressureActive(bool bEnabled)
{
    if (bPressureActive == bEnabled || !GetWorld()
        || (bEnabled && (!Student.IsValid() || !FrontRival.IsValid() || !SideRival.IsValid()
            || (bShelterRoute && (!JammerRival.IsValid() || bShelterResetPending)))))
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    bPressureActive = bEnabled;
    if (bPressureActive)
    {
        NextPressureRival = bShelterRoute ? FrontRival : SelectedRival;
        NextTurnAt = FMath::Max(Now, NextTurnAt);
    }
    else
    {
        ShelterTargetQueueUntil = 0.0;
        FinishTurn(Now, TEXT("pressure_off"));
    }
    UE_LOG(LogRiverlightCircleSpar, Display, TEXT("[RiverlightCircleSpar] event=pressure enabled=%d"), bPressureActive);
}

void ARiverlightCircleSpar::BeginTurn(ARiverlightDojoFighter& Rival, double Now)
{
    PressureRival = &Rival;
    TurnStartedAt = Now;
    TurnOrigin = Rival.GetActorLocation();
    InitialAttackId = Rival.GetGroundSparAttackId();
    bAttackObserved = false;
    ++Turn;
    SetMarker(*PressureMarker, &Rival, PressureMarkerHeight);
    Rival.SetGroundSparRivalPressure(true, PressureWarmupSeconds);
    const FVector Offset = Rival.GetActorLocation() - Student->GetActorLocation();
    UE_LOG(LogRiverlightCircleSpar, Display,
        TEXT("[RiverlightCircleSpar] event=cue rival=%s turn=%u bearing_deg=%.1f distance_cm=%.1f warmup_ms=%.0f"),
        *Rival.GetGroundSparId().ToString(), Turn, Offset.Rotation().Yaw, Offset.Size2D(), PressureWarmupSeconds * 1000.0);
}

void ARiverlightCircleSpar::FinishTurn(double Now, const TCHAR* Reason)
{
    if (ARiverlightDojoFighter* Rival = PressureRival.Get())
    {
        Rival->SetGroundSparRivalPressure(false, 0.0f);
        NextPressureRival = bShelterRoute ? FindShelterRival(Rival, false) : OtherThan(Rival);
        UE_LOG(LogRiverlightCircleSpar, Display,
            TEXT("[RiverlightCircleSpar] event=turn_end rival=%s turn=%u attack=%d reason=%s"),
            *Rival->GetGroundSparId().ToString(), Turn, bAttackObserved, Reason);
    }
    PressureRival.Reset();
    SetMarker(*PressureMarker, nullptr, PressureMarkerHeight);
    NextTurnAt = Now + BetweenTurnsSeconds;
}

void ARiverlightCircleSpar::MoveStandby(ARiverlightDojoFighter& Rival, const FVector& Home) const
{
    const FVector HomeOffset = Home - Rival.GetActorLocation();
    if (HomeOffset.SizeSquared2D() > FMath::Square(78.0) && Rival.AllowsMovement()
        && Rival.GetCharacterMovement()->IsMovingOnGround())
    {
        Rival.AddMovementInput(HomeOffset.GetSafeNormal2D(), 0.34f);
    }
}

void ARiverlightCircleSpar::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    ARiverlightDojoFighter* Player = Student.Get();
    ARiverlightDojoFighter* Front = FrontRival.Get();
    ARiverlightDojoFighter* Side = SideRival.Get();
    ARiverlightDojoFighter* Jammer = JammerRival.Get();
    if (bSideResetPending && Side && Side->HasActorBegunPlay())
    {
        Side->ResetDrill(SideHome, SideFacing);
        bSideResetPending = false;
    }
    if (bShelterRoute)
    {
        if (bShelterResetPending)
        {
            ResetShelterOpponents();
        }
        if (!Player || !Front || !Side || !Jammer)
        {
            SetPressureActive(false);
            return;
        }
        if (!GetSelectedRival() && FocusMarker->GetAttachParent() != GetRootComponent())
        {
            SetMarker(*FocusMarker, nullptr, FocusMarkerHeight);
        }
    }
    if (!Player || !Front || !Side || !bPressureActive)
    {
        return;
    }

    const double Now = GetWorld()->GetTimeSeconds();
    if (ShelterTargetQueueUntil > 0.0)
    {
        if (Now >= ShelterTargetQueueUntil)
        {
            ShelterTargetQueueUntil = 0.0;
        }
        else if (Player->IsCounterReady())
        {
            ShelterTargetQueueUntil = 0.0;
            SwitchTarget();
        }
    }
    if (Player->GetHealth() <= 0 || !IsInsideCourt(Player->GetActorLocation()))
    {
        if (PressureRival.IsValid())
        {
            FinishTurn(Now, Player->GetHealth() <= 0 ? TEXT("student_down") : TEXT("outside_court"));
        }
        return;
    }

    ARiverlightDojoFighter* Active = PressureRival.Get();
    if (Active)
    {
        if (!bAttackObserved && Active->GetGroundSparAttackId() != InitialAttackId)
        {
            bAttackObserved = true;
            Active->SetGroundSparRivalPressure(false, 0.0f);
            UE_LOG(LogRiverlightCircleSpar, Display,
                TEXT("[RiverlightCircleSpar] event=attack rival=%s turn=%u cue_ms=%.0f travel_cm=%.1f other_striking=%d"),
                *Active->GetGroundSparId().ToString(), Turn, (Now - TurnStartedAt) * 1000.0,
                FVector::Dist2D(TurnOrigin, Active->GetActorLocation()),
                bShelterRoute ? HasShelterStrike(Active) : IsStriking(*OtherThan(Active)));
        }
        if (Active->GetHealth() <= 0)
        {
            FinishTurn(Now, TEXT("rival_down"));
        }
        else if (bAttackObserved && !IsStriking(*Active))
        {
            FinishTurn(Now, TEXT("exchange_complete"));
        }
        else if (!bAttackObserved && Now - TurnStartedAt >= PursuitLimitSeconds)
        {
            FinishTurn(Now, TEXT("no_opening"));
        }
    }
    else if (Now >= NextTurnAt && !(bShelterRoute ? HasShelterStrike(nullptr) : IsStriking(*Front) || IsStriking(*Side)))
    {
        ARiverlightDojoFighter* Next = NextPressureRival.Get();
        if (bShelterRoute)
        {
            Next = FindShelterRival(Next, true);
        }
        else if (!Next || Next->GetHealth() <= 0)
        {
            Next = OtherThan(Next);
        }
        if (Next && Next->GetHealth() > 0)
        {
            BeginTurn(*Next, Now);
        }
    }

    if (PressureRival.Get() != Front)
    {
        MoveStandby(*Front, FrontHome);
    }
    if (PressureRival.Get() != Side)
    {
        MoveStandby(*Side, SideHome);
    }
    if (Jammer && PressureRival.Get() != Jammer)
    {
        MoveStandby(*Jammer, JammerHome);
    }
}
