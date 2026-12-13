#include "RiverlightWaterfrontScene.h"
#include "RiverlightPracticeGate.h"
#include "RiverlightWaterfrontProp.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputCoreTypes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/Color.h"
#include "Math/RandomStream.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightWaterfrontScene, Log, All);

namespace
{
constexpr double SeaZ = -162.0;
constexpr double BridgeStart = -1908.0;
constexpr double BridgeEnd = -1115.0;
constexpr double PromenadeWest = -4195.0;
constexpr double PromenadeEast = -1872.0;
constexpr double ShoreEntranceWest = -3084.0;
constexpr double ShoreEntranceEast = -2854.0;
constexpr double ShoreCenterX = (ShoreEntranceWest + ShoreEntranceEast) * 0.5;
const FVector ElementBenchOrigin(-3310, -1142, 0);
constexpr double EnergyScaleMaxEv = 25.0;
constexpr double EnergyScaleWidthCm = 208.0;
constexpr float ElementSelectionSeconds = 0.28f;

enum class EIsotopeBasis : uint8 { Unavailable, Natural, EvaluatedReference, NistReference };

struct FCatalogElement
{
    int32 AtomicNumber;
    const TCHAR* Symbol;
    const TCHAR* Name;
    int32 MassNumber;
    EIsotopeBasis IsotopeBasis;

    bool HasIsotope() const { return IsotopeBasis != EIsotopeBasis::Unavailable && MassNumber >= AtomicNumber; }
};

#include "RiverlightElementCatalog.inl"

struct FEnergyExample
{
    const TCHAR* GroundState;
    double FirstIonizationEv;
    bool bTheoretical;
};

// NIST ASD v5.12, neutral spectra H I, He I and Li I. See Docs/ELEMENT-BENCH.md.
constexpr FEnergyExample EnergyExamples[] = {
    {TEXT("1s\u00B9"), 13.598434599702, true},
    {TEXT("1s\u00B2"), 24.587389011, false},
    {TEXT("1s\u00B2 2s\u00B9"), 5.391714996, false}
};

FText ElementReadout(int32 Index)
{
    const FCatalogElement& Element = ElementCatalog[Index];
    const bool bHasIsotope = Element.HasIsotope();
    const FText Neutrons = bHasIsotope ? FText::AsNumber(Element.MassNumber - Element.AtomicNumber)
        : NSLOCTEXT("RiverlightWaterfront", "UnknownNeutrons", "unlisted");
    FText Isotope = NSLOCTEXT("RiverlightWaterfront", "NoBenchIsotope", "No reference isotope listed");
    if (bHasIsotope)
    {
        const FText Basis = Element.IsotopeBasis == EIsotopeBasis::Natural
            ? NSLOCTEXT("RiverlightWaterfront", "NaturalIsotope", "most abundant natural")
            : NSLOCTEXT("RiverlightWaterfront", "ReferenceIsotope", "reference isotope");
        Isotope = FText::Format(NSLOCTEXT("RiverlightWaterfront", "BenchIsotope", "{0}-{1} | {2}"),
            FText::FromString(Element.Name), FText::AsNumber(Element.MassNumber), Basis);
    }
    FText Energy = NSLOCTEXT("RiverlightWaterfront", "BenchNoEnergy", "First ionization examples: H / He / Li");
    if (Index < UE_ARRAY_COUNT(EnergyExamples))
    {
        const FEnergyExample& Example = EnergyExamples[Index];
        const FString Ev = FString::Printf(TEXT("%s%.4f%s"), Example.bTheoretical ? TEXT("(") : TEXT(""),
            Example.FirstIonizationEv, Example.bTheoretical ? TEXT(")") : TEXT(""));
        Energy = FText::Format(NSLOCTEXT("RiverlightWaterfront", "BenchEnergyExample",
            "Ground state {0}\nFirst ionization energy {1} eV"),
            FText::FromString(Example.GroundState), FText::FromString(Ev));
    }
    return FText::Format(NSLOCTEXT("RiverlightWaterfront", "CatalogElementReadout",
        "Z {0}  {1}  {2}  |  neutral\nProtons {0}    Electrons {0}    Neutrons {3}\n{4}\n{5}"),
        FText::AsNumber(Element.AtomicNumber), FText::FromString(Element.Symbol), FText::FromString(Element.Name),
        Neutrons, Isotope, Energy);
}

FTransform EnergyFillTransform(double EnergyEv)
{
    const double WidthCm = EnergyScaleWidthCm * (EnergyEv / EnergyScaleMaxEv);
    return FTransform(FQuat::Identity, ElementBenchOrigin + FVector((WidthCm - EnergyScaleWidthCm) * 0.5, 16, 126),
        FVector(WidthCm, 4, 8) / 100.0);
}

class FWaterfrontDressing
{
public:
    FWaterfrontDressing(AActor& Stage, UMaterialInterface& Surface)
        : Owner(Stage), Material(Surface)
    {
        Root = NewObject<USceneComponent>(&Owner, TEXT("WaterfrontRoot"));
        Owner.SetRootComponent(Root);
        Owner.AddInstanceComponent(Root);
        Root->SetMobility(EComponentMobility::Static);
        Root->RegisterComponent();
    }

    UInstancedStaticMeshComponent& Group(UStaticMesh& Mesh, const TCHAR* Name, const TCHAR* Hex,
        bool bBlocks = false, bool bShadows = true, float Roughness = 0.82f,
        EComponentMobility::Type Mobility = EComponentMobility::Static)
    {
        auto* Group = NewObject<UInstancedStaticMeshComponent>(&Owner, FName(Name));
        Owner.AddInstanceComponent(Group);
        Group->SetupAttachment(Root);
        Group->SetMobility(Mobility);
        Group->SetStaticMesh(&Mesh);
        Group->SetCollisionProfileName(bBlocks ? TEXT("BlockAll") : TEXT("NoCollision"));
        Group->SetGenerateOverlapEvents(false);
        Group->SetCastShadow(bShadows);
        auto* Paint = UMaterialInstanceDynamic::Create(&Material, Group);
        Paint->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FColor::FromHex(Hex)));
        Paint->SetScalarParameterValue(TEXT("Roughness"), Roughness);
        Group->SetMaterial(0, Paint);
        Group->RegisterComponent();
        return *Group;
    }

    int32 Place(UInstancedStaticMeshComponent& Group, const FVector& Position, const FVector& Size,
        const FRotator& Rotation = FRotator::ZeroRotator)
    {
        ++Count;
        return Group.AddInstance(FTransform(Rotation, Position, Size / 100.0));
    }

    void Beam(UInstancedStaticMeshComponent& Group, const FVector& A, const FVector& B, double Width, double Height)
    {
        const FVector Delta = B - A;
        Place(Group, (A + B) * 0.5, FVector(Delta.Size(), Width, Height), Delta.Rotation());
    }

    UTextRenderComponent& Sign(const TCHAR* UniqueName, const FText& Label, const FVector& Position, float Size,
        const FRotator& Rotation = FRotator::ZeroRotator)
    {
        auto* Sign = NewObject<UTextRenderComponent>(&Owner, FName(UniqueName));
        Owner.AddInstanceComponent(Sign);
        Sign->SetupAttachment(Root);
        Sign->SetMobility(EComponentMobility::Static);
        Sign->SetRelativeLocationAndRotation(Position, Rotation);
        Sign->SetHorizontalAlignment(EHTA_Center);
        Sign->SetVerticalAlignment(EVRTA_TextCenter);
        Sign->SetWorldSize(Size);
        Sign->SetTextRenderColor(FColor(255, 234, 179));
        Sign->SetText(Label);
        Sign->SetCastShadow(false);
        Sign->RegisterComponent();
        return *Sign;
    }

    AActor& Owner;
    UMaterialInterface& Material;
    USceneComponent* Root = nullptr;
    int32 Count = 0;
};

#include "RiverlightRelayWaterfront.inl"

void BuildHarborWater(FWaterfrontDressing& Art, UStaticMesh& Cube, UStaticMesh& Sphere,
    UMaterialInterface* CanalFlow)
{
    auto& Tide = Art.Group(Cube, TEXT("HarborWater"), TEXT("527F8B"), false, false, 0.37f);
    auto& Shoal = Art.Group(Sphere, TEXT("HarborShoals"), TEXT("6C98A0"), false, false, 0.42f);
    auto& Gravel = Art.Group(Sphere, TEXT("HarborStoneBank"), TEXT("798D85"), false, false);
    auto& Land = Art.Group(Sphere, TEXT("HarborGrassyBanks"), TEXT("819A72"), false, false);
    auto& Islets = Art.Group(Sphere, TEXT("HarborHeadlands"), TEXT("678589"), false, false);
    auto& Sand = Art.Group(Sphere, TEXT("HarborSandBars"), TEXT("B6B49B"), false, false);
    auto& LongGlints = Art.Group(Cube, TEXT("HarborDistantShimmer"), TEXT("779EA7"), false, false);
    auto& MovingFoam = Art.Group(Cube, TEXT("HarborMovingFoam"), TEXT("BAD3CF"), false, false,
        0.66f, EComponentMobility::Movable);

    if (CanalFlow)
    {
        SetDistrictSurface(Tide, *CanalFlow, FLinearColor(0.105f, 0.165f, 0.31f));
    }
    Art.Place(Tide, FVector(-9750.0, 0, SeaZ - 10), FVector(17170, 21400, 20));
    for (const double Side : {-1.0, 1.0})
    {
        Art.Place(Shoal, FVector(-1640, Side * 2370, SeaZ - 16), FVector(1720, 3860, 35), FRotator(0, Side * 12, 0));
        Art.Place(Sand, FVector(-1310, Side * 2410, SeaZ + 1), FVector(1510, 3770, 45), FRotator(0, Side * 12, 0));
        Art.Place(Land, FVector(-780, Side * 2690, -372), FVector(1690, 4550, 673), FRotator(0, Side * 10, 0));
        Art.Place(Land, FVector(-1890, Side * 3920, -410), FVector(1150, 1470, 630));
        Art.Place(Land, FVector(-4405, Side * 1695, -374), FVector(1010, 1070, 640));
        Art.Place(Shoal, FVector(-4850, Side * 1460, SeaZ - 22), FVector(1860, 1470, 46));
        Art.Place(Gravel, FVector(-4470, Side * 1370, SeaZ + 12), FVector(520, 390, 106));
        if (CanalFlow)
        {
            continue;
        }
        Art.Place(Islets, FVector(-8640, Side * 3775, -433), FVector(2510, 3310, 1182), FRotator(0, Side * 15, 0));
        Art.Place(Islets, FVector(-12460, Side * 1175, -540), FVector(5080, 4110, 1740), FRotator(0, Side * 24, 0));
    }

    FRandomStream Scatter(150021);
    TArray<FTransform> WakeStart;
    WakeStart.Reserve(16);
    for (int32 Index = 0; Index < 36; ++Index)
    {
        const double Side = Index % 2 == 0 ? 1.0 : -1.0;
        const double X = -1430.0 - Index * 41.0 + Scatter.FRandRange(-99.0f, 99.0f);
        const double Y = Side * (X > -1860.0 ? Scatter.FRandRange(232.0f, 382.0f) : Scatter.FRandRange(1162.0f, 1392.0f));
        if (Index < 16)
        {
            const FVector Where(X, Y, SeaZ + 1.8);
            const FRotator Turn(0, Scatter.FRandRange(-8.0f, 8.0f), 0);
            const FVector Size(Scatter.FRandRange(40.0f, 97.0f), Scatter.FRandRange(2.0f, 5.0f), 1.0);
            Art.Place(MovingFoam, Where, Size, Turn);
            WakeStart.Emplace(Turn, Where, Size / 100.0);
        }
        else
        {
            Art.Place(Gravel, FVector(-1340 + Scatter.FRandRange(-450.0f, 330.0f), Side * Scatter.FRandRange(880.0f, 3330.0f), SeaZ - 12),
                FVector(Scatter.FRandRange(48.0f, 161.0f), Scatter.FRandRange(33.0f, 106.0f), Scatter.FRandRange(61.0f, 166.0f)));
        }
    }

    for (int32 Index = 0; Index < (CanalFlow ? 0 : 68); ++Index)
    {
        const double Side = Index % 2 == 0 ? 1.0 : -1.0;
        Art.Place(LongGlints, FVector(Scatter.FRandRange(-11750.0f, -2400.0f), Side * Scatter.FRandRange(1640.0f, 4940.0f), SeaZ + 1.1),
            FVector(Scatter.FRandRange(12.0f, 49.0f), Scatter.FRandRange(72.0f, 403.0f), 0.9), FRotator(0, -7, 0));
    }

    // The moving foam dresses the harbor edge. Wave-bench measurements use their own surface and clock.
    auto* World = Art.Owner.GetWorld();
    TWeakObjectPtr<UInstancedStaticMeshComponent> WeakFoam(&MovingFoam);
    FTimerHandle FoamUpdate;
    World->GetTimerManager().SetTimer(FoamUpdate,
        FTimerDelegate::CreateWeakLambda(&Art.Owner, [WeakFoam, WakeStart = MoveTemp(WakeStart)]()
        {
            auto* Foam = WeakFoam.Get();
            if (!Foam)
            {
                return;
            }
            const double Time = Foam->GetWorld()->GetTimeSeconds();
            for (int32 Index = 0; Index < WakeStart.Num(); ++Index)
            {
                FTransform Crest = WakeStart[Index];
                const double Phase = Time * 1.46 + Index * 0.91;
                Crest.AddToTranslation(FVector(FMath::Sin(Phase * 0.8) * 10.0, FMath::Cos(Phase) * 13.0, 0.0));
                const FVector Scale = Crest.GetScale3D();
                Crest.SetScale3D(FVector(Scale.X * (0.82 + 0.18 * FMath::Sin(Phase)), Scale.Y, Scale.Z));
                Foam->UpdateInstanceTransform(Index, Crest, false, Index + 1 == WakeStart.Num(), true);
            }
        }), 0.08f, true);
}

void PlaceBridgePileFoam(FWaterfrontDressing& Art, UStaticMesh& Cube, const FVector& Pile)
{
    auto& Foam = Art.Group(Cube, TEXT("BridgePileFoam"), TEXT("BAD3CF"), false, false, 0.66f);
    // Short, uneven tangents make one broken crest around the exposed half of the piling.
    const FVector2D Crest[] = {{5, 7}, {32, 11}, {60, 11}, {90, 9}, {128, 10}, {154, 10}, {177, 7}};
    for (const FVector2D& Segment : Crest)
    {
        const double Radians = FMath::DegreesToRadians(Segment.X);
        const FVector Position(Pile.X + 22.0 * FMath::Cos(Radians), Pile.Y + 22.0 * FMath::Sin(Radians), SeaZ + 1.5);
        Art.Place(Foam, Position, FVector(Segment.Y, 4.4, 0.65), FRotator(0, Segment.X + 90.0, 0));
    }
}

void BuildHarborPaths(FWaterfrontDressing& Art, UStaticMesh& Cube, UStaticMesh& Cylinder,
    ARiverlightWaterfrontProp* FightRail, bool bShorePractice, UMaterialInterface* Ceramic)
{
    auto& Bridge = Art.Group(Cube, TEXT("WaterfrontBridgeFloor"), TEXT("8D7763"), true);
    auto& Ground = Art.Group(Cube, TEXT("WaterfrontTerraceFloor"), TEXT("8C8E7E"), true);
    auto& Timber = Art.Group(Cube, TEXT("WaterfrontBoardWheat"), TEXT("B69776"), false, false);
    auto& WornTimber = Art.Group(Cube, TEXT("WaterfrontBoardOak"), TEXT("AA8764"), false, false);
    auto& Reed = Art.Group(Cube, TEXT("WaterfrontInlay"), TEXT("567D75"), false, false);
    auto& Stone = Art.Group(Cube, TEXT("WaterfrontTerraceBlocks"), TEXT("C5C0AA"), false, false);
    auto& OldStone = Art.Group(Cube, TEXT("WaterfrontTerraceVariation"), TEXT("B9B8A4"), false, false);
    auto& Rails = Art.Group(Cube, TEXT("WaterfrontRailings"), TEXT("455A59"), true);
    auto& RailTop = Art.Group(Cube, TEXT("WaterfrontRailCaps"), TEXT("927D55"));
    auto& Piles = Art.Group(Cylinder, TEXT("WaterfrontPilings"), TEXT("4E5E58"));
    auto& Pin = Art.Group(Cylinder, TEXT("WaterfrontPlankHardware"), TEXT("766449"), false, false);

    if (Ceramic)
    {
        SetDistrictSurface(Timber, *Ceramic, FLinearColor(0.115f, 0.145f, 0.185f));
        SetDistrictSurface(WornTimber, *Ceramic, FLinearColor(0.16f, 0.18f, 0.23f));
        SetDistrictSurface(Stone, *Ceramic, FLinearColor(0.14f, 0.16f, 0.21f));
        SetDistrictSurface(OldStone, *Ceramic, FLinearColor(0.19f, 0.19f, 0.235f));
        SetDistrictSurface(RailTop, *Ceramic, FLinearColor(0.095f, 0.12f, 0.16f));
    }

    Art.Place(Bridge, FVector((BridgeStart + BridgeEnd) * 0.5, 0, -17), FVector(BridgeEnd - BridgeStart, 438, 34));
    Art.Place(Ground, FVector((PromenadeWest + PromenadeEast) * 0.5, 0, -32), FVector(PromenadeEast - PromenadeWest, 848, 64));
    Art.Place(Reed, FVector(-3022, 0, 1.7), FVector(2274, 159, 1.0));

    for (int32 Index = 0; Index < 32; ++Index)
    {
        const double X = -1131.0 - Index * 24.0;
        Art.Place(Index % 7 == 1 || Index % 7 == 5 ? WornTimber : Timber, FVector(X, 0, 0.9), FVector(23, 422, 2.4));
        if (Index % 3 == 0)
        {
            for (const double Side : {-1.0, 1.0})
            {
                Art.Place(Pin, FVector(X, Side * 192, 2.4), FVector(4.8, 4.8, 0.85));
            }
        }
    }

    for (const double Side : {-1.0, 1.0})
    {
        // Annex deck centers keep the marked route and resident positions on one continuous floor.
        Art.Place(Ground, FVector(-3110, Side * 803, -38), FVector(1970, 924, 76));
        const auto PlaceRailSpan = [&Art, Side](UInstancedStaticMeshComponent& Group, double Begin, double End,
            double Y, double Depth, double Height, double Z)
        {
            Art.Place(Group, FVector((Begin + End) * 0.5, Side * Y, Z), FVector(End - Begin, Depth, Height));
        };
        const bool bShoreEntrance = bShorePractice && Side < 0.0;
        if (bShoreEntrance)
        {
            PlaceRailSpan(RailTop, -4096, ShoreEntranceWest, 1274, 31, 24, -5);
            PlaceRailSpan(RailTop, ShoreEntranceEast, -2124, 1274, 31, 24, -5);
        }
        else
        {
            Art.Place(RailTop, FVector(-3110, Side * 1274, -5), FVector(1972, 31, 24));
        }
        if (Side > 0 && FightRail)
        {
            // Replace only the span between these two existing posts.
            constexpr double WestPost = -2854.0;
            constexpr double EastPost = -2624.0;
            PlaceRailSpan(Rails, -4094, WestPost, 1251, 17, 97, 65);
            PlaceRailSpan(Rails, EastPost, -2126, 1251, 17, 97, 65);
            PlaceRailSpan(RailTop, -4095, WestPost, 1251, 31, 15, 108);
            PlaceRailSpan(RailTop, EastPost, -2125, 1251, 31, 15, 108);
            constexpr double Section = (EastPost - WestPost) / 3.0;
            for (int32 Part = -1; Part <= 1; ++Part)
            {
                const double X = Part * Section;
                FightRail->AddPiece(Cube, Rails.GetMaterial(0), FVector(X, 0, 65), FVector(Section, 17, 97));
                FightRail->AddPiece(Cube, RailTop.GetMaterial(0), FVector(X, 0, 108), FVector(Section, 31, 15));
            }
        }
        else if (bShoreEntrance)
        {
            PlaceRailSpan(Rails, -4094, ShoreEntranceWest, 1251, 17, 97, 65);
            PlaceRailSpan(Rails, ShoreEntranceEast, -2126, 1251, 17, 97, 65);
            PlaceRailSpan(RailTop, -4095, ShoreEntranceWest, 1251, 31, 15, 108);
            PlaceRailSpan(RailTop, ShoreEntranceEast, -2125, 1251, 31, 15, 108);
        }
        else
        {
            Art.Place(Rails, FVector(-3110, Side * 1251, 65), FVector(1968, 17, 97));
            Art.Place(RailTop, FVector(-3110, Side * 1251, 108), FVector(1970, 31, 15));
        }
        Art.Place(Rails, FVector(-2141, Side * 818, 65), FVector(16, 864, 97));
        Art.Place(RailTop, FVector(-2141, Side * 818, 108), FVector(30, 880, 15));
        Art.Place(Rails, FVector(-4086, Side * 815, 65), FVector(16, 868, 97));
        Art.Place(RailTop, FVector(-4086, Side * 815, 108), FVector(29, 874, 15));

        // Guard the water edge outside the walking envelope without a threshold across the path.
        Art.Place(Rails, FVector(-1480, Side * 207, 69), FVector(718, 18, 87));
        Art.Place(RailTop, FVector(-1480, Side * 207, 112), FVector(735, 32, 14));
        Art.Beam(Rails, FVector(-1865, Side * 211, 81), FVector(-1928, Side * 398, 81), 18, 64);
        Art.Place(Rails, FVector(-2035, Side * 410, 65), FVector(212, 16, 90));
        Art.Place(RailTop, FVector(-2035, Side * 410, 109), FVector(220, 26, 12));
        for (int32 Index = 0; Index < 7; ++Index)
        {
            const double X = -1175.0 - Index * 105.5;
            Art.Place(Rails, FVector(X, Side * 207, 50), FVector(24, 26, 105));
            if (Index % 2 == 0)
            {
                const FVector Pile(X, Side * 176, -110);
                Art.Place(Piles, Pile, FVector(32, 32, 210));
                if (Side > 0.0 && Index == 2)
                {
                    PlaceBridgePileFoam(Art, Cube, Pile);
                }
            }
        }

        for (int32 Row = 0; Row < 19; ++Row)
        {
            const double X = -1926.0 - Row * 120.0;
            for (int32 Column = 0; Column < 3; ++Column)
            {
                const double Y = Side * (131.0 + Column * 112.0);
                Art.Place((Column + Row * 2) % 8 == 2 ? OldStone : Stone, FVector(X, Y, 0.85), FVector(117, 108, 1.5));
            }
            if (Row % 3 == 1 && Row < 18)
            {
                Art.Place(RailTop, FVector(X, Side * 82, 2.35), FVector(13.0, 3.1, 0.6));
            }
        }

        for (int32 Index = 0; Index < 9; ++Index)
        {
            const double X = -2164.0 - Index * 230.0;
            Art.Place(Rails, FVector(X, Side * 1251, 57), FVector(21, 23, 119));
            Art.Place(Piles, FVector(X, Side * 1214, -136), FVector(44, 44, 255));
            Art.Place(Piles, FVector(X, Side * 338, -112), FVector(41, 41, 211));
        }
    }
    Art.Place(Rails, FVector(-4168, 0, 62), FVector(20, 795, 104));
    Art.Place(RailTop, FVector(-4168, 0, 112), FVector(34, 807, 17));
}

ARiverlightPracticeGate* BuildShorePracticeSpur(UWorld& World, FWaterfrontDressing& Art,
    UStaticMesh& Cube, UStaticMesh& Cylinder, UStaticMesh& Sphere)
{
    const auto AtShore = [](double X, double Y, double Z) { return FVector(ShoreCenterX + X, Y, Z); };
    FActorSpawnParameters Spawn;
    Spawn.Owner = &Art.Owner;
    Spawn.Name = FName(TEXT("ShorePracticeScreen"));
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Screen = World.SpawnActor<ARiverlightPracticeGate>(AtShore(0, -1665, 0), FRotator(0, -90, 0), Spawn);
    if (!Screen)
    {
        return nullptr;
    }

    auto& Deck = Art.Group(Cube, TEXT("ShorePracticeDeck"), TEXT("735D4A"), true);
    auto& Boards = Art.Group(Cube, TEXT("ShorePracticeOak"), TEXT("B69776"), false, false);
    auto& WornBoards = Art.Group(Cube, TEXT("ShorePracticeWornOak"), TEXT("AA8764"), false, false);
    auto& Frame = Art.Group(Cube, TEXT("ShorePracticeTimber"), TEXT("655045"));
    auto& Rails = Art.Group(Cube, TEXT("ShorePracticeRails"), TEXT("455A59"), true);
    auto& Trim = Art.Group(Cube, TEXT("ShorePracticeTrim"), TEXT("385E63"));
    auto& Brass = Art.Group(Cube, TEXT("ShorePracticeBrass"), TEXT("B68A59"));
    auto& Pilings = Art.Group(Cylinder, TEXT("ShorePracticePilings"), TEXT("4E5E58"));
    auto& Glass = Art.Group(Sphere, TEXT("ShorePracticeLanternGlass"), TEXT("F1BB64"));

    // The shore deck meets the annex at Y -1265 with both walking surfaces at Z 0.
    Art.Place(Deck, AtShore(0, -1600, -25), FVector(430, 670, 50));
    for (int32 Index = 0; Index < 15; ++Index)
    {
        Art.Place(Index % 4 == 1 ? WornBoards : Boards,
            AtShore(0, -1287.0 - 44.5 * Index, 0.85), FVector(424, 43.0, 1.7));
    }
    for (const double Side : {-1.0, 1.0})
    {
        Art.Place(Frame, AtShore(Side * 115, -1251, 134), FVector(32, 32, 268));
        Art.Place(Brass, AtShore(Side * 115, -1251, 223), FVector(34, 34, 8));
        Art.Place(Rails, AtShore(Side * 202, -1596, 61), FVector(18, 660, 98));
        Art.Place(Trim, AtShore(Side * 202, -1596, 114), FVector(29, 660, 12));
        for (const double Y : {-1360.0, -1625.0, -1890.0})
        {
            Art.Place(Pilings, AtShore(Side * 194, Y, -114), FVector(42, 42, 228));
            Art.Place(Frame, AtShore(Side * 200, Y, 60), FVector(28, 29, 120));
        }
    }
    Art.Place(Rails, AtShore(0, -1922, 61), FVector(420, 18, 98));
    Art.Place(Trim, AtShore(0, -1922, 114), FVector(428, 29, 12));
    Art.Place(Trim, AtShore(0, -1251, 259), FVector(264, 24, 52));
    Art.Sign(TEXT("ShorePracticeEntranceName"), NSLOCTEXT("RiverlightWaterfront", "ShorePractice", "SHORE PRACTICE"),
        AtShore(0, -1237, 259), 22.f, FRotator(0, 90, 0));
    Art.Place(Brass, AtShore(0, -1251, 327), FVector(8, 8, 90));
    Art.Place(Brass, AtShore(0, -1251, 366), FVector(55, 55, 12));
    Art.Place(Glass, AtShore(0, -1251, 393), FVector(47, 47, 52));
    Art.Place(Trim, AtShore(0, -1251, 420), FVector(67, 67, 14));
    for (const double Y : {-693.0, -861.0, -1029.0, -1197.0})
    {
        Art.Beam(Brass, AtShore(-24, Y + 18, 2.0), AtShore(0, Y - 10, 2.0), 5, 1.5);
        Art.Beam(Brass, AtShore(24, Y + 18, 2.0), AtShore(0, Y - 10, 2.0), 5, 1.5);
    }
    return Screen;
}

void BuildElementBench(FWaterfrontDressing& Art, UStaticMesh& Cube, UStaticMesh& Sphere, FRiverlightElementBench& Bench)
{
    const auto AtBench = [](double X, double Y, double Z) { return ElementBenchOrigin + FVector(X, Y, Z); };
    auto& Oak = Art.Group(Cube, TEXT("ElementBenchOak"), TEXT("655045"), true);
    auto& Housing = Art.Group(Cube, TEXT("ElementBenchHousing"), TEXT("385E63"));
    auto& Face = Art.Group(Cube, TEXT("ElementBenchFace"), TEXT("233B3C"));
    auto& Brass = Art.Group(Cube, TEXT("ElementBenchBrass"), TEXT("B68A59"));
    auto& Fill = Art.Group(Cube, TEXT("ElementBenchEnergyFill"), TEXT("EDBA68"), false, false, 0.66f,
        EComponentMobility::Movable);

    for (const double X : {-104.0, 104.0})
    {
        Art.Place(Oak, AtBench(X, 0, 41), FVector(22, 56, 82));
        Art.Place(Housing, AtBench(X, -17, 113), FVector(18, 18, 58));
    }
    Art.Place(Oak, AtBench(-110, 0, 86), FVector(490, 71, 14));
    Art.Place(Oak, AtBench(-327, 0, 41), FVector(22, 56, 82));
    Art.Place(Housing, AtBench(0, 19, 62), FVector(248, 20, 42));
    Art.Place(Housing, AtBench(0, 1, 165), FVector(267, 21, 127));
    Art.Place(Face, AtBench(0, 12, 163), FVector(248, 5, 100));
    Art.Place(Brass, AtBench(0, 15, 207), FVector(218, 4, 2));
    Art.Place(Face, AtBench(0, 15, 126), FVector(EnergyScaleWidthCm + 3, 3, 12));

    const FRotator TowardPath(0, 90, 0);
    Art.Sign(TEXT("ElementBenchName"), NSLOCTEXT("RiverlightWaterfront", "ElementBench", "ELEMENT BENCH"),
        AtBench(0, 18, 218), 18.f, TowardPath);
    Bench.Readout = &Art.Sign(TEXT("ElementBenchReadout"), ElementReadout(0),
        AtBench(0, 18, 172), 11.f, TowardPath);
    Art.Sign(TEXT("ElementBenchPrompt"), NSLOCTEXT("RiverlightWaterfront", "ElementBenchStep", "Q Previous    E Next"),
        AtBench(0, 37, 87), 12.f, TowardPath);
    Art.Sign(TEXT("ElementBenchMeaning"), NSLOCTEXT("RiverlightWaterfront", "ElementBenchMeaning",
        "Minimum energy to remove one electron\nfrom a neutral ground-state atom."), AtBench(0, 31, 67), 9.5f, TowardPath);
    Art.Sign(TEXT("ElementBenchSource"), NSLOCTEXT("RiverlightWaterfront", "ElementBenchSource", "NIST ASD   ( ) theoretical"),
        AtBench(0, 31, 49), 8.f, TowardPath);

    for (int32 Ev = 0; Ev <= static_cast<int32>(EnergyScaleMaxEv); Ev += 5)
    {
        const double X = (Ev / EnergyScaleMaxEv - 0.5) * EnergyScaleWidthCm;
        Art.Place(Brass, AtBench(X, 16, 116), FVector(1.5, 3, 5));
        const FString Name = FString::Printf(TEXT("ElementBenchTick%d"), Ev);
        Art.Sign(*Name, FText::AsNumber(Ev), AtBench(X, 18, 108), 8.f, TowardPath);
    }
    Bench.DisplayedEv = EnergyExamples[0].FirstIonizationEv;
    Fill.AddInstance(EnergyFillTransform(Bench.DisplayedEv));
    ++Art.Count;
    Bench.Fill = &Fill;

    Art.Place(Housing, AtBench(-241, 1, 165), FVector(214, 21, 127));
    Art.Place(Face, AtBench(-241, 12, 157), FVector(203, 5, 84));
    Art.Sign(TEXT("ElementBenchSchematic"), NSLOCTEXT("RiverlightWaterfront", "ElementBenchSchematic",
        "PARTICLE COUNTS\nSchematic | not to scale"), AtBench(-241, 18, 215), 11.f, TowardPath);
    Art.Sign(TEXT("ElementBenchSchematicKey"), NSLOCTEXT("RiverlightWaterfront", "ElementBenchSchematicKey",
        "1 mark per particle    Neutrons = A - Z"), AtBench(-241, 18, 105), 8.f, TowardPath);
    Bench.NumberLabel = &Art.Sign(TEXT("ElementBenchNumber"), FText::GetEmpty(), AtBench(-241, 37, 87), 10.f, TowardPath);

    const FText ParticleLabels[] = {NSLOCTEXT("RiverlightWaterfront", "BenchProtons", "Protons"),
        NSLOCTEXT("RiverlightWaterfront", "BenchNeutrons", "Neutrons"),
        NSLOCTEXT("RiverlightWaterfront", "BenchElectrons", "Electrons")};
    const TCHAR* ParticleNames[] = {TEXT("BenchProtonMarks"), TEXT("BenchNeutronMarks"), TEXT("BenchElectronMarks")};
    const TCHAR* ParticleColors[] = {TEXT("F09672"), TEXT("D7D8BE"), TEXT("82D6EA")};
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(ParticleLabels); ++Index)
    {
        const double X = -307.0 + 66.0 * Index;
        const FString LabelName = FString::Printf(TEXT("ElementBenchParticleLabel%d"), Index);
        auto& Label = Art.Sign(*LabelName, ParticleLabels[Index], AtBench(X, 18, 188), 9.f, TowardPath);
        Label.SetTextRenderColor(FColor::FromHex(ParticleColors[Index]));
        auto& Marks = Art.Group(Sphere, ParticleNames[Index], ParticleColors[Index], false, false, 0.78f,
            EComponentMobility::Movable);
        Marks.SetRelativeLocation(AtBench(X, 18, 173));
        Bench.ParticleGroups[Index] = &Marks;
    }
    Bench.Select(0);
}

void BuildHarborShelters(FWaterfrontDressing& Art, UStaticMesh& Cube, UStaticMesh& Cylinder, UStaticMesh& Sphere,
    FRiverlightWaterfrontFightProps* Fight, UMaterialInterface* Ceramic)
{
    auto& Timber = Art.Group(Cube, TEXT("CommonsFrame"), TEXT("655045"), true);
    auto& WeatheredTimber = Art.Group(Cube, TEXT("CommonsDecorativeJoinery"), TEXT("8C6A4F"));
    auto& Front = Art.Group(Cube, TEXT("CommonsPaintedFascia"), TEXT("385E63"));
    auto& BlueRoof = Art.Group(Cube, TEXT("CommonsShadedCanopies"), TEXT("4F7A7E"));
    auto& LightRoof = Art.Group(Cube, TEXT("CommonsOchreCanopies"), TEXT("A18651"));
    auto& Lime = Art.Group(Cube, TEXT("CommonsLimeBrick"), TEXT("B7ADA0"), true);
    auto& Bronze = Art.Group(Cube, TEXT("CommonsBronzeTrim"), TEXT("B68A59"));
    auto& Lantern = Art.Group(Sphere, TEXT("CommonsLanternGlass"), TEXT("DDAD64"));
    auto& Casks = Art.Group(Cylinder, TEXT("CommonsCasks"), TEXT("986B4E"));
    auto& Metal = Art.Group(Cylinder, TEXT("CommonsCaskStraps"), TEXT("565D57"));
    auto& Cobbles = Art.Group(Cylinder, TEXT("CommonsPots"), TEXT("A67758"));
    auto& Leaves = Art.Group(Sphere, TEXT("CommonsCoastalLeaves"), TEXT("617F63"));
    auto& BrightLeaves = Art.Group(Sphere, TEXT("CommonsYoungCoastalLeaves"), TEXT("8C9C62"));

    for (const double Side : {-1.0, 1.0})
    {
        Art.Place(Lime, FVector(-1214, Side * 246, 19), FVector(77, 74, 38));
        Art.Place(Timber, FVector(-1214, Side * 247, 174), FVector(42, 45, 274));
        Art.Place(WeatheredTimber, FVector(-1190, Side * 247, 283), FVector(12, 61, 73));
        Art.Place(Bronze, FVector(-1214, Side * 246, 276), FVector(46, 49, 11));
        Art.Beam(WeatheredTimber, FVector(-1214, Side * 242, 240), FVector(-1214, Side * 158, 306), 24, 24);
    }
    Art.Place(Timber, FVector(-1214, 0, 328), FVector(58, 572, 43));
    Art.Place(Front, FVector(-1179, 0, 336), FVector(15, 272, 40));
    Art.Place(Bronze, FVector(-1170, 0, 355), FVector(4, 281, 4));
    Art.Place(BlueRoof, FVector(-1219, 0, 364), FVector(115, 608, 20), FRotator(5.0, 0, 0));
    Art.Sign(TEXT("WaterfrontGateName"), NSLOCTEXT("RiverlightWaterfront", "Gate", "WATERFRONT"), FVector(-1169, 0, 336), 25.f);

    if (Ceramic)
    {
        SetDistrictSurface(Front, *Ceramic, FLinearColor(0.13f, 0.18f, 0.24f));
        SetDistrictSurface(BlueRoof, *Ceramic, FLinearColor(0.09f, 0.13f, 0.22f));
        SetDistrictSurface(LightRoof, *Ceramic, FLinearColor(0.17f, 0.13f, 0.20f));
        SetDistrictSurface(Lime, *Ceramic, FLinearColor(0.23f, 0.23f, 0.26f));
    }

    const FVector Centers[] = {FVector(-2570, 888, 0), FVector(-2485, -897, 0)};
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Centers); ++Index)
    {
        const FVector Center = Centers[Index];
        const double Side = FMath::Sign(Center.Y);
        auto& Roof = Index == 0 ? BlueRoof : LightRoof;
        for (const double X : {-248.0, 248.0})
        {
            for (const double Y : {-171.0, 171.0})
            {
                Art.Place(Lime, Center + FVector(X, Y, 15), FVector(45, 45, 29));
                Art.Place(Timber, Center + FVector(X, Y, 149), FVector(24, 27, 261));
                Art.Place(WeatheredTimber, Center + FVector(X, Y, 257), FVector(33, 36, 22));
                Art.Beam(WeatheredTimber, Center + FVector(X, Y, 203),
                    Center + FVector(X * 0.68, Y, 273), 14, 17);
            }
        }
        for (const double Y : {-171.0, 171.0})
        {
            Art.Place(Front, Center + FVector(0, Y, 281), FVector(557, 22, 24));
        }
        for (const double RoofSide : {-1.0, 1.0})
        {
            for (int32 Bay = 0; Bay < 8; ++Bay)
            {
                const double X = (Bay - 3.5) * 75.0;
                Art.Place(Bay % 4 == 1 ? Front : Roof, Center + FVector(X, RoofSide * 106, 321),
                    FVector(75, 229, 12), FRotator(0, 0, RoofSide * 14));
            }
        }
        Art.Place(WeatheredTimber, Center + FVector(0, 0, 349), FVector(615, 25, 18));
        Art.Place(Front, Center + FVector(252, 0, 269), FVector(13, 231, 39));
        Art.Sign(Index == 0 ? TEXT("CommonsShelterSign") : TEXT("BoatworksShelterSign"),
            Index == 0 ? NSLOCTEXT("RiverlightWaterfront", "Commons", "COMMONS") : NSLOCTEXT("RiverlightWaterfront", "Boatworks", "BOATWORKS"),
            Center + FVector(260, 0, 269), 22.f);
        for (const double X : {-183.0, 170.0})
        {
            Art.Place(Bronze, Center + FVector(X, -Side * 161, 252), FVector(4, 4, 35));
            Art.Place(Lantern, Center + FVector(X, -Side * 161, 227), FVector(25, 26, 36));
        }
        const FVector Seat = Center + FVector(-68, Side * 104, 57);
        auto* FightBench = Fight && Index == 0 ? Fight->Bench.Get() : nullptr;
        if (FightBench)
        {
            constexpr double Section = 235.0 / 3.0;
            for (int32 Part = -1; Part <= 1; ++Part)
            {
                FightBench->AddPiece(Cube, Timber.GetMaterial(0), FVector(Part * Section, 0, 57), FVector(Section, 63, 17));
            }
            for (const double X : {-94.0, 95.0})
            {
                FightBench->AddPiece(Cube, WeatheredTimber.GetMaterial(0), FVector(X, -Side, 28), FVector(17, 36, 54));
            }
        }
        else
        {
            const auto PlaceBenchPart = [&Art, Fight, Index](UInstancedStaticMeshComponent& Group,
                const FVector& Position, const FVector& Size)
            {
                const int32 Part = Art.Place(Group, Position, Size);
                if (Fight && Index == 1)
                {
                    Fight->ControlBench.Add({&Group, Part, FTransform(FQuat::Identity, Position, Size / 100.0)});
                }
            };
            PlaceBenchPart(Timber, Seat, FVector(235, 63, 17));
            for (const double X : {-162.0, 27.0})
            {
                PlaceBenchPart(WeatheredTimber, Center + FVector(X, Side * 103, 28), FVector(17, 36, 54));
            }
        }
        for (int32 IndexCask = 0; IndexCask < 3; ++IndexCask)
        {
            const FVector Where = Center + FVector(-195 + IndexCask * 49, Side * 127, 29);
            Art.Place(Casks, Where, FVector(43, 43, 58));
            Art.Place(Metal, Where + FVector(0, 0, 16), FVector(44.5, 44.5, 3.5));
            Art.Place(Metal, Where - FVector(0, 0, 16), FVector(44.5, 44.5, 3.5));
        }
    }

    const FVector Pots[] = {FVector(-2052, 263, 0), FVector(-2106, -282, 0), FVector(-2774, 680, 0),
        FVector(-2920, 877, 0), FVector(-3160, -755, 0), FVector(-3470, 407, 0), FVector(-3682, -572, 0)};
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Pots); ++Index)
    {
        const FVector Center = Pots[Index];
        const double Scale = Index % 3 == 0 ? 1.25 : 1.0;
        Art.Place(Cobbles, Center + FVector(0, 0, 22 * Scale), FVector(62, 62, 42) * Scale);
        Art.Place(Cobbles, Center + FVector(0, 0, 40 * Scale), FVector(72, 72, 8) * Scale);
        for (int32 Branch = 0; Branch < 6; ++Branch)
        {
            const double Angle = Branch * UE_DOUBLE_TWO_PI / 6.0 + Index * 0.5;
            const double Reach = (Branch % 3 + 2) * 11.0;
            Art.Place(Branch % 3 == 2 ? BrightLeaves : Leaves,
                Center + FVector(FMath::Cos(Angle) * Reach, FMath::Sin(Angle) * Reach, 68 + Branch * 6) * Scale,
                FVector(38.0, 28.0, 72.0) * Scale, FRotator(11, FMath::RadiansToDegrees(Angle), 17));
        }
    }

    Art.Place(Lime, FVector(-2860, 385, 20), FVector(69, 43, 40));
    Art.Place(Timber, FVector(-2860, 385, 84), FVector(13.0, 14.0, 145.0));
    Art.Place(Front, FVector(-2845, 385, 146), FVector(14, 143, 43));
    Art.Sign(TEXT("WaveBenchPromenadeSign"), NSLOCTEXT("RiverlightWaterfront", "WaveBench", "WAVE BENCH"), FVector(-2836, 385, 146), 18.f);
}

void BuildHarborLandmarks(FWaterfrontDressing& Art, UStaticMesh& Cube, UStaticMesh& Cylinder, UStaticMesh& Sphere)
{
    auto& Foundation = Art.Group(Cube, TEXT("TideLandmarkStone"), TEXT("ABA68C"), true);
    auto& House = Art.Group(Cube, TEXT("TideLandmarkPlaster"), TEXT("D4BF9B"), true);
    auto& Beams = Art.Group(Cube, TEXT("TideLandmarkWood"), TEXT("694C3B"));
    auto& Cloth = Art.Group(Cube, TEXT("TideLandmarkBlue"), TEXT("4D787B"));
    auto& Copper = Art.Group(Cube, TEXT("TideLandmarkMetal"), TEXT("B36D4D"));
    auto& Wheel = Art.Group(Cylinder, TEXT("TideWheelBearings"), TEXT("8C694A"));
    auto& Glass = Art.Group(Sphere, TEXT("TideLamp"), TEXT("F1BB64"));
    auto& BeaconTrim = Art.Group(Cylinder, TEXT("TideBeaconRoof"), TEXT("638887"));
    auto& Hull = Art.Group(Sphere, TEXT("WaterfrontHull"), TEXT("684E3D"), false);
    auto& BoatDeck = Art.Group(Cube, TEXT("WaterfrontBoatDeck"), TEXT("B2956B"), false);

    const FVector LightTower(-3835, 780, 0);
    Art.Place(Foundation, LightTower + FVector(0, 0, 35), FVector(271, 275, 70));
    Art.Place(House, LightTower + FVector(0, 0, 244), FVector(181, 178, 364));
    Art.Place(Beams, LightTower + FVector(0, 0, 424), FVector(220, 221, 28));
    Art.Place(Copper, LightTower + FVector(96, 0, 294), FVector(20, 90, 137));
    Art.Place(Cloth, LightTower + FVector(112, 0, 294), FVector(15, 65, 112));
    Art.Place(Beams, LightTower + FVector(0, 0, 565), FVector(251, 255, 17));
    for (const double X : {-93.0, 93.0})
    {
        for (const double Y : {-93.0, 93.0})
        {
            Art.Place(Cloth, LightTower + FVector(X, Y, 489), FVector(15, 15, 125));
        }
    }
    Art.Place(Glass, LightTower + FVector(0, 0, 504), FVector(96, 96, 129));
    Art.Place(BeaconTrim, LightTower + FVector(0, 0, 583), FVector(289, 289, 39));
    Art.Place(BeaconTrim, LightTower + FVector(0, 0, 616), FVector(232, 232, 36));
    Art.Place(BeaconTrim, LightTower + FVector(0, 0, 647), FVector(150, 150, 32));
    Art.Place(Copper, LightTower + FVector(0, 0, 681), FVector(14, 14, 60));

    const FVector Axle(-3763, -870, 218);
    Art.Place(Foundation, Axle + FVector(-119, 0, -188), FVector(237, 445, 62));
    for (const double Y : {-139.0, 139.0})
    {
        Art.Beam(Beams, Axle + FVector(-106, Y, -181), Axle + FVector(-64, Y * 0.70, 49.0), 42, 42);
    }
    Art.Place(Wheel, Axle, FVector(102, 102, 186), FRotator(90, 0, 0));
    const auto Rim = [&Axle](int32 Index, double Radius)
    {
        const double Angle = Index * UE_DOUBLE_TWO_PI / 20.0;
        return Axle + FVector(0, FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius);
    };
    for (int32 Index = 0; Index < 20; ++Index)
    {
        Art.Beam(Beams, Rim(Index, 193), Rim(Index + 1, 193), 19, 29);
        Art.Beam(Copper, Rim(Index, 218), Rim(Index + 1, 218), 18, 26);
        Art.Beam(Beams, Rim(Index, 185), Rim(Index, 238), 32, 21);
        if (Index % 2 == 0)
        {
            Art.Beam(Beams, Axle, Rim(Index, 183), 21, 25);
        }
    }
    const FVector Vessels[] = {FVector(-2180, -1550, SeaZ + 6), FVector(-3050, 1597, SeaZ + 5), FVector(-4780, -460, SeaZ + 5)};
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Vessels); ++Index)
    {
        const FVector& Position = Vessels[Index];
        Art.Place(Hull, Position, FVector(279, 89, 64));
        Art.Place(BoatDeck, Position + FVector(-6, 0, 24), FVector(188, 60, 9));
        Art.Place(Beams, Position + FVector(15, 0, 91), FVector(7, 7, 134));
        Art.Place(Index == 1 ? Copper : Cloth, Position + FVector(16, 25, 119), FVector(2, 52, 29));
    }
}
}

bool FRiverlightElementBench::IsInReach(const ACharacter& Student) const
{
    const FVector Offset = Student.GetActorLocation() - ElementBenchOrigin;
    return Readout.IsValid() && Student.GetCharacterMovement()->IsMovingOnGround()
        && Offset.X >= -355.0 && Offset.X <= 145.0 && Offset.Y >= 35.0 && Offset.Y <= 190.0;
}

bool FRiverlightElementBench::TryStep(const ACharacter& Student, int32 Direction)
{
    if (!IsInReach(Student))
    {
        return false;
    }
    constexpr int32 Count = UE_ARRAY_COUNT(ElementCatalog);
    Select((Selected + Direction + Count) % Count);
    return true;
}

bool FRiverlightElementBench::TryNumberKey(const ACharacter& Student, const FKey& Key)
{
    if (!IsInReach(Student))
    {
        return false;
    }
    if (Key == EKeys::Enter)
    {
        if (NumberEntry.IsEmpty())
        {
            return false;
        }
        const int32 AtomicNumber = FCString::Atoi(*NumberEntry);
        if (AtomicNumber >= 1 && AtomicNumber <= UE_ARRAY_COUNT(ElementCatalog))
        {
            Select(AtomicNumber - 1);
        }
        else
        {
            NumberEntry.Reset();
            if (auto* Label = NumberLabel.Get())
            {
                Label->SetText(NSLOCTEXT("RiverlightWaterfront", "BenchNumberRange", "Use Z 1-118"));
            }
        }
        return true;
    }

    if (Key == EKeys::BackSpace && !NumberEntry.IsEmpty())
    {
        NumberEntry.LeftChopInline(1);
    }
    else
    {
        static const FKey Digits[] = {EKeys::Zero, EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four,
            EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine};
        const int32 Digit = MakeArrayView(Digits).IndexOfByKey(Key);
        if (Digit == INDEX_NONE)
        {
            return false;
        }
        if (NumberEntry.Len() == 3)
        {
            NumberEntry.Reset();
        }
        NumberEntry.AppendChar(static_cast<TCHAR>(TEXT('0') + Digit));
    }
    RefreshNumberLabel();
    return true;
}

void FRiverlightElementBench::RefreshNumberLabel()
{
    if (auto* Label = NumberLabel.Get())
    {
        Label->SetText(NumberEntry.IsEmpty()
            ? NSLOCTEXT("RiverlightWaterfront", "BenchNumberHint", "Shift+digits   Shift+Enter")
            : FText::Format(NSLOCTEXT("RiverlightWaterfront", "BenchNumberEntry", "Z {0}   Shift+Enter"),
                FText::FromString(NumberEntry)));
    }
}

void FRiverlightElementBench::Select(int32 Index)
{
    Selected = Index;
    NumberEntry.Reset();
    RefreshNumberLabel();
    if (auto* Label = Readout.Get())
    {
        Label->SetText(ElementReadout(Selected));
    }
    if (auto* Bar = Fill.Get())
    {
        Bar->SetVisibility(Selected < UE_ARRAY_COUNT(EnergyExamples));
    }

    const FCatalogElement& Element = ElementCatalog[Selected];
    const int32 Z = Element.AtomicNumber;
    const int32 Counts[] = {Z, Element.HasIsotope() ? Element.MassNumber - Z : 0, Z};
    constexpr int32 Columns = 14;
    TArray<FTransform> Marks;
    for (int32 Class = 0; Class < UE_ARRAY_COUNT(ParticleGroups); ++Class)
    {
        if (auto* Group = ParticleGroups[Class].Get())
        {
            Group->ClearInstances();
            Marks.Reset(Counts[Class]);
            const double Left = (FMath::Min(Columns, Counts[Class]) - 1) * -2.0;
            for (int32 Particle = 0; Particle < Counts[Class]; ++Particle)
            {
                const FVector Position(Left + (Particle % Columns) * 4.0, 0, -(Particle / Columns) * 4.4);
                Marks.Emplace(FQuat::Identity, Position, FVector(0.027));
            }
            if (!Marks.IsEmpty())
            {
                Group->AddInstances(Marks, false, false, false);
            }
            Group->SetRelativeScale3D(FVector(0.74));
        }
    }
    SelectionAge = 0.f;
}

void FRiverlightElementBench::Tick(float DeltaSeconds, const ACharacter* Student)
{
    if (!NumberEntry.IsEmpty() && (!Student || !IsInReach(*Student)))
    {
        NumberEntry.Reset();
        RefreshNumberLabel();
    }
    if (SelectionAge < ElementSelectionSeconds)
    {
        SelectionAge = FMath::Min(SelectionAge + DeltaSeconds, ElementSelectionSeconds);
        const float Scale = FMath::InterpEaseOut(0.74f, 1.f, SelectionAge / ElementSelectionSeconds, 2.f);
        for (auto& Entry : ParticleGroups)
        {
            if (auto* Group = Entry.Get())
            {
                Group->SetRelativeScale3D(FVector(Scale));
            }
        }
    }
    if (Selected < UE_ARRAY_COUNT(EnergyExamples))
    {
        const double TargetEv = EnergyExamples[Selected].FirstIonizationEv;
        if (auto* Bar = Fill.Get(); Bar && DisplayedEv != TargetEv)
        {
            DisplayedEv = FMath::FInterpConstantTo(DisplayedEv, TargetEv, DeltaSeconds, EnergyScaleMaxEv / 0.55);
            Bar->UpdateInstanceTransform(0, EnergyFillTransform(DisplayedEv), false, true, true);
        }
    }
}

bool FRiverlightWaterfrontFightProps::IsControlBenchIntact() const
{
    if (ControlBench.Num() != 3)
    {
        return false;
    }
    for (const FControlPart& Part : ControlBench)
    {
        FTransform Live;
        const auto* Group = Part.Group.Get();
        if (!Group || !Group->IsRegistered() || !Group->IsVisible()
            || !Group->GetInstanceTransform(Part.Index, Live) || !Live.Equals(Part.Original, 0.01))
        {
            return false;
        }
    }
    return ControlBench[0].Group->IsQueryCollisionEnabled();
}

void BuildRiverlightWaterfront(UWorld& World, FRiverlightWaterfrontFightProps* Fight, bool bRelayDistrict)
{
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    auto* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    auto* Surface = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Cube || !Cylinder || !Sphere || !Surface)
    {
        UE_LOG(LogRiverlightWaterfrontScene, Error, TEXT("Riverlight waterfront could not load the Academy primitive meshes and material."));
        return;
    }
    auto* Stage = World.SpawnActor<AActor>(FVector::ZeroVector, FRotator::ZeroRotator);
    if (!Stage)
    {
        return;
    }
    Stage->Tags.Add(TEXT("RiverlightWaterfront"));
    FWaterfrontDressing Art(*Stage, *Surface);
    if (Fight)
    {
        FActorSpawnParameters Spawn;
        Spawn.Owner = Stage;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Spawn.Name = FName(TEXT("CommonsBench"));
        Fight->Bench = World.SpawnActor<ARiverlightWaterfrontProp>(FVector(-2638, 992, 0), FRotator::ZeroRotator, Spawn);
        Spawn.Name = FName(TEXT("CommonsRailing"));
        Fight->Railing = World.SpawnActor<ARiverlightWaterfrontProp>(FVector(-2739, 1251, 0), FRotator::ZeroRotator, Spawn);
        Fight->ShorePracticeScreen = BuildShorePracticeSpur(World, Art, *Cube, *Cylinder, *Sphere);
        BuildElementBench(Art, *Cube, *Sphere, Fight->ElementBench);
    }
    auto* Ceramic = bRelayDistrict ? LoadObject<UMaterialInterface>(nullptr, DistrictCeramicPath) : nullptr;
    auto* Signal = bRelayDistrict ? LoadObject<UMaterialInterface>(nullptr, DistrictSignalPath) : nullptr;
    auto* CanalFlow = bRelayDistrict ? LoadObject<UMaterialInterface>(nullptr, DistrictWaterPath) : nullptr;
    const bool bDistrictReady = Ceramic && Signal && CanalFlow;
    BuildHarborWater(Art, *Cube, *Sphere, bDistrictReady ? CanalFlow : nullptr);
    BuildHarborPaths(Art, *Cube, *Cylinder, Fight ? Fight->Railing.Get() : nullptr,
        Fight && Fight->ShorePracticeScreen.IsValid(), bDistrictReady ? Ceramic : nullptr);
    BuildHarborShelters(Art, *Cube, *Cylinder, *Sphere, Fight, bDistrictReady ? Ceramic : nullptr);
    BuildHarborLandmarks(Art, *Cube, *Cylinder, *Sphere);
    if (bRelayDistrict && !bDistrictReady)
    {
        UE_LOG(LogRiverlightWaterfrontScene, Warning, TEXT("Relay Waterfront materials missing; retaining the original harbor dressing."));
    }
    if (bDistrictReady)
    {
        BuildRelayDistrict(Art, *Cube, *Sphere, *Ceramic, *Signal);
    }
    UE_LOG(LogRiverlightWaterfrontScene, Display,
        TEXT("Riverlight waterfront event=scene_ready instances=%d bridge_from_x_cm=%.0f bridge_to_x_cm=%.0f promenade_west_x_cm=%.0f deck_z_cm=0 sea_z_cm=%.0f animated_foam=16"),
        Art.Count, BridgeEnd, BridgeStart, PromenadeWest, SeaZ);
}
