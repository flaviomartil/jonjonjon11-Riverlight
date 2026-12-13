#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "RiverlightKineticTraversal.generated.h"

class ARiverlightDojoFighter;
class UPrimitiveComponent;
class UAnimMontage;
enum class ERiverlightDojoStrike : uint8;
struct FRiverlightLedgePlantTargets;

// Runs through the Academy fighter's existing pre-physics input.
UCLASS()
class URiverlightKineticTraversal : public UObject
{
    GENERATED_BODY()

public:
    bool PressJump(ARiverlightDojoFighter& Fighter);
    bool IsOnWallRun() const { return Phase == EPhase::WallRun; }
    bool TryWallKickoff(ARiverlightDojoFighter& Fighter, ARiverlightDojoFighter& Receiver);
    void TickWallKickoff(ARiverlightDojoFighter& Fighter);
    void CancelWallKickoff() { WallKickoff.Reset(); }
    void CheckWallKickoffMode(const ARiverlightDojoFighter& Fighter);
    bool IsWallKickoffApproach(const ARiverlightDojoFighter& Fighter) const;
    bool HasWallKickoffFor(const ARiverlightDojoFighter& Receiver) const;
    bool IsVaulting() const { return Phase == EPhase::Vaulting; }
    bool RequestVaultStrike(ARiverlightDojoFighter& Fighter, ERiverlightDojoStrike Strike);
    void CheckVaultInterruption(ARiverlightDojoFighter& Fighter);
    void ReleaseJump() { bJumpHeld = false; }
    void ClearInput() { bJumpHeld = bMantleRequested = false; VaultStrike.Reset(); VaultReceiver.Reset(); CancelWallKickoff(); }
    void EnableLedgePlant() { bLedgePlantEnabled = true; }
    void EnableWallRunPose() { bWallRunPoseEnabled = true; }
    bool SampleLedgePlant(FRiverlightLedgePlantTargets& Targets) const;
    bool SampleWallPalm(FRiverlightLedgePlantTargets& Targets) const;
    bool GetWallRunSide(bool& bLeft) const;
    bool NeedsClimbView() const;
    bool Drive(ARiverlightDojoFighter& Fighter, const FVector& Demand, float DeltaSeconds);
    void Jumped(const ARiverlightDojoFighter& Fighter);
    bool Landed(const ARiverlightDojoFighter& Fighter, const FHitResult& Hit, FVector& CompletedMantleNormal);
    void Reset();
    bool OwnsMotion() const { return Phase != EPhase::Air; }
    bool UsedSurfaceThisJump() const { return OwnsMotion() || bUsedWallRun || bUsedClimb || bPendingMantleLanding; }
    FString Hint(const ARiverlightDojoFighter& Fighter, bool bRelay = false) const;
    FRotator GetLean(const ARiverlightDojoFighter& Fighter) const;

private:
    enum class EPhase : uint8 { Air, WallRun, WallClimb, Hanging, Mantling, Vaulting };

    void Attach(ARiverlightDojoFighter& Fighter, EPhase NewPhase, const FHitResult& Wall, const FVector& Facing);
    void Leave(ARiverlightDojoFighter& Fighter, const TCHAR* Reason, const FVector& ExitVelocity);
    bool FindWall(const ARiverlightDojoFighter& Fighter, const FVector& Direction, FName Tag, FHitResult& Hit) const;
    bool CatchLedge(ARiverlightDojoFighter& Fighter, const FHitResult& Wall);
    bool FindLedgePalms(const ARiverlightDojoFighter& Fighter, const FVector& Edge, double TopZ);
    void TraceWallPalm(const ARiverlightDojoFighter& Fighter);
    void BeginMantle(ARiverlightDojoFighter& Fighter);
    void MoveMantle(ARiverlightDojoFighter& Fighter, float DeltaSeconds);

    struct FWallKickoff
    {
        TWeakObjectPtr<UPrimitiveComponent> Floor;
        TWeakObjectPtr<ARiverlightDojoFighter> Receiver;
        FVector ContactCenter = FVector::ZeroVector;
        double Expires = 0;
        int32 PlayerHealth = 0;
        bool bLanded = false;
        // The presence of this ticket represents the one queued Standard HK.
    };
    TOptional<FWallKickoff> WallKickoff;

    bool IsWallKickoffBand(const ARiverlightDojoFighter& Fighter) const;
    bool CanKeepWallKickoff(const ARiverlightDojoFighter& Fighter) const;
    bool MatchesWallKickoffLanding(const ARiverlightDojoFighter& Fighter, const FHitResult& Hit) const;

    bool TryBeginVault(ARiverlightDojoFighter& Fighter);
    bool FindVaultLanding(const ARiverlightDojoFighter& Fighter, const FVector& Position, const FVector& Crossing, const UPrimitiveComponent* Obstacle, FHitResult& Floor) const;
    void MoveVault(ARiverlightDojoFighter& Fighter, float DeltaSeconds);
    void FinishVault(ARiverlightDojoFighter& Fighter, const FHitResult* Floor, const FVector& Velocity);
    FVector VaultCrossStart = FVector::ZeroVector;
    FVector VaultCrossEnd = FVector::ZeroVector;
    FVector VaultInputForward = FVector::ZeroVector;
    FVector VaultLanding = FVector::ZeroVector;
    TWeakObjectPtr<UPrimitiveComponent> VaultFloor;
    TWeakObjectPtr<ARiverlightDojoFighter> VaultReceiver;
    TWeakObjectPtr<UAnimMontage> VaultMontage;
    TOptional<ERiverlightDojoStrike> VaultStrike;
    bool bVaultSelectedTap = false;

    EPhase Phase = EPhase::Air;
    TWeakObjectPtr<UPrimitiveComponent> Surface;
    FVector SurfaceNormal = FVector::ZeroVector;
    FVector SurfaceFacing = FVector::ZeroVector;
    FVector PhaseOrigin = FVector::ZeroVector;
    FVector MantleRise = FVector::ZeroVector;
    FVector MantleFinish = FVector::ZeroVector;
    FVector LeftPalm = FVector::ZeroVector;
    FVector RightPalm = FVector::ZeroVector;
    FVector WallPalm = FVector::ZeroVector;
    float PhaseSeconds = 0.f;
    double JumpOriginZ = 0.0;
    double JumpApexZ = 0.0;
    int32 PriorJumps = 0;
    bool bJumpHeld = false;
    bool bLedgePlantEnabled = false;
    bool bWallRunPoseEnabled = false;
    bool bWallPalmFound = false;
    bool bLedgePalmsFound = false;
    bool bMantleRequested = false;
    bool bUsedWallRun = false;
    bool bUsedClimb = false;
    bool bTrackedJump = false;
    bool bDoubleJumped = false;
    bool bMovedUp = false;
    bool bPendingMantleLanding = false;
    bool bReportGrounded = false;
};
