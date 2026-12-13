void ARiverlightNeonBattleCity::BuildExchangeGardens()
{
    const auto LoadMesh = [](const TCHAR* Path) { return LoadObject<UStaticMesh>(nullptr, Path); };
    auto* Cherry = LoadMesh(TEXT("/Game/Riverlight/Art/NeonSiege/SM_ExchangeCherry.SM_ExchangeCherry"));
    auto* Weeping = LoadMesh(TEXT("/Game/Riverlight/Art/NeonSiege/SM_ExchangeCherryWeeping.SM_ExchangeCherryWeeping"));
    auto* Shrub = Weeping ? Weeping : Cherry;
    auto* Stone = LoadMesh(TEXT("/Game/Riverlight/Art/SunlitRuin/Meshes/SM_CoastOutcrop.SM_CoastOutcrop"));
    auto* Plane = LoadMesh(TEXT("/Engine/BasicShapes/Plane.Plane"));
    auto* Petal = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Riverlight/Art/NeonSiege/M_ExchangeDriftingPetals.M_ExchangeDriftingPetals"));
    if (!Cherry)
    {
        Cherry = Weeping;
    }

    const auto MakeBatch = [&](const TCHAR* Name, UStaticMesh* Mesh, UMaterialInterface* Material = nullptr)
        -> UInstancedStaticMeshComponent*
    {
        if (!Mesh)
        {
            return nullptr;
        }
        auto* Batch = NewObject<UInstancedStaticMeshComponent>(this, Name);
        AddInstanceComponent(Batch);
        Batch->SetupAttachment(CityRoot);
        Batch->SetMobility(EComponentMobility::Movable);
        Batch->SetStaticMesh(Mesh);
        if (Material)
        {
            Batch->SetMaterial(0, Material);
        }
        Batch->SetCollisionProfileName(TEXT("NoCollision"));
        Batch->SetGenerateOverlapEvents(false);
        Batch->SetCanEverAffectNavigation(false);
        Batch->SetCastShadow(false);
        Batch->RegisterComponent();
        return Batch;
    };
    auto* Blossoms = MakeBatch(TEXT("ExchangeYoshino"), Cherry);
    auto* WeepingBlossoms = MakeBatch(TEXT("ExchangeWeepingCherry"), Weeping);
    auto* Understory = MakeBatch(TEXT("ExchangeWindShrubs"), Shrub);
    auto* Outcrops = MakeBatch(TEXT("ExchangeShoreStone"), Stone);
    auto* Drift = Petal ? MakeBatch(TEXT("ExchangeFallingBlossoms"), Plane, Petal) : nullptr;
    if (Drift)
    {
        Drift->SetBoundsScale(4.0f);
        Drift->SetCullDistances(3400, 5000);
        auto* Dew = UMaterialInstanceDynamic::Create(Petal, this);
        Dew->SetVectorParameterValue(TEXT("Base"), FLinearColor(.36f, .87f, .94f));
        Dew->SetVectorParameterValue(TEXT("Accent"), FLinearColor(.33f, 1.18f, 1.36f));
        Dew->SetScalarParameterValue(TEXT("FallDistanceCm"), 42.f);
        Dew->SetScalarParameterValue(TEXT("SwayCm"), 18.f);
        Dew->SetScalarParameterValue(TEXT("DriftCm"), 40.f);
        Dew->SetScalarParameterValue(TEXT("DriftSpeed"), .115f);
        Dew->SetScalarParameterValue(TEXT("FlutterCm"), 2.1f);
        Dew->SetScalarParameterValue(TEXT("GlowStrength"), .46f);
        auto* PoolMotes = MakeBatch(TEXT("ExchangeRunnelMotes"), Plane, Dew);
        PoolMotes->SetBoundsScale(2.0f);
        PoolMotes->SetCullDistances(1900, 3100);
        for (int32 Index = 0; Index < 24; ++Index)
        {
            const double Phase = Index / 23.0;
            const FVector At(793.0 + Phase * 400.0, 604.0 + FMath::Sin(Index * 2.39) * (68 + Phase * 27),
                94 + (Index * 29 % 61));
            const double Size = .019 + (Index % 5) * .003;
            PoolMotes->AddInstance(FTransform(FRotator(-72 + Index % 5 * 29, Index * 51.0, Index * 7.0),
                At, FVector(Size)));
        }
    }

    const auto Plant = [](UInstancedStaticMeshComponent& Batch, const FVector& Ground,
        const FVector& Size, double Yaw)
    {
        const FBox Bounds = Batch.GetStaticMesh()->GetBoundingBox();
        const FVector Scale = Size / Bounds.GetSize().ComponentMax(FVector(1.0));
        const FVector Pivot(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Min.Z);
        const FQuat Facing(FVector::UpVector, FMath::DegreesToRadians(Yaw));
        const FTransform Pose(Facing, Ground - Facing.RotateVector(Pivot * Scale), Scale);
        return FCityPiece{&Batch, Batch.AddInstance(Pose), Pose};
    };

    struct FGarden
    {
        FVector Ground;
        double Scale;
        double Yaw;
        bool bWeeping;
    };
    const FGarden Gardens[] = {
        {{535, 615, 0}, 1.0, 36.0, false},
        {{1560, 735, 0}, .82, 113.0, true},
        {{1830, 1630, 0}, .73, 218.0, false}
    };
    FRandomStream Form(42189);
    constexpr int32 BedsPerGarden = 4;
    constexpr int32 ClustersPerBed = 3;
    int32 DamageableBeds = 0;
    int32 BedPieces = 0;
    for (const FGarden& Garden : Gardens)
    {
        const FVector& Ground = Garden.Ground;
        const double Scale = Garden.Scale;
        auto* Canopy = Garden.bWeeping && WeepingBlossoms ? WeepingBlossoms : Blossoms;
        if (Canopy)
        {
            TArray<FCityPiece> TreeAssembly;
            const FVector MeshSize = Garden.bWeeping ? FVector(486, 408, 400) : FVector(534, 483, 454);
            TreeAssembly.Add(Plant(*Canopy, Ground + FVector(0, 0, 12 * Scale), MeshSize * Scale, Garden.Yaw));
            if (Drift)
            {
                constexpr int32 PetalsPerTree = 30;
                for (int32 Index = 0; Index < PetalsPerTree; ++Index)
                {
                    const double Angle = Index * 2.39996;
                    const double Radius = FMath::Sqrt(Form.FRand()) * 124.0 * Scale;
                    const FVector At = Ground + FVector(FMath::Cos(Angle) * Radius,
                        FMath::Sin(Angle) * Radius, (MeshSize.Z - Form.FRandRange(21.f, 82.f)) * Scale);
                    const double Size = Form.FRandRange(8.f, 17.f) * Scale * .01;
                    const FTransform Pose(FRotator(Form.FRandRange(-73.f, 73.f), Index * 47.0,
                        Form.FRandRange(-48.f, 48.f)), At, FVector(Size));
                    TreeAssembly.Add({Drift, Drift->AddInstance(Pose), Pose});
                }
            }
            // A narrow physical damage target stays on the trunk. The whole visible crown follows its owner.
            const FTransform Trunk(FRotator::ZeroRotator, Ground + FVector(0, 0, 118 * Scale),
                FVector(56, 56, 215) * Scale * .01);
            const int32 Tree = AddDecorativeBreakable(EFinish::Frame, EFinish::Plum, Trunk, 24.f, MoveTemp(TreeAssembly));
            Breakables[Tree].bStreetFixture = true;
        }

        const FVector BedRadius(112.0, 98.0, 0);
        TArray<FCityPiece> Beds[BedsPerGarden];
        for (int32 Cluster = 0; Cluster < BedsPerGarden * ClustersPerBed; ++Cluster)
        {
            const double Angle = UE_DOUBLE_TWO_PI * Cluster / 12.0;
            const FVector Outward(FMath::Cos(Angle), FMath::Sin(Angle), 0);
            const FVector Edge = Ground + Outward * BedRadius * Scale;
            auto& Bed = Beds[Cluster / ClustersPerBed];
            if (Outcrops)
            {
                Bed.Add(Plant(*Outcrops, Edge - FVector(0, 0, 4.0), FVector(
                    Form.FRandRange(48.f, 72.f), Form.FRandRange(34.f, 49.f), Form.FRandRange(18.f, 33.f)) * Scale,
                    FMath::RadiansToDegrees(Angle) + Form.FRandRange(47.f, 123.f)));
            }
            if (Cluster % 3 == 0)
            {
                Bed.Add(Place(EFinish::Aqua, Edge + Outward * 19.0 * Scale + FVector(0, 0, 2.8),
                    FVector(20, 3.5, 1.3) * Scale, false, FMath::RadiansToDegrees(Angle) + 90.0));
            }
            if (Understory && Cluster % 2 == 1)
            {
                const double Size = Form.FRandRange(34.f, 67.f) * Scale;
                Bed.Add(Plant(*Understory, Ground + Outward * BedRadius * (.66 * Scale), FVector(Size, Size * .85, Size * .66),
                    FMath::RadiansToDegrees(Angle) + Form.FRandRange(0.f, 90.f)));
            }
        }
        for (int32 BedIndex = 0; BedIndex < BedsPerGarden; ++BedIndex)
        {
            auto& Bed = Beds[BedIndex];
            FBox Bounds(ForceInit);
            for (const FCityPiece& Piece : Bed)
            {
                Bounds += Piece.Batch->GetStaticMesh()->GetBoundingBox().TransformBy(Piece.Transform);
            }
            if (!Bounds.IsValid)
            {
                continue;
            }
            Bounds = Bounds.ExpandBy(7.0);
            Bounds.Max.Z = FMath::Max(Bounds.Max.Z, Ground.Z + 47.0);
            const FTransform DamageVolume(FQuat::Identity, Bounds.GetCenter(), Bounds.GetSize() * .01);
            BedPieces += Bed.Num();
            ++DamageableBeds;
            const int32 Index = AddDecorativeBreakable(EFinish::Slate, EFinish::Jade, DamageVolume, 27.f, MoveTemp(Bed));
            auto& Part = Breakables[Index];
            Part.bStreetFixture = true;
            Part.ExchangeGardenBed = static_cast<int32>(&Garden - Gardens) * BedsPerGarden + BedIndex;
            // Combat checks the authored volume directly. The greenery keeps the walking and flight lane open.
            Part.Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        }
    }

    AddPracticalLight(TEXT("ExchangeWestGardenFill"), {515, 455, 146}, {.94f, .47f, .36f}, 118.f, 485.f);
    AddPracticalLight(TEXT("ExchangeEastGardenFill"), {1640, 640, 119}, {.71f, .53f, 1.0f}, 98.f, 520.f);
    UE_LOG(LogTemp, Display, TEXT("Current Exchange gardens: trees=%d drift=%d rocks=%d shrubs=%d."),
        Blossoms != nullptr, Drift ? Drift->GetInstanceCount() : 0,
        Outcrops ? Outcrops->GetInstanceCount() : 0, Understory ? Understory->GetInstanceCount() : 0);
    UE_LOG(LogTemp, Display, TEXT("Neon Exchange breakable garden beds=%d pieces=%d."), DamageableBeds, BedPieces);
}
