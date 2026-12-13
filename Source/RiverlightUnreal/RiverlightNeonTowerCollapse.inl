namespace
{
    constexpr int32 TowerReleasesPerUpdate = 2;
    constexpr int32 FallingSectionsPerTower = 3;
    constexpr int32 MaxFallingTowerSections = 9;
    constexpr double TowerDropGravity = 1280.0;
    constexpr double TowerLandingSeconds = .28;
}

int32 ARiverlightNeonBattleCity::GetStandingPillars(const FTowerStory& Story) const
{
    int32 Standing = 0;
    for (const int32 Pillar : Story.Pillars)
    {
        Standing += !Breakables[Pillar].bBroken;
    }
    return Standing;
}

FString ARiverlightNeonBattleCity::GetLandmarkSupportCue(const FVector& LocalPosition) const
{
    for (const int32 TowerIndex : LandmarkColumns)
    {
        const auto& Tower = TowerColumns[TowerIndex];
        const double Range = Tower.Footprint * .73 + 480.0;
        if (FVector::DistSquared2D(Tower.Center, LocalPosition) > FMath::Square(Range))
        {
            continue;
        }
        for (const auto& Story : Tower.Stories)
        {
            if (Story.Pillars[0] == INDEX_NONE || LocalPosition.Z < Story.Bottom || LocalPosition.Z >= Story.Top)
            {
                continue;
            }
            const int32 Standing = GetStandingPillars(Story);
            if (Standing <= 1)
            {
                return TEXT("LANDMARK  |  STORY SUPPORT LOST");
            }
            return FString::Printf(TEXT("LANDMARK  |  COLUMNS %d/4  |  Open corner panels, then strike exposed columns"), Standing);
        }
    }
    return {};
}

void ARiverlightNeonBattleCity::QueueTowerSupportFailure(int32 Index, const FVector& Direction)
{
    const auto& Part = Breakables[Index];
    const int32 TowerIndex = Part.TowerColumn;
    if (!TowerColumns.IsValidIndex(TowerIndex))
    {
        return;
    }
    auto& Column = TowerColumns[TowerIndex];
    const int32 Support = Part.TowerStory;
    if (!Column.Stories.IsValidIndex(Support) || Support + 1 == Column.Stories.Num()
        || (Column.PendingSupport != INDEX_NONE && Support >= Column.PendingSupport))
    {
        return;
    }
    const auto& Story = Column.Stories[Support];
    if (Story.Pillars[0] != INDEX_NONE && GetStandingPillars(Story) > 1)
    {
        return;
    }
    if (Column.PendingSupport == INDEX_NONE)
    {
        TowerCollapseQueue.Add(TowerIndex);
    }
    Column.PendingSupport = Support;
    Column.ReleaseDirection = GetActorTransform().InverseTransformVectorNoScale(Direction).GetSafeNormal2D();
    if (Column.ReleaseDirection.IsNearlyZero())
    {
        Column.ReleaseDirection = FVector::ForwardVector;
    }
    StartDebrisCleanup();
}

void ARiverlightNeonBattleCity::ReleaseUnsupportedTowers()
{
    FChangedCityBatches ChangedBatches;
    bool bReleasedLandmark = false;
    for (int32 Released = 0; Released < TowerReleasesPerUpdate && !TowerCollapseQueue.IsEmpty(); ++Released)
    {
        const int32 TowerIndex = TowerCollapseQueue[0];
        TowerCollapseQueue.RemoveAt(0, 1, EAllowShrinking::No);
        auto& Column = TowerColumns[TowerIndex];
        const int32 Support = Column.PendingSupport;
        Column.PendingSupport = INDEX_NONE;

        // The intact floor below the newly missing band is the landing plane.
        const double LandingZ = Column.Stories[Support].Bottom;
        for (auto& Falling : FallingTowerSections)
        {
            if (Falling.TowerColumn == TowerIndex)
            {
                Falling.LandingZ = FMath::Min(Falling.LandingZ, LandingZ);
            }
        }

        TArray<int32> Unsupported;
        TArray<int32, TInlineAllocator<20>> StoryEnds;
        for (int32 StoryIndex = Support; StoryIndex < Column.Stories.Num(); ++StoryIndex)
        {
            const int32 Begin = Column.Stories[StoryIndex].FirstSection;
            const int32 End = StoryIndex + 1 < Column.Stories.Num()
                ? Column.Stories[StoryIndex + 1].FirstSection : Column.Sections.Num();
            const int32 CountBeforeStory = Unsupported.Num();
            for (int32 Section = Begin; Section < End; ++Section)
            {
                const int32 Index = Column.Sections[Section];
                if (!Breakables[Index].bBroken)
                {
                    Unsupported.Add(Index);
                }
            }
            if (Unsupported.Num() > CountBeforeStory)
            {
                StoryEnds.Add(Unsupported.Num());
            }
        }
        if (Unsupported.IsEmpty())
        {
            continue;
        }

        const int32 StoriesPerDrop = FMath::DivideAndRoundUp(StoryEnds.Num(), FallingSectionsPerTower);
        const int32 DropCount = FMath::DivideAndRoundUp(StoryEnds.Num(), StoriesPerDrop);
        if (FallingTowerSections.Num() + DropCount <= MaxFallingTowerSections)
        {
            int32 Begin = 0;
            for (int32 Drop = 0; Drop < DropCount; ++Drop)
            {
                const int32 LastStory = FMath::Min((Drop + 1) * StoriesPerDrop, StoryEnds.Num()) - 1;
                const int32 End = StoryEnds[LastStory];
                CreateFallingStructure(TArrayView<const int32>(Unsupported.GetData() + Begin, End - Begin),
                    {Column.Center, Column.ReleaseDirection, Column.Footprint, LandingZ, .13 * Drop, TowerIndex});
                Begin = End;
            }
        }
        else
        {
            // Effects can be dropped under load. Structural removal always takes place.
            const auto& First = Breakables[Unsupported[0]];
            const FVector Impact = GetActorTransform().TransformPosition(FVector(Column.Center.X, Column.Center.Y, LandingZ));
            EmitDebris(Impact, FVector(420, 420, 190), FVector::DownVector, First.Body, Unsupported[0], 80.f, true);
        }

        for (const int32 Index : Unsupported)
        {
            HideBrokenPart(Breakables[Index], ChangedBatches);
        }
        const bool bLandmark = Column.Stories[Support].Pillars[0] != INDEX_NONE;
        bReleasedLandmark |= bLandmark;
        UE_LOG(LogTemp, Display, TEXT("Neon Siege tower lost support. Tower=%d Story=%d Landmark=%d Released=%d LandingZ=%.0f"),
            TowerIndex, Support, bLandmark, Unsupported.Num(), LandingZ);
    }
    for (UInstancedStaticMeshComponent* Batch : ChangedBatches)
    {
        Batch->MarkRenderStateDirty();
    }
    if (bReleasedLandmark)
    {
        RefreshLoadPathExhibit();
    }
}

bool ARiverlightNeonBattleCity::CreateFallingStructure(TArrayView<const int32> Sections, const FStructureDrop& Drop)
{
    if (Sections.IsEmpty() || FallingTowerSections.Num() >= MaxFallingTowerSections)
    {
        return false;
    }
    const auto& First = Breakables[Sections[0]];
    auto& Falling = FallingTowerSections.AddDefaulted_GetRef();
    Falling.TowerColumn = Drop.TowerColumn;
    Falling.Seed = Sections[0];
    Falling.Body = First.Body;
    Falling.Accent = First.Accent;
    FBox Envelope(ForceInit);
    for (const int32 Part : Sections)
    {
        Envelope += Breakables[Part].Bounds;
    }
    Falling.Pivot = FVector(Drop.Center.X, Drop.Center.Y, FMath::Max(Drop.LandingZ, Envelope.Min.Z));
    Falling.LandingZ = Drop.LandingZ;
    Falling.Direction = Drop.Direction;
    Falling.StartsAt = GetWorld()->GetTimeSeconds() + Drop.Delay;
    Falling.DriftDistance = Drop.Footprint * .10;
    const double Height = Envelope.Max.Z - Falling.Pivot.Z;
    Falling.LeanRadians = FMath::Min(.24, FMath::Atan2(Drop.Footprint * .14, Height + 180.0));

    // Only the copied skin moves. The original instances and their bodies keep stable IDs.
    auto* Root = NewObject<USceneComponent>(this, NAME_None, RF_Transient);
    Root->SetMobility(EComponentMobility::Movable);
    Root->SetupAttachment(CityRoot);
    Root->SetRelativeLocation(Falling.Pivot);
    Root->RegisterComponent();
    Falling.Root = Root;

    TMap<UMaterialInterface*, TArray<FTransform>> PartsByMaterial;
    for (const int32 Index : Sections)
    {
        for (const auto& Piece : Breakables[Index].Pieces)
        {
            FTransform Pose = Piece.Transform;
            Pose.AddToTranslation(-Falling.Pivot);
            PartsByMaterial.FindOrAdd(Piece.Batch->GetMaterial(0)).Add(Pose);
        }
    }
    Falling.Meshes.Reserve(PartsByMaterial.Num());
    for (const auto& Pair : PartsByMaterial)
    {
        auto* Mesh = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
        Mesh->SetMobility(EComponentMobility::Movable);
        Mesh->SetupAttachment(Root);
        Mesh->SetStaticMesh(Cube);
        Mesh->SetMaterial(0, Pair.Key);
        Mesh->SetCollisionProfileName(TEXT("NoCollision"));
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetCastShadow(false);
        Mesh->SetReceivesDecals(false);
        Mesh->AddInstances(Pair.Value, false, false, false);
        Mesh->RegisterComponent();
        Falling.Meshes.Add(Mesh);
    }

    if (!GetWorldTimerManager().IsTimerActive(TowerDropTimer))
    {
        FTimerManagerTimerParameters Params;
        Params.bLoop = true;
        Params.bMaxOncePerFrame = true;
        GetWorldTimerManager().SetTimer(TowerDropTimer, this, &ThisClass::AdvanceTowerDrops, 1.f / 30.f, Params);
    }
    return true;
}

void ARiverlightNeonBattleCity::AdvanceTowerDrops()
{
    const double Now = GetWorld()->GetTimeSeconds();
    for (int32 Index = FallingTowerSections.Num() - 1; Index >= 0; --Index)
    {
        auto& Falling = FallingTowerSections[Index];
        const double Age = Now - Falling.StartsAt;
        if (Age <= 0.0)
        {
            continue;
        }
        const double Height = FMath::Max(0.0, Falling.Pivot.Z - Falling.LandingZ);
        const double FallSeconds = FMath::Sqrt(2.0 * Height / TowerDropGravity);
        const double ContactAge = Age - FallSeconds;
        const double Sink = FMath::Min(Height, .5 * TowerDropGravity * FMath::Square(Age));
        const double Lean = FMath::SmoothStep(0.0, FMath::Max(.18, FallSeconds), Age);
        const double Settle = FMath::SmoothStep(0.0, TowerLandingSeconds, ContactAge);
        const FVector LeanAxis = FVector::CrossProduct(FVector::UpVector, Falling.Direction);
        const FVector Offset = Falling.Direction * (Falling.DriftDistance * Lean) - FVector(0, 0, Sink);
        if (ContactAge >= TowerLandingSeconds)
        {
            const FVector At = GetActorTransform().TransformPosition(Falling.Pivot + Offset);
            const FVector Out = GetActorTransform().TransformVectorNoScale(Falling.Direction);
            EmitDebris(At, FVector(435, 440, 160), Out, Falling.Body, Falling.Seed, 87.f, true);
            EmitDebris(At, FVector(265, 345, 124), -Out, Falling.Accent, Falling.Seed + 1, 71.f);
            OnFacadeBroken.Broadcast(At, Out, true);
            StartDebrisCleanup();
            DestroyTowerDrop(Falling);
            FallingTowerSections.RemoveAtSwap(Index, 1, EAllowShrinking::No);
            continue;
        }
        const FQuat Rotation(LeanAxis, Falling.LeanRadians * Lean * (1.0 - Settle));
        Falling.Root->SetRelativeTransform(FTransform(Rotation, Falling.Pivot + Offset,
            FVector(1.0, 1.0, FMath::Lerp(1.0, .04, Settle))));
    }
    if (FallingTowerSections.IsEmpty())
    {
        GetWorldTimerManager().ClearTimer(TowerDropTimer);
    }
}

void ARiverlightNeonBattleCity::DestroyTowerDrop(FFallingTowerSection& Section)
{
    for (auto* Mesh : Section.Meshes)
    {
        Mesh->DestroyComponent();
    }
    Section.Root->DestroyComponent();
}

void ARiverlightNeonBattleCity::ClearTowerDrops()
{
    GetWorldTimerManager().ClearTimer(TowerDropTimer);
    for (auto& Section : FallingTowerSections)
    {
        DestroyTowerDrop(Section);
    }
    FallingTowerSections.Reset();
    for (const int32 Index : TowerCollapseQueue)
    {
        TowerColumns[Index].PendingSupport = INDEX_NONE;
    }
    TowerCollapseQueue.Reset();
}
