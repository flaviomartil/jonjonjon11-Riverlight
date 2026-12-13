constexpr TCHAR DistrictCeramicPath[] =
    TEXT("/Game/Riverlight/Art/RelayWaterfront/M_DistrictCeramic.M_DistrictCeramic");
constexpr TCHAR DistrictSignalPath[] =
    TEXT("/Game/Riverlight/Art/RelayWaterfront/M_DistrictSignal.M_DistrictSignal");
constexpr TCHAR DistrictWaterPath[] =
    TEXT("/Game/Riverlight/Art/RelayWaterfront/M_ArchiveCanalFlow.M_ArchiveCanalFlow");

void SetDistrictSurface(UInstancedStaticMeshComponent& Batch, UMaterialInterface& Surface,
    const FLinearColor& Color, float Strength = 1.0f, float Variation = 0.0f)
{
    auto* Instance = UMaterialInstanceDynamic::Create(&Surface, &Batch);
    Instance->SetVectorParameterValue(TEXT("Color"), Color);
    Instance->SetScalarParameterValue(TEXT("Strength"), Strength);
    Instance->SetScalarParameterValue(TEXT("SignalVariation"), Variation);
    Batch.SetMaterial(0, Instance);
}

void BuildRelayDistrict(FWaterfrontDressing& Art, UStaticMesh& Cube, UStaticMesh& Sphere,
    UMaterialInterface& Ceramic, UMaterialInterface& Signal)
{
    auto& Towers = Art.Group(Cube, TEXT("ArchiveCanalFrontTowers"), TEXT("42435F"), false, false);
    auto& BackTowers = Art.Group(Cube, TEXT("ArchiveCanalRearTowers"), TEXT("292940"), false, false);
    auto& Ribs = Art.Group(Cube, TEXT("ArchiveCanalTerraceRibs"), TEXT("484B64"), false, false);
    auto& DarkWindows = Art.Group(Cube, TEXT("ArchiveDarkWindowBands"), TEXT("20273A"), false, false);
    auto& VioletWindows = Art.Group(Cube, TEXT("ArchiveOccupiedVioletWindows"), TEXT("000000"), false, false);
    auto& AmberWindows = Art.Group(Cube, TEXT("ArchiveOccupiedWarmWindows"), TEXT("000000"), false, false);
    SetDistrictSurface(Towers, Ceramic, FLinearColor(0.085f, 0.105f, 0.18f));
    SetDistrictSurface(BackTowers, Ceramic, FLinearColor(0.077f, 0.069f, 0.14f));
    SetDistrictSurface(Ribs, Ceramic, FLinearColor(0.16f, 0.17f, 0.25f));
    SetDistrictSurface(VioletWindows, Signal, FLinearColor(0.37f, 0.27f, 0.72f), 0.92f);
    SetDistrictSurface(AmberWindows, Signal, FLinearColor(0.95f, 0.45f, 0.21f), 0.85f);

    struct FCanalTower
    {
        double X, Y, Height, Frontage, Depth;
        bool bBack;
    };
    const FCanalTower Skyline[] = {
        {-6660, -2180, 1220, 520, 410, false}, {-6940, -1440, 1610, 590, 510, false},
        {-6630, -655, 1030, 640, 400, false}, {-7150, 425, 1490, 590, 510, false},
        {-6870, 1230, 1110, 515, 410, false}, {-7330, 2000, 1580, 650, 530, false},
        {-7790, -2910, 1620, 690, 540, true}, {-8190, -1830, 2190, 850, 620, true},
        {-8540, -900, 1930, 690, 580, true}, {-8750, 110, 2520, 720, 620, true},
        {-8470, 1130, 1820, 740, 560, true}, {-9220, 2380, 2330, 810, 650, true},
        {-7910, 2980, 1440, 580, 510, true}
    };
    FRandomStream Facades(604701);
    for (const FCanalTower& Tower : Skyline)
    {
        const FVector Foot(Tower.X, Tower.Y, SeaZ - 25);
        auto& Mass = Tower.bBack ? BackTowers : Towers;
        const double Shoulder = Tower.Height * 0.75;
        Art.Place(Mass, Foot + FVector(0, 0, Shoulder / 2), FVector(Tower.Depth, Tower.Frontage, Shoulder));
        Art.Place(Mass, Foot + FVector(-Tower.Depth * 0.13, Tower.Frontage * 0.11, (Shoulder + Tower.Height) / 2),
            FVector(Tower.Depth * 0.74, Tower.Frontage * 0.67, Tower.Height - Shoulder));
        Art.Place(Ribs, Foot + FVector(0, 0, 106), FVector(Tower.Depth + 56, Tower.Frontage + 55, 25));
        Art.Place(Ribs, Foot + FVector(0, 0, Shoulder), FVector(Tower.Depth + 31, Tower.Frontage + 31, 29));
        for (double Z = 157; Z < Tower.Height - 62; Z += 112)
        {
            const bool bUpper = Z > Shoulder;
            const double Face = Tower.Depth * (bUpper ? 0.24 : 0.50);
            const double Width = Tower.Frontage * (bUpper ? 0.59 : 0.87);
            const double Shift = Tower.Frontage * (bUpper ? 0.11 : 0.0);
            Art.Place(DarkWindows, Foot + FVector(Face + 2, Shift, Z), FVector(5, Width, 35));
            for (int32 Bay = 0; Bay < 5; ++Bay)
            {
                const float Occupancy = Facades.FRand();
                if (Occupancy < (Tower.bBack ? 0.22f : 0.32f))
                {
                    Art.Place(Occupancy < 0.085f ? AmberWindows : VioletWindows,
                        Foot + FVector(Face + 5, Shift + Width * (Bay - 2) / 5, Z),
                        FVector(5, Width * 0.145, 25));
                }
            }
        }
    }

    auto& Edge = Art.Group(Cube, TEXT("RelayPromenadeCeramicEdges"), TEXT("25283B"), false, false);
    auto& Guide = Art.Group(Cube, TEXT("RelayJadeWayfinding"), TEXT("000000"), false, false);
    auto& Gold = Art.Group(Cube, TEXT("RelayLanternCrestLight"), TEXT("000000"), false, false);
    SetDistrictSurface(Edge, Ceramic, FLinearColor(0.115f, 0.128f, 0.18f));
    SetDistrictSurface(Guide, Signal, FLinearColor(0.10f, 0.81f, 0.74f), 1.9f, 0.18f);
    SetDistrictSurface(Gold, Signal, FLinearColor(1.0f, 0.48f, 0.16f), 2.3f, 0.06f);
    for (double X = -1204; X >= -1800; X -= 115)
    {
        for (const double Side : {-1.0, 1.0})
        {
            Art.Place(Edge, FVector(X, Side * 208, 121), FVector(103, 28, 6));
            Art.Place(Guide, FVector(X, Side * 198, 125), FVector(56, 3, 2));
        }
    }
    for (const double X : {-2125.0, -2270.0, -2435.0, -2720.0, -3160.0, -3480.0, -3765.0, -4050.0})
    {
        for (const double Side : {-1.0, 1.0})
        {
            Art.Place(Edge, FVector(X, Side * 318, 3.4), FVector(98, 34, 1.2));
            Art.Place(Guide, FVector(X, Side * 316, 4.2), FVector(72, 3, 0.5));
        }
    }

    // Open-sided elevated frames flank the bridge exit. The center and deck
    // remain open, including the approach to Mira on the positive Y side.
    for (const double Side : {-1.0, 1.0})
    {
        const FVector Lower(-1915, Side * 355, -38);
        const FVector Upper(-1970, Side * 382, 318);
        const FVector End(-2110, Side * 376, 318);
        Art.Beam(Edge, Lower, Upper, 39, 51);
        Art.Beam(Edge, Upper, End, 70, 26);
        Art.Beam(Ribs, Upper + FVector(0, 0, 19), End + FVector(-47, 0, 19), 86, 14);
        Art.Beam(Guide, Upper + FVector(0, -Side * 39, -10), End + FVector(-37, -Side * 39, -10), 3, 4);
    }

    // The Lantern Crest sits across the canal on the bridge axis. The open crown
    // frames the rear skyline and the west promenade retains its open approach.
    const double CrestX = -5700;
    Art.Place(Edge, FVector(CrestX, 0, -67), FVector(340, 992, 196));
    Art.Place(Ribs, FVector(CrestX, 0, 54), FVector(275, 835, 49));
    for (const double Side : {-1.0, 1.0})
    {
        const FVector Base(CrestX, Side * 355, 67);
        const FVector Elbow(CrestX - 18, Side * 267, 526);
        const FVector Shoulder(CrestX - 48, Side * 121, 822);
        const FVector Tip(CrestX - 62, Side * 44, 1018);
        Art.Beam(Edge, Base, Elbow, 116, 138);
        Art.Beam(Edge, Elbow, Shoulder, 88, 115);
        Art.Beam(Ribs, Shoulder, Tip, 60, 78);
        Art.Beam(Gold, Elbow + FVector(65, 0, 5), Shoulder + FVector(50, 0, 5), 9, 11);
        Art.Beam(Gold, Shoulder + FVector(49, 0, 4), Tip + FVector(43, 0, 4), 7, 8);
        Art.Beam(Ribs, Base + FVector(-88, 0, 0), Elbow + FVector(-84, Side * 117, -65), 47, 59);
    }
    Art.Place(Gold, FVector(CrestX - 18, 0, 747), FVector(71, 89, 106), FRotator(45, 0, 0));

    auto& Soil = Art.Group(Sphere, TEXT("RelayGardenSoil"), TEXT("3C4339"), false, false);
    auto& Stones = Art.Group(Sphere, TEXT("RelayGardenStoneEdges"), TEXT("626777"), false, false);
    auto& Bark = Art.Group(Cube, TEXT("RelayGardenBranches"), TEXT("59424B"), false, false);
    auto& Leaves = Art.Group(Sphere, TEXT("RelayGardenSpringUnderstory"), TEXT("49785F"), false, false);
    auto& Shoots = Art.Group(Sphere, TEXT("RelayGardenYoungSedge"), TEXT("83A95D"), false, false);
    auto& Petals = Art.Group(Sphere, TEXT("RelayGardenPaleBlossoms"), TEXT("F2D9E2"), false, false);
    auto& Buds = Art.Group(Sphere, TEXT("RelayGardenPinkBlossoms"), TEXT("D795B0"), false, false);
    const FVector Gardens[] = {FVector(-2250, -1100, 0), FVector(-2320, 1141, 0),
        FVector(-3450, -1128, 0), FVector(-3660, 1140, 0)};
    FRandomStream Nature(604719);
    for (const FVector& Bed : Gardens)
    {
        Art.Place(Soil, Bed + FVector(0, 0, 10), FVector(290, 174, 35));
        for (int32 Stone = 0; Stone < 14; ++Stone)
        {
            const double Angle = Stone * UE_DOUBLE_TWO_PI / 14.0;
            Art.Place(Stones, Bed + FVector(142 * FMath::Cos(Angle), 78 * FMath::Sin(Angle), 18),
                FVector(49, 32, Nature.FRandRange(24.f, 37.f)), FRotator(0, FMath::RadiansToDegrees(Angle) + 90, 0));
        }
        const FVector Heel = Bed + FVector(-23, 4, 20);
        const FVector Fork = Bed + FVector(1, 3, 141);
        Art.Beam(Bark, Heel, Fork, 27, 25);
        for (int32 Arm = 0; Arm < 5; ++Arm)
        {
            const double Angle = Arm * UE_DOUBLE_TWO_PI / 5.0 + Nature.FRandRange(-0.36f, 0.36f);
            const FVector Reach(FMath::Cos(Angle), FMath::Sin(Angle) * 0.65, 0);
            const FVector Knuckle = Fork + Reach * 58 + FVector(0, 0, 62 + Arm * 7);
            const FVector Crown = Fork + Reach * (111 + Arm * 9) + FVector(0, 0, 92 + Arm * 22);
            Art.Beam(Bark, Fork, Knuckle, 13, 14);
            Art.Beam(Bark, Knuckle, Crown, 7, 9);
            for (int32 Spray = 0; Spray < 4; ++Spray)
            {
                const FVector Tip = Crown + FVector(Nature.FRandRange(-29.f,29.f), Nature.FRandRange(-22.f,22.f),
                    Nature.FRandRange(-16.f,24.f));
                Art.Beam(Bark, Knuckle, Tip, 3.5, 4.0);
                for (int32 Cluster = 0; Cluster < 4; ++Cluster)
                {
                    const FVector Offset(Nature.FRandRange(-23.f,23.f), Nature.FRandRange(-13.f,13.f),
                        Nature.FRandRange(-14.f,14.f));
                    Art.Place((Arm + Spray + Cluster) % 4 == 0 ? Buds : Petals, Tip + Offset,
                        FVector(Nature.FRandRange(26.f,49.f), Nature.FRandRange(18.f,38.f), Nature.FRandRange(17.f,31.f)));
                }
            }
        }
        for (int32 Tuft = 0; Tuft < 15; ++Tuft)
        {
            const FVector Base = Bed + FVector(Nature.FRandRange(-119.f,119.f), Nature.FRandRange(-55.f,55.f), 25);
            Art.Place(Leaves, Base, FVector(34, 25, 38));
            for (const double Lean : {-24.0, 7.0, 26.0})
            {
                Art.Place(Shoots, Base + FVector(Lean * 0.42, 0, 17),
                    FVector(5, 7, Nature.FRandRange(24.f,46.f)), FRotator(Lean, Tuft * 71, 0));
            }
        }
    }

    // Controlled local fill under the two existing awnings closest to the lessons.
    const FVector LessonLights[] = {FVector(-2170, 190, 310), FVector(-3035, -24, 286)};
    for (const FVector& Position : LessonLights)
    {
        auto* Lamp = NewObject<UPointLightComponent>(&Art.Owner);
        Art.Owner.AddInstanceComponent(Lamp);
        Lamp->SetupAttachment(Art.Root);
        Lamp->SetMobility(EComponentMobility::Movable);
        Lamp->SetRelativeLocation(Position);
        Lamp->SetCastShadows(false);
        Lamp->SetIntensityUnits(ELightUnits::Candelas);
        Lamp->SetIntensity(2500.f);
        Lamp->SetAttenuationRadius(490.f);
        Lamp->SetLightColor(FLinearColor(1.0f, 0.73f, 0.59f));
        Lamp->RegisterComponent();
    }
}
