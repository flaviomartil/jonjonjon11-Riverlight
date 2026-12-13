// Model and presentation for the two small wind-and-spring demonstrations beside Current Exchange.
namespace RiverlightLearningFields
{
    constexpr int32 Columns = 7;
    constexpr int32 Rows = 5;
    constexpr int32 BlockCount = Columns * Rows;
    constexpr float TilePitch = 44.f;
    constexpr float StepSeconds = 1.f / 60.f;
    constexpr float Spring = 49.f;
    constexpr float Coupling = 34.f;
    constexpr float AffectRadius = 164.f;
    constexpr float Force = 1540.f;
    const FVector HomeSize(.34, .34, .055);
}

void ARiverlightNeonBattleCity::BuildLearningFields()
{
    using namespace RiverlightLearningFields;
    const FVector Centers[] = {{-1310.0, -657.0, 25.0}, {-855.0, -657.0, 25.0}};
    const float Damping[] = {3.1f, 17.2f};
    const EFinish Colors[] = {EFinish::Aqua, EFinish::Violet};
    const TCHAR* Titles[] = {TEXT("LIGHT DAMPING"), TEXT("STRONG DAMPING")};

    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Centers); ++Index)
    {
        auto& Field = LearningFields[Index];
        Field.Center = Centers[Index];
        Field.Damping = Damping[Index];
        Place(EFinish::Frame, Field.Center - FVector(0, 0, 12), {354, 255, 24});
        Place(EFinish::DarkGlass, Field.Center - FVector(0, 0, .4), {329, 225, 2});
        for (const double Side : {-1.0, 1.0})
        {
            Place(Colors[Index], Field.Center + FVector(0, Side * 118, 1.5), {314, 2.4, 2.5});
        }
        Place(EFinish::Frame, Field.Center + FVector(-183, 0, 39), {16, 230, 83});
        Place(EFinish::Slate, Field.Center + FVector(-173, 0, 46), {4, 226, 63});

        auto* Label = NewObject<UTextRenderComponent>(this);
        AddInstanceComponent(Label);
        Label->SetupAttachment(CityRoot);
        Label->SetRelativeLocation(Field.Center + FVector(-169.8, 0, 46));
        Label->SetHorizontalAlignment(EHTA_Center);
        Label->SetVerticalAlignment(EVRTA_TextCenter);
        Label->SetWorldSize(10.f);
        Label->SetTextRenderColor(FColor(185, 235, 229));
        Label->SetText(FText::FromString(FString::Printf(TEXT("%s\nWalk close to move the blocks."), Titles[Index])));
        Label->RegisterComponent();

        auto* Batch = NewObject<UInstancedStaticMeshComponent>(this);
        AddInstanceComponent(Batch);
        Batch->SetupAttachment(CityRoot);
        Batch->SetMobility(EComponentMobility::Movable);
        Batch->SetStaticMesh(Cube);
        Batch->SetMaterial(0, Finishes[static_cast<int32>(Colors[Index])]);
        Batch->SetCollisionProfileName(TEXT("NoCollision"));
        Batch->SetGenerateOverlapEvents(false);
        Batch->SetCanEverAffectNavigation(false);
        Batch->SetCastShadow(false);
        Batch->PreAllocateInstancesMemory(BlockCount);
        Batch->RegisterComponent();
        Field.Batch = Batch;
        Field.Blocks.Reserve(BlockCount);
        for (int32 Row = 0; Row < Rows; ++Row)
        {
            for (int32 Column = 0; Column < Columns; ++Column)
            {
                const FVector Home = Field.Center + FVector(
                    (Column - (Columns - 1) * .5) * TilePitch, (Row - (Rows - 1) * .5) * TilePitch, 5.5);
                Field.Blocks.Add({Home});
                Batch->AddInstance(FTransform(FQuat::Identity, Home, HomeSize));
            }
        }
    }
}

void ARiverlightNeonBattleCity::UpdateLearningFields(const FVector& VisitorWorldPosition, float DeltaSeconds)
{
    using namespace RiverlightLearningFields;
    if (!bBuilt || !HasAuthority() || !FMath::IsFinite(DeltaSeconds) || DeltaSeconds <= 0.f)
    {
        return;
    }
    const FVector Visitor = GetActorTransform().InverseTransformPosition(VisitorWorldPosition);
    const FVector Previous = PreviousFieldVisitor.Get(Visitor);
    const FVector Begin = FVector::DistSquared(Previous, Visitor) > FMath::Square(415.0) ? Visitor : Previous;
    PreviousFieldVisitor = Visitor;
    const float FrameSeconds = FMath::Min(DeltaSeconds, .10f);
    LearningFieldStepDebt += FrameSeconds;
    LearningFieldPresentDebt += FrameSeconds;

    for (; LearningFieldStepDebt >= StepSeconds; LearningFieldStepDebt -= StepSeconds)
    {
        for (auto& Field : LearningFields)
        {
            if (!Field.Batch)
            {
                continue;
            }
            const bool bHeightInRange = Visitor.Z >= -15.0 && Visitor.Z - Field.Center.Z < 265.0;
            const FVector SegmentStart(Begin.X, Begin.Y, 0.0);
            const FVector SegmentEnd(Visitor.X, Visitor.Y, 0.0);
            const FVector FieldGround(Field.Center.X, Field.Center.Y, 0.0);
            const bool bNearby = bHeightInRange && FVector::DistSquared(
                FMath::ClosestPointOnSegment(FieldGround, SegmentStart, SegmentEnd), FieldGround) <= FMath::Square(560.0);
            if (Field.bCalm && !bNearby)
            {
                continue;
            }

            float Initial[BlockCount];
            for (int32 Index = 0; Index < BlockCount; ++Index)
            {
                Initial[Index] = Field.Blocks[Index].Height;
            }
            Field.bCalm = true;
            for (int32 Index = 0; Index < BlockCount; ++Index)
            {
                auto& Block = Field.Blocks[Index];
                const int32 X = Index % Columns;
                const int32 Y = Index / Columns;
                // Each grid has the same restoring force and coupling. Only damping differs.
                const float Neighbors = (X > 0 ? Initial[Index - 1] : 0.f) + (X + 1 < Columns ? Initial[Index + 1] : 0.f)
                    + (Y > 0 ? Initial[Index - Columns] : 0.f) + (Y + 1 < Rows ? Initial[Index + Columns] : 0.f);
                const FVector At(Block.Home.X, Block.Home.Y, 0.0);
                const FVector Closest = FMath::ClosestPointOnSegment(At, SegmentStart, SegmentEnd);
                const float Near = bNearby ? static_cast<float>(FMath::Clamp(1.0 - FVector::Dist(At, Closest) / AffectRadius, 0.0, 1.0)) : 0.f;
                const float Input = Force * FMath::Square(Near);
                const float Acceleration = Input - Spring * Block.Height - Field.Damping * Block.Velocity
                    + Coupling * (Neighbors - 4.f * Block.Height);
                Block.Velocity += Acceleration * StepSeconds;
                Block.Height += Block.Velocity * StepSeconds;
                Field.bCalm &= FMath::Abs(Block.Height) < .028f && FMath::Abs(Block.Velocity) < .08f;
            }
            if (Field.bCalm)
            {
                for (auto& Block : Field.Blocks)
                {
                    Block.Height = Block.Velocity = 0.f;
                }
            }
            Field.bNeedsPresent = true;
        }
    }

    if (LearningFieldPresentDebt < 1.f / 30.f)
    {
        return;
    }
    LearningFieldPresentDebt = FMath::Fmod(LearningFieldPresentDebt, 1.f / 30.f);
    for (auto& Field : LearningFields)
    {
        if (!Field.Batch || !Field.bNeedsPresent)
        {
            continue;
        }
        TArray<FTransform> Transforms;
        Transforms.Reserve(BlockCount);
        for (const auto& Block : Field.Blocks)
        {
            const float Stretch = FMath::Clamp(FMath::Abs(Block.Height) / 36.f, 0.f, 1.f);
            const FQuat Tilt(FVector::RightVector, FMath::Clamp(Block.Velocity * .004f, -.25f, .25f));
            const FVector Scale(HomeSize.X, HomeSize.Y, HomeSize.Z + .045f * Stretch);
            Transforms.Emplace(Tilt, Block.Home + FVector(0, 0, FMath::Max(-4.f, Block.Height)), Scale);
        }
        Field.Batch->BatchUpdateInstancesTransforms(0, Transforms, false, true, true);
        Field.bNeedsPresent = false;
    }
}

void ARiverlightNeonBattleCity::ResetLearningFields()
{
    using namespace RiverlightLearningFields;
    PreviousFieldVisitor.Reset();
    LearningFieldStepDebt = LearningFieldPresentDebt = 0.f;
    for (auto& Field : LearningFields)
    {
        if (!Field.Batch)
        {
            continue;
        }
        TArray<FTransform> Transforms;
        Transforms.Reserve(BlockCount);
        for (auto& Block : Field.Blocks)
        {
            Block.Height = Block.Velocity = 0.f;
            Transforms.Emplace(FQuat::Identity, Block.Home, HomeSize);
        }
        Field.Batch->BatchUpdateInstancesTransforms(0, Transforms, false, true, true);
        Field.bCalm = true;
        Field.bNeedsPresent = false;
    }
}
