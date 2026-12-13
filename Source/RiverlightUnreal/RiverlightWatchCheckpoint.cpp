#include "RiverlightWatchCheckpoint.h"

#include "RiverlightWatchState.h"
#include "Containers/StringConv.h"
#include "GenericPlatform/GenericPlatformFile.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace
{
    constexpr int64 MaximumFileBytes = 4096;
    const TCHAR* CheckpointMagic = TEXT("RIVERLIGHT_COASTAL_WATCH");

    FString StorageDirectory()
    {
        return FPaths::ProjectSavedDir() / TEXT("WatchCheckpoints");
    }

    FString FilePath(const FString& Slot)
    {
        return StorageDirectory() / (Slot + TEXT(".checkpoint"));
    }

    bool IsOperator(const FString& Callsign)
    {
        return Callsign == TEXT("Lark") || Callsign == TEXT("Tern");
    }

    bool IsValidCheckpoint(const FRiverlightWatchCheckpoint& Data)
    {
        const bool bDiverted = Data.Outcome == ERiverlightWatchPhase::Diverted;
        if ((!bDiverted && Data.Outcome != ERiverlightWatchPhase::Failed)
            || Data.Round != 1 || Data.Sequence < 2 || Data.Sequence > 1000000
            || (bDiverted && (Data.Sequence < 4 || Data.Sequence % 2 != 0))
            || (!Data.Surveyor.IsEmpty() && !IsOperator(Data.Surveyor)))
        {
            return false;
        }
        if (Data.Interceptor.IsEmpty())
        {
            return !bDiverted && Data.Intercept.IsZero() && Data.InterceptModelSeconds == 0.0;
        }
        return IsOperator(Data.Interceptor) && IsOperator(Data.Surveyor)
            && !Data.Interceptor.Equals(Data.Surveyor, ESearchCase::IgnoreCase)
            && FMath::IsFinite(Data.Intercept.X) && FMath::IsFinite(Data.Intercept.Y) && FMath::IsFinite(Data.Intercept.Z)
            && FMath::IsFinite(Data.InterceptModelSeconds) && Data.InterceptModelSeconds > 0.0
            && Data.InterceptModelSeconds <= 86400.0 && Data.Intercept.GetAbsMax() <= 10000000.0;
    }

    FString Encode(const FRiverlightWatchCheckpoint& Data)
    {
        const FString Body = FString::Printf(
            TEXT("%s\nschema=%d\nround=%d\nsequence=%d\noutcome=%s\nsurveyor=%s\ninterceptor=%s\nintercept_x_cm=%.9f\nintercept_y_cm=%.9f\nintercept_z_cm=%.9f\nintercept_model_s=%.9f\n"),
            CheckpointMagic, RiverlightWatchCheckpoint::SchemaVersion, Data.Round, Data.Sequence,
            Data.Outcome == ERiverlightWatchPhase::Diverted ? TEXT("diverted") : TEXT("failed"),
            *Data.Surveyor, *Data.Interceptor, Data.Intercept.X, Data.Intercept.Y, Data.Intercept.Z, Data.InterceptModelSeconds);
        // The versioned text and checksum cover every persisted fact, including empty roles for an impact.
        return Body + FString::Printf(TEXT("crc32=%08X\n"), FCrc::StrCrc32(*Body));
    }

    bool Decode(const FString& Text, FRiverlightWatchCheckpoint& Output)
    {
        const int32 CrcRow = Text.Find(TEXT("\ncrc32="), ESearchCase::CaseSensitive, ESearchDir::FromEnd);
        if (CrcRow == INDEX_NONE)
        {
            return false;
        }
        const FString Body = Text.Left(CrcRow + 1);
        if (Text.Mid(CrcRow + 1) != FString::Printf(TEXT("crc32=%08X\n"), FCrc::StrCrc32(*Body)))
        {
            return false;
        }

        TArray<FString> Rows;
        Body.ParseIntoArrayLines(Rows, true);
        const TCHAR* Keys[] = {TEXT("schema"), TEXT("round"), TEXT("sequence"), TEXT("outcome"), TEXT("surveyor"),
            TEXT("interceptor"), TEXT("intercept_x_cm"), TEXT("intercept_y_cm"), TEXT("intercept_z_cm"), TEXT("intercept_model_s")};
        FString Values[UE_ARRAY_COUNT(Keys)];
        if (Rows.Num() != UE_ARRAY_COUNT(Keys) + 1 || Rows[0] != CheckpointMagic)
        {
            return false;
        }
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Keys); ++Index)
        {
            const FString Prefix = FString(Keys[Index]) + TEXT("=");
            if (!Rows[Index + 1].StartsWith(Prefix, ESearchCase::CaseSensitive))
            {
                return false;
            }
            Values[Index] = Rows[Index + 1].Mid(Prefix.Len());
        }

        FRiverlightWatchCheckpoint Data;
        if (Values[0] != LexToString(RiverlightWatchCheckpoint::SchemaVersion)
            || !LexTryParseString(Data.Round, *Values[1]) || !LexTryParseString(Data.Sequence, *Values[2])
            || !LexTryParseString(Data.Intercept.X, *Values[6]) || !LexTryParseString(Data.Intercept.Y, *Values[7])
            || !LexTryParseString(Data.Intercept.Z, *Values[8]) || !LexTryParseString(Data.InterceptModelSeconds, *Values[9]))
        {
            return false;
        }
        Data.Outcome = Values[3] == TEXT("diverted") ? ERiverlightWatchPhase::Diverted
            : (Values[3] == TEXT("failed") ? ERiverlightWatchPhase::Failed : ERiverlightWatchPhase::Waiting);
        Data.Surveyor = MoveTemp(Values[4]);
        Data.Interceptor = MoveTemp(Values[5]);
        if (!IsValidCheckpoint(Data) || !Text.Equals(Encode(Data), ESearchCase::CaseSensitive))
        {
            return false;
        }
        Output = MoveTemp(Data);
        return true;
    }
}

bool RiverlightWatchCheckpoint::ResolveSlot(FString& Slot)
{
    const TCHAR* CommandLine = FCommandLine::Get();
    if (!FParse::Value(CommandLine, TEXT("RiverlightWatchSlot="), Slot))
    {
        if (FParse::Param(CommandLine, TEXT("RiverlightWatchSlot")) || FCString::Stristr(CommandLine, TEXT("RiverlightWatchSlot=")))
        {
            return false;
        }
        Slot = TEXT("Default");
    }
    if (Slot.IsEmpty() || Slot.Len() > 48)
    {
        return false;
    }
    for (TCHAR Character : Slot)
    {
        const bool bAsciiLetter = (Character >= TEXT('A') && Character <= TEXT('Z'))
            || (Character >= TEXT('a') && Character <= TEXT('z'));
        const bool bAsciiDigit = Character >= TEXT('0') && Character <= TEXT('9');
        if (!bAsciiLetter && !bAsciiDigit && Character != TEXT('-') && Character != TEXT('_'))
        {
            return false;
        }
    }
    const FString Folded = Slot.ToUpper();
    if (Folded == TEXT("CON") || Folded == TEXT("PRN") || Folded == TEXT("AUX") || Folded == TEXT("NUL"))
    {
        return false;
    }
    const bool bPortDevice = Folded.Len() == 4 && (Folded.StartsWith(TEXT("COM")) || Folded.StartsWith(TEXT("LPT")))
        && Folded[3] >= TEXT('0') && Folded[3] <= TEXT('9');
    return !bPortDevice;
}

RiverlightWatchCheckpoint::ELoadResult RiverlightWatchCheckpoint::Load(
    const FString& Slot, FRiverlightWatchCheckpoint& Checkpoint, FString& Failure)
{
    IPlatformFile& Files = FPlatformFileManager::Get().GetPlatformFile();
    const FString Path = FilePath(Slot);
    const int64 Size = Files.FileSize(*Path);
    if (Size < 0 && !Files.FileExists(*Path) && !Files.DirectoryExists(*Path))
    {
        return ELoadResult::Missing;
    }
    if (Size <= 0 || Size > MaximumFileBytes)
    {
        Failure = TEXT("invalid_size");
        return ELoadResult::Invalid;
    }
    FString Contents;
    if (!FFileHelper::LoadFileToString(Contents, *Path))
    {
        Failure = TEXT("read_failed");
        return ELoadResult::Invalid;
    }
    if (!Decode(Contents, Checkpoint))
    {
        Failure = TEXT("invalid_schema_or_checksum");
        return ELoadResult::Invalid;
    }
    return ELoadResult::Restored;
}

bool RiverlightWatchCheckpoint::SaveNew(const FString& Slot, const FRiverlightWatchCheckpoint& Checkpoint, FString& Failure)
{
    if (!IsValidCheckpoint(Checkpoint))
    {
        Failure = TEXT("invalid_outcome");
        return false;
    }
    IPlatformFile& Files = FPlatformFileManager::Get().GetPlatformFile();
    const FString Directory = StorageDirectory();
    const FString Destination = FilePath(Slot);
    if (Files.FileExists(*Destination) || Files.DirectoryExists(*Destination))
    {
        Failure = TEXT("slot_exists");
        return false;
    }
    if (!Files.CreateDirectoryTree(*Directory))
    {
        Failure = TEXT("directory_unavailable");
        return false;
    }
    const FString Staging = Directory / (Slot + TEXT(".") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".tmp"));
    const FString Contents = Encode(Checkpoint);
    const FTCHARToUTF8 Utf8(*Contents);
    TUniquePtr<IFileHandle> Handle(Files.OpenWrite(*Staging));
    if (!Handle)
    {
        Failure = TEXT("stage_open_failed");
        return false;
    }
    const bool bWritten = Handle->Write(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length()) && Handle->Flush(true);
    Handle.Reset();
    FString Staged;
    if (!bWritten || !FFileHelper::LoadFileToString(Staged, *Staging) || !Staged.Equals(Contents, ESearchCase::CaseSensitive))
    {
        Files.DeleteFile(*Staging);
        Failure = TEXT("stage_verification_failed");
        return false;
    }

    // A same-directory Windows move publishes the whole file and fails if another host already committed this slot.
    if (!Files.MoveFile(*Destination, *Staging))
    {
        Files.DeleteFile(*Staging);
        Failure = TEXT("commit_failed_or_slot_exists");
        return false;
    }
    return true;
}
