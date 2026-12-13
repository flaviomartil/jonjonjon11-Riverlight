#include "RiverlightJacketCloth.h"

#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightJacketCloth, Log, All);

namespace
{
constexpr double StepSeconds = 1.0 / 120.0;
constexpr int32 MaxStepsPerFrame = 8;
constexpr int32 ConstraintPasses = 5;
constexpr double MaxSpeedCmS = 260.0;
constexpr double MaxOutwardCm = 8.0;
constexpr double TeleportDistanceCm = 100.0;
constexpr double TeleportTurnRadians = 1.23;
constexpr double TraceIntervalSeconds = 0.15;
constexpr double LiningThicknessCm = 0.16;
constexpr double TornLiningWidthCm = 1.05;
constexpr int32 ClothSection = 0;
constexpr int32 LiningSection = 1;

bool IsTearOpening(int32 Row, int32 Column, bool bSecondTriangle)
{
    // Two rising diagonal bites cut a notch between the center and right hem.
    if (Row == 4)
    {
        return Column == 3 || Column == 4 || (Column == 2 && bSecondTriangle)
            || (Column == 5 && !bSecondTriangle);
    }
    return Row == 3 && ((Column == 3 && bSecondTriangle) || (Column == 4 && !bSecondTriangle));
}

FVector FacingNormal(const FVector& A, const FVector& B, const FVector& C)
{
    return FVector::CrossProduct(C - A, B - A);
}
}

URiverlightJacketCloth::URiverlightJacketCloth(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    SetMobility(EComponentMobility::Movable);
    SetCollisionProfileName(TEXT("NoCollision"));
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetGenerateOverlapEvents(false);
    SetCanEverAffectNavigation(false);
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = true;
    PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void URiverlightJacketCloth::Configure(const FVector& TopLeft, const FVector& TopRight, const FVector& Down,
    const FVector& Outward, float LengthCm, UMaterialInterface& Cloth, UMaterialInterface& Lining, float WaistCurveCm, bool bRefit)
{
    WidthAxis = (TopRight - TopLeft).GetSafeNormal();
    DownAxis = (Down - WidthAxis * FVector::DotProduct(Down, WidthAxis)).GetSafeNormal();
    const FVector SurfaceNormal = FVector::CrossProduct(WidthAxis, DownAxis).GetSafeNormal();
    const double OutwardFacing = FVector::DotProduct(SurfaceNormal, Outward.GetSafeNormal());
    const double WidthCm = FVector::Distance(TopLeft, TopRight);
    bConfigured = !TopLeft.ContainsNaN() && !TopRight.ContainsNaN() && !Down.ContainsNaN()
        && !Outward.ContainsNaN() && FMath::IsFinite(LengthCm) && WidthCm >= 1.0 && LengthCm >= 1.0f
        && FMath::Abs(OutwardFacing) >= 0.15;
    if (!bConfigured)
    {
        ClearAllMeshSections();
        SetComponentTickEnabled(false);
        LogState(TEXT("unavailable"), TEXT("reason=invalid_panel_axes"));
        return;
    }

    OutwardAxis = SurfaceNormal * FMath::Sign(OutwardFacing);
    bSimulate = !FParse::Param(FCommandLine::Get(), TEXT("RiverlightFixedJacket"));
    bTrace = FParse::Param(FCommandLine::Get(), TEXT("RiverlightClothTrace"));
    bTorn = false;
    Rest.Reset(NodeCount);
    FrontUV.Reset(NodeCount);
    for (int32 Row = 0; Row < Rows; ++Row)
    {
        const double V = static_cast<double>(Row) / (Rows - 1);
        for (int32 Column = 0; Column < Columns; ++Column)
        {
            const double U = static_cast<double>(Column) / (Columns - 1);
            const double Drape = 4.0 * U * (1.0 - U) * WaistCurveCm * (1.0 - 0.55 * V)
                + V * (0.54 + 0.65 * FMath::Sin(U * 2.0 * UE_PI));
            const double HemWaver = V * V * (0.42 * FMath::Sin((U + 0.07) * 2.0 * UE_PI));
            Rest.Add(FMath::Lerp(TopLeft, TopRight, U) + DownAxis * (V * LengthCm + HemWaver) + OutwardAxis * Drape);
            FrontUV.Emplace(U, V);
        }
    }

    SetMaterial(ClothSection, &Cloth);
    SetMaterial(LiningSection, &Lining);
    if (auto* Parent = GetAttachParent())
    {
        AddTickPrerequisiteComponent(Parent);
    }
    PrimaryComponentTick.bStartWithTickEnabled = bSimulate;
    SetComponentTickEnabled(bSimulate);
    ResetNodes();
    MakeTopology();
    WriteMesh(true);
    LogState(bRefit ? TEXT("fit") : TEXT("ready"), FString::Printf(
        TEXT("simulation=%d width_cm=%.2f length_cm=%.2f vertices=%d surface_triangles=%d cloth_section=%d lining_section=%d max_outward_bound_cm=%.2f"),
        bSimulate, WidthCm, static_cast<double>(LengthCm), NodeCount, FrontTriangles.Num() / 3,
        ClothSection, LiningSection, MaxOutwardCm));
}

void URiverlightJacketCloth::ResetNodes()
{
    Positions = Rest;
    Previous = Rest;
    LastFrame = GetComponentTransform();
    TimePending = 0.0;
    TracePending = 0.0;
    PeakHemCm = 0.0;
    SimulatedSteps = 0;
}

void URiverlightJacketCloth::MakeTopology()
{
    FrontTriangles.Reset();
    BackTriangles.Reset();
    TornEdges.Reset();
    Constraints.Reset();
    ActiveNodes.Init(false, NodeCount);
    TArray<FEdge> Edges;
    TMap<int32, int32> EdgeByPair;

    const auto UseEdge = [&](int32 A, int32 B, int32 Interior)
    {
        const int32 Key = FMath::Min(A, B) * NodeCount + FMath::Max(A, B);
        if (const int32* Index = EdgeByPair.Find(Key))
        {
            ++Edges[*Index].Count;
        }
        else
        {
            EdgeByPair.Add(Key, Edges.Num());
            Edges.Add({A, B, Interior});
        }
    };
    const auto AddTriangle = [&](int32 A, int32 B, int32 C)
    {
        if (FVector::DotProduct(FacingNormal(Rest[A], Rest[B], Rest[C]), OutwardAxis) < 0)
        {
            Swap(B, C);
        }
        ActiveNodes[A] = true;
        ActiveNodes[B] = true;
        ActiveNodes[C] = true;
        FrontTriangles.Append({A, B, C});
        BackTriangles.Append({A, C, B});
        UseEdge(A, B, C);
        UseEdge(B, C, A);
        UseEdge(C, A, B);
    };

    for (int32 Row = 0; Row + 1 < Rows; ++Row)
    {
        for (int32 Column = 0; Column + 1 < Columns; ++Column)
        {
            const int32 A = Row * Columns + Column;
            if (!bTorn || !IsTearOpening(Row, Column, false))
            {
                AddTriangle(A, A + 1, A + Columns);
            }
            if (!bTorn || !IsTearOpening(Row, Column, true))
            {
                AddTriangle(A + 1, A + Columns + 1, A + Columns);
            }
        }
    }

    BackUV = FrontUV;
    for (const FEdge& Edge : Edges)
    {
        if (bSimulate && (Edge.A >= Columns || Edge.B >= Columns))
        {
            Constraints.Add({Edge.A, Edge.B, FVector::Distance(Rest[Edge.A], Rest[Edge.B])});
        }

        const int32 RowA = Edge.A / Columns;
        const int32 RowB = Edge.B / Columns;
        const int32 ColA = Edge.A % Columns;
        const int32 ColB = Edge.B % Columns;
        const bool bPanelPerimeter = (RowA == RowB && (RowA == 0 || RowA == Rows - 1))
            || (ColA == ColB && (ColA == 0 || ColA == Columns - 1));
        if (bTorn && Edge.Count == 1 && !bPanelPerimeter)
        {
            const int32 Rim = NodeCount + 4 * TornEdges.Num();
            TornEdges.Add(Edge);
            BackTriangles.Append({Rim, Rim + 1, Rim + 2, Rim + 1, Rim + 3, Rim + 2});
            BackUV.Append({FrontUV[Edge.A], FrontUV[Edge.B], FrontUV[Edge.A], FrontUV[Edge.B]});
        }
    }
}

void URiverlightJacketCloth::ApplyHeavyContact(const FVector& WorldPoint)
{
    if (!bConfigured || bTorn || WorldPoint.ContainsNaN())
    {
        return;
    }

    bTorn = true;
    const int32 BeforeTriangles = FrontTriangles.Num() / 3;
    MakeTopology();
    double PeakImpulse = 0.0;
    if (bSimulate)
    {
        const FVector LocalPoint = GetComponentTransform().InverseTransformPosition(WorldPoint);
        for (int32 Index = Columns; Index < NodeCount; ++Index)
        {
            if (!ActiveNodes[Index])
            {
                continue;
            }
            const double V = static_cast<double>(Index / Columns) / (Rows - 1);
            const FVector Away = Positions[Index] - LocalPoint;
            const double SideKick = FMath::Clamp(FVector::DotProduct(Away.GetSafeNormal(), WidthAxis), -0.70, 0.70);
            const double Strength = FMath::Lerp(0.57, 1.0,
                1.0 - FMath::Clamp(Away.Size() / 55.0, 0.0, 1.0));
            const FVector Impulse = (OutwardAxis + WidthAxis * SideKick - DownAxis * 0.21).GetSafeNormal()
                * (V * Strength * 245.0);
            const FVector Motion = (Positions[Index] - Previous[Index] + Impulse * StepSeconds)
                .GetClampedToMaxSize(MaxSpeedCmS * StepSeconds);
            Previous[Index] = Positions[Index] - Motion;
            PeakImpulse = FMath::Max(PeakImpulse, Impulse.Size());
        }
    }
    WriteMesh(true);
    LogState(TEXT("tear"), FString::Printf(
        TEXT("simulation=%d surface_triangles_before=%d surface_triangles=%d torn_edges=%d impulse_cm_s=%.2f impact_x=%.2f impact_y=%.2f impact_z=%.2f"),
        bSimulate, BeforeTriangles, FrontTriangles.Num() / 3, TornEdges.Num(), PeakImpulse, WorldPoint.X, WorldPoint.Y, WorldPoint.Z));
}

void URiverlightJacketCloth::Restore()
{
    if (!bConfigured)
    {
        return;
    }

    const bool bWasTorn = bTorn;
    const double BeforePeak = PeakHemCm;
    bTorn = false;
    ResetNodes();
    if (bWasTorn)
    {
        MakeTopology();
    }
    WriteMesh(bWasTorn);
    LogState(TEXT("restore"), FString::Printf(
        TEXT("simulation=%d was_torn=%d torn=0 surface_triangles=%d prior_peak_hem_cm=%.2f max_hem_cm=0"),
        bSimulate, bWasTorn, FrontTriangles.Num() / 3, BeforePeak));
}

void URiverlightJacketCloth::TransferWorldInertia(const FTransform& CurrentFrame)
{
    const bool bTeleported = FVector::DistSquared(CurrentFrame.GetLocation(), LastFrame.GetLocation())
        > FMath::Square(TeleportDistanceCm)
        || CurrentFrame.GetRotation().AngularDistance(LastFrame.GetRotation()) > TeleportTurnRadians;
    if (bTeleported)
    {
        Positions = Rest;
        Previous = Rest;
    }
    else
    {
        for (int32 Index = Columns; Index < NodeCount; ++Index)
        {
            if (!ActiveNodes[Index])
            {
                continue;
            }
            const FVector Reprojected = CurrentFrame.InverseTransformPosition(LastFrame.TransformPosition(Positions[Index]));
            const double V = static_cast<double>(Index / Columns) / (Rows - 1);
            const FVector Drag = (Reprojected - Positions[Index]).GetClampedToMaxSize(10.0) * (0.22 + V * 0.54);
            Positions[Index] += Drag;
            Previous[Index] += Drag;
        }
    }
    LastFrame = CurrentFrame;
}

void URiverlightJacketCloth::Step(const FVector& LocalGravity)
{
    for (int32 Index = Columns; Index < NodeCount; ++Index)
    {
        if (!ActiveNodes[Index])
        {
            continue;
        }
        const FVector Position = Positions[Index];
        const FVector VelocityStep = ((Position - Previous[Index]) * 0.947).GetClampedToMaxSize(MaxSpeedCmS * StepSeconds);
        const FVector Acceleration = LocalGravity + (Rest[Index] - Position) * 41.0;
        Positions[Index] = Position + VelocityStep + Acceleration * FMath::Square(StepSeconds);
        Previous[Index] = Position;
    }

    for (int32 Iteration = 0; Iteration < ConstraintPasses; ++Iteration)
    {
        for (const FConstraint& Edge : Constraints)
        {
            const FVector Delta = Positions[Edge.B] - Positions[Edge.A];
            const double Length = Delta.Size();
            if (Length > UE_SMALL_NUMBER)
            {
                const bool bFreeA = Edge.A >= Columns;
                const bool bFreeB = Edge.B >= Columns;
                const FVector Correction = Delta * ((Length - Edge.RestLength) / Length * (bFreeA && bFreeB ? 0.5 : 1.0));
                if (bFreeA)
                {
                    Positions[Edge.A] += Correction;
                }
                if (bFreeB)
                {
                    Positions[Edge.B] -= Correction;
                }
            }
        }

        for (int32 Index = Columns; Index < NodeCount; ++Index)
        {
            if (!ActiveNodes[Index])
            {
                continue;
            }
            const double V = static_cast<double>(Index / Columns) / (Rows - 1);
            const FVector Displacement = Positions[Index] - Rest[Index];
            const double Width = FMath::Clamp(FVector::DotProduct(Displacement, WidthAxis), -5.0 * V, 5.0 * V);
            const double Drop = FMath::Clamp(FVector::DotProduct(Displacement, DownAxis), -4.7 * V, 3.7 * V);
            const double Lift = FMath::Clamp(FVector::DotProduct(Displacement, OutwardAxis), -0.65 * V, MaxOutwardCm * V);
            Positions[Index] = Rest[Index] + WidthAxis * Width + DownAxis * Drop + OutwardAxis * Lift;
        }
    }

    for (int32 Index = NodeCount - Columns; Index < NodeCount; ++Index)
    {
        if (ActiveNodes[Index])
        {
            PeakHemCm = FMath::Max(PeakHemCm, FVector::Distance(Rest[Index], Positions[Index]));
        }
    }
    ++SimulatedSteps;
}

void URiverlightJacketCloth::WriteMesh(bool bNewTopology)
{
    FrontNormals.Init(FVector::ZeroVector, NodeCount);
    for (int32 Index = 0; Index < FrontTriangles.Num(); Index += 3)
    {
        const int32 A = FrontTriangles[Index];
        const int32 B = FrontTriangles[Index + 1];
        const int32 C = FrontTriangles[Index + 2];
        const FVector Normal = FacingNormal(Positions[A], Positions[B], Positions[C]);
        FrontNormals[A] += Normal;
        FrontNormals[B] += Normal;
        FrontNormals[C] += Normal;
    }

    BackPositions.SetNumUninitialized(BackUV.Num());
    BackNormals.SetNumUninitialized(BackUV.Num());
    for (int32 Node = 0; Node < NodeCount; ++Node)
    {
        FrontNormals[Node] = FrontNormals[Node].GetSafeNormal(UE_SMALL_NUMBER, OutwardAxis);
        BackPositions[Node] = Positions[Node] - FrontNormals[Node] * LiningThicknessCm;
        BackNormals[Node] = -FrontNormals[Node];
    }

    for (int32 Index = 0; Index < TornEdges.Num(); ++Index)
    {
        const FEdge& Edge = TornEdges[Index];
        const FVector& A = Positions[Edge.A];
        const FVector& B = Positions[Edge.B];
        const FVector Along = (B - A).GetSafeNormal();
        const FVector MidToInterior = Positions[Edge.Interior] - (A + B) * 0.5;
        const FVector Inset = (MidToInterior - Along * FVector::DotProduct(MidToInterior, Along)).GetSafeNormal();
        const FVector LipNormal = FVector::CrossProduct(Inset, Along).GetSafeNormal(UE_SMALL_NUMBER, OutwardAxis);
        const FVector LipHeight = LipNormal * (LiningThicknessCm + 0.12);
        const int32 Rim = NodeCount + 4 * Index;
        BackPositions[Rim] = A + LipHeight - Inset * 0.17;
        BackPositions[Rim + 1] = B + LipHeight - Inset * 0.17;
        BackPositions[Rim + 2] = A + LipHeight + Inset * TornLiningWidthCm;
        BackPositions[Rim + 3] = B + LipHeight + Inset * TornLiningWidthCm;
        for (int32 Corner = 0; Corner < 4; ++Corner)
        {
            BackNormals[Rim + Corner] = LipNormal;
        }
    }

    if (bNewTopology)
    {
        CreateMeshSection_LinearColor(ClothSection, Positions, FrontTriangles, FrontNormals, FrontUV, {}, {}, false);
        CreateMeshSection_LinearColor(LiningSection, BackPositions, BackTriangles, BackNormals, BackUV, {}, {}, false);
    }
    else
    {
        UpdateMeshSection_LinearColor(ClothSection, Positions, FrontNormals, FrontUV, {}, {});
        UpdateMeshSection_LinearColor(LiningSection, BackPositions, BackNormals, BackUV, {}, {});
    }
}

void URiverlightJacketCloth::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaTime, TickType, TickFunction);
    if (!bConfigured || !bSimulate || !FMath::IsFinite(DeltaTime) || DeltaTime <= 0.0f)
    {
        return;
    }

    const double FrameSeconds = FMath::Min(static_cast<double>(DeltaTime), MaxStepsPerFrame * StepSeconds);
    TimePending += FrameSeconds;
    if (TimePending >= StepSeconds)
    {
        const FTransform CurrentFrame = GetComponentTransform();
        TransferWorldInertia(CurrentFrame);
        const FVector LocalGravity = CurrentFrame.InverseTransformVectorNoScale(FVector(0, 0, -840.0));
        for (int32 StepIndex = 0; StepIndex < MaxStepsPerFrame && TimePending >= StepSeconds; ++StepIndex)
        {
            Step(LocalGravity);
            TimePending -= StepSeconds;
        }
        WriteMesh(false);
    }

    if (bTrace)
    {
        TracePending += FrameSeconds;
        if (TracePending >= TraceIntervalSeconds)
        {
            TracePending = 0.0;
            LogState(TEXT("sample"), DescribeMotion());
        }
    }
}

FString URiverlightJacketCloth::DescribeMotion() const
{
    double MaxHemCm = 0.0;
    double MaxOutward = 0.0;
    for (int32 Index = NodeCount - Columns; Index < NodeCount; ++Index)
    {
        if (!ActiveNodes[Index])
        {
            continue;
        }
        const FVector Offset = Positions[Index] - Rest[Index];
        MaxHemCm = FMath::Max(MaxHemCm, Offset.Size());
        MaxOutward = FMath::Max(MaxOutward, FVector::DotProduct(Offset, OutwardAxis));
    }
    const FVector Anchor = GetComponentTransform().TransformPosition(Rest[Columns / 2]);
    return FString::Printf(TEXT("simulation=%d torn=%d surface_triangles=%d steps=%d max_hem_cm=%.3f max_outward_cm=%.3f peak_hem_cm=%.3f anchor_x=%.2f anchor_y=%.2f anchor_z=%.2f"),
        bSimulate, bTorn, FrontTriangles.Num() / 3, SimulatedSteps, MaxHemCm, MaxOutward, PeakHemCm, Anchor.X, Anchor.Y, Anchor.Z);
}

void URiverlightJacketCloth::LogState(const TCHAR* Event, const FString& Details) const
{
    const AActor* Owner = GetOwner();
    UE_LOG(LogRiverlightJacketCloth, Display, TEXT("[RiverlightJacketCloth] event=%s owner_id=%u component_id=%u %s"),
        Event, Owner ? Owner->GetUniqueID() : 0, GetUniqueID(), *Details);
}
