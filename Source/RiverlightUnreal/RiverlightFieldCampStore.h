#pragma once

#include "CoreMinimal.h"

struct FRiverlightFieldCampSeat
{
    FTransform GroundedPose = FTransform::Identity;
    bool bBriefed = false;
    uint8 Observations = 0;
};

struct FRiverlightFieldCamp
{
    FGuid Camp;
    int32 Leg = 0;
    int32 SampleIndex = 2;
    int32 SampleRevision = 0;
    FRiverlightFieldCampSeat Seats[2];
};

namespace RiverlightFieldCampStore
{
    // The shared GameMode supplies the validated local host profile and checks placement against the loaded world.
    FString FilePath(const FString& Profile);
    bool Read(const FString& Profile, FRiverlightFieldCamp& Out, FString& Error);
    bool Write(const FString& Profile, const FRiverlightFieldCamp& Camp, FString& Error);
}
