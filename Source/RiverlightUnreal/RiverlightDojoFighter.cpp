#include "RiverlightDojoFighter.h"
#include "RiverlightCourtyardCombo.h"
#include "RiverlightEarthSurveyGame.h"
#include "RiverlightLunarCombat.h"
#include "RiverlightWaterfrontProp.h"
#include "RiverlightPracticeFord.h"
#include "RiverlightPracticeGate.h"
#include "RiverlightKineticCourse.h"
#include "RiverlightKineticImpact.h"
#include "RiverlightKineticLedgePose.h"
#include "RiverlightKineticTraversal.h"

#include "RiverlightDojoFlight.h"
#include "RiverlightDojoWardrobe.h"
#include "RiverlightVRoidAppearance.h"
#include "RiverlightJacketCloth.h"
#include "RiverlightLunarCombat.h"
#include "RiverlightCollegeMorning.h"
#include "RiverlightLiveCourtyard.h"
#include "RiverlightAcademyView.h"
#include "RiverlightSparringGame.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimClassInterface.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Curves/CurveVector.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/NavMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "GameFramework/SpringArmComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightDojo, Log, All);

namespace
{
const FVector LiveCourtyardCameraSocket(0, 52, -24);

struct FStrikeTiming
{
    const TCHAR* Label;
    const TCHAR* Limb;
    float Rate;
    float ActiveFrom;
    float ActiveUntil;
    float RecoveryEnd;
    float LimbRadius;
    float MinimumContactHeight;
    int32 Damage;
    float ResponseDuration;
    float ResponseDistance;
};

constexpr double RelayBladeBase = 12;
constexpr double RelayBladeTip = 80;
constexpr double RelayBladeRadius = 3;
constexpr double RelayBladeReach = 145;

bool IsRelayBladeStrike(ERiverlightDojoStrike Strike)
{
    return Strike == ERiverlightDojoStrike::RelayBladeQuick || Strike == ERiverlightDojoStrike::RelayBladeReturn
        || Strike == ERiverlightDojoStrike::RelayBladeOverhead;
}

bool IsRelayQuickKick(ERiverlightDojoStrike Strike)
{
    return Strike == ERiverlightDojoStrike::RelayQuickLeft || Strike == ERiverlightDojoStrike::RelayQuickRight;
}

bool IsRelayTurningKick(ERiverlightDojoStrike Strike)
{
    return Strike == ERiverlightDojoStrike::RelayStepKickLeft || Strike == ERiverlightDojoStrike::RelayStepKickRight;
}

bool IsRelayStepEntry(ERiverlightDojoStrike Strike)
{
    return IsRelayTurningKick(Strike) || Strike == ERiverlightDojoStrike::RelayStepHandLeft
        || Strike == ERiverlightDojoStrike::RelayStepHandRight;
}

bool IsRelayLeadKick(ERiverlightDojoStrike Strike)
{
    return IsRelayQuickKick(Strike) || IsRelayTurningKick(Strike)
        || Strike == ERiverlightDojoStrike::RelayLeadLeft || Strike == ERiverlightDojoStrike::RelayLeadRight;
}

bool IsLeftRelayKick(ERiverlightDojoStrike Strike)
{
    return Strike == ERiverlightDojoStrike::RelayQuickLeft || Strike == ERiverlightDojoStrike::RelayLeadLeft
        || Strike == ERiverlightDojoStrike::RelayStepKickLeft;
}

constexpr float RelayQuickLinkOpen = 3.f / 30.f;
constexpr float RelayQuickLinkPlant = 10.f / 30.f;
constexpr float RelayQuickLinkClose = 11.f / 30.f;
constexpr float RelayGuardReturnGrace = .22f;
constexpr double StandardTimedGuardSeconds = .15;
constexpr double RelayGuardSweepChargeSeconds = 2.5;
constexpr float RelayGuardSweepRecoilCm = 52.f;
constexpr float RelayGuardSweepRecoverySeconds = .84f;
constexpr float StandardDefenseStepBuffer = .10f;
constexpr double StandardDefenseReadyGrace = .22;
constexpr float RelayGuardReleaseLimit = .20f;

const TCHAR* RelayFormClip(ERiverlightDojoStrike Strike)
{
    switch (Strike)
    {
        case ERiverlightDojoStrike::RelayCheckHand: return TEXT("MM_RelayCheckHand");
        case ERiverlightDojoStrike::RelayShiftHand: return TEXT("MM_RelayShiftHand");
        case ERiverlightDojoStrike::RelayLeadLeft: return TEXT("MM_RelayLeadLeft");
        case ERiverlightDojoStrike::RelayLeadRight: return TEXT("MM_RelayLeadRight");
        case ERiverlightDojoStrike::RelayRangeCheck: return TEXT("MM_RelayRangeCheck");
        case ERiverlightDojoStrike::RelayQuickRight: return TEXT("MM_RelayQuickRight");
        case ERiverlightDojoStrike::RelayQuickLeft: return TEXT("MM_RelayQuickLeft");
        case ERiverlightDojoStrike::RelayStepHandLeft: return TEXT("MM_RelayStepHandLeft");
        case ERiverlightDojoStrike::RelayStepHandRight: return TEXT("MM_RelayStepHandRight");
        case ERiverlightDojoStrike::RelayStepKickLeft: return TEXT("MM_RelayStepKickLeft");
        case ERiverlightDojoStrike::RelayStepKickRight: return TEXT("MM_RelayStepKickRight");
        case ERiverlightDojoStrike::RelayGuardReturn: return TEXT("MM_RelayGuardReturn");
        default: return nullptr;
    }
}

bool IsRelayJumpStrike(ERiverlightDojoStrike Strike)
{
    return Strike == ERiverlightDojoStrike::RelayPalm || Strike == ERiverlightDojoStrike::RelayHeel;
}

const TCHAR* RelayTapClip(ERelayStrike Move)
{
    switch (Move)
    {
        case ERelayStrike::RelayTapLowHand: return TEXT("MM_RelayTapLowHand");
        case ERelayStrike::RelayTapHighHand: return TEXT("MM_RelayTapHighHand");
        case ERelayStrike::RelayTapLandingHighPalm: return TEXT("MM_RelayTapLandingHighPalm");
        case ERelayStrike::RelayTapStepHighLeft: return TEXT("MM_RelayTapStepHighLeft");
        case ERelayStrike::RelayTapStepHighRight: return TEXT("MM_RelayTapStepHighRight");
        case ERelayStrike::RelayTapLowLeg: return TEXT("MM_RelayTapLowLeg");
        case ERelayStrike::RelayTapHighLeg: return TEXT("MM_RelayTapHighLeg");
        case ERelayStrike::RelayTapCross: return TEXT("MM_RelayTapCross");
        case ERelayStrike::RelayTapShin: return TEXT("MM_RelayTapShin");
        case ERelayStrike::RelayTapDrive: return TEXT("MM_RelayTapDrive");
        case ERelayStrike::RelayTapInside: return TEXT("MM_RelayTapInside");
        case ERelayStrike::RelayTapSweep: return TEXT("MM_RelayTapSweep");
        case ERelayStrike::RelayTapOutside: return TEXT("MM_RelayTapOutside");
        case ERelayStrike::RelayTapHighHook: return TEXT("MM_RelayTapHighHook");
        case ERelayStrike::RelayTapHighHammer: return TEXT("MM_RelayTapHighHammer");
        case ERelayStrike::RelayTapHighSnap: return TEXT("MM_RelayTapHighSnap");
        case ERelayStrike::RelayTapHighWheel: return TEXT("MM_RelayTapHighWheel");
        case ERelayStrike::RelayTapBodyCheck: return TEXT("MM_RelayTapBodyCheck");
        case ERelayStrike::RelayTapArcKick: return TEXT("MM_RelayTapArcKick");
        case ERelayStrike::RelayTapGroupCrossPalm: return TEXT("MM_RelayTapGroupCrossPalm");
        case ERelayStrike::RelayTapHeelCheck: return TEXT("MM_RelayTapHeelCheck");
        case ERelayStrike::RelayTapLowBackfist: return TEXT("MM_RelayTapLowBackfist");
        case ERelayStrike::RelayTapRisingPalm: return TEXT("MM_RelayTapRisingPalm");
        case ERelayStrike::RelayTapSideThrust: return TEXT("MM_RelayTapSideThrust");
        case ERelayStrike::RelayTapRunningKick: return TEXT("MM_RelayTapRunningKick");
        case ERelayStrike::RelayTapLeverUppercut: return TEXT("MM_RelayTapLeverUppercut");
        case ERelayStrike::RelayTapGuardReturn:
        case ERelayStrike::RelayTapApproach: return TEXT("MM_RelayTapApproach");
        default: return nullptr;
    }
}

const TCHAR* SelectedRivalClip(ERiverlightDojoStrike Strike)
{
    switch (Strike)
    {
        case ERiverlightDojoStrike::NeriRangeCheck: return TEXT("MM_RelayRangeCheck");
        case ERiverlightDojoStrike::IronreedPlantedHand: return TEXT("MM_RelayTapApproach");
        case ERiverlightDojoStrike::IronreedLowStepKick: return TEXT("MM_IronreedLowStepKick");
        default: return nullptr;
    }
}

bool IsAcademyGroundKick(ERiverlightDojoStrike Strike)
{
    return Strike == ERiverlightDojoStrike::FrontKick || Strike == ERiverlightDojoStrike::SideKick;
}

bool UsesAuthoredKickFeet(ERiverlightDojoStrike Strike)
{
    return Strike == ERiverlightDojoStrike::RoundKick || IsAcademyGroundKick(Strike)
        || RelayFormClip(Strike) || IsRelayTapStrike(Strike) || SelectedRivalClip(Strike)
        || Strike == ERelayStrike::RelayGroupSweep;
}

const FStrikeTiming& Timing(ERiverlightDojoStrike Strike, bool bCounterPressure = false, bool bKineticAir = false, bool bCourtyardHook = false)
{
    // Baseline damage and total action lengths follow Unity's GardenMoveCatalog.
    // The active windows instead follow Manny's measured hand and foot motion in these clips.
    static const FStrikeTiming Jab {TEXT("Jab"), TEXT("hand_r"), 1.6f, 0.205f, 0.300f, 0.72f, 13, 77, 10, 0.33f, 12};
    // Include the toe's outer surface near the ball joint. The former 16 cm proxy
    // produced different results across close-range samples at the same stance.
    static const FStrikeTiming Kick {TEXT("Round kick"), TEXT("ball_r"), 1.8f, 0.165f, 0.315f, 0.96f, 17, 79, 14, 0.49f, 30};
    // The drill stretches the same hand path to give a readable, committed wind-up.
    static const FStrikeTiming Pressure {TEXT("Drill lunge"), TEXT("hand_r"), 0.70f, 0.469f, 0.686f, 1.46f, 13, 77, 10, 0.33f, 12};
    static const FStrikeTiming High {TEXT("High sweep"), TEXT("hand_r"), 0.70f, 0.469f, 0.686f, 1.46f, 13, 124, 10, 0.33f, 12};
    static const FStrikeTiming Rising {TEXT("Rising hand"), TEXT("hand_r"), 1.40f, 0.230f, 0.358f, 0.76f, 15, 93, 12, 0.85f, 0};
    static const FStrikeTiming AirHand {TEXT("Aerial hand"), TEXT("hand_r"), 1.75f, 0.188f, 0.307f, 0.68f, 17, 72, 14, 0.52f, 0};
    static const FStrikeTiming CourtyardAirHook {TEXT("Air hook"), TEXT("hand_r"), 1.f, 0.235f, 0.300f, 0.467f, 21, 72, 14, 0.52f, 0};
    static const FStrikeTiming KineticAirHand {TEXT("Air jab"), TEXT("hand_r"), 1.75f, 0.188f, 0.307f, 0.56f, 21, 72, 14, 0.52f, 0};
    static const FStrikeTiming AirFinisher {TEXT("Spike kick"), TEXT("ball_r"), 1.8f, 0.165f, 0.315f, 0.68f, 23, 42, 22, 0.55f, 0};
    static const FStrikeTiming LeftPunch {TEXT("Left punch"), TEXT("hand_l"), 1.6f, 0.245f, 0.345f, 0.64f, 15, 75, 11, 0.36f, 16};
    // The authored right wrist crosses the forward contact arc at 0.23â€“0.30 s.
    static const FStrikeTiming Hook {TEXT("Hook"), TEXT("hand_r"), 1.f, 0.235f, 0.300f, 0.54f, 15, 60, 14, 0.38f, 20};
    static const FStrikeTiming ChargedPunch {TEXT("Charged punch"), TEXT("hand_r"), 1.6f, 0.665f, 0.800f, 1.16f, 19, 72, 22, 0.56f, 43};
    // Windows cover the forward ball-of-foot sweep around each authored extension.
    static const FStrikeTiming FrontKick {TEXT("Front kick"), TEXT("ball_r"), 1.f, 0.255f, 0.352f, 0.67f, 16, 58, 12, 0.52f, 12};
    static const FStrikeTiming SideKick {TEXT("Side kick"), TEXT("ball_l"), 1.f, 0.373f, 0.475f, 0.90f, 18, 57, 21, 0.57f, 46};
    static const FStrikeTiming RelayPalm {TEXT("Descending palm"), TEXT("hand_r"), 1.f, .096f, .168f, .40f, 12, 50, 9, .33f, 12};
    static const FStrikeTiming RelayHeel {TEXT("Heel drop"), TEXT("foot_r"), 1.f, .194f, .275f, .63f, 15, 12, 17, .49f, 26};
    static const FStrikeTiming BladeQuick {TEXT("Quick cut"), TEXT("hand_r"), 1.f, .15f, .30f, .57f, RelayBladeRadius, 54, 12, .38f, 12};
    static const FStrikeTiming BladeOverhead {TEXT("Overhead cut"), TEXT("hand_r"), 1.f, 11.f / 30.f, 16.f / 30.f, 1.f, RelayBladeRadius, 54, 30, .66f, 34};
    static const FStrikeTiming BladeReturn {TEXT("Returning cut"), TEXT("hand_r"), 1.f, .32f, .50f, .87f, RelayBladeRadius, 54, 21, .56f, 28};
    static const FStrikeTiming CheckHand {TEXT("Checking hand"), TEXT("hand_l"), 1.f, .133f, .233f, .50f, 12, 91, 8, .43f, 3};
    static const FStrikeTiming ShiftHand {TEXT("Shift strike"), TEXT("hand_r"), 1.f, .167f, .300f, .633f, 14, 88, 16, .40f, 19};
    static const FStrikeTiming LeadLeft {TEXT("Left lead lift"), TEXT("ball_l"), 1.f, .267f, .367f, .633f, 14, 59, 12, .36f, 10};
    static const FStrikeTiming LeadRight {TEXT("Right lead drive"), TEXT("ball_r"), 1.f, .333f, .433f, .80f, 16, 55, 16, .43f, 18};
    static const FStrikeTiming GuardReturn {TEXT("Guard return"), TEXT("hand_r"), 1.f, 4.f/30, 6.f/30, .50f, 14, 91, 12, .37f, 12};
    static const FStrikeTiming RangeCheck {TEXT("Range check"), TEXT("ball_r"), 1.f, 6.f/30, 10.f/30, 20.f/30, 14, 48, 11, .34f, 12};
    // Frame 10 replants the attacking foot. Compact recoil keeps the opposite kick within the same exchange.
    static const FStrikeTiming QuickLeft {TEXT("Left lead check"), TEXT("ball_l"), 1.f, 4.f/30, 6.f/30, .50f, 13, 45, 7, .72f, 6};
    static const FStrikeTiming QuickRight {TEXT("Right lead check"), TEXT("ball_r"), 1.f, 4.f/30, 6.f/30, .50f, 13, 45, 7, .72f, 6};
    static const FStrikeTiming GroupSweep {TEXT("Group Sweep"), TEXT("ball_r"), 1.f, 8.f/30, 16.f/30, 32.f/30, 13, 24, 16, .44f, 12};
    static const FStrikeTiming TapLowHand {TEXT("Low hand"), TEXT("hand_r"), 1.f, 4.f/30, 7.f/30, 15.f/30, 8, 94, 13, .31f, 9};
    static const FStrikeTiming TapStepHighLeft {TEXT("Left step high punch"), TEXT("hand_l"), 1.f, 5.f/30, 9.f/30, 19.f/30, 11, 123, 13, .31f, 9};
    static const FStrikeTiming TapStepHighRight {TEXT("Right step high punch"), TEXT("hand_r"), 1.f, 6.f/30, 10.f/30, 21.f/30, 11, 123, 13, .31f, 9};
    static const FStrikeTiming TapHighHand {TEXT("High hand"), TEXT("hand_r"), 1.f, 5.f/30, 8.f/30, 17.f/30, 10, 105, 13, .31f, 9};
    static const FStrikeTiming LandingHighPalm {TEXT("Landing High Palm"), TEXT("hand_r"), 1.f, 4.f/30, 7.f/30, 15.f/30, 12, 115, 13, .48f, 9};
    static const FStrikeTiming TapLowLeg {TEXT("Low leg"), TEXT("ball_l"), 1.f, 6.f/30, 9.f/30, 18.f/30, 9, 24, 13, .31f, 9};
    static const FStrikeTiming TapHighLeg {TEXT("High leg"), TEXT("ball_l"), 1.f, 8.f/30, 11.f/30, 22.f/30, 12, 94, 13, .31f, 9};
    static const FStrikeTiming TapCross {TEXT("Low cross"), TEXT("hand_l"), 1.f, 4.f/30, 7.f/30, 16.f/30, 9, 96, 13, .31f, 9};
    static const FStrikeTiming TapShin {TEXT("Shin check"), TEXT("ball_r"), 1.f, 6.f/30, 9.f/30, 19.f/30, 10, 29, 13, .31f, 9};
    static const FStrikeTiming TapDrive {TEXT("Driving low hand"), TEXT("hand_r"), 1.f, 6.f/30, 10.f/30, 21.f/30, 17, 91, 13, .31f, 9};
    static const FStrikeTiming TapInside {TEXT("Inside low hook"), TEXT("hand_l"), 1.f, 6.f/30, 10.f/30, 20.f/30, 16, 102, 13, .31f, 9};
    static const FStrikeTiming TapSweep {TEXT("Low sweep"), TEXT("ball_l"), 1.f, 8.f/30, 12.f/30, 23.f/30, 18, 21, 13, .31f, 9};
    static const FStrikeTiming TapHighHook {TEXT("High hook"), TEXT("hand_l"), 1.f, 5.f/30, 8.f/30, 18.f/30, 11, 124, 13, .31f, 9};
    static const FStrikeTiming TapHighHammer {TEXT("Descending hammer"), TEXT("hand_r"), 1.f, 8.f/30, 12.f/30, 25.f/30, 15, 105, 19, .57f, 24};
    static const FStrikeTiming TapHighSnap {TEXT("High snap kick"), TEXT("ball_r"), 1.f, 7.f/30, 10.f/30, 20.f/30, 12, 82, 13, .78f, 9};
    static const FStrikeTiming TapHighWheel {TEXT("High wheel kick"), TEXT("ball_l"), 1.f, 11.f/30, 15.f/30, 29.f/30, 16, 84, 22, .72f, 42};
    static const FStrikeTiming TapBodyCheck {TEXT("Body Check"), TEXT("hand_r"), 1.f, 4.f/30, 7.f/30, 16.f/30, 10, 86, 13, .68f, 2};
    static const FStrikeTiming TapArcKick {TEXT("Arc Kick"), TEXT("ball_l"), 1.f, 8.f/30, 12.f/30, 30.f/30, 17, 106, 18, .56f, 25};
    static const FStrikeTiming TapGroupCrossPalm {TEXT("Cross Palm"), TEXT("hand_r"), 1.f, 7.f/30, 14.f/30, 27.f/30, 15, 109, 15, .46f, 13};
    static const FStrikeTiming TapHeelCheck {TEXT("Heel Check"), TEXT("ball_r"), 1.f, 8.f/30, 13.f/30, 25.f/30, 14, 28, 17, .48f, 15};
    static const FStrikeTiming TapLowBackfist {TEXT("Low Backfist"), TEXT("hand_l"), 1.f, 7.f/30, 12.f/30, 24.f/30, 15, 79, 18, .50f, 17};
    static const FStrikeTiming TapRisingPalm {TEXT("Rising palm"), TEXT("hand_r"), 1.f, 7.f/30, 11.f/30, 24.f/30, 15, 110, 13, .56f, 22};
    static const FStrikeTiming TapSideThrust {TEXT("Side thrust"), TEXT("ball_l"), 1.f, 9.f/30, 13.f/30, 31.f/30, 17, 77, 13, .70f, 40};
    static const FStrikeTiming TapLeverUppercut {TEXT("Lever Uppercut"), TEXT("hand_l"), 1.f, 8.f/30, 12.f/30, 26.f/30, 17, 93, 16, .85f, 0};
    static const FStrikeTiming TapRunningKick {TEXT("Running High Kick"), TEXT("ball_r"), 1.f, 7.f/30, 10.f/30, 25.f/30, 13, 92, 12, .78f, 9};
    static const FStrikeTiming TapGuardReturn {TEXT("Standard guard return"), TEXT("hand_l"), 1.f, 5.f/30, 9.f/30, 19.f/30, 11, 113, 13, .31f, 9};
    static const FStrikeTiming TapApproach {TEXT("Planted driving hand"), TEXT("hand_l"), 1.f, 5.f/30, 9.f/30, 19.f/30, 11, 113, 13, .31f, 9};
    static const FStrikeTiming TapOutside {TEXT("Outside low kick"), TEXT("ball_r"), 1.f, 8.f/30, 12.f/30, 24.f/30, 18, 40, 13, .31f, 9};
    static const FStrikeTiming StepHandLeft {TEXT("Left angled hand"), TEXT("hand_l"), 1.f, 4.f/30, 7.f/30, 16.f/30, 13, 85, 11, .38f, 10};
    static const FStrikeTiming StepHandRight {TEXT("Right angled hand"), TEXT("hand_r"), 1.f, 4.f/30, 7.f/30, 16.f/30, 13, 85, 11, .38f, 10};
    static const FStrikeTiming StepKickLeft {TEXT("Left turning kick"), TEXT("ball_l"), 1.f, 8.f/30, 11.f/30, 22.f/30, 16, 45, 15, .45f, 17};
    static const FStrikeTiming StepKickRight {TEXT("Right turning kick"), TEXT("ball_r"), 1.f, 8.f/30, 11.f/30, 22.f/30, 16, 45, 15, .45f, 17};
    static const FStrikeTiming NeriCheck {TEXT("Kick check"), TEXT("ball_r"), 1.f, 6.f/30, 10.f/30, 22.f/30, 14, 42, 10, .32f, 9};
    static const FStrikeTiming IronreedHand {TEXT("Planted hand"), TEXT("hand_l"), .85f, 5.f/25.5f, 9.f/25.5f, .85f, 13, 109, 20, .55f, 24};
    static const FStrikeTiming IronreedLowKick {TEXT("Low Step Kick"), TEXT("ball_r"), 1.f, 9.f/30, 13.f/30, 28.f/30, 14, 29, 12, .36f, 12};
    static const FStrikeTiming TrackedHand {TEXT("Tracked hand"), TEXT("grip"), 1.f, 0.f, 0.f, 0.28f, 12, 0, 8, 0.33f, 12};
    if (bCounterPressure)
    {
        return Pressure;
    }
    switch (Strike)
    {
        case ERiverlightDojoStrike::RelayCheckHand: return CheckHand;
        case ERiverlightDojoStrike::RelayShiftHand: return ShiftHand;
        case ERiverlightDojoStrike::RelayLeadLeft: return LeadLeft;
        case ERiverlightDojoStrike::RelayLeadRight: return LeadRight;
        case ERiverlightDojoStrike::RelayRangeCheck: return RangeCheck;
        case ERiverlightDojoStrike::RelayQuickRight: return QuickRight;
        case ERiverlightDojoStrike::RelayQuickLeft: return QuickLeft;
        case ERiverlightDojoStrike::RelayGuardReturn: return GuardReturn;
        case ERelayStrike::RelayTapLowHand: return TapLowHand;
        case ERelayStrike::RelayTapHighHand: return TapHighHand;
        case ERelayStrike::RelayTapLandingHighPalm: return LandingHighPalm;
        case ERelayStrike::RelayTapStepHighLeft: return TapStepHighLeft;
        case ERelayStrike::RelayTapStepHighRight: return TapStepHighRight;
        case ERelayStrike::RelayTapLowLeg: return TapLowLeg;
        case ERelayStrike::RelayTapHighLeg: return TapHighLeg;
        case ERelayStrike::RelayTapCross: return TapCross;
        case ERelayStrike::RelayTapShin: return TapShin;
        case ERelayStrike::RelayTapDrive: return TapDrive;
        case ERelayStrike::RelayTapInside: return TapInside;
        case ERelayStrike::RelayTapSweep: return TapSweep;
        case ERelayStrike::RelayTapOutside: return TapOutside;
        case ERelayStrike::RelayTapHighHook: return TapHighHook;
        case ERelayStrike::RelayTapHighHammer: return TapHighHammer;
        case ERelayStrike::RelayTapHighSnap: return TapHighSnap;
        case ERelayStrike::RelayTapHighWheel: return TapHighWheel;
        case ERelayStrike::RelayTapBodyCheck: return TapBodyCheck;
        case ERelayStrike::RelayTapArcKick: return TapArcKick;
        case ERelayStrike::RelayTapGroupCrossPalm: return TapGroupCrossPalm;
        case ERelayStrike::RelayTapHeelCheck: return TapHeelCheck;
        case ERelayStrike::RelayTapLowBackfist: return TapLowBackfist;
        case ERelayStrike::RelayTapRisingPalm: return TapRisingPalm;
        case ERelayStrike::RelayTapSideThrust: return TapSideThrust;
        case ERelayStrike::RelayTapRunningKick: return TapRunningKick;
        case ERelayStrike::RelayTapLeverUppercut: return TapLeverUppercut;
        case ERelayStrike::RelayTapGuardReturn: return TapGuardReturn;
        case ERelayStrike::RelayGroupSweep: return GroupSweep;
        case ERelayStrike::RelayTapApproach: return TapApproach;
        case ERelayStrike::NeriRangeCheck: return NeriCheck;
        case ERelayStrike::IronreedPlantedHand: return IronreedHand;
        case ERelayStrike::IronreedLowStepKick: return IronreedLowKick;
        case ERiverlightDojoStrike::RelayStepHandLeft: return StepHandLeft;
        case ERiverlightDojoStrike::RelayStepHandRight: return StepHandRight;
        case ERiverlightDojoStrike::RelayStepKickLeft: return StepKickLeft;
        case ERiverlightDojoStrike::RelayStepKickRight: return StepKickRight;
        case ERiverlightDojoStrike::RelayBladeQuick: return BladeQuick;
        case ERiverlightDojoStrike::RelayBladeReturn: return BladeReturn;
        case ERiverlightDojoStrike::RelayBladeOverhead: return BladeOverhead;
        case ERiverlightDojoStrike::RelayPalm: return RelayPalm;
        case ERiverlightDojoStrike::RelayHeel: return RelayHeel;
        case ERiverlightDojoStrike::RoundKick: return Kick;
        case ERiverlightDojoStrike::FrontKick: return FrontKick;
        case ERiverlightDojoStrike::SideKick: return SideKick;
        case ERiverlightDojoStrike::HighSweep: return High;
        case ERiverlightDojoStrike::RisingHand: return Rising;
        case ERiverlightDojoStrike::AirHand: return bCourtyardHook ? CourtyardAirHook : bKineticAir ? KineticAirHand : AirHand;
        case ERiverlightDojoStrike::AirFinisher: return AirFinisher;
        case ERiverlightDojoStrike::TrackedHand: return TrackedHand;
        case ERiverlightDojoStrike::LeftPunch: return LeftPunch;
        case ERiverlightDojoStrike::ChargedPunch: return ChargedPunch;
        case ERiverlightDojoStrike::Hook: return Hook;
        default: return Jab;
    }
}

const TCHAR* FighterName(bool bRival)
{
    return bRival ? TEXT("rival") : TEXT("student");
}

const TCHAR* GroundSparMoveName(ERiverlightDojoStrike Strike, bool bCourtyardPursuit = false)
{
    if (Strike == ERelayStrike::RelayTapGuardReturn)
    {
        return TEXT("standard_guard_return");
    }
    if (const TCHAR* Clip = RelayTapClip(Strike))
    {
        return Clip;
    }
    if (IsRelayBladeStrike(Strike))
    {
        if (Strike == ERiverlightDojoStrike::RelayBladeOverhead)
        {
            return TEXT("blade_overhead");
        }
        return Strike == ERiverlightDojoStrike::RelayBladeQuick ? TEXT("blade_quick") : TEXT("blade_return");
    }
    switch (Strike)
    {
        case ERiverlightDojoStrike::IronreedPlantedHand: return TEXT("ironreed_planted_hand");
        case ERiverlightDojoStrike::IronreedLowStepKick: return TEXT("ironreed_low_step_kick");
        case ERiverlightDojoStrike::RelayCheckHand: return TEXT("relay_check_hand");
        case ERiverlightDojoStrike::RelayShiftHand: return TEXT("relay_shift_hand");
        case ERiverlightDojoStrike::RelayLeadLeft: return TEXT("relay_lead_left");
        case ERiverlightDojoStrike::RelayLeadRight: return TEXT("relay_lead_right");
        case ERiverlightDojoStrike::RelayRangeCheck: return TEXT("relay_range_check");
        case ERiverlightDojoStrike::RelayQuickRight: return TEXT("relay_quick_right");
        case ERiverlightDojoStrike::RelayQuickLeft: return TEXT("relay_quick_left");
        case ERiverlightDojoStrike::RelayGuardReturn: return TEXT("relay_guard_return");
        case ERiverlightDojoStrike::RelayStepHandLeft: return TEXT("relay_step_hand_left");
        case ERiverlightDojoStrike::RelayStepHandRight: return TEXT("relay_step_hand_right");
        case ERiverlightDojoStrike::RelayStepKickLeft: return TEXT("relay_step_kick_left");
        case ERiverlightDojoStrike::RelayStepKickRight: return TEXT("relay_step_kick_right");
        case ERiverlightDojoStrike::RelayPalm: return TEXT("descending_palm");
        case ERelayStrike::RelayTapLandingHighPalm: return TEXT("landing_high_palm");
        case ERelayStrike::RelayTapBodyCheck: return TEXT("body_check");
        case ERelayStrike::RelayTapArcKick: return TEXT("arc_kick");
        case ERelayStrike::RelayTapGroupCrossPalm: return TEXT("cross_palm");
        case ERiverlightDojoStrike::RelayHeel: return TEXT("heel_drop");
        case ERiverlightDojoStrike::RoundKick: return TEXT("kick");
        case ERiverlightDojoStrike::FrontKick: return TEXT("front_kick");
        case ERiverlightDojoStrike::SideKick: return TEXT("side_kick");
        case ERiverlightDojoStrike::HighSweep: return TEXT("high_sweep");
        case ERiverlightDojoStrike::RisingHand: return TEXT("rising");
        case ERiverlightDojoStrike::ClinchThrow: return TEXT("clinch_throw");
        case ERiverlightDojoStrike::TrackedHand: return TEXT("tracked_hand");
        case ERiverlightDojoStrike::LeftPunch: return TEXT("left_punch");
        case ERiverlightDojoStrike::ChargedPunch: return TEXT("charged_punch");
        case ERiverlightDojoStrike::Hook: return TEXT("hook");
        case ERiverlightDojoStrike::AirHand: return bCourtyardPursuit ? TEXT("air_hook") : TEXT("air_jab");
        case ERiverlightDojoStrike::AirFinisher: return TEXT("spike");
        default: return TEXT("jab");
    }
}

double SweepFraction(const FVector& Point, const FVector& Start, const FVector& End)
{
    const FVector Segment = End - Start;
    const double LengthSquared = Segment.SizeSquared();
    return LengthSquared > UE_SMALL_NUMBER
        ? FMath::Clamp(FVector::DotProduct(Point - Start, Segment) / LengthSquared, 0.0, 1.0) : 1.0;
}

bool ClipSweepAboveHeight(FVector& First, FVector& Last, double MinimumZ)
{
    if (FMath::Max(First.Z, Last.Z) < MinimumZ)
    {
        return false;
    }
    if (First.Z < MinimumZ)
    {
        First = FMath::Lerp(First, Last, (MinimumZ - First.Z) / (Last.Z - First.Z));
    }
    else if (Last.Z < MinimumZ)
    {
        Last = FMath::Lerp(Last, First, (MinimumZ - Last.Z) / (First.Z - Last.Z));
    }
    return true;
}

bool TraceCompactSweep()
{
    static const bool bTrace = FParse::Param(FCommandLine::Get(), TEXT("RiverlightVRoidTrace"));
    return bTrace;
}

constexpr double FormsBrakeGate = 22.0;
constexpr double FormsStopSpeed = 8.0;
constexpr float FormsSamplePeriod = 0.085f;
constexpr float StandardRetreatDistanceCm = 36.f;
constexpr float StandardRetreatDriveSeconds = .25f;
constexpr float StandardRetreatSeconds = .28f;
constexpr float StandardRetreatBufferSeconds = .10f;
constexpr float CounterSlipDistanceCm = 128.0f;
constexpr float CounterSlipDriveSeconds = 0.29f;
constexpr float CounterSlipTotalSeconds = 0.36f;
constexpr float RelayStepBufferSeconds = 0.10f;
constexpr float RelayFormStepBufferSeconds = 0.20f;
constexpr double RelayStepLinkRangeCm = 145.0;
constexpr float CounterLungeDistanceCm = 38.0f;
constexpr float CounterLungeFrom = 0.125f;
constexpr float CounterLungeUntil = 0.475f;
constexpr float CompactApproachInput = 0.48f;
constexpr double CompactBackstepDistanceCm = 18.0;
constexpr float CompactBackstepDriveSeconds = 0.24f;
constexpr double CompactBackstepTotalSeconds = 0.32;
constexpr float DojoCrouchHalfCm = 54.f;
constexpr float DojoCrouchTime = 0.14f;
constexpr float DojoRiseTime = 0.15f;
constexpr float RisingLaunchUp = 306.f;
constexpr float RisingLaunchAway = 64.f;
constexpr float RisingLandingRecovery = 0.225f;
constexpr float PursuitLaunchUp = 650.f;
constexpr float PursuitLaunchAway = 48.f;
constexpr float PursuitRecoilUp = 210.f;
constexpr float PursuitRecoilAway = 415.f;
constexpr int32 KineticMaxAirLinks = 2;
constexpr double KineticAirWindowSeconds = 2.45;
constexpr double KineticAirBufferSeconds = 0.125;
constexpr float KineticConfirmedRecoverySeconds = 0.37f;
constexpr double KineticLinkAdvanceCm = 18.0;
struct FProjectedMoveMotion
{
    const TCHAR* LogName;
    float Rate;
    float Load;
    float Release;
    float Follow;
    float Recover;
    double LoadYaw;
    double FollowYaw;
    float Pitch;
    float Roll;
};

const FProjectedMoveMotion& ProjectedMotion(ERiverlightProjectedMove Move)
{
    static const FProjectedMoveMotion Slash{TEXT("RiverlightProjectedSlash"), 0.82f, 0.22f, 0.41f, 0.53f, 0.78f,
        32.0, -36.0, 8.f, 6.f};
    static const FProjectedMoveMotion Pressure{TEXT("RiverlightProjectedPressure"), 1.05f, 0.18f, 0.31f, 0.42f, 0.65f,
        11.0, -4.0, 13.f, 1.8f};
    static const FProjectedMoveMotion Water{TEXT("RiverlightProjectedWater"), 0.91f, 0.22f, 0.36f, 0.76f, 0.90f,
        5.0, 4.0, 7.f, 1.3f};
    switch (Move)
    {
        case ERiverlightProjectedMove::Pressure: return Pressure;
        case ERiverlightProjectedMove::Water: return Water;
        default: return Slash;
    }
}

const FName IronreedHand(TEXT("J_Bip_R_Hand"));
const FName IronreedRightToe(TEXT("J_Bip_R_ToeBase"));
const FName IronreedLeftToe(TEXT("J_Bip_L_ToeBase"));
const FName IronreedLeftHand(TEXT("J_Bip_L_Hand"));

const FName& IronreedStrikeBone(ERiverlightDojoStrike Strike)
{
    if (Strike == ERiverlightDojoStrike::LeftPunch || Strike == ERelayStrike::RelayTapLeverUppercut
        || Strike == ERelayStrike::RelayTapLowBackfist)
    {
        return IronreedLeftHand;
    }
    if (Strike == ERiverlightDojoStrike::SideKick)
    {
        return IronreedLeftToe;
    }
    return UsesAuthoredKickFeet(Strike) || Strike == ERiverlightDojoStrike::AirFinisher
        ? IronreedRightToe : IronreedHand;
}

float DojoShoveProgress(float T)
{
    // Early weight transfer with zero opening and closing velocity.
    return T * T * (6.f + T * (-8.f + 3.f * T));
}
}

URiverlightDojoDrive::URiverlightDojoDrive()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void URiverlightDojoDrive::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaTime, TickType, TickFunction);
    if (auto* Fighter = Cast<ARiverlightDojoFighter>(GetOwner()))
    {
        Fighter->DriveFootwork(DeltaTime);
    }
}

ARiverlightDojoFighter::ARiverlightDojoFighter()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    // Keep both fighters in view when the spring-arm trace crosses the opponent during a close exchange.
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
    UCharacterMovementComponent* Movement = GetCharacterMovement();
    Movement->bOrientRotationToMovement = false;
    Movement->GetNavAgentPropertiesRef().bCanCrouch = true;
    Movement->SetCrouchedHalfHeight(DojoCrouchHalfCm);
    Movement->MaxAcceleration = 1550;
    Movement->BrakingDecelerationWalking = 1900;
    FootworkDrive = CreateDefaultSubobject<URiverlightDojoDrive>(TEXT("GroundFootworkDrive"));
    Boom->TargetArmLength = 466;
    Boom->SocketOffset = FVector(0, 133, 75);
    Boom->bUsePawnControlRotation = false;
    Boom->SetUsingAbsoluteRotation(true);

    static ConstructorHelpers::FObjectFinder<UAnimSequence> Punch(
        TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_01.MM_Attack_01"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Roundhouse(
        TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_03.MM_Attack_03"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Guard(
        TEXT("/Game/Characters/Mannequins/Anims/Rifle/MF_Rifle_Idle_ADS.MF_Rifle_Idle_ADS"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Light(
        TEXT("/Game/Characters/Mannequins/Anims/Rifle/HitReact/MM_HitReact_Front_Lgt_01.MM_HitReact_Front_Lgt_01"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Heavy(
        TEXT("/Game/Characters/Mannequins/Anims/Rifle/HitReact/MM_HitReact_Front_Hvy_01.MM_HitReact_Front_Hvy_01"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Back(
        TEXT("/Game/Characters/Mannequins/Anims/Rifle/HitReact/MM_HitReact_Back_Med_01.MM_HitReact_Back_Med_01"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Land(
        TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Jump/MM_Land.MM_Land"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> SlipLeft(
        TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Jog/MF_Unarmed_Jog_Left.MF_Unarmed_Jog_Left"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> SlipRight(
        TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Jog/MF_Unarmed_Jog_Right.MF_Unarmed_Jog_Right"));
    static ConstructorHelpers::FObjectFinderOptional<UAnimSequence> AcademyStepLeft(
        TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_AcademyCounterStepLeft.MM_AcademyCounterStepLeft"), LOAD_Quiet | LOAD_NoWarn);
    static ConstructorHelpers::FObjectFinderOptional<UAnimSequence> AcademyStepRight(
        TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_AcademyCounterStepRight.MM_AcademyCounterStepRight"), LOAD_Quiet | LOAD_NoWarn);
    static ConstructorHelpers::FClassFinder<URiverlightKineticLedgeAnimInstance> KineticLedgeGraph(
        TEXT("/Game/Riverlight/Kinetic/Animation/ABP_KineticUnarmed"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> WallRunGait(
        TEXT("/Game/Riverlight/Kinetic/Animation/AS_KineticWallRun.AS_KineticWallRun"));
    JabPose = Punch.Object;
    KickPose = Roundhouse.Object;
    GuardPose = Guard.Object;
    static ConstructorHelpers::FObjectFinderOptional<UAnimSequence> AcademyGuard(
        TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_AcademyUnarmedGuard.MM_AcademyUnarmedGuard"), LOAD_Quiet | LOAD_NoWarn);
    AcademyGuardPose = AcademyGuard.Get();
    LightResponse = Light.Object;
    HeavyResponse = Heavy.Object;
    BackResponse = Back.Object;
    LandPose = Land.Object;
    CounterSlipLeft = SlipLeft.Object;
    CounterSlipRight = SlipRight.Object;
    static ConstructorHelpers::FObjectFinderOptional<UAnimSequence> Retreat(
        TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_RelayStandardRetreatStep.MM_RelayStandardRetreatStep"),
        LOAD_Quiet | LOAD_NoWarn);
    StandardRetreatPose = Retreat.Get();
    static ConstructorHelpers::FObjectFinder<UAnimSequence> RelayVault(
        TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_RelayLowVault.MM_RelayLowVault"), LOAD_Quiet | LOAD_NoWarn);
    RelayVaultPose = RelayVault.Object;
    static ConstructorHelpers::FObjectFinder<UAnimSequence> RelaySideThrow(
        TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_RelaySideThrow.MM_RelaySideThrow"), LOAD_Quiet | LOAD_NoWarn);
    static ConstructorHelpers::FObjectFinder<UAnimSequence> RelaySideFall(
        TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_RelaySideFall.MM_RelaySideFall"), LOAD_Quiet | LOAD_NoWarn);
    RelaySideThrowPose = RelaySideThrow.Object;
    RelaySideFallPose = RelaySideFall.Object;
    static ConstructorHelpers::FObjectFinder<UAnimSequence> RelaySideThrowLeft(
        TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_RelaySideThrowLeft.MM_RelaySideThrowLeft"), LOAD_Quiet | LOAD_NoWarn);
    static ConstructorHelpers::FObjectFinder<UAnimSequence> RelaySideFallLeft(
        TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_RelaySideFallLeft.MM_RelaySideFallLeft"), LOAD_Quiet | LOAD_NoWarn);
    RelaySideThrowLeftPose = RelaySideThrowLeft.Object;
    RelaySideFallLeftPose = RelaySideFallLeft.Object;
    AcademyCounterStepLeft = AcademyStepLeft.Get();
    AcademyCounterStepRight = AcademyStepRight.Get();
    KineticLedgeAnimClass = KineticLedgeGraph.Class;
    KineticWallRunGait = WallRunGait.Object;

}

void ARiverlightDojoFighter::BeginPlay()
{
    Super::BeginPlay();
    GetCharacterMovement()->AddTickPrerequisiteComponent(FootworkDrive);
    AddTickPrerequisiteComponent(GetMesh());
    NeutralMeshLocation = GetMesh()->GetRelativeLocation();
    NeutralMeshRotation = GetMesh()->GetRelativeRotation().Quaternion();
    NeutralMeshScale = GetMesh()->GetRelativeScale3D();
    ApplyPracticeColor();
}

void ARiverlightDojoFighter::EnableAcademyViewModes(bool bTrackedHands, bool bRequestHeadset)
{
    if (AcademyView || !IsLocallyControlled() || GetNetMode() != NM_Standalone)
    {
        return;
    }
    AcademyView = NewObject<URiverlightAcademyView>(this, TEXT("AcademyViewModes"), RF_Transient);
    AddInstanceComponent(AcademyView);
    AcademyView->RegisterComponent();
    AcademyView->Initialize(*this, bTrackedHands, bRequestHeadset);
}

void ARiverlightDojoFighter::CalcCamera(float DeltaSeconds, FMinimalViewInfo& OutView)
{
    if (!AcademyView || !AcademyView->TryGetCloseView(DeltaSeconds, OutView))
    {
        Super::CalcCamera(DeltaSeconds, OutView);
        if (bLiveCameraShoulderSearch && (!DojoFlight || !DojoFlight->IsInFlight()))
        {
            ResolveLiveCourtyardCamera(DeltaSeconds, OutView);
        }
    }
}

void ARiverlightDojoFighter::ResolveLiveCourtyardCamera(float DeltaSeconds, FMinimalViewInfo& View)
{
    const FRotator Aim = Boom->GetTargetRotation();
    const FVector Origin = Boom->GetComponentLocation() + Boom->TargetOffset;
    const double PreferredSide = Boom->SocketOffset.Y;
    const double PreferredArm = Boom->TargetArmLength;
    const FVector Chest = GetMesh()->GetBoneLocation(TEXT("spine_03"));
    const FVector Head = GetMesh()->GetBoneLocation(TEXT("head"));
    const FCollisionQueryParams Params(SCENE_QUERY_STAT(LiveCourtyardCamera), false, this);
    const FCollisionShape CameraProbe = FCollisionShape::MakeSphere(Boom->ProbeSize);
    const FCollisionShape SightProbe = FCollisionShape::MakeSphere(3.f);
    struct FCandidate
    {
        FVector Endpoint;
        double Arm;
        double Side;
        FHitResult BodyHit;
        FHitResult ChestHit;
        FHitResult HeadHit;

        bool IsClear() const
        {
            return !BodyHit.bBlockingHit && !ChestHit.bBlockingHit && !HeadHit.bBlockingHit;
        }

        int32 VisiblePoints() const
        {
            return int32(!ChestHit.bBlockingHit) + int32(!HeadHit.bBlockingHit);
        }
    };
    const auto Evaluate = [&](double Arm, double Side)
    {
        FVector Socket = Boom->SocketOffset;
        Socket.Y = Side;
        const FVector Desired = Origin - Aim.Vector() * Arm + FRotationMatrix(Aim).TransformVector(Socket);
        FCandidate Candidate{Desired, Arm, Side, {}, {}, {}};
        GetWorld()->SweepSingleByChannel(Candidate.BodyHit, Origin, Desired, FQuat::Identity,
            Boom->ProbeChannel, CameraProbe, Params);
        if (Candidate.BodyHit.bStartPenetrating)
        {
            // A restored frame can overlap the lifted pivot. Try the same body probe
            // from the subject before accepting a camera against that frame.
            GetWorld()->SweepSingleByChannel(Candidate.BodyHit, Chest, Desired, FQuat::Identity,
                Boom->ProbeChannel, CameraProbe, Params);
        }
        if (Candidate.BodyHit.bBlockingHit)
        {
            Candidate.Endpoint = Candidate.BodyHit.Location;
        }
        // The lifted arm pivot can clear a post that hides the animated subject below it.
        GetWorld()->SweepSingleByChannel(Candidate.ChestHit, Candidate.Endpoint, Chest, FQuat::Identity,
            Boom->ProbeChannel, SightProbe, Params);
        GetWorld()->SweepSingleByChannel(Candidate.HeadHit, Candidate.Endpoint, Head, FQuat::Identity,
            Boom->ProbeChannel, SightProbe, Params);
        return Candidate;
    };

    const FCandidate Preferred = Evaluate(PreferredArm, PreferredSide);
    FCandidate Target = Preferred;
    const auto Consider = [&](double Arm, double Side)
    {
        const FCandidate Candidate = Evaluate(Arm, Side);
        if (Candidate.BodyHit.bStartPenetrating)
        {
            return;
        }
        const auto Score = [&](const FCandidate& Choice)
        {
            const double Distance = FVector::DotProduct(Origin - Choice.Endpoint, Aim.Vector());
            return Choice.VisiblePoints() * 1000.0 + FMath::Clamp(Distance, 0.0, PreferredArm)
                + (Choice.IsClear() ? 500.0 : 0.0);
        };
        if (Target.BodyHit.bStartPenetrating || Score(Candidate) > Score(Target))
        {
            Target = Candidate;
        }
    };
    if (!Preferred.IsClear() && !Preferred.BodyHit.bStartPenetrating)
    {
        for (double Side : {PreferredSide * 0.5, 0.0, -PreferredSide * 0.5, -PreferredSide,
            PreferredSide * 2, -PreferredSide * 2})
        {
            Consider(PreferredArm, Side);
            if (Target.IsClear())
            {
                break;
            }
        }
        for (double Arm : {360.0, 240.0, 155.0})
        {
            if (Target.IsClear())
            {
                break;
            }
            Consider(Arm, 0.0);
            Consider(Arm, PreferredSide * 0.5);
            Consider(Arm, -PreferredSide * 0.5);
        }
    }

    FCandidate Actual = Target;
    const double Arm = FMath::FInterpTo(LiveCameraArm, Target.Arm, DeltaSeconds, 9.0);
    const double Side = FMath::FInterpTo(LiveCameraShoulder, Target.Side, DeltaSeconds, 9.0);
    if (!Target.BodyHit.bStartPenetrating
        && (!FMath::IsNearlyEqual(Arm, Target.Arm, 0.1) || !FMath::IsNearlyEqual(Side, Target.Side, 0.1)))
    {
        const FCandidate Smoothed = Evaluate(Arm, Side);
        if (!Smoothed.BodyHit.bBlockingHit && Smoothed.VisiblePoints() >= Target.VisiblePoints())
        {
            Actual = Smoothed;
        }
    }
    LiveCameraArm = Actual.Arm;
    LiveCameraShoulder = Actual.Side;
    View.Location = Actual.Endpoint;

    static const bool bReport = FParse::Param(FCommandLine::Get(), TEXT("RiverlightCourtyardCameraDiagnostics"));
    if (bReport && GetWorld()->GetTimeSeconds() >= NextLiveCameraReport)
    {
        NextLiveCameraReport = GetWorld()->GetTimeSeconds() + 0.5;
        const FHitResult& PreferredHit = Preferred.BodyHit.bBlockingHit ? Preferred.BodyHit
            : Preferred.ChestHit.bBlockingHit ? Preferred.ChestHit : Preferred.HeadHit;
        const FVector Local = Aim.UnrotateVector(View.Location - Origin);
        UE_LOG(LogRiverlightDojo, Display, TEXT("[RiverlightCourtyardCamera] blocker_component=%s preferred_component=%s preferred_chest_component=%s preferred_head_component=%s chest_component=%s head_component=%s chest_visible=%d head_visible=%d corrected=%d pivot_penetrating=%d arm_cm=%.1f shoulder_cm=%.1f target_arm_cm=%.1f target_shoulder_cm=%.1f"),
            *GetNameSafe(Actual.BodyHit.GetComponent()), *GetNameSafe(PreferredHit.GetComponent()),
            *GetNameSafe(Preferred.ChestHit.GetComponent()), *GetNameSafe(Preferred.HeadHit.GetComponent()),
            *GetNameSafe(Actual.ChestHit.GetComponent()), *GetNameSafe(Actual.HeadHit.GetComponent()),
            !Actual.ChestHit.bBlockingHit, !Actual.HeadHit.bBlockingHit, Actual.BodyHit.bBlockingHit,
            Actual.BodyHit.bStartPenetrating, Boom->SocketOffset.X - Local.X, Local.Y, Target.Arm, Target.Side);
    }
}

void ARiverlightDojoFighter::PossessedBy(AController* NewController)
{
    Super::PossessedBy(NewController);
    if (NewController)
    {
        FootworkDrive->AddTickPrerequisiteActor(NewController);
        const bool bLunar = ARiverlightLunarCombat::IsEnabled(*GetWorld());
        const bool bAcademyFlight = GetWorld()->GetMapName().EndsWith(TEXT("AcademyDojo"))
            && (FParse::Param(FCommandLine::Get(), TEXT("RiverlightAcademyAscent"))
                || FParse::Param(FCommandLine::Get(), TEXT("RiverlightAcademyLaunchPursuit"))
                || FParse::Param(FCommandLine::Get(), TEXT("RiverlightKineticTraining"))
                || FParse::Param(FCommandLine::Get(), TEXT("RiverlightAcademyProjectedSlash"))
                || FParse::Param(FCommandLine::Get(), TEXT("RiverlightAcademyPressure"))
                || FParse::Param(FCommandLine::Get(), TEXT("RiverlightAcademyWater")));
        if (!DojoFlight && GetNetMode() == NM_Standalone && NewController->IsLocalPlayerController() && (bAcademyFlight || bLunar))
        {
            DojoFlight = NewObject<URiverlightDojoFlight>(this, TEXT("AcademyFlight"), RF_Transient);
            AddInstanceComponent(DojoFlight);
            DojoFlight->RegisterComponent();
            GetCharacterMovement()->AddTickPrerequisiteComponent(DojoFlight);
            if (bLunar)
            {
                SetLunarCombatStance(nullptr);
            }
        }
        if (DojoFlight)
        {
            DojoFlight->AddTickPrerequisiteActor(NewController);
        }
    }
    TryUseIronreed(NewController);
}

void ARiverlightDojoFighter::UnPossessed()
{
    ClearKineticGuardResponse(TEXT("unpossessed"));
    EndProjectedAttack(TEXT("unpossessed"));
    if (AController* OldController = GetController())
    {
        FootworkDrive->RemoveTickPrerequisiteActor(OldController);
        if (DojoFlight)
        {
            DojoFlight->ResetFlight();
            DojoFlight->RemoveTickPrerequisiteActor(OldController);
        }
    }
    CancelSparringClinch(TEXT("unpossessed"));
    ClearDojoMovement();
    if (!ARiverlightLunarCombat::IsEnabled(*GetWorld()))
    {
        if (IsValid(IronreedAppearance))
        {
            IronreedAppearance->Detach();
        }
        IronreedAppearance = nullptr;
    }
    Super::UnPossessed();
}

void ARiverlightDojoFighter::EnterAcademyFlightPose()
{
    EndProjectedAttack(TEXT("takeoff"));
    StopJumping();
    ConsumeMovementInputVector();
    ClearDojoMovement();
    Stop = {};
    Reversal = {};
    MovePeakSpeed = 0.f;
    JumpPeak = 0.0;
    StopPose(0.10f);
    SetFootworkLean(0.f, 0.f);
    SetLocomotionFootIK(false);
}

void ARiverlightDojoFighter::ExitAcademyFlightPose()
{
    BufferedKineticAirStrike.Reset();
    EndProjectedAttack(TEXT("landing"));
    if (UAnimInstance* Animation = GetMesh()->GetAnimInstance())
    {
        Animation->StopAllMontages(0.10f);
    }
    SetLocomotionFootIK(true);
    ApplyFootworkMeshPose();
    Phase = Health > 0 ? EPhase::Ready : EPhase::Down;
    RefreshGuardPose();
}

void ARiverlightDojoFighter::SetAcademyAirHealth(int32 NewHealth)
{
    if (DojoFlight && HasAuthority())
    {
        const bool bHit = NewHealth < Health;
        Health = FMath::Clamp(NewHealth, 0, 100);
        if (bHit)
        {
            EndProjectedAttack(TEXT("hit"));
        }
    }
}

bool ARiverlightDojoFighter::GetAcademyVisibleHand(FVector& Out) const
{
    return IsValid(IronreedAppearance) && IronreedAppearance->TryGetBoneLocation(IronreedHand, Out);
}

bool ARiverlightDojoFighter::HasIronreedAppearance() const
{
    return IsValid(IronreedAppearance) && IronreedAppearance->IsShowing();
}

float ARiverlightDojoFighter::SampleKickContactPose(float DeltaSeconds, FVector& OutWorldTarget) const
{
    if (Phase != EPhase::Striking || ActiveStrike != ERiverlightDojoStrike::RoundKick)
    {
        return 0.0f;
    }
    const FStrikeTiming& Kick = Timing(ActiveStrike);
    const float Seconds = PhaseSeconds + DeltaSeconds;
    const float Weight = FMath::SmoothStep(0.065f, Kick.ActiveFrom - 0.02f, Seconds)
        * (1.0f - FMath::SmoothStep(Kick.ActiveUntil, Kick.ActiveUntil + 0.105f, Seconds));
    if (Weight > UE_SMALL_NUMBER)
    {
        OutWorldTarget = GetMesh()->GetBoneLocation(FName(Kick.Limb));
    }
    return Weight;
}

void ARiverlightDojoFighter::TryUseIronreed(AController* NewController)
{
    if (IsValid(IronreedAppearance) || GetNetMode() != NM_Standalone || !NewController || !NewController->IsPlayerController()
        || (!GetWorld()->GetMapName().EndsWith(TEXT("AcademyDojo")) && !ARiverlightLunarCombat::IsEnabled(*GetWorld()))
        || !FParse::Param(FCommandLine::Get(), TEXT("RiverlightIronreed")))
    {
        return;
    }

    IronreedAppearance = URiverlightVRoidAppearance::AttachTo(*this);
}

bool ARiverlightDojoFighter::CanFollowRisingLaunch() const
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
    const bool bLever = ActiveStrike == ERelayStrike::RelayTapLeverUppercut && Opponent && Court
        && Court->IsOrdinaryPursuitPair(*this, *Opponent) && !bLastBlocked;
    const bool bLaunchPhase = Phase == EPhase::Striking || (bKineticAirCombat && Phase == EPhase::Ready);
    return bLaunchPursuit && !bGuardHeld && !bSparringSuspended
        && (!bCourtyardPursuit || (!IsClinchBusy() && CourtyardLaunchReceiver.Get() == Opponent.Get()))
        && bLaunchPhase && (ActiveStrike == ERiverlightDojoStrike::RisingHand || bLever)
        && bStrikeLanded && Opponent && Opponent->IsRisingAirborneReaction()
        && (!bKineticAirCombat || (!bKineticPursuitSpent && Opponent->HasKineticAirWindow()))
        && GetCharacterMovement()->IsMovingOnGround() && GetCharacterMovement()->CurrentFloor.IsWalkableFloor();
}

void ARiverlightDojoFighter::EnableKineticAirCombat()
{
    if (HasAuthority() && GetNetMode() == NM_Standalone)
    {
        bKineticAirCombat = bLaunchPursuit = true;
        bKineticGuardResponse = FParse::Param(FCommandLine::Get(), TEXT("RiverlightKineticGuardResponse"));
    }
}

bool ARiverlightDojoFighter::TryKineticAirFinisher()
{
    if (!bKineticAirCombat || !DojoFlight || !DojoFlight->IsInFlight())
    {
        return false;
    }
    TryStrike(ERiverlightDojoStrike::AirFinisher);
    return true;
}

bool ARiverlightDojoFighter::HasKineticAirWindow() const
{
    return bKineticAirCombat && Health > 0 && IsRisingAirborneReaction() && !bKineticFinisherLanded
        && KineticLaunchAt >= 0.0 && GetWorld()->GetTimeSeconds() - KineticLaunchAt < KineticAirWindowSeconds;
}

bool ARiverlightDojoFighter::CanKineticFollowup(ERiverlightDojoStrike Strike) const
{
    return Opponent && (!bCourtyardPursuit || CourtyardLaunchReceiver.Get() == Opponent.Get())
        && Opponent->HasKineticAirWindow()
        && (Strike == ERiverlightDojoStrike::AirFinisher ? Opponent->KineticAirLinks > 0
            : Opponent->KineticAirLinks < (bCourtyardPursuit ? 1 : KineticMaxAirLinks));
}

void ARiverlightDojoFighter::TickKineticAirBuffer()
{
    if (!BufferedKineticAirStrike)
    {
        return;
    }
    const bool bValidTarget = CanKineticFollowup(*BufferedKineticAirStrike);
    if (GetWorld()->GetTimeSeconds() > KineticAirBufferUntil || DojoFlight->IsLanding() || !bValidTarget)
    {
        const TCHAR* Reason = DojoFlight->IsLanding() ? TEXT("landing") : !bValidTarget ? TEXT("air_window") : TEXT("time");
        BufferedKineticAirStrike.Reset();
        LogKineticCombat(TEXT("buffer_expired"), FString::Printf(TEXT("reason=%s"), Reason));
    }
    else if (Phase == EPhase::Ready && DojoFlight->CanStrikeDuringPursuit())
    {
        const ERiverlightDojoStrike Strike = *BufferedKineticAirStrike;
        BufferedKineticAirStrike.Reset();
        LogKineticCombat(TEXT("buffer_consumed"), FString::Printf(TEXT("move=%s"),
            Strike == ERiverlightDojoStrike::AirFinisher ? TEXT("spike") : TEXT("air_jab")));
        TryStrike(Strike);
    }
}

FString ARiverlightDojoFighter::GetLaunchPursuitPrompt() const
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
    const auto* Receiver = CourtyardLaunchReceiver.Get();
    const bool bOrdinary = Receiver && Court && Court->IsOrdinaryPursuitPair(*this, *Receiver);
    if (CanFollowRisingLaunch())
    {
        return bOrdinary ? TEXT("Space / A / Cross or G Pursue the launched rival")
            : TEXT("G  Pursue the launched partner");
    }
    if (DojoFlight && DojoFlight->IsInFlight())
    {
        if (bCourtyardPursuit)
        {
            if (DojoFlight->IsLanding()) { return TEXT("Landing on the mat"); }
            if (CanKineticFollowup(ERiverlightDojoStrike::AirFinisher))
            {
                return bOrdinary ? TEXT("K / RB / R1 Spike Kick   |   G Land") : TEXT("K Spike kick   |   G Land");
            }
            if (CanKineticFollowup(ERiverlightDojoStrike::AirHand))
            {
                return bOrdinary ? TEXT("J / X / Square or 6 Air Hook   |   G Land") : TEXT("6 Air hook   |   G Land");
            }
            return bOrdinary ? TEXT("Automatic landing   |   G Land") : TEXT("G Land on the mat");
        }
        if (bKineticAirCombat)
        {
            if (CanKineticFollowup(ERiverlightDojoStrike::AirHand))
            {
                return Opponent->KineticAirLinks == 0 ? TEXT("J  Air jab") : TEXT("J  Air jab   |   K  Spike kick");
            }
            return CanKineticFollowup(ERiverlightDojoStrike::AirFinisher)
                ? TEXT("K  Spike kick") : TEXT("G  Land on the mat");
        }
        if (DojoFlight->CanStrikeDuringPursuit() && Opponent && Opponent->IsRisingAirborneReaction() && !Opponent->bPursuitFollowed)
        {
            return TEXT("Close the gap and press J");
        }
        return DojoFlight->IsTakingOff() ? TEXT("Close in on the partner") : TEXT("G  Land on the mat");
    }
    if (bPursuitCompleted)
    {
        return TEXT("Full exchange landed   |   R  Reset");
    }
    if (bPursuitTouchdown && Opponent && Opponent->bPursuitFollowed)
    {
        return TEXT("Step in and land a grounded jab");
    }
    return TEXT("Move into range and press I");
}

void ARiverlightDojoFighter::LogKineticCombat(const TCHAR* Event, const FString& Details) const
{
    const ARiverlightDojoFighter* Player = bRival ? Opponent.Get() : this;
    const ARiverlightDojoFighter* Rival = bRival ? this : Opponent.Get();
    if (!bKineticAirCombat || !Player || !Rival)
    {
        return;
    }
    const FVector PlayerLocation = Player->GetActorLocation();
    const FVector RivalLocation = Rival->GetActorLocation();
    UE_LOG(LogRiverlightDojo, Display,
        TEXT("[RiverlightKineticCombat] event=%s pawn_id=%u rival_id=%u sim_s=%.4f air_links=%d max_air_links=%d ")
        TEXT("player_airborne=%d rival_airborne=%d separation_cm=%.3f delta_z_cm=%.3f rival_hp=%d %s"),
        Event, Player->GetUniqueID(), Rival->GetUniqueID(), GetWorld()->GetTimeSeconds(), Rival->KineticAirLinks, Player->bCourtyardPursuit ? 1 : KineticMaxAirLinks,
        Player->DojoFlight && Player->DojoFlight->IsInFlight(), Rival->GetCharacterMovement()->IsFalling(),
        FVector::Dist2D(PlayerLocation, RivalLocation), RivalLocation.Z - PlayerLocation.Z, Rival->Health, *Details);
}

void ARiverlightDojoFighter::LogLaunchPursuit(const TCHAR* Event, const FString& Details) const
{
    const ARiverlightDojoFighter* Player = bRival ? Opponent.Get() : this;
    const ARiverlightDojoFighter* Rival = bRival ? this : Opponent.Get();
    if (!bLaunchPursuit || !Player || !Rival)
    {
        return;
    }
    const FVector PlayerPosition = Player->GetActorLocation();
    const FVector RivalPosition = Rival->GetActorLocation();
    const auto* RivalMovement = Rival->GetCharacterMovement();
    UE_LOG(LogRiverlightDojo, Display,
        TEXT("[RiverlightLaunchPursuit] event=%s pawn_id=%u rival_id=%u sim_s=%.4f player_airborne=%d rival_airborne=%d ")
        TEXT("player_x_cm=%.3f player_y_cm=%.3f player_z_cm=%.3f rival_x_cm=%.3f rival_y_cm=%.3f rival_z_cm=%.3f ")
        TEXT("rival_rise_cm=%.3f rival_hp=%d player_hp=%d %s"),
        Event, Player->GetUniqueID(), Rival->GetUniqueID(), GetWorld()->GetTimeSeconds(),
        Player->DojoFlight && Player->DojoFlight->IsInFlight(), RivalMovement->IsFalling(),
        PlayerPosition.X, PlayerPosition.Y, PlayerPosition.Z, RivalPosition.X, RivalPosition.Y, RivalPosition.Z,
        RivalPosition.Z - Rival->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - Rival->RisingFloorZ,
        Rival->Health, Player->Health, *Details);
}

double ARiverlightDojoFighter::LogIronreedContact(const FName& VisualBone, const TCHAR* MoveLabel, const TCHAR* SourceBone,
    float ContactSeconds, const FVector& SourceLimb, const FVector& VisualLimb, const FVector& SweepPoint) const
{
    const double ContactAlpha = SweepFraction(SweepPoint, PreviousLimb, SourceLimb);
    const FVector VisualPoint = FMath::Lerp(PreviousVisualLimb, VisualLimb, ContactAlpha);
    const FVector Offset = VisualPoint - SweepPoint;
    const double VisibleError = Offset.Size();
    const FString Move = FString(MoveLabel).Replace(TEXT(" "), TEXT("_"));
    UE_LOG(LogRiverlightDojo, Display,
        TEXT("[RiverlightIronreed] event=contact move=%s source_bone=%s visual_bone=%s contact_ms=%.1f visual_to_sweep_cm=%.3f ")
        TEXT("visual_dx_cm=%.3f visual_dy_cm=%.3f visual_dz_cm=%.3f visual_at_contact_cm=(%.3f,%.3f,%.3f) ")
        TEXT("manny_at_contact_cm=(%.3f,%.3f,%.3f) visual_bone_world_cm=(%.3f,%.3f,%.3f) manny_bone_world_cm=(%.3f,%.3f,%.3f)"),
        *Move, SourceBone, *VisualBone.ToString(), ContactSeconds * 1000.f, VisibleError,
        Offset.X, Offset.Y, Offset.Z, VisualPoint.X, VisualPoint.Y, VisualPoint.Z, SweepPoint.X, SweepPoint.Y, SweepPoint.Z,
        VisualLimb.X, VisualLimb.Y, VisualLimb.Z, SourceLimb.X, SourceLimb.Y, SourceLimb.Z);
    return VisibleError;
}

void ARiverlightDojoFighter::SetOpponent(ARiverlightDojoFighter* Other, bool bPracticeRival)
{
    if (!HasAuthority())
    {
        return;
    }
    if (Opponent != Other)
    {
        RevokeRelayGroupSweep();
        RunningKick = {};
        StandardDefense = {};
        GuardPressedAt = -1;
        CompletedNeriMissId = 0;
        CompletedNeriMissReceiver.Reset();
        RelayStepReceiver.Reset();
        RelayStepAttack.Reset();
        bCourtyardFocus = false;
        if (bCourtyardPursuit)
        {
            CourtyardLaunchReceiver.Reset();
        }
        RelayGuardReturn = {};
        RelayFormLinkAttack = 0;
        bRelayKickBranchRevoked = true;
        ClearKineticGuardResponse(TEXT("opponent_changed"));
        CancelSparringClinch(TEXT("opponent_changed"));
        if (RelayClinchStep.Action != 0 || IsAcademyClinchShovePractice()
            || (IsValid(Opponent) && Opponent->IsAcademyClinchShovePractice()))
        {
            CancelClinch(TEXT("opponent_changed"));
        }
    }
    if (Opponent.Get() != Other)
    {
        CloseStandardLandingChoice();
    }
    Opponent = Other;
    bRival = bPracticeRival;
    bSparringRoleAssigned = true;
    if (HasActorBegunPlay())
    {
        ApplyPracticeColor();
    }
    if (bNetworkSparring)
    {
        ConfigureSparringWardrobe();
        PublishSparring(TEXT("role"));
    }
}

void ARiverlightDojoFighter::EnableLiveCourtyardCombat()
{
    bLiveCourtyardCombat = true;
    if (!DojoFlight && IsPlayerControlled() && HasAuthority() && GetNetMode() == NM_Standalone)
    {
        bCourtyardPursuit = true;
        EnableKineticAirCombat();
        DojoFlight = NewObject<URiverlightDojoFlight>(this, TEXT("AcademyFlight"), RF_Transient);
        AddInstanceComponent(DojoFlight);
        DojoFlight->RegisterComponent();
        GetCharacterMovement()->AddTickPrerequisiteComponent(DojoFlight);
    }
    else if (!IsPlayerControlled())
    {
        EnableKineticAirCombat();
    }
    if (IsPlayerControlled())
    {
        Boom->TargetArmLength = 500.f;
        Boom->SocketOffset = LiveCourtyardCameraSocket;
        Camera->SetFieldOfView(88.f);
    }
}

FVector ARiverlightDojoFighter::GetCourtyardFocusBearing() const
{
    if (!bCourtyardFocus || !IsValid(Opponent) || Opponent->Health <= 0 || Health <= 0)
    {
        return FVector::ZeroVector;
    }
    const FVector Offset = Opponent->GetActorLocation() - GetActorLocation();
    return Offset.SizeSquared2D() <= FMath::Square(360.0) && FMath::Abs(Offset.Z) < 160.0
        ? Offset.GetSafeNormal2D() : FVector::ZeroVector;
}

bool ARiverlightDojoFighter::HasCourtyardFocus() const
{
    return !GetCourtyardFocusBearing().IsNearlyZero();
}

bool ARiverlightDojoFighter::ToggleCourtyardFocus()
{
    const bool bWasFocused = bCourtyardFocus;
    bCourtyardFocus = !bCourtyardFocus && IsLiveCourtyardPlayer()
        && !(DojoFlight && DojoFlight->IsInFlight()) && !IsClinchBusy();
    bCourtyardFocus = HasCourtyardFocus();
    if (bWasFocused != bCourtyardFocus)
    {
        RelayGuardReturn = {};
        RelayFormLinkAttack = 0;
        bRelayKickBranchRevoked = true;
    }
    if (bWasFocused && !bCourtyardFocus)
    {
        if (ActiveStrike == ERelayStrike::RelayTapLeverUppercut)
        {
            CourtyardLaunchReceiver.Reset();
            BufferedKineticAirStrike.Reset();
        }
        const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
        if (auto* Courtyard = Mode ? Mode->GetLiveCourtyard() : nullptr)
        {
            Courtyard->InvalidateFreeStrikeInput(*this);
        }
    }
    UE_LOG(LogRiverlightDojo, Display, TEXT("[RiverlightLiveCourtyard] event=focus enabled=%d rival=%s"),
        bCourtyardFocus, *GetNameSafe(Opponent.Get()));
    return bCourtyardFocus;
}

void ARiverlightDojoFighter::SetLunarCombatStance(ARiverlightDojoFighter* Partner)
{
    SetFreeTraversal(!Partner);
    SetOpponent(Partner, false);
    Boom->SetUsingAbsoluteRotation(Partner != nullptr);
    Boom->bUsePawnControlRotation = Partner == nullptr;
    Boom->TargetArmLength = Partner ? 466.f : 422.f;
    Boom->TargetOffset = FVector::ZeroVector;
    Boom->SocketOffset = Partner ? FVector(0, 133, 75) : FVector(0, 76, 51);
    if (!Partner)
    {
        Boom->SetRelativeRotation(FRotator::ZeroRotator);
    }
}

void ARiverlightDojoFighter::SetGroundSparId(FName Id)
{
    if (!HasAuthority() || bNetworkSparring || GetNetMode() != NM_Standalone || GroundSparId == Id)
    {
        return;
    }
    ResetGroundSparExchange();
    GroundSparId = Id;
}

void ARiverlightDojoFighter::SetGroundSparPracticeHealth(int32 StartingHealth)
{
    if (HasAuthority() && bRival && Phase == EPhase::Ready && !GroundSparId.IsNone())
    {
        Health = FMath::Clamp(StartingHealth, 1, 100);
    }
}

bool ARiverlightDojoFighter::CompletedNeriCheckMissed(uint32 AttackId, const ARiverlightDojoFighter& Receiver) const
{
    return AttackId != 0 && AttackId == GroundSparAttackId && AttackId == CompletedNeriMissId
        && CompletedNeriMissReceiver.Get() == &Receiver;
}

void ARiverlightDojoFighter::ResetGroundSparExchange()
{
    if (CompactBackstepMotion)
    {
        FinishCompactBackstep(TEXT("reset"));
    }
    StandardDefense = {};
    GuardPressedAt = -1;
    RevokeRelayGroupSweep();
    RelayGuardSweepCharge = {};
    RelayGuardSweepResponseRound = 0;
    RunningKick = {};
    GroundSparStrikeTarget.Reset();
    GroundSparCommittedTargetId = GroundSparLastAttackerId = NAME_None;
    CompletedNeriMissId = 0;
    CompletedNeriMissReceiver.Reset();
    GroundSparReceivedAttackId = 0;
}

bool ARiverlightDojoFighter::IsGroundSparTargetAvailable() const
{
    return !GroundSparId.IsNone() && Health > 0 && Phase != EPhase::Down && GetCharacterMovement()->IsMovingOnGround();
}

const TCHAR* ARiverlightDojoFighter::GetGroundSparTargetBlockReason() const
{
    if (GroundSparId.IsNone() || !HasAuthority() || bNetworkSparring || bRival || GetNetMode() != NM_Standalone)
    {
        return TEXT("inactive");
    }
    if (bCounterPractice || bRisingPractice || bClinchPractice || bFreeTraversal)
    {
        return TEXT("practice");
    }
    if (bEquipmentReady || Phase == EPhase::Equipment)
    {
        return TEXT("equipment");
    }
    if (Phase == EPhase::Striking)
    {
        return TEXT("strike");
    }
    if (Phase == EPhase::Reacting)
    {
        return TEXT("recovery");
    }
    if (bGuardHeld)
    {
        return TEXT("guard");
    }
    if (!AllowsMovement())
    {
        return TEXT("busy");
    }
    if (!GetCharacterMovement()->IsMovingOnGround() || !GetCharacterMovement()->CurrentFloor.IsWalkableFloor())
    {
        return TEXT("airborne");
    }
    return nullptr;
}

bool ARiverlightDojoFighter::TrySetGroundSparTarget(ARiverlightDojoFighter& Other)
{
    const FName Prior = IsValid(Opponent) ? Opponent->GroundSparId : NAME_None;
    const TCHAR* Reason = GetGroundSparTargetBlockReason();
    if (!Reason && (&Other == this || !IsValid(&Other) || Other.GetWorld() != GetWorld()
        || !Other.bRival || !Other.IsGroundSparTargetAvailable()))
    {
        Reason = TEXT("unavailable");
    }
    if (Reason)
    {
        UE_LOG(LogRiverlightDojo, Display,
            TEXT("[RiverlightGroundSpar] event=target_denied fighter_id=%s prior_target=%s target_id=%s reason=%s"),
            *GroundSparId.ToString(), *Prior.ToString(), *Other.GroundSparId.ToString(), Reason);
        return false;
    }

    Opponent = &Other;
    const FVector Bearing = Other.GetActorLocation() - GetActorLocation();
    UE_LOG(LogRiverlightDojo, Display,
        TEXT("[RiverlightGroundSpar] event=target_bound fighter_id=%s prior_target=%s target_id=%s bearing_deg=%.3f actor_yaw_deg=%.3f separation_cm=%.3f"),
        *GroundSparId.ToString(), *Prior.ToString(), *Other.GroundSparId.ToString(),
        Bearing.Rotation().Yaw, GetActorRotation().Yaw, Bearing.Size2D());
    return true;
}

void ARiverlightDojoFighter::SetGroundSparRivalPressure(bool bEnabled, float WarmupSeconds)
{
    if (GroundSparId.IsNone() || !HasAuthority() || !bRival || bNetworkSparring || bPressure == bEnabled)
    {
        return;
    }
    bPressure = bEnabled;
    if (bEnabled)
    {
        NextRivalAttack = GetWorld()->GetTimeSeconds() + FMath::Max(0.f, WarmupSeconds);
    }
}

void ARiverlightDojoFighter::EnableCompactStudentStyle()
{
    if (bCompactStudentStyle || !HasAuthority() || !bRival || GroundSparId.IsNone() || GetNetMode() != NM_Standalone)
    {
        return;
    }
    bCompactStudentStyle = true;
    UE_LOG(LogRiverlightDojo, Display,
        TEXT("[RiverlightNeri] event=style_active fighter_id=%s pawn_id=%u approach_input=%.2f opening=kick backstep_cm=%.3f"),
        *GroundSparId.ToString(), GetUniqueID(), CompactApproachInput, CompactBackstepDistanceCm);
}

void ARiverlightDojoFighter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ARiverlightDojoFighter, SparringSnapshot);
}

void ARiverlightDojoFighter::EnableNetworkSparring()
{
    if (!HasAuthority() || bNetworkSparring)
    {
        return;
    }
    bNetworkSparring = true;
    bRivalUsesKick = bPressure = false;
    GetCharacterMovement()->bRunPhysicsWithNoController = true;
    SetReplicates(true);
    SetReplicateMovement(true);
    SetNetUpdateFrequency(50.f);
    bAlwaysRelevant = true;
    if (bSparringRoleAssigned)
    {
        ConfigureSparringWardrobe();
    }
    PublishSparring(TEXT("enabled"));
}

void ARiverlightDojoFighter::SuspendNetworkSparring()
{
    if (!HasAuthority() || !bNetworkSparring || bSparringSuspended)
    {
        return;
    }
    const FString Cancelled = FString::Printf(TEXT("cancelled_strike=%d cancelled_reaction=%d cancelled_guard=%d"),
        Phase == EPhase::Striking, Phase == EPhase::Reacting, bGuardHeld);
    CancelSparringClinch(TEXT("suspended"));
    bSparringSuspended = true;
    bGuardHeld = bStrikeLanded = bContactFeedback = bLastBlocked = false;
    ClearDojoMovement();
    GetCharacterMovement()->StopMovementImmediately();
    StopPose(0.1f);
    SetLocomotionFootIK(true);
    SetFootworkLean(0.f, 0.f);
    Phase = Health > 0 ? EPhase::Ready : EPhase::Down;
    PhaseSeconds = 0;
    Reversal = {};
    Stop = {};
    bActivelyDriving = bWaitingForSettle = false;
    Feedback.Reset();
    FeedbackTime = -10;
    PublishSparring(TEXT("suspended"), Cancelled);
    LogSparring(TEXT("suspended"), Cancelled);
}

void ARiverlightDojoFighter::ConfigureSparringWardrobe()
{
    if (!bSparringRoleAssigned || bSparringDressed || GetNetMode() == NM_DedicatedServer)
    {
        return;
    }
    ApplyPracticeColor();
    DressRiverlightDojoFighter(*this, bRival ? ERiverlightDojoUniform::Rival : ERiverlightDojoUniform::Student);
    bSparringDressed = true;
}

double ARiverlightDojoFighter::SparringTime() const
{
    const AGameStateBase* State = GetWorld()->GetGameState();
    return State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

const TCHAR* ARiverlightDojoFighter::SparringPoseName(ESparringPose Pose)
{
    switch (Pose)
    {
        case ESparringPose::Guard: return TEXT("guard");
        case ESparringPose::Jab: return TEXT("jab");
        case ESparringPose::Kick: return TEXT("kick");
        case ESparringPose::Light: return TEXT("light");
        case ESparringPose::Heavy: return TEXT("heavy");
        case ESparringPose::Back: return TEXT("back");
        case ESparringPose::ClinchReach: return TEXT("clinch_reach");
        case ESparringPose::ClinchGrip: return TEXT("clinch_grip");
        case ESparringPose::ClinchBrace: return TEXT("clinch_brace");
        case ESparringPose::ClinchRelease: return TEXT("clinch_release");
        case ESparringPose::ClinchFlight: return TEXT("clinch_flight");
        case ESparringPose::ClinchLand: return TEXT("clinch_land");
        case ESparringPose::ClinchEscape: return TEXT("clinch_escape");
        default: return TEXT("none");
    }
}

ARiverlightDojoFighter::ESparringPose ARiverlightDojoFighter::IdentifySparringPose(const UAnimSequence* Sequence) const
{
    if (Sequence)
    {
        if (bNetworkSparring)
        {
            if (Phase == EPhase::ClinchReach && Sequence == JabPose.Get()) { return ESparringPose::ClinchReach; }
            if (Phase == EPhase::ClinchHeld && Sequence == GuardPose.Get()) { return ESparringPose::ClinchBrace; }
            if (Phase == EPhase::ClinchAir && Sequence == HeavyResponse.Get()) { return ESparringPose::ClinchFlight; }
            if (Phase == EPhase::ClinchLand && Sequence == LandPose.Get()) { return ESparringPose::ClinchLand; }
            if (Phase == EPhase::ClinchUnwind && Sequence == LightResponse.Get()) { return ESparringPose::ClinchEscape; }
        }
        if (Sequence == GuardPose.Get()) { return ESparringPose::Guard; }
        if (Sequence == JabPose.Get()) { return ESparringPose::Jab; }
        if (Sequence == KickPose.Get()) { return ESparringPose::Kick; }
        if (Sequence == LightResponse.Get()) { return ESparringPose::Light; }
        if (Sequence == HeavyResponse.Get()) { return ESparringPose::Heavy; }
        if (Sequence == BackResponse.Get()) { return ESparringPose::Back; }
    }
    return ESparringPose::None;
}

void ARiverlightDojoFighter::TrackSparringPose(ESparringPose Pose, float Rate, float Position)
{
    if (!HasAuthority() || !bNetworkSparring
        || (Pose == ESparringPose::None && SparringSnapshot.Pose == static_cast<uint8>(ESparringPose::None)))
    {
        return;
    }
    ++SparringSnapshot.PoseId;
    SparringSnapshot.Pose = static_cast<uint8>(Pose);
    SparringSnapshot.PoseRate = Rate;
    SparringSnapshot.PosePosition = Position;
    SparringSnapshot.PoseStartedAt = SparringTime();
    MulticastSparringPose(SparringSnapshot.PoseId, SparringSnapshot.Pose, Rate, SparringSnapshot.PoseStartedAt, Position);
}

void ARiverlightDojoFighter::PublishSparring(const TCHAR* Reason, const FString& Details)
{
    if (!HasAuthority() || !bNetworkSparring)
    {
        return;
    }
    ++SparringSnapshot.Sequence;
    SparringSnapshot.bEnabled = true;
    SparringSnapshot.bRoleAssigned = bSparringRoleAssigned;
    SparringSnapshot.bRival = bRival;
    SparringSnapshot.bGuardHeld = bGuardHeld;
    SparringSnapshot.bContact = bContactFeedback;
    SparringSnapshot.bBlocked = bLastBlocked;
    SparringSnapshot.bSuspended = bSparringSuspended;
    SparringSnapshot.bClinchInitiator = IsSparringClinchInitiator();
    SparringSnapshot.Health = Health;
    SparringSnapshot.Phase = static_cast<uint8>(Phase);
    SparringSnapshot.Feedback = Feedback;
    SparringSnapshot.FeedbackAt = SparringTime() - (GetWorld()->GetTimeSeconds() - FeedbackTime);
    SparringSnapshot.ContactPoint = ContactPoint;
    ForceNetUpdate();
    LogSparring(TEXT("authority"), FString::Printf(TEXT("reason=%s %s"), Reason, *Details));
}

void ARiverlightDojoFighter::OnRep_SparringSnapshot()
{
    if (!SparringSnapshot.bEnabled)
    {
        return;
    }
    bNetworkSparring = true;
    bSparringRoleAssigned = SparringSnapshot.bRoleAssigned;
    bRival = SparringSnapshot.bRival;
    bGuardHeld = SparringSnapshot.bGuardHeld;
    bContactFeedback = SparringSnapshot.bContact;
    bLastBlocked = SparringSnapshot.bBlocked;
    bSparringSuspended = SparringSnapshot.bSuspended;
    bClinchInitiator = SparringSnapshot.bClinchInitiator;
    Phase = static_cast<EPhase>(SparringSnapshot.Phase);
    Health = SparringSnapshot.Health;
    Feedback = SparringSnapshot.Feedback;
    FeedbackTime = GetWorld()->GetTimeSeconds() - FMath::Max(0.0, SparringTime() - SparringSnapshot.FeedbackAt);
    ContactPoint = SparringSnapshot.ContactPoint;
    if (auto* Animation = GetMesh()->GetAnimInstance())
    {
        Animation->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
    }
    ConfigureSparringWardrobe();
    ApplyReplicaPose(SparringSnapshot.PoseId, static_cast<ESparringPose>(SparringSnapshot.Pose),
        SparringSnapshot.PoseRate, SparringSnapshot.PoseStartedAt, SparringSnapshot.PosePosition);
    if (bSparringRoleAssigned)
    {
        LogSparring(TEXT("replica"));
    }
}

void ARiverlightDojoFighter::MulticastSparringPose_Implementation(uint32 PoseId, uint8 Pose, float Rate, double StartedAt, float Position)
{
    if (!HasAuthority() && bSparringRoleAssigned)
    {
        ApplyReplicaPose(PoseId, static_cast<ESparringPose>(Pose), Rate, StartedAt, Position);
    }
}

void ARiverlightDojoFighter::ApplyReplicaPose(uint32 PoseId, ESparringPose Pose, float Rate, double StartedAt, float Position)
{
    UAnimInstance* Animation = GetMesh()->GetAnimInstance();
    if (PoseId <= LastReplicaPose || !bSparringRoleAssigned || !Animation)
    {
        return;
    }
    LastReplicaPose = PoseId;
    UAnimSequence* Sequence = nullptr;
    float BlendIn = 0.045f;
    float BlendOut = 0.10f;
    switch (Pose)
    {
        case ESparringPose::Guard: Sequence = GuardPose; BlendIn = 0.10f; break;
        case ESparringPose::Jab: Sequence = JabPose; BlendIn = 0.085f; break;
        case ESparringPose::Kick: Sequence = KickPose; BlendIn = 0.085f; break;
        case ESparringPose::Light: Sequence = LightResponse; break;
        case ESparringPose::Heavy: Sequence = HeavyResponse; break;
        case ESparringPose::Back: Sequence = BackResponse; break;
        case ESparringPose::ClinchReach:
        case ESparringPose::ClinchGrip:
        case ESparringPose::ClinchRelease: Sequence = JabPose; BlendIn = 0.10f; BlendOut = 0.12f; break;
        case ESparringPose::ClinchBrace: Sequence = GuardPose; BlendIn = 0.10f; BlendOut = 0.12f; break;
        case ESparringPose::ClinchFlight: Sequence = HeavyResponse; BlendIn = 0.05f; BlendOut = 0.12f; break;
        case ESparringPose::ClinchLand: Sequence = LandPose; BlendIn = 0.04f; BlendOut = 0.11f; break;
        case ESparringPose::ClinchEscape: Sequence = LightResponse; BlendIn = 0.07f; BlendOut = 0.12f; break;
        default: break;
    }

    const bool bClinch = Pose >= ESparringPose::ClinchReach;
    const bool bLoop = Pose == ESparringPose::Guard || Pose == ESparringPose::ClinchBrace;
    const bool bHold = Pose == ESparringPose::ClinchGrip;
    const double Age = FMath::Max(0.0, SparringTime() - StartedAt);
    const float ClipOffset = Position + (bHold ? 0.f : static_cast<float>(Age * Rate));
    const bool bPlayable = Sequence && (bLoop || bHold || ClipOffset < Sequence->GetPlayLength() - 0.01f);
    Animation->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
    SetLocomotionFootIK((Pose != ESparringPose::Kick && Pose != ESparringPose::ClinchFlight) || !bPlayable);
    if (bPlayable)
    {
        // The grip and release use the existing montage when present. This keeps the blend weight
        // and avoids re-blending onto the same clip at the hand contact.
        const bool bReuseClinchJab = (bHold || Pose == ESparringPose::ClinchRelease)
            && CurrentPose && Animation->Montage_IsActive(CurrentPose)
            && (LastReplicaPoseKind == ESparringPose::ClinchReach || LastReplicaPoseKind == ESparringPose::ClinchGrip);
        if (!bReuseClinchJab)
        {
            PlayPose(Sequence, Rate, BlendIn, BlendOut, bLoop);
        }
        if (CurrentPose)
        {
            if (Pose == ESparringPose::ClinchBrace)
            {
                Animation->Montage_SetPosition(CurrentPose, FMath::Fmod(ClipOffset, Sequence->GetPlayLength()));
            }
            else if (!bLoop && (bClinch || ClipOffset > 0.001f))
            {
                Animation->Montage_SetPosition(CurrentPose, ClipOffset);
            }
            if (bHold)
            {
                Animation->Montage_Pause(CurrentPose);
            }
            else if (bReuseClinchJab)
            {
                Animation->Montage_Resume(CurrentPose);
            }
        }
    }
    else
    {
        StopPose(0.10f);
    }
    LastReplicaPoseKind = Pose;
    FString Details = FString::Printf(TEXT("played=%d clip=%s applied_pose=%s applied_pose_id=%u age_ms=%.2f"),
        bPlayable && CurrentPose != nullptr, *GetNameSafe(Sequence), SparringPoseName(Pose), PoseId, Age * 1000.0);
    if (bClinch && CurrentPose)
    {
        Details += FString::Printf(TEXT(" clip_position_s=%.5f paused=%d"), Animation->Montage_GetPosition(CurrentPose),
            Animation->Montage_IsActive(CurrentPose) && !Animation->Montage_IsPlaying(CurrentPose));
    }
    LogSparring(TEXT("replica_pose"), Details);
}

void ARiverlightDojoFighter::SampleSparringMotion()
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (bNetworkSparring && bSparringRoleAssigned && Now >= NextSparringMotion)
    {
        NextSparringMotion = Now + 0.15;
        LogSparring(TEXT("motion"), FString::Printf(TEXT("source=%s"), HasAuthority() ? TEXT("authority") : TEXT("replica")));
        if (IsClinchBusy())
        {
            const auto* Animation = GetMesh()->GetAnimInstance();
            const bool bMontageActive = Animation && CurrentPose && Animation->Montage_IsActive(CurrentPose);
            const FVector Hand = GetMesh()->GetSocketTransform(FName(TEXT("hand_r")), RTS_Component).GetLocation();
            LogSparring(TEXT("clinch_pose"), FString::Printf(
                TEXT("source=%s initiator=%d clip_position_s=%.5f paused=%d montage_active=%d lean_pitch_deg=%.3f lean_roll_deg=%.3f hand_x_cm=%.3f hand_y_cm=%.3f hand_z_cm=%.3f"),
                HasAuthority() ? TEXT("authority") : TEXT("replica"), bClinchInitiator,
                bMontageActive ? Animation->Montage_GetPosition(CurrentPose) : 0.0,
                bMontageActive && !Animation->Montage_IsPlaying(CurrentPose), bMontageActive,
                LeanPitch, LeanRoll, Hand.X, Hand.Y, Hand.Z));
        }
    }
}

void ARiverlightDojoFighter::LogSparring(const TCHAR* Event, const FString& Details) const
{
    const FVector Location = GetActorLocation();
    const FVector Velocity = GetVelocity();
    UE_LOG(LogRiverlightDojo, Display,
        TEXT("Riverlight sparring_fighter event=%s role=%s sequence=%u pose_id=%u phase=%s pose=%s guard=%d hp=%d contact=%d blocked=%d suspended=%d x_cm=%.3f y_cm=%.3f z_cm=%.3f vx_cm_s=%.3f vy_cm_s=%.3f speed_cm_s=%.3f server_s=%.6f %s"),
        Event, bSparringRoleAssigned ? (bRival ? TEXT("B") : TEXT("A")) : TEXT("none"), SparringSnapshot.Sequence,
        SparringSnapshot.PoseId, PhaseName(), SparringPoseName(static_cast<ESparringPose>(SparringSnapshot.Pose)), bGuardHeld, Health,
        bContactFeedback, bLastBlocked, bSparringSuspended, Location.X, Location.Y, Location.Z, Velocity.X, Velocity.Y,
        Velocity.Size2D(), SparringTime(), *Details);
}

void ARiverlightDojoFighter::ApplyPracticeColor()
{
    if (UMaterialInstanceDynamic* Color = GetMesh()->CreateDynamicMaterialInstance(0))
    {
        Color->SetVectorParameterValue(TEXT("Paint Tint"), bRival ? FLinearColor(0.78f, 0.22f, 0.13f)
            : FLinearColor(0.12f, 0.63f, 0.57f));
    }
}

bool ARiverlightDojoFighter::AllowsMovement() const
{
    return (!DojoFlight || !DojoFlight->IsInFlight()) && Phase == EPhase::Ready && !bGuardHeld && !bSparringSuspended
        && !bDojoCrouchHeld && !IsCrouched() && DojoCrouchAlpha <= 0.01f;
}

void ARiverlightDojoFighter::EnableKineticTraversal(bool bUseExperimentalPose)
{
    if (!KineticTraversal && !bRival && GetNetMode() == NM_Standalone)
    {
        KineticTraversal = NewObject<URiverlightKineticTraversal>(this, TEXT("KineticTraversal"), RF_Transient);
        JumpMaxCount = 2;
        const bool bLedgePlant = FParse::Param(FCommandLine::Get(), TEXT("RiverlightKineticLedgePose"));
        const bool bWallPose = FParse::Param(FCommandLine::Get(), TEXT("RiverlightKineticWallRunPose"));
        if (bUseExperimentalPose && (bLedgePlant || bWallPose))
        {
            if (KineticLedgeAnimClass)
            {
                GetMesh()->SetAnimInstanceClass(KineticLedgeAnimClass);
                if (bLedgePlant)
                {
                    KineticTraversal->EnableLedgePlant();
                }
                if (bWallPose && KineticWallRunGait && !KineticWallRunGait->HasRootMotion())
                {
                    KineticTraversal->EnableWallRunPose();
                }
            }
            UE_LOG(LogRiverlightDojo, Display, TEXT("[RiverlightKineticLedgePose] event=setup pawn_id=%u enabled=%d graph=%s"),
                GetUniqueID(), KineticLedgeAnimClass != nullptr, *GetNameSafe(KineticLedgeAnimClass.Get()));
        }
    }
}

bool ARiverlightDojoFighter::GetKineticLedgePlant(FRiverlightLedgePlantTargets& Targets) const
{
    return KineticTraversal && (KineticTraversal->SampleLedgePlant(Targets) || KineticTraversal->SampleWallPalm(Targets));
}

void ARiverlightDojoFighter::SetKineticWallRunGait(bool bRunning)
{
    if (bRunning)
    {
        if (KineticWallRunGait && !KineticWallRunGait->HasRootMotion())
        {
            PlayPose(KineticWallRunGait, 1.15f, 0.08f, 0.12f, true);
            KineticWallRunMontage = CurrentPose.Get();
        }
    }
    else if (KineticWallRunMontage.IsValid())
    {
        if (KineticWallRunMontage.Get() == CurrentPose.Get())
        {
            StopPose(0.12f);
        }
        KineticWallRunMontage.Reset();
    }
}

void ARiverlightDojoFighter::RecordKineticLedgePlant()
{
    FRiverlightLedgePlantTargets Targets;
    if (!GetKineticLedgePlant(Targets))
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now < NextLedgePlantSampleAt)
    {
        return;
    }
    NextLedgePlantSampleAt = Now + 0.035;
    FVector Left, Right;
    const bool bIronreed = IsValid(IronreedAppearance) && IronreedAppearance->IsShowing();
    if (Targets.Hands != ERiverlightLedgeHands::Both)
    {
        const bool bLeft = Targets.Hands == ERiverlightLedgeHands::Left;
        FVector Palm;
        const bool bMeasured = bIronreed ? IronreedAppearance->TryGetLedgePalm(bLeft, Palm)
            : TryGetRiverlightRenderedLedgePalm(*GetMesh(), ERiverlightLedgeRig::Manny, bLeft, Palm);
        FVector Head = FVector::ZeroVector;
        const bool bHeadMeasured = bIronreed ? IronreedAppearance->TryGetBoneLocation(FName(TEXT("J_Bip_C_Head")), Head)
            : GetMesh()->GetBoneIndex(FName(TEXT("head"))) != INDEX_NONE;
        if (bHeadMeasured && !bIronreed)
        {
            Head = GetMesh()->GetBoneLocation(FName(TEXT("head")));
        }
        const auto* Animation = GetMesh()->GetAnimInstance();
        if (bMeasured && bHeadMeasured && Animation && KineticWallRunMontage.IsValid())
        {
            const FVector Root = GetMesh()->GetSocketTransform(FName(TEXT("root")), RTS_Component).GetLocation();
            const FVector PalmTarget = bLeft ? Targets.LeftPalm : Targets.RightPalm;
            UE_LOG(LogRiverlightDojo, Display, TEXT("[RiverlightKineticLedgePose] event=wall_palm pawn_id=%u rig=%s hand=%s sim_s=%.4f ")
                TEXT("blend=%.3f error_cm=%.3f head_marker_clearance_cm=%.3f speed_cm_s=%.3f clip_s=%.4f root_x_cm=%.3f root_y_cm=%.3f root_z_cm=%.3f"),
                GetUniqueID(), bIronreed ? TEXT("Ironreed") : TEXT("Manny"), bLeft ? TEXT("left") : TEXT("right"), Now,
                Targets.Weight, FVector::Distance(Palm, PalmTarget), FVector::DotProduct(Head - PalmTarget, Targets.PalmDorsalNormal), GetVelocity().Size2D(),
                Animation->Montage_GetPosition(KineticWallRunMontage.Get()), Root.X, Root.Y, Root.Z);
        }
        return;
    }
    const bool bMeasured = bIronreed ? IronreedAppearance->TryGetLedgePalms(Left, Right)
        : TryGetRiverlightRenderedLedgePalms(*GetMesh(), ERiverlightLedgeRig::Manny, Left, Right);
    if (bMeasured)
    {
        UE_LOG(LogRiverlightDojo, Display,
            TEXT("[RiverlightKineticLedgePose] event=palms pawn_id=%u rig=%s sim_s=%.4f blend=%.3f left_error_cm=%.3f right_error_cm=%.3f"),
            GetUniqueID(), bIronreed ? TEXT("Ironreed") : TEXT("Manny"), Now, Targets.Weight,
            FVector::Distance(Left, Targets.LeftPalm), FVector::Distance(Right, Targets.RightPalm));
    }
}

void ARiverlightDojoFighter::UpdateKineticClimbView(const FRotator& View, float DeltaSeconds)
{
    const bool bClimbing = KineticTraversal && KineticTraversal->NeedsClimbView();
    if (bClimbing && !bKineticClimbViewActive)
    {
        FCollisionQueryParams Params(SCENE_QUERY_STAT(KineticClimbCamera), false, this);
        const FVector Origin = Boom->GetComponentLocation();
        const FCollisionShape Probe = FCollisionShape::MakeSphere(Boom->ProbeSize);
        auto AvailableDistance = [&](float Turn, float SideOffset)
        {
            const FRotator Rotation(View.Pitch, View.Yaw + Turn, 0.f);
            const FVector Desired = Origin - Rotation.Vector() * Boom->TargetArmLength
                + Rotation.RotateVector(FVector(0, SideOffset, 75));
            FHitResult Hit;
            return GetWorld()->SweepSingleByChannel(Hit, Origin, Desired, FQuat::Identity, Boom->ProbeChannel, Probe, Params)
                ? Hit.Distance : FVector::Distance(Origin, Desired);
        };
        const double InitialDistance = AvailableDistance(0.f, 133.f);
        double BestDistance = InitialDistance;
        KineticClimbViewTargetYaw = 0.f;
        if (InitialDistance < 290.0)
        {
            for (const float Turn : { 64.f, -64.f, 82.f, -82.f })
            {
                const double Distance = AvailableDistance(Turn, 46.f);
                if (Distance > BestDistance + 16.0)
                {
                    BestDistance = Distance;
                    KineticClimbViewTargetYaw = Turn;
                }
            }
        }
        UE_LOG(LogRiverlightDojo, Display,
            TEXT("[RiverlightKineticLedgePose] event=climb_view pawn_id=%u turn_deg=%.1f original_cm=%.1f selected_cm=%.1f"),
            GetUniqueID(), KineticClimbViewTargetYaw, InitialDistance, BestDistance);
    }
    bKineticClimbViewActive = bClimbing;
    KineticClimbViewYaw = FMath::FInterpTo(KineticClimbViewYaw, bClimbing ? KineticClimbViewTargetYaw : 0.f, DeltaSeconds, 9.f);
}

FString ARiverlightDojoFighter::GetKineticTraversalHint() const
{
    return KineticTraversal ? KineticTraversal->Hint(*this, IsSoloRelayPractice()) : FString();
}

FString ARiverlightDojoFighter::GetWallKickoffHint() const
{
    const auto* Receiver = GetSparringOpponent();
    if (!KineticTraversal || !Receiver)
    {
        return {};
    }
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
    const bool bShowKickoff = KineticTraversal->HasWallKickoffFor(*Receiver)
        || (KineticTraversal->IsOnWallRun() && Court && Court->IsWallKickoffPair(*this, *Receiver));
    return bShowKickoff ? GetKineticTraversalHint() : FString();
}

namespace
{
constexpr float KineticGuardQueueWindow = 0.100f;
constexpr double KineticGuardQueueLifetime = 0.145;
}

void ARiverlightDojoFighter::ToggleKineticStyle()
{
    if (!bKineticStyleComparison)
    {
        return;
    }

    const bool bAccepted = AllowsMovement() && IsKineticGuardResponseGrounded();
    if (bAccepted)
    {
        bKineticLongKicks = !bKineticLongKicks;
    }
    KineticStyleResult = bAccepted ? TEXT("Switch accepted") : TEXT("Switch denied");
    UE_LOG(LogRiverlightDojo, Display,
        TEXT("[RiverlightKineticStyle] event=%s style=%s phase=%s phase_ms=%.1f sim_s=%.4f"),
        bAccepted ? TEXT("accepted") : TEXT("denied"),
        bKineticLongKicks ? TEXT("long_kicks") : TEXT("quick_hands"),
        PhaseName(), PhaseSeconds * 1000.f, GetWorld()->GetTimeSeconds());
}

void ARiverlightDojoFighter::TryKineticStyleAttack()
{
    // A blocked attack retains the existing jab reply in either style.
    if (bKineticLongKicks && KineticGuardResponse.AttackSerial != 0 && QueueKineticGuardResponse())
    {
        return;
    }
    TryStrike(bKineticLongKicks ? ERiverlightDojoStrike::RoundKick : ERiverlightDojoStrike::Jab);
}

FString ARiverlightDojoFighter::GetKineticStyleHint() const
{
    const TCHAR* Style = bKineticLongKicks ? TEXT("Long Kicks") : TEXT("Quick Hands");
    return KineticStyleResult.IsEmpty() ? FString(Style)
        : FString::Printf(TEXT("%s   |   %s"), Style, *KineticStyleResult);
}

bool ARiverlightDojoFighter::IsKineticGuardResponseEnabled() const
{
    return bKineticGuardResponse && !bRival && IsPlayerControlled();
}

bool ARiverlightDojoFighter::IsKineticGuardResponseGrounded() const
{
    const auto* Movement = GetCharacterMovement();
    return (!DojoFlight || !DojoFlight->IsInFlight()) && Movement->IsMovingOnGround()
        && Movement->CurrentFloor.IsWalkableFloor();
}

FString ARiverlightDojoFighter::GetKineticGuardResponseHint() const
{
    if (!IsKineticGuardResponseEnabled() || !IsKineticGuardResponseGrounded())
    {
        return FString();
    }
    if (GetWorld()->GetTimeSeconds() < KineticPunishCueUntil)
    {
        return TEXT("Punish");
    }
    if (KineticGuardResponse.PressedAt >= 0.0 && !KineticGuardResponse.bCommitted)
    {
        return bGuardHeld ? TEXT("Jab queued   Release RMB") : TEXT("Jab queued");
    }
    if (KineticGuardResponse.Rival.IsValid() && Phase == EPhase::Reacting)
    {
        return TEXT("Tap J late in the block   Release RMB");
    }
    return FString();
}

void ARiverlightDojoFighter::LogKineticGuardResponse(const TCHAR* Event, const FString& Details) const
{
    const auto* Rival = KineticGuardResponse.Rival.Get();
    UE_LOG(LogRiverlightDojo, Display,
        TEXT("[RiverlightKineticGuardResponse] event=%s pawn_id=%u rival_id=%u attack_id=%u sim_s=%.4f %s"),
        Event, GetUniqueID(), Rival ? Rival->GetUniqueID() : 0, KineticGuardResponse.AttackSerial,
        GetWorld()->GetTimeSeconds(), *Details);
}

void ARiverlightDojoFighter::ClearKineticGuardResponse(const TCHAR* Reason)
{
    if (KineticGuardResponse.PressedAt >= 0.0)
    {
        LogKineticGuardResponse(TEXT("cleared"), FString::Printf(TEXT("reason=%s"), Reason));
    }
    KineticGuardResponse = {};
    KineticPunishCueUntil = -1.0;
}

bool ARiverlightDojoFighter::QueueKineticGuardResponse()
{
    if (!KineticGuardResponse.Rival.IsValid() || Phase != EPhase::Reacting || ResponseKind != EResponseKind::Guard)
    {
        return false;
    }
    const float Remaining = ReactionDuration - PhaseSeconds;
    if (Remaining > KineticGuardQueueWindow)
    {
        LogKineticGuardResponse(TEXT("denied"), FString::Printf(TEXT("reason=early guard_remaining_ms=%.1f"), Remaining * 1000.0));
    }
    else if (KineticGuardResponse.PressedAt < 0.0)
    {
        KineticGuardResponse.PressedAt = GetWorld()->GetTimeSeconds();
        LogKineticGuardResponse(TEXT("queued"), FString::Printf(TEXT("guard_remaining_ms=%.1f guard_held=%d"),
            Remaining * 1000.0, bGuardHeld));
    }
    return true;
}

void ARiverlightDojoFighter::TickKineticGuardResponse()
{
    const auto* Rival = KineticGuardResponse.Rival.Get();
    if (!IsKineticGuardResponseEnabled() || !Rival || Rival != Opponent.Get()
        || Rival->KineticStrikeSerial != KineticGuardResponse.AttackSerial
        || Rival->Phase != EPhase::Striking || bSparringSuspended || Health <= 0
        || !IsKineticGuardResponseGrounded() || !Rival->IsKineticGuardResponseGrounded())
    {
        ClearKineticGuardResponse(TEXT("context_lost"));
        return;
    }
    if (KineticGuardResponse.bCommitted)
    {
        if (Phase != EPhase::Striking)
        {
            ClearKineticGuardResponse(TEXT("answer_ended"));
        }
        return;
    }
    if (KineticGuardResponse.PressedAt < 0.0)
    {
        if (Phase != EPhase::Reacting)
        {
            ClearKineticGuardResponse(TEXT("no_input"));
        }
        return;
    }

    const double InputAge = GetWorld()->GetTimeSeconds() - KineticGuardResponse.PressedAt;
    if (InputAge >= KineticGuardQueueLifetime)
    {
        ClearKineticGuardResponse(TEXT("expired"));
        return;
    }
    if (IsCounterReady())
    {
        KineticGuardResponse.bCommitted = true;
        TryStrike(ERiverlightDojoStrike::Jab);
        if (Phase == EPhase::Striking)
        {
            LogKineticGuardResponse(TEXT("consumed"), FString::Printf(TEXT("input_age_ms=%.1f"), InputAge * 1000.0));
        }
        else
        {
            ClearKineticGuardResponse(TEXT("strike_unavailable"));
        }
    }
}

bool ARiverlightDojoFighter::IsCounterReady() const
{
    const auto* Movement = GetCharacterMovement();
    return AllowsMovement() && Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor();
}

bool ARiverlightDojoFighter::IsCounterAttackWindowOpen() const
{
    return bCounterPressureStrike && Phase == EPhase::Striking && !bStrikeLanded
        && PhaseSeconds >= Timing(ActiveStrike, true).ActiveUntil;
}

void ARiverlightDojoFighter::SetCounterPractice(bool bEnabled)
{
    if (!HasAuthority() || bNetworkSparring || GetNetMode() != NM_Standalone)
    {
        return;
    }
    bCounterPractice = bEnabled;
    if (bEnabled && bRival)
    {
        bPressure = false;
    }
    if (!bEnabled && Phase == EPhase::CounterSlip)
    {
        FinishCounterSlip(TEXT("slip_cancelled"));
        RefreshGuardPose();
    }
    if (!bEnabled && bCounterPressureStrike)
    {
        bCounterPressureStrike = false;
        if (Phase == EPhase::Striking)
        {
            Phase = EPhase::Ready;
            RefreshGuardPose();
        }
    }
}

void ARiverlightDojoFighter::SetRisingPractice(bool bEnabled)
{
    if (!HasAuthority() || bNetworkSparring || GetNetMode() != NM_Standalone)
    {
        return;
    }
    bRisingPractice = bEnabled;
    if (bEnabled)
    {
        bPressure = false;
    }
}

bool ARiverlightDojoFighter::CanUseRisingStance() const
{
    return HasAuthority() && !bRival && !bNetworkSparring && GetNetMode() == NM_Standalone && !bEquipmentReady;
}

bool ARiverlightDojoFighter::SetDojoCrouch(bool bHeld)
{
    if (!bHeld)
    {
        if (!bDojoCrouchHeld)
        {
            return false;
        }
        bDojoCrouchHeld = false;
        UnCrouch();
        if (Phase == EPhase::Ready)
        {
            RefreshGuardPose();
        }
        return true;
    }
    if (!CanUseRisingStance() || !IsCounterReady() || !LandPose || !GetMesh()->GetAnimInstance())
    {
        return false;
    }

    GetCharacterMovement()->StopMovementImmediately();
    ConsumeMovementInputVector();
    PlayPose(LandPose, 1.f, 0.12f, 0.13f, true);
    if (!CurrentPose)
    {
        return false;
    }
    UAnimInstance* Animation = GetMesh()->GetAnimInstance();
    Animation->Montage_SetPosition(CurrentPose, LandPose->GetPlayLength() * 0.28f);
    Animation->Montage_Pause(CurrentPose);
    bDojoCrouchHeld = true;
    bLoggedLowStance = false;
    bLogUprightStance = true;
    LogRisingStance(TEXT("crouch_begin"));
    return true;
}

void ARiverlightDojoFighter::TickDojoCrouch(float DeltaSeconds)
{
    if (!bDojoCrouchHeld && DojoCrouchAlpha <= 0.f && !bLogUprightStance)
    {
        return;
    }
    if (bDojoCrouchHeld && (Phase != EPhase::Ready || !GetCharacterMovement()->IsMovingOnGround()))
    {
        SetDojoCrouch(false);
    }
    const bool bStayLow = bDojoCrouchHeld || IsCrouched();
    const float Before = DojoCrouchAlpha;
    DojoCrouchAlpha = FMath::FInterpConstantTo(Before, bStayLow ? 1.f : 0.f, DeltaSeconds,
        1.f / (bStayLow ? DojoCrouchTime : DojoRiseTime));
    if (Before != DojoCrouchAlpha)
    {
        ApplyFootworkMeshPose();
    }
    if (bDojoCrouchHeld && DojoCrouchAlpha >= 0.80f && !IsCrouched())
    {
        Crouch();
    }
    if (IsCrouched() && DojoCrouchAlpha >= 1.f && !bLoggedLowStance)
    {
        bLoggedLowStance = true;
        LogRisingStance(TEXT("crouch_low"));
    }
    else if (!bDojoCrouchHeld && !IsCrouched() && DojoCrouchAlpha <= 0.f && bLogUprightStance)
    {
        bLogUprightStance = false;
        LogRisingStance(TEXT("crouch_up"));
    }
}

void ARiverlightDojoFighter::LogRisingStance(const TCHAR* Event) const
{
    const auto* Movement = GetCharacterMovement();
    const auto* Capsule = GetCapsuleComponent();
    const double Floor = Movement->CurrentFloor.HitResult.ImpactPoint.Z;
    UE_LOG(LogRiverlightDojo, Display,
        TEXT("Riverlight rising-fighter event=%s fighter=%s capsule_half_cm=%.3f capsule_radius_cm=%.3f capsule_z_cm=%.3f floor_z_cm=%.3f grounded=%d head_z_cm=%.3f left_foot_cm=%.3f right_foot_cm=%.3f x_cm=%.3f y_cm=%.3f"),
        Event, FighterName(bRival), Capsule->GetScaledCapsuleHalfHeight(), Capsule->GetScaledCapsuleRadius(),
        Capsule->GetComponentLocation().Z, Floor, Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor(),
        GetMesh()->GetBoneLocation(TEXT("head")).Z, GetMesh()->GetBoneLocation(TEXT("ball_l")).Z - Floor,
        GetMesh()->GetBoneLocation(TEXT("ball_r")).Z - Floor, GetActorLocation().X, GetActorLocation().Y);
}

bool ARiverlightDojoFighter::StartRisingHighSweep()
{
    if (!HasAuthority() || !bRisingPractice || !bRival || !IsCounterReady() || !Opponent
        || !Opponent->GetCharacterMovement()->IsMovingOnGround())
    {
        return false;
    }
    const FVector Bearing = (Opponent->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
    if (Bearing.IsNearlyZero())
    {
        return false;
    }
    CounterLungeDirection = Bearing;
    CounterLungeOrigin = GetActorLocation();
    SetActorRotation(Bearing.Rotation());
    TryStrike(ERiverlightDojoStrike::HighSweep);
    return IsRisingHighSweepActive();
}

bool ARiverlightDojoFighter::TryRisingHandStrike()
{
    if (!CanUseRisingStance() || !IsCounterReady())
    {
        return false;
    }
    TryStrike(ERiverlightDojoStrike::RisingHand);
    return Phase == EPhase::Striking && ActiveStrike == ERiverlightDojoStrike::RisingHand;
}

bool ARiverlightDojoFighter::IsRisingHighContactWindowActive() const
{
    const auto& Move = Timing(ERiverlightDojoStrike::HighSweep);
    return IsRisingHighSweepActive() && PhaseSeconds >= Move.ActiveFrom && PhaseSeconds < Move.ActiveUntil;
}

bool ARiverlightDojoFighter::IsRisingHighWindowOpen() const
{
    return IsRisingHighSweepActive() && !bStrikeLanded
        && PhaseSeconds >= Timing(ERiverlightDojoStrike::HighSweep).ActiveUntil;
}

bool ARiverlightDojoFighter::IsRisingAirborneReaction() const
{
    return bRisingReaction && GetCharacterMovement()->IsFalling();
}

bool ARiverlightDojoFighter::TryRelayStickStep(int32 Side)
{
    if (TryRelayClinchStep(Side))
    {
        return true;
    }
    return Side != 0 && (BufferStandardDefenseStep(Side)
        || (CanKeepRelayStepAttack(Opponent.Get()) && StartCounterSlip(Side, false)));
}

bool ARiverlightDojoFighter::TryCounterSlip(int32 Side)
{
    return TryRelayClinchStep(Side) || BufferStandardDefenseStep(Side) || StartCounterSlip(Side, false);
}

bool ARiverlightDojoFighter::CanRouteStandardRetreat() const
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
    return Health > 0 && !bRival && Court && Court->IsSelectedSoloClinchPair(*this)
        && IsValid(Opponent) && Opponent->Opponent.Get() == this
        && Opponent->Health > 0 && !Opponent->IsClinchBusy()
        && IsInRelayCombatArea() && !IsClinchBusy() && !bEquipmentReady
        && RelayForm == ERelayForm::Standard && !HasRelayBlade() && !HasRelayWeight()
        && (!KineticTraversal || !KineticTraversal->OwnsMotion());
}

bool ARiverlightDojoFighter::TryStandardRetreatInput()
{
    if (!CanRouteStandardRetreat())
    {
        return false;
    }
    if (bGuardHeld && Phase == EPhase::Reacting && CanUseStandardDefense()
        && PhaseSeconds >= ReactionDuration - StandardDefenseStepBuffer)
    {
        if (StandardDefense.Input == EStandardDefenseInput::None)
        {
            StandardDefense.Input = EStandardDefenseInput::Retreat;
        }
    }
    else if (IsCounterReady())
    {
        StartCounterSlip(0, true);
    }
    return true;
}

bool ARiverlightDojoFighter::StartCounterSlip(int32 Side, bool bRequireSupportedPath)
{
    const bool bRetreat = Side == 0;
    const float Distance = bRetreat ? StandardRetreatDistanceCm : CounterSlipDistanceCm;
    const float TotalSeconds = bRetreat ? StandardRetreatSeconds : CounterSlipTotalSeconds;
    const float DriveSeconds = bRetreat ? StandardRetreatDriveSeconds : CounterSlipDriveSeconds;
    if (!HasAuthority() || (!bCounterPractice && !IsLiveCourtyardPlayer()) || bRival
        || !IsCounterReady() || !Opponent || Side < -1 || Side > 1
        || (bRetreat && (!CanRouteStandardRetreat() || !UsesStandardStepTaps()
            || !CanConsumeRelayStepAttack(Opponent.Get()) || GetCharacterMovement()->HasRootMotionSources())))
    {
        return false;
    }

    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
    if (Court && Court->IsTideLampEncounter(*this) && !CanKeepRelayStepAttack(Opponent.Get()))
    {
        return false;
    }

    const FVector Bearing = (Opponent->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
    UAnimInstance* Animation = GetMesh()->GetAnimInstance();
    UAnimSequence* AuthoredStep = nullptr;
    if (bRetreat)
    {
        AuthoredStep = StandardRetreatPose;
    }
    else if (IsLiveCourtyardPlayer() && bCourtyardPursuit && !bCounterPractice)
    {
        AuthoredStep = Side < 0 ? AcademyCounterStepLeft.Get() : AcademyCounterStepRight.Get();
    }
    UAnimSequence* Step = AuthoredStep ? AuthoredStep : (Side < 0 ? CounterSlipLeft.Get() : CounterSlipRight.Get());
    if (!Animation || !Step || (bRetreat && !AuthoredStep) || Bearing.IsNearlyZero())
    {
        return false;
    }

    const FVector LateralDirection = FVector(-Bearing.Y, Bearing.X, 0) * Side;
    FVector StepDirection = bRetreat ? -Bearing : LateralDirection;
    const bool bKeepStepAttack = AuthoredStep && CanKeepRelayStepAttack(Opponent.Get());
    bool bLinkStep = bKeepStepAttack && CanConsumeRelayStepAttack(Opponent.Get());
    if (bKeepStepAttack && !bRetreat)
    {
        const double Gap = FVector::Dist2D(Opponent->GetActorLocation(), GetActorLocation());
        const double Inward = UsesRelayForm() && bLinkStep
            ? FMath::GetMappedRangeValueClamped(FVector2D(90., 115.), FVector2D(.60, .70), Gap) : .60;
        StepDirection = FMath::Sqrt(1. - Inward * Inward) * StepDirection + Inward * Bearing;
    }
    const bool bSelectedStep = bLinkStep && UsesStandardStepTaps();
    if (bRequireSupportedPath || bSelectedStep)
    {
        auto* Movement = GetCharacterMovement();
        const auto* Capsule = GetCapsuleComponent();
        const FVector Origin = Capsule->GetComponentLocation();
        FCollisionQueryParams Query(SCENE_QUERY_STAT(StandardDefenseStep), false, this);
        FCollisionResponseParams Responses;
        Capsule->InitSweepCollisionParams(Query, Responses);
        const auto HasSupportedPath = [&](const FVector& Direction)
        {
            const FVector Delta = Direction * Distance;
            if (GetWorld()->SweepTestByChannel(Origin, Origin + Delta, Capsule->GetComponentQuat(),
                Capsule->GetCollisionObjectType(), Capsule->GetCollisionShape(), Query, Responses))
            {
                return false;
            }
            for (const double Fraction : {.25, .50, .75, 1.0})
            {
                FFindFloorResult Floor;
                Movement->FindFloor(Origin + Delta * Fraction, Floor, false);
                if (!Floor.IsWalkableFloor() || Floor.HitResult.bStartPenetrating
                    || FMath::Abs(Floor.HitResult.ImpactPoint.Z - Movement->CurrentFloor.HitResult.ImpactPoint.Z) > 12.0)
                {
                    return false;
                }
            }
            return true;
        };
        if (!HasSupportedPath(StepDirection))
        {
            // A close rival can obstruct the inward step. Offer a lateral escape when that lane is clear.
            if (bRetreat || !bKeepStepAttack || !HasSupportedPath(LateralDirection))
            {
                return false;
            }
            StepDirection = LateralDirection;
            bLinkStep = false;
            RelayStepReceiver.Reset();
        }
    }

    CounterSlipPreviousRootMotion = static_cast<uint8>(Animation->RootMotionMode.GetValue());
    Animation->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
    // The animation supplies the leg pose. Character Movement owns the measured capsule path.
    PlayPose(Step, Step->GetPlayLength() / TotalSeconds, bRetreat ? .02f : .06f, .08f);
    if (!CurrentPose)
    {
        Animation->SetRootMotionMode(static_cast<ERootMotionMode::Type>(CounterSlipPreviousRootMotion));
        return false;
    }

    auto& Path = bRetreat ? StandardRetreatPath : CounterSlipPath;
    if (!Path)
    {
        Path = NewObject<UCurveVector>(this);
        for (int32 Key = 0; Key <= 20; ++Key)
        {
            const float Fraction = Key / 20.f;
            // MoveToForce evaluates its linear segment plus this local-space offset.
            Path->FloatCurves[0].AddKey(Fraction, Distance * (DojoShoveProgress(Fraction) - Fraction));
        }
    }

    auto* Movement = GetCharacterMovement();
    Movement->StopMovementImmediately();
    ConsumeMovementInputVector();
    CounterSlipOrigin = GetActorLocation();
    StandardDefense = {};
    CounterSlipDirection = StepDirection;
    CounterSlipSide = Side;
    CounterSlipClip = Step->GetFName();
    bAcademyCounterStep = AuthoredStep != nullptr;
    bStandardStepTaps = bSelectedStep;
    bStandardRetreat = bRetreat;
    if (bLinkStep)
    {
        RelayStepReceiver = Opponent.Get();
    }
    if (bAcademyCounterStep)
    {
        // Keep the authored lateral stride aligned with the committed capsule path.
        const FVector StepForward = !bRetreat && UsesRelayForm() && RelayStepReceiver.IsValid()
            ? FVector(CounterSlipDirection.Y, -CounterSlipDirection.X, 0) * Side : Bearing;
        SetActorRotation(StepForward.Rotation());
        SetFootworkLean(0.f, 0.f);
    }
    CounterSlipTravel = CounterSlipSpeed = CounterSlipPeakSpeed = CounterSlipNextSample = 0.f;
    PhaseSeconds = 0.f;
    Phase = EPhase::CounterSlip;
    SetLocomotionFootIK(false);

    const auto Source = MakeShared<FRootMotionSource_MoveToForce>();
    Source->InstanceName = FName(TEXT("AcademyCounterSlip"));
    Source->AccumulateMode = ERootMotionAccumulateMode::Override;
    Source->Priority = 95;
    Source->Duration = DriveSeconds;
    Source->StartLocation = CounterSlipOrigin;
    Source->TargetLocation = CounterSlipOrigin + CounterSlipDirection * Distance;
    Source->PathOffsetCurve = Path;
    Source->bRestrictSpeedToExpected = true;
    Source->Settings.SetFlag(ERootMotionSourceSettingsFlags::IgnoreZAccumulate);
    Source->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::SetVelocity;
    CounterSlipMotion = Movement->ApplyRootMotionSource(Source);
    if (!CounterSlipMotion)
    {
        FinishCounterSlip(TEXT("slip_cancelled"));
        RefreshGuardPose();
        return false;
    }

    LogCounterSlip(TEXT("slip_begin"));
    return true;
}

bool ARiverlightDojoFighter::UsesStandardStepTaps() const
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
    return Court && !Court->HasRelayGroupRound() && !bEquipmentReady && Court->UsesSelectedRelayTaps(*this);
}

bool ARiverlightDojoFighter::CanKeepRelayStepAttack(const ARiverlightDojoFighter* Receiver) const
{
    const auto* Screen = PracticeGate.Get();
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
    return (!Screen || Screen->IsOpen())
        && IsValid(Receiver) && Receiver == Opponent.Get() && Receiver->Opponent.Get() == this
        && Receiver->Health > 0 && !Receiver->IsClinchBusy()
        && IsSoloRelayPractice() && IsInRelayCombatArea() && !IsClinchBusy()
        && Court && (!Court->IsTideLampEncounter(*this) || Court->AllowsRelayStepStrike(*this, *Receiver))
        && !bGuardHeld && !bSparringSuspended && !bDojoCrouchHeld && !IsCrouched()
        && DojoCrouchAlpha <= 0.01f && KineticGuardResponse.AttackSerial == 0
        && IsKineticGuardResponseGrounded() && Receiver->IsKineticGuardResponseGrounded()
        && FVector::DistSquared2D(GetActorLocation(), Receiver->GetActorLocation()) <= FMath::Square(RelayStepLinkRangeCm);
}

bool ARiverlightDojoFighter::CanConsumeRelayStepAttack(const ARiverlightDojoFighter* Receiver) const
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
    return CanKeepRelayStepAttack(Receiver) && Court && Court->AllowsRelayStepStrike(*this, *Receiver)
        && !HasRelayWeight() && !HasRelayBlade() && !IsProjectedAttackActive()
        && !(KineticTraversal && KineticTraversal->OwnsMotion());
}

bool ARiverlightDojoFighter::HasRelayRoundMotion() const
{
    return Phase == EPhase::Striking || Phase == EPhase::CounterSlip || IsClinchBusy()
        || bRisingReaction || (DojoFlight && DojoFlight->IsInFlight())
        || (KineticTraversal && KineticTraversal->IsVaulting()) || GetCharacterMovement()->IsFalling();
}

bool ARiverlightDojoFighter::HasRelayRoundQueuedTarget() const
{
    return RelayStepAttack.IsSet() || RelayLandingBuffer.IsSet() || BufferedKineticAirStrike.IsSet()
        || RelayBladeLinkAttack != 0;
}

bool ARiverlightDojoFighter::HasRelayVaultHint() const
{
    const FVector Position = GetActorLocation();
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
    return KineticTraversal && (KineticTraversal->IsVaulting()
        || (FMath::Abs(Position.X + 484.0) < 139.0 && Position.Y >= 450.0 && Position.Y <= 725.0)
        || (Court && Court->IsAtTideLampVaultApproach(*this)));
}

bool ARiverlightDojoFighter::RequestRelayVaultAttack(ERiverlightDojoStrike Move)
{
    return KineticTraversal && KineticTraversal->RequestVaultStrike(*this, Move);
}

bool ARiverlightDojoFighter::RequestRelayStepAttack(ERiverlightDojoStrike Move)
{
    if (Phase == EPhase::CounterSlip && bStandardRetreat)
    {
        if (Move == ERelayStrike::FrontKick && PhaseSeconds >= StandardRetreatSeconds - StandardRetreatBufferSeconds
            && RelayStepReceiver.IsValid() && CanRouteStandardRetreat()
            && CanConsumeRelayStepAttack(RelayStepReceiver.Get()))
        {
            RelayStepAttack = Move;
        }
        return true;
    }
    const bool bLegacyInput = Move == ERelayStrike::Jab || Move == ERelayStrike::RoundKick;
    const bool bStandardInput = bStandardStepTaps
        && (Move == ERelayStrike::ChargedPunch || Move == ERelayStrike::FrontKick);
    if (Phase != EPhase::CounterSlip || (!bLegacyInput && !bStandardInput))
    {
        return false;
    }
    const float BufferSeconds = UsesRelayForm() ? RelayFormStepBufferSeconds : RelayStepBufferSeconds;
    if (!RelayStepAttack && PhaseSeconds >= CounterSlipTotalSeconds - BufferSeconds
        && CanConsumeRelayStepAttack(RelayStepReceiver.Get()) && (!bStandardStepTaps || UsesStandardStepTaps()))
    {
        if (!bStandardStepTaps && UsesRelayForm())
        {
            const bool bLeft = CounterSlipSide < 0;
            if (RelayForm == ERelayForm::Brace)
            {
                Move = Move == ERiverlightDojoStrike::Jab
                    ? (bLeft ? ERiverlightDojoStrike::RelayStepHandLeft : ERiverlightDojoStrike::RelayStepHandRight)
                    : ERiverlightDojoStrike::RelayRangeCheck;
            }
            else
            {
                Move = Move == ERiverlightDojoStrike::RoundKick
                    ? (bLeft ? ERiverlightDojoStrike::RelayStepKickLeft : ERiverlightDojoStrike::RelayStepKickRight)
                    : (bRelayLeftLead ? ERiverlightDojoStrike::RelayQuickLeft : ERiverlightDojoStrike::RelayQuickRight);
            }
        }
        RelayStepAttack = Move;
    }
    return true;
}

void ARiverlightDojoFighter::OnMovementModeChanged(EMovementMode PreviousMode, uint8 PreviousCustomMode)
{
    Super::OnMovementModeChanged(PreviousMode, PreviousCustomMode);
    if (bStandardLandingPalm && RelayLandedAt >= 0 && !GetCharacterMovement()->IsMovingOnGround())
    {
        CloseStandardLandingChoice();
        bRelayLandingSupported = false;
    }
    if (KineticTraversal)
    {
        KineticTraversal->CheckWallKickoffMode(*this);
    }
}

void ARiverlightDojoFighter::MoveBlockedBy(const FHitResult& Impact)
{
    Super::MoveBlockedBy(Impact);
    if (KineticTraversal && GetCharacterMovement()->IsFalling())
    {
        KineticTraversal->CancelWallKickoff();
    }
    if (Phase == EPhase::CounterSlip && (bStandardStepTaps || bStandardRetreat)
        && (Impact.bStartPenetrating || !GetCharacterMovement()->IsWalkable(Impact)))
    {
        RelayStepReceiver.Reset();
        RelayStepAttack.Reset();
    }
}

void ARiverlightDojoFighter::TickCounterSlip(float DeltaSeconds)
{
    PhaseSeconds += DeltaSeconds;
    const float Travel = static_cast<float>(FVector::DotProduct(GetActorLocation() - CounterSlipOrigin, CounterSlipDirection));
    CounterSlipSpeed = (Travel - CounterSlipTravel) / FMath::Max(0.001f, DeltaSeconds);
    CounterSlipPeakSpeed = FMath::Max(CounterSlipPeakSpeed, CounterSlipSpeed);
    CounterSlipTravel = Travel;
    if ((RelayStepReceiver.IsValid() || RelayStepAttack)
        && (!CanConsumeRelayStepAttack(RelayStepReceiver.Get()) || (bStandardStepTaps && !UsesStandardStepTaps())
            || (bStandardRetreat && !CanRouteStandardRetreat())))
    {
        RelayStepReceiver.Reset();
        RelayStepAttack.Reset();
    }
    if (!bAcademyCounterStep)
    {
        const float Weight = FMath::Sin(UE_PI * FMath::Clamp(PhaseSeconds / CounterSlipTotalSeconds, 0.f, 1.f));
        SetFootworkLean(-2.1f * Weight, CounterSlipSide * 11.f * Weight);
    }
    if (PhaseSeconds >= CounterSlipNextSample)
    {
        CounterSlipNextSample = PhaseSeconds + 0.05f;
        LogCounterSlip(TEXT("slip_sample"));
    }
    auto* Movement = GetCharacterMovement();
    const float TotalSeconds = bStandardRetreat ? StandardRetreatSeconds : CounterSlipTotalSeconds;
    if (!Movement->IsMovingOnGround() || PhaseSeconds >= TotalSeconds)
    {
        auto* Receiver = RelayStepReceiver.Get();
        const TOptional<ERiverlightDojoStrike> Followup = RelayStepAttack;
        const bool bFormLink = Followup && RelayFormClip(*Followup);
        const bool bRetreat = bStandardRetreat;
        const FVector Exit = CounterSlipOrigin + CounterSlipDirection
            * (bRetreat ? StandardRetreatDistanceCm : CounterSlipDistanceCm);
        const bool bSelectedStep = bStandardStepTaps;
        const int32 StepSide = CounterSlipSide;
        const bool bReachedExit = (bSelectedStep || bFormLink) ? FVector::DistSquared2D(GetActorLocation(), Exit) <= FMath::Square(4.)
            : CounterSlipTravel >= 0.9f * CounterSlipDistanceCm;
        bool bPlanted = true;
        if (bRetreat && Followup)
        {
            FFindFloorResult Floor;
            Movement->FindFloor(GetActorLocation(), Floor, false);
            const auto IsOtherMotion = [this](const TSharedPtr<FRootMotionSource>& Source)
            {
                return Source.IsValid() && Source->LocalID != CounterSlipMotion;
            };
            bPlanted = IsKineticGuardResponseGrounded() && CanRouteStandardRetreat()
                && Floor.IsWalkableFloor() && !Floor.HitResult.bStartPenetrating
                && FVector::DistSquared(GetActorLocation(), Exit) <= FMath::Square(4.)
                && Movement->Velocity.SizeSquared2D() <= FMath::Square(15.)
                && !Movement->CurrentRootMotion.RootMotionSources.ContainsByPredicate(IsOtherMotion)
                && !Movement->CurrentRootMotion.PendingAddRootMotionSources.ContainsByPredicate(IsOtherMotion);
        }
        const bool bLink = Followup && PhaseSeconds >= TotalSeconds && bReachedExit && bPlanted;
        FinishCounterSlip(IsKineticGuardResponseGrounded() ? TEXT("slip_ready") : TEXT("slip_lost_floor"));
        RefreshGuardPose();
        if (!bLink || !CanConsumeRelayStepAttack(Receiver))
        {
            return;
        }
        if (bRetreat)
        {
            const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
            auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
            const auto* Capsule = GetCapsuleComponent();
            FCollisionQueryParams Query(SCENE_QUERY_STAT(StandardRetreatExit), false, this);
            FCollisionResponseParams Responses;
            Capsule->InitSweepCollisionParams(Query, Responses);
            const bool bBlocked = GetWorld()->OverlapBlockingTestByChannel(Capsule->GetComponentLocation(),
                Capsule->GetComponentQuat(), Capsule->GetCollisionObjectType(), Capsule->GetCollisionShape(),
                Query, Responses);
            const FVector Offset = Receiver->GetActorLocation() - GetActorLocation();
            const FVector Bearing = Offset.GetSafeNormal2D();
            if (Court && Court->GetPlayerTarget() == Receiver && UsesStandardStepTaps() && AllowsMovement()
                && !bBlocked && Offset.Size2D() >= 105. && Offset.Size2D() <= 128.
                && FMath::Abs(Offset.Z) <= 12. && FVector::DotProduct(Bearing, -CounterSlipDirection) >= .98
                && HasClearRelayFormPath(*Receiver, Receiver->GetActorLocation(), 13.f))
            {
                Court->StartSelectedRelayTap(*this, ERelayTap::LK, ERelayStrike::RelayTapLowLeg, Bearing);
            }
        }
        else if (bSelectedStep)
        {
            const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
            auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
            if (Court && UsesStandardStepTaps() && Receiver == Court->GetPlayerTarget())
            {
                const FVector Bearing = (Receiver->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
                switch (*Followup)
                {
                    case ERelayStrike::Jab: Court->RequestRelayTap(*this, ERelayTap::LP, Bearing); break;
                    case ERelayStrike::ChargedPunch: Court->RequestRelayTap(*this, ERelayTap::HP, Bearing, false, StepSide); break;
                    case ERelayStrike::FrontKick: Court->RequestRelayTap(*this, ERelayTap::LK, Bearing); break;
                    case ERelayStrike::RoundKick: Court->RequestRelayTap(*this, ERelayTap::HK, Bearing); break;
                    default: break;
                }
            }
        }
        else if (!bFormLink || (UsesRelayForm() && HasRelayStepReach(*Receiver, *Followup)))
        {
            TryStrike(*Followup, Receiver->GetActorLocation() - GetActorLocation());
        }
    }
}

void ARiverlightDojoFighter::FinishCounterSlip(const TCHAR* Reason)
{
    bStandardStepTaps = bStandardRetreat = false;
    RelayStepAttack.Reset();
    RelayStepReceiver.Reset();
    auto* Movement = GetCharacterMovement();
    if (CounterSlipMotion)
    {
        Movement->RemoveRootMotionSourceByID(CounterSlipMotion);
        CounterSlipMotion = 0;
    }
    if (Movement->IsMovingOnGround())
    {
        Movement->StopMovementImmediately();
        CounterSlipSpeed = 0.f;
    }
    if (auto* Animation = GetMesh()->GetAnimInstance())
    {
        Animation->SetRootMotionMode(static_cast<ERootMotionMode::Type>(CounterSlipPreviousRootMotion));
    }
    SetLocomotionFootIK(true);
    SetFootworkLean(0.f, 0.f);
    Phase = EPhase::Ready;
    CounterSlipTravel = static_cast<float>(FVector::DotProduct(GetActorLocation() - CounterSlipOrigin, CounterSlipDirection));
    LogCounterSlip(Reason);
}

void ARiverlightDojoFighter::LogCounterSlip(const TCHAR* Event) const
{
    const auto* Movement = GetCharacterMovement();
    const FVector Place = GetActorLocation();
    const double Floor = Movement->CurrentFloor.HitResult.ImpactPoint.Z;
    const FVector Left = GetMesh()->GetBoneLocation(TEXT("ball_l"));
    const FVector Right = GetMesh()->GetBoneLocation(TEXT("ball_r"));
    UE_LOG(LogRiverlightDojo, Display, TEXT("Riverlight counter event=%s fighter=%s side=%s side_sign=%d elapsed_ms=%.3f travel_cm=%.3f speed_cm_s=%.3f peak_cm_s=%.3f lean_deg=%.3f grounded=%d floor_z_cm=%.3f x_cm=%.3f y_cm=%.3f z_cm=%.3f foot_l_height_cm=%.3f foot_r_height_cm=%.3f clip=%s"),
        Event, FighterName(bRival), CounterSlipSide < 0 ? TEXT("left") : TEXT("right"), CounterSlipSide, PhaseSeconds * 1000.f,
        CounterSlipTravel, CounterSlipSpeed, CounterSlipPeakSpeed, LeanRoll, Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor(),
        Floor, Place.X, Place.Y, Place.Z, Left.Z - Floor, Right.Z - Floor, *CounterSlipClip.ToString());
}

void ARiverlightDojoFighter::SubmitDojoForward(float Value)
{
    if (HasAuthority() && !bSparringSuspended)
    {
        ForwardIntent = FMath::Clamp(Value, -1.f, 1.f);
    }
}

void ARiverlightDojoFighter::SubmitDojoRight(float Value)
{
    if (HasAuthority() && !bSparringSuspended)
    {
        RightIntent = FMath::Clamp(Value, -1.f, 1.f);
    }
}

void ARiverlightDojoFighter::ClearDojoMovement()
{
    ForwardIntent = RightIntent = 0.f;
    AcademyTargetBearing = FVector::ZeroVector;
    ConsumeMovementInputVector();
    if (KineticTraversal)
    {
        KineticTraversal->ClearInput();
    }
}

const TCHAR* ARiverlightDojoFighter::MovementName(EMovementIntent Intent)
{
    switch (Intent)
    {
        case EMovementIntent::Forward: return TEXT("forward");
        case EMovementIntent::Back: return TEXT("back");
        case EMovementIntent::Left: return TEXT("left");
        case EMovementIntent::Right: return TEXT("right");
        default: return TEXT("neutral");
    }
}

const TCHAR* ARiverlightDojoFighter::ResponseName(EResponseKind Response)
{
    switch (Response)
    {
        case EResponseKind::Heavy: return TEXT("heavy");
        case EResponseKind::Guard: return TEXT("guard");
        default: return TEXT("light");
    }
}

const TCHAR* ARiverlightDojoFighter::PhaseName() const
{
    switch (Phase)
    {
        case EPhase::Striking: return TEXT("striking");
        case EPhase::ProjectedAttack:
            if (ProjectedAttack.Move == ERiverlightProjectedMove::Water)
            {
                return ProjectedAttackCallback ? TEXT("water_windup") : TEXT("water_recovery");
            }
            if (ProjectedAttack.Move == ERiverlightProjectedMove::Pressure)
            {
                return ProjectedAttackCallback ? TEXT("pressure_windup") : TEXT("pressure_recovery");
            }
            return ProjectedAttackCallback ? TEXT("slash_windup") : TEXT("slash_recovery");
        case EPhase::Equipment: return TEXT("equipment");
        case EPhase::Reacting: return TEXT("reacting");
        case EPhase::RelayWeightThrow: return TEXT("throwing relay weight");
        case EPhase::Down: return TEXT("down");
        case EPhase::CounterSlip: return TEXT("slipping");
        case EPhase::ClinchReach: return TEXT("clinch_reach");
        case EPhase::ClinchHeld: return TEXT("clinch_held");
        case EPhase::ClinchWindup: return TEXT("clinch_windup");
        case EPhase::ClinchReleased: return TEXT("clinch_release");
        case EPhase::ClinchAir: return TEXT("clinch_air");
        case EPhase::ClinchLand: return TEXT("clinch_land");
        case EPhase::ClinchUnwind: return TEXT("clinch_unwind");
        default: return bGuardHeld ? TEXT("guard") : TEXT("ready");
    }
}

void ARiverlightDojoFighter::DriveFootwork(float DeltaSeconds)
{
    bActivelyDriving = false;
    if (DojoFlight && DojoFlight->IsInFlight())
    {
        return;
    }
    const AController* Driver = GetController();
    const bool bLocalDojoPlayer = !bRival && Driver && Driver->IsPlayerController();
    const bool bNetworkOperator = bNetworkSparring && bSparringRoleAssigned && !bSparringSuspended;
    if (!HasAuthority() || (!bLocalDojoPlayer && !bNetworkOperator))
    {
        return;
    }
    UCharacterMovementComponent* Movement = GetCharacterMovement();
    const double Now = GetWorld()->GetTimeSeconds();
    const bool bGrounded = Movement->IsMovingOnGround();
    const double DriveYaw = bNetworkOperator ? (bRival ? 180.0 : 0.0) : Driver->GetControlRotation().Yaw;
    FVector DriveForward = FRotator(0, DriveYaw, 0).Vector();
    const bool bCircleTarget = bGrounded && bLocalDojoPlayer && !GroundSparId.IsNone() && !bFreeTraversal
        && !bEquipmentReady && IsValid(Opponent) && Opponent->IsGroundSparTargetAvailable();
    const bool bAcademyFootwork = UsesAcademyFootwork();
    const FVector FocusBearing = GetCourtyardFocusBearing();
    if (bGrounded && bAcademyFootwork)
    {
        FVector TargetBearing = FocusBearing;
        if (bGuardHeld && TargetBearing.IsNearlyZero() && IsValid(Opponent) && Opponent->Health > 0)
        {
            TargetBearing = (Opponent->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
        }
        if (!TargetBearing.IsNearlyZero())
        {
            const FRotator Previous = AcademyTargetBearing.IsNearlyZero()
                ? GetActorRotation() : AcademyTargetBearing.Rotation();
            AcademyTargetBearing = FRotator(0, FMath::RInterpConstantTo(
                Previous, TargetBearing.Rotation(), DeltaSeconds, 720.f).Yaw, 0).Vector();
            DriveForward = AcademyTargetBearing;
        }
        else if (bGuardHeld)
        {
            if (AcademyTargetBearing.IsNearlyZero())
            {
                AcademyTargetBearing = FRotator(0, GetActorRotation().Yaw, 0).Vector();
            }
            DriveForward = AcademyTargetBearing;
        }
        else
        {
            AcademyTargetBearing = FVector::ZeroVector;
        }
    }
    else if (bGrounded && !FocusBearing.IsNearlyZero())
    {
        DriveForward = FocusBearing;
    }
    else if (bCircleTarget)
    {
        const FVector Bearing = (Opponent->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
        if (!Bearing.IsNearlyZero())
        {
            DriveForward = Bearing;
        }
    }
    const FVector DriveRight = FVector::CrossProduct(FVector::UpVector, DriveForward);
    const FVector Demand = (DriveForward * ForwardIntent + DriveRight * RightIntent).GetClampedToMaxSize(1.0);
    if (KineticTraversal && KineticTraversal->Drive(*this, Demand, DeltaSeconds))
    {
        Stop.bActive = Reversal.bActive = bWaitingForSettle = false;
        return;
    }
    EMovementIntent Intent = EMovementIntent::Neutral;
    if (Demand.SizeSquared() > FMath::Square(0.08))
    {
        Intent = FMath::Abs(ForwardIntent) >= FMath::Abs(RightIntent)
            ? (ForwardIntent > 0 ? EMovementIntent::Forward : EMovementIntent::Back)
            : (RightIntent > 0 ? EMovementIntent::Right : EMovementIntent::Left);
    }
    if (Intent != MovementIntent)
    {
        const EMovementIntent Before = MovementIntent;
        MovementIntent = Intent;
        IntentTime = Now;
        bLoggedDriveStart = false;
        LogForm(TEXT("intent"), FString::Printf(TEXT("from=%s"), MovementName(Before)));
    }

    const bool bAcademyDriveBlocked = bAcademyFootwork && (IsClinchBusy() || bSparringSuspended
        || bDojoCrouchHeld || IsCrouched() || DojoCrouchAlpha > 0.01f);
    if (!bGrounded || Phase != EPhase::Ready || bAcademyDriveBlocked)
    {
        Stop.bActive = Reversal.bActive = false;
        bWaitingForSettle = false;
        if (!bGrounded && !bAcademyDriveBlocked && AllowsMovement() && Intent != EMovementIntent::Neutral)
        {
            AddMovementInput(Demand.GetSafeNormal(), Demand.Size());
        }
        return;
    }

    const FVector Motion(Movement->Velocity.X, Movement->Velocity.Y, 0);
    const double Speed = Motion.Size();
    const bool bFocusedGuard = bGuardHeld && (bAcademyFootwork || !FocusBearing.IsNearlyZero())
        && !bDojoCrouchHeld && !IsCrouched();
    const bool bWantsMovement = (AllowsMovement() || bFocusedGuard) && Intent != EMovementIntent::Neutral;
    const bool bCourtyardFootwork = IsLiveCourtyardPlayer() && (!bGuardHeld || bFocusedGuard);
    Movement->BrakingDecelerationWalking = bGuardHeld ? 2250.f : (bCourtyardFootwork ? 2850.f : 1900.f);
    if (!bWantsMovement)
    {
        Reversal.bActive = false;
        if (Speed >= 18.0 && !Stop.bActive)
        {
            Stop = {};
            Stop.Origin = GetActorLocation();
            Stop.StartedAt = Now;
            Stop.EntrySpeed = Speed;
            Stop.bActive = true;
            Stop.bGuardStop = bGuardHeld;
            LogStop(TEXT("stop_start"));
        }
        return;
    }

    Stop.bActive = false;
    bWaitingForSettle = false;
    const FVector RequestedDirection = Demand.GetSafeNormal();
    if (Reversal.bActive && ((!bAcademyFootwork && Intent != Reversal.To)
        || FVector::DotProduct(Reversal.Direction, RequestedDirection) > -0.15))
    {
        Reversal.bActive = false;
    }
    if (!Reversal.bActive && Speed > 45.0 && FVector::DotProduct(Motion.GetSafeNormal(), RequestedDirection) < -0.45)
    {
        Reversal = {};
        Reversal.Origin = GetActorLocation();
        Reversal.Direction = Motion.GetSafeNormal();
        Reversal.StartedAt = Now;
        Reversal.EntrySpeed = Speed;
        Reversal.From = LastDriveIntent;
        Reversal.To = Intent;
        Reversal.bActive = true;
        LogReversal(TEXT("reverse_start"));
    }
    if (Reversal.bActive && !Reversal.bNeutralReached)
    {
        if (Speed <= FormsBrakeGate || (bCourtyardFootwork && FVector::DotProduct(Motion, Reversal.Direction) <= 0.0))
        {
            Reversal.bNeutralReached = true;
            LogReversal(TEXT("reverse_neutral"));
            if (bAcademyFootwork)
            {
                SettleTime = Now;
            }
        }
        else if (bAcademyFootwork || !bCourtyardFootwork)
        {
            // The forms drill measures a separate brake step before driving the reversal.
            return;
        }
    }

    if (bAcademyFootwork && Reversal.bActive && Now - SettleTime < 0.045)
    {
        return;
    }

    const bool bForward = Intent == EMovementIntent::Forward;
    const bool bBack = Intent == EMovementIntent::Back;
    float TargetSpeed = bFocusedGuard ? 185.f
        : bForward ? 420.f : (bBack ? 320.f : (bCircleTarget || !FocusBearing.IsNearlyZero() ? 280.f : 365.f));
    if (bAcademyFootwork)
    {
        const double Forward = FVector::DotProduct(RequestedDirection, DriveForward);
        const float LateralSpeed = bGuardHeld ? 150.f : (AcademyTargetBearing.IsNearlyZero() ? 365.f : 280.f);
        const float ForeAftSpeed = bGuardHeld ? (Forward >= 0.0 ? 185.f : 125.f) : (Forward >= 0.0 ? 420.f : 320.f);
        TargetSpeed = FMath::Lerp(LateralSpeed, ForeAftSpeed, static_cast<float>(FMath::Square(Forward)));
    }
    const auto* Ford = PracticeFord.Get();
    const float DepthCm = Ford ? static_cast<float>(Ford->GetDepthCm(*this)) : 0.f;
    const float WadeScale = FMath::Clamp(1.f - 0.025f * DepthCm, 0.55f, 1.f);
    const float DriveAcceleration = bAcademyFootwork && bGuardHeld ? 1150.f
        : (bCourtyardFootwork ? 2450.f : (bForward ? 1550.f : (bBack ? 1220.f : 1400.f)));
    Movement->MaxAcceleration = DriveAcceleration * FMath::Lerp(1.f, WadeScale, 0.75f);
    Movement->MaxWalkSpeed = FMath::FInterpTo(Movement->MaxWalkSpeed, TargetSpeed * WadeScale, DeltaSeconds, 10.f);
    DriveDirection = RequestedDirection;
    AddMovementInput(DriveDirection, Demand.Size());
    LastDriveIntent = Intent;
    bActivelyDriving = true;
}

void ARiverlightDojoFighter::SetFootworkLean(float Pitch, float Roll)
{
    if (Pitch == LeanPitch && Roll == LeanRoll)
    {
        return;
    }
    LeanPitch = Pitch;
    LeanRoll = Roll;
    ApplyFootworkMeshPose();
}

void ARiverlightDojoFighter::ApplyFootworkMeshPose()
{
    const FQuat Lean = FRotator(LeanPitch, 0.f, LeanRoll).Quaternion();
    const FVector FootPivot(0, 0, 7.0);
    const double CrouchIntoCapsule = IsCrouched() ? GetDefault<ARiverlightDojoFighter>()->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()
        - GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 0.0;
    const FVector MeshOffset = NeutralMeshLocation + FVector(0, 0, CrouchIntoCapsule) + FootPivot - Lean.RotateVector(FootPivot);
    const FQuat MeshRotation = Lean * NeutralMeshRotation;
    if (!HasAuthority() && bNetworkSparring)
    {
        // CharacterMovement smooths from the cached offset. Keep its current correction while updating the lean.
        const FVector SmoothOffset = GetMesh()->GetRelativeLocation() - GetBaseTranslationOffset();
        const FQuat SmoothRotation = GetMesh()->GetRelativeRotation().Quaternion() * GetBaseRotationOffset().Inverse();
        CacheInitialMeshOffset(MeshOffset, MeshRotation.Rotator());
        GetMesh()->SetRelativeLocationAndRotation(MeshOffset + SmoothOffset, SmoothRotation * MeshRotation);
    }
    else
    {
        GetMesh()->SetRelativeLocationAndRotation(MeshOffset, MeshRotation);
    }
    const float Compression = FMath::SmoothStep(0.f, 1.f, DojoCrouchAlpha) * 0.20f;
    GetMesh()->SetRelativeScale3D(NeutralMeshScale * FVector(1, 1, 1.f - Compression));
}

void ARiverlightDojoFighter::ReadFootwork(float DeltaSeconds)
{
    const UCharacterMovementComponent* Movement = GetCharacterMovement();
    const bool bGrounded = Movement->IsMovingOnGround();
    const FVector Motion(Movement->Velocity.X, Movement->Velocity.Y, 0);
    const double Speed = Motion.Size();
    const double Now = GetWorld()->GetTimeSeconds();
    const double ForwardSpeed = FVector::DotProduct(Motion, GetActorForwardVector());
    const double RightSpeed = FVector::DotProduct(Motion, GetActorRightVector());
    const FVector Accel = (Motion - PreviousMoveVelocity) / FMath::Max(0.001f, DeltaSeconds);
    PreviousMoveVelocity = Motion;

    if (KineticTraversal && KineticTraversal->OwnsMotion())
    {
        const FRotator Lean = KineticTraversal->GetLean(*this);
        SetFootworkLean(FMath::FInterpTo(LeanPitch, static_cast<float>(Lean.Pitch), DeltaSeconds, 14.f),
            FMath::FInterpTo(LeanRoll, static_cast<float>(Lean.Roll), DeltaSeconds, 14.f));
    }
    else if (bGrounded && Phase == EPhase::Ready && (!bGuardHeld || UsesAcademyFootwork()))
    {
        const double ForwardPush = FMath::Clamp(FVector::DotProduct(Accel, GetActorForwardVector()) / 1550.0, -1.0, 1.0);
        const double RightPush = FMath::Clamp(FVector::DotProduct(Accel, GetActorRightVector()) / 1400.0, -1.0, 1.0);
        const bool bAcademyFootwork = UsesAcademyFootwork();
        const double PushWeight = bAcademyFootwork && !bActivelyDriving ? 0.0 : 1.0;
        const double PitchScale = bAcademyFootwork && bGuardHeld ? 250.0 : 420.0;
        const double RollScale = bAcademyFootwork && bGuardHeld ? 230.0 : 365.0;
        const float Pitch = static_cast<float>(-6.1 * ForwardSpeed / PitchScale - 2.3 * ForwardPush * PushWeight);
        const float Roll = static_cast<float>(5.3 * RightSpeed / RollScale + 2.0 * RightPush * PushWeight);
        SetFootworkLean(FMath::FInterpTo(LeanPitch, Pitch, DeltaSeconds, 11.0f),
            FMath::FInterpTo(LeanRoll, Roll, DeltaSeconds, 11.0f));
    }
    else if (!bCounterReactionLean && !bRisingReaction && (Phase != EPhase::Striking || ActiveStrike != ERiverlightDojoStrike::RisingHand)
        && (!FMath::IsNearlyZero(LeanPitch, 0.01f) || !FMath::IsNearlyZero(LeanRoll, 0.01f)))
    {
        SetFootworkLean(FMath::FInterpTo(LeanPitch, 0.f, DeltaSeconds, 14.0f),
            FMath::FInterpTo(LeanRoll, 0.f, DeltaSeconds, 14.0f));
    }

    if ((!bRival || bNetworkSparring) && bGrounded)
    {
        if (bActivelyDriving && !bLoggedDriveStart && FVector::DotProduct(Motion, DriveDirection) >= 23.0)
        {
            bLoggedDriveStart = true;
            LogForm(TEXT("start"), FString::Printf(TEXT("direction=%s response_ms=%.3f"), MovementName(MovementIntent), (Now - IntentTime) * 1000.0));
        }
        if (Reversal.bActive && Reversal.bNeutralReached && FVector::DotProduct(Motion, Reversal.Direction) <= -23.0)
        {
            LogReversal(TEXT("reverse_applied"));
            Reversal.bActive = false;
        }
        if (Stop.bActive && Speed <= FormsStopSpeed)
        {
            LogStop(TEXT("stop"));
            Stop.bActive = false;
            SettleTime = Now;
            bWaitingForSettle = true;
        }
        if (bWaitingForSettle && Speed <= FormsStopSpeed && FMath::Abs(LeanPitch) <= 0.25f && FMath::Abs(LeanRoll) <= 0.25f)
        {
            bWaitingForSettle = false;
            LogForm(TEXT("settled"), FString::Printf(TEXT("elapsed_ms=%.3f"), (Now - SettleTime) * 1000.0));
        }
    }

    const FVector Left = GetMesh()->GetBoneLocation(TEXT("ball_l"));
    const FVector Right = GetMesh()->GetBoneLocation(TEXT("ball_r"));
    const double LeftPlanarSpeed = bHasFootSamples ? FVector::Dist2D(PreviousFootLeft, Left) / FMath::Max(0.001f, DeltaSeconds) : 0.0;
    const double RightPlanarSpeed = bHasFootSamples ? FVector::Dist2D(PreviousFootRight, Right) / FMath::Max(0.001f, DeltaSeconds) : 0.0;
    PreviousFootLeft = Left;
    PreviousFootRight = Right;
    bHasFootSamples = true;
    if (bGrounded && Now >= NextFootworkSample
        && (Speed >= 15.0 || bActivelyDriving || Stop.bActive || bWaitingForSettle || Phase == EPhase::Reacting))
    {
        NextFootworkSample = Now + FormsSamplePeriod;
        const double FloorZ = Movement->CurrentFloor.HitResult.ImpactPoint.Z;
        LogForm(TEXT("sample"), FString::Printf(
            TEXT("grounded=1 floor_z_cm=%.3f foot_l_x_cm=%.3f foot_l_y_cm=%.3f foot_l_height_cm=%.3f foot_r_x_cm=%.3f foot_r_y_cm=%.3f foot_r_height_cm=%.3f left_planar_cm_s=%.3f right_planar_cm_s=%.3f"),
            FloorZ, Left.X, Left.Y, Left.Z - FloorZ, Right.X, Right.Y, Right.Z - FloorZ, LeftPlanarSpeed, RightPlanarSpeed));
    }
}

void ARiverlightDojoFighter::LogForm(const TCHAR* Event, const FString& Details) const
{
    const FVector Position = GetActorLocation();
    const FVector Velocity = GetVelocity();
    const TCHAR* DrivePhase = Reversal.bActive ? (Reversal.bNeutralReached ? TEXT("redirecting") : TEXT("braking_reversal"))
        : (Stop.bActive ? TEXT("braking_stop") : (bWaitingForSettle ? TEXT("settling") : (bActivelyDriving ? TEXT("driving") : TEXT("idle"))));
    UE_LOG(LogRiverlightDojo, Display,
        TEXT("Riverlight dojo_forms event=%s role=%s sim_s=%.6f dt_ms=%.4f phase=%s drive_phase=%s intent=%s x_cm=%.3f y_cm=%.3f z_cm=%.3f vx_cm_s=%.3f vy_cm_s=%.3f vz_cm_s=%.3f speed_cm_s=%.3f lean_pitch_deg=%.4f lean_roll_deg=%.4f sparring_role=%s %s"),
        Event, FighterName(bRival), GetWorld()->GetTimeSeconds(), GetWorld()->GetDeltaSeconds() * 1000.0, PhaseName(), DrivePhase, MovementName(MovementIntent),
        Position.X, Position.Y, Position.Z, Velocity.X, Velocity.Y, Velocity.Z, Velocity.Size2D(), LeanPitch, LeanRoll,
        bNetworkSparring ? (bRival ? TEXT("B") : TEXT("A")) : TEXT("none"), *Details);
}

void ARiverlightDojoFighter::LogReversal(const TCHAR* Event) const
{
    LogForm(Event, FString::Printf(TEXT("from=%s to=%s elapsed_ms=%.3f distance_cm=%.3f entry_cm_s=%.3f along_cm_s=%.3f"),
        MovementName(Reversal.From), MovementName(Reversal.To), (GetWorld()->GetTimeSeconds() - Reversal.StartedAt) * 1000.0,
        FVector::Dist2D(GetActorLocation(), Reversal.Origin), Reversal.EntrySpeed, FVector::DotProduct(GetVelocity(), Reversal.Direction)));
}

void ARiverlightDojoFighter::LogStop(const TCHAR* Event) const
{
    LogForm(Event, FString::Printf(TEXT("reason=%s elapsed_ms=%.3f distance_cm=%.3f entry_cm_s=%.3f"),
        Stop.bGuardStop ? TEXT("guard") : TEXT("input_released"), (GetWorld()->GetTimeSeconds() - Stop.StartedAt) * 1000.0,
        FVector::Dist2D(GetActorLocation(), Stop.Origin), Stop.EntrySpeed));
}

void ARiverlightDojoFighter::ToggleRivalPressure()
{
    if (HasAuthority() && bRival && !bNetworkSparring && !bCounterPractice && !bRisingPractice)
    {
        bPressure = !bPressure;
        NextRivalAttack = GetWorld()->GetTimeSeconds() + 0.35;
        UE_LOG(LogRiverlightDojo, Display, TEXT("Riverlight dojo pressure=%d"), bPressure);
        Record(bPressure ? TEXT("The partner is attacking.") : TEXT("The partner is waiting."));
        bContactFeedback = false;
    }
}

bool ARiverlightDojoFighter::StartCounterPressureStrike()
{
    if (!HasAuthority() || !bCounterPractice || !bRival || !IsCounterReady() || !Opponent
        || Opponent->Phase != EPhase::Ready || !Opponent->GetCharacterMovement()->IsMovingOnGround())
    {
        return false;
    }

    const FVector Bearing = (Opponent->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
    if (Bearing.IsNearlyZero())
    {
        return false;
    }
    CounterLungeDirection = Bearing;
    CounterLungeOrigin = GetActorLocation();
    SetActorRotation(Bearing.Rotation());
    bCounterPressureStrike = true;
    TryStrike(ERiverlightDojoStrike::Jab);
    if (Phase != EPhase::Striking)
    {
        bCounterPressureStrike = false;
        return false;
    }

    const FStrikeTiming& Move = Timing(ActiveStrike, true);
    UE_LOG(LogRiverlightDojo, Display, TEXT("Riverlight counter event=pressure_begin fighter=rival windup_ms=%.3f active_end_ms=%.3f recovery_end_ms=%.3f yaw_deg=%.3f x_cm=%.3f y_cm=%.3f dir_x=%.6f dir_y=%.6f"),
        Move.ActiveFrom * 1000.f, Move.ActiveUntil * 1000.f, Move.RecoveryEnd * 1000.f, GetActorRotation().Yaw,
        CounterLungeOrigin.X, CounterLungeOrigin.Y, CounterLungeDirection.X, CounterLungeDirection.Y);
    return true;
}

void ARiverlightDojoFighter::SetGuard(bool bHeld)
{
    if (!HasAuthority() || bSparringSuspended || bGuardHeld == bHeld || (DojoFlight && DojoFlight->IsInFlight()))
    {
        return;
    }
    if (bHeld)
    {
        CloseStandardLandingChoice();
        if (KineticTraversal)
        {
            KineticTraversal->CancelWallKickoff();
        }
        RelayGuardSweepCharge.bQueued = false;
        RelayStepAttack.Reset();
        RelayStepReceiver.Reset();
        CancelProjectedAttackWindup(TEXT("guard"));
        if (IsAcademyClinchShovePractice() || (IsValid(Opponent) && Opponent->IsAcademyClinchShovePractice()))
        {
            CancelClinch(TEXT("guard"));
        }
        if (IsLiveCourtyardPlayer())
        {
            const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
            if (auto* Courtyard = Mode ? Mode->GetLiveCourtyard() : nullptr)
            {
                Courtyard->InvalidateFreeStrikeInput(*this);
            }
        }
    }
    if (bHeld)
    {
        RelayGuardReturn = {};
        StandardDefense = {};
        GuardPressedAt = GetWorld()->GetTimeSeconds();
    }
    bGuardHeld = bHeld;
    ++GuardRevision;
    RefreshGuardPose();
    UE_LOG(LogRiverlightDojo, Display, TEXT("Riverlight dojo guard fighter=%s held=%d"), FighterName(bRival), bHeld);
    if (!GroundSparId.IsNone())
    {
        UE_LOG(LogRiverlightDojo, Display, TEXT("[RiverlightGroundSpar] event=guard fighter_id=%s held=%d"),
            *GroundSparId.ToString(), bHeld);
    }
    PublishSparring(TEXT("guard"));
}

bool ARiverlightDojoFighter::UsesAcademyFootwork() const
{
    return bCourtyardPursuit && IsLiveCourtyardPlayer() && !bRival && !bNetworkSparring
        && GetNetMode() == NM_Standalone && !bEquipmentReady;
}

void ARiverlightDojoFighter::RefreshAcademyGuard()
{
    if (!bGuardHeld || !UsesAcademyFootwork() || Phase != EPhase::Ready || IsClinchBusy()
        || bSparringSuspended || bDojoCrouchHeld || IsCrouched() || DojoCrouchAlpha > 0.01f
        || !GetCharacterMovement()->IsMovingOnGround() || (DojoFlight && DojoFlight->IsInFlight()))
    {
        StopAcademyGuard(0.12f);
        return;
    }

    UAnimInstance* Animation = GetMesh()->GetAnimInstance();
    if (bAcademyGuardAttempted || !Animation || Animation->GetClass()->GetFName() != FName(TEXT("ABP_Unarmed_C"))
        || (CurrentPose && Animation->Montage_IsActive(CurrentPose)) || !AcademyGuardPose
        || !AcademyGuardPose->IsValidAdditive())
    {
        return;
    }
    bAcademyGuardAttempted = true;
    if (!AcademyGuardMontage)
    {
        AcademyGuardMontage = UAnimMontage::CreateSlotAnimationAsDynamicMontage(
            AcademyGuardPose, TEXT("DefaultSlot"), 0.16f, 0.12f);
    }
    if (AcademyGuardMontage && Animation->Montage_Play(
        AcademyGuardMontage, 1.f, EMontagePlayReturnType::MontageLength, 0.f, false) > 0.f)
    {
        const FName Section = AcademyGuardMontage->GetSectionName(0);
        Animation->Montage_SetNextSection(Section, Section, AcademyGuardMontage);
    }
}

void ARiverlightDojoFighter::StopAcademyGuard(float BlendTime)
{
    if (UAnimInstance* Animation = GetMesh()->GetAnimInstance(); Animation && bAcademyGuardAttempted && AcademyGuardMontage)
    {
        Animation->Montage_Stop(BlendTime, AcademyGuardMontage);
    }
    bAcademyGuardAttempted = false;
}

void ARiverlightDojoFighter::RefreshGuardPose()
{
    if (UsesAcademyFootwork())
    {
        RefreshAcademyGuard();
        return;
    }
    if (Phase == EPhase::Ready && !bDojoCrouchHeld)
    {
        if (bGuardHeld && !IsLiveCourtyardPlayer())
        {
            PlayPose(GuardPose, 1, 0.10f, 0.12f, true);
        }
        else
        {
            StopPose(0.12f);
        }
    }
}

bool ARiverlightDojoFighter::TryStepIntoTrackedHandRange()
{
    if (!HasAuthority() || !bLaunchPursuit || !IsCounterReady() || !IsValid(Opponent)
        || !Opponent->GetCharacterMovement()->CurrentFloor.IsWalkableFloor())
    {
        return false;
    }

    const FVector Offset = Opponent->GetActorLocation() - GetActorLocation();
    const FVector Bearing = Offset.GetSafeNormal2D();
    const double DistanceCm = Offset.Size2D();
    if (DistanceCm <= 110.0 || DistanceCm > 650.0)
    {
        return false;
    }

    auto* Movement = GetCharacterMovement();
    const auto* Capsule = GetCapsuleComponent();
    const double HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
    FVector Destination = GetActorLocation() + Bearing * (DistanceCm - 106.0);
    FFindFloorResult TargetFloor;
    Movement->FindFloor(Destination, TargetFloor, false);
    if (!TargetFloor.IsWalkableFloor() || FMath::Abs(TargetFloor.HitResult.ImpactPoint.Z - (Destination.Z - HalfHeight)) > 12.0)
    {
        return false;
    }
    Destination.Z = TargetFloor.HitResult.ImpactPoint.Z + HalfHeight + 2.15;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(TrackedHandPracticeStep), false, this);
    const FCollisionResponseParams Responses(Capsule->GetCollisionResponseToChannels());
    if (GetWorld()->SweepTestByChannel(GetActorLocation(), Destination, FQuat::Identity,
        Capsule->GetCollisionObjectType(), FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(), HalfHeight),
        Query, Responses))
    {
        return false;
    }

    Movement->StopMovementImmediately();
    ClearDojoMovement();
    if (!TeleportTo(Destination, GetActorRotation(), false, true))
    {
        return false;
    }
    Movement->FindFloor(GetActorLocation(), Movement->CurrentFloor, false);
    UE_LOG(LogRiverlightDojo, Display,
        TEXT("[RiverlightTrackedHands] event=practice_step pawn_id=%u rival_id=%u initial_cm=%.3f final_cm=%.3f floor_z_cm=%.3f"),
        GetUniqueID(), Opponent->GetUniqueID(), DistanceCm,
        FVector::Dist2D(GetActorLocation(), Opponent->GetActorLocation()), Movement->CurrentFloor.HitResult.ImpactPoint.Z);
    return true;
}

bool ARiverlightDojoFighter::TryTrackedHandStrike(const FVector& From, const FVector& To, double SpeedCmS, bool bRight, const TCHAR* Source)
{
    if (!HasAuthority() || !bLaunchPursuit || !IsCounterReady() || !IsValid(Opponent)
        || Opponent->Phase == EPhase::Down || !Opponent->GetCharacterMovement()->IsMovingOnGround()
        || !Opponent->GetCharacterMovement()->CurrentFloor.IsWalkableFloor())
    {
        return false;
    }

    const FVector Chest = GetActorLocation() + FVector(0, 0, 43.0);
    constexpr double ReachCm = 110.0;
    if (FVector::DistSquared(From, Chest) > FMath::Square(ReachCm) || FVector::DistSquared(To, Chest) > FMath::Square(ReachCm))
    {
        return false;
    }

    const UCapsuleComponent* Target = Opponent->GetCapsuleComponent();
    const FVector Center = Target->GetComponentLocation();
    const double BodyRadius = Target->GetScaledCapsuleRadius();
    const FVector Axis = FVector::UpVector * (Target->GetScaledCapsuleHalfHeight() - BodyRadius);
    FVector OnGrip;
    FVector OnBody;
    FMath::SegmentDistToSegmentSafe(From, To, Center - Axis, Center + Axis, OnGrip, OnBody);
    const double Clearance = FVector::Distance(OnGrip, OnBody) - BodyRadius;
    const auto& Move = Timing(ERiverlightDojoStrike::TrackedHand);
    if (Clearance > Move.LimbRadius)
    {
        return false;
    }
    FCollisionQueryParams Query(SCENE_QUERY_STAT(TrackedHandContact), false, this);
    Query.AddIgnoredActor(Opponent);
    if (GetWorld()->LineTraceTestByChannel(Chest, OnGrip, ECC_Visibility, Query)
        || GetWorld()->SweepTestByChannel(From, To, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(Move.LimbRadius), Query))
    {
        return false;
    }

    Phase = EPhase::Striking;
    PhaseSeconds = 0.0f;
    ActiveStrike = ERiverlightDojoStrike::TrackedHand;
    bStrikeLanded = true;
    bCounterPressureStrike = false;
    GetCharacterMovement()->StopMovementImmediately();
    const int32 PreviousHealth = Opponent->Health;
    Opponent->ReceiveStrike(*this, ActiveStrike, OnGrip, 0.f, Clearance, 0.0);
    UE_LOG(LogRiverlightDojo, Display,
        TEXT("[RiverlightTrackedHands] event=contact source=%s hand=%s pawn_id=%u rival_id=%u hp_before=%d rival_hp=%d damage=%d blocked=%d ")
        TEXT("speed_cm_s=%.3f travel_cm=%.3f clearance_cm=%.3f radius_cm=%.3f contact_x_cm=%.3f contact_y_cm=%.3f contact_z_cm=%.3f"),
        Source, bRight ? TEXT("right") : TEXT("left"), GetUniqueID(), Opponent->GetUniqueID(), PreviousHealth, Opponent->Health,
        PreviousHealth - Opponent->Health, bLastBlocked, SpeedCmS, FVector::Distance(From, To), Clearance, Move.LimbRadius,
        OnGrip.X, OnGrip.Y, OnGrip.Z);
    return true;
}

bool ARiverlightDojoFighter::CanBufferCourtyardNeutralStrike() const
{
    return Phase == EPhase::Striking && !bGuardHeld && !bSparringSuspended && !bDojoCrouchHeld
        && !IsCrouched() && DojoCrouchAlpha <= 0.01f && IsKineticGuardResponseGrounded();
}

bool ARiverlightDojoFighter::GetCourtyardBranchSource(const ARiverlightDojoFighter& Receiver,
    ERiverlightDojoStrike& Strike, bool& bCanCancel, ERiverlightDojoStrike Followup) const
{
    if (Phase != EPhase::Striking || !IsLiveCourtyardPlayer() || GroundSparStrikeTarget.Get() != &Receiver
        || Opponent.Get() != &Receiver || Receiver.GetHealth() <= 0 || Receiver.IsClinchBusy()
        || bGuardHeld || bSparringSuspended || bDojoCrouchHeld || IsCrouched() || DojoCrouchAlpha > 0.01f
        || !IsKineticGuardResponseGrounded() || !Receiver.IsKineticGuardResponseGrounded()
        || Receiver.bRisingReaction || FVector::DistSquared2D(GetActorLocation(), Receiver.GetActorLocation()) > FMath::Square(150.0))
    {
        return false;
    }
    Strike = ActiveStrike;
    if (Strike == ERiverlightDojoStrike::RoundKick && Followup == ERiverlightDojoStrike::Hook
        && FVector::DistSquared2D(GetActorLocation(), Receiver.GetActorLocation()) > FMath::Square(120.0))
    {
        return false;
    }
    const auto& Move = Timing(Strike);
    if (IsRelayTapStrike(Strike))
    {
        const FVector Bearing = (Receiver.GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
        if (Strike == ERelayStrike::RelayTapLandingHighPalm)
        {
            bCanCancel = PhaseSeconds >= 13.f / 30.f;
            return PhaseSeconds < Move.RecoveryEnd && FVector::DotProduct(Bearing, GetActorForwardVector()) >= .78f;
        }
        bCanCancel = PhaseSeconds >= Move.ActiveUntil + .015f;
        return CanContinueRelayTap(Strike) && PhaseSeconds <= Move.ActiveUntil + .09f
            && FVector::DotProduct(Bearing, GetActorForwardVector()) >= .78f;
    }
    const float StandardCancel = Move.ActiveUntil + 0.035f;
    // The short jab return uses the first recovery beat after the left hand's final sweep.
    const bool bJabReturn = Strike == ERiverlightDojoStrike::LeftPunch && Followup == ERiverlightDojoStrike::Jab
        && IsAcademyClinchShovePractice();
    if (bJabReturn && bCourtyardJabReturnUsed)
    {
        return false;
    }
    const bool bFrontKickLink = Strike == ERiverlightDojoStrike::FrontKick;
    bCanCancel = PhaseSeconds >= (bJabReturn || bFrontKickLink ? Move.ActiveUntil + 0.010f : StandardCancel);
    return PhaseSeconds <= StandardCancel + (bFrontKickLink ? 0.09f : 0.15f);
}

const TCHAR* ARiverlightDojoFighter::GetGroundStrikePhaseCue() const
{
    if (Phase != EPhase::Striking)
    {
        return nullptr;
    }
    const auto& Move = Timing(ActiveStrike);
    if (ActiveStrike == ERelayStrike::IronreedLowStepKick)
    {
        return PhaseSeconds < Move.ActiveFrom ? TEXT("Low Step Kick wind-up")
            : PhaseSeconds <= Move.ActiveUntil ? TEXT("Low Step Kick") : TEXT("Low Step Kick recovery");
    }
    return PhaseSeconds < Move.ActiveFrom ? TEXT("Wind-up")
        : PhaseSeconds <= Move.ActiveUntil ? TEXT("Strike") : TEXT("Recovery");
}

float ARiverlightDojoFighter::GetGroundHitReactionRemaining() const
{
    return Phase == EPhase::Reacting && ResponseKind != EResponseKind::Guard && !bRisingReaction
        ? FMath::Max(0.f, ReactionDuration - PhaseSeconds) : 0.f;
}

bool ARiverlightDojoFighter::IsSoloRelayPractice() const
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
    const auto* Driver = Cast<ARiverlightPlayerController>(GetController());
    return Driver && Driver->IsLocalController() && !Driver->IsStandingAcademyXR() && Court && Court->IsAcademyClinchShovePractice(*this);
}

bool ARiverlightDojoFighter::IsInRelayCombatArea() const
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
    return Court && (Court->IsNearLiveCombatCamera(*this) || Court->IsTideLampCombatant(*this));
}

bool ARiverlightDojoFighter::CanShowRelayBladeControls() const
{
    const auto* View = GetAcademyView();
    return !bRival && IsSoloRelayPractice() && (!View || !View->IsSimulatedXR());
}

bool ARiverlightDojoFighter::SetRelayBladeDrawn(bool bDrawn)
{
    if (HasRelayWeight() || !CanShowRelayBladeControls() || !IsInRelayCombatArea() || !AllowsMovement()
        || !IsKineticGuardResponseGrounded() || IsClinchBusy() || RelayBladeLinkAttack
        || (KineticTraversal && KineticTraversal->IsVaulting()))
    {
        return false;
    }
    if (bDrawn == HasRelayBlade())
    {
        return true;
    }
    if (!bDrawn)
    {
        LowerRelayBlade();
        return true;
    }

    UStaticMesh* Box = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UStaticMesh* Tube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    UStaticMesh* Round = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    auto* TintBase = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    auto* Edge = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Riverlight/Art/RelayWaterfront/M_DistrictSignal.M_DistrictSignal"));
    if (!Box || !Tube || !Round || !TintBase || !Edge || GetMesh()->GetBoneIndex(TEXT("hand_r")) == INDEX_NONE)
    {
        return false;
    }

    RelayBlade = NewObject<USceneComponent>(this);
    RelayBlade->SetupAttachment(GetMesh(), TEXT("hand_r"));
    // Blade +X is Manny hand_r +Y. The bake solves the same grip axis.
    RelayBlade->SetRelativeRotation(FRotator(0, 90, 0));
    RelayBlade->RegisterComponent();

    const auto AddPart = [&](UStaticMesh* PartMesh, double X, FVector Size, UMaterialInterface* Surface,
        const FLinearColor& Color, FRotator Rotation = FRotator::ZeroRotator)
    {
        auto* Part = NewObject<UStaticMeshComponent>(this);
        Part->SetupAttachment(RelayBlade);
        Part->SetStaticMesh(PartMesh);
        Part->SetRelativeTransform(FTransform(Rotation, FVector(X, 0, 0), Size / 100.0));
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
        Part->SetCastShadow(false);
        if (Surface == TintBase)
        {
            auto* Tint = UMaterialInstanceDynamic::Create(TintBase, Part);
            Tint->SetVectorParameterValue(TEXT("Color"), Color);
            Surface = Tint;
        }
        Part->SetMaterial(0, Surface);
        Part->RegisterComponent();
    };
    AddPart(Tube, -3, FVector(7, 7, 22), TintBase, FLinearColor(.025f, .045f, .06f), FRotator(90, 0, 0));
    AddPart(Box, 9, FVector(6, 19, 8), TintBase, FLinearColor(.48f, .28f, .09f));
    AddPart(Box, (RelayBladeBase + RelayBladeTip - 5) * .5, FVector(RelayBladeTip - 5 - RelayBladeBase, 6, 5),
        Edge, FLinearColor::White);
    AddPart(Round, RelayBladeTip - 5, FVector(10, 6, 5), Edge, FLinearColor::White);
    return true;
}

void ARiverlightDojoFighter::LowerRelayBlade()
{
    if (RelayBlade)
    {
        TArray<USceneComponent*> Parts;
        RelayBlade->GetChildrenComponents(true, Parts);
        for (auto* Part : Parts)
        {
            Part->DestroyComponent();
        }
        RelayBlade->DestroyComponent();
        RelayBlade = nullptr;
    }
    ClearRelayBladeLink();
}

void ARiverlightDojoFighter::ClearRelayBladeLink()
{
    RelayBladeLinkAttack = 0;
}

bool ARiverlightDojoFighter::CanReachWithRelayBlade(const ARiverlightDojoFighter* Defender) const
{
    if (!RelayBlade || !CanShowRelayBladeControls() || !IsInRelayCombatArea() || !IsKineticGuardResponseGrounded()
        || bGuardHeld || bSparringSuspended || IsClinchBusy() || !IsValid(Defender) || Defender != Opponent.Get()
        || Defender->Opponent.Get() != this || Defender->Phase == EPhase::Down || Defender->Health <= 0
        || !Defender->IsKineticGuardResponseGrounded() || Defender->IsClinchBusy())
    {
        return false;
    }
    const FVector Offset = Defender->GetActorLocation() - GetActorLocation();
    return Offset.SizeSquared2D() <= FMath::Square(RelayBladeReach) && FMath::Abs(Offset.Z) <= 62
        && FVector::DotProduct(Offset.GetSafeNormal2D(), GetActorForwardVector()) > .15
        && !Defender->bRisingReaction && (!Defender->DojoFlight || !Defender->DojoFlight->IsInFlight());
}

bool ARiverlightDojoFighter::RequestRelayBladeStrike(ERiverlightDojoStrike Input, const FVector& Direction)
{
    const bool bOverhead = Input == ERelayStrike::ChargedPunch;
    if (Phase == EPhase::Striking && ActiveStrike == ERiverlightDojoStrike::RelayBladeQuick)
    {
        if ((Input == ERelayStrike::RoundKick || bOverhead) && !RelayBladeLinkAttack && !bLastBlocked
            && PhaseSeconds >= .13f && (PhaseSeconds <= .30f || bStrikeLanded) && PhaseSeconds < .46f
            && CanReachWithRelayBlade(GroundSparStrikeTarget.Get()))
        {
            RelayBladeLinkAttack = GroundSparAttackId;
            RelayBladeLinkMove = bOverhead ? ERelayStrike::RelayBladeOverhead : ERelayStrike::RelayBladeReturn;
        }
        return true;
    }
    if (AllowsMovement())
    {
        TryStrike(Input == ERiverlightDojoStrike::Jab ? ERiverlightDojoStrike::RelayBladeQuick
            : bOverhead ? ERelayStrike::RelayBladeOverhead : ERelayStrike::RelayBladeReturn, Direction);
    }
    return true;
}

bool ARiverlightDojoFighter::CanUseRelayForms() const
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    const auto* View = GetAcademyView();
    return CanShowRelayBladeControls() && IsInRelayCombatArea() && Mode && !Mode->GetSlashCourse()
        && (!Mode->IsOnWaterfrontRoute(*this) || Mode->GetLiveCourtyard()->IsTideLampCombatant(*this))
        && (!View || !View->IsStandingXR())
        && !IsKineticStyleComparisonEnabled() && !HasRelayBlade() && !HasRelayWeight();
}

bool ARiverlightDojoFighter::UsesRelayForm() const
{
    return RelayForm != ERelayForm::Standard && CanUseRelayForms() && GetCharacterMovement()->IsMovingOnGround();
}

bool ARiverlightDojoFighter::CycleRelayForm()
{
    if (!CanUseRelayForms() || !AllowsMovement() || !IsKineticGuardResponseGrounded() || IsClinchBusy()
        || (KineticTraversal && KineticTraversal->OwnsMotion()))
    {
        return false;
    }
    RelayForm = RelayForm == ERelayForm::Standard ? ERelayForm::Brace
        : RelayForm == ERelayForm::Brace ? ERelayForm::Switchstep : ERelayForm::Standard;
    if (RelayForm != ERelayForm::Standard)
    {
        RelayGuardSweepCharge = {};
    }
    bRelayLeftLead = true;
    RelayGuardReturn = {};
    return true;
}

const TCHAR* ARiverlightDojoFighter::GetRelayFormHint() const
{
    if (RelayForm == ERelayForm::Brace)
    {
        if (CanReturnRelayGuard() && !bGuardHeld && AllowsMovement() && RelayGuardReturn.RecoveredAt >= 0
            && (RelayGuardReturn.ActionableAt < 0 || GetWorld()->GetTimeSeconds() - RelayGuardReturn.ActionableAt <= RelayGuardReturnGrace))
        {
            return TEXT("J / Xbox X / Square Guard Return");
        }
        return TEXT("Brace: J / Xbox X / Square Check   K / RB / R1 Range Kick or confirmed Shift Strike   Q / D-pad Left Style");
    }
    if (RelayForm == ERelayForm::Switchstep)
    {
        return bRelayLeftLead
            ? TEXT("Switchstep, left lead: J / Xbox X / Square Quick   K / RB / R1 Power / clean-hit Link   Q / D-pad Left Style")
            : TEXT("Switchstep, right lead: J / Xbox X / Square Quick   K / RB / R1 Power / clean-hit Link   Q / D-pad Left Style");
    }
    return TEXT("Standard: J / Xbox X / Square Jab   K / RB / R1 Kick   Q / D-pad Left Style");
}

const TCHAR* ARiverlightDojoFighter::GetRelayStepHint() const
{
    if (bStandardRetreat)
    {
        if (RelayStepAttack)
        {
            return TEXT("Low Leg queued   Continue LK on clean hit");
        }
        return RelayStepReceiver.IsValid() && PhaseSeconds >= StandardRetreatSeconds - StandardRetreatBufferSeconds
            ? TEXT("Tap LK now: 7 / LB / L1") : TEXT("Retreat step");
    }
    if (UsesStandardStepTaps() && (Phase != EPhase::CounterSlip || bStandardStepTaps))
    {
        if (Phase == EPhase::CounterSlip && RelayStepAttack)
        {
            return TEXT("Opener queued   Continue the string on hit");
        }
        if (Phase == EPhase::CounterSlip && PhaseSeconds >= CounterSlipTotalSeconds - RelayStepBufferSeconds
            && CanConsumeRelayStepAttack(RelayStepReceiver.Get()))
        {
            return TEXT("Tap now: LP J   HP 5   LK 7   HK K   |   Continue on hit");
        }
        return CanRouteStandardRetreat()
            ? TEXT("Hold S + tap Z / stick back + L3 Retreat   Late 7 / LB / L1 Low Leg   |   Z/X or side + L3 Sidestep")
            : TEXT("Z/X or side + L3 Step   Tap LP, HP, LK or HK in the last 100 ms");
    }
    const bool bBufferOpen = Phase == EPhase::CounterSlip && !RelayStepAttack
        && PhaseSeconds >= CounterSlipTotalSeconds - RelayFormStepBufferSeconds
        && CanConsumeRelayStepAttack(RelayStepReceiver.Get());
    if (RelayForm == ERelayForm::Brace)
    {
        return bBufferOpen ? TEXT("Buffer now: J / Xbox X / Square Angled Hand   K / RB / R1 Range Check")
            : TEXT("Z/X or left/right + L3   Near plant: J / Xbox X / Square Angled Hand");
    }
    if (RelayForm == ERelayForm::Switchstep)
    {
        return bBufferOpen ? TEXT("Buffer now: K / RB / R1 Turning Kick   J / Xbox X / Square Quick Kick")
            : TEXT("Z/X or left/right + L3   Near plant: K / RB / R1 Turning Kick");
    }
    return TEXT("Z/X or left/right + L3   Near plant: J / Xbox X / Square or K / RB / R1");
}

bool ARiverlightDojoFighter::IsRelayFormReceiver(const ARiverlightDojoFighter* Defender) const
{
    return IsValid(Defender) && Defender->Health > 0 && Defender->Phase != EPhase::Down
        && Defender->Opponent.Get() == this && !Defender->bSparringSuspended && !Defender->IsClinchBusy()
        && !Defender->bRisingReaction && Defender->IsKineticGuardResponseGrounded();
}

bool ARiverlightDojoFighter::HasClearRelayFormPath(const ARiverlightDojoFighter& Defender,
    const FVector& Target, float Radius) const
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RelayFormPath), false, this);
    Query.AddIgnoredActor(&Defender);
    const FCollisionShape Probe = FCollisionShape::MakeSphere(Radius);
    return !GetWorld()->SweepTestByChannel(GetActorLocation(), Target, FQuat::Identity, ECC_Visibility, Probe, Query)
        && !GetWorld()->SweepTestByChannel(GetActorLocation(), Target, FQuat::Identity, ECC_Pawn, Probe, Query);
}

bool ARiverlightDojoFighter::HasRelayStepReach(const ARiverlightDojoFighter& Receiver, ERiverlightDojoStrike Move) const
{
    // Peak contact-frame Manny markers in mesh component space, from raw animation readback.
    FVector Marker;
    switch (Move)
    {
        case ERiverlightDojoStrike::RelayStepHandLeft: Marker = FVector(7.227, 69.765, 124.999); break;
        case ERiverlightDojoStrike::RelayStepHandRight: Marker = FVector(-8.790, 64.710, 124.854); break;
        case ERiverlightDojoStrike::RelayStepKickLeft: Marker = FVector(11.446, 120.778, 65.145); break;
        case ERiverlightDojoStrike::RelayStepKickRight: Marker = FVector(-13.105, 76.622, 62.899); break;
        case ERiverlightDojoStrike::RelayRangeCheck: Marker = FVector(-8.736, 94.902, 59.617); break;
        case ERiverlightDojoStrike::RelayQuickLeft: Marker = FVector(6.203, 83.306, 57.137); break;
        case ERiverlightDojoStrike::RelayQuickRight: Marker = FVector(-7.083, 63.487, 60.377); break;
        default: return false;
    }
    const auto* Body = Receiver.GetCapsuleComponent();
    const FVector Center = Body->GetComponentLocation();
    const FVector Bearing = (Center - GetActorLocation()).GetSafeNormal2D();
    if (Bearing.IsNearlyZero())
    {
        return false;
    }
    const FTransform Launch(Bearing.Rotation(), GetActorLocation(), GetActorScale3D());
    const FTransform MeshAtExit(NeutralMeshRotation, NeutralMeshLocation, NeutralMeshScale);
    const FVector Contact = Launch.TransformPosition(MeshAtExit.TransformPosition(Marker));
    const double HalfAxis = Body->GetScaledCapsuleHalfHeight() - Body->GetScaledCapsuleRadius();
    const FVector AxisPoint(Center.X, Center.Y, FMath::Clamp(Contact.Z, Center.Z - HalfAxis, Center.Z + HalfAxis));
    const float LimbRadius = Timing(Move).LimbRadius;
    return FVector::DistSquared(Contact, AxisPoint) <= FMath::Square(Body->GetScaledCapsuleRadius() + LimbRadius - 3.)
        && HasClearRelayFormPath(Receiver, AxisPoint, LimbRadius);
}

void ARiverlightDojoFighter::ClearStandardDefenseInput()
{
    StandardDefense = {};
    GuardPressedAt = -1;
}

bool ARiverlightDojoFighter::CanUseStandardDefense() const
{
    const auto* Rival = StandardDefense.Rival.Get();
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
    return Health > 0 && !bRival && StandardDefense.AttackId != 0 && Rival && Rival->bRival
        && Rival == Opponent.Get() && Rival->GroundSparAttackId == StandardDefense.AttackId
        && GroundSparReceivedAttackId == StandardDefense.AttackId && GroundSparLastAttackerId == Rival->GroundSparId
        && (Phase == EPhase::Ready || (Phase == EPhase::Reacting && ResponseKind == EResponseKind::Guard))
        && (StandardDefense.ReadyDeadline < 0 || GetWorld()->GetTimeSeconds() <= StandardDefense.ReadyDeadline)
        && Court && Court->AllowsStandardDefense(*this, *Rival);
}

bool ARiverlightDojoFighter::CanReachStandardReturn(const ARiverlightDojoFighter& Rival) const
{
    const FVector Offset = Rival.GetActorLocation() - GetActorLocation();
    return Offset.SizeSquared2D() <= FMath::Square(120.0) && FMath::Abs(Offset.Z) <= 20.0
        && HasClearRelayFormPath(Rival, Rival.GetActorLocation(), 13.f);
}

bool ARiverlightDojoFighter::BufferStandardDefenseStep(int32 Side)
{
    if ((Side != -1 && Side != 1) || Phase != EPhase::Reacting || !CanUseStandardDefense()
        || PhaseSeconds < ReactionDuration - StandardDefenseStepBuffer)
    {
        return false;
    }
    if (StandardDefense.Input == EStandardDefenseInput::None)
    {
        StandardDefense.Input = Side < 0 ? EStandardDefenseInput::Left : EStandardDefenseInput::Right;
    }
    return true;
}

bool ARiverlightDojoFighter::HandleStandardDefenseStrike(ERiverlightDojoStrike Move)
{
    if (Move == ERelayStrike::ChargedPunch && !bGuardHeld && CanUseStandardDefense())
    {
        if (StandardDefense.Input == EStandardDefenseInput::Return)
        {
            return true;
        }
        if (StandardDefense.Input == EStandardDefenseInput::None && StandardDefense.bTimed
            && CanReachStandardReturn(*StandardDefense.Rival.Get()))
        {
            StandardDefense.Input = EStandardDefenseInput::Return;
            return true;
        }
    }
    StandardDefense = {};
    return false;
}

void ARiverlightDojoFighter::TickStandardDefense()
{
    if (!StandardDefense.AttackId)
    {
        return;
    }
    if (!CanUseStandardDefense())
    {
        StandardDefense = {};
        return;
    }
    if (StandardDefense.Input == EStandardDefenseInput::None || !AllowsMovement())
    {
        return;
    }

    const auto Input = StandardDefense.Input;
    const auto* Rival = StandardDefense.Rival.Get();
    StandardDefense = {};
    if (Input == EStandardDefenseInput::Return)
    {
        const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
        if (auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr; Court && CanReachStandardReturn(*Rival))
        {
            Court->StartStandardGuardReturn(*this, *Rival);
        }
    }
    else if (Input == EStandardDefenseInput::Retreat)
    {
        StartCounterSlip(0, true);
    }
    else if (CanKeepRelayStepAttack(Rival))
    {
        StartCounterSlip(Input == EStandardDefenseInput::Left ? -1 : 1, true);
    }
}

const TCHAR* ARiverlightDojoFighter::GetStandardDefenseCue() const
{
    if (!CanUseStandardDefense())
    {
        return nullptr;
    }
    if (StandardDefense.Input != EStandardDefenseInput::None)
    {
        return StandardDefense.Input == EStandardDefenseInput::Retreat && bGuardHeld
            ? TEXT("Retreat queued   Release guard") : nullptr;
    }
    if (Phase == EPhase::Reacting && bGuardHeld && CanRouteStandardRetreat()
        && PhaseSeconds >= ReactionDuration - StandardDefenseStepBuffer)
    {
        return StandardDefense.bTimed && CanReachStandardReturn(*StandardDefense.Rival.Get())
            ? TEXT("Timed block: release + HP   |   Retreat: S + Z / back + L3, then release guard")
            : TEXT("Retreat: S + Z / back + L3, then release guard   |   Sidestep: Z/X or side + L3");
    }
    if (StandardDefense.bTimed && CanReachStandardReturn(*StandardDefense.Rival.Get()))
    {
        return Phase == EPhase::Reacting
            ? TEXT("Timed block: release + HP  |  Late recovery: Z/X or side + L3, then release")
            : TEXT("Timed block: release guard and tap HP (5 / RT / R2)");
    }
    return Phase == EPhase::Reacting
        ? TEXT("Late guard recovery: tap Z/X or side + L3, then release guard") : nullptr;
}

bool ARiverlightDojoFighter::CanReturnRelayGuard() const
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
    const auto* Sender = RelayGuardReturn.Sender.Get();
    return RelayGuardReturn.AttackId != 0 && RelayForm == ERelayForm::Brace && UsesRelayForm()
        && IsKineticGuardResponseGrounded() && !IsClinchBusy() && !IsProjectedAttackActive()
        && (!KineticTraversal || !KineticTraversal->OwnsMotion()) && !bSparringSuspended
        && (Phase == EPhase::Ready || (Phase == EPhase::Reacting && ResponseKind == EResponseKind::Guard))
        && Sender == Opponent.Get() && IsRelayFormReceiver(Sender)
        && Court && Court->IsLiveChallengeRival(*Sender)
        && Sender->GroundSparAttackId == RelayGuardReturn.AttackId
        && GroundSparReceivedAttackId == RelayGuardReturn.AttackId && GroundSparLastAttackerId == Sender->GroundSparId
        && FVector::DistSquared2D(GetActorLocation(), Sender->GetActorLocation()) <= FMath::Square(99.)
        && FMath::Abs(GetActorLocation().Z - Sender->GetActorLocation().Z) <= 20.
        && HasClearRelayFormPath(*Sender, Sender->GetActorLocation(), 14.f);
}

void ARiverlightDojoFighter::TickRelayGuardReturn()
{
    if (!RelayGuardReturn.AttackId)
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    const double Recovered = RelayGuardReturn.RecoveredAt;
    const double Actionable = RelayGuardReturn.ActionableAt;
    if (!CanReturnRelayGuard() || (Recovered >= 0 && Actionable < 0 && Now - Recovered > RelayGuardReleaseLimit)
        || (Actionable >= 0 && Now - Actionable > RelayGuardReturnGrace))
    {
        RelayGuardReturn = {};
        return;
    }
    if (Recovered >= 0 && AllowsMovement())
    {
        if (Actionable < 0)
        {
            RelayGuardReturn.ActionableAt = Now;
        }
        if (RelayGuardReturn.bBuffered)
        {
            const FVector Direction = RelayGuardReturn.Sender->GetActorLocation() - GetActorLocation();
            RelayGuardReturn = {};
            TryStrike(ERiverlightDojoStrike::RelayGuardReturn, Direction);
        }
    }
}

bool ARiverlightDojoFighter::CanLinkRelayKick(const ARiverlightDojoFighter& Defender, ERiverlightDojoStrike Followup) const
{
    // Raw Manny ball positions at the peak extension of the unchanged powered clips.
    const bool bLeft = IsLeftRelayKick(Followup);
    const float MarkerSeconds = (bLeft ? 10.f : 12.f) / 30.f;
    const FVector Marker = bLeft ? FVector(9.56, 116.81, 87.16) : FVector(-3.02, 80.99, 67.34);
    if (Defender.GetGroundHitReactionRemaining() <= MarkerSeconds + .025f)
    {
        return false;
    }
    const auto* Body = Defender.GetCapsuleComponent();
    const FVector Bearing = (Body->GetComponentLocation() - GetActorLocation()).GetSafeNormal2D();
    if (FVector::DotProduct(Bearing, GetActorForwardVector()) <= .82)
    {
        return false;
    }
    // Predict the maximum remaining compact recoil. The actual limb still sweeps the live capsule.
    const float RemainingTravel = Defender.ResponseTravel * (1.f - DojoShoveProgress(
        FMath::Clamp(Defender.PhaseSeconds / Defender.ReactionDuration, 0.f, 1.f)));
    const FVector Center = Body->GetComponentLocation() + Defender.ResponseDirection * RemainingTravel;
    const FTransform Launch(Bearing.Rotation(), GetActorLocation(), GetActorScale3D());
    const FTransform MeshAtLaunch(NeutralMeshRotation, NeutralMeshLocation, NeutralMeshScale);
    const FVector Contact = Launch.TransformPosition(MeshAtLaunch.TransformPosition(Marker));
    const double HalfAxis = Body->GetScaledCapsuleHalfHeight() - Body->GetScaledCapsuleRadius();
    const FVector AxisPoint(Center.X, Center.Y, FMath::Clamp(Contact.Z, Center.Z - HalfAxis, Center.Z + HalfAxis));
    const float Radius = Timing(Followup).LimbRadius;
    return FVector::DistSquared(Contact, AxisPoint) <= FMath::Square(Body->GetScaledCapsuleRadius() + Radius - 4.)
        && HasClearRelayFormPath(Defender, AxisPoint, Radius);
}

bool ARiverlightDojoFighter::TryRelayGuardReturnInput()
{
    const bool bWasBuffered = RelayGuardReturn.bBuffered;
    TickRelayGuardReturn();
    if (bWasBuffered && Phase == EPhase::Striking && ActiveStrike == ERiverlightDojoStrike::RelayGuardReturn)
    {
        return true;
    }
    if (bGuardHeld || !RelayGuardReturn.AttackId)
    {
        return false;
    }
    if (Phase == EPhase::Reacting && ReactionDuration - PhaseSeconds <= .09f)
    {
        RelayGuardReturn.bBuffered = true;
        return true;
    }
    if (!AllowsMovement())
    {
        return false;
    }
    RelayGuardReturn.bBuffered = true;
    TickRelayGuardReturn();
    return Phase == EPhase::Striking;
}

void ARiverlightDojoFighter::RequestRelayFormStrike(ERiverlightDojoStrike Input, const FVector& Direction)
{
    const bool bPower = Input == ERiverlightDojoStrike::RoundKick;
    if (RelayForm == ERelayForm::Brace)
    {
        if (bPower && Phase == EPhase::Striking && ActiveStrike == ERiverlightDojoStrike::RelayCheckHand)
        {
            if (PhaseSeconds >= .10f && PhaseSeconds <= .33f && !bLastBlocked
                && (PhaseSeconds <= Timing(ActiveStrike).ActiveUntil || bStrikeLanded))
            {
                RelayFormLinkAttack = GroundSparAttackId;
            }
            return;
        }
        if (AllowsMovement())
        {
            TryStrike(bPower ? ERiverlightDojoStrike::RelayRangeCheck : ERiverlightDojoStrike::RelayCheckHand, Direction);
        }
        return;
    }
    if (bPower && Phase == EPhase::Striking && IsRelayQuickKick(ActiveStrike)
        && PhaseSeconds >= RelayQuickLinkOpen && PhaseSeconds <= RelayQuickLinkClose && !bLastBlocked
        && (PhaseSeconds <= Timing(ActiveStrike).ActiveUntil || bStrikeLanded))
    {
        RelayFormLinkAttack = GroundSparAttackId;
    }
    else if (AllowsMovement())
    {
        TryStrike(bPower
            ? (bRelayLeftLead ? ERiverlightDojoStrike::RelayLeadLeft : ERiverlightDojoStrike::RelayLeadRight)
            : (bRelayLeftLead ? ERiverlightDojoStrike::RelayQuickLeft : ERiverlightDojoStrike::RelayQuickRight), Direction);
    }
}

bool ARiverlightDojoFighter::CanUseRelayJumpStrike() const
{
    return bRelayNaturalJump && !bRelayJumpSpent && AllowsMovement() && IsSoloRelayPractice()
        && IsInRelayCombatArea() && KineticTraversal && !KineticTraversal->UsedSurfaceThisJump() && !bRisingReaction
        && GetCharacterMovement()->IsFalling() && GetVelocity().Z < 0;
}

bool ARiverlightDojoFighter::IsRelayJumpStrikeActive() const
{
    return Phase == EPhase::Striking && IsRelayJumpStrike(ActiveStrike);
}

void ARiverlightDojoFighter::RequestRelayJumpStrike(ERiverlightDojoStrike GroundMove, const FVector& Direction)
{
    if (CanUseRelayJumpStrike())
    {
        TryStrike(GroundMove == ERiverlightDojoStrike::Jab ? ERiverlightDojoStrike::RelayPalm
            : ERiverlightDojoStrike::RelayHeel, Direction);
        return;
    }
    if (IsRelayJumpStrikeActive() && ActiveStrike == ERiverlightDojoStrike::RelayPalm
        && IsSoloRelayPractice() && RelayLandedAt < 0 && !RelayLandingBuffer && !bLastBlocked)
    {
        RelayLandingBuffer = GroundMove;
        RelayBufferUntil = GetWorld()->GetTimeSeconds() + .45;
    }
}

void ARiverlightDojoFighter::CloseStandardLandingChoice()
{
    if (bStandardLandingPalm)
    {
        bStandardLandingClosed = true;
        RelayLandingBuffer.Reset();
        RelayLandingReceiver.Reset();
        RelayLandingAttackId = 0;
    }
}

bool ARiverlightDojoFighter::CanUseRelayTapStance(bool bAllowVault) const
{
    const auto* Movement = GetCharacterMovement();
    const bool bVaultTap = bAllowVault && KineticTraversal && KineticTraversal->IsVaulting()
        && Movement->MovementMode == MOVE_Custom && AllowsMovement() && !bEquipmentReady;
    return IsSoloRelayPractice() && (!AcademyView || !AcademyView->IsSimulatedXR()) && RelayForm == ERelayForm::Standard && !HasRelayBlade() && !HasRelayWeight()
        && !IsClinchBusy() && !bSparringSuspended && !bDojoCrouchHeld && !IsCrouched()
        && DojoCrouchAlpha <= .01f && !IsProjectedAttackActive() && !IsRelayJumpStrikeActive()
        && (bVaultTap || (IsKineticGuardResponseGrounded()
            && (!KineticTraversal || !KineticTraversal->OwnsMotion())));
}

FString ARiverlightDojoFighter::GetRelayGuardSweepCue() const
{
    if (RelayGroupSweep.bCharged && Phase == EPhase::Striking)
    {
        return TEXT("Guard Sweep activated");
    }
    if (RelayGuardSweepCharge.Round)
    {
        const double Now = GetWorld()->GetTimeSeconds();
        const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
        const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
        if (Court && RelayGuardSweepCharge.IsLive(Court->GetRelayGroupSerial(), Now)
            && Court->HasRelayGroupSweepScope(*this))
        {
            return FString::Printf(TEXT("%s   %.1fs"), RelayGuardSweepCharge.bQueued ? TEXT("Guard Sweep queued")
                : bGuardHeld ? TEXT("Guard Sweep earned  |  Release guard")
                : TEXT("Guard Sweep ready  |  Middle Mouse / Xbox View"), RelayGuardSweepCharge.ExpiresAt - Now);
        }
    }
    return {};
}

bool ARiverlightDojoFighter::HasRunningKickPath(const FVector& End, double FloorZ)
{
    auto* Movement = GetCharacterMovement();
    const auto* Capsule = GetCapsuleComponent();
    const FVector Start = Capsule->GetComponentLocation();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RelayRunningKick), false, this);
    FCollisionResponseParams Responses;
    Capsule->InitSweepCollisionParams(Query, Responses);
    if (GetWorld()->SweepTestByChannel(Start, End, Capsule->GetComponentQuat(),
        Capsule->GetCollisionObjectType(), Capsule->GetCollisionShape(), Query, Responses))
    {
        return false;
    }
    for (const double Fraction : {0., .25, .50, .75, 1.})
    {
        FFindFloorResult Floor;
        Movement->FindFloor(FMath::Lerp(Start, End, Fraction), Floor, false);
        if (!Floor.IsWalkableFloor() || Floor.bLineTrace || Floor.HitResult.bStartPenetrating
            || Floor.GetDistanceToFloor() > 6.0 || FMath::Abs(Floor.HitResult.ImpactPoint.Z - FloorZ) > 4.0)
        {
            return false;
        }
    }
    return true;
}

bool ARiverlightDojoFighter::CanKeepRunningKickReceiver(const ARiverlightLiveCourtyard& Court,
    const ARiverlightDojoFighter& Receiver, const FVector& End, const FVector& Bearing) const
{
    const FVector Offset = Receiver.GetActorLocation() - End;
    const auto& Floor = GetCharacterMovement()->CurrentFloor;
    const auto& ReceiverFloor = Receiver.GetCharacterMovement()->CurrentFloor;
    return HasAuthority() && IsLocallyControlled() && IsPlayerControlled() && Health > 0
        && !GroundSparId.IsNone() && !bGuardHeld && Court.UsesSelectedRelayTaps(*this)
        && Court.GetPlayerTarget() == &Receiver && Opponent.Get() == &Receiver
        && Receiver.Opponent.Get() == this && Receiver.Health > 0 && Receiver.Phase != EPhase::Down
        && !Receiver.IsClinchBusy() && Receiver.IsKineticGuardResponseGrounded()
        && Floor.IsWalkableFloor() && ReceiverFloor.IsWalkableFloor()
        && FMath::Abs(ReceiverFloor.HitResult.ImpactPoint.Z - Floor.HitResult.ImpactPoint.Z) <= 14.0
        && FMath::Abs(Offset.Z) <= 14.0 && FVector::DotProduct(Offset, Bearing) > 0.0
        && Court.AllowsRunningKickDestination(*this, End);
}

bool ARiverlightDojoFighter::KeepsRelayFourBeatReceiver(const ARiverlightDojoFighter& Receiver,
    uint32 SourceAttackId) const
{
    const auto& Floor = GetCharacterMovement()->CurrentFloor;
    const auto& OtherFloor = Receiver.GetCharacterMovement()->CurrentFloor;
    const FVector Offset = Receiver.GetActorLocation() - GetActorLocation();
    return HasAuthority() && IsLocallyControlled() && IsPlayerControlled() && GetNetMode() == NM_Standalone
        && SourceAttackId && !GroundSparId.IsNone() && Opponent.Get() == &Receiver
        && GroundSparStrikeTarget.Get() == &Receiver && Receiver.Opponent.Get() == this
        && Health > 0 && Receiver.Health > 0 && !bGuardHeld && !Receiver.IsClinchBusy()
        && Receiver.GroundSparLastAttackerId == GroundSparId
        && Receiver.GroundSparReceivedAttackId == SourceAttackId && Receiver.GetGroundHitReactionRemaining() > 0.f
        && IsKineticGuardResponseGrounded() && Receiver.IsKineticGuardResponseGrounded()
        && Floor.IsWalkableFloor() && OtherFloor.IsWalkableFloor()
        && FMath::Abs(Floor.HitResult.ImpactPoint.Z - OtherFloor.HitResult.ImpactPoint.Z) <= 12.0
        && FMath::Abs(Offset.Z) <= 12.0
        && Offset.SizeSquared2D() >= FMath::Square(94.0) && Offset.SizeSquared2D() <= FMath::Square(116.0);
}

void ARiverlightDojoFighter::TryStrike(ERiverlightDojoStrike Strike, FVector FreeSwingDirection,
    ARiverlightDojoFighter* ConfirmedBranchReceiver)
{
    if (HasRelayWeight())
    {
        return;
    }
    const bool bBranch = ConfirmedBranchReceiver != nullptr;
    ERiverlightDojoStrike Previous = ActiveStrike;
    bool bCanCancel = false;
    const bool bIronreedLink = Strike == ERelayStrike::IronreedLowStepKick;
    if (bIronreedLink)
    {
        const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
        const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
        if (!Court || !Court->AllowsIronreedLink(*this, ConfirmedBranchReceiver, true))
        {
            return;
        }
    }
    else if (bBranch && (!GetCourtyardBranchSource(*ConfirmedBranchReceiver, Previous, bCanCancel, Strike)
        || !bCanCancel || !bStrikeLanded || bLastBlocked))
    {
        return;
    }
    if (Strike == ERelayStrike::RelayTapBodyCheck || Strike == ERelayStrike::RelayTapArcKick)
    {
        const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
        const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
        const auto Required = Strike == ERelayStrike::RelayTapBodyCheck
            ? ERelayStrike::RelayTapHighHook : ERelayStrike::RelayTapBodyCheck;
        if (!bBranch || Previous != Required || !Court || Court->HasRelayGroupRound()
            || !Court->UsesSelectedRelayTaps(*this)
            || !KeepsRelayFourBeatReceiver(*ConfirmedBranchReceiver, GroundSparAttackId))
        {
            return;
        }
    }
    if (Strike == ERelayStrike::RelayTapLeverUppercut)
    {
        const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
        const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
        if (!bBranch || Previous != ERelayStrike::RelayTapShin || !Court
            || !Court->AllowsLeverUppercut(*this, *ConfirmedBranchReceiver)
            || ConfirmedBranchReceiver->GroundSparLastAttackerId != GroundSparId
            || ConfirmedBranchReceiver->GroundSparReceivedAttackId != GroundSparAttackId
            || ConfirmedBranchReceiver->GetGroundHitReactionRemaining() <= 0.f)
        {
            return;
        }
    }
    FRunningKick Kick;
    if (Strike == ERelayStrike::RelayTapRunningKick)
    {
        auto* Receiver = Opponent.Get();
        const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
        const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
        const FVector Offset = Receiver ? Receiver->GetActorLocation() - GetActorLocation() : FVector::ZeroVector;
        const double Gap = Offset.Size2D();
        const FVector Bearing = Offset.GetSafeNormal2D();
        const FVector Velocity = GetVelocity().GetSafeNormal2D();
        const double ApproachSpeed = FVector::DotProduct(GetVelocity(), Bearing);
        const double Budget = FMath::Clamp(Gap - 104.0, 0.0, 34.0);
        const FVector Origin = GetActorLocation();
        const FVector End = Origin + Bearing * Budget;
        const double FloorZ = GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z;
        if (!bBranch && AllowsMovement() && Court && IsValid(Receiver) && Gap >= 120.0 && Gap <= 138.0
            && ApproachSpeed >= 145.0 && FVector::DotProduct(Velocity, Bearing) >= .8660254
            && Budget > UE_KINDA_SMALL_NUMBER && CanKeepRunningKickReceiver(*Court, *Receiver, End, Bearing)
            && HasRunningKickPath(End, FloorZ))
        {
            Kick.Receiver = Receiver;
            Kick.Origin = Origin;
            Kick.Bearing = Bearing;
            Kick.FloorZ = FloorZ;
            Kick.Budget = Budget;
            Kick.bGroup = Court->HasRelayGroupRound();
            Kick.Round = Court->GetRelayGroupSerial();
        }
        else
        {
            Strike = ERelayStrike::RelayTapHighLeg;
        }
    }
    const bool bRunningKick = Strike == ERelayStrike::RelayTapRunningKick;
    const TCHAR* FormClip = RelayFormClip(Strike);
    const TCHAR* TapClip = RelayTapClip(Strike);
    const TCHAR* RivalClip = SelectedRivalClip(Strike);
    const bool bGuardSweep = Strike == ERelayStrike::RelayGroupSweep;
    const bool bCrossPalm = Strike == ERelayStrike::RelayTapGroupCrossPalm;
    const bool bGroupSweep = bGuardSweep || bCrossPalm;
    const auto* SweepMode = bGroupSweep ? GetWorld()->GetAuthGameMode<ARiverlightGameMode>() : nullptr;
    const auto* SweepCourt = SweepMode ? SweepMode->GetLiveCourtyard() : nullptr;
    if (bGroupSweep)
    {
        if (!SweepCourt || !SweepCourt->HasRelayGroupSweepScope(*this)
            || GroundSparId.IsNone() || (bGuardSweep && (!AllowsMovement() || bBranch)))
        {
            return;
        }
        if (bCrossPalm && (!bBranch || Previous != ERelayStrike::RelayTapCross || bEquipmentReady
            || !SweepCourt->UsesSelectedRelayTaps(*this) || ConfirmedBranchReceiver != SweepCourt->GetPlayerTarget()
            || !SweepCourt->AllowsRelayGroupSweepContact(*this, *ConfirmedBranchReceiver)
            || !GroundSparAttackId || ConfirmedBranchReceiver->GroundSparReceivedAttackId != GroundSparAttackId
            || ConfirmedBranchReceiver->GroundSparLastAttackerId != GroundSparId
            || ConfirmedBranchReceiver->GetGroundHitReactionRemaining() <= 0.f))
        {
            return;
        }
        // A branch has already passed GetCourtyardBranchSource's facing cone.
        const FVector Focus = bCrossPalm
            ? (ConfirmedBranchReceiver->GetActorLocation() - GetActorLocation()).GetSafeNormal2D()
            : GetCourtyardFocusBearing();
        if (!Focus.IsNearlyZero())
        {
            FreeSwingDirection = Focus;
        }
    }
    if (RivalClip)
    {
        const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
        const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
        if (!bIronreedLink && (!Court || !Court->AllowsSelectedRivalStrike(*this, Opponent.Get(), Strike)))
        {
            return;
        }
    }
    if (Strike == ERelayStrike::RelayTapGuardReturn
        && (!Opponent || !CanReachStandardReturn(*Opponent) || bGuardHeld))
    {
        return;
    }
    if (IsRelayStepHigh(Strike) && !UsesStandardStepTaps())
    {
        return;
    }
    if (TapClip)
    {
        const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
        const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
        if (!Court || !Court->UsesSelectedRelayTaps(*this)
            || (Court->HasRelayGroupRound() && (GroundSparId.IsNone() || Opponent.Get() != Court->GetPlayerTarget())))
        {
            return;
        }
    }
    if (FormClip && (!UsesRelayForm() || !IsKineticGuardResponseGrounded() || IsClinchBusy()
        || (KineticTraversal && KineticTraversal->OwnsMotion())))
    {
        return;
    }
    const bool bRelayBlade = IsRelayBladeStrike(Strike);
    if (bRelayBlade && (!RelayBlade || !CanShowRelayBladeControls() || !IsInRelayCombatArea()
        || !IsKineticGuardResponseGrounded() || IsClinchBusy()))
    {
        return;
    }
    const bool bRelayAir = IsRelayJumpStrike(Strike);
    if (bRelayAir && !CanUseRelayJumpStrike())
    {
        return;
    }
    const bool bAirHand = Strike == ERiverlightDojoStrike::AirHand;
    const bool bAirFinisher = Strike == ERiverlightDojoStrike::AirFinisher;
    const bool bKineticAir = bKineticAirCombat && (bAirHand || bAirFinisher);
    const bool bLeftPunch = Strike == ERiverlightDojoStrike::LeftPunch;
    const bool bChargedPunch = Strike == ERiverlightDojoStrike::ChargedPunch;
    const bool bCourtyardPlayer = IsLiveCourtyardPlayer();
    const bool bHook = Strike == ERiverlightDojoStrike::Hook || (bCourtyardPursuit && bAirHand);
    const bool bCourtyardPunch = bLeftPunch || bChargedPunch || Strike == ERiverlightDojoStrike::Hook;
    if (bCourtyardPunch && !bCourtyardPlayer)
    {
        const auto* Mode = bLeftPunch ? GetWorld()->GetAuthGameMode<ARiverlightGameMode>() : nullptr;
        const auto* Courtyard = Mode ? Mode->GetLiveCourtyard() : nullptr;
        if (!Courtyard || !Courtyard->IsLiveChallengeRival(*this))
        {
            return;
        }
    }
    const auto* RelayCourt = Cast<ARiverlightLiveCourtyard>(GetOwner());
    const bool bGroupRival = bRival && RelayCourt && RelayCourt->IsRelayGroupRival(*this);
    if (bGroupRival && !RelayCourt->AllowsRelayGroupRivalContact(*this, Opponent.Get()))
    {
        return;
    }
    const bool bGroundKick = IsAcademyGroundKick(Strike);
    if (bGroundKick && (!IsAcademyClinchShovePractice() || !IsKineticGuardResponseGrounded()
        || bGuardHeld || bSparringSuspended || bDojoCrouchHeld || IsCrouched() || DojoCrouchAlpha > 0.01f))
    {
        return;
    }
    const bool bFreeSwing = bCourtyardPlayer && (FormClip || TapClip || bGroupSweep || bRelayBlade || bRelayAir || bCourtyardPunch || bGroundKick || Strike == ERiverlightDojoStrike::Jab
        || Strike == ERiverlightDojoStrike::RoundKick || Strike == ERiverlightDojoStrike::RisingHand);
    if (Strike == ERiverlightDojoStrike::TrackedHand || !HasAuthority()
        || (!bGroupSweep && (Opponent ? Opponent->Phase == EPhase::Down : !bFreeSwing)))
    {
        return;
    }
    if (Strike == ERiverlightDojoStrike::Jab && KineticGuardResponse.AttackSerial != 0 && QueueKineticGuardResponse())
    {
        return;
    }
    if (bKineticAir)
    {
        if (!DojoFlight || !DojoFlight->IsInFlight() || DojoFlight->IsLanding() || bGuardHeld)
        {
            return;
        }
        if (!CanKineticFollowup(Strike))
        {
            const TCHAR* Reason = !Opponent->HasKineticAirWindow() ? TEXT("no_air_window")
                : bAirFinisher ? (bCourtyardPursuit ? TEXT("need_air_hook") : TEXT("need_air_jab")) : TEXT("link_limit");
            LogKineticCombat(TEXT("air_denied"), FString::Printf(TEXT("reason=%s"), Reason));
            return;
        }
        if (Phase != EPhase::Ready || !DojoFlight->CanStrikeDuringPursuit())
        {
            if ((Phase == EPhase::Striking && ActiveStrike == ERiverlightDojoStrike::AirHand && bStrikeLanded)
                || (Phase == EPhase::Ready && DojoFlight->IsTakingOff()))
            {
                BufferedKineticAirStrike = Strike;
                double BufferSeconds = KineticAirBufferSeconds;
                if (bAirFinisher && bCourtyardPursuit && Phase == EPhase::Striking)
                {
                    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
                    const auto* Courtyard = Mode ? Mode->GetLiveCourtyard() : nullptr;
                    if (Courtyard && (Courtyard->IsGuidedSpikeStep(*this)
                        || (!bLastBlocked && Opponent && Courtyard->IsOrdinaryPursuitPair(*this, *Opponent))))
                    {
                        // Carry the actual press through the remaining confirmed hook recovery.
                        // Target, air window and landing are still checked before consumption.
                        BufferSeconds = FMath::Max(BufferSeconds,
                            KineticConfirmedRecoverySeconds - PhaseSeconds + 0.025);
                    }
                }
                KineticAirBufferUntil = GetWorld()->GetTimeSeconds() + BufferSeconds;
                LogKineticCombat(TEXT("air_buffered"), FString::Printf(TEXT("move=%s"), bAirFinisher ? TEXT("spike") : TEXT("air_jab")));
            }
            return;
        }
        BufferedKineticAirStrike.Reset();
    }
    else if (!bRelayAir && (bAirFinisher || (bAirHand ? (!bLaunchPursuit || Phase != EPhase::Ready || !DojoFlight
            || !DojoFlight->CanStrikeDuringPursuit() || !Opponent->IsRisingAirborneReaction() || Opponent->bPursuitFollowed)
        : ((!bBranch && !AllowsMovement()) || !GetCharacterMovement()->IsMovingOnGround()))))
    {
        return;
    }
    if ((Strike == ERiverlightDojoStrike::RisingHand && !CanUseRisingStance())
        || (Strike == ERiverlightDojoStrike::HighSweep && (!bRisingPractice || !bRival)))
    {
        return;
    }

    const FStrikeTiming& Move = Timing(Strike, bCounterPressureStrike, bKineticAir, bCourtyardPursuit && bAirHand);
    UAnimSequence* Sequence = Strike == ERiverlightDojoStrike::RoundKick || bAirFinisher ? KickPose : JabPose;
    if (Strike == ERiverlightDojoStrike::RisingHand || bAirFinisher)
    {
        UAnimSequence* Authored = LoadObject<UAnimSequence>(nullptr, bAirFinisher
            ? TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_AcademySpikeKick.MM_AcademySpikeKick")
            : TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_AcademyRisingHand.MM_AcademyRisingHand"),
            nullptr, LOAD_NoWarn);
        const USkeletalMesh* FighterMesh = GetMesh()->GetSkeletalMeshAsset();
        if (Authored && FighterMesh && Authored->GetSkeleton() == FighterMesh->GetSkeleton())
        {
            Sequence = Authored;
        }
    }
    else if (FormClip || TapClip || RivalClip || bGroupSweep)
    {
        const TCHAR* Clip = bGuardSweep ? TEXT("MM_RelayGroupSweep") : RivalClip ? RivalClip : TapClip ? TapClip : FormClip;
        Sequence = LoadObject<UAnimSequence>(nullptr, *FString::Printf(
            TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/%s.%s"), Clip, Clip));
        const auto* FighterMesh = GetMesh()->GetSkeletalMeshAsset();
        if (!Sequence || !FighterMesh || Sequence->GetSkeleton() != FighterMesh->GetSkeleton())
        {
            return;
        }
    }
    else if (bRelayBlade)
    {
        const TCHAR* Clip = Strike == ERelayStrike::RelayBladeQuick ? TEXT("MM_RelayBladeQuick")
            : Strike == ERelayStrike::RelayBladeOverhead ? TEXT("MM_RelayBladeOverhead") : TEXT("MM_RelayBladeReturn");
        Sequence = LoadObject<UAnimSequence>(nullptr, *FString::Printf(
            TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/%s.%s"), Clip, Clip));
        const USkeletalMesh* FighterMesh = GetMesh()->GetSkeletalMeshAsset();
        if (!Sequence || !FighterMesh || Sequence->GetSkeleton() != FighterMesh->GetSkeleton())
        {
            return;
        }
    }
    else if (bRelayAir)
    {
        Sequence = LoadObject<UAnimSequence>(nullptr, Strike == ERiverlightDojoStrike::RelayPalm
            ? TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_RelayDescendingPalm.MM_RelayDescendingPalm")
            : TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_RelayHeelDrop.MM_RelayHeelDrop"));
        const USkeletalMesh* FighterMesh = GetMesh()->GetSkeletalMeshAsset();
        if (!Sequence || !FighterMesh || Sequence->GetSkeleton() != FighterMesh->GetSkeleton())
        {
            return;
        }
    }
    else if (bGroundKick)
    {
        Sequence = LoadObject<UAnimSequence>(nullptr, Strike == ERiverlightDojoStrike::FrontKick
            ? TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_AcademyFrontKick.MM_AcademyFrontKick")
            : TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_AcademySideKick.MM_AcademySideKick"));
        const USkeletalMesh* FighterMesh = GetMesh()->GetSkeletalMeshAsset();
        if (!Sequence || !FighterMesh || Sequence->GetSkeleton() != FighterMesh->GetSkeleton())
        {
            return;
        }
    }
    else if (bHook)
    {
        Sequence = LoadObject<UAnimSequence>(nullptr,
            TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_AcademyHook.MM_AcademyHook"));
    }
    else if (bLeftPunch || bChargedPunch)
    {
        Sequence = LoadObject<UAnimSequence>(nullptr, bLeftPunch
            ? TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_02.MM_Attack_02")
            : TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_ChargedAttack.MM_ChargedAttack"));
    }
    const FName Limb(Move.Limb);
    if (!Sequence || GetMesh()->GetBoneIndex(Limb) == INDEX_NONE || !GetMesh()->GetAnimInstance())
    {
        return;
    }
    if (bIronreedLink)
    {
        // Leave the opener's native pose and recovery in place if the new montage cannot start.
        auto* Animation = GetMesh()->GetAnimInstance();
        auto* KickPoseInstance = Animation->PlaySlotAnimationAsDynamicMontage(Sequence, TEXT("DefaultSlot"),
            .035f, .13f, Move.Rate, 1);
        if (!KickPoseInstance)
        {
            return;
        }
        CurrentPose = KickPoseInstance;
        TrackSparringPose(IdentifySparringPose(Sequence), Move.Rate);
    }
    if (bBranch && !bIronreedLink && UsesAuthoredKickFeet(Previous))
    {
        SetLocomotionFootIK(true);
    }
    if (!bRelayAir)
    {
        GetCharacterMovement()->StopMovementImmediately();
    }
    if (!bAirHand && !bAirFinisher)
    {
        SetFootworkLean(0.f, 0.f);
    }
    const bool bGroundSparStrike = !GroundSparId.IsNone();
    if (bRunningKick)
    {
        ConsumeMovementInputVector();
        SetActorRotation(Kick.Bearing.Rotation());
    }
    else if (bFreeSwing)
    {
        if (FormClip && IsRelayFormReceiver(Opponent.Get()))
        {
            FreeSwingDirection = Opponent->GetActorLocation() - GetActorLocation();
        }
        if (!FreeSwingDirection.IsNearlyZero())
        {
            SetActorRotation(FreeSwingDirection.GetSafeNormal2D().Rotation());
        }
        else if (const auto* LocalDriver = GetController())
        {
            SetActorRotation(FRotator(0, LocalDriver->GetControlRotation().Yaw, 0));
        }
    }
    else if (bGroupRival && !FreeSwingDirection.IsNearlyZero())
    {
        SetActorRotation(FreeSwingDirection.GetSafeNormal2D().Rotation());
    }
    else if (!bIronreedLink && Opponent && (Strike == ERiverlightDojoStrike::RisingHand || bGroundSparStrike || bAirHand || bAirFinisher))
    {
        const FVector Bearing = (Opponent->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
        if (!Bearing.IsNearlyZero())
        {
            SetActorRotation(Bearing.Rotation());
        }
    }
    RelayGuardReturn = {};
    StandardDefense = {};
    RelayKickBranchSource = 0;
    bRelayKickBranchRevoked = false;
    ActiveStrike = Strike;
    Phase = EPhase::Striking;
    PhaseSeconds = 0;
    ClosestContactCm = TNumericLimits<float>::Max();
    bStrikeLanded = false;
    bContactFeedback = bLastBlocked = false;
    PreviousLimb = GetMesh()->GetBoneLocation(Limb);
    const auto* VisualAppearance = IsValid(IronreedAppearance) ? IronreedAppearance.Get() : GetCompactAppearance();
    bCompactPreviousLimbValid = VisualAppearance && VisualAppearance->TryGetBoneLocation(IronreedStrikeBone(Strike), PreviousVisualLimb);
    bCompactNativeFallback = false;
    bCompactPhantomReported = false;
    CompactClosestSweep.Reset();
    RevokeRelayGroupSweep();
    if (!bIronreedLink)
    {
        const bool bLandingPalm = Strike == ERelayStrike::RelayTapLandingHighPalm;
        PlayPose(Sequence, Move.Rate, bLandingPalm || bRelayAir || FormClip || RivalClip || bGroupSweep || bRunningKick ? .035f : .085f,
            bLandingPalm || bGroupSweep ? .04f : FormClip ? .08f : .13f);
    }
    if (!CurrentPose)
    {
        Phase = EPhase::Ready;
        return;
    }
    if (bRelayBlade)
    {
        PreviousRelayBlade = RelayBlade->GetComponentTransform();
    }
    if (bRelayAir)
    {
        bRelayJumpSpent = true;
        RelayLandedAt = -1;
        RelayLandingBuffer.Reset();
        RelayLandingReceiver.Reset();
        RelayLandingAttackId = 0;
        bRelayLandingSupported = bStandardLandingClosed = bStandardLandingPalm = false;
    }
    if (bKineticGuardResponse && bRival)
    {
        ++KineticStrikeSerial;
    }
    if (UsesAuthoredKickFeet(Strike))
    {
        SetLocomotionFootIK(false);
    }
    Record(FString::Printf(TEXT("%s incoming"), Move.Label));
    const double Separation = Opponent ? FVector::Dist2D(GetActorLocation(), Opponent->GetActorLocation()) : -1.0;
    UE_LOG(LogRiverlightDojo, Display, TEXT("Riverlight dojo strike_begin fighter=%s move=%s clip=%s limb=%s separation_cm=%.1f"),
        FighterName(bRival), Move.Label, *Sequence->GetName(), Move.Limb, Separation);
    if (bGroundSparStrike)
    {
        GroundSparStrikeTarget = bGuardSweep ? nullptr : Opponent.Get();
        GroundSparCommittedTargetId = Opponent ? Opponent->GroundSparId : NAME_None;
        ++GroundSparAttackId;
        if (Strike == ERelayStrike::RelayPalm && bRelayNaturalJump)
        {
            const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
            const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
            bStandardLandingPalm = Court && Court->IsSelectedSoloClinchPair(*this)
                && RelayForm == ERelayForm::Standard && !HasRelayBlade() && !HasRelayWeight() && !bEquipmentReady;
        }
        if (bRunningKick)
        {
            Kick.Attack = GroundSparAttackId;
            RunningKick = Kick;
        }
        if (bGroupSweep)
        {
            RelayGroupSweep.Round = SweepCourt->GetRelayGroupSerial();
            RelayGroupSweep.Attack = GroundSparAttackId;
            if (bGuardSweep && GroundSparAttackId && !bGuardHeld
                && RelayGuardSweepCharge.IsLive(RelayGroupSweep.Round, GetWorld()->GetTimeSeconds()))
            {
                RelayGroupSweep.bCharged = true;
                RelayGuardSweepCharge = {};
                Record(TEXT("Guard Sweep activated"));
            }
            for (int32 Index = 0; Index < UE_ARRAY_COUNT(RelayGroupSweep.Roster); ++Index)
            {
                RelayGroupSweep.Roster[Index] = SweepCourt->GetRelayGroupSlot(Index);
            }
        }
        CourtyardBranchAttackId = bBranch ? GroundSparAttackId : 0;
        CourtyardBranchPreviousAttackId = bBranch ? GroundSparAttackId - 1 : 0;
        bCourtyardJabReturnUsed = bBranch && (bCourtyardJabReturnUsed
            || (Previous == ERiverlightDojoStrike::LeftPunch && Strike == ERiverlightDojoStrike::Jab));
        if (bBranch)
        {
            UE_LOG(LogRiverlightDojo, Display,
                TEXT("[RiverlightAcademyBranch] event=started previous=%s move=%s receiver=%s attack_id=%u cancel=1 defender_recovering=%d defender_remaining_ms=%.1f separation_cm=%.1f"),
                GroundSparMoveName(Previous), GroundSparMoveName(Strike), *ConfirmedBranchReceiver->GroundSparId.ToString(),
                GroundSparAttackId, ConfirmedBranchReceiver->GetGroundHitReactionRemaining() > 0.f,
                ConfirmedBranchReceiver->GetGroundHitReactionRemaining() * 1000.f, Separation);
        }
        UE_LOG(LogRiverlightDojo, Display,
            TEXT("[RiverlightGroundSpar] event=strike_begin fighter_id=%s target_id=%s move=%s attack_id=%u yaw_deg=%.3f separation_cm=%.3f"),
            *GroundSparId.ToString(), *GroundSparCommittedTargetId.ToString(), GroundSparMoveName(Strike, bCourtyardPursuit), GroundSparAttackId,
            GetActorRotation().Yaw, Separation);
    }
    PublishSparring(TEXT("strike_begin"), FString::Printf(TEXT("attack_id=%u clip=%s"), SparringSnapshot.PoseId, *Sequence->GetName()));
    if (bAirHand || bAirFinisher)
    {
        // Sample after facing changes so the sweep starts from this pose and heading.
        PreviousLimb = GetMesh()->GetBoneLocation(Limb);
        LogLaunchPursuit(TEXT("air_begin"), FString::Printf(TEXT("clip=%s separation_cm=%.3f"),
            *Sequence->GetName(), FVector::Dist(GetActorLocation(), Opponent->GetActorLocation())));
        if (bKineticAir)
        {
            LogKineticCombat(TEXT("air_begin"), FString::Printf(TEXT("move=%s"), bAirFinisher ? TEXT("spike") : TEXT("air_jab")));
        }
    }
    if (Strike == ERiverlightDojoStrike::HighSweep)
    {
        HighSweepMinWristZ = TNumericLimits<float>::Max();
        HighSweepMaxWristZ = TNumericLimits<float>::Lowest();
        HighSweepLimbPoint = HighSweepAxisPoint = FVector::ZeroVector;
        UE_LOG(LogRiverlightDojo, Display,
            TEXT("Riverlight rising-fighter event=high_begin fighter=rival clip=%s separation_cm=%.3f active_start_ms=%.3f active_end_ms=%.3f recovery_end_ms=%.3f limb_radius_cm=%.3f yaw_deg=%.3f x_cm=%.3f y_cm=%.3f"),
            *Sequence->GetName(), FVector::Dist2D(GetActorLocation(), Opponent->GetActorLocation()), Move.ActiveFrom * 1000.f,
            Move.ActiveUntil * 1000.f, Move.RecoveryEnd * 1000.f, Move.LimbRadius, GetActorRotation().Yaw,
            GetActorLocation().X, GetActorLocation().Y);
    }
    else if (Strike == ERiverlightDojoStrike::RisingHand)
    {
        UE_LOG(LogRiverlightDojo, Display,
            TEXT("Riverlight rising-fighter event=rising_begin fighter=student clip=%s separation_cm=%.3f active_start_ms=%.3f active_end_ms=%.3f recovery_end_ms=%.3f grounded=1"),
            *Sequence->GetName(), Separation, Move.ActiveFrom * 1000.f,
            Move.ActiveUntil * 1000.f, Move.RecoveryEnd * 1000.f);
    }
}

bool ARiverlightDojoFighter::BeginEquipmentAction(bool bBlade, float Duration)
{
    if (!HasAuthority() || !bEquipmentReady || !AllowsMovement() || !GetCharacterMovement()->IsMovingOnGround())
    {
        return false;
    }
    GetCharacterMovement()->StopMovementImmediately();
    SetFootworkLean(0.f, 0.f);
    if (GetController())
    {
        SetActorRotation(FRotator(0, GetController()->GetControlRotation().Yaw, 0));
    }
    PlayPose(bBlade ? JabPose : GuardPose, bBlade ? 1.43f : 1.0f, 0.075f, 0.13f);
    if (!CurrentPose)
    {
        return false;
    }
    ReactionDuration = Duration;
    PhaseSeconds = 0;
    Phase = EPhase::Equipment;
    PublishSparring(TEXT("equipment_begin"));
    return true;
}

bool ARiverlightDojoFighter::TryBeginProjectedAttack(ERiverlightProjectedMove Move, const FVector& Direction,
    TFunction<void(const FRiverlightProjectedRelease&)> OnRelease)
{
    UCharacterMovementComponent* Movement = GetCharacterMovement();
    const bool bPowered = DojoFlight && DojoFlight->IsInFlight();
    const bool bStable = bPowered ? !DojoFlight->IsTakingOff() && !DojoFlight->IsLanding()
        : Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor();
    const FVector Aim = Direction.GetSafeNormal();
    static const FName NativeHand(TEXT("hand_r"));
    if (!HasAuthority() || GetNetMode() != NM_Standalone || !IsLocallyControlled() || !bStable
        || Phase != EPhase::Ready || Health <= 0 || bGuardHeld || bSparringSuspended
        || bDojoCrouchHeld || IsCrouched() || DojoCrouchAlpha > 0.01f || !OnRelease
        || Direction.ContainsNaN() || Aim.SizeSquared2D() <= UE_SMALL_NUMBER
        || !JabPose || GetMesh()->GetBoneIndex(NativeHand) == INDEX_NONE || !GetMesh()->GetAnimInstance())
    {
        return false;
    }
    // The right arm opens along the base motion while the authored load and turn carry it across the body.
    const FProjectedMoveMotion& Motion = ProjectedMotion(Move);
    PlayPose(JabPose, Motion.Rate, 0.075f, 0.13f);
    if (!CurrentPose)
    {
        return false;
    }
    // The source clip lunges. Projected moves keep the planted capsule while the upper body commits.
    if (FAnimMontageInstance* Montage = GetMesh()->GetAnimInstance()->GetActiveInstanceForMontage(CurrentPose))
    {
        Montage->PushDisableRootMotion();
    }
    if (!bPowered)
    {
        Movement->StopMovementImmediately();
    }
    ProjectedAttack.Origin = FVector::ZeroVector;
    ProjectedAttack.Direction = Aim;
    ++ProjectedAttack.AttackId;
    ProjectedAttack.bPowered = bPowered;
    ProjectedAttack.Move = Move;
    ProjectedAttackStartYaw = GetActorRotation().Yaw;
    ProjectedAttackCallback = MoveTemp(OnRelease);
    Phase = EPhase::ProjectedAttack;
    PhaseSeconds = 0.f;
    bContactFeedback = bLastBlocked = false;
    Record(TEXT("Windup"));
    UE_LOG(LogRiverlightDojo, Display,
        TEXT("[%s] event=windup attack_id=%u fighter_id=%u mode=%s aim_yaw_deg=%.3f aim_pitch_deg=%.3f"),
        Motion.LogName, ProjectedAttack.AttackId, GetUniqueID(), bPowered ? TEXT("powered") : TEXT("ground"),
        Aim.Rotation().Yaw, Aim.Rotation().Pitch);
    return true;
}

void ARiverlightDojoFighter::TickProjectedAttack(float DeltaSeconds)
{
    const bool bPowered = DojoFlight && DojoFlight->IsInFlight();
    if (ProjectedAttack.bPowered != bPowered || (bPowered && DojoFlight->IsLanding())
        || (!bPowered && !GetCharacterMovement()->IsMovingOnGround()))
    {
        EndProjectedAttack(TEXT("movement_changed"));
        return;
    }

    PhaseSeconds += DeltaSeconds;
    const FProjectedMoveMotion& Motion = ProjectedMotion(ProjectedAttack.Move);
    const double AimYaw = ProjectedAttack.Direction.Rotation().Yaw;
    double Yaw = AimYaw;
    float Lean = 0.f;
    if (PhaseSeconds < Motion.Load)
    {
        const float Weight = FMath::SmoothStep(0.f, Motion.Load, PhaseSeconds);
        Yaw = ProjectedAttackStartYaw + FMath::FindDeltaAngleDegrees(ProjectedAttackStartYaw, AimYaw + Motion.LoadYaw) * Weight;
        Lean = -Weight;
    }
    else if (PhaseSeconds < Motion.Follow)
    {
        const float Weight = FMath::SmoothStep(Motion.Load, Motion.Follow, PhaseSeconds);
        Yaw += FMath::Lerp(Motion.LoadYaw, Motion.FollowYaw, Weight);
        Lean = FMath::Lerp(-1.f, 1.f, Weight);
    }
    else
    {
        const float Weight = FMath::SmoothStep(Motion.Follow, Motion.Recover, PhaseSeconds);
        Yaw += Motion.FollowYaw * (1.f - Weight);
        Lean = 1.f - Weight;
    }
    SetActorRotation(FRotator(0, Yaw, 0));
    SetFootworkLean(Motion.Pitch * Lean, Motion.Roll * Lean);
    // Powered flight updates the source mesh earlier in the frame, including when this lean is unchanged.
    if (bPowered)
    {
        ApplyFootworkMeshPose();
    }

    if (ProjectedAttackCallback && PhaseSeconds >= Motion.Release)
    {
        if (ProjectedAttack.Move == ERiverlightProjectedMove::Water && CurrentPose)
        {
            // Keep the wrist extended through the timed feed.
            GetMesh()->GetAnimInstance()->Montage_SetPlayRate(CurrentPose, 0.16f);
        }
        const bool bVisibleHand = GetAcademyVisibleHand(ProjectedAttack.Origin);
        if (!bVisibleHand)
        {
            ProjectedAttack.Origin = GetMesh()->GetBoneLocation(TEXT("hand_r"));
        }
        UE_LOG(LogRiverlightDojo, Display,
            TEXT("[%s] event=release attack_id=%u fighter_id=%u mode=%s startup_ms=%.3f ")
            TEXT("hand=%s origin_x_cm=%.3f origin_y_cm=%.3f origin_z_cm=%.3f facing_yaw_deg=%.3f"),
            Motion.LogName, ProjectedAttack.AttackId, GetUniqueID(), bPowered ? TEXT("powered") : TEXT("ground"),
            PhaseSeconds * 1000.0f, bVisibleHand ? TEXT("vroid_r_hand") : TEXT("native_r_hand"),
            ProjectedAttack.Origin.X, ProjectedAttack.Origin.Y, ProjectedAttack.Origin.Z, GetActorRotation().Yaw);
        Record(ProjectedAttack.Move == ERiverlightProjectedMove::Water ? TEXT("Water released")
            : ProjectedAttack.Move == ERiverlightProjectedMove::Pressure ? TEXT("Pressure released") : TEXT("Slash released"));
        auto Release = MoveTemp(ProjectedAttackCallback);
        ProjectedAttackCallback = nullptr;
        Release(ProjectedAttack);
    }
    if (IsProjectedAttackActive() && PhaseSeconds >= Motion.Recover)
    {
        EndProjectedAttack(nullptr);
    }
}

void ARiverlightDojoFighter::CancelProjectedAttackWindup(const TCHAR* Reason)
{
    if (IsProjectedAttackActive() && ProjectedAttackCallback)
    {
        EndProjectedAttack(Reason);
    }
}

void ARiverlightDojoFighter::EndProjectedAttack(const TCHAR* Reason)
{
    if (!IsProjectedAttackActive())
    {
        return;
    }
    const TCHAR* Event = Reason ? (ProjectedAttackCallback ? TEXT("cancel") : TEXT("interrupted")) : TEXT("recovered");
    UE_LOG(LogRiverlightDojo, Display,
        TEXT("[%s] event=%s attack_id=%u fighter_id=%u mode=%s elapsed_ms=%.3f reason=%s"),
        ProjectedMotion(ProjectedAttack.Move).LogName, Event, ProjectedAttack.AttackId, GetUniqueID(),
        ProjectedAttack.bPowered ? TEXT("powered") : TEXT("ground"),
        PhaseSeconds * 1000.0f, Reason ? Reason : TEXT("complete"));
    ProjectedAttackCallback = nullptr;
    Phase = Health > 0 ? EPhase::Ready : EPhase::Down;
    PhaseSeconds = 0.f;
    SetFootworkLean(0.f, 0.f);
    if (!ProjectedAttack.bPowered && bGuardHeld)
    {
        RefreshGuardPose();
    }
    else
    {
        StopPose(0.10f);
    }
    if (Reason)
    {
        Record(TEXT("Cast interrupted"));
    }
}

void ARiverlightDojoFighter::Tick(float DeltaSeconds)
{
    if (RelayBlade && !CanShowRelayBladeControls())
    {
        LowerRelayBlade();
    }
    Super::Tick(DeltaSeconds);
    if (RelayGuardSweepCharge.Round)
    {
        const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
        auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
        if (!Court || !RelayGuardSweepCharge.IsLive(Court->GetRelayGroupSerial(), GetWorld()->GetTimeSeconds())
            || !Court->HasRelayGroupSweepScope(*this))
        {
            RelayGuardSweepCharge = {};
        }
        else if (RelayGuardSweepCharge.bQueued && Phase != EPhase::Reacting)
        {
            RelayGuardSweepCharge.bQueued = false;
            if (Phase == EPhase::Ready && !bGuardHeld)
            {
                Court->TryRelayGroupSweepInput(*this);
            }
            // TryStrike spends the charge after a successful montage start.
        }
    }
    if ((bRelayNaturalJump || IsRelayJumpStrikeActive()) && (!IsSoloRelayPractice() || bSparringSuspended
        || (DojoFlight && DojoFlight->IsInFlight()) || (Phase != EPhase::Ready && !IsRelayJumpStrikeActive())
        || (!GetCharacterMovement()->IsFalling() && !GetCharacterMovement()->IsMovingOnGround())))
    {
        bRelayNaturalJump = false;
        RelayLandingBuffer.Reset();
        RelayLandedAt = -1;
        if (IsRelayJumpStrikeActive())
        {
            CloseStandardLandingChoice();
            StopPose(.10f);
            Phase = EPhase::Ready;
        }
    }
    if (bAcademyGuardAttempted || (bGuardHeld && UsesAcademyFootwork()))
    {
        RefreshAcademyGuard();
    }
    if (KineticTraversal)
    {
        KineticTraversal->CheckVaultInterruption(*this);
        KineticTraversal->TickWallKickoff(*this);
        RecordKineticLedgePlant();
    }
    if (KineticGuardResponse.AttackSerial != 0 && !IsKineticGuardResponseGrounded())
    {
        ClearKineticGuardResponse(TEXT("left_floor"));
    }
    if (IsValid(IronreedAppearance))
    {
        IronreedAppearance->RecordPose(PhaseName());
    }
    if (DojoFlight && DojoFlight->IsInFlight())
    {
        StandardDefense = {};
        GuardPressedAt = -1;
        if (IsProjectedAttackActive())
        {
            TickProjectedAttack(DeltaSeconds);
        }
        else if (HasAuthority() && Phase == EPhase::Striking && (ActiveStrike == ERiverlightDojoStrike::AirHand
            || ActiveStrike == ERiverlightDojoStrike::AirFinisher))
        {
            TickStrike(DeltaSeconds);
        }
        if (HasAuthority() && bKineticAirCombat)
        {
            TickKineticAirBuffer();
        }
        return;
    }
    if (!HasAuthority())
    {
        TickReplicaClinchPose();
        SampleSparringMotion();
        return;
    }
    TickDojoCrouch(DeltaSeconds);
    TickRelayGuardReturn();
    TickStandardDefense();
    if (JumpPeak > 0)
    {
        JumpPeak = FMath::Max(JumpPeak, GetActorLocation().Z);
    }
    if (!bRival)
    {
        if (bLiveCourtyardCombat && IsPlayerControlled())
        {
            const FRotator View = GetController()->GetControlRotation();
            const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
            const auto* Courtyard = Mode ? Mode->GetLiveCourtyard() : nullptr;
            double Residence = 0.0;
            if (Courtyard && Courtyard->IsCollegeMorning())
            {
                using namespace RiverlightCollegeMorning;
                const FVector Position = GetActorLocation();
                Residence = FMath::SmoothStep(-1160.0, -1100.0, Position.X)
                    * (1.0 - FMath::SmoothStep(DoorX - 20.0, WalkwayTurn.X, Position.X))
                    * (1.0 - FMath::SmoothStep(194.0, 230.0, FMath::Abs(Position.Y - DoorY)))
                    * (1.0 - FMath::SmoothStep(220.0, 290.0, Position.Z));
                Boom->TargetArmLength = FMath::Lerp(500.0f, 108.0f, static_cast<float>(Residence));
                Camera->SetFieldOfView(FMath::Lerp(88.0f, 96.0f, static_cast<float>(Residence)));
            }
            const FRotator CameraRotation(FMath::ClampAngle(View.Pitch - 8.0 * Residence, -75.0, 65.0), View.Yaw, 0);
            Boom->SetWorldRotation(CameraRotation);

            // Start the collision sweep at shoulder height so low rails do not pull the camera into the fighter.
            // Keep the outdoor framing while giving the residence its own shorter sweep.
            const FVector ProbeLift(0, 0, FMath::Lerp(65.0, 36.0, Residence));
            Boom->TargetOffset = ProbeLift;
            Boom->SocketOffset = FMath::Lerp(
                LiveCourtyardCameraSocket - CameraRotation.UnrotateVector(FVector(0, 0, 65)),
                FVector(0, 30, -35), Residence);
            // Keep the residence and the other camera modes on their own stock framing.
            bLiveCameraShoulderSearch = bCourtyardPursuit && Courtyard && Residence <= UE_SMALL_NUMBER
                && Courtyard->IsNearLiveCombatCamera(*this);
            if (!bLiveCameraShoulderSearch)
            {
                LiveCameraArm = Boom->TargetArmLength;
                LiveCameraShoulder = Boom->SocketOffset.Y;
            }
        }
        else if (Opponent && GetController() && GetController()->IsPlayerController())
        {
            const FVector Offset = Opponent->GetActorLocation() - GetActorLocation();
            const float Close = 1.f - FMath::Clamp((Offset.Size2D() - 105.f) / 215.f, 0.f, 1.f);
            CameraSideBlend = FMath::FInterpTo(CameraSideBlend, Close, DeltaSeconds, 4.5f);
            const FRotator View = GetController()->GetControlRotation();
            UpdateKineticClimbView(View, DeltaSeconds);
            const float Orbit = FMath::Min(FMath::Abs(KineticClimbViewYaw) / 45.f, 1.f);
            bool bWallOnLeft = false;
            const bool bWallRun = KineticTraversal && KineticTraversal->GetWallRunSide(bWallOnLeft);
            if (bWallRun)
            {
                KineticWallViewShoulder = bWallOnLeft ? 105.f : -105.f;
            }
            KineticWallViewBlend = FMath::FInterpTo(KineticWallViewBlend, bWallRun ? 1.f : 0.f, DeltaSeconds, 11.f);
            Boom->SetWorldRotation(FRotator(View.Pitch - 4 * CameraSideBlend - 5 * Orbit,
                View.Yaw - 50 * CameraSideBlend + KineticClimbViewYaw, 0));
            Boom->TargetOffset = Offset.GetClampedToMaxSize(190) * (0.38 * CameraSideBlend * (1.f - Orbit));
            const float Shoulder = FMath::Lerp(FMath::Lerp(133.f, 39.f, CameraSideBlend), 46.f, Orbit);
            Boom->SocketOffset = FVector(0, FMath::Lerp(Shoulder, KineticWallViewShoulder, KineticWallViewBlend), 75);
            if (KineticTraversal && !KineticTraversal->OwnsMotion() && GetCharacterMovement()->IsMovingOnGround())
            {
                Boom->SocketOffset.Y = ResolveRiverlightKineticEntryShoulder(*Boom);
            }
        }
        const float GroundSpeed = AllowsMovement() && GetCharacterMovement()->IsMovingOnGround() ? GetVelocity().Size2D() : 0;
        if (GroundSpeed >= 18)
        {
            if (MovePeakSpeed == 0)
            {
                MoveOrigin = GetActorLocation();
            }
            MovePeakSpeed = FMath::Max(MovePeakSpeed, GroundSpeed);
        }
        else if (MovePeakSpeed > 0)
        {
            const FVector Step = GetActorLocation() - MoveOrigin;
            UE_LOG(LogRiverlightDojo, Display, TEXT("Riverlight dojo step delta_cm=%s peak_cm_s=%.1f"),
                *Step.ToCompactString(), MovePeakSpeed);
            MovePeakSpeed = 0;
        }
    }
    const bool bKineticOwnsFacing = KineticTraversal && KineticTraversal->OwnsMotion();
    const FVector FocusBearing = GetCourtyardFocusBearing();
    bCourtyardFocus = !FocusBearing.IsNearlyZero();
    const auto* GuardMode = bRival && bGuardHeld ? GetWorld()->GetAuthGameMode<ARiverlightGameMode>() : nullptr;
    const auto* GuardCourt = GuardMode ? GuardMode->GetLiveCourtyard() : nullptr;
    if (!GuardCourt || !GuardCourt->OwnsJadeguardGuard(*this))
    {
        if (UsesAcademyFootwork() && !bKineticOwnsFacing && Phase == EPhase::Ready
            && GetCharacterMovement()->IsMovingOnGround() && !IsClinchBusy())
        {
            const FVector Facing = bGuardHeld || bCourtyardFocus ? AcademyTargetBearing : GetVelocity().GetSafeNormal2D();
            if (!Facing.IsNearlyZero() && (bGuardHeld || bCourtyardFocus || GetVelocity().SizeSquared2D() >= FMath::Square(18.f)))
            {
                SetActorRotation(FMath::RInterpTo(GetActorRotation(), Facing.Rotation(), DeltaSeconds, 18.f));
            }
        }
        else if (bCourtyardFocus && Phase == EPhase::Ready && GetCharacterMovement()->IsMovingOnGround())
        {
            SetActorRotation(FMath::RInterpTo(GetActorRotation(), FocusBearing.Rotation(), DeltaSeconds, 18));
        }
        else if (bLiveCourtyardCombat && bGuardHeld && IsValid(Opponent) && IsPlayerControlled() && Phase == EPhase::Ready)
        {
            const FVector Bearing = Opponent->GetActorLocation() - GetActorLocation();
            if (Bearing.SizeSquared2D() > 1.0)
            {
                SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0, Bearing.Rotation().Yaw, 0), DeltaSeconds, 18));
            }
        }
        else if (!bKineticOwnsFacing && bFreeTraversal && Phase == EPhase::Ready)
        {
            const FVector Velocity = GetVelocity();
            if (Velocity.SizeSquared2D() >= FMath::Square(18.f))
            {
                const FRotator Facing(0, Velocity.Rotation().Yaw, 0);
                SetActorRotation(FMath::RInterpTo(GetActorRotation(), Facing, DeltaSeconds, 15));
            }
        }
        else if (!bKineticOwnsFacing && bEquipmentReady && Phase == EPhase::Ready && GetController())
        {
            const FRotator Facing(0, GetController()->GetControlRotation().Yaw, 0);
            SetActorRotation(FMath::RInterpTo(GetActorRotation(), Facing, DeltaSeconds, 15));
        }
        else if (!bKineticOwnsFacing && Opponent && Phase == EPhase::Ready && Opponent->Phase != EPhase::Down)
        {
            const FVector2D Offset(Opponent->GetActorLocation() - GetActorLocation());
            if (Offset.SizeSquared() > 1)
            {
                const FRotator Facing(0, FMath::RadiansToDegrees(FMath::Atan2(Offset.Y, Offset.X)), 0);
                SetActorRotation(FMath::RInterpTo(GetActorRotation(), Facing, DeltaSeconds, 15));
            }
        }
    }
    if (Phase == EPhase::CounterSlip)
    {
        TickCounterSlip(DeltaSeconds);
        PreviousMoveVelocity = GetVelocity();
        return;
    }
    if (IsClinchBusy())
    {
        TickClinch(DeltaSeconds);
        PreviousMoveVelocity = GetVelocity();
        SampleSparringMotion();
        return;
    }
    if (IsProjectedAttackActive())
    {
        TickProjectedAttack(DeltaSeconds);
        return;
    }
    if (Phase == EPhase::Striking)
    {
        TickStrike(DeltaSeconds);
    }
    else if (Phase == EPhase::Equipment && (PhaseSeconds += DeltaSeconds) >= ReactionDuration)
    {
        Phase = EPhase::Ready;
        RefreshGuardPose();
        PublishSparring(TEXT("equipment_ready"));
    }
    else if (Phase == EPhase::Reacting)
    {
        TickReaction(DeltaSeconds);
    }
    else if (CompactBackstepMotion)
    {
        TickCompactBackstep();
    }
    else if (bRival && bPressure && !bNetworkSparring && Phase == EPhase::Ready)
    {
        TickRival();
    }
    if (KineticGuardResponse.AttackSerial != 0)
    {
        TickKineticGuardResponse();
    }
    ReadFootwork(DeltaSeconds);
    SampleSparringMotion();
}

void ARiverlightDojoFighter::TickReaction(float DeltaSeconds)
{
    if (bRisingReaction)
    {
        TickRisingReaction(DeltaSeconds);
        return;
    }

    const float Before = FMath::Clamp(PhaseSeconds / ReactionDuration, 0.f, 1.f);
    PhaseSeconds += DeltaSeconds;
    const float After = FMath::Clamp(PhaseSeconds / ReactionDuration, 0.f, 1.f);
    float Travel = ResponseTravel * (DojoShoveProgress(After) - DojoShoveProgress(Before));
    if (RelayGuardSweepResponseRound && Travel > 0)
    {
        const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
        const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
        const float Safe = Court ? Court->LimitRelayGuardSweepRecoil(*this, RelayGuardSweepResponseRound,
            ResponseDirection, Travel) : 0.f;
        if (Safe < Travel)
        {
            ResponseTravel = 0;
        }
        Travel = Safe;
    }
    const FVector Previous = GetActorLocation();
    if (bRelayOverheadGuardRecoil && Travel > 0)
    {
        const auto* Movement = GetCharacterMovement();
        FFindFloorResult Floor;
        Movement->FindFloor(Previous + ResponseDirection * Travel, Floor, false);
        if (!Movement->IsMovingOnGround() || !Movement->CurrentFloor.IsWalkableFloor() || !Floor.IsWalkableFloor()
            || FMath::Abs(Floor.HitResult.ImpactPoint.Z - Movement->CurrentFloor.HitResult.ImpactPoint.Z) > 4.f)
        {
            ResponseTravel = Travel = 0.f;
        }
    }
    FHitResult RecoilHit;
    const bool bCheckedRecoil = RelayGuardSweepResponseRound || bRelayOverheadGuardRecoil;
    AddActorWorldOffset(ResponseDirection * Travel, true, bCheckedRecoil ? &RecoilHit : nullptr);
    if (bCheckedRecoil && RecoilHit.bBlockingHit)
    {
        ResponseTravel = 0;
    }
    ResponseSpeed = static_cast<float>(FVector::Dist2D(Previous, GetActorLocation()) / FMath::Max(0.001f, DeltaSeconds));
    ResponsePeakSpeed = FMath::Max(ResponsePeakSpeed, ResponseSpeed);
    if (bCounterReactionLean)
    {
        // Keep the directional receiving montage and layer weight around the planted-foot pivot.
        const float Weight = FMath::Sin(UE_PI * FMath::Sqrt(After));
        const float Strength = ResponseKind == EResponseKind::Heavy ? 15.0f : 5.5f;
        SetFootworkLean(-Strength * Weight * FVector::DotProduct(ResponseDirection, GetActorForwardVector()),
            Strength * Weight * FVector::DotProduct(ResponseDirection, GetActorRightVector()));
    }
    if (PhaseSeconds >= NextResponseSample)
    {
        NextResponseSample = PhaseSeconds + 0.055f;
        LogResponse(TEXT("reaction_sample"));
    }
    if (After >= 1.f)
    {
        FinishReaction();
    }
}

void ARiverlightDojoFighter::FinishReaction()
{
    bRelayOverheadGuardRecoil = false;
    RelayGuardSweepResponseRound = 0;
    if (KineticImpact)
    {
        KineticImpact->ClearReaction(TEXT("recovery"));
    }
    if (bCounterReactionLean || bRisingReaction)
    {
        bCounterReactionLean = bRisingReaction = false;
        SetFootworkLean(0.f, 0.f);
    }
    UE_LOG(LogRiverlightDojo, Display, TEXT("Riverlight dojo receiver_ready fighter=%s duration_ms=%.1f displacement_cm=%.1f hp=%d"),
        FighterName(bRival), PhaseSeconds * 1000, FVector::Dist2D(ResponseStart, GetActorLocation()), Health);
    Phase = Health > 0 ? EPhase::Ready : EPhase::Down;
    if (StandardDefense.AttackId && Phase == EPhase::Ready && ResponseKind == EResponseKind::Guard)
    {
        StandardDefense.ReadyDeadline = GetWorld()->GetTimeSeconds() + StandardDefenseReadyGrace;
    }
    if (RelayGuardReturn.AttackId && Phase == EPhase::Ready && ResponseKind == EResponseKind::Guard)
    {
        RelayGuardReturn.RecoveredAt = GetWorld()->GetTimeSeconds();
        if (AllowsMovement())
        {
            RelayGuardReturn.ActionableAt = RelayGuardReturn.RecoveredAt;
        }
    }
    RefreshGuardPose();
    LogResponse(TEXT("reaction_ready"));
    if (!GroundSparId.IsNone() && !GroundSparLastAttackerId.IsNone())
    {
        UE_LOG(LogRiverlightDojo, Display,
            TEXT("[RiverlightGroundSpar] event=%s fighter_id=%s attacker_id=%s attack_id=%u hp=%d duration_ms=%.3f displacement_cm=%.3f"),
            Phase == EPhase::Ready ? TEXT("receiver_ready") : TEXT("receiver_down"), *GroundSparId.ToString(),
            *GroundSparLastAttackerId.ToString(), GroundSparReceivedAttackId, Health,
            PhaseSeconds * 1000.0, FVector::Dist2D(ResponseStart, GetActorLocation()));
    }
    PublishSparring(TEXT("receiver_ready"));
    if (bNetworkSparring)
    {
        LogSparring(TEXT("recovery"), FString::Printf(TEXT("kind=%s recovery_ms=%.3f displacement_cm=%.3f"),
            ResponseName(ResponseKind), PhaseSeconds * 1000.0, FVector::Dist2D(ResponseStart, GetActorLocation())));
    }
    if (Phase == EPhase::Ready)
    {
        if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightSparringGameMode>())
        {
            Mode->NotifyFighterRecovered(*this);
        }
        else if (auto* AcademyMode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>())
        {
            AcademyMode->NotifyDojoRecovered(*this);
        }
    }
}

void ARiverlightDojoFighter::TickRisingReaction(float DeltaSeconds)
{
    PhaseSeconds += DeltaSeconds;
    const auto* Movement = GetCharacterMovement();
    if (Movement->IsFalling())
    {
        bRisingLeftFloor = true;
        RisingPeakZ = FMath::Max(RisingPeakZ, GetActorLocation().Z);
        const float Weight = FMath::Clamp(static_cast<float>((GetActorLocation().Z - ResponseStart.Z) / 38.0), 0.f, 1.f);
        SetFootworkLean(-15.f * Weight * FVector::DotProduct(ResponseDirection, GetActorForwardVector()),
            11.f * Weight * FVector::DotProduct(ResponseDirection, GetActorRightVector()));
        if (PhaseSeconds >= RisingNextFlightSample)
        {
            RisingNextFlightSample = PhaseSeconds + 0.035f;
            LogRisingFlight(TEXT("air_sample"));
        }
        return;
    }
    if (bRisingLanded && Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor())
    {
        const float GroundSeconds = PhaseSeconds - RisingLandingAt;
        SetFootworkLean(FMath::Lerp(-5.5f, 0.f, FMath::Clamp(GroundSeconds / RisingLandingRecovery, 0.f, 1.f)), 0.f);
        if (GroundSeconds >= RisingLandingRecovery)
        {
            LogRisingFlight(TEXT("land_ready"));
            const double RecoveryMs = GroundSeconds * 1000.0;
            FinishReaction();
            if (KineticLaunchAt >= 0.0)
            {
                LogKineticCombat(TEXT("rival_ready"), FString::Printf(TEXT("walkable=1 actionable=%d recovery_ms=%.3f"),
                    Phase == EPhase::Ready, RecoveryMs));
            }
            if (bPursuitFollowed)
            {
                LogLaunchPursuit(TEXT("rival_ready"), FString::Printf(TEXT("walkable=1 recovery_ms=%.3f"), RecoveryMs));
            }
        }
    }
    else if (!bRisingLeftFloor && PhaseSeconds > 0.45f)
    {
        SetLocomotionFootIK(true);
        LogRisingFlight(TEXT("launch_refused"));
        FinishReaction();
    }
}

void ARiverlightDojoFighter::LogRisingFlight(const TCHAR* Event) const
{
    const auto* Movement = GetCharacterMovement();
    const FVector Position = GetActorLocation();
    UE_LOG(LogRiverlightDojo, Display,
        TEXT("Riverlight rising-fighter event=%s fighter=%s elapsed_ms=%.3f airtime_ms=%.3f rise_cm=%.3f peak_rise_cm=%.3f travel_cm=%.3f floor_z_cm=%.3f x_cm=%.3f y_cm=%.3f z_cm=%.3f vx_cm_s=%.3f vy_cm_s=%.3f vz_cm_s=%.3f grounded=%d hp=%d launch_up_cm_s=%.3f launch_away_cm_s=%.3f"),
        Event, FighterName(bRival), PhaseSeconds * 1000.f, (bRisingLanded ? RisingLandingAt : PhaseSeconds) * 1000.f,
        Position.Z - ResponseStart.Z, RisingPeakZ - ResponseStart.Z, FVector::Dist2D(Position, ResponseStart),
        RisingFloorZ, Position.X, Position.Y, Position.Z, GetVelocity().X, GetVelocity().Y, GetVelocity().Z,
        bRisingLanded || Movement->IsMovingOnGround(), Health, RisingImpulse.Z, RisingImpulse.Size2D());
}

void ARiverlightDojoFighter::LogResponse(const TCHAR* Event) const
{
    const double FloorZ = GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z;
    const FVector Left = GetMesh()->GetBoneLocation(TEXT("ball_l"));
    const FVector Right = GetMesh()->GetBoneLocation(TEXT("ball_r"));
    LogForm(Event, FString::Printf(TEXT("kind=%s duration_ms=%.3f elapsed_ms=%.3f planned_cm=%.3f displacement_cm=%.3f shove_cm_s=%.3f peak_shove_cm_s=%.3f dir_x=%.6f dir_y=%.6f hp=%d floor_z_cm=%.3f foot_l_height_cm=%.3f foot_r_height_cm=%.3f"),
        ResponseName(ResponseKind), ReactionDuration * 1000.0, PhaseSeconds * 1000.0, ResponseTravel,
        FVector::Dist2D(ResponseStart, GetActorLocation()), ResponseSpeed, ResponsePeakSpeed, ResponseDirection.X, ResponseDirection.Y,
        Health, FloorZ, Left.Z - FloorZ, Right.Z - FloorZ));
}

void ARiverlightDojoFighter::Jump()
{
    if (IsRelayJumpStrikeActive())
    {
        return;
    }
    if (!KineticTraversal || !KineticTraversal->PressJump(*this))
    {
        Super::Jump();
    }
}

void ARiverlightDojoFighter::StopJumping()
{
    if (KineticTraversal)
    {
        KineticTraversal->ReleaseJump();
    }
    Super::StopJumping();
}

void ARiverlightDojoFighter::OnJumped_Implementation()
{
    Super::OnJumped_Implementation();
    if (JumpCurrentCount == 1)
    {
        bRelayNaturalJump = IsSoloRelayPractice() && AllowsMovement() && !bRisingReaction;
        bRelayJumpSpent = false;
    }
    if (KineticTraversal)
    {
        KineticTraversal->Jumped(*this);
    }
    if (!KineticTraversal || JumpCurrentCount <= 1 || JumpPeak <= 0.0)
    {
        JumpStart = JumpPeak = GetActorLocation().Z;
    }
}

void ARiverlightDojoFighter::Landed(const FHitResult& Hit)
{
    Super::Landed(Hit);
    bRelayLandingSupported = bRelayNaturalJump && Hit.IsValidBlockingHit() && GetCharacterMovement()->IsWalkable(Hit);
    bRelayNaturalJump = false;
    if (IsRelayJumpStrikeActive())
    {
        RelayLandedAt = GetWorld()->GetTimeSeconds();
    }
    FVector CompletedMantleNormal = FVector::ZeroVector;
    const bool bCompletedMantle = KineticTraversal && KineticTraversal->Landed(*this, Hit, CompletedMantleNormal);
    if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>())
    {
        if (auto* Court = Mode->GetLiveCourtyard(); Court && IsPlayerControlled())
        {
            Court->ObserveTideLampLanding(*this, Hit, CompletedMantleNormal);
        }
    }
    if (bCompletedMantle && IsPlayerControlled())
    {
        if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>())
        {
            if (IsSoloRelayPractice() && Hit.GetComponent()
                && Hit.GetComponent()->GetFName() == FName(TEXT("RelayMantleDeck")))
            {
                if (auto* Driver = Cast<ARiverlightPlayerController>(GetController()))
                {
                    Driver->SetTimedFeedback(TEXT("Mantle complete"));
                }
            }
            else if (!IsLiveCourtyardPlayer())
            {
                Mode->OfferTerraceCounter();
            }
        }
    }
    if (bLiveCourtyardCombat && JumpPeak > JumpStart + 12.0 && !GroundSparId.IsNone())
    {
        UE_LOG(LogRiverlightDojo, Display, TEXT("[RiverlightLiveCourtyard] event=jump_landed fighter_id=%s rise_cm=%.1f"),
            *GroundSparId.ToString(), JumpPeak - JumpStart);
    }
    if (HasAuthority() && Phase == EPhase::ClinchAir)
    {
        ObserveClinchLanding(Hit);
    }
    if (bRisingReaction && bRisingLeftFloor)
    {
        if (KineticImpact)
        {
            KineticImpact->ClearReaction(TEXT("landing"));
        }
        bRisingLanded = true;
        RisingLandingAt = PhaseSeconds;
        RisingFloorZ = Hit.ImpactPoint.Z;
        if (bPursuitFollowed && HasAuthority())
        {
            const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
            if (auto* Courtyard = Mode ? Mode->GetLiveCourtyard() : nullptr)
            {
                Courtyard->ObserveGuidedAirTouchdown(*this, Hit);
            }
        }
        SetLocomotionFootIK(true);
        SetFootworkLean(-5.5f, 0.f);
        PlayPose(LandPose, 1.25f, 0.035f, 0.10f);
        LogRisingFlight(TEXT("land"));
        if (KineticLaunchAt >= 0.0)
        {
            LogKineticCombat(TEXT("rival_land"), FString::Printf(TEXT("floor_z_cm=%.3f walkable=%d impact_cm_s=%.3f"),
                RisingFloorZ, GetCharacterMovement()->IsWalkable(Hit), -GetVelocity().Z));
        }
        if (bPursuitFollowed)
        {
            LogLaunchPursuit(TEXT("rival_land"), FString::Printf(TEXT("floor_z_cm=%.3f normal_z=%.3f walkable=%d impact_cm_s=%.3f"),
                RisingFloorZ, Hit.ImpactNormal.Z, GetCharacterMovement()->IsWalkable(Hit), -GetVelocity().Z));
        }
    }
    if (JumpPeak > 0)
    {
        UE_LOG(LogRiverlightDojo, Display, TEXT("Riverlight dojo landed fighter=%s rise_cm=%.1f ground_z_cm=%.1f"),
            FighterName(bRival), JumpPeak - JumpStart, Hit.ImpactPoint.Z);
        JumpPeak = 0;
    }
}

void ARiverlightDojoFighter::SetPracticeGate(ARiverlightPracticeGate* Gate)
{
    PracticeGate = Gate;
    bReportedPracticeGateBlock = false;
}

void ARiverlightDojoFighter::SetPracticeFord(ARiverlightPracticeFord* Ford)
{
    PracticeFord = Ford;
}

void ARiverlightDojoFighter::NotifyHit(UPrimitiveComponent* MyComp, AActor* Other, UPrimitiveComponent* OtherComp,
    bool bSelfMoved, FVector HitLocation, FVector HitNormal, FVector NormalImpulse, const FHitResult& Hit)
{
    Super::NotifyHit(MyComp, Other, OtherComp, bSelfMoved, HitLocation, HitNormal, NormalImpulse, Hit);
    if (bLiveCourtyardCombat && HasAuthority() && IsValid(Opponent) && bSelfMoved && Hit.bBlockingHit
        && MyComp == GetCapsuleComponent() && IsClinchReceiverAirborne())
    {
        if (auto* Furniture = Cast<ARiverlightWaterfrontProp>(Other);
            Furniture && Furniture->BreakFromThrow(*Opponent, *this, ClinchLaunchVelocity, Hit))
        {
            return;
        }
        if (auto* Screen = Cast<ARiverlightPracticeGate>(Other); Screen && !Screen->IsOpen()
            && Screen->IsGateBlocker(OtherComp))
        {
            UE_LOG(LogRiverlightDojo, Display,
                TEXT("[RiverlightLiveCourtyard] event=throw_screen thrower=%s receiver=%s hit=%s screen=%s"),
                *Opponent->GroundSparId.ToString(), *GroundSparId.ToString(),
                *Hit.ImpactPoint.ToCompactString(), *Screen->GetName());
            Screen->ApplyStrike(*Opponent, TEXT("clinch_throw"), Screen->GetFullIntegrity(), Hit, PhaseSeconds,
                Hit.ImpactPoint, 0.0, GetCapsuleComponent()->GetScaledCapsuleRadius());
            return;
        }
    }
    const auto* Gate = PracticeGate.Get();
    const auto* Movement = GetCharacterMovement();
    if (bReportedPracticeGateBlock || bRival || !IsPlayerControlled() || !bSelfMoved || !Hit.bBlockingHit
        || !Gate || Other != Gate || MyComp != GetCapsuleComponent() || !Gate->IsGateBlocker(OtherComp)
        || !Movement->IsMovingOnGround() || !Movement->CurrentFloor.IsWalkableFloor())
    {
        return;
    }
    bReportedPracticeGateBlock = true;
    const FVector Position = GetActorLocation();
    UE_LOG(LogRiverlightDojo, Display,
        TEXT("[RiverlightPracticeGate] event=body_block pawn_id=%u gate_id=%u collider=%s grounded=1 walkable=1 integrity=%d x_cm=%.3f y_cm=%.3f z_cm=%.3f hit_x_cm=%.3f normal_x=%.5f"),
        GetUniqueID(), Gate->GetUniqueID(), *GetNameSafe(OtherComp), Gate->GetIntegrity(),
        Position.X, Position.Y, Position.Z, Hit.ImpactPoint.X, Hit.ImpactNormal.X);
}

void ARiverlightDojoFighter::TickRelayGroupSweep(float PriorSeconds, float DeltaSeconds, const FVector& Limb)
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
    const auto* Animation = GetMesh()->GetAnimInstance();
    // Terminal tap cleanup clears input state; the committed attack is owned by the round and strike serial.
    const bool bCrossPalm = ActiveStrike == ERelayStrike::RelayTapGroupCrossPalm;
    if (!RelayGroupSweep.Attack || RelayGroupSweep.Attack != GroundSparAttackId
        || !Court || Court->GetRelayGroupSerial() != RelayGroupSweep.Round || !Court->HasRelayGroupSweepScope(*this)
        || (bCrossPalm && (bGuardHeld || bEquipmentReady || !GroundSparStrikeTarget.IsValid()
            || GroundSparStrikeTarget.Get() != Opponent.Get() || GroundSparStrikeTarget.Get() != Court->GetPlayerTarget()))
        || !CurrentPose || !Animation || !Animation->Montage_IsPlaying(CurrentPose))
    {
        RevokeRelayGroupSweep();
        return;
    }
    const auto& Move = Timing(ActiveStrike);
    if (PhaseSeconds < Move.ActiveFrom || PriorSeconds > Move.ActiveUntil)
    {
        return;
    }
    const double Span = FMath::Max(static_cast<double>(DeltaSeconds), UE_SMALL_NUMBER);
    FVector First = FMath::Lerp(PreviousLimb, Limb, FMath::Clamp((Move.ActiveFrom - PriorSeconds) / Span, 0.0, 1.0));
    FVector Last = FMath::Lerp(PreviousLimb, Limb, FMath::Clamp((Move.ActiveUntil - PriorSeconds) / Span, 0.0, 1.0));
    const double MinimumZ = GetCapsuleComponent()->GetComponentLocation().Z
        - GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + Move.MinimumContactHeight;
    if (!ClipSweepAboveHeight(First, Last, MinimumZ))
    {
        return;
    }

    const auto Shape = FCollisionShape::MakeSphere(Move.LimbRadius);
    FCollisionObjectQueryParams Obstructions;
    Obstructions.AddObjectTypesToQuery(ECC_Pawn);
    Obstructions.AddObjectTypesToQuery(ECC_WorldStatic);
    Obstructions.AddObjectTypesToQuery(ECC_WorldDynamic);
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(RelayGroupSweep.Roster); ++Index)
    {
        const uint8 Bit = 1 << Index;
        auto* Rival = RelayGroupSweep.Roster[Index].Get();
        if ((RelayGroupSweep.Spent & Bit) || !IsValid(Rival) || Rival != Court->GetRelayGroupSlot(Index)
            || Rival->Phase == EPhase::Down || !Rival->IsKineticGuardResponseGrounded()
            || !Court->AllowsRelayGroupSweepContact(*this, *Rival))
        {
            continue;
        }

        const auto* Capsule = Rival->GetCapsuleComponent();
        const FVector Center = Capsule->GetComponentLocation();
        if (bCrossPalm && FVector::DotProduct((Center - GetActorLocation()).GetSafeNormal2D(), GetActorForwardVector()) < .5f)
        {
            continue;
        }
        const double Radius = Capsule->GetScaledCapsuleRadius();
        const FVector Axis = Capsule->GetUpVector() * (Capsule->GetScaledCapsuleHalfHeight() - Radius);
        FVector OnLimb, OnBody;
        FMath::SegmentDistToSegmentSafe(First, Last, Center - Axis, Center + Axis, OnLimb, OnBody);
        const double SkinDistance = FVector::Distance(OnLimb, OnBody) - Radius;
        if (SkinDistance > Move.LimbRadius)
        {
            continue;
        }

        FCollisionQueryParams Query(SCENE_QUERY_STAT(RelayGroupSweep), false, this);
        Query.AddIgnoredActor(Rival);
        if (GetWorld()->SweepTestByObjectType(GetActorLocation(), OnBody, FQuat::Identity, Obstructions, Shape, Query)
            || GetWorld()->SweepTestByObjectType(First, OnLimb, FQuat::Identity, Obstructions, Shape, Query)
            || GetWorld()->LineTraceTestByChannel(GetActorLocation(), OnBody, ECC_Visibility, Query))
        {
            continue;
        }

        RelayGroupSweep.Spent |= Bit;
        const int32 Before = Rival->Health;
        const uint32 Round = RelayGroupSweep.Round;
        const uint32 Attack = RelayGroupSweep.Attack;
        const bool bCharged = RelayGroupSweep.bCharged;
        Rival->ReceiveStrike(*this, ActiveStrike, OnLimb, PhaseSeconds, SkinDistance, -1.0,
            (Last - First).GetSafeNormal());
        const bool bReceiverBlocked = bLastBlocked;
        const bool bCleanHit = !bReceiverBlocked && Rival->Health < Before;
        if (bCharged && bCleanHit)
        {
            Court->BeginRelayRegroup(*this, *Rival, Index, Round, Attack,
                Move.RecoveryEnd - PhaseSeconds, Move.ActiveUntil - PhaseSeconds);
        }
        RelayGroupSweep.bBlocked |= bReceiverBlocked;
        RelayGroupSweep.bCleanHit |= bCleanHit;
        bStrikeLanded = RelayGroupSweep.bBlocked || RelayGroupSweep.bCleanHit;
        bLastBlocked = RelayGroupSweep.bBlocked && !RelayGroupSweep.bCleanHit;
        if (RelayGroupSweep.bBlocked && RelayGroupSweep.bCleanHit)
        {
            Record(bCrossPalm ? TEXT("Cross Palm: hit and blocked") : TEXT("Group Sweep: hit and blocked"));
        }
    }
}

bool ARiverlightDojoFighter::TickRunningKick(const ARiverlightLiveCourtyard* Court, ARiverlightDojoFighter* Receiver,
    float& SampleSeconds, bool& bSweepPriorLimb)
{
    constexpr float PlantSeconds = 5.f / 30.f;
    auto& Kick = RunningKick;
    if (Kick.Budget <= UE_KINDA_SMALL_NUMBER || bStrikeLanded)
    {
        return false;
    }
    const FVector End = Kick.Origin + Kick.Bearing * Kick.Budget;
    const auto* Animation = GetMesh()->GetAnimInstance();
    if (!Court || !IsValid(Receiver) || Kick.Receiver.Get() != Receiver || Kick.Attack != GroundSparAttackId
        || Kick.bGroup != Court->HasRelayGroupRound() || Kick.Round != Court->GetRelayGroupSerial()
        || !CurrentPose || !Animation || !Animation->Montage_IsPlaying(CurrentPose)
        || !CanKeepRunningKickReceiver(*Court, *Receiver, End, Kick.Bearing)
        || !GetActorLocation().Equals(Kick.Origin + Kick.Bearing * Kick.Accepted, .2))
    {
        Kick = {};
        return false;
    }

    SampleSeconds = Animation->Montage_GetPosition(CurrentPose);
    const FStrikeTiming& Move = Timing(ActiveStrike);
    if (SampleSeconds > Move.ActiveUntil)
    {
        Kick = {};
        return false;
    }
    const double Desired = Kick.Budget * FMath::Clamp(SampleSeconds / PlantSeconds, 0.f, 1.f);
    const double Remaining = Desired - Kick.Accepted;
    if (Remaining > UE_SMALL_NUMBER)
    {
        const double CarryClearance = GetCapsuleComponent()->GetScaledCapsuleRadius()
            + Receiver->GetCapsuleComponent()->GetScaledCapsuleRadius() + 6.0;
        if (SampleSeconds >= Move.ActiveFrom
            || FVector::DotProduct(Receiver->GetActorLocation() - End, Kick.Bearing) < CarryClearance
            || !HasRunningKickPath(End, Kick.FloorZ))
        {
            Kick = {};
            return false;
        }
        FHitResult Hit;
        AddActorWorldOffset(Kick.Bearing * Remaining, true, &Hit);
        const FVector Actual = GetActorLocation() - Kick.Origin;
        const double Accepted = FVector::DotProduct(Actual, Kick.Bearing);
        if (Hit.bBlockingHit || !Actual.Equals(Kick.Bearing * Desired, .02) || Accepted <= Kick.Accepted)
        {
            Kick = {};
            return false;
        }
        Kick.Accepted = Accepted;
        auto* Movement = GetCharacterMovement();
        Movement->FindFloor(GetActorLocation(), Movement->CurrentFloor, false);
        // Never sweep a limb from the old position through the carry, even on a long tick.
        return false;
    }
    if (SampleSeconds < Move.ActiveFrom
        || FMath::Abs(Kick.Budget - Kick.Accepted) > .02)
    {
        return false;
    }
    if (Kick.PreviousActiveSample >= SampleSeconds)
    {
        return false;
    }
    GetMesh()->HandleExistingParallelEvaluationTask(true, true);
    bSweepPriorLimb = Kick.PreviousActiveSample >= Move.ActiveFrom;
    Kick.PreviousActiveSample = SampleSeconds;
    return true;
}

void ARiverlightDojoFighter::TickStrike(float DeltaSeconds)
{
    const bool bRelayForm = RelayFormClip(ActiveStrike) != nullptr;
    const bool bRelayTapStrike = IsRelayTapStrike(ActiveStrike);
    const bool bSelectedRivalStrike = SelectedRivalClip(ActiveStrike) != nullptr;
    const bool bRelayBlade = IsRelayBladeStrike(ActiveStrike);
    const bool bRelayAir = IsRelayJumpStrikeActive();
    const bool bAirAttack = ActiveStrike == ERiverlightDojoStrike::AirHand || ActiveStrike == ERiverlightDojoStrike::AirFinisher;
    const bool bKineticAir = bKineticAirCombat && bAirAttack;
    const FStrikeTiming& Move = Timing(ActiveStrike, bCounterPressureStrike, bKineticAir, bCourtyardPursuit && ActiveStrike == ERiverlightDojoStrike::AirHand);
    const bool bGroundSparStrike = !GroundSparId.IsNone();
    ARiverlightDojoFighter* Defender = bGroundSparStrike ? GroundSparStrikeTarget.Get() : Opponent.Get();
    const float PriorSeconds = PhaseSeconds;
    PhaseSeconds += DeltaSeconds;
    const bool bHighSweep = ActiveStrike == ERiverlightDojoStrike::HighSweep;
    const bool bRisingHand = ActiveStrike == ERiverlightDojoStrike::RisingHand;
    if ((bCounterPressureStrike || bHighSweep) && PriorSeconds < CounterLungeUntil && PhaseSeconds > CounterLungeFrom)
    {
        const float Duration = CounterLungeUntil - CounterLungeFrom;
        const float Before = FMath::Clamp((PriorSeconds - CounterLungeFrom) / Duration, 0.f, 1.f);
        const float After = FMath::Clamp((PhaseSeconds - CounterLungeFrom) / Duration, 0.f, 1.f);
        const float Travel = CounterLungeDistanceCm * (DojoShoveProgress(After) - DojoShoveProgress(Before));
        AddActorWorldOffset(CounterLungeDirection * Travel, true);
    }
    if (bKineticAir && Defender && Defender->KineticAirLinks > 0 && PriorSeconds < Move.ActiveFrom)
    {
        const FVector ToDefender = Defender->GetActorLocation() - GetActorLocation();
        const double Gap = ToDefender.Size2D();
        if (Gap > 66.0 && Gap < 134.0 && FMath::Abs(ToDefender.Z) < 105.0)
        {
            // Carry contact momentum into a nearby link without letting a strike cross a gap or a wall.
            const double Advance = KineticLinkAdvanceCm * FMath::Min(PhaseSeconds - PriorSeconds, Move.ActiveFrom - PriorSeconds) / Move.ActiveFrom;
            AddActorWorldOffset(ToDefender.GetSafeNormal2D() * FMath::Min(Advance, Gap - 66.0), true);
        }
    }
    if (bRisingHand && CurrentPose && CurrentPose->GetFirstAnimReference() == JabPose)
    {
        // The stock fallback needs its fitted whole-mesh lean. The authored sequence bakes the load and release.
        const float Load = FMath::Sin(UE_PI * FMath::Clamp(PhaseSeconds / Move.ActiveFrom, 0.f, 1.f));
        const float Lift = FMath::Sin(UE_PI * FMath::Clamp((PhaseSeconds - Move.ActiveFrom * 0.62f) / 0.34f, 0.f, 1.f));
        SetFootworkLean(-8.f * Load + 17.f * Lift, -4.f * Load);
    }
    const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
    auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
    const bool bRunningKick = ActiveStrike == ERelayStrike::RelayTapRunningKick;
    float RunningSampleSeconds = 0;
    bool bRunningSweepPriorLimb = false;
    const bool bRunningContact = !bRunningKick || TickRunningKick(Court, Defender, RunningSampleSeconds, bRunningSweepPriorLimb);
    const FVector Limb = GetMesh()->GetBoneLocation(FName(Move.Limb));
    const FName& VisualBone = IronreedStrikeBone(ActiveStrike);
    FVector VisualLimb = FVector::ZeroVector;
    const bool bCompactStrike = bCompactStudentStyle && (ActiveStrike == ERiverlightDojoStrike::Jab || ActiveStrike == ERiverlightDojoStrike::RoundKick);
    const auto* VisualAppearance = bCompactStrike ? GetCompactAppearance() : IronreedAppearance.Get();
    const bool bHasVisualLimb = IsValid(VisualAppearance) && VisualAppearance->TryGetBoneLocation(VisualBone, VisualLimb);
    static const bool bTraceMotion = FParse::Param(FCommandLine::Get(), TEXT("RiverlightDojoMotionTrace"));
    if (bTraceMotion && FMath::FloorToInt(PriorSeconds * 40) != FMath::FloorToInt(PhaseSeconds * 40))
    {
        const UAnimInstance* Animation = GetMesh()->GetAnimInstance();
        UE_LOG(LogRiverlightDojo, Display,
            TEXT("Riverlight dojo pose_sample fighter=%s move=%s seconds=%.3f clip_s=%.3f limb=%s actor=%s target=%s"),
            FighterName(bRival), Move.Label, PhaseSeconds, Animation ? Animation->Montage_GetPosition(CurrentPose) : 0.f,
            *Limb.ToCompactString(), *GetActorLocation().ToCompactString(),
            Defender ? *Defender->GetActorLocation().ToCompactString() : TEXT("absent"));
    }
    const bool bCanStrikeDefender = Defender && (!Court || Court->AllowsTideLampContact(*this, *Defender)) && (bAirAttack
        ? (DojoFlight && DojoFlight->CanStrikeDuringPursuit() && (bKineticAir ? CanKineticFollowup(ActiveStrike)
            : Defender->IsRisingAirborneReaction() && !Defender->bPursuitFollowed))
        : ((!Defender->DojoFlight || !Defender->DojoFlight->IsInFlight()) && !Defender->bRisingReaction));
    auto* Gate = PracticeGate.Get();
    if (Gate && (Gate->IsOpen() || (ActiveStrike != ERiverlightDojoStrike::Jab && ActiveStrike != ERiverlightDojoStrike::RoundKick)))
    {
        Gate = nullptr;
    }
    const auto* RelayCourt = Cast<ARiverlightLiveCourtyard>(GetOwner());
    const bool bGroupRival = bRival && RelayCourt && RelayCourt->IsRelayGroupRival(*this);
    const bool bGroupContact = !bGroupRival || RelayCourt->AllowsRelayGroupRivalContact(*this, Defender);
    const bool bIronreedLowKick = ActiveStrike == ERelayStrike::IronreedLowStepKick;
    const bool bSelectedRivalContact = !bSelectedRivalStrike
        || (Court && Court->AllowsSelectedRivalStrike(*this, Defender, ActiveStrike));
    const bool bFourBeatStrike = ActiveStrike == ERelayStrike::RelayTapBodyCheck || ActiveStrike == ERelayStrike::RelayTapArcKick;
    const bool bSelectedTapContact = !bRelayTapStrike || (Court && Defender && Court->UsesSelectedRelayTaps(*this)
        && Defender == Opponent.Get() && Defender == Court->GetPlayerTarget()
        && (!bFourBeatStrike || (!Court->HasRelayGroupRound() && CourtyardBranchAttackId == GroundSparAttackId
            && KeepsRelayFourBeatReceiver(*Defender, CourtyardBranchPreviousAttackId))));
    const bool bStepHighContact = !IsRelayStepHigh(ActiveStrike)
        || (UsesStandardStepTaps() && CanConsumeRelayStepAttack(Defender)
            && Defender == GroundSparStrikeTarget.Get());
    const bool bStandardReturnContact = ActiveStrike != ERelayStrike::RelayTapGuardReturn
        || (Court && Defender && Court->AllowsStandardDefense(*this, *Defender) && !bGuardHeld);
    const bool bLeverContact = ActiveStrike != ERelayStrike::RelayTapLeverUppercut
        || (Court && Defender && Defender == GroundSparStrikeTarget.Get()
            && CourtyardBranchAttackId != 0 && CourtyardBranchAttackId == GroundSparAttackId
            && Defender->GroundSparLastAttackerId == GroundSparId
            && Defender->GroundSparReceivedAttackId == CourtyardBranchPreviousAttackId
            && Defender->GetGroundHitReactionRemaining() > 0.f
            && !bGuardHeld && Court->AllowsLeverUppercut(*this, *Defender));
    const bool bRelayFormContact = !bRelayForm || (UsesRelayForm() && IsKineticGuardResponseGrounded()
        && CurrentPose && IsRelayFormReceiver(Defender)
        && (!IsRelayStepEntry(ActiveStrike) || CanConsumeRelayStepAttack(Defender)));
    const bool bRelayKickBranchContact = !RelayKickBranchSource || (!bRelayKickBranchRevoked && Defender && Defender == Opponent.Get()
        && Defender->GroundSparLastAttackerId == GroundSparId && Defender->GroundSparReceivedAttackId == RelayKickBranchSource
        && Defender->GetGroundHitReactionRemaining() > 0.f);
    if (RelayKickBranchSource && (!bRelayFormContact || !bRelayKickBranchContact))
    {
        bRelayKickBranchRevoked = true;
    }
    const bool bRelayContact = !bRelayAir || (IsInRelayCombatArea() && RelayLandedAt < 0 && GetCharacterMovement()->IsFalling()
        && GetVelocity().Z < 0 && Defender && Defender->GetCharacterMovement()->IsMovingOnGround()
        && !Defender->IsClinchBusy() && Defender->Health > 0);
    if (bRelayBlade)
    {
        TickRelayBladeContact(Defender, PriorSeconds);
        if (!CanReachWithRelayBlade(Defender) || bLastBlocked || (PhaseSeconds > Move.ActiveUntil && !bStrikeLanded))
        {
            ClearRelayBladeLink();
        }
        if (RelayBladeLinkAttack && RelayBladeLinkAttack == GroundSparAttackId && bStrikeLanded
            && PhaseSeconds >= .36f && Defender->GroundSparLastAttackerId == GroundSparId
            && Defender->GroundSparReceivedAttackId == RelayBladeLinkAttack && Defender->GetGroundHitReactionRemaining() > 0.f)
        {
            const ERelayStrike Followup = RelayBladeLinkMove;
            ClearRelayBladeLink();
            Phase = EPhase::Ready;
            TryStrike(Followup, Defender->GetActorLocation() - GetActorLocation());
            if (Phase != EPhase::Striking)
            {
                RefreshGuardPose();
            }
            return;
        }
    }
    else if (ActiveStrike == ERelayStrike::RelayGroupSweep || ActiveStrike == ERelayStrike::RelayTapGroupCrossPalm)
    {
        TickRelayGroupSweep(PriorSeconds, DeltaSeconds, Limb);
    }
    else if (bRunningContact && bGroupContact && bSelectedRivalContact && bSelectedTapContact && bStepHighContact && bStandardReturnContact && bLeverContact
        && bRelayFormContact && bRelayKickBranchContact && bRelayContact && (bCanStrikeDefender || Gate) && !bStrikeLanded
        && (bRunningKick || (PhaseSeconds >= Move.ActiveFrom && PriorSeconds <= Move.ActiveUntil)))
    {
        if (bCompactStrike && !bCompactNativeFallback && (!bCompactPreviousLimbValid || !bHasVisualLimb))
        {
            bCompactNativeFallback = true;
            CompactClosestSweep.Reset();
            UE_LOG(LogRiverlightDojo, Warning,
                TEXT("[RiverlightNeri] event=sweep_fallback authority=native reason=visual_pose_unavailable fighter_id=%s pawn_id=%u attack_id=%u move=%s"),
                *GroundSparId.ToString(), GetUniqueID(), GroundSparAttackId, GroundSparMoveName(ActiveStrike));
        }
        const bool bVisibleAuthority = bCompactStrike && !bCompactNativeFallback;
        const FVector& SweepStart = bRunningKick && !bRunningSweepPriorLimb ? Limb
            : bVisibleAuthority ? PreviousVisualLimb : PreviousLimb;
        const FVector& SweepEnd = bVisibleAuthority ? VisualLimb : Limb;
        const double Span = FMath::Max(static_cast<double>(DeltaSeconds), UE_SMALL_NUMBER);
        const double FirstFraction = FMath::Clamp((Move.ActiveFrom - PriorSeconds) / Span, 0.0, 1.0);
        const double LastFraction = FMath::Clamp((Move.ActiveUntil - PriorSeconds) / Span, 0.0, 1.0);
        FVector First = bRunningKick ? SweepStart : FMath::Lerp(SweepStart, SweepEnd, FirstFraction);
        FVector Last = bRunningKick ? SweepEnd : FMath::Lerp(SweepStart, SweepEnd, LastFraction);
        const double MinimumZ = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight()
            + Move.MinimumContactHeight;
        if (ClipSweepAboveHeight(First, Last, MinimumZ))
        {
            FHitResult GateHit;
            if (Gate && Gate->SweepStrike(First, Last, Move.LimbRadius, GateHit))
            {
                const FVector SweepPoint = FMath::Lerp(First, Last, GateHit.Time);
                const FVector Segment = Limb - PreviousLimb;
                const double Alpha = Segment.IsNearlyZero() ? 1.0
                    : FMath::Clamp(FVector::DotProduct(SweepPoint - PreviousLimb, Segment) / Segment.SizeSquared(), 0.0, 1.0);
                const double VisibleError = bHasVisualLimb
                    ? FVector::Distance(FMath::Lerp(PreviousVisualLimb, VisualLimb, Alpha), SweepPoint) : -1.0;
                Gate->ApplyStrike(*this, ActiveStrike == ERiverlightDojoStrike::Jab ? TEXT("jab") : TEXT("kick"),
                    Move.Damage, GateHit, PhaseSeconds, SweepPoint, VisibleError, Move.LimbRadius);
                bStrikeLanded = true;
                bContactFeedback = true;
                ContactPoint = GateHit.ImpactPoint;
                Record(Gate->IsOpen() ? TEXT("Timber screen broken") : TEXT("Timber screen damaged"));
            }
            else if (bCanStrikeDefender)
            {
                const UCapsuleComponent* Body = Defender->GetCapsuleComponent();
                const FVector Center = Body->GetComponentLocation();
                const double Radius = Body->GetScaledCapsuleRadius();
                const FVector Axis = FVector::UpVector * (Body->GetScaledCapsuleHalfHeight() - Radius);
                FVector OnLimb;
                FVector OnBody;
                FMath::SegmentDistToSegmentSafe(First, Last, Center - Axis, Center + Axis, OnLimb, OnBody);
                const double SkinDistance = FVector::Distance(OnLimb, OnBody) - Radius;
                if (bHighSweep)
                {
                    HighSweepMinWristZ = FMath::Min(HighSweepMinWristZ, static_cast<float>(FMath::Min(First.Z, Last.Z)));
                    HighSweepMaxWristZ = FMath::Max(HighSweepMaxWristZ, static_cast<float>(FMath::Max(First.Z, Last.Z)));
                    if (SkinDistance < ClosestContactCm)
                    {
                        HighSweepLimbPoint = OnLimb;
                        HighSweepAxisPoint = OnBody;
                    }
                }
                ClosestContactCm = FMath::Min(ClosestContactCm, static_cast<float>(SkinDistance));
                const bool bWithinReach = SkinDistance <= Move.LimbRadius && Defender->Phase != EPhase::Down;
                bool bOccluded = false;
                if (bWithinReach && (bRelayForm || bRelayTapStrike || bSelectedRivalStrike || bAirAttack || bRelayAir || bGroupRival))
                {
                    FCollisionQueryParams Query(SCENE_QUERY_STAT(LaunchPursuitHand), false, this);
                    Query.AddIgnoredActor(Defender);
                    bOccluded = GetWorld()->LineTraceTestByChannel(GetActorLocation(), OnBody, ECC_Visibility, Query);
                    if ((bRelayForm || bRelayTapStrike || bSelectedRivalStrike || bGroupRival) && !bOccluded)
                    {
                        const auto Shape = FCollisionShape::MakeSphere(Move.LimbRadius);
                        bOccluded = GetWorld()->SweepTestByChannel(First, OnLimb, FQuat::Identity, ECC_Visibility, Shape, Query)
                            || GetWorld()->SweepTestByChannel(GetActorLocation(), OnBody, FQuat::Identity, ECC_Pawn, Shape, Query);
                        if (!bOccluded && (bIronreedLowKick || bGroupRival || (bRelayTapStrike && Court && Court->HasRelayGroupRound())))
                        {
                            const FCollisionObjectQueryParams Pawns(ECC_Pawn);
                            bOccluded = GetWorld()->SweepTestByObjectType(First, OnLimb, FQuat::Identity, Pawns, Shape, Query)
                                || GetWorld()->SweepTestByObjectType(GetActorLocation(), OnBody, FQuat::Identity, Pawns, Shape, Query);
                        }
                    }
                }
                if (bVisibleAuthority && TraceCompactSweep())
                {
                    const double Match = FMath::Clamp(SweepFraction(OnLimb, SweepStart, SweepEnd), FirstFraction, LastFraction);
                    const FVector MatchedNative = FMath::Lerp(PreviousLimb, Limb, Match);
                    FVector NativeFirst = FMath::Lerp(PreviousLimb, Limb, FirstFraction);
                    FVector NativeLast = FMath::Lerp(PreviousLimb, Limb, LastFraction);
                    const bool bNativeEligible = ClipSweepAboveHeight(NativeFirst, NativeLast, MinimumZ);
                    double NativeClearance = -1.0;
                    if (bNativeEligible)
                    {
                        FVector OnNativeLimb;
                        FVector OnNativeAxis;
                        FMath::SegmentDistToSegmentSafe(NativeFirst, NativeLast, Center - Axis, Center + Axis, OnNativeLimb, OnNativeAxis);
                        NativeClearance = FVector::Distance(OnNativeLimb, OnNativeAxis) - Radius;
                    }
                    const FCompactSweepFit Fit{MatchedNative, OnLimb, Center, NativeClearance, SkinDistance,
                        Radius, Body->GetScaledCapsuleHalfHeight(), PriorSeconds + DeltaSeconds * static_cast<float>(Match), bNativeEligible};
                    if (bWithinReach && !bOccluded)
                    {
                        LogCompactSweep(TEXT("contact"), *Defender, Fit);
                    }
                    else
                    {
                        if (!CompactClosestSweep || Fit.VisibleClearance < CompactClosestSweep->VisibleClearance)
                        {
                            CompactClosestSweep = Fit;
                        }
                        if (!bCompactPhantomReported && bNativeEligible && NativeClearance <= Move.LimbRadius
                            && SkinDistance > Move.LimbRadius && Defender->Phase != EPhase::Down)
                        {
                            bCompactPhantomReported = true;
                            LogCompactSweep(TEXT("phantom_rejected"), *Defender, Fit);
                        }
                    }
                }
                if (bWithinReach && !bOccluded)
                {
                    bStrikeLanded = true;
                    const double VisibleError = bHasVisualLimb && !bCompactStrike
                        ? LogIronreedContact(VisualBone, Move.Label, Move.Limb, PhaseSeconds, Limb, VisualLimb, OnLimb) : -1.0;
                    Defender->ReceiveStrike(*this, ActiveStrike, OnLimb, bRunningKick ? RunningSampleSeconds : PhaseSeconds,
                        SkinDistance, VisibleError, (SweepEnd - SweepStart).GetSafeNormal());
                }
            }
        }
    }
    if (bRelayForm && RelayFormLinkAttack)
    {
        const bool bQuick = IsRelayQuickKick(ActiveStrike);
        if (!bRelayFormContact || bLastBlocked || (!bStrikeLanded && PhaseSeconds > Move.ActiveUntil))
        {
            RelayFormLinkAttack = 0;
        }
        else if (PhaseSeconds >= (bQuick ? RelayQuickLinkPlant : .28f))
        {
            const uint32 Source = RelayFormLinkAttack;
            RelayFormLinkAttack = 0;
            const bool bSameHit = Source == GroundSparAttackId && bStrikeLanded && Defender == Opponent.Get()
                && Defender->GroundSparReceivedAttackId == Source && Defender->GroundSparLastAttackerId == GroundSparId;
            const ERiverlightDojoStrike Followup = bQuick
                ? (IsLeftRelayKick(ActiveStrike) ? ERiverlightDojoStrike::RelayLeadRight : ERiverlightDojoStrike::RelayLeadLeft)
                : ERiverlightDojoStrike::RelayShiftHand;
            const bool bConfirmed = bSameHit && (bQuick
                ? PhaseSeconds <= RelayQuickLinkClose + .004f && CanLinkRelayKick(*Defender, Followup)
                : ActiveStrike == ERiverlightDojoStrike::RelayCheckHand
                    && Defender->GetGroundHitReactionRemaining() > Timing(Followup).ActiveFrom
                    && FVector::DistSquared2D(GetActorLocation(), Defender->GetActorLocation()) <= FMath::Square(109.)
                    && FMath::Abs(Defender->GetActorLocation().Z - GetActorLocation().Z) <= 30.
                    && FVector::DotProduct(GetActorForwardVector(),
                        (Defender->GetActorLocation() - GetActorLocation()).GetSafeNormal2D()) > .82);
            if (bConfirmed)
            {
                const float PreviousSeconds = PhaseSeconds;
                Phase = EPhase::Ready;
                TryStrike(Followup, GetActorForwardVector());
                if (Phase == EPhase::Striking)
                {
                    if (bQuick)
                    {
                        bRelayLeftLead = IsLeftRelayKick(Followup);
                        RelayKickBranchSource = Source;
                    }
                    return;
                }
                Phase = EPhase::Striking;
                PhaseSeconds = PreviousSeconds;
            }
        }
    }
    PreviousLimb = Limb;
    PreviousVisualLimb = VisualLimb;
    bCompactPreviousLimbValid = bHasVisualLimb;
    if (bCounterPressureStrike && PriorSeconds < Move.ActiveUntil && PhaseSeconds >= Move.ActiveUntil)
    {
        const FVector Place = GetActorLocation();
        UE_LOG(LogRiverlightDojo, Display, TEXT("Riverlight counter event=pressure_window fighter=rival opened=%d elapsed_ms=%.3f clearance_cm=%.3f travel_cm=%.3f yaw_deg=%.3f x_cm=%.3f y_cm=%.3f"),
            !bStrikeLanded, PhaseSeconds * 1000.f, ClosestContactCm,
            FVector::DotProduct(Place - CounterLungeOrigin, CounterLungeDirection), GetActorRotation().Yaw, Place.X, Place.Y);
    }
    if (bHighSweep && Defender && PriorSeconds < Move.ActiveUntil && PhaseSeconds >= Move.ActiveUntil)
    {
        const auto* Body = Defender->GetCapsuleComponent();
        const auto* TargetMovement = Defender->GetCharacterMovement();
        UE_LOG(LogRiverlightDojo, Display,
            TEXT("Riverlight rising-fighter event=high_window fighter=rival hit=%d low=%d min_clearance_cm=%.3f limb_min_z_cm=%.3f limb_max_z_cm=%.3f capsule_half_cm=%.3f capsule_radius_cm=%.3f capsule_z_cm=%.3f floor_z_cm=%.3f limb_radius_cm=%.3f limb_x_cm=%.3f limb_y_cm=%.3f limb_z_cm=%.3f axis_x_cm=%.3f axis_y_cm=%.3f axis_z_cm=%.3f yaw_deg=%.3f travel_cm=%.3f x_cm=%.3f y_cm=%.3f"),
            bStrikeLanded, Defender->IsCrouched(), ClosestContactCm, HighSweepMinWristZ, HighSweepMaxWristZ,
            Body->GetScaledCapsuleHalfHeight(), Body->GetScaledCapsuleRadius(), Body->GetComponentLocation().Z,
            TargetMovement->CurrentFloor.HitResult.ImpactPoint.Z, Move.LimbRadius, HighSweepLimbPoint.X, HighSweepLimbPoint.Y,
            HighSweepLimbPoint.Z, HighSweepAxisPoint.X, HighSweepAxisPoint.Y, HighSweepAxisPoint.Z, GetActorRotation().Yaw,
            FVector::DotProduct(GetActorLocation() - CounterLungeOrigin, CounterLungeDirection), GetActorLocation().X, GetActorLocation().Y);
    }
    float Recovery = bKineticAir && ActiveStrike == ERiverlightDojoStrike::AirHand && bStrikeLanded
        ? KineticConfirmedRecoverySeconds : Move.RecoveryEnd;
    if (IsLiveCourtyardPlayer() && ActiveStrike == ERiverlightDojoStrike::Jab)
    {
        Recovery = 0.49f;
    }
    else if (IsLiveCourtyardPlayer() && ActiveStrike == ERiverlightDojoStrike::RoundKick)
    {
        Recovery = 0.65f;
    }
    if (bRelayForm && !IsRelayQuickKick(ActiveStrike) && !IsRelayTurningKick(ActiveStrike)
        && bStrikeLanded && !bLastBlocked)
    {
        Recovery -= .065f;
    }
    TOptional<ERiverlightDojoStrike> RelayFollowup;
    TOptional<ERelayTap> StandardLandingTap;
    if (bRelayAir)
    {
        if (bStandardLandingPalm && (bLastBlocked || !Court || !Court->IsStandardLandingPair(*this, Defender)
            || (RelayLandingBuffer && GetWorld()->GetTimeSeconds() > RelayBufferUntil)
            || (!bStrikeLanded && PhaseSeconds > Move.ActiveUntil)))
        {
            CloseStandardLandingChoice();
        }
        if (RelayLandedAt < 0 || !GetCharacterMovement()->IsMovingOnGround())
        {
            return;
        }
        const double Now = GetWorld()->GetTimeSeconds();
        const bool bConfirmedPalm = IsSoloRelayPractice() && IsInRelayCombatArea() && ActiveStrike == ERiverlightDojoStrike::RelayPalm
            && bStrikeLanded && !bLastBlocked && IsValid(Defender) && Defender == Opponent.Get()
            && Defender->Opponent.Get() == this && Defender->Health > 0 && !Defender->IsClinchBusy()
            && IsKineticGuardResponseGrounded() && Defender->IsKineticGuardResponseGrounded()
            && FVector::DistSquared2D(GetActorLocation(), Defender->GetActorLocation()) <= FMath::Square(145.0)
            && FVector::DotProduct(GetActorForwardVector(),
                (Defender->GetActorLocation() - GetActorLocation()).GetSafeNormal2D()) > .5;
        const double LandingRecovery = bConfirmedPalm ? .065 : ActiveStrike == ERiverlightDojoStrike::RelayHeel ? .25 : .18;
        if (Now - RelayLandedAt < LandingRecovery || (PhaseSeconds < Recovery && !bConfirmedPalm))
        {
            return;
        }
        if (bConfirmedPalm && RelayLandingBuffer && Now <= RelayBufferUntil)
        {
            if (bStandardLandingPalm)
            {
                const auto& Floor = GetCharacterMovement()->CurrentFloor;
                const auto& RivalFloor = Defender->GetCharacterMovement()->CurrentFloor;
                const FVector Offset = Defender->GetActorLocation() - GetActorLocation();
                if (!bStandardLandingClosed && bRelayLandingSupported && GroundSparAttackId != 0
                    && RelayLandingAttackId == GroundSparAttackId && RelayLandingReceiver.Get() == Defender
                    && Defender->GroundSparReceivedAttackId == RelayLandingAttackId
                    && Defender->GroundSparLastAttackerId == GroundSparId
                    && Defender->GetGroundHitReactionRemaining() > 0.f
                    && !Floor.bLineTrace && !RivalFloor.bLineTrace
                    && !Floor.HitResult.bStartPenetrating && !RivalFloor.HitResult.bStartPenetrating
                    && FMath::Abs(Floor.HitResult.ImpactPoint.Z - RivalFloor.HitResult.ImpactPoint.Z) <= 14.0
                    && FMath::Abs(Offset.Z) <= 14.0 && Offset.Size2D() >= 68.0
                    && FVector::DotProduct(GetActorForwardVector(), Offset.GetSafeNormal2D()) >= .9
                    && FMath::Abs(FVector::DotProduct(GetActorRightVector(), Offset)) <= 30.0
                    && Court && Court->IsStandardLandingPair(*this, Defender))
                {
                    const auto Input = *RelayLandingBuffer;
                    StandardLandingTap = Input == ERelayStrike::Jab ? ERelayTap::LP
                        : Input == ERelayStrike::ChargedPunch ? ERelayTap::HP
                        : Input == ERelayStrike::FrontKick ? ERelayTap::LK : ERelayTap::HK;
                }
            }
            else
            {
                RelayFollowup = RelayLandingBuffer;
            }
        }
        CloseStandardLandingChoice();
        RelayLandingBuffer.Reset();
        RelayLandedAt = -1;
        Recovery = PhaseSeconds;
    }
    if (PhaseSeconds >= Recovery)
    {
        RevokeRelayGroupSweep();
        RunningKick = {};
        if (bRelayForm)
        {
            RelayFormLinkAttack = 0;
            if (IsRelayLeadKick(ActiveStrike))
            {
                bRelayLeftLead = !IsLeftRelayKick(ActiveStrike);
            }
        }
        if (bRelayBlade)
        {
            ClearRelayBladeLink();
        }
        if (UsesAuthoredKickFeet(ActiveStrike))
        {
            SetLocomotionFootIK(true);
        }
        if (bRisingHand)
        {
            SetFootworkLean(0.f, 0.f);
            UE_LOG(LogRiverlightDojo, Display, TEXT("Riverlight rising-fighter event=rising_ready fighter=student hit=%d elapsed_ms=%.3f grounded=%d"),
                bStrikeLanded, PhaseSeconds * 1000.f, GetCharacterMovement()->IsMovingOnGround());
        }
        if (!bStrikeLanded)
        {
            Record(FString::Printf(TEXT("%s missed"), Move.Label));
            UE_LOG(LogRiverlightDojo, Display, TEXT("Riverlight dojo contact outcome=miss striker=%s move=%s clearance_cm=%.3f"),
                FighterName(bRival), Move.Label, ClosestContactCm);
            if (bKineticAir)
            {
                if (bCourtyardPursuit)
                {
                    CourtyardLaunchReceiver.Reset();
                    BufferedKineticAirStrike.Reset();
                }
                LogKineticCombat(TEXT("air_whiff"), FString::Printf(TEXT("move=%s recovery_ms=%.3f clearance_cm=%.3f"),
                    ActiveStrike == ERiverlightDojoStrike::AirFinisher ? TEXT("spike") : TEXT("air_jab"), Recovery * 1000.0,
                    ClosestContactCm == TNumericLimits<float>::Max() ? -1.0f : ClosestContactCm));
            }
            if (CompactClosestSweep && IsValid(Defender))
            {
                LogCompactSweep(TEXT("whiff_closest"), *Defender, *CompactClosestSweep);
            }
        }
        if (bGroundSparStrike)
        {
            if (!bStrikeLanded)
            {
                UE_LOG(LogRiverlightDojo, Display,
                    TEXT("[RiverlightGroundSpar] event=strike_miss fighter_id=%s target_id=%s move=%s attack_id=%u clearance_cm=%.3f"),
                    *GroundSparId.ToString(), *GroundSparCommittedTargetId.ToString(), GroundSparMoveName(ActiveStrike),
                    GroundSparAttackId, ClosestContactCm == TNumericLimits<float>::Max() ? -1.0f : ClosestContactCm);
            }
            UE_LOG(LogRiverlightDojo, Display,
                TEXT("[RiverlightGroundSpar] event=strike_ready fighter_id=%s target_id=%s move=%s attack_id=%u duration_ms=%.3f landed=%d"),
                *GroundSparId.ToString(), *GroundSparCommittedTargetId.ToString(), GroundSparMoveName(ActiveStrike),
                GroundSparAttackId, PhaseSeconds * 1000.0, bStrikeLanded);
            if (ActiveStrike == ERiverlightDojoStrike::NeriRangeCheck && bSelectedRivalContact && !bStrikeLanded)
            {
                CompletedNeriMissId = GroundSparAttackId;
                CompletedNeriMissReceiver = Defender;
            }
            GroundSparStrikeTarget.Reset();
        }
        UE_LOG(LogRiverlightDojo, Display, TEXT("Riverlight dojo striker_ready fighter=%s move=%s duration_ms=%.1f"),
            FighterName(bRival), Move.Label, PhaseSeconds * 1000);
        bCounterPressureStrike = false;
        Phase = EPhase::Ready;
        RefreshGuardPose();
        if (bCompactStudentStyle && !bStrikeLanded && ActiveStrike == ERiverlightDojoStrike::RoundKick && IsValid(Defender))
        {
            BeginCompactBackstep(*Defender);
        }
        if (bKineticAir)
        {
            LogKineticCombat(TEXT("air_ready"), FString::Printf(TEXT("move=%s hit=%d recover_ms=%.3f"),
                ActiveStrike == ERiverlightDojoStrike::AirFinisher ? TEXT("spike") : TEXT("air_jab"),
                bStrikeLanded, PhaseSeconds * 1000.0));
        }
        PublishSparring(TEXT("strike_ready"));
        if (StandardLandingTap && Phase == EPhase::Ready && AllowsMovement()
            && Court->UsesSelectedRelayTaps(*this))
        {
            const auto Tap = *StandardLandingTap;
            const auto Opener = Tap == ERelayTap::HP ? ERelayStrike::RelayTapLandingHighPalm
                : RelayTapOpeners[static_cast<uint8>(Tap)];
            Court->StartSelectedRelayTap(*this, Tap, Opener, GetActorForwardVector());
        }
        else if (RelayFollowup)
        {
            TryStrike(*RelayFollowup, Defender->GetActorLocation() - GetActorLocation());
        }
    }
}

void ARiverlightDojoFighter::TickRelayBladeContact(ARiverlightDojoFighter* Defender, float PriorSeconds)
{
    if (!RelayBlade)
    {
        return;
    }
    const FTransform Before = PreviousRelayBlade;
    const FTransform After = RelayBlade->GetComponentTransform();
    PreviousRelayBlade = After;
    const auto& Move = Timing(ActiveStrike);
    if (bStrikeLanded || !CanReachWithRelayBlade(Defender) || !CurrentPose
        || PhaseSeconds < Move.ActiveFrom || PriorSeconds > Move.ActiveUntil)
    {
        return;
    }

    const auto* Capsule = Defender->GetCapsuleComponent();
    const FVector Center = Capsule->GetComponentLocation();
    const double Radius = Capsule->GetScaledCapsuleRadius();
    const FVector Axis = FVector::UpVector * (Capsule->GetScaledCapsuleHalfHeight() - Radius);
    const double Span = FMath::Max(static_cast<double>(PhaseSeconds - PriorSeconds), UE_SMALL_NUMBER);
    const double First = FMath::Clamp((Move.ActiveFrom - PriorSeconds) / Span, 0., 1.);
    const double Last = FMath::Clamp((Move.ActiveUntil - PriorSeconds) / Span, 0., 1.);
    const double Travel = FVector::Distance(Before.GetLocation(), After.GetLocation())
        + Before.GetRotation().AngularDistance(After.GetRotation()) * RelayBladeTip;
    const int32 Steps = FMath::Clamp(FMath::CeilToInt(Travel * (Last - First) / RelayBladeRadius), 1, 96);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RelayBladeEdge), false, this);
    Query.AddIgnoredActor(Defender);
    const bool bOverhead = ActiveStrike == ERelayStrike::RelayBladeOverhead;
    const FCollisionObjectQueryParams PawnObjects(ECC_Pawn);
    const auto IsOccluded = [&](const FVector& Start, const FVector& End)
    {
        return GetWorld()->LineTraceTestByChannel(Start, End, ECC_Visibility, Query)
            || (bOverhead && GetWorld()->LineTraceTestByObjectType(Start, End, PawnObjects, Query));
    };
    const double MinimumZ = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight()
        + Move.MinimumContactHeight;

    for (int32 Step = 0; Step <= Steps; ++Step)
    {
        const double Alpha = FMath::Lerp(First, Last, static_cast<double>(Step) / Steps);
        FTransform Sample;
        Sample.Blend(Before, After, Alpha);
        FVector Base = Sample.TransformPosition(FVector(RelayBladeBase, 0, 0));
        FVector Tip = Sample.TransformPosition(FVector(RelayBladeTip, 0, 0));
        if (!ClipSweepAboveHeight(Base, Tip, MinimumZ))
        {
            continue;
        }
        FVector OnEdge;
        FVector OnBody;
        FMath::SegmentDistToSegmentSafe(Base, Tip, Center - Axis, Center + Axis, OnEdge, OnBody);
        const double Clearance = FVector::Distance(OnEdge, OnBody) - Radius;
        ClosestContactCm = FMath::Min(ClosestContactCm, static_cast<float>(Clearance));
        if (Clearance > RelayBladeRadius
            || IsOccluded(GetActorLocation(), OnBody)
            || IsOccluded(Sample.GetLocation(), OnEdge)
            || IsOccluded(OnEdge, OnBody))
        {
            continue;
        }

        const FVector Local = Sample.InverseTransformPosition(OnEdge);
        const FVector EdgeMotion = After.TransformPosition(Local) - Before.TransformPosition(Local);
        bStrikeLanded = true;
        Defender->ReceiveStrike(*this, ActiveStrike, OnEdge, PriorSeconds + Span * Alpha,
            Clearance, 0., EdgeMotion.GetSafeNormal());
        return;
    }
}

void ARiverlightDojoFighter::ReceiveStrike(ARiverlightDojoFighter& Attacker, ERiverlightDojoStrike Strike,
    const FVector& Point, float ContactSeconds, double SkinDistance, double VisualError, const FVector& SweepDirection)
{
    if (KineticImpact)
    {
        KineticImpact->ClearReaction(TEXT("interrupted"));
    }
    RevokeRelayGroupSweep();
    RunningKick = {};
    bRelayNaturalJump = false;
    ClearRelayBladeLink();
    RelayFormLinkAttack = 0;
    RelayKickBranchSource = 0;
    RelayGuardReturn = {};
    StandardDefense = {};
    CloseStandardLandingChoice();
    RelayLandingBuffer.Reset();
    RelayLandedAt = -1;
    CancelClinch(TEXT("interrupted"));
    const bool bKineticPair = bKineticAirCombat && Attacker.bKineticAirCombat;
    const bool bAirFinisher = bKineticPair && Strike == ERiverlightDojoStrike::AirFinisher;
    const FStrikeTiming& Move = Timing(Strike, Attacker.bCounterPressureStrike, bKineticPair, Attacker.bCourtyardPursuit && Strike == ERiverlightDojoStrike::AirHand);
    if (Phase == EPhase::Striking && UsesAuthoredKickFeet(ActiveStrike))
    {
        SetLocomotionFootIK(true);
    }
    const FVector TowardAttacker = (Attacker.GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
    const float Facing = FVector::DotProduct(TowardAttacker, GetActorForwardVector());
    const bool bBlocked = IsGuarding() && Facing > 0.52f;
    if (!bBlocked)
    {
        RelayGuardSweepCharge = {};
    }
    RelayGuardSweepResponseRound = 0;
    ClearKineticGuardResponse(TEXT("incoming_contact"));
    auto& Answer = Attacker.KineticGuardResponse;
    const bool bAnswer = Answer.bCommitted && Answer.Rival.Get() == this;
    const auto& InterruptedMove = Timing(ActiveStrike, bCounterPressureStrike);
    const float InterruptedPhase = PhaseSeconds;
    const bool bPunish = bAnswer && !bBlocked && Strike == ERiverlightDojoStrike::Jab
        && Answer.AttackSerial == KineticStrikeSerial && Phase == EPhase::Striking
        && InterruptedPhase >= InterruptedMove.ActiveUntil && InterruptedPhase < InterruptedMove.RecoveryEnd
        && IsKineticGuardResponseGrounded() && Attacker.IsKineticGuardResponseGrounded();
    EndProjectedAttack(TEXT("hit"));
    LogCompactReceiver(Attacker, Point, SkinDistance);
    if (CompactBackstepMotion)
    {
        FinishCompactBackstep(bBlocked ? TEXT("block") : TEXT("hit"));
    }
    const bool bGroundedSweep = Strike != ERiverlightDojoStrike::AirHand && Strike != ERiverlightDojoStrike::AirFinisher
        && Strike != ERiverlightDojoStrike::ClinchThrow
        && GetCharacterMovement()->IsMovingOnGround() && GetCharacterMovement()->CurrentFloor.IsWalkableFloor()
        && Attacker.GetCharacterMovement()->IsMovingOnGround() && Attacker.GetCharacterMovement()->CurrentFloor.IsWalkableFloor();
    const FVector ContactDirection = SweepDirection.IsNearlyZero() ? -TowardAttacker : SweepDirection;
    const bool bRisingLift = !bBlocked && Strike == ERiverlightDojoStrike::RisingHand
        && GetCharacterMovement()->IsMovingOnGround() && GetCharacterMovement()->CurrentFloor.IsWalkableFloor();
    const bool bAirFollow = !bBlocked && (Strike == ERiverlightDojoStrike::AirHand || bAirFinisher) && IsRisingAirborneReaction();
    if (Phase == EPhase::CounterSlip)
    {
        FinishCounterSlip(TEXT("slip_interrupted"));
    }
    bCounterPressureStrike = false;
    if (bDojoCrouchHeld)
    {
        SetDojoCrouch(false);
    }
    if (bCourtyardPursuit && !bBlocked)
    {
        CourtyardLaunchReceiver.Reset();
        BufferedKineticAirStrike.Reset();
    }
    const float DamageScale = bKineticPair && bAirFollow ? FMath::Pow(0.72f, KineticAirLinks) : 1.f;
    const int32 Damage = bBlocked ? 0 : FMath::RoundToInt(Move.Damage * DamageScale);
    Health = FMath::Max(0, Health - Damage);
    const bool bLift = bRisingLift || (Strike == ERelayStrike::RelayTapLeverUppercut
        && bKineticPair && Damage > 0 && Health > 0);
    if (Attacker.CourtyardBranchAttackId != 0 && Attacker.CourtyardBranchAttackId == Attacker.GroundSparAttackId)
    {
        const bool bSameReaction = GroundSparLastAttackerId == Attacker.GroundSparId
            && GroundSparReceivedAttackId == Attacker.CourtyardBranchPreviousAttackId;
        const float Remaining = bSameReaction ? GetGroundHitReactionRemaining() : 0.f;
        UE_LOG(LogRiverlightDojo, Display,
            TEXT("[RiverlightAcademyBranch] event=contact move=%s receiver=%s attack_id=%u outcome=%s prior_reaction_active=%d prior_remaining_ms=%.1f"),
            GroundSparMoveName(Strike), *GroundSparId.ToString(), Attacker.GroundSparAttackId,
            bBlocked ? TEXT("block") : TEXT("hit"), Remaining > 0.f, Remaining * 1000.f);
    }
    if (bAnswer)
    {
        if (bPunish)
        {
            Attacker.KineticPunishCueUntil = GetWorld()->GetTimeSeconds() + 0.85;
            Attacker.LogKineticGuardResponse(TEXT("punish"), FString::Printf(
                TEXT("damage=%d rival_hp=%d rival_phase_ms=%.1f rival_active_end_ms=%.1f rival_recovery_end_ms=%.1f contact_ms=%.1f"),
                Damage, Health, InterruptedPhase * 1000.0, InterruptedMove.ActiveUntil * 1000.0,
                InterruptedMove.RecoveryEnd * 1000.0, ContactSeconds * 1000.0));
        }
        else
        {
            Attacker.LogKineticGuardResponse(TEXT("answer_contact"), FString::Printf(TEXT("blocked=%d damage=%d"), bBlocked, Damage));
        }
        Answer = {};
    }
    if (Attacker.AcademyView)
    {
        Attacker.AcademyView->LogContact(Move.Label, Damage, bBlocked);
    }
    if (Attacker.DojoFlight && !Attacker.DojoFlight->IsInFlight() && Attacker.GetCharacterMovement()->IsMovingOnGround())
    {
        Attacker.DojoFlight->LogGroundContact(GroundSparMoveName(Strike), *this, Damage, bBlocked);
    }
    if (!GroundSparId.IsNone() && !Attacker.GroundSparId.IsNone())
    {
        GroundSparLastAttackerId = Attacker.GroundSparId;
        GroundSparReceivedAttackId = Attacker.GroundSparAttackId;
        UE_LOG(LogRiverlightDojo, Display,
            TEXT("[RiverlightGroundSpar] event=contact striker_id=%s receiver_id=%s committed_target_id=%s move=%s attack_id=%u outcome=%s ")
            TEXT("damage=%d receiver_hp=%d contact_ms=%.3f facing=%.3f point_x_cm=%.3f point_y_cm=%.3f point_z_cm=%.3f"),
            *Attacker.GroundSparId.ToString(), *GroundSparId.ToString(), *Attacker.GroundSparCommittedTargetId.ToString(),
            GroundSparMoveName(Strike, Attacker.bCourtyardPursuit), Attacker.GroundSparAttackId, bBlocked ? TEXT("block") : TEXT("hit"),
            Damage, Health, ContactSeconds * 1000.0, Facing, Point.X, Point.Y, Point.Z);
        if (Phase == EPhase::Striking)
        {
            UE_LOG(LogRiverlightDojo, Display,
                TEXT("[RiverlightGroundSpar] event=strike_interrupted fighter_id=%s target_id=%s move=%s attack_id=%u"),
                *GroundSparId.ToString(), *GroundSparCommittedTargetId.ToString(), GroundSparMoveName(ActiveStrike), GroundSparAttackId);
            GroundSparStrikeTarget.Reset();
        }
    }
    Phase = EPhase::Reacting;
    PhaseSeconds = 0;
    const bool bOverhead = Strike == ERelayStrike::RelayBladeOverhead;
    bRelayOverheadGuardRecoil = bBlocked && bOverhead && bGroundedSweep;
    ReactionDuration = bBlocked ? (bRelayOverheadGuardRecoil ? .41f : .19f) : Move.ResponseDuration;
    ResponseDirection = -TowardAttacker;
    ResponseStart = GetActorLocation();
    ResponseTravel = bBlocked ? (bRelayOverheadGuardRecoil ? 13.f : 4.f) : Move.ResponseDistance;
    if (!bBlocked && Health > 0 && CanContinueRelayTap(Strike))
    {
        // Keep the selected rival in range and in hit recovery through a valid next sweep.
        ReactionDuration = FMath::Max(ReactionDuration, .68f);
        ResponseTravel = 2.f;
    }
    // Only the checked contact from the current sweep montage carries this variant.
    const bool bChargedSweep = Strike == ERelayStrike::RelayGroupSweep && Attacker.RelayGroupSweep.bCharged
        && Attacker.RelayGroupSweep.Attack == Attacker.GroundSparAttackId;
    const bool bChargedCleanHit = bChargedSweep && !bBlocked && bGroundedSweep && Health > 0;
    if (bChargedSweep && !bBlocked)
    {
        ResponseTravel = 0;
        const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
        const auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
        if (bChargedCleanHit && Court)
        {
            RelayGuardSweepResponseRound = Attacker.RelayGroupSweep.Round;
            ReactionDuration = RelayGuardSweepRecoverySeconds;
            ResponseTravel = Court->LimitRelayGuardSweepRecoil(*this, RelayGuardSweepResponseRound,
                ResponseDirection, RelayGuardSweepRecoilCm);
        }
    }
    const bool bHeavyStrike = bChargedCleanHit || bOverhead || Strike == ERiverlightDojoStrike::RelayShiftHand || Strike == ERiverlightDojoStrike::RelayLeadRight
        || Strike == ERiverlightDojoStrike::RelayBladeReturn || Strike == ERiverlightDojoStrike::RelayHeel || Strike == ERiverlightDojoStrike::RoundKick || Strike == ERiverlightDojoStrike::SideKick
        || Strike == ERiverlightDojoStrike::ChargedPunch
        || Strike == ERelayStrike::RelayTapHighHammer || Strike == ERelayStrike::RelayTapHighWheel || Strike == ERelayStrike::RelayTapArcKick
        || Strike == ERelayStrike::RelayTapHeelCheck || Strike == ERelayStrike::RelayTapLowBackfist
        || Strike == ERelayStrike::RelayTapRisingPalm || Strike == ERelayStrike::RelayTapSideThrust
        || Strike == ERelayStrike::RelayTapLeverUppercut || bLift || bAirFollow;
    ResponseKind = bBlocked ? EResponseKind::Guard : (bHeavyStrike ? EResponseKind::Heavy : EResponseKind::Light);
    if (bBlocked && IsKineticGuardResponseEnabled() && Attacker.bRival && Opponent.Get() == &Attacker
        && (Strike == ERiverlightDojoStrike::Jab || Strike == ERiverlightDojoStrike::RoundKick) && !Attacker.bCounterPressureStrike
        && Attacker.Phase == EPhase::Striking && Attacker.KineticStrikeSerial != 0
        && IsKineticGuardResponseGrounded() && Attacker.IsKineticGuardResponseGrounded())
    {
        KineticGuardResponse.Rival = &Attacker;
        KineticGuardResponse.AttackSerial = Attacker.KineticStrikeSerial;
        LogKineticGuardResponse(TEXT("block"), FString::Printf(TEXT("move=%s damage=%d player_hp=%d guard_ms=%.1f"),
            GroundSparMoveName(Strike), Damage, Health, ReactionDuration * 1000.0));
    }
    if (bBlocked && bGroundedSweep && Attacker.bRival && Attacker.Phase == EPhase::Striking
        && Attacker.GroundSparStrikeTarget.Get() == this && !Attacker.GroundSparId.IsNone()
        && Attacker.GroundSparAttackId != 0)
    {
        StandardDefense.Rival = &Attacker;
        StandardDefense.AttackId = Attacker.GroundSparAttackId;
        StandardDefense.bTimed = GuardPressedAt >= 0
            && GetWorld()->GetTimeSeconds() - GuardPressedAt <= StandardTimedGuardSeconds;
        if (StandardDefense.bTimed)
        {
            const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
            auto* Court = Mode ? Mode->GetLiveCourtyard() : nullptr;
            if (Court && Court->AcceptsRelayGuardSweepBlock(*this, Attacker))
            {
                RelayGuardSweepCharge = {Court->GetRelayGroupSerial(),
                    GetWorld()->GetTimeSeconds() + RelayGuardSweepChargeSeconds, false};
                Record(TEXT("Guard Sweep earned"));
            }
        }
        if (!CanUseStandardDefense())
        {
            StandardDefense = {};
        }
    }
    GuardPressedAt = -1;
    if (bBlocked && bGroundedSweep && RelayForm == ERelayForm::Brace && UsesRelayForm()
        && Attacker.bRival && Opponent.Get() == &Attacker && Attacker.Phase == EPhase::Striking
        && !Attacker.GroundSparId.IsNone() && Attacker.GroundSparStrikeTarget.Get() == this
        && (Strike == ERiverlightDojoStrike::Jab || Strike == ERiverlightDojoStrike::LeftPunch
            || Strike == ERiverlightDojoStrike::RoundKick)
        && IsRelayFormReceiver(&Attacker))
    {
        RelayGuardReturn.Sender = &Attacker;
        RelayGuardReturn.AttackId = Attacker.GroundSparAttackId;
    }
    bCounterReactionLean = bCounterPractice && bRival && !bBlocked;
    ResponseSpeed = ResponsePeakSpeed = 0;
    NextResponseSample = 0.03f;
    GetCharacterMovement()->StopMovementImmediately();

    UAnimSequence* Reaction = LightResponse;
    if (Facing < -0.30f)
    {
        Reaction = BackResponse;
    }
    else if (!bBlocked && bHeavyStrike)
    {
        Reaction = HeavyResponse;
    }
    if (Reaction)
    {
        PlayPose(Reaction, FMath::Clamp(Reaction->GetPlayLength() / (ReactionDuration + 0.13f), 1.f, 3.25f), 0.045f, 0.10f);
    }

    const FString Result = bBlocked ? FString::Printf(TEXT("%s blocked"), Move.Label)
        : FString::Printf(TEXT("%s landed   -%d"), Move.Label, Damage);
    Attacker.Record(Result);
    Attacker.ContactPoint = Point;
    Attacker.bContactFeedback = true;
    Attacker.bLastBlocked = bBlocked;
    if (Damage > 0 && (Attacker.IsLiveCourtyardPlayer() || IsLiveCourtyardPlayer()))
    {
        const auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>();
        if (auto* Courtyard = Mode ? Mode->GetLiveCourtyard() : nullptr)
        {
            Courtyard->RecordFighterHit(Attacker, *this, Strike);
        }
    }
    UE_LOG(LogRiverlightDojo, Display, TEXT("Riverlight dojo contact outcome=%s striker=%s receiver=%s move=%s limb=%s contact_ms=%.1f damage=%d hp=%d facing=%.2f point=%s reaction=%s"),
        bBlocked ? TEXT("block") : TEXT("hit"), FighterName(Attacker.bRival), FighterName(bRival), Move.Label, Move.Limb,
        ContactSeconds * 1000, Damage, Health, Facing, *Point.ToCompactString(), *GetNameSafe(Reaction));
    URiverlightVRoidAppearance::ApplyKeelguardImpact(*this, TEXT("ground"), Damage, Health);
    if (Damage > 0 && Strike == ERiverlightDojoStrike::RoundKick)
    {
        if (auto* Hem = FindComponentByClass<URiverlightJacketCloth>())
        {
            Hem->ApplyHeavyContact(Point);
        }
    }
    if (Strike == ERiverlightDojoStrike::RisingHand)
    {
        UE_LOG(LogRiverlightDojo, Display,
            TEXT("Riverlight rising-fighter event=rising_contact fighter=student receiver=%s blocked=%d lift=%d contact_ms=%.3f damage=%d wrist_x_cm=%.3f wrist_y_cm=%.3f wrist_z_cm=%.3f clearance_cm=%.3f limb_radius_cm=%.3f"),
            FighterName(bRival), bBlocked, bLift, ContactSeconds * 1000.f, Damage, Point.X, Point.Y, Point.Z, Attacker.ClosestContactCm, Move.LimbRadius);
    }
    if (bLift || bAirFollow)
    {
        bRisingReaction = true;
        bRisingLeftFloor = bAirFollow;
        bRisingLanded = false;
        bPursuitFollowed = bAirFollow;
        RisingLandingAt = RisingNextFlightSample = 0.f;
        if (bLift)
        {
            RisingFloorZ = GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z;
            Attacker.bPursuitTouchdown = Attacker.bPursuitCompleted = false;
        }
        RisingPeakZ = GetActorLocation().Z;
        SetLocomotionFootIK(false);
        double Away = bAirFollow ? PursuitRecoilAway : bLaunchPursuit ? PursuitLaunchAway : RisingLaunchAway;
        double Up = bAirFollow ? PursuitRecoilUp : bLaunchPursuit ? PursuitLaunchUp : RisingLaunchUp;
        if (bKineticPair)
        {
            if (bLift)
            {
                if (Attacker.bCourtyardPursuit)
                {
                    Attacker.CourtyardLaunchReceiver = this;
                }
                KineticLaunchAt = GetWorld()->GetTimeSeconds();
                KineticAirLinks = 0;
                bKineticFinisherLanded = false;
                Attacker.bKineticPursuitSpent = false;
            }
            else if (bAirFinisher)
            {
                bKineticFinisherLanded = true;
                Away = 310.0;
                Up = -350.0;
            }
            else
            {
                ++KineticAirLinks;
                Away = 25.0 + 8.0 * KineticAirLinks;
                Up = 170.0 - 32.0 * KineticAirLinks;
            }
        }
        RisingImpulse = ResponseDirection * Away + FVector(0, 0, Up);
        LaunchCharacter(RisingImpulse, true, true);
        LogRisingFlight(bAirFollow ? TEXT("air_recoil") : TEXT("launch"));
        LogLaunchPursuit(bAirFollow ? TEXT("air_hit") : TEXT("launch"), FString::Printf(
            TEXT("damage=%d contact_ms=%.3f clearance_cm=%.3f radius_cm=%.3f visual_error_cm=%.3f impulse_x_cm_s=%.3f impulse_y_cm_s=%.3f impulse_z_cm_s=%.3f"),
            Damage, ContactSeconds * 1000.0, SkinDistance, Move.LimbRadius, VisualError,
            RisingImpulse.X, RisingImpulse.Y, RisingImpulse.Z));
        if (bKineticPair)
        {
            const TCHAR* Event = bLift ? TEXT("launch") : bAirFinisher ? TEXT("spike") : TEXT("juggle");
            LogKineticCombat(Event, FString::Printf(
                TEXT("damage=%d damage_scale=%.3f contact_ms=%.3f clearance_cm=%.3f limb_radius_cm=%.3f impulse_z_cm_s=%.3f"),
                Damage, DamageScale, ContactSeconds * 1000.0, SkinDistance, Move.LimbRadius, RisingImpulse.Z));
            if (bAirFinisher && bRival && FParse::Param(FCommandLine::Get(), TEXT("RiverlightKineticPhysicalReaction")))
            {
                if (!KineticImpact)
                {
                    KineticImpact = NewObject<URiverlightKineticImpact>(this, TEXT("FinisherArmReaction"), RF_Transient);
                    AddInstanceComponent(KineticImpact);
                    KineticImpact->RegisterComponent();
                }
                KineticImpact->PlayFinisherReaction(*GetMesh(), ResponseDirection);
            }
        }
    }
    bool bGroundFollow = !bLift && !bAirFollow && bPursuitFollowed && !bBlocked
        && Strike == ERiverlightDojoStrike::Jab && Attacker.bPursuitTouchdown
        && GetCharacterMovement()->IsMovingOnGround() && GetCharacterMovement()->CurrentFloor.IsWalkableFloor()
        && Attacker.GetCharacterMovement()->CurrentFloor.IsWalkableFloor();
    const auto* AcademyMode = (Attacker.HasCourtyardPursuit() || HasCourtyardPursuit())
        ? GetWorld()->GetAuthGameMode<ARiverlightGameMode>() : nullptr;
    auto* Courtyard = AcademyMode ? AcademyMode->GetLiveCourtyard() : nullptr;
    if (bGroundFollow && Courtyard)
    {
        bGroundFollow = Courtyard->AcceptsGuidedGroundFollow(Attacker, *this);
    }
    if (bGroundFollow)
    {
        Attacker.bPursuitCompleted = true;
        LogLaunchPursuit(TEXT("ground_hit"), FString::Printf(TEXT("walkable=1 damage=%d clearance_cm=%.3f radius_cm=%.3f"),
            Damage, SkinDistance, Move.LimbRadius));
        LogKineticCombat(TEXT("ground_hit"), FString::Printf(TEXT("walkable=1 damage=%d clearance_cm=%.3f"), Damage, SkinDistance));
    }
    if (Courtyard)
    {
        Courtyard->ObserveGuidedAirContact(Attacker, *this, Strike, bBlocked, bLift, bAirFollow, bGroundFollow);
    }
    LogResponse(TEXT("reaction_begin"));
    if (bNetworkSparring)
    {
        const uint32 AttackId = Attacker.SparringSnapshot.PoseId;
        PublishSparring(TEXT("receiver_contact"), FString::Printf(TEXT("attack_id=%u kind=%s"), AttackId, ResponseName(ResponseKind)));
        Attacker.PublishSparring(TEXT("striker_contact"), FString::Printf(TEXT("attack_id=%u"), AttackId));
        LogSparring(TEXT("contact"), FString::Printf(
            TEXT("attack_id=%u outcome=%s striker=%s receiver=%s move=%s contact_ms=%.3f damage=%d contact_x_cm=%.3f contact_y_cm=%.3f contact_z_cm=%.3f"),
            AttackId, bBlocked ? TEXT("block") : TEXT("hit"), Attacker.bRival ? TEXT("B") : TEXT("A"),
            bRival ? TEXT("B") : TEXT("A"), Strike == ERiverlightDojoStrike::Jab ? TEXT("jab") : TEXT("kick"),
            ContactSeconds * 1000.0, Damage, Point.X, Point.Y, Point.Z));
        if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightSparringGameMode>())
        {
            Mode->NotifyFighterContact(Attacker, *this, Strike, bBlocked, Point);
        }
    }
    else if (auto* Mode = GetWorld()->GetAuthGameMode<ARiverlightGameMode>())
    {
        if (auto* Court = Mode->GetLiveCourtyard())
        {
            Court->ObserveJadeguardContact(Attacker, *this, Strike, bBlocked);
        }
        Mode->NotifyDojoContact(Attacker, *this, Strike, bBlocked, Point, ContactDirection, bGroundedSweep);
    }
    else if (bGroundedSweep)
    {
        if (const auto* Survey = GetWorld()->GetAuthGameMode<ARiverlightEarthSurveyGameMode>())
        {
            if (auto* Court = Survey->GetLunarCombat())
            {
                Court->NotifyGroundContact(Attacker, *this, Strike, Point, ContactDirection, bBlocked);
            }
        }
    }
}

void ARiverlightDojoFighter::TickRival()
{
    if (!Opponent || Opponent->Phase == EPhase::Down)
    {
        return;
    }
    const FVector Offset = Opponent->GetActorLocation() - GetActorLocation();
    if (Offset.SizeSquared2D() > FMath::Square(118.0))
    {
        AddMovementInput(Offset.GetSafeNormal2D(), bCompactStudentStyle ? CompactApproachInput : 0.57f);
    }
    else if (GetWorld()->GetTimeSeconds() >= NextRivalAttack && GetCharacterMovement()->IsMovingOnGround())
    {
        const bool bUseKick = bRivalUsesKick != bCompactStudentStyle;
        const ERiverlightDojoStrike Strike = bUseKick ? ERiverlightDojoStrike::RoundKick : ERiverlightDojoStrike::Jab;
        TryStrike(Strike);
        bRivalUsesKick = !bRivalUsesKick;
        NextRivalAttack = GetWorld()->GetTimeSeconds() + 1.72;
    }
}

void ARiverlightDojoFighter::BeginCompactBackstep(const ARiverlightDojoFighter& Defender)
{
    if (!IsCounterReady())
    {
        return;
    }
    const FVector Origin = GetActorLocation();
    const FVector Away = (Origin - Defender.GetActorLocation()).GetSafeNormal2D();
    if (Away.IsNearlyZero())
    {
        return;
    }

    auto* Movement = GetCharacterMovement();
    const auto Source = MakeShared<FRootMotionSource_MoveToForce>();
    Source->InstanceName = FName(TEXT("NeriCompactBackstep"));
    Source->AccumulateMode = ERootMotionAccumulateMode::Override;
    Source->Priority = 95;
    Source->Duration = CompactBackstepDriveSeconds;
    Source->StartLocation = Origin;
    Source->TargetLocation = Origin + Away * CompactBackstepDistanceCm;
    Source->bRestrictSpeedToExpected = true;
    Source->Settings.SetFlag(ERootMotionSourceSettingsFlags::IgnoreZAccumulate);
    Source->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::SetVelocity;
    CompactBackstepMotion = Movement->ApplyRootMotionSource(Source);
    if (!CompactBackstepMotion)
    {
        return;
    }

    CompactBackstepOrigin = Origin;
    CompactBackstepDirection = Away;
    CompactBackstepStartedAt = GetWorld()->GetTimeSeconds();
    Movement->StopMovementImmediately();
    ConsumeMovementInputVector();
    // The movement graph plays the backward step from velocity. Guard still resolves against the usual facing check.
    bGuardHeld = true;
    UE_LOG(LogRiverlightDojo, Display,
        TEXT("[RiverlightNeri] event=backstep_begin fighter_id=%s pawn_id=%u attack_id=%u target_id=%s ")
        TEXT("requested_cm=%.3f grounded=1 guarding=1 strike_recovery_ms=%.3f"),
        *GroundSparId.ToString(), GetUniqueID(), GroundSparAttackId, *Defender.GetGroundSparId().ToString(),
        CompactBackstepDistanceCm, PhaseSeconds * 1000.f);
}

void ARiverlightDojoFighter::TickCompactBackstep()
{
    const auto* Movement = GetCharacterMovement();
    if (!Movement->IsMovingOnGround() || !Movement->CurrentFloor.IsWalkableFloor())
    {
        FinishCompactBackstep(TEXT("lost_floor"));
    }
    else if (GetWorld()->GetTimeSeconds() - CompactBackstepStartedAt >= CompactBackstepTotalSeconds)
    {
        FinishCompactBackstep(TEXT("complete"));
    }
}

void ARiverlightDojoFighter::FinishCompactBackstep(const TCHAR* Reason)
{
    auto* Movement = GetCharacterMovement();
    Movement->RemoveRootMotionSourceByID(CompactBackstepMotion);
    CompactBackstepMotion = 0;
    bGuardHeld = false;
    const bool bGrounded = Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor();
    if (bGrounded)
    {
        Movement->StopMovementImmediately();
    }
    const double Travel = FVector::DotProduct(GetActorLocation() - CompactBackstepOrigin, CompactBackstepDirection);
    UE_LOG(LogRiverlightDojo, Display,
        TEXT("[RiverlightNeri] event=backstep_end fighter_id=%s pawn_id=%u attack_id=%u reason=%s ")
        TEXT("travel_cm=%.3f elapsed_ms=%.3f grounded=%d guarding=0"),
        *GroundSparId.ToString(), GetUniqueID(), GroundSparAttackId, Reason,
        Travel, (GetWorld()->GetTimeSeconds() - CompactBackstepStartedAt) * 1000.0, bGrounded);
}

const URiverlightVRoidAppearance* ARiverlightDojoFighter::GetCompactAppearance() const
{
    return bCompactStudentStyle ? FindComponentByClass<URiverlightVRoidAppearance>() : nullptr;
}

void ARiverlightDojoFighter::LogCompactSweep(const TCHAR* Outcome, const ARiverlightDojoFighter& Defender, const FCompactSweepFit& Fit) const
{
    const FStrikeTiming& Move = Timing(ActiveStrike);
    UE_LOG(LogRiverlightDojo, Display,
        TEXT("[RiverlightNeri] event=sweep_fit outcome=%s authority=visible fighter_id=%s pawn_id=%u attack_id=%u target_id=%s target_pawn_id=%u ")
        TEXT("move=%s sample_ms=%.3f limb_radius_cm=%.3f native_eligible=%d native_clearance_cm=%.3f visible_clearance_cm=%.3f applied_clearance_cm=%.3f visual_to_native_cm=%.3f ")
        TEXT("native_x_cm=%.3f native_y_cm=%.3f native_z_cm=%.3f visible_x_cm=%.3f visible_y_cm=%.3f visible_z_cm=%.3f ")
        TEXT("target_x_cm=%.3f target_y_cm=%.3f target_z_cm=%.3f target_radius_cm=%.3f target_half_height_cm=%.3f"),
        Outcome, *GroundSparId.ToString(), GetUniqueID(), GroundSparAttackId, *Defender.GetGroundSparId().ToString(), Defender.GetUniqueID(),
        GroundSparMoveName(ActiveStrike), Fit.Seconds * 1000.f, Move.LimbRadius, Fit.bNativeEligible, Fit.NativeClearance, Fit.VisibleClearance, Fit.VisibleClearance,
        FVector::Distance(Fit.NativePoint, Fit.VisiblePoint), Fit.NativePoint.X, Fit.NativePoint.Y, Fit.NativePoint.Z,
        Fit.VisiblePoint.X, Fit.VisiblePoint.Y, Fit.VisiblePoint.Z, Fit.TargetCenter.X, Fit.TargetCenter.Y, Fit.TargetCenter.Z,
        Fit.TargetRadius, Fit.TargetHalfHeight);
}

void ARiverlightDojoFighter::LogCompactReceiver(const ARiverlightDojoFighter& Attacker, const FVector& Point, double SkinDistance) const
{
    const auto* Appearance = TraceCompactSweep() ? GetCompactAppearance() : nullptr;
    if (!Appearance || Attacker.GroundSparId.IsNone())
    {
        return;
    }
    FVector Head;
    FVector LeftShoulder;
    FVector RightShoulder;
    if (!Appearance->TryGetBoneLocation(TEXT("J_Bip_C_Head"), Head)
        || !Appearance->TryGetBoneLocation(TEXT("J_Bip_L_UpperArm"), LeftShoulder)
        || !Appearance->TryGetBoneLocation(TEXT("J_Bip_R_UpperArm"), RightShoulder))
    {
        return;
    }
    const auto* Body = GetCapsuleComponent();
    const auto* Movement = GetCharacterMovement();
    const FVector Center = Body->GetComponentLocation();
    const double HalfHeight = Body->GetScaledCapsuleHalfHeight();
    const bool bGrounded = Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor();
    const double Floor = bGrounded ? Movement->CurrentFloor.HitResult.ImpactPoint.Z : Center.Z - HalfHeight;
    UE_LOG(LogRiverlightDojo, Display,
        TEXT("[RiverlightNeri] event=receiver_fit fighter_id=%s pawn_id=%u attacker_id=%s attacker_pawn_id=%u attack_id=%u ")
        TEXT("grounded=%d floor_z_cm=%.3f native_clearance_cm=%.3f contact_x_cm=%.3f contact_y_cm=%.3f contact_z_cm=%.3f ")
        TEXT("capsule_x_cm=%.3f capsule_y_cm=%.3f capsule_z_cm=%.3f capsule_radius_cm=%.3f capsule_half_height_cm=%.3f ")
        TEXT("head_joint_z_cm=%.3f left_shoulder_z_cm=%.3f right_shoulder_z_cm=%.3f"),
        *GroundSparId.ToString(), GetUniqueID(), *Attacker.GroundSparId.ToString(), Attacker.GetUniqueID(), Attacker.GroundSparAttackId,
        bGrounded, Floor, SkinDistance, Point.X, Point.Y, Point.Z, Center.X, Center.Y, Center.Z,
        Body->GetScaledCapsuleRadius(), HalfHeight, Head.Z, LeftShoulder.Z, RightShoulder.Z);
}

void ARiverlightDojoFighter::PlayPose(UAnimSequence* Sequence, float Rate, float BlendIn, float BlendOut, bool bLoop)
{
    StopPose(BlendIn, false);
    if (UAnimInstance* Animation = GetMesh()->GetAnimInstance(); Animation && Sequence)
    {
        CurrentPose = Animation->PlaySlotAnimationAsDynamicMontage(Sequence, TEXT("DefaultSlot"),
            BlendIn, BlendOut, Rate, bLoop ? 500 : 1);
    }
    TrackSparringPose(CurrentPose ? IdentifySparringPose(Sequence) : ESparringPose::None, Rate);
}

void ARiverlightDojoFighter::StopPose(float BlendTime, bool bPublishPose)
{
    RevokeRelayGroupSweep();
    RunningKick = {};
    ClearRelayBladeLink();
    RelayFormLinkAttack = 0;
    RelayKickBranchSource = 0;
    StopAcademyGuard(BlendTime);
    if (UAnimInstance* Animation = GetMesh()->GetAnimInstance(); Animation && CurrentPose)
    {
        Animation->Montage_Stop(BlendTime, CurrentPose);
    }
    CurrentPose = nullptr;
    if (bPublishPose)
    {
        TrackSparringPose(ESparringPose::None, 1.f);
    }
}

void ARiverlightDojoFighter::SetLocomotionFootIK(bool bEnabled)
{
    // The installed mannequin graph applies its only Control Rig after the montage slot.
    // Its ground solver otherwise pins the striking foot during the round kick.
    USkeletalMeshComponent* Body = GetMesh();
    UAnimInstance* Animation = Body->GetAnimInstance();
    if (!Animation || (Animation->GetClass()->GetFName() != FName(TEXT("ABP_Unarmed_C"))
        && !Animation->IsA<URiverlightKineticLedgeAnimInstance>()))
    {
        return;
    }
    Body->HandleExistingParallelEvaluationTask(true, true);
    if (const IAnimClassInterface* Graph = IAnimClassInterface::GetFromClass(Animation->GetClass()))
    {
        for (const FStructProperty* Node : Graph->GetAnimNodeProperties())
        {
            if (Node->Struct->GetFName() == FName(TEXT("AnimNode_ControlRig")))
            {
                if (const FFloatProperty* Alpha = FindFProperty<FFloatProperty>(Node->Struct, TEXT("Alpha")))
                {
                    Alpha->SetPropertyValue_InContainer(Node->ContainerPtrToValuePtr<void>(Animation), bEnabled ? 1.f : 0.f);
                }
                return;
            }
        }
    }
}

void ARiverlightDojoFighter::Record(const FString& Message)
{
    Feedback = Message;
    FeedbackTime = GetWorld()->GetTimeSeconds();
}

void ARiverlightDojoFighter::ResetDrill(const FVector& Start, const FRotator& Facing)
{
    bRelayNaturalJump = bRelayJumpSpent = false;
    RelayLandingBuffer.Reset();
    RelayLandedAt = -1;
    bReportedPracticeGateBlock = false;
    if (!HasAuthority())
    {
        return;
    }
    if (KineticImpact)
    {
        KineticImpact->ClearReaction(TEXT("reset"));
    }
    ClearKineticGuardResponse(TEXT("reset"));
    EndProjectedAttack(TEXT("reset"));
    if (DojoFlight)
    {
        DojoFlight->ResetFlight();
    }
    if (AcademyView)
    {
        AcademyView->ResetSimulatedInput();
    }
    if (Phase == EPhase::CounterSlip)
    {
        FinishCounterSlip(TEXT("slip_cancelled"));
    }
    if (bNetworkSparring)
    {
        CancelSparringClinch(TEXT("reset"));
    }
    else if (bClinchPractice || IsClinchBusy())
    {
        SetClinchPractice(false);
    }
    bCounterPressureStrike = false;
    bDojoCrouchHeld = bLoggedLowStance = bLogUprightStance = false;
    if (bRisingReaction)
    {
        GetCharacterMovement()->ClearAccumulatedForces();
    }
    bRisingReaction = bRisingLeftFloor = bRisingLanded = false;
    bCourtyardFocus = false;
    CourtyardLaunchReceiver.Reset();
    if (bCourtyardPursuit && DojoFlight->IsInFlight())
    {
        DojoFlight->ResetFlight();
    }
    bPursuitFollowed = bPursuitTouchdown = bPursuitCompleted = false;
    bKineticPursuitSpent = bKineticFinisherLanded = false;
    KineticAirLinks = 0;
    KineticLaunchAt = -1.0;
    BufferedKineticAirStrike.Reset();
    RisingFloorZ = 0.0;
    DojoCrouchAlpha = 0.f;
    CounterSlipTravel = 0.f;
    SetLocomotionFootIK(true);
    StopPose(0.1f);
    GetCharacterMovement()->StopMovementImmediately();
    GetCharacterMovement()->MaxWalkSpeed = 420.f;
    GetCharacterMovement()->MaxAcceleration = 1550.f;
    GetCharacterMovement()->BrakingDecelerationWalking = 1900.f;
    ClearDojoMovement();
    bCounterReactionLean = false;
    SetFootworkLean(0.f, 0.f);
    ApplyFootworkMeshPose();
    ResetGroundSparExchange();
    SetActorLocationAndRotation(Start, Facing, false, nullptr, ETeleportType::TeleportPhysics);
    if (auto* Hem = FindComponentByClass<URiverlightJacketCloth>())
    {
        Hem->Restore();
    }
    GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    UnCrouch();
    StopJumping();
    if (KineticTraversal)
    {
        SetKineticWallRunGait(false);
        KineticTraversal->Reset();
        KineticClimbViewYaw = KineticClimbViewTargetYaw = 0.f;
        KineticWallViewBlend = 0.f;
        bKineticClimbViewActive = false;
    }
    Health = 100;
    Phase = EPhase::Ready;
    PhaseSeconds = 0;
    MovePeakSpeed = 0;
    PreviousMoveVelocity = FVector::ZeroVector;
    MovementIntent = LastDriveIntent = EMovementIntent::Neutral;
    Stop = {};
    Reversal = {};
    bActivelyDriving = bLoggedDriveStart = bWaitingForSettle = bHasFootSamples = false;
    JumpPeak = 0;
    Feedback.Reset();
    FeedbackTime = -10;
    RelayGuardReturn = {};
    bEquipmentReady = bGuardHeld = bPressure = bRivalUsesKick = bContactFeedback = bLastBlocked = false;
    bSparringSuspended = false;
    if (bKineticStyleComparison)
    {
        bKineticLongKicks = false;
        KineticStyleResult.Reset();
        UE_LOG(LogRiverlightDojo, Display, TEXT("[RiverlightKineticStyle] event=reset style=quick_hands"));
    }
    PublishSparring(TEXT("reset"));
}
