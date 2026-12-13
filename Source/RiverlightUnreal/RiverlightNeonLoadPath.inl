// North landmark lesson. The indicators follow the same breakable IDs as the collision and combat paths.
namespace
{
    const FVector LoadPathStand(-782.0, 2950.0, 0.0);

    constexpr uint8 SouthPanelClear = 1 << 0;
    constexpr uint8 EastPanelClear = 1 << 1;
    constexpr uint8 SupportReleased = 1 << 2;
    constexpr uint8 BothPanelsClear = SouthPanelClear | EastPanelClear;

    const TCHAR* LoadPathPrompt(uint8 State)
    {
        if (State & SupportReleased)
        {
            return TEXT("Column released. Three lost columns in one story release the floors above.");
        }
        if ((State & BothPanelsClear) == BothPanelsClear)
        {
            return TEXT("Both panels open. Land a powerful hit on the lit column.");
        }
        if (State & SouthPanelClear)
        {
            return TEXT("A open. Round the corner to open panel B.");
        }
        if (State & EastPanelClear)
        {
            return TEXT("B open. Return around the corner to open panel A.");
        }
        return TEXT("Open panels A and B on the two faces of this corner.");
    }
}

void ARiverlightNeonBattleCity::BuildLoadPathExhibit()
{
    if (!Breakables.IsValidIndex(LoadPathColumn))
    {
        return;
    }
    const auto& Column = Breakables[LoadPathColumn];

    const auto Sign = [this](const TCHAR* Name, const FVector& At, double Yaw, float Size, FColor Color)
    {
        auto* Message = NewObject<UTextRenderComponent>(this, Name);
        AddInstanceComponent(Message);
        Message->SetupAttachment(CityRoot);
        Message->SetRelativeLocation(At);
        Message->SetRelativeRotation(FRotator(0, Yaw, 0));
        Message->SetHorizontalAlignment(EHTA_Center);
        Message->SetVerticalAlignment(EVRTA_TextCenter);
        Message->SetWorldSize(Size);
        Message->SetTextRenderColor(Color);
        Message->RegisterComponent();
        return Message;
    };
    const auto AttachPanelMarker = [&](int32 PanelIndex, const FVector& Facing, EFinish Accent, bool bPanelA)
    {
        auto& Panel = Breakables[PanelIndex];
        const double Depth = FMath::Abs(FVector::DotProduct(Panel.Bounds.GetExtent(), Facing));
        const FVector At = Panel.Bounds.GetCenter() + Facing * (Depth + 9.0);
        const FVector Across = FVector::CrossProduct(FVector::UpVector, Facing);
        const FVector MarkSize(FMath::Abs(Across.X) * 105.0 + 3.0,
            FMath::Abs(Across.Y) * 105.0 + 3.0, 4.0);
        // The markings are owned by the panel and leave when its actual collision is removed.
        Panel.Pieces.Add(Place(Accent, At - FVector(0, 0, 71), MarkSize));
        Panel.Pieces.Add(Place(Accent, At - FVector(0, 0, 91), MarkSize));
        auto& Batch = MeshBatch(Accent, false);
        const FVector Glyph = At + Facing * 4.0 - FVector(0, 0, 34);
        const auto Stroke = [&](const FVector2D& From, const FVector2D& To)
        {
            const FVector Start = Glyph - Across * From.X + FVector::UpVector * From.Y;
            const FVector End = Glyph - Across * To.X + FVector::UpVector * To.Y;
            const FTransform Shape((End - Start).Rotation(), (Start + End) * .5,
                FVector((End - Start).Size() + 3, 3, 3) * .01);
            Panel.Pieces.Add({&Batch, Batch.AddInstance(Shape), Shape});
        };
        if (bPanelA)
        {
            Stroke({-21, -25}, {0, 25});
            Stroke({0, 25}, {21, -25});
            Stroke({-13, -8}, {13, -8});
        }
        else
        {
            Stroke({-16, -25}, {-16, 25});
            Stroke({-16, 25}, {10, 25});
            Stroke({10, 25}, {19, 13});
            Stroke({19, 13}, {10, 0});
            Stroke({10, 0}, {-16, 0});
            Stroke({10, 0}, {22, -11});
            Stroke({22, -11}, {14, -25});
            Stroke({14, -25}, {-16, -25});
        }
    };

    // X-face first, Y-face second. The city teaches from the south approach.
    AttachPanelMarker(Column.RequiredPanels[1], -FVector::RightVector, EFinish::Aqua, true);
    AttachPanelMarker(Column.RequiredPanels[0], FVector::ForwardVector, EFinish::Amber, false);

    const FVector Core = Column.Bounds.GetCenter();
    const FVector LightAt(Core.X + Column.Bounds.GetExtent().X - 3,
        Core.Y - Column.Bounds.GetExtent().Y + 3, Core.Z);
    auto* Guide = NewObject<UStaticMeshComponent>(this, TEXT("LoadPathExposedColumn"));
    AddInstanceComponent(Guide);
    Guide->SetupAttachment(CityRoot);
    Guide->SetMobility(EComponentMobility::Movable);
    Guide->SetStaticMesh(Cube);
    Guide->SetMaterial(0, Finishes[static_cast<int32>(EFinish::Aqua)]);
    Guide->SetRelativeTransform(FTransform(FRotator(0, 45, 0), LightAt, FVector(.14, .14, 4.65)));
    Guide->SetCollisionProfileName(TEXT("NoCollision"));
    Guide->SetGenerateOverlapEvents(false);
    Guide->SetCanEverAffectNavigation(false);
    Guide->SetCastShadow(false);
    Guide->SetHiddenInGame(true);
    Guide->RegisterComponent();
    LoadPathCoreLight = Guide;

    const FVector SignBase(-974.0, 3095.0, 132.0);
    Place(EFinish::Frame, SignBase, {402, 22, 132});
    Place(EFinish::DarkGlass, SignBase - FVector(0, 12, 0), {392, 6, 121});
    Place(EFinish::Aqua, SignBase + FVector(0, -16, 57), {375, 3, 2.5});
    Place(EFinish::Frame, SignBase - FVector(162, 0, 101), {14, 26, 62});
    Place(EFinish::Frame, SignBase + FVector(162, 0, -101), {14, 26, 62});
    LoadPathBoard = Sign(TEXT("LoadPathReadout"), SignBase - FVector(0, 16.0, 2.0), -90.0, 14.f,
        FColor(230, 245, 250));
    AddPracticalLight(TEXT("LoadPathSignWash"), SignBase - FVector(0, 78, -75),
        FLinearColor(.40f, .73f, .93f), 240.f, 480.f);

    for (const FVector At : {LoadPathStand, FVector(-772, 3025, 0), FVector(-758, 3142, 0), FVector(-728, 3248, 0)})
    {
        Place(EFinish::Aqua, At + FVector(-14, 0, 2.5), {26, 3.5, 1.5}, false, 39.0);
        Place(EFinish::Aqua, At + FVector(6, 0, 2.5), {26, 3.5, 1.5}, false, 141.0);
    }
    RefreshLoadPathExhibit();
}

void ARiverlightNeonBattleCity::RefreshLoadPathExhibit()
{
    if (!LoadPathBoard || !LoadPathCoreLight || !Breakables.IsValidIndex(LoadPathColumn))
    {
        return;
    }
    const auto& Column = Breakables[LoadPathColumn];
    const bool bSouthOpen = Breakables[Column.RequiredPanels[1]].bBroken;
    const bool bEastOpen = Breakables[Column.RequiredPanels[0]].bBroken;
    const uint8 Current = (bSouthOpen ? SouthPanelClear : 0)
        | (bEastOpen ? EastPanelClear : 0) | (Column.bBroken ? SupportReleased : 0);
    if (Current == LoadPathDisplayState)
    {
        return;
    }
    LoadPathDisplayState = Current;
    LoadPathCoreLight->SetHiddenInGame(Current != BothPanelsClear);

    const TCHAR* Result = Column.bBroken ? TEXT("COLUMN RELEASED") : Current == BothPanelsClear
        ? TEXT("COLUMN EXPOSED") : TEXT("COLUMN INTACT");
    LoadPathBoard->SetText(FText::FromString(FString::Printf(TEXT("LOAD PATH\nA %s   B %s\n%s"),
        bSouthOpen ? TEXT("OPEN") : TEXT("SOLID"), bEastOpen ? TEXT("OPEN") : TEXT("SOLID"), Result)));
}

FString ARiverlightNeonBattleCity::GetLoadPathCue(const FVector& WorldPosition) const
{
    const FVector At = GetActorTransform().InverseTransformPosition(WorldPosition);
    if (LoadPathDisplayState == MAX_uint8 || At.Z > 680 || At.Z < -30
        || FVector::DistSquared2D(At, FVector(-770, 3405, 0)) > FMath::Square(770.0))
    {
        return GetLandmarkSupportCue(At);
    }
    if (LoadPathDisplayState & SupportReleased)
    {
        const FString LandmarkCue = GetLandmarkSupportCue(At);
        if (!LandmarkCue.IsEmpty())
        {
            return LandmarkCue;
        }
    }
    return FString::Printf(TEXT("NORTH LANDMARK   |   %s"), LoadPathPrompt(LoadPathDisplayState));
}
