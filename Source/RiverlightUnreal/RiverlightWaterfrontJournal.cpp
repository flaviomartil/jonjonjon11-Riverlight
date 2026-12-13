#include "RiverlightWaterfrontJournal.h"

#include "RiverlightEquipmentDrill.h"
#include "RiverlightCollegeMorning.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

#if PLATFORM_WINDOWS
#include "HAL/PlatformFileManager.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Windows/WindowsHWrapper.h"
#endif

namespace
{
    const FString SlotPrefix(TEXT("RiverlightWaterfront-"));
    const FString SeatOneSuffix(TEXT("-Seat1"));
    const FString SeatTwoSuffix(TEXT("-Seat2"));

    bool IsValidHostPrefix(const FString& Prefix)
    {
        if (Prefix.IsEmpty() || Prefix.Len() > 48)
        {
            return false;
        }
        for (const TCHAR Character : Prefix)
        {
            const bool bLetter = (Character >= TEXT('A') && Character <= TEXT('Z'))
                || (Character >= TEXT('a') && Character <= TEXT('z'));
            const bool bDigit = Character >= TEXT('0') && Character <= TEXT('9');
            if (!bLetter && !bDigit && Character != TEXT('-') && Character != TEXT('_'))
            {
                return false;
            }
        }
        return true;
    }

    bool IsHostSlot(const UObject& Owner, const FString& Slot)
    {
        const UWorld* World = Owner.GetWorld();
        if (!IsInGameThread() || !World || !World->IsNetMode(NM_ListenServer) || !World->GetAuthGameMode())
        {
            return false;
        }
        FString Name = Slot;
        return Name.RemoveFromStart(SlotPrefix, ESearchCase::CaseSensitive)
            && (Name.RemoveFromEnd(SeatOneSuffix, ESearchCase::CaseSensitive)
                || Name.RemoveFromEnd(SeatTwoSuffix, ESearchCase::CaseSensitive))
            && IsValidHostPrefix(Name);
    }

    bool ValidReadings(double ShallowSeconds, double DeepSeconds)
    {
        return FMath::IsFinite(ShallowSeconds) && FMath::IsFinite(DeepSeconds)
            && ShallowSeconds > DeepSeconds && DeepSeconds > 0.0;
    }

    bool ValidLargeBodyResult(double RimClearanceM, int32 Contacts)
    {
        constexpr double ProtectedRadiusM = 11.0;
        constexpr double MaxRimClearanceM = 10'000.0;
        constexpr int32 MaxContacts = 100;
        return FMath::IsFinite(RimClearanceM) && RimClearanceM >= ProtectedRadiusM
            && RimClearanceM <= MaxRimClearanceM && Contacts > 0 && Contacts <= MaxContacts;
    }

#if PLATFORM_WINDOWS
    FString SavePath(const FString& Slot)
    {
        return FPaths::ProjectSavedDir() / TEXT("SaveGames") / (Slot + TEXT(".sav"));
    }

    bool PublishSaveBytes(const TArray<uint8>& Data, const FString& Slot)
    {
        IPlatformFile& Files = FPlatformFileManager::Get().GetPlatformFile();
        const FString Directory = FPaths::ProjectSavedDir() / TEXT("SaveGames");
        if (!Files.CreateDirectoryTree(*Directory))
        {
            return false;
        }
        const FString Destination = SavePath(Slot);
        const FString Staging = Directory / (Slot + TEXT(".") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".tmp"));
        TUniquePtr<IFileHandle> File(Files.OpenWrite(*Staging));
        const bool bWritten = File && File->Write(Data.GetData(), Data.Num()) && File->Flush(true);
        File.Reset();

        // Publish the staged UE save without truncating a previous Academy record.
        if (bWritten && ::MoveFileExW(*Files.ConvertToAbsolutePathForExternalAppForWrite(*Staging),
            *Files.ConvertToAbsolutePathForExternalAppForWrite(*Destination), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        {
            return true;
        }
        Files.DeleteFile(*Staging);
        return false;
    }
#endif

    bool Save(URiverlightAcademyRecord& Journal, const FString& Slot)
    {
#if PLATFORM_WINDOWS
        TArray<uint8> Data;
        return UGameplayStatics::SaveGameToMemory(&Journal, Data) && PublishSaveBytes(Data, Slot);
#else
        return UGameplayStatics::SaveGameToSlot(&Journal, Slot, 0);
#endif
    }
}

FString RiverlightWaterfrontJournal::SlotName(const FString& HostPrefix, int32 Seat)
{
    const FString Prefix = HostPrefix.IsEmpty() ? TEXT("Default") : HostPrefix;
    if ((Seat != 0 && Seat != 1) || !IsValidHostPrefix(Prefix))
    {
        return FString();
    }
    return SlotPrefix + Prefix + (Seat == 0 ? SeatOneSuffix : SeatTwoSuffix);
}

URiverlightAcademyRecord* RiverlightWaterfrontJournal::Load(UObject& Owner, const FString& Slot)
{
    if (!IsHostSlot(Owner, Slot))
    {
        return nullptr;
    }
    if (UGameplayStatics::DoesSaveGameExist(Slot, 0))
    {
        return Cast<URiverlightAcademyRecord>(UGameplayStatics::LoadGameFromSlot(Slot, 0));
    }
    return NewObject<URiverlightAcademyRecord>(&Owner);
}

uint8 RiverlightWaterfrontJournal::ReadStyle(const URiverlightAcademyRecord* Journal)
{
    return Journal && RiverlightCollegeMorning::IsValidStyle(Journal->SharedWardrobeStyle)
        ? Journal->SharedWardrobeStyle : 0;
}

bool RiverlightWaterfrontJournal::RecordStyle(UObject& Owner, const FString& Slot,
    uint8 Style, URiverlightAcademyRecord*& Journal)
{
#if PLATFORM_WINDOWS
    if (!RiverlightCollegeMorning::IsValidStyle(Style)
        || (Slot != SlotName(TEXT("AcademyLocalHarbor"), 0) && Slot != SlotName(TEXT("AcademyLocalHarbor"), 1))
        || !IsHostSlot(Owner, Slot))
    {
        return false;
    }
    const FString Path = SavePath(Slot);
    const bool bExisted = UGameplayStatics::DoesSaveGameExist(Slot, 0);
    TArray<uint8> Previous;
    if (bExisted && !FFileHelper::LoadFileToArray(Previous, *Path))
    {
        return false;
    }
    auto* Updated = bExisted
        ? Cast<URiverlightAcademyRecord>(UGameplayStatics::LoadGameFromMemory(Previous))
        : NewObject<URiverlightAcademyRecord>(&Owner);
    if (!Updated)
    {
        return false;
    }
    Updated->SharedWardrobeStyle = Style;
    TArray<uint8> Expected;
    if (!UGameplayStatics::SaveGameToMemory(Updated, Expected) || !PublishSaveBytes(Expected, Slot))
    {
        return false;
    }
    TArray<uint8> Actual;
    auto* Readback = Load(Owner, Slot);
    if (Readback && Readback->SharedWardrobeStyle == Style
        && FFileHelper::LoadFileToArray(Actual, *Path) && Expected == Actual)
    {
        Journal = Readback;
        return true;
    }

    auto& Files = FPlatformFileManager::Get().GetPlatformFile();
    const bool bRestored = bExisted ? PublishSaveBytes(Previous, Slot)
        : !Files.FileExists(*Path) || Files.DeleteFile(*Path);
    if (!bRestored)
    {
        UE_LOG(LogTemp, Error, TEXT("[RiverlightWardrobe] event=rollback_failed slot=%s"), *Slot);
    }
#endif
    return false;
}

bool RiverlightWaterfrontJournal::Read(const URiverlightAcademyRecord* Journal,
    double& ShallowSeconds, double& DeepSeconds)
{
    if (!Journal || !ValidReadings(Journal->WaterfrontShallowSeconds, Journal->WaterfrontDeepSeconds))
    {
        return false;
    }
    ShallowSeconds = Journal->WaterfrontShallowSeconds;
    DeepSeconds = Journal->WaterfrontDeepSeconds;
    return true;
}

bool RiverlightWaterfrontJournal::Record(UObject& Owner, const FString& Slot,
    URiverlightAcademyRecord*& Journal, double ShallowSeconds, double DeepSeconds)
{
    if (!ValidReadings(ShallowSeconds, DeepSeconds))
    {
        return false;
    }
    URiverlightAcademyRecord* Current = Load(Owner, Slot);
    if (!Current)
    {
        return false;
    }
    double ExistingShallow = 0.0;
    double ExistingDeep = 0.0;
    if (Read(Current, ExistingShallow, ExistingDeep))
    {
        Journal = Current;
        return true;
    }
    auto* Updated = DuplicateObject<URiverlightAcademyRecord>(Current, &Owner);
    Updated->WaterfrontShallowSeconds = ShallowSeconds;
    Updated->WaterfrontDeepSeconds = DeepSeconds;
    if (!Save(*Updated, Slot))
    {
        return false;
    }
    Journal = Updated;
    return true;
}

FGuid RiverlightWaterfrontJournal::FindHarborPair(const URiverlightAcademyRecord* Mooring, const URiverlightAcademyRecord* Beacon)
{
    double Shallow = 0.0;
    double Deep = 0.0;
    if (Read(Mooring, Shallow, Deep) && Read(Beacon, Shallow, Deep))
    {
        for (const FGuid& Proof : Mooring->SharedHarborProofs)
        {
            if (Proof.IsValid() && Beacon->SharedHarborProofs.Contains(Proof))
            {
                return Proof;
            }
        }
    }
    return FGuid();
}

bool RiverlightWaterfrontJournal::RecordHarborProof(UObject& Owner, const FString& Slot,
    const FGuid& Proof, URiverlightAcademyRecord*& Journal)
{
    auto* Current = Load(Owner, Slot);
    double Shallow = 0.0;
    double Deep = 0.0;
    if (!Proof.IsValid() || !Read(Current, Shallow, Deep))
    {
        return false;
    }
    if (!Current->SharedHarborProofs.Contains(Proof))
    {
        auto* Updated = DuplicateObject<URiverlightAcademyRecord>(Current, &Owner);
        Updated->SharedHarborProofs.Add(Proof);
        if (!Save(*Updated, Slot))
        {
            return false;
        }
        Current = Updated;
    }
    Journal = Current;
    return true;
}

bool RiverlightWaterfrontJournal::RecordDefense(UObject& Owner, const FString& Slot, bool& bAlreadyFiled)
{
    const URiverlightAcademyRecord* Current = Load(Owner, Slot);
    if (!Current)
    {
        return false;
    }
    bAlreadyFiled = Current->bConvoyDefenseCompleted;
    if (bAlreadyFiled)
    {
        return true;
    }
    auto* Updated = DuplicateObject<URiverlightAcademyRecord>(Current, &Owner);
    Updated->bConvoyDefenseCompleted = true;
    return Save(*Updated, Slot);
}

bool RiverlightWaterfrontJournal::ReadLargeBodyDefense(const URiverlightAcademyRecord* Journal,
    double& RimClearanceM, int32& Contacts)
{
    if (!Journal || !Journal->bLargeBodyDefenseCompleted
        || !ValidLargeBodyResult(Journal->LargeBodyDefenseRimM, Journal->LargeBodyDefenseContacts))
    {
        return false;
    }
    RimClearanceM = Journal->LargeBodyDefenseRimM;
    Contacts = Journal->LargeBodyDefenseContacts;
    return true;
}

bool RiverlightWaterfrontJournal::RecordLargeBodyDefense(UObject& Owner, const FString& Slot, double RimClearanceM,
    int32 Contacts, bool& bAlreadyFiled)
{
    bAlreadyFiled = false;
    if (!ValidLargeBodyResult(RimClearanceM, Contacts))
    {
        return false;
    }
    const URiverlightAcademyRecord* Current = Load(Owner, Slot);
    if (!Current)
    {
        return false;
    }
    double ExistingRimM = 0.0;
    int32 ExistingContacts = 0;
    bAlreadyFiled = ReadLargeBodyDefense(Current, ExistingRimM, ExistingContacts);
    if (bAlreadyFiled)
    {
        return true;
    }
    auto* Updated = DuplicateObject<URiverlightAcademyRecord>(Current, &Owner);
    Updated->bLargeBodyDefenseCompleted = true;
    Updated->LargeBodyDefenseRimM = RimClearanceM;
    Updated->LargeBodyDefenseContacts = Contacts;
    return Save(*Updated, Slot);
}

FGuid RiverlightWaterfrontJournal::FindPlaygroundPair(UObject& Owner, const FString& MooringSlot, const FString& BeaconSlot)
{
    if (MooringSlot.Equals(BeaconSlot, ESearchCase::IgnoreCase))
    {
        return {};
    }
    const auto* Mooring = Load(Owner, MooringSlot);
    const auto* Beacon = Load(Owner, BeaconSlot);
    if (Mooring && Beacon)
    {
        for (const FGuid& Proof : Mooring->SharedPlaygroundProofs)
        {
            if (Proof.IsValid() && Beacon->SharedPlaygroundProofs.Contains(Proof))
            {
                return Proof;
            }
        }
    }
    return {};
}

bool RiverlightWaterfrontJournal::ReadWatchPair(UObject& Owner, const FString& First, const FString& Second,
    FGuid& Outing, FGuid& Session)
{
    if (First.Equals(Second, ESearchCase::IgnoreCase))
    {
        return false;
    }
    const auto* Mooring = Load(Owner, First);
    const auto* Beacon = Load(Owner, Second);
    if (!Mooring || !Beacon)
    {
        return false;
    }
    for (const auto& Proof : Mooring->SharedWatchProofs)
    {
        if ((!Outing.IsValid() || Outing == Proof.Key) && Proof.Key.IsValid() && Proof.Value.IsValid()
            && Beacon->SharedWatchProofs.FindRef(Proof.Key) == Proof.Value)
        {
            Outing = Proof.Key;
            Session = Proof.Value;
            return true;
        }
    }
    return false;
}

bool RiverlightWaterfrontJournal::RecordWatchPair(UObject& Owner, const FString& First, const FString& Second,
    const FGuid& Outing, const FGuid& Session)
{
    if (!Outing.IsValid() || !Session.IsValid() || First.Equals(Second, ESearchCase::IgnoreCase))
    {
        return false;
    }
    auto* Mooring = Load(Owner, First);
    auto* Beacon = Load(Owner, Second);
    if (!Mooring || !Beacon)
    {
        return false;
    }
    const FGuid* FirstSession = Mooring->SharedWatchProofs.Find(Outing);
    const FGuid* SecondSession = Beacon->SharedWatchProofs.Find(Outing);
    if ((FirstSession && *FirstSession != Session) || (SecondSession && *SecondSession != Session))
    {
        return false;
    }
    if (!FirstSession)
    {
        Mooring->SharedWatchProofs.Add(Outing, Session);
        if (!Save(*Mooring, First))
        {
            return false;
        }
    }
    if (!SecondSession)
    {
        Beacon->SharedWatchProofs.Add(Outing, Session);
        if (!Save(*Beacon, Second))
        {
            return false;
        }
    }
    FGuid ReadOuting = Outing;
    FGuid ReadSession;
    return ReadWatchPair(Owner, First, Second, ReadOuting, ReadSession) && ReadSession == Session;
}

namespace
{
    bool IsLunarProofValid(const FRiverlightSharedLunarProof& Proof)
    {
        return Proof.Session.IsValid() && FMath::IsNearlyEqual(Proof.PilotGravityMps2, 1.62, 0.001)
            && FMath::IsNearlyEqual(Proof.SystemsGravityMps2, 1.62, 0.001);
    }
}

bool RiverlightWaterfrontJournal::ReadLunarPair(UObject& Owner, const FString& First, const FString& Second,
    FGuid& Outing, FRiverlightSharedLunarProof& Proof)
{
    if (First.Equals(Second, ESearchCase::IgnoreCase))
    {
        return false;
    }
    const auto* Mooring = Load(Owner, First);
    const auto* Beacon = Load(Owner, Second);
    if (!Mooring || !Beacon)
    {
        return false;
    }
    for (const auto& Entry : Mooring->SharedLunarProofs)
    {
        const auto* Other = Beacon->SharedLunarProofs.Find(Entry.Key);
        if (Entry.Key.IsValid() && (!Outing.IsValid() || Outing == Entry.Key)
            && Other && Entry.Value == *Other && IsLunarProofValid(Entry.Value))
        {
            Outing = Entry.Key;
            Proof = Entry.Value;
            return true;
        }
    }
    return false;
}

bool RiverlightWaterfrontJournal::RecordLunarPair(UObject& Owner, const FString& First, const FString& Second,
    const FGuid& Outing, const FRiverlightSharedLunarProof& Proof)
{
    if (!Outing.IsValid() || !IsLunarProofValid(Proof) || First.Equals(Second, ESearchCase::IgnoreCase))
    {
        return false;
    }
    auto* Mooring = Load(Owner, First);
    auto* Beacon = Load(Owner, Second);
    if (!Mooring || !Beacon)
    {
        return false;
    }
    const auto* FirstProof = Mooring->SharedLunarProofs.Find(Outing);
    const auto* SecondProof = Beacon->SharedLunarProofs.Find(Outing);
    if ((FirstProof && !(*FirstProof == Proof)) || (SecondProof && !(*SecondProof == Proof)))
    {
        return false;
    }
    if (!FirstProof)
    {
        Mooring->SharedLunarProofs.Add(Outing, Proof);
        if (!Save(*Mooring, First))
        {
            return false;
        }
    }
    if (!SecondProof)
    {
        Beacon->SharedLunarProofs.Add(Outing, Proof);
        if (!Save(*Beacon, Second))
        {
            return false;
        }
    }
    FGuid ReadOuting = Outing;
    FRiverlightSharedLunarProof ReadProof;
    return ReadLunarPair(Owner, First, Second, ReadOuting, ReadProof) && ReadProof == Proof;
}

bool RiverlightWaterfrontJournal::RecordPlaygroundProof(UObject& Owner, const FString& Slot, const FGuid& Proof)
{
    auto* Journal = Load(Owner, Slot);
    if (!Journal || !Proof.IsValid())
    {
        return false;
    }
    if (Journal->SharedPlaygroundProofs.Contains(Proof))
    {
        return true;
    }
    Journal->SharedPlaygroundProofs.Add(Proof);
    return Save(*Journal, Slot);
}
