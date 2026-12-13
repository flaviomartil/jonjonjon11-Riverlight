#include "RiverlightFieldCampStore.h"

#include "Containers/StringConv.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "GenericPlatform/GenericPlatformFile.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RiverlightSharedEarthLesson.h"
#include "RiverlightWaterfrontJournal.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#else
#include <cstdio>
#endif

namespace
{
    constexpr int32 SchemaVersion = 1;
    constexpr int64 MaxFileBytes = 8192;
    constexpr int32 MaxSequence = 1000000;
    constexpr double MaxCoordinateCm = 500000.0;

    FString ValidatedProfile(const FString& Profile)
    {
        const FString Name = Profile.IsEmpty() ? TEXT("Default") : Profile;
        if (RiverlightWaterfrontJournal::SlotName(Name, 0).IsEmpty())
        {
            return {};
        }

        // Journals prepend a prefix to their filenames. Camp filenames use the profile directly.
        const FString Folded = Name.ToUpper();
        const bool bPortDevice = Folded.Len() == 4 && (Folded.StartsWith(TEXT("COM")) || Folded.StartsWith(TEXT("LPT")))
            && Folded[3] >= TEXT('0') && Folded[3] <= TEXT('9');
        if (bPortDevice || Folded == TEXT("CON") || Folded == TEXT("PRN") || Folded == TEXT("AUX") || Folded == TEXT("NUL"))
        {
            return {};
        }
        return Name;
    }

    FString PathForName(const FString& Name)
    {
        return FPaths::ProjectSavedDir() / TEXT("FieldCamps") / (Name + TEXT(".json"));
    }

    bool ValidPosition(const FVector& Position)
    {
        return FMath::IsFinite(Position.X) && FMath::IsFinite(Position.Y) && FMath::IsFinite(Position.Z)
            && Position.GetAbsMax() <= MaxCoordinateCm;
    }

    bool ReadContents(IPlatformFile& Files, const FString& Path, FString& Contents, FString& Error)
    {
        TUniquePtr<IFileHandle> File(Files.OpenRead(*Path));
        if (!File)
        {
            Error = Files.FileExists(*Path) || Files.DirectoryExists(*Path) ? TEXT("read_failed") : TEXT("missing");
            return false;
        }
        const int64 Size = File->Size();
        if (Size <= 0 || Size > MaxFileBytes)
        {
            Error = TEXT("invalid_size");
            return false;
        }
        TArray<uint8> Bytes;
        Bytes.SetNumUninitialized(static_cast<int32>(Size));
        if (!File->Read(Bytes.GetData(), Size))
        {
            Error = TEXT("read_failed");
            return false;
        }
        FFileHelper::BufferToString(Contents, Bytes.GetData(), Bytes.Num());
        return true;
    }

    bool ReadNumber(const FJsonObject& Fields, const TCHAR* Key, double& Out)
    {
        const TSharedPtr<FJsonValue> Field = Fields.TryGetField(Key);
        return Field && Field->Type == EJson::Number && Field->TryGetNumber(Out) && FMath::IsFinite(Out);
    }

    bool ReadInteger(const FJsonObject& Fields, const TCHAR* Key, int32 Min, int32 Max, int32& Out)
    {
        double Number;
        if (!ReadNumber(Fields, Key, Number) || Number < Min || Number > Max || FMath::FloorToDouble(Number) != Number)
        {
            return false;
        }
        Out = static_cast<int32>(Number);
        return true;
    }

    bool ReadSeat(const TSharedPtr<FJsonValue>& Value, int32 Index, FRiverlightFieldCampSeat& Out)
    {
        const TSharedPtr<FJsonObject>* Seat;
        int32 SeatIndex;
        int32 Observations;
        FVector Position;
        double Yaw;
        if (!Value || !Value->TryGetObject(Seat) || !Seat->IsValid()
            || !ReadInteger(**Seat, TEXT("seat"), Index, Index, SeatIndex)
            || !ReadNumber(**Seat, TEXT("x_cm"), Position.X) || !ReadNumber(**Seat, TEXT("y_cm"), Position.Y)
            || !ReadNumber(**Seat, TEXT("z_cm"), Position.Z) || !ValidPosition(Position)
            || !ReadNumber(**Seat, TEXT("yaw_deg"), Yaw) || FMath::Abs(Yaw) > 180.0
            || !(*Seat)->HasTypedField<EJson::Boolean>(TEXT("briefed")) || !(*Seat)->TryGetBoolField(TEXT("briefed"), Out.bBriefed)
            || !ReadInteger(**Seat, TEXT("observations"), 0, 3, Observations))
        {
            return false;
        }
        Out.GroundedPose = FTransform(FRotator(0.0, Yaw, 0.0), Position);
        Out.Observations = static_cast<uint8>(Observations);
        return true;
    }

    bool Decode(const FString& Text, const FString& Name, FRiverlightFieldCamp& Camp, FString& Error)
    {
        TSharedPtr<FJsonObject> Root;
        if (!FJsonSerializer::Deserialize(TJsonReaderFactory<TCHAR>::Create(Text), Root) || !Root)
        {
            Error = TEXT("invalid_json");
            return false;
        }
        int32 Version;
        FString Profile;
        FString Region;
        FString CampId;
        const TArray<TSharedPtr<FJsonValue>>* Seats;
        if (!ReadInteger(*Root, TEXT("schema_version"), SchemaVersion, SchemaVersion, Version)
            || !Root->HasTypedField<EJson::String>(TEXT("region"))
            || !Root->TryGetStringField(TEXT("region"), Region) || Region != TEXT("deck"))
        {
            Error = TEXT("invalid_schema_or_region");
            return false;
        }
        if (!Root->HasTypedField<EJson::String>(TEXT("profile"))
            || !Root->TryGetStringField(TEXT("profile"), Profile) || !Profile.Equals(Name, ESearchCase::CaseSensitive))
        {
            Error = TEXT("profile_mismatch");
            return false;
        }
        if (!Root->HasTypedField<EJson::String>(TEXT("camp")) || !Root->TryGetStringField(TEXT("camp"), CampId)
            || !FGuid::ParseExact(CampId, EGuidFormats::Digits, Camp.Camp)
            || !Camp.Camp.IsValid() || !ReadInteger(*Root, TEXT("leg"), 1, MaxSequence, Camp.Leg)
            || !ReadInteger(*Root, TEXT("sample_index"), 0, RiverlightSharedEarthLesson::SampleCount - 1, Camp.SampleIndex)
            || !ReadInteger(*Root, TEXT("sample_revision"), 0, MaxSequence, Camp.SampleRevision)
            || !Root->TryGetArrayField(TEXT("seats"), Seats) || Seats->Num() != UE_ARRAY_COUNT(Camp.Seats))
        {
            Error = TEXT("invalid_camp");
            return false;
        }
        for (int32 Seat = 0; Seat < Seats->Num(); ++Seat)
        {
            if (!ReadSeat((*Seats)[Seat], Seat, Camp.Seats[Seat]))
            {
                Error = TEXT("invalid_seat");
                return false;
            }
        }
        return true;
    }

    bool Encode(const FRiverlightFieldCamp& Camp, const FString& Name, FString& Contents)
    {
        if (!Camp.Camp.IsValid() || Camp.Leg < 1 || Camp.Leg > MaxSequence
            || Camp.SampleIndex < 0 || Camp.SampleIndex >= RiverlightSharedEarthLesson::SampleCount
            || Camp.SampleRevision < 0 || Camp.SampleRevision > MaxSequence)
        {
            return false;
        }

        const auto Root = MakeShared<FJsonObject>();
        Root->SetNumberField(TEXT("schema_version"), SchemaVersion);
        Root->SetStringField(TEXT("profile"), Name);
        Root->SetStringField(TEXT("region"), TEXT("deck"));
        Root->SetStringField(TEXT("camp"), Camp.Camp.ToString(EGuidFormats::Digits));
        Root->SetNumberField(TEXT("leg"), Camp.Leg);
        Root->SetNumberField(TEXT("sample_index"), Camp.SampleIndex);
        Root->SetNumberField(TEXT("sample_revision"), Camp.SampleRevision);
        TArray<TSharedPtr<FJsonValue>> Seats;
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Camp.Seats); ++Index)
        {
            const FRiverlightFieldCampSeat& Entry = Camp.Seats[Index];
            const FVector Position = Entry.GroundedPose.GetLocation();
            if (!Entry.GroundedPose.IsValid() || !ValidPosition(Position) || Entry.Observations > 3)
            {
                return false;
            }
            const auto Seat = MakeShared<FJsonObject>();
            Seat->SetNumberField(TEXT("seat"), Index);
            Seat->SetNumberField(TEXT("x_cm"), Position.X);
            Seat->SetNumberField(TEXT("y_cm"), Position.Y);
            Seat->SetNumberField(TEXT("z_cm"), Position.Z);
            Seat->SetNumberField(TEXT("yaw_deg"), FRotator::NormalizeAxis(Entry.GroundedPose.Rotator().Yaw));
            Seat->SetBoolField(TEXT("briefed"), Entry.bBriefed);
            Seat->SetNumberField(TEXT("observations"), Entry.Observations);
            Seats.Add(MakeShared<FJsonValueObject>(Seat));
        }
        Root->SetArrayField(TEXT("seats"), MoveTemp(Seats));
        return FJsonSerializer::Serialize(Root, TJsonWriterFactory<TCHAR>::Create(&Contents));
    }
}

FString RiverlightFieldCampStore::FilePath(const FString& Profile)
{
    const FString Name = ValidatedProfile(Profile);
    return Name.IsEmpty() ? FString() : PathForName(Name);
}

bool RiverlightFieldCampStore::Read(const FString& Profile, FRiverlightFieldCamp& Out, FString& Error)
{
    Error.Reset();
    const FString Name = ValidatedProfile(Profile);
    if (Name.IsEmpty())
    {
        Error = TEXT("invalid_profile");
        return false;
    }
    IPlatformFile& Files = FPlatformFileManager::Get().GetPlatformFile();
    FString Contents;
    FRiverlightFieldCamp Loaded;
    if (!ReadContents(Files, PathForName(Name), Contents, Error) || !Decode(Contents, Name, Loaded, Error))
    {
        return false;
    }
    Out = MoveTemp(Loaded);
    return true;
}

bool RiverlightFieldCampStore::Write(const FString& Profile, const FRiverlightFieldCamp& Camp, FString& Error)
{
    Error.Reset();
    const FString Name = ValidatedProfile(Profile);
    if (Name.IsEmpty())
    {
        Error = TEXT("invalid_profile");
        return false;
    }
    FString Contents;
    if (!Encode(Camp, Name, Contents))
    {
        Error = TEXT("invalid_camp");
        return false;
    }
    IPlatformFile& Files = FPlatformFileManager::Get().GetPlatformFile();
    const FString Destination = PathForName(Name);
    const FString Directory = FPaths::GetPath(Destination);
    if (!Files.CreateDirectoryTree(*Directory))
    {
        Error = TEXT("directory_unavailable");
        return false;
    }

    const FString Staging = Directory / (Name + TEXT(".") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".tmp"));
    const FTCHARToUTF8 Utf8(*Contents);
    TUniquePtr<IFileHandle> File(Files.OpenWrite(*Staging));
    const bool bWritten = File && File->Write(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length()) && File->Flush(true);
    File.Reset();

    FString Staged;
    if (!bWritten || !ReadContents(Files, Staging, Staged, Error) || !Staged.Equals(Contents, ESearchCase::CaseSensitive))
    {
        Files.DeleteFile(*Staging);
        Error = TEXT("stage_verification_failed");
        return false;
    }

    // Publish in place only after the staged file has been flushed and read back.
    const FString SourcePath = Files.ConvertToAbsolutePathForExternalAppForWrite(*Staging);
    const FString DestinationPath = Files.ConvertToAbsolutePathForExternalAppForWrite(*Destination);
#if PLATFORM_WINDOWS
    const bool bCommitted = ::MoveFileExW(*SourcePath, *DestinationPath, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    const bool bCommitted = std::rename(TCHAR_TO_UTF8(*SourcePath), TCHAR_TO_UTF8(*DestinationPath)) == 0;
#endif
    if (!bCommitted)
    {
        Files.DeleteFile(*Staging);
        Error = TEXT("commit_failed");
    }
    return bCommitted;
}
