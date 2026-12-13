void ARiverlightNeonBattleCity::BuildSpectrumSpire()
{
    constexpr int32 StepsPerTurn = 48;
    constexpr int32 Turns = 12;
    constexpr int32 StepsPerLane = StepsPerTurn * Turns;
    constexpr double Rise = SpectrumCrownZ / StepsPerLane;
    constexpr double StairRadius = 455.0;
    constexpr double TreadWidth = 300.0;
    constexpr double TreadThickness = 26.0;
    constexpr double TreadDepth = 85.0;
    constexpr double InnerRailRadius = 318.0;
    constexpr double OuterRailRadius = 592.0;
    constexpr double CrownInnerRadius = 588.0;
    constexpr double CrownOuterRadius = 834.0;
    constexpr double StepAngle = 2.0 * UE_DOUBLE_PI / StepsPerTurn;
    const FVector Center = SpectrumSpireCenter();

    TArray<FTransform> Treads, Structure, SafeRails, Palette, ClimbWalls, MantleShelves;
    Treads.Reserve(2 * StepsPerLane + StepsPerTurn + 8);
    Structure.Reserve(1800);
    SafeRails.Reserve(850);
    Palette.Reserve(1600);
    const auto Radial = [](double Angle)
    {
        return FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0);
    };
    const auto Point = [Center, &Radial](double Angle, double Radius, double Height)
    {
        return Center + Radial(Angle) * Radius + FVector(0.0, 0.0, Height);
    };
    const auto Box = [](TArray<FTransform>& Batch, const FVector& Location, const FVector& Size, double Angle)
    {
        Batch.Emplace(FRotator(0.0, FMath::RadiansToDegrees(Angle), 0.0), Location, Size * .01);
    };
    const auto Beam = [](TArray<FTransform>& Batch, const FVector& From, const FVector& To,
        double Width, double Height, double Overlap)
    {
        const FVector Axis = To - From;
        Batch.Emplace(Axis.Rotation(), (From + To) * .5, FVector(Axis.Size() + Overlap, Width, Height) * .01);
    };

    for (int32 Lane = 0; Lane < 2; ++Lane)
    {
        const double Phase = Lane * UE_DOUBLE_PI;
        const FVector Tangent = Radial(Phase + UE_DOUBLE_PI * .5);
        const FVector Entry = Point(Phase, StairRadius, 0.0);
        Box(Treads, Entry - 165.0 * Tangent, {TreadWidth, 255.0, 16.0}, Phase);
        for (const double Side : {-1.0, 1.0})
        {
            const FVector Edge = Entry + Side * 141.0 * Radial(Phase);
            Beam(Palette, Edge - 285.0 * Tangent + FVector(0, 0, 10),
                Edge - 30.0 * Tangent + FVector(0, 0, 10), 5, 3, 0);
        }

        for (int32 Step = 0; Step < StepsPerLane; ++Step)
        {
            const double Angle = Phase + Step * StepAngle;
            const double Top = (Step + 1) * Rise;
            Box(Treads, Point(Angle, StairRadius, Top - TreadThickness * .5),
                {TreadWidth, TreadDepth, TreadThickness}, Angle);
            Box(Structure, Point(Angle, StairRadius, Top - TreadThickness - 9),
                {212, TreadDepth, 18}, Angle);
        }

        // Every third tread carries the rail over a short chord. Leave the outer guard
        // open at the crown so either stair can step onto the observation gallery.
        constexpr int32 RailStride = 3;
        for (const double Radius : {InnerRailRadius, OuterRailRadius})
        {
            const int32 End = StepsPerLane - (Radius == OuterRailRadius ? 7 : 1);
            for (int32 Step = 0; Step < End; Step += RailStride)
            {
                const int32 Next = FMath::Min(Step + RailStride, End);
                const double Angle = Phase + Step * StepAngle;
                const double NextAngle = Phase + Next * StepAngle;
                const double Top = (Step + 1) * Rise;
                const double NextTop = (Next + 1) * Rise;
                Beam(SafeRails, Point(Angle, Radius, Top + 80), Point(NextAngle, Radius, NextTop + 80), 14, 37, 4);
                Beam(Palette, Point(Angle, Radius, Top + 101), Point(NextAngle, Radius, NextTop + 101), 8, 4, 4);
                Beam(Palette, Point(Angle, Radius, Top - 20), Point(NextAngle, Radius, NextTop - 20), 7, 8, 3);
                if (Step % (2 * RailStride) == 0)
                {
                    Box(Structure, Point(Angle, Radius, Top + 31), {14, 18, 79}, Angle);
                }
            }
        }

        // Continue the two ribbons into the night above the last physical landing.
        constexpr int32 LightStride = 3;
        constexpr int32 SkySteps = StepsPerTurn * 6;
        for (int32 Step = 0; Step < SkySteps; Step += LightStride)
        {
            const double Angle = Phase + (StepsPerLane - 1 + Step) * StepAngle;
            const double Height = SpectrumCrownZ + 100.0 + Step * Rise;
            const double Width = FMath::Lerp(12.0, 2.0, double(Step) / SkySteps);
            Beam(Palette, Point(Angle, InnerRailRadius, Height),
                Point(Angle + LightStride * StepAngle, InnerRailRadius, Height + LightStride * Rise), Width, Width, 4);
        }

        // A pair of alternating mantle ledges supports a climbing line beside each stair.
        // The adjacent continuous face is for wall-run and rebound actions.
        Box(ClimbWalls, Point(Phase, 696, SpectrumCrownZ * .5), {37, 480, SpectrumCrownZ}, Phase);
        constexpr int32 LedgeCount = 48;
        for (int32 Ledge = 1; Ledge <= LedgeCount; ++Ledge)
        {
            const double Top = Ledge * SpectrumCrownZ / LedgeCount;
            const double Lateral = Ledge % 2 == 0 ? 126.0 : -126.0;
            const FVector Rail = Point(Phase, 775, Top - 19) + Lateral * Tangent;
            Box(MantleShelves, Rail, {168, 212, 38}, Phase);
            Box(Palette, Point(Phase, 860, Top - 7) + Lateral * Tangent, {5, 190, 6}, Phase);
        }
    }

    constexpr double CrownRadius = (CrownInnerRadius + CrownOuterRadius) * .5;
    for (int32 Sector = 0; Sector < StepsPerTurn; ++Sector)
    {
        const double Angle = Sector * StepAngle;
        const double Next = Angle + StepAngle;
        Box(Treads, Point(Angle, CrownRadius, SpectrumCrownZ - 16),
            {CrownOuterRadius - CrownInnerRadius, 115, 32}, Angle);
        const int32 FromClimbLane = Sector % (StepsPerTurn / 2);
        const bool bBesideClimbExit = FromClimbLane < 3 || FromClimbLane > StepsPerTurn / 2 - 4;
        if (!bBesideClimbExit)
        {
            Beam(SafeRails, Point(Angle, 821, SpectrumCrownZ + 80),
                Point(Next, 821, SpectrumCrownZ + 80), 15, 38, 4);
            Beam(SafeRails, Point(Angle, 602, SpectrumCrownZ + 80),
                Point(Next, 602, SpectrumCrownZ + 80), 15, 38, 4);
            Beam(Palette, Point(Angle, 602, SpectrumCrownZ + 103),
                Point(Next, 602, SpectrumCrownZ + 103), 8, 5, 3);
        }
        Beam(Palette, Point(Angle, 822, SpectrumCrownZ + 104), Point(Next, 822, SpectrumCrownZ + 104), 8, 6, 3);
        Beam(Palette, Point(Angle, 598, SpectrumCrownZ - 20), Point(Next, 598, SpectrumCrownZ - 20), 8, 8, 3);
    }

    // Mirrored columns and slowly precessing, unequal spans leave the sky and core open.
    constexpr int32 ColumnCount = 10;
    for (int32 Column = 0; Column < ColumnCount; ++Column)
    {
        const double Angle = 2.0 * UE_DOUBLE_PI * Column / ColumnCount;
        const int32 Pair = Column % (ColumnCount / 2);
        const double Radius = Pair % 2 == 0 ? 867.0 : 813.0;
        const double TipHeight = SpectrumCrownZ + 340.0 + Pair * 104.0;
        Beam(Structure, Point(Angle, Radius, 10), Point(Angle, Radius - 54, TipHeight), 28, 35, 0);
        Beam(Palette, Point(Angle, Radius + 16, 420), Point(Angle, Radius - 38, TipHeight), 5, 8, 0);
        Box(Structure, Point(Angle, Radius - 20, 25), {82, 95, 50}, Angle);
    }

    for (int32 Turn = 0; Turn < Turns + 2; ++Turn)
    {
        const double Elevation = Turn * (SpectrumCrownZ / Turns) + 38;
        const double Radius = 797 + (Turn % 3) * 36;
        const int32 Offset = (Turn * 7) % StepsPerTurn;
        const int32 Span = 7 + (Turn * 11) % 17;
        for (int32 Segment = 0; Segment < Span; ++Segment)
        {
            const double Angle = (Offset + Segment) * StepAngle;
            const double Next = Angle + StepAngle;
            const double Height = Elevation + 8.0 * Segment;
            Beam(Structure, Point(Angle, Radius, Height), Point(Next, Radius, Height + 8), 36, 31, 7);
            Beam(Palette, Point(Angle, Radius + 20, Height + 13), Point(Next, Radius + 20, Height + 21), 8, 7, 4);
        }
    }

    for (int32 Sector = 0; Sector < StepsPerTurn; ++Sector)
    {
        const double Angle = Sector * StepAngle;
        const double Next = Angle + StepAngle;
        Beam(Palette, Point(Angle, 906.0, 3), Point(Next, 906.0, 3), 10, 3, 3);
        Beam(Structure, Point(Angle, 889.0, 6), Point(Next, 889.0, 6), 17, 12, 3);
    }

    const auto MakeBatch = [this](FName Name, UMaterialInterface* Material, bool bBlocks, FName Tag)
    {
        auto* Batch = NewObject<UInstancedStaticMeshComponent>(this, Name);
        AddInstanceComponent(Batch);
        Batch->SetupAttachment(CityRoot);
        Batch->SetMobility(bStaticCollision && bBlocks ? EComponentMobility::Static : EComponentMobility::Movable);
        Batch->SetStaticMesh(Cube);
        Batch->SetMaterial(0, Material);
        Batch->SetCollisionProfileName(bBlocks ? TEXT("BlockAll") : TEXT("NoCollision"));
        Batch->SetGenerateOverlapEvents(false);
        Batch->SetCanEverAffectNavigation(false);
        Batch->SetCastShadow(false);
        if (!Tag.IsNone())
        {
            Batch->ComponentTags.Add(Tag);
        }
        Batch->RegisterComponent();
        return Batch;
    };
    MeshBatch(EFinish::Slate, true).AddInstances(Treads, false, false, false);
    MeshBatch(EFinish::Frame, false).AddInstances(Structure, false, false, false);
    MeshBatch(EFinish::Frame, true).AddInstances(SafeRails, false, false, false);

    auto* Alloy = Finishes[static_cast<int32>(EFinish::Slate)].Get();
    MakeBatch(TEXT("SpectrumSpireClimbWalls"), Alloy, true, TEXT("SpectrumSpireClimbSurface"))
        ->AddInstances(ClimbWalls, false, false, false);
    MakeBatch(TEXT("SpectrumSpireMantleShelves"), Alloy, true, TEXT("SpectrumSpireMantleSurface"))
        ->AddInstances(MantleShelves, false, false, false);

    auto* Spectrum = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Riverlight/Art/NeonSiege/M_SpectrumSpire.M_SpectrumSpire"));
    if (Spectrum)
    {
        auto* Material = UMaterialInstanceDynamic::Create(Spectrum, this);
        const FVector WorldCenter = GetActorTransform().TransformPosition(Center);
        Material->SetScalarParameterValue(TEXT("CenterX"), static_cast<float>(WorldCenter.X));
        Material->SetScalarParameterValue(TEXT("CenterY"), static_cast<float>(WorldCenter.Y));
        MakeBatch(TEXT("SpectrumSpireRibbons"), Material, false, NAME_None)->AddInstances(Palette, false, false, false);
    }
    else
    {
        MeshBatch(EFinish::Violet, false).AddInstances(Palette, false, false, false);
        UE_LOG(LogTemp, Warning, TEXT("Spectrum Spire is using its violet fallback material."));
    }
}
