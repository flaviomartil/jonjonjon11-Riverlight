#include "RiverlightSharedWaterfront.h"

#include "RiverlightFieldCampScene.h"
#include "RiverlightSharedEarthLesson.h"
#include "RiverlightSharedEarthScene.h"
#include "Components/CapsuleComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightFieldCamp, Log, All);

namespace
{
constexpr double CampReachCm = 370.0;
constexpr double CampRestSpeedCm = 35.0;
constexpr double RestoreToleranceCm = 15.0;
constexpr uint8 BothCampSeats = 3;

FString ProfileName(const FString& Prefix)
{
    return Prefix.IsEmpty() ? TEXT("Default") : Prefix;
}

bool IsAtCamp(const ACharacter* Character)
{
    return Character && Character->GetVelocity().SizeSquared() <= FMath::Square(CampRestSpeedCm)
        && RiverlightSharedEarthTravel::IsAt(*Character, RiverlightFieldCampScene::Center(), CampReachCm);
}

void LogCampVote(const TCHAR* Event, const TCHAR* Seat, const TCHAR* Reason, const FRiverlightSharedEarthView& View, bool bDeck)
{
    UE_LOG(LogRiverlightFieldCamp, Display,
        TEXT("[RiverlightFieldCamp] event=%s seat=%s reason=%s region=%s session=%s leg=%d mask=%u sample_index=%d sample_revision=%d"),
        Event, Seat, Reason, RiverlightSharedEarthTravel::Region(bDeck), *View.Session.ToString(EGuidFormats::Digits),
        View.Leg, View.CampVotes, View.SampleIndex, View.SampleRevision);
}

void LogCampHeader(const TCHAR* Event, const FString& Prefix, const FRiverlightFieldCamp& Camp, const FGuid& Session)
{
    UE_LOG(LogRiverlightFieldCamp, Display,
        TEXT("[RiverlightFieldCamp] event=%s profile=%s region=deck camp=%s session=%s leg=%d sample_index=%d sample_revision=%d"),
        Event, *ProfileName(Prefix), *Camp.Camp.ToString(EGuidFormats::Digits), *Session.ToString(EGuidFormats::Digits),
        Camp.Leg, Camp.SampleIndex, Camp.SampleRevision);
}

void LogCampSeat(const TCHAR* Event, int32 Seat, const FRiverlightWaterfrontSeat& Entry, const ACharacter& Walker,
    const FGuid& Camp, const FRiverlightSharedEarthView& View, double PositionError, double YawError)
{
    const auto& Profile = Entry.Controller->GetProfile();
    const FVector Position = Walker.GetActorLocation();
    UE_LOG(LogRiverlightFieldCamp, Display,
        TEXT("[RiverlightFieldCamp] event=%s seat=%s slot=%s camp=%s session=%s leg=%d x_cm=%.3f y_cm=%.3f z_cm=%.3f yaw_deg=%.3f floor_z_cm=%.3f grounded=1 walkable=1 filed=%d shallow_s=%.6f deep_s=%.6f briefed=%d observed=%u defense=%d error_cm=%.3f yaw_error_deg=%.3f"),
        Event, ARiverlightSharedWaterfrontState::SeatName(Seat), *Entry.Slot, *Camp.ToString(EGuidFormats::Digits),
        *View.Session.ToString(EGuidFormats::Digits), View.Leg, Position.X, Position.Y, Position.Z,
        Entry.Controller->GetControlRotation().Yaw, Walker.GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z,
        Profile.IsFiled(), Profile.Shallow, Profile.Deep, Profile.bBriefed, Profile.ObservedDepths, Profile.bConvoyDefenseCompleted,
        PositionError, YawError);
}
}

bool ARiverlightSharedWaterfrontMode::PrepareCampRestore(const FString& Options, FString& ErrorMessage)
{
    if (!Journey || !bDeck || !UGameplayStatics::HasOption(Options, TEXT("listen"))
        || UGameplayStatics::ParseOption(Options, TEXT("WaterfrontSeat")) != TEXT("Mooring")
        || UGameplayStatics::ParseOption(Options, TEXT("RiverlightSharedCamp")) != TEXT("1")
        || UGameplayStatics::HasOption(Options, TEXT("RiverlightEarthSession")))
    {
        ErrorMessage = TEXT("Start camp recovery from the local Field Camp host launcher.");
        return false;
    }
    FString StoreError;
    if (!RiverlightFieldCampStore::Read(ProfilePrefix, RestoredCamp, StoreError) || !Journey->ResumeFieldCamp(RestoredCamp.Leg))
    {
        ErrorMessage = TEXT("The selected Field Camp could not be opened.");
        UE_LOG(LogRiverlightFieldCamp, Warning, TEXT("[RiverlightFieldCamp] event=load_denied profile=%s detail=%s"),
            *ProfileName(ProfilePrefix), *StoreError);
        return false;
    }
    for (int32 Index = 0; Index < Seats.Num(); ++Index)
    {
        Seats[Index].bTryCampRestore = true;
        Journey->Briefed[Index] = RestoredCamp.Seats[Index].bBriefed;
        Journey->Observations[Index] = RestoredCamp.Seats[Index].Observations;
    }
    LogCampHeader(TEXT("loaded"), ProfilePrefix, RestoredCamp, Journey->Session);
    return true;
}

bool ARiverlightSharedWaterfrontMode::FindFieldCampStart(int32 Seat, FTransform& OutStart) const
{
    const FVector Expected = RestoredCamp.Seats[Seat].GroundedPose.GetLocation();
    const FVector Anchor = RiverlightFieldCampScene::Center();
    if (FVector::DistSquared2D(Expected, Anchor) > FMath::Square(CampReachCm))
    {
        return false;
    }
    const auto* Defaults = DefaultPawnClass->GetDefaultObject<ACharacter>();
    const auto& Capsule = *Defaults->GetCapsuleComponent();
    const auto& Movement = *Defaults->GetCharacterMovement();
    const ECollisionChannel Channel = Capsule.GetCollisionObjectType();
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(RiverlightFieldCampRestore), false);
    const FCollisionResponseParams Response(Capsule.GetCollisionResponseToChannels());
    UWorld& World = *GetWorld();
    FHitResult Floor;
    if (!World.LineTraceSingleByChannel(Floor, Expected + FVector(0, 0, 130), Expected - FVector(0, 0, 125), Channel, Query, Response)
        || !Movement.IsWalkable(Floor) || FMath::Abs(Floor.ImpactPoint.Z - Anchor.Z) > RestoreToleranceCm)
    {
        return false;
    }
    const double Half = Capsule.GetScaledCapsuleHalfHeight();
    const double Radius = Capsule.GetScaledCapsuleRadius();
    const FVector Center(Expected.X, Expected.Y, Floor.ImpactPoint.Z + Half + 2.15);
    FHitResult Support;
    if (FMath::Abs(Expected.Z - Center.Z) > RestoreToleranceCm
        || World.OverlapBlockingTestByChannel(Center + FVector(0, 0, 6), FQuat::Identity, Channel,
            FCollisionShape::MakeCapsule(Radius + 4, Half + 6), Query, Response)
        || !World.SweepSingleByChannel(Support, Center, Center - FVector(0, 0, 8), FQuat::Identity, Channel,
            FCollisionShape::MakeCapsule(Radius, Half), Query, Response)
        || Support.bStartPenetrating || Support.GetComponent() != Floor.GetComponent() || !Movement.IsWalkable(Support))
    {
        return false;
    }
    OutStart = FTransform(RestoredCamp.Seats[Seat].GroundedPose.GetRotation(), Center);
    return true;
}

void ARiverlightSharedWaterfrontMode::LogFieldCampArrival(int32 Seat, const ACharacter& Walker)
{
    const auto* State = GetGameState<ARiverlightSharedWaterfrontState>();
    auto& Entry = Seats[Seat];
    const FTransform& Expected = RestoredCamp.Seats[Seat].GroundedPose;
    const double Error = FVector::Distance(Walker.GetActorLocation(), Expected.GetLocation());
    const double YawError = FMath::Abs(FMath::FindDeltaAngleDegrees(
        Entry.Controller->GetControlRotation().Yaw, Expected.Rotator().Yaw));
    Entry.bLogCampArrival = false;
    if (Error <= RestoreToleranceCm && YawError <= 1.0)
    {
        LogCampSeat(TEXT("restored_seat"), Seat, Entry, Walker, RestoredCamp.Camp, State->Earth, Error, YawError);
    }
    else
    {
        UE_LOG(LogRiverlightFieldCamp, Warning,
            TEXT("[RiverlightFieldCamp] event=restore_fallback seat=%s reason=placement_adjusted error_cm=%.3f yaw_error_deg=%.3f"),
            State->SeatName(Seat), Error, YawError);
    }
}

void ARiverlightSharedWaterfrontMode::ClearFieldCampVotes(const TCHAR* Reason)
{
    if (auto* State = GetGameState<ARiverlightSharedWaterfrontState>(); State && State->Earth.CampVotes)
    {
        State->Earth.CampVotes = 0;
        State->ForceNetUpdate();
        RiverlightFieldCampScene::Update(*GetWorld(), 0, State->Earth.CampId.IsValid());
        LogCampVote(TEXT("votes_cleared"), TEXT("authority"), Reason, State->Earth, bDeck);
    }
}

void ARiverlightSharedWaterfrontMode::UpdateFieldCampVotes()
{
    auto* State = GetGameState<ARiverlightSharedWaterfrontState>();
    if (!State || !State->Earth.CampVotes)
    {
        return;
    }
    for (int32 Index = 0; Index < Seats.Num(); ++Index)
    {
        if (!(State->Earth.CampVotes & (1 << Index)))
        {
            continue;
        }
        const auto* Player = Seats[Index].Controller.Get();
        if (!Player || !IsAtCamp(Player->GetCharacter()))
        {
            ClearFieldCampVotes(TEXT("left_camp"));
            return;
        }
    }
}

void ARiverlightSharedWaterfrontMode::VoteAtFieldCamp(ARiverlightSharedWaterfrontController& Player, int32 ExpectedLeg,
    int32 ExpectedSampleRevision, const FGuid& ExpectedCamp)
{
    const int32 Seat = Player.GetProfile().Seat;
    auto* State = GetGameState<ARiverlightSharedWaterfrontState>();
    if (!State || !State->Earth.bFieldCampEnabled || !Seats.IsValidIndex(Seat) || Seats[Seat].Controller != &Player
        || !GetWorld()->IsNetMode(NM_ListenServer))
    {
        return;
    }
    auto& View = State->Earth;
    const TCHAR* Name = State->SeatName(Seat);
    if (!bDeck || !IsAtCamp(Player.GetCharacter()))
    {
        LogCampVote(TEXT("vote_denied"), Name, TEXT("region_or_range"), View, bDeck);
        Player.ClientWaterfrontFeedback(TEXT("Stand still by the Earth Survey instrument to vote for camp."));
        return;
    }
    if (View.bDeparting || ExpectedLeg != View.Leg || ExpectedSampleRevision != View.SampleRevision || ExpectedCamp != View.CampId)
    {
        LogCampVote(TEXT("vote_denied"), Name, TEXT("stale_reading"), View, bDeck);
        Player.ClientWaterfrontFeedback(TEXT("The shared reading changed. Check it and vote again."));
        return;
    }
    UpdateFieldCampVotes();
    const uint8 Bit = 1 << Seat;
    View.CampVotes ^= Bit;
    State->ForceNetUpdate();
    RiverlightFieldCampScene::Update(*GetWorld(), View.CampVotes, View.CampId.IsValid());
    LogCampVote(TEXT("vote"), Name, TEXT("input"), View, bDeck);
    if (View.CampVotes != BothCampSeats)
    {
        Player.ClientWaterfrontFeedback(View.CampVotes & Bit ? TEXT("Camp vote ready. Waiting for your partner.")
            : TEXT("Camp vote withdrawn."));
        return;
    }

    FRiverlightFieldCamp Camp;
    Camp.Camp = FGuid::NewGuid();
    Camp.Leg = View.Leg;
    Camp.SampleIndex = View.SampleIndex;
    Camp.SampleRevision = View.SampleRevision;
    for (int32 Index = 0; Index < Seats.Num(); ++Index)
    {
        const auto& Entry = Seats[Index];
        if (!Entry.Controller || !IsAtCamp(Entry.Controller->GetCharacter()))
        {
            ClearFieldCampVotes(TEXT("left_camp"));
            return;
        }
        auto& CampSeat = Camp.Seats[Index];
        CampSeat.GroundedPose = FTransform(FRotator(0, Entry.Controller->GetControlRotation().Yaw, 0),
            Entry.Controller->GetCharacter()->GetActorLocation());
        CampSeat.bBriefed = Entry.bBriefed;
        CampSeat.Observations = Entry.ObservedDepths;
    }

    FString StoreError;
    if (!RiverlightFieldCampStore::Write(ProfilePrefix, Camp, StoreError))
    {
        ClearFieldCampVotes(TEXT("write_failed"));
        UE_LOG(LogRiverlightFieldCamp, Warning, TEXT("[RiverlightFieldCamp] event=save_denied profile=%s detail=%s"),
            *ProfileName(ProfilePrefix), *StoreError);
        for (const auto& Entry : Seats)
        {
            Entry.Controller->ClientWaterfrontFeedback(TEXT("Camp save could not be written. Move apart and vote again."));
        }
        return;
    }

    View.CampId = Camp.Camp;
    View.bCampRestored = false;
    View.CampVotes = 0;
    State->ForceNetUpdate();
    RiverlightFieldCampScene::Update(*GetWorld(), 0, true);
    LogCampHeader(TEXT("saved"), ProfilePrefix, Camp, View.Session);
    for (int32 Index = 0; Index < Seats.Num(); ++Index)
    {
        const auto& Entry = Seats[Index];
        LogCampSeat(TEXT("saved_seat"), Index, Entry, *Entry.Controller->GetCharacter(), Camp.Camp, View, 0.0, 0.0);
        Entry.Controller->ClientWaterfrontFeedback(TEXT("Field Camp saved with both positions and the shared survey reading."));
    }
}
