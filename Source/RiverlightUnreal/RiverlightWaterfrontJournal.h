#pragma once

#include "CoreMinimal.h"

class URiverlightAcademyRecord;

struct FRiverlightSharedLunarProof;

namespace RiverlightWaterfrontJournal
{
    FString SlotName(const FString& HostPrefix, int32 Seat);
    URiverlightAcademyRecord* Load(UObject& Owner, const FString& Slot);
    uint8 ReadStyle(const URiverlightAcademyRecord* Journal);
    bool RecordStyle(UObject& Owner, const FString& Slot, uint8 Style, URiverlightAcademyRecord*& Journal);
    bool Read(const URiverlightAcademyRecord* Journal, double& ShallowSeconds, double& DeepSeconds);
    bool Record(UObject& Owner, const FString& Slot, URiverlightAcademyRecord*& Journal,
        double ShallowSeconds, double DeepSeconds);
    FGuid FindHarborPair(const URiverlightAcademyRecord* Mooring, const URiverlightAcademyRecord* Beacon);
    bool RecordHarborProof(UObject& Owner, const FString& Slot, const FGuid& Proof, URiverlightAcademyRecord*& Journal);
    FGuid FindPlaygroundPair(UObject& Owner, const FString& MooringSlot, const FString& BeaconSlot);
    bool ReadWatchPair(UObject& Owner, const FString& First, const FString& Second, FGuid& Outing, FGuid& Session);
    bool ReadLunarPair(UObject& Owner, const FString& First, const FString& Second, FGuid& Outing,
        FRiverlightSharedLunarProof& Proof);
    bool RecordLunarPair(UObject& Owner, const FString& First, const FString& Second, const FGuid& Outing,
        const FRiverlightSharedLunarProof& Proof);
    bool RecordWatchPair(UObject& Owner, const FString& First, const FString& Second,
        const FGuid& Outing, const FGuid& Session);
    bool RecordPlaygroundProof(UObject& Owner, const FString& Slot, const FGuid& Proof);
    bool RecordDefense(UObject& Owner, const FString& Slot, bool& bAlreadyFiled);
    bool ReadLargeBodyDefense(const URiverlightAcademyRecord* Journal, double& RimClearanceM, int32& Contacts);
    bool RecordLargeBodyDefense(UObject& Owner, const FString& Slot, double RimClearanceM, int32 Contacts,
        bool& bAlreadyFiled);
}
