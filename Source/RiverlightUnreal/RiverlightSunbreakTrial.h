#pragma once

#include "CoreMinimal.h"
#include "Containers/StaticArray.h"

// Coordinates are centimeters relative to the Sunbreak seaside foundation.
struct FRiverlightSunbreakTrial
{
    enum class EPhase : uint8 { Idle, Staged, Running, Finished };
    enum class ERejection : uint8 { None, WrongWay, EarlyFinish };

    struct FGate
    {
        int32 TrackIndex;
        FVector Center;
        FVector Forward;
        FVector Right;
    };

    static constexpr int32 TrackPointCount = 120;
    static constexpr int32 StartIndex = 30;
    static constexpr int32 GateCount = 8;
    static constexpr double GateHalfWidth = 106.0;
    static constexpr double GateMinHeightAboveRoad = -18.0;
    static constexpr double GateMaxHeightAboveRoad = 145.0;
    inline static constexpr int32 GateIndices[GateCount] = {45, 60, 75, 90, 105, 0, 15, StartIndex};

    static FVector TrackPoint(int32 Index)
    {
        const int32 Wrapped = (Index % TrackPointCount + TrackPointCount) % TrackPointCount;
        return FoundationPoints()[Wrapped];
    }

    static FGate GateAt(int32 TrackIndex)
    {
        const int32 Wrapped = (TrackIndex % TrackPointCount + TrackPointCount) % TrackPointCount;
        const FVector Center = TrackPoint(Wrapped);
        const FVector Forward = (TrackPoint(Wrapped + 1) - TrackPoint(Wrapped - 1)).GetSafeNormal2D();
        return {Wrapped, Center, Forward, FVector(-Forward.Y, Forward.X, 0.0)};
    }

    bool Stage()
    {
        if (Phase == EPhase::Staged)
        {
            return false;
        }
        Leave();
        Phase = EPhase::Staged;
        return true;
    }

    void Leave()
    {
        Phase = EPhase::Idle;
        LastRejection = ERejection::None;
        PassedGateCount = 0;
        ElapsedSeconds = 0.0;
        bNewBest = false;
        bSkipNextSweep = false;
    }

    EPhase GetPhase() const { return Phase; }
    ERejection GetLastRejection() const { return LastRejection; }
    int32 GetPassedGateCount() const { return PassedGateCount; }
    double GetElapsedSeconds() const { return ElapsedSeconds; }
    double GetBestSeconds() const { return BestSeconds; }
    bool HasBestTime() const { return BestSeconds > 0.0; }
    bool IsNewBest() const { return bNewBest; }

    FGate ExpectedGate() const
    {
        const int32 Gate = Phase == EPhase::Running ? PassedGateCount : GateCount - 1;
        return CourseGates()[Gate];
    }

    FTransform ResetPose(double HeightAboveRoad = 55.0) const
    {
        const bool bStarted = Phase == EPhase::Running || Phase == EPhase::Finished;
        const int32 LastGate = PassedGateCount > 0 ? GateIndices[PassedGateCount - 1] : StartIndex;
        const FGate Road = GateAt(LastGate + (bStarted ? 2 : -2));
        return FTransform(Road.Forward.Rotation(), Road.Center + FVector(0.0, 0.0, HeightAboveRoad));
    }

    // Call when teleporting to ResetPose, or when another system discontinuously moves the pawn.
    void DiscardNextSweep()
    {
        bSkipNextSweep = true;
        LastRejection = ERejection::None;
    }

    void Update(const FVector& From, const FVector& To, double DeltaSeconds)
    {
        if (Phase == EPhase::Idle || Phase == EPhase::Finished
            || !FMath::IsFinite(DeltaSeconds) || DeltaSeconds <= 0.0)
        {
            return;
        }

        const bool bDiscard = bSkipNextSweep;
        bSkipNextSweep = false;
        TArray<FCrossing, TInlineAllocator<GateCount>> Crossings;
        if (!bDiscard && !From.ContainsNaN() && !To.ContainsNaN())
        {
            for (int32 Index = 0; Index < GateCount; ++Index)
            {
                FCrossing Crossing;
                if (FindCrossing(CourseGates()[Index], From, To, Crossing))
                {
                    Crossing.Gate = Index;
                    Crossings.Add(Crossing);
                }
            }
            Crossings.Sort([](const FCrossing& A, const FCrossing& B)
            {
                return A.Fraction < B.Fraction;
            });
        }

        double RunningFrom = 0.0;
        constexpr int32 FinishGate = GateCount - 1;
        for (const FCrossing& Crossing : Crossings)
        {
            const bool bFinishGate = Crossing.Gate == FinishGate;
            if (Phase == EPhase::Staged)
            {
                if (bFinishGate && Crossing.bForward)
                {
                    Phase = EPhase::Running;
                    LastRejection = ERejection::None;
                    RunningFrom = Crossing.Fraction;
                }
                else if (bFinishGate)
                {
                    LastRejection = ERejection::WrongWay;
                }
                continue;
            }

            const bool bExpected = Crossing.Gate == PassedGateCount;
            if (!Crossing.bForward && (bExpected || bFinishGate))
            {
                LastRejection = ERejection::WrongWay;
                continue;
            }
            if (!bExpected)
            {
                if (bFinishGate)
                {
                    LastRejection = ERejection::EarlyFinish;
                }
                continue;
            }

            LastRejection = ERejection::None;
            ++PassedGateCount;
            if (PassedGateCount == GateCount)
            {
                Phase = EPhase::Finished;
                ElapsedSeconds += DeltaSeconds * (Crossing.Fraction - RunningFrom);
                bNewBest = !HasBestTime() || ElapsedSeconds < BestSeconds;
                if (bNewBest)
                {
                    BestSeconds = ElapsedSeconds;
                }
                return;
            }
        }

        if (Phase == EPhase::Running)
        {
            ElapsedSeconds += DeltaSeconds * (1.0 - RunningFrom);
        }
    }

private:
    struct FCrossing
    {
        int32 Gate = INDEX_NONE;
        double Fraction = 0.0;
        bool bForward = false;
    };

    static const TStaticArray<FVector, TrackPointCount>& FoundationPoints()
    {
        // Match Tools/NeonSiegeStudy/preview_real_world_seaside.py: track_loop().
        static const TStaticArray<FVector, TrackPointCount> Points = []
        {
            TStaticArray<FVector, TrackPointCount> Result;
            for (int32 Index = 0; Index < TrackPointCount; ++Index)
            {
                const double Angle = Index * UE_DOUBLE_TWO_PI / TrackPointCount;
                Result[Index] = FVector(1110.0 + 1280.0 * FMath::Cos(Angle) + 145.0 * FMath::Sin(2.0 * Angle),
                    1170.0 + 730.0 * FMath::Sin(Angle) * (.87 + .21 * FMath::Cos(Angle - .2)), 7.0);
            }
            return Result;
        }();
        return Points;
    }

    static const TStaticArray<FGate, GateCount>& CourseGates()
    {
        static const TStaticArray<FGate, GateCount> Gates = []
        {
            TStaticArray<FGate, GateCount> Result;
            for (int32 Index = 0; Index < GateCount; ++Index)
            {
                Result[Index] = GateAt(GateIndices[Index]);
            }
            return Result;
        }();
        return Gates;
    }

    static bool FindCrossing(const FGate& Gate, const FVector& From, const FVector& To, FCrossing& Out)
    {
        const double Before = FVector::DotProduct(From - Gate.Center, Gate.Forward);
        const double After = FVector::DotProduct(To - Gate.Center, Gate.Forward);
        const bool bForward = Before < 0.0 && After >= 0.0;
        const bool bReverse = Before > 0.0 && After <= 0.0;
        if (!bForward && !bReverse)
        {
            return false;
        }
        const double Fraction = Before / (Before - After);
        const FVector Offset = FMath::Lerp(From, To, Fraction) - Gate.Center;
        if (FMath::Abs(FVector::DotProduct(Offset, Gate.Right)) > GateHalfWidth
            || Offset.Z < GateMinHeightAboveRoad || Offset.Z > GateMaxHeightAboveRoad)
        {
            return false;
        }
        Out.Fraction = Fraction;
        Out.bForward = bForward;
        return true;
    }

    EPhase Phase = EPhase::Idle;
    ERejection LastRejection = ERejection::None;
    int32 PassedGateCount = 0;
    double ElapsedSeconds = 0.0;
    double BestSeconds = 0.0;
    bool bNewBest = false;
    bool bSkipNextSweep = false;
};
