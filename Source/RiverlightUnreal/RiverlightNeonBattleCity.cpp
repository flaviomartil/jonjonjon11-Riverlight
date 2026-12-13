#include "RiverlightNeonBattleCity.h"
#include "RiverlightFlightSurveyor.h"
#include "RiverlightNeonDojoCourt.inl"
#include "RiverlightArcadeFacadeStyle.inl"

#include "Components/BoxComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RotationMatrix.h"

namespace
{
constexpr double DamageCellSize = 1800.0;
constexpr double RoadLimit = 18500.0;
constexpr int32 MaxDebrisPieces = 48;
constexpr int32 MaxCascades = 24;
constexpr float DebrisLife = 2.4f;
constexpr float PoweredFacadeStrength = 60.f;
constexpr double MaxImpactLength = 28000.0;
const FName SpanTraversalSurface(TEXT("MeridianSpanTraversal"));
constexpr double SanctuaryBottom = -40.0;
constexpr double SanctuaryTop = ARiverlightNeonBattleCity::SpectrumCrownZ + 520.0;

FIntVector DamageCell(const FVector& Point)
{
    return {FMath::FloorToInt32(Point.X / DamageCellSize), FMath::FloorToInt32(Point.Y / DamageCellSize),
        FMath::FloorToInt32(Point.Z / DamageCellSize)};
}

bool EntryFraction(const FVector& Start, const FVector& Delta, const FBox& Box, double& Entry)
{
    Entry = 0.0;
    double Exit = 1.0;
    for (int32 Axis = 0; Axis < 3; ++Axis)
    {
        if (FMath::IsNearlyZero(Delta[Axis]))
        {
            if (Start[Axis] < Box.Min[Axis] || Start[Axis] > Box.Max[Axis])
            {
                return false;
            }
            continue;
        }
        const double Near = (Box.Min[Axis] - Start[Axis]) / Delta[Axis];
        const double Far = (Box.Max[Axis] - Start[Axis]) / Delta[Axis];
        Entry = FMath::Max(Entry, FMath::Min(Near, Far));
        Exit = FMath::Min(Exit, FMath::Max(Near, Far));
        if (Entry > Exit)
        {
            return false;
        }
    }
    return true;
}
}

ARiverlightNeonBattleCity::ARiverlightNeonBattleCity()
{
    PrimaryActorTick.bCanEverTick = false;
    CityRoot = CreateDefaultSubobject<USceneComponent>(TEXT("CityRoot"));
    SetRootComponent(CityRoot);
}

void ARiverlightNeonBattleCity::BuildCity(bool bUseStaticCollision)
{
    if (bBuilt || !GetWorld())
    {
        return;
    }

    // Each drill peer builds its own geometry. Static surfaces keep movement corrections in world space.
    bStaticCollision = bUseStaticCollision;
    if (bStaticCollision)
    {
        CityRoot->SetMobility(EComponentMobility::Static);
    }

    Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Alloy = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Riverlight/Art/Cyberspace/M_SectorAlloy.M_SectorAlloy"));
    auto* Emitter = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Riverlight/Art/Cyberspace/M_SectorEmitter.M_SectorEmitter"));
    if (!Cube || !Alloy || !Emitter)
    {
        UE_LOG(LogTemp, Error, TEXT("Neon Siege city requires the cooked cube, SectorAlloy and SectorEmitter."));
        return;
    }

    auto* Curtain = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Riverlight/Art/NeonSiege/M_MeridianCurtainWall.M_MeridianCurtainWall"));
    auto* Arcade = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Riverlight/Art/NeonSiege/M_MeridianArcadeFacade.M_MeridianArcadeFacade"));
    auto* LivingFinish = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Riverlight/Art/NeonSiege/M_ExchangeLivingFinish.M_ExchangeLivingFinish"));
    const FLinearColor ArcadeBase[] = {
        {.055f, .081f, .118f}, {.042f, .087f, .160f}, {.111f, .049f, .128f}, {.036f, .100f, .093f},
    };
    const FLinearColor ArcadeGlow[] = {
        {.07f, .79f, 1.45f}, {.2f, .44f, 1.52f}, {1.31f, .14f, .87f}, {.11f, 1.24f, .77f},
    };
    static_assert(UE_ARRAY_COUNT(ArcadeBase) == UE_ARRAY_COUNT(ArcadeGlow));
    const FLinearColor Colors[] = {
        {.022f, .031f, .048f}, {.107f, .128f, .147f}, {.052f, .075f, .100f},
        {.019f, .040f, .060f}, {.066f, .102f, .146f}, {.055f, .103f, .186f},
        {.123f, .074f, .146f}, {.046f, .133f, .126f}, {.115f, .141f, .179f},
        {.026f, 2.9f, 5.1f}, {.034f, 4.2f, 2.55f}, {3.5f, .13f, 4.1f},
        {4.4f, 1.71f, .23f}, {1.9f, 2.45f, 3.45f}, {3.4f, .089f, .12f}
    };
    constexpr int32 FirstCurtain = static_cast<int32>(EFinish::CurtainSlate);
    constexpr int32 FirstBody = static_cast<int32>(EFinish::Slate);
    static_assert(UE_ARRAY_COUNT(Colors) == FirstCurtain);
    static_assert(UE_ARRAY_COUNT(ArcadeBase) == static_cast<int32>(EFinish::Count) - FirstCurtain);
    Finishes.Reserve(static_cast<int32>(EFinish::Count));
    for (int32 Index = 0; Index < static_cast<int32>(EFinish::Count); ++Index)
    {
        const bool bCurtain = Index >= FirstCurtain;
        const bool bEmits = !bCurtain && Index >= static_cast<int32>(EFinish::Cyan);
        const int32 ColorIndex = bCurtain ? FirstBody + Index - FirstCurtain : Index;
        const bool bArcade = bCurtain && Arcade;
        const bool bLiveFinish = LivingFinish && !bCurtain;
        UMaterialInterface* Parent = bLiveFinish ? LivingFinish
            : bArcade ? Arcade : bCurtain && Curtain ? Curtain : bEmits ? Emitter : Alloy;
        auto* Material = UMaterialInstanceDynamic::Create(Parent, this);
        const FLinearColor Color = bArcade ? ArcadeBase[Index - FirstCurtain] : Colors[ColorIndex];
        if (bLiveFinish)
        {
            const auto Finish = static_cast<EFinish>(Index);
            const bool bStreet = Finish == EFinish::Road || Finish == EFinish::Concrete;
            const bool bGlass = Finish == EFinish::DarkGlass;
            const bool bWarm = Finish == EFinish::Frame || Finish == EFinish::Plum || Finish == EFinish::Roof;
            Material->SetVectorParameterValue(TEXT("Base"), bEmits ? FLinearColor(.016f, .022f, .031f) : Color);
            Material->SetVectorParameterValue(TEXT("Accent"), bEmits ? Color
                : bWarm ? FLinearColor(.38f, .17f, .12f) : FLinearColor(.08f, .24f, .32f));
            Material->SetScalarParameterValue(TEXT("TileSizeCm"), bStreet ? 178.f : bEmits ? 95.f : 116.f);
            Material->SetScalarParameterValue(TEXT("SeamWidthCm"), bEmits ? 1.75f : 1.26f);
            Material->SetScalarParameterValue(TEXT("SignalStrength"), bEmits ? .29f : bStreet ? .11f : .23f);
            Material->SetScalarParameterValue(TEXT("SignalSpeed"), bEmits ? .41f : .19f);
            Material->SetScalarParameterValue(TEXT("SignalYaw"), bEmits ? 0.f : bStreet ? 39.f : 26.f);
            Material->SetScalarParameterValue(TEXT("SteadyEmission"), bEmits ? .68f : 0.f);
            Material->SetScalarParameterValue(TEXT("Metallic"), bGlass || bEmits ? .56f : bStreet ? .08f : .31f);
            Material->SetScalarParameterValue(TEXT("Roughness"), bGlass ? .28f : bStreet ? .71f : .49f);
        }
        else
        {
            Material->SetVectorParameterValue(TEXT("Color"), Color);
        }
        if (bArcade)
        {
            const FVector Origin = GetActorLocation();
            Material->SetVectorParameterValue(TEXT("CityOrigin"), FLinearColor(Origin.X, Origin.Y, Origin.Z, 0.f));
            Material->SetVectorParameterValue(TEXT("Accent"), ArcadeGlow[Index - FirstCurtain]);
        }
        if (!bLiveFinish && !bEmits)
        {
            const auto Finish = static_cast<EFinish>(Index);
            const bool bGlossy = Finish == EFinish::Road || Finish == EFinish::DarkGlass;
            Material->SetScalarParameterValue(TEXT("Metallic"), bGlossy ? .62f : .36f);
            Material->SetScalarParameterValue(TEXT("Roughness"), bGlossy ? .24f : .52f);
        }
        Finishes.Add(Material);
    }

    BuildGround();
    BuildCurrentExchange();
    BuildCentralDojo(Alloy, Emitter);
    BuildLearningFields();
    // Put the hurdle on the road apron outside the east edge of the pavilion.
    VaultHurdle = Place(EFinish::Frame, {1880, 1370, 26}, {220, 29, 52}, true);
    Place(EFinish::Amber, {1880, 1370, 51.5}, {214, 11, 2.0});
    Place(EFinish::Amber, {1880, 1354.5, 35}, {198, 2.0, 4.0});
    Place(EFinish::Amber, {1880, 1385.5, 35}, {198, 2.0, 4.0});
    BuildExchangeGardens();
    BuildMeridianSpan();
    BuildDistrict();
    BuildSpectrumSpire();
    BuildLoadPathExhibit();
    BuildTraffic();
    BuildLighting();
    BuildMeridianSky();
    // Append the exit so all previously authored fixtures and mesh instances keep their indices.
    BuildMeridianGridExit();
    BuildMeridianEastRoofSupports();
    bBuilt = true;
    UE_LOG(LogTemp, Display, TEXT("Neon Siege city built. Batches=%d BreakableModules=%d TowerSections=%d"),
        MeshBatches.Num(), Breakables.Num(), TowerSections);
}

bool ARiverlightNeonBattleCity::IsVaultHurdle(const FHitResult& Hit) const
{
    return VaultHurdle.Batch && Hit.GetComponent() == VaultHurdle.Batch && Hit.Item == VaultHurdle.Index;
}

bool ARiverlightNeonBattleCity::IsClimbTerrace(const FHitResult& Hit) const
{
    const auto* Surface = Hit.GetComponent();
    return Surface && ((Surface == ClimbTerrace.Batch && Hit.Item == ClimbTerrace.Index)
        || (Hit.GetActor() == this && Surface->ComponentHasTag(TEXT("SpectrumSpireMantleSurface"))));
}

int32 ARiverlightNeonBattleCity::FindBreakableIndex(const UPrimitiveComponent* Surface, int32 Item) const
{
    if (const int32* Index = BreakableProxies.Find(Surface))
    {
        return *Index;
    }
    if (const auto* Instances = BreakableInstances.Find(Surface))
    {
        if (const int32* Index = Instances->Find(Item))
        {
            return *Index;
        }
    }
    return INDEX_NONE;
}

bool ARiverlightNeonBattleCity::IsTraversalSurfaceIntact(const UPrimitiveComponent* Surface, int32 Item) const
{
    if (!IsValid(Surface) || Surface->GetOwner() != this || !Surface->IsQueryCollisionEnabled())
    {
        return false;
    }
    const int32 Index = FindBreakableIndex(Surface, Item);
    if (Breakables.IsValidIndex(Index))
    {
        return !Breakables[Index].bBroken;
    }
    if (const auto* Batch = Cast<UInstancedStaticMeshComponent>(Surface); Batch && Item != INDEX_NONE)
    {
        // Some colliders, such as fixed landmark rings, belong to a released assembly
        // without being eligible direct targets.
        FTransform Pose;
        return Batch->GetInstanceTransform(Item, Pose) && !Pose.GetScale3D().IsNearlyZero();
    }
    return true;
}

bool ARiverlightNeonBattleCity::IsDestructibleLedge(const FHitResult& Hit) const
{
    const int32 Index = FindBreakableIndex(Hit.GetComponent(), Hit.Item);
    return Hit.GetActor() == this && Breakables.IsValidIndex(Index) && !Breakables[Index].bBroken
        && (Breakables[Index].bTowerSection || SpanRailsByDeck.Contains(Index));
}

bool ARiverlightNeonBattleCity::IsIntactMeridianDeck(const FHitResult& Hit) const
{
    const int32 Index = FindBreakableIndex(Hit.GetComponent(), Hit.Item);
    return Hit.GetActor() == this && SpanRailsByDeck.Contains(Index) && !Breakables[Index].bBroken;
}

bool ARiverlightNeonBattleCity::IsIntactMeridianGridLanding(const FHitResult& Hit) const
{
    const int32 Index = FindBreakableIndex(Hit.GetComponent(), Hit.Item);
    return Hit.GetActor() == this && Hit.IsValidBlockingHit() && Breakables.IsValidIndex(Index)
        && !Breakables[Index].bBroken && MeridianGridLandings.ContainsByPredicate(
            [Index](const FMeridianGridLanding& Landing) { return Landing.Deck == Index; });
}

bool ARiverlightNeonBattleCity::IsIntactMeridianGridEastExit(const FHitResult& Hit) const
{
    return IsIntactMeridianGridLanding(Hit)
        && FindBreakableIndex(Hit.GetComponent(), Hit.Item) == MeridianGridEastExit;
}

bool ARiverlightNeonBattleCity::IsIntactMeridianEastRoof(const FHitResult& Hit) const
{
    return Hit.GetActor() == this && Hit.IsValidBlockingHit() && MeridianEastRoof.Cap != INDEX_NONE
        && FindBreakableIndex(Hit.GetComponent(), Hit.Item) == MeridianEastRoof.Cap
        && IsTraversalSurfaceIntact(Hit.GetComponent(), Hit.Item);
}

bool ARiverlightNeonBattleCity::GetMeridianEastRoofApproach(FVector& WorldFoot) const
{
    if (!Breakables.IsValidIndex(MeridianEastRoof.Cap))
    {
        return false;
    }
    const auto& Roof = Breakables[MeridianEastRoof.Cap];
    const FVector Foot(9269.24, 4518.99, Roof.Bounds.Max.Z);
    const auto& Surface = Roof.Pieces[0];
    if (!IsTraversalSurfaceIntact(Surface.Batch, Surface.Index) || !Roof.Bounds.IsInsideOrOnXY(Foot))
    {
        return false;
    }
    WorldFoot = GetActorTransform().TransformPosition(Foot);
    return true;
}

bool ARiverlightNeonBattleCity::GetMeridianGridWestApproach(FVector& WorldFoot) const
{
    if (MeridianGridLandings.IsEmpty())
    {
        return false;
    }
    const auto& Deck = Breakables[MeridianGridLandings[0].Deck];
    if (Deck.bBroken || !Deck.Collision || !Deck.Collision->IsQueryCollisionEnabled())
    {
        return false;
    }
    const FVector Foot(Deck.Bounds.Min.X + 270.0, Deck.Bounds.GetCenter().Y, Deck.Bounds.Max.Z);
    WorldFoot = GetActorTransform().TransformPosition(Foot);
    return true;
}

bool ARiverlightNeonBattleCity::IsTraversableCityWall(const FHitResult& Hit) const
{
    const auto* Surface = Hit.GetComponent();
    return Hit.GetActor() == this && IsTraversalSurfaceIntact(Surface, Hit.Item)
        && (Surface->GetCollisionObjectType() == ECC_WorldStatic
        || (Hit.Item != INDEX_NONE && BreakableInstances.Contains(Surface))
        || Surface->ComponentHasTag(SpanTraversalSurface)
        || Surface->ComponentHasTag(TEXT("SpectrumSpireClimbSurface")));
}

bool ARiverlightNeonBattleCity::IsSpectrumSanctuary(const FVector& Position) const
{
    const FVector Local = GetActorTransform().InverseTransformPosition(Position) - SpectrumSpireCenter();
    return Local.Z >= SanctuaryBottom && Local.Z <= SanctuaryTop
        && Local.SizeSquared2D() <= FMath::Square(SpectrumSafeRadius);
}

bool ARiverlightNeonBattleCity::CrossesSpectrumSanctuary(const FVector& From, const FVector& To, double Padding) const
{
    const FTransform& Transform = GetActorTransform();
    const FVector Start = Transform.InverseTransformPosition(From) - SpectrumSpireCenter();
    const FVector End = Transform.InverseTransformPosition(To) - SpectrumSpireCenter();
    const double Radius = SpectrumSafeRadius + Padding;
    const double Bottom = SanctuaryBottom - Padding;
    const double Top = SanctuaryTop + Padding;
    // Skip distant city traffic before projecting the clipped segment onto the cylinder.
    if ((Start.X > Radius && End.X > Radius) || (Start.X < -Radius && End.X < -Radius)
        || (Start.Y > Radius && End.Y > Radius) || (Start.Y < -Radius && End.Y < -Radius)
        || (Start.Z > Top && End.Z > Top) || (Start.Z < Bottom && End.Z < Bottom))
    {
        return false;
    }
    const FVector Delta = End - Start;
    double Enter = 0.0;
    double Exit = 1.0;
    if (!FMath::IsNearlyZero(Delta.Z))
    {
        const double BottomTime = (Bottom - Start.Z) / Delta.Z;
        const double TopTime = (Top - Start.Z) / Delta.Z;
        Enter = FMath::Max(Enter, FMath::Min(BottomTime, TopTime));
        Exit = FMath::Min(Exit, FMath::Max(BottomTime, TopTime));
        if (Enter > Exit)
        {
            return false;
        }
    }
    const double HorizontalTravelSquared = Delta.SizeSquared2D();
    const double Closest = HorizontalTravelSquared > UE_SMALL_NUMBER
        ? FMath::Clamp(-(Start.X * Delta.X + Start.Y * Delta.Y) / HorizontalTravelSquared, Enter, Exit)
        : Enter;
    return (Start + Delta * Closest).SizeSquared2D() <= FMath::Square(Radius);
}

UInstancedStaticMeshComponent& ARiverlightNeonBattleCity::MeshBatch(EFinish Finish, bool bBlocks, bool bTowerSection, bool bCameraOnly)
{
    const int32 FinishIndex = static_cast<int32>(Finish);
    const int32 Key = FinishIndex * 4 + (bCameraOnly ? 3 : bTowerSection ? 2 : static_cast<int32>(bBlocks));
    auto& Batch = MeshBatches.FindOrAdd(Key);
    if (!Batch)
    {
        Batch = NewObject<UInstancedStaticMeshComponent>(this);
        AddInstanceComponent(Batch);
        Batch->SetupAttachment(CityRoot);
        Batch->SetMobility(bStaticCollision && bBlocks ? EComponentMobility::Static : EComponentMobility::Movable);
        Batch->SetStaticMesh(Cube);
        Batch->SetMaterial(0, Finishes[FinishIndex]);
        Batch->SetCollisionProfileName(bTowerSection ? TEXT("BlockAllDynamic")
            : bBlocks ? TEXT("BlockAll") : TEXT("NoCollision"));
        if (bCameraOnly)
        {
            // Exclude these pieces from the world object sweeps used by fighters and launched bodies.
            Batch->SetCollisionObjectType(ECC_Camera);
            Batch->SetCollisionResponseToAllChannels(ECR_Ignore);
            Batch->SetCollisionResponseToChannel(ECC_Camera, ECR_Block);
            Batch->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        }
        Batch->SetGenerateOverlapEvents(false);
        Batch->SetCanEverAffectNavigation(false);
        Batch->SetCastShadow(false);
        Batch->PreAllocateInstancesMemory(bBlocks ? 96 : 768);
        Batch->RegisterComponent();
    }
    return *Batch;
}

ARiverlightNeonBattleCity::FCityPiece ARiverlightNeonBattleCity::Place(EFinish Finish,
    const FVector& Center, const FVector& Size, bool bBlocks, double Yaw)
{
    auto& Batch = MeshBatch(Finish, bBlocks);
    const FTransform Transform(FRotator(0, Yaw, 0), Center, Size * .01);
    return {&Batch, Batch.AddInstance(Transform), Transform, bBlocks};
}

ARiverlightNeonBattleCity::FBreakable& ARiverlightNeonBattleCity::AddBreakable(
    EFinish Finish, const FVector& Center, const FVector& Size, float Resistance, bool bFailureFrame)
{
    const int32 Index = Breakables.AddDefaulted();
    auto& Part = Breakables[Index];
    Part.Bounds = FBox(Center - Size * .5, Center + Size * .5);
    Part.Resistance = Resistance;
    Part.Body = Finish;
    Part.bFailureFrame = bFailureFrame;
    Part.Pieces.Add(Place(Finish, Center, Size));

    AddDamageProxy(Index, Center, Size * .5);

    if (!bFailureFrame)
    {
        IndexBreakable(Index);
    }
    return Part;
}

UBoxComponent& ARiverlightNeonBattleCity::AddDamageProxy(int32 Index, const FVector& Center, const FVector& HalfSize,
    const FQuat& Rotation)
{
    auto& Part = Breakables[Index];
    auto* Box = NewObject<UBoxComponent>(this);
    AddInstanceComponent(Box);
    Box->SetupAttachment(CityRoot);
    if (bStaticCollision)
    {
        Box->SetMobility(EComponentMobility::Static);
    }
    Box->SetRelativeLocationAndRotation(Center, Rotation);
    Box->SetBoxExtent(HalfSize);
    Box->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    if (Part.bFailureFrame)
    {
        Box->SetCollisionObjectType(ECC_WorldStatic);
    }
    if (Part.bArchitecturalTrim)
    {
        Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Box->SetCollisionResponseToAllChannels(ECR_Ignore);
    }
    Box->SetGenerateOverlapEvents(false);
    Box->SetCanEverAffectNavigation(false);
    Box->RegisterComponent();
    Part.Collision = Box;
    BreakableProxies.Add(Box, Index);
    return *Box;
}

int32 ARiverlightNeonBattleCity::AddDecorativeBreakable(EFinish Body, EFinish Accent, const FTransform& HitVolume,
    float Resistance, TArray<FCityPiece>&& Pieces)
{
    const int32 Index = Breakables.AddDefaulted();
    auto& Part = Breakables[Index];
    Part.Bounds = FBox(FVector(-50), FVector(50)).TransformBy(HitVolume);
    Part.Resistance = Resistance;
    Part.Body = Body;
    Part.Accent = Accent;
    Part.bArchitecturalTrim = true;
    Part.Pieces.Append(MoveTemp(Pieces));
    AddDamageProxy(Index, HitVolume.GetLocation(), HitVolume.GetScale3D() * 50.0, HitVolume.GetRotation());
    IndexBreakable(Index);
    return Index;
}

int32 ARiverlightNeonBattleCity::AddStreetFixture(EFinish Body, EFinish Accent, float Resistance, TArray<FCityPiece>&& Pieces)
{
    const int32 Index = Breakables.AddDefaulted();
    auto& Part = Breakables[Index];
    Part.Body = Body;
    Part.Accent = Accent;
    Part.Resistance = Resistance;
    Part.bStreetFixture = true;
    Part.Pieces.Append(MoveTemp(Pieces));
    for (const auto& Piece : Part.Pieces)
    {
        if (Piece.bBlocks)
        {
            Part.Bounds += FBox(FVector(-50), FVector(50)).TransformBy(Piece.Transform);
            BreakableInstances.FindOrAdd(Piece.Batch).Add(Piece.Index, Index);
        }
    }
    check(Part.Bounds.IsValid);
    IndexBreakable(Index);
    return Index;
}

bool ARiverlightNeonBattleCity::FindFixtureEntry(const FBreakable& Part, const FVector& From, const FVector& Delta,
    double Radius, double& Entry)
{
    bool bHit = false;
    for (const auto& Piece : Part.Pieces)
    {
        if (!Piece.bBlocks)
        {
            continue;
        }
        const FTransform& Pose = Piece.Transform;
        const FVector HalfSize = Pose.GetScale3D() * 50.0 + FVector(Radius);
        double PieceEntry;
        if (EntryFraction(Pose.InverseTransformPositionNoScale(From), Pose.InverseTransformVectorNoScale(Delta),
            FBox(-HalfSize, HalfSize), PieceEntry))
        {
            Entry = bHit ? FMath::Min(Entry, PieceEntry) : PieceEntry;
            bHit = true;
        }
    }
    return bHit;
}

int32 ARiverlightNeonBattleCity::AddTowerSection(EFinish Finish, const FVector& Center, const FVector& Size,
    EFinish Accent, float Resistance, bool bStructural)
{
    const int32 Index = Breakables.AddDefaulted();
    auto& Part = Breakables[Index];
    Part.Bounds = FBox(Center - Size * .5, Center + Size * .5);
    Part.Body = Finish;
    Part.Accent = Accent;
    Part.Resistance = Resistance;
    Part.bTowerSection = true;
    Part.bFailureFrame = bStructural;
    auto& Batch = MeshBatch(Finish, true, true);
    const FTransform Instance(FQuat::Identity, Center, Size * .01);
    const int32 InstanceIndex = Batch.AddInstance(Instance);
    Part.Pieces.Add({&Batch, InstanceIndex, Instance, true});
    BreakableInstances.FindOrAdd(&Batch).Add(InstanceIndex, Index);
    ++TowerSections;
    IndexBreakable(Index);
    return Index;
}

void ARiverlightNeonBattleCity::IndexBreakable(int32 Index)
{
    const FBox& Bounds = Breakables[Index].Bounds;
    const FIntVector Min = DamageCell(Bounds.Min);
    const FIntVector Max = DamageCell(Bounds.Max);
    for (int32 X = Min.X; X <= Max.X; ++X)
    {
        for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
        {
            for (int32 Z = Min.Z; Z <= Max.Z; ++Z)
            {
                DamageCells.FindOrAdd({X, Y, Z}).Add(Index);
            }
        }
    }
}

void ARiverlightNeonBattleCity::BuildGround()
{
    Place(EFinish::Road, {0, 0, -52}, {40400, 40400, 104}, true);
    Place(EFinish::Concrete, {0, 0, .6}, {4030, 4030, 1.2});
    Place(EFinish::DarkGlass, {0, 0, 1.3}, {3330, 3330, .8});
    Place(EFinish::Slate, {0, 0, 2.0}, {1860, 1860, .5}, false, 45);

    for (int32 Tile = -3; Tile <= 3; ++Tile)
    {
        const double Axis = Tile * 5200.0 + 2600.0;
        for (const double Side : {-1.0, 1.0})
        {
            const double Verge = Axis + Side * 558.0;
            Place(EFinish::Concrete, {Verge, 0, .45}, {34, 2 * RoadLimit, .9});
            Place(EFinish::Concrete, {0, Verge, .49}, {2 * RoadLimit, 34, .9});
        }
        for (int32 Mark = -18; Mark <= 18; ++Mark)
        {
            const double Along = Mark * 1000.0;
            Place(EFinish::Frame, {Axis, Along, 1.0}, {12, 260, 1.0});
            Place(EFinish::Frame, {Along, Axis, 1.08}, {260, 12, 1.0});
        }
    }

    for (const double Side : {-1.0, 1.0})
    {
        Place(EFinish::Frame, {Side * 2004, 0, 2.1}, {12, 4030, .9});
        Place(EFinish::Frame, {0, Side * 2004, 2.15}, {4030, 12, .9});
        const auto Accent = Side < 0.0 ? EFinish::Cyan : EFinish::Violet;
        for (const double Run : {-1.0, 1.0})
        {
            Place(Accent, {Side * 1880, Run * 990, 2.55}, {14, 950, 1.0});
            Place(Accent, {Run * 990, Side * 1880, 2.6}, {950, 14, 1.0});
            for (int32 Tick = 0; Tick < 6; ++Tick)
            {
                const double Position = Run * (370.0 + Tick * 177.0);
                Place(EFinish::Aqua, {Side * 165, Position, 2.6}, {5, 90, 1.1});
                Place(EFinish::White, {Position, Side * 165, 2.65}, {72, 4, 1.1});
            }
        }
    }
    // Thin inlays mark the four street approaches without adding traversal collision.
    const FBox Arrival = CurrentExchangeArrivalBounds();
    const FVector ExitMarks[] = {
        {Arrival.Max.X - 12.0, 1360.0, 3.7},
        {1180.0, Arrival.Max.Y - 12.0, 3.7},
        {Arrival.Min.X + 12.0, 0.0, 3.7},
        {0.0, Arrival.Min.Y + 12.0, 3.7},
    };
    for (int32 Exit = 0; Exit < UE_ARRAY_COUNT(ExitMarks); ++Exit)
    {
        const double Yaw = Exit * 90.0;
        const FVector Along = FRotator(0.0, Yaw, 0.0).Vector();
        const FVector Across(-Along.Y, Along.X, 0.0);
        for (const double Side : {-1.0, 1.0})
        {
            const FVector At = ExitMarks[Exit] + Across * (Side * 128.0);
            Place(EFinish::Aqua, At, {118.0, 5.0, 1.2}, false, Yaw + 90.0);
            Place(EFinish::Amber, At - Along * 23.0, {55.0, 5.0, 1.2}, false, Yaw + Side * 30.0);
        }
    }
}

double ARiverlightNeonBattleCity::GetCurrentExchangeSupportZ(const FVector& WorldPosition) const
{
    if (!ExchangeSupportBounds.IsValid || !ExchangeSupportBounds.IsInsideOrOnXY(WorldPosition))
    {
        return 0.0;
    }

    double Top = 0.0;
    for (const FBox& Slab : ExchangeSupportSlabs)
    {
        if (Slab.IsInsideOrOnXY(WorldPosition))
        {
            Top = FMath::Max(Top, Slab.Max.Z);
        }
    }
    return Top;
}

void ARiverlightNeonBattleCity::BuildCentralDojo(UMaterialInterface* Alloy, UMaterialInterface* Emitter)
{
    using namespace RiverlightSharedDojoStyle;
    const FVector TempleBottomCenter(TempleBottomX, TempleBottomY, TempleBottomZ);
    UStaticMesh* Temple = LoadObject<UStaticMesh>(nullptr, TempleMesh);
    auto* Stone = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Riverlight/Art/FieldGallery/Materials/M_GalleryStone.M_GalleryStone"));

    struct FSurface
    {
        float R, G, B, Metallic, Roughness;
        bool bEmissive;
    };
    constexpr FSurface Surfaces[] = {
        {.071f, .096f, .108f, .25f, .76f, false},
        {.071f, .096f, .108f, .25f, .76f, false},
        {.098f, .133f, .147f, .24f, .78f, false},
        {.049f, .116f, .116f, .10f, .82f, false},
        {.063f, .142f, .138f, .11f, .80f, false},
        {.23f, .048f, .042f, .47f, .44f, false},
        {.139f, .070f, .044f, .14f, .69f, false},
        {.043f, .061f, .084f, .46f, .51f, false},
        {.048f, .156f, .160f, .37f, .49f, false},
        {.39f, .202f, .086f, .68f, .51f, false},
        {.055f, 1.85f, 2.34f, .25f, .47f, true},
        {2.38f, .96f, .23f, .27f, .46f, true},
    };
    static_assert(UE_ARRAY_COUNT(Surfaces) == static_cast<int32>(RiverlightSharedDojoStyle::EFinish::Amber) + 1);

    TMap<int32, UInstancedStaticMeshComponent*> Batches;
    TArray<UMaterialInterface*, TInlineAllocator<16>> Palette;
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Surfaces); ++Index)
    {
        const auto& Surface = Surfaces[Index];
        UMaterialInterface* Finish = Stone;
        if (Index != static_cast<int32>(RiverlightSharedDojoStyle::EFinish::Stone) || !Finish)
        {
            auto* Paint = UMaterialInstanceDynamic::Create(Surface.bEmissive ? Emitter : Alloy, this);
            Paint->SetVectorParameterValue(TEXT("Color"), FLinearColor(Surface.R, Surface.G, Surface.B));
            Paint->SetScalarParameterValue(TEXT("Metallic"), Surface.Metallic);
            Paint->SetScalarParameterValue(TEXT("Roughness"), Surface.Roughness);
            Finish = Paint;
        }
        Palette.Add(Finish);
    }

    int32 Placed = 0;
    const auto PlacePart = [&](const FPart& Piece)
    {
        const int32 Finish = static_cast<int32>(Piece.Finish);
        auto*& Batch = Batches.FindOrAdd(Finish * 2 + int32(Piece.bBlocks));
        if (!Batch)
        {
            Batch = NewObject<UInstancedStaticMeshComponent>(this);
            AddInstanceComponent(Batch);
            Batch->SetupAttachment(CityRoot);
            Batch->SetMobility(bStaticCollision && Piece.bBlocks ? EComponentMobility::Static : EComponentMobility::Movable);
            Batch->SetStaticMesh(Cube);
            Batch->SetMaterial(0, Palette[Finish]);
            Batch->SetCollisionProfileName(Piece.bBlocks ? TEXT("BlockAll") : TEXT("NoCollision"));
            Batch->SetGenerateOverlapEvents(false);
            Batch->SetCanEverAffectNavigation(false);
            Batch->SetCastShadow(false);
            Batch->RegisterComponent();
        }
        const FVector At(Piece.X, Piece.Y, Piece.Z);
        const FVector Size(Piece.Width, Piece.Depth, Piece.Height);
        const FVector Half = Size * .5;
        const FRotator Rotation(Piece.Pitch, Piece.Yaw, Piece.Roll);
        Batch->AddInstance(FTransform(Rotation, At, Size * .01));
        if (Piece.bBlocks && At.Z + Half.Z <= 38.0 && Rotation.IsNearlyZero())
        {
            const FBox Slab = FBox(At - Half, At + Half).TransformBy(GetActorTransform());
            ExchangeSupportSlabs.Add(Slab);
            ExchangeSupportBounds += Slab;
        }
        ++Placed;
    };
    for (const FPart& Piece : CourtParts) { PlacePart(Piece); }
    if (!Temple)
    {
        for (const FPart& Piece : FallbackTempleParts) { PlacePart(Piece); }
    }
    else
    {
        const FBoxSphereBounds Bounds = Temple->GetBounds();
        const double Scale = TempleMaxWidth / (2.0 * FMath::Max(Bounds.BoxExtent.X, Bounds.BoxExtent.Y));
        const FRotator Facing(0., TempleYaw, 0.);
        FVector Anchor = TempleBottomCenter - Facing.RotateVector(Bounds.Origin * Scale);
        Anchor.Z += Bounds.BoxExtent.Z * Scale;
        auto* Shelter = NewObject<UStaticMeshComponent>(this, TEXT("RiverlightDojoTemple"));
        AddInstanceComponent(Shelter);
        Shelter->SetupAttachment(CityRoot);
        Shelter->SetMobility(EComponentMobility::Movable);
        Shelter->SetStaticMesh(Temple);
        Shelter->SetRelativeTransform(FTransform(Facing, Anchor, FVector(Scale)));
        Shelter->SetCollisionProfileName(TEXT("NoCollision"));
        Shelter->SetGenerateOverlapEvents(false);
        Shelter->SetCanEverAffectNavigation(false);
        Shelter->RegisterComponent();

        // The authored mesh is a combined architectural shell with no simple collision.
        // Use a compact core proxy so the walkable exterior loop stays clear of the roof overhang.
        auto* Core = NewObject<UBoxComponent>(this, TEXT("RiverlightDojoTempleCore"));
        AddInstanceComponent(Core);
        Core->SetupAttachment(CityRoot);
        if (bStaticCollision)
        {
            Core->SetMobility(EComponentMobility::Static);
        }
        Core->SetRelativeLocation(TempleBottomCenter + FVector(0, 15, 137));
        Core->SetBoxExtent(FVector(339, 230, 137), false);
        Core->SetCollisionProfileName(TEXT("BlockAll"));
        Core->SetGenerateOverlapEvents(false);
        Core->SetCanEverAffectNavigation(false);
        Core->RegisterComponent();
    }

    auto* Sign = NewObject<UTextRenderComponent>(this, TEXT("RiverlightDojoGateName"));
    AddInstanceComponent(Sign);
    Sign->SetupAttachment(CityRoot);
    Sign->SetRelativeLocation(FVector(-467, 60, 315));
    Sign->SetHorizontalAlignment(EHTA_Center);
    Sign->SetVerticalAlignment(EVRTA_TextCenter);
    Sign->SetText(FText::FromString(TEXT("RIVERLIGHT DOJO")));
    Sign->SetWorldSize(14.f);
    Sign->SetTextRenderColor(FColor(230, 235, 229));
    Sign->RegisterComponent();

    // The border is the reference layout for the teaching court. It is flush, with no collision at the footwork lane.
    namespace ArcadeStyle = RiverlightArcadeFacadeStudy;
    TMap<ArcadeStyle::EFinish, UInstancedStaticMeshComponent*> InlayBatches;
    for (const ArcadeStyle::FPart& Tile : ArcadeStyle::DojoLotusBorder)
    {
        auto*& Batch = InlayBatches.FindOrAdd(Tile.Finish);
        if (!Batch)
        {
            const auto& Finish = ArcadeStyle::Materials[static_cast<int32>(Tile.Finish)];
            auto* Surface = UMaterialInstanceDynamic::Create(Finish.bEmissive ? Emitter : Alloy, this);
            Surface->SetVectorParameterValue(TEXT("Color"), FLinearColor(Finish.R, Finish.G, Finish.B));
            Surface->SetScalarParameterValue(TEXT("Metallic"), Finish.Metallic);
            Surface->SetScalarParameterValue(TEXT("Roughness"), Finish.Roughness);
            Batch = NewObject<UInstancedStaticMeshComponent>(this);
            AddInstanceComponent(Batch);
            Batch->SetupAttachment(CityRoot);
            Batch->SetMobility(EComponentMobility::Movable);
            Batch->SetStaticMesh(Cube);
            Batch->SetMaterial(0, Surface);
            Batch->SetCollisionProfileName(TEXT("NoCollision"));
            Batch->SetGenerateOverlapEvents(false);
            Batch->SetCanEverAffectNavigation(false);
            Batch->SetCastShadow(false);
            Batch->RegisterComponent();
        }
        Batch->AddInstance(FTransform(FRotator(Tile.Pitch, Tile.Yaw, 0.0),
            FVector(Tile.X, Tile.Y, Tile.Z), FVector(Tile.Width, Tile.Depth, Tile.Height) * .01));
    }

    AddPracticalLight(TEXT("RiverlightDojoEntranceWarm"), FVector(-630, -18, 374),
        FLinearColor(1.f, .54f, .28f), 430.f, 570.f);
    AddPracticalLight(TEXT("RiverlightDojoCourtFill"), FVector(-1250, 181, 425),
        FLinearColor(.44f, .69f, 1.f), 215.f, 970.f);
    AddPracticalLight(TEXT("RiverlightDojoLanternWash"), FVector(-1160, 720, 465),
        FLinearColor(1.f, .51f, .28f), 310.f, 890.f);
    UE_LOG(LogTemp, Display, TEXT("Neon Siege central Dojo court built. Parts=%d OwnedTemple=%d"), Placed, Temple != nullptr);
}

void ARiverlightNeonBattleCity::BuildCurrentExchange()
{
    const FVector Center(1180.0, 1360.0, 0.0);
    int32 PieceCount = 0;
    const auto Piece = [&](EFinish Finish, double X, double Y, double Z, double Width, double Depth, double Height,
        bool bBlocks = false, double Yaw = 0.0)
    {
        ++PieceCount;
        return Place(Finish, Center + FVector(X, Y, Z), FVector(Width, Depth, Height), bBlocks, Yaw);
    };
    TArray<FCityPiece> Assembly;
    const auto FixturePiece = [&](EFinish Finish, double X, double Y, double Z, double Width, double Depth, double Height,
        bool bBlocks = false, double Yaw = 0.0)
    {
        Assembly.Add(Piece(Finish, X, Y, Z, Width, Depth, Height, bBlocks, Yaw));
    };
    const auto RegisterFixture = [&](EFinish Body, EFinish Accent, float Resistance)
    {
        const int32 Index = AddStreetFixture(Body, Accent, Resistance, MoveTemp(Assembly));
        Assembly.Reset();
        return Index;
    };

    const auto Support = [&](EFinish Finish, double X, double Y, double Z, double Width, double Depth, double Height)
    {
        const FVector At = Center + FVector(X, Y, Z);
        const FCityPiece Surface = Place(Finish, At, {Width, Depth, Height}, true);
        ++PieceCount;
        const FVector Half(Width * .5, Depth * .5, Height * .5);
        const FBox Slab = FBox(At - Half, At + Half).TransformBy(GetActorTransform());
        ExchangeSupportSlabs.Add(Slab);
        ExchangeSupportBounds += Slab;
        return Surface;
    };

    // The signaled south lip takes a jump from the apron, and the north stairs return to street height.
    ClimbTerrace = Support(EFinish::CurtainBlue, 940, 600, 100, 280, 300, 200);
    Piece(EFinish::Frame, 940, 598, 198.5, 273, 292, 3.0);
    Piece(EFinish::Amber, 940, 449, 194, 242, 3, 7);
    Piece(EFinish::Amber, 940, 455, 200, 240, 8, 1.5);
    Piece(EFinish::Aqua, 806, 602, 200, 4, 280, 1.5);
    Piece(EFinish::Aqua, 1074, 602, 200, 4, 280, 1.5);
    Piece(EFinish::Frame, 940, 447, 23, 263, 6, 32);
    Piece(EFinish::Slate, 940, 448, 110, 253, 4, 116);
    for (const double Side : {-1.0, 1.0})
    {
        const double EdgeX = 940 + Side * 123;
        Piece(EFinish::Frame, EdgeX, 447, 112, 15, 6, 154);
        Piece(EFinish::Aqua, EdgeX, 443.5, 112, 3, 1.5, 122);
        Piece(EFinish::Blue, 940 + Side * 72, 443.5, 110, 66, 4, 86);
        Piece(EFinish::Frame, 940 + Side * 72, 441, 81, 50, 1, 2.0);
    }
    for (int32 Step = 0; Step < 4; ++Step)
    {
        const double StepTop = 160.0 - Step * 40.0;
        const double Y = 790.0 + Step * 80.0;
        Support(EFinish::Frame, 940, Y, StepTop * .5, 220, 80, StepTop);
        Piece(EFinish::Aqua, 940, Y + 34, StepTop, 207, 7, 1.3);
    }
    for (const FVector& Mark : {FVector(762, 102, 3.0), FVector(830, 154, 3.0),
         FVector(875, 241, 3.0), FVector(890, 334, 3.0)})
    {
        Piece(EFinish::Amber, Mark.X, Mark.Y, Mark.Z, 42, 7, 1.1, false, 20);
    }

    // The south entry steps up to the platform without closing the open sides.
    Support(EFinish::Frame, 0, 0, 26, 970, 714, 48);
    Support(EFinish::Slate, 0, 10, 54, 940, 678, 12);
    Support(EFinish::Concrete, 0, -359, 17, 904, 38, 26);
    Support(EFinish::Roof, 0, -331, 39, 927, 34, 26);
    Piece(EFinish::Cyan, 0, -375, 31, 911, 3, 4);
    Piece(EFinish::Aqua, 0, -350, 53, 928, 4, 4);
    for (const double X : {-450.0, 450.0})
    {
        Piece(EFinish::Blue, X, 10, 61, 17, 660, 6);
        Piece(EFinish::Cyan, X, 4, 65, 5, 622, 2);
    }
    for (const double X : {-365.0, -183.0, 0.0, 183.0, 365.0})
    {
        Piece(EFinish::Frame, X, -180, 61, 4, 315, 3);
        Piece(EFinish::Frame, X, 201, 61, 4, 243, 3);
    }

    if (auto* Slate = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Riverlight/Art/Academy/Materials/M_AcademyPavers.M_AcademyPavers")))
    {
        const auto SlateBatch = [&](const TCHAR* Name, const FLinearColor& Tint)
        {
            auto* Paint = UMaterialInstanceDynamic::Create(Slate, this);
            Paint->SetVectorParameterValue(TEXT("Tint"), Tint);
            auto* Batch = NewObject<UInstancedStaticMeshComponent>(this, Name);
            AddInstanceComponent(Batch);
            Batch->SetupAttachment(CityRoot);
            Batch->SetMobility(EComponentMobility::Movable);
            Batch->SetStaticMesh(Cube);
            Batch->SetMaterial(0, Paint);
            Batch->SetCollisionProfileName(TEXT("NoCollision"));
            Batch->SetGenerateOverlapEvents(false);
            Batch->SetCanEverAffectNavigation(false);
            Batch->SetCastShadow(false);
            Batch->RegisterComponent();
            return Batch;
        };
        auto* DrySlate = SlateBatch(TEXT("ExchangeHonedSlate"), {.61f, .73f, .82f});
        auto* DarkSlate = SlateBatch(TEXT("ExchangeWetSlate"), {.37f, .54f, .66f});
        const auto Tile = [&](UInstancedStaticMeshComponent* Batch, const FVector& At, const FVector& Size, double Yaw)
        {
            Batch->AddInstance(FTransform(FRotator(0, Yaw, 0), At, Size * .01));
            ++PieceCount;
        };
        for (int32 Row = 0; Row < 7; ++Row)
        {
            for (int32 Column = 0; Column < 12; ++Column)
            {
                auto* Surface = (Column + Row * 3) % 7 == 0 ? DarkSlate : DrySlate;
                Tile(Surface, Center + FVector(-407 + Column * 74, -269 + Row * 90, 60.8),
                    {71.4, 87.4, 1.6}, 0.0);
            }
        }
        // An early foreground approach, with a side gutter distinct from the luminous navigation marks.
        const FVector PathStart(188, 228, 3.5);
        const FVector Forward = FVector(.588, .809, 0).GetSafeNormal2D();
        const FVector Cross(-Forward.Y, Forward.X, 0);
        const double Yaw = Forward.Rotation().Yaw;
        for (int32 Row = 0; Row < 19; ++Row)
        {
            const FVector At = PathStart + Forward * (55.0 * Row);
            for (int32 Column = -1; Column <= 1; ++Column)
            {
                Tile(Column == 0 && Row % 4 != 1 ? DrySlate : DarkSlate, At + Cross * (61.0 * Column),
                    {52.8, 59.0, 1.35}, Yaw);
            }
            if (Row % 3 == 1)
            {
                const FVector Edge = At + Cross * 101.0;
                Place(EFinish::Frame, Edge + FVector(0, 0, .32), {40, 12, 1.8}, false, Yaw);
                for (int32 Slot = -2; Slot <= 2; ++Slot)
                {
                    Place(EFinish::Concrete, Edge + Forward * (Slot * 6.0) + FVector(0, 0, 1.15),
                        {2.5, 9, .65}, false, Yaw + 18.0);
                }
            }
        }
    }

    for (const double X : {-336.0, 0.0, 336.0})
    {
        auto& Frame = ExchangeCanopyFrames.AddDefaulted_GetRef();
        for (const double Side : {-1.0, 1.0})
        {
            const double Y = Side * 255.0;
            FixturePiece(EFinish::Frame, X, Y, 72, 70, 75, 25, true);
            FixturePiece(EFinish::Roof, X, Y, 89, 49, 54, 14);
            FixturePiece(EFinish::Blue, X, Y, 230, 35, 45, 270, true);
            FixturePiece(EFinish::Slate, X, Y - 23, 224, 39, 8, 202);
            FixturePiece(EFinish::Cyan, X, Y - 29, 224, 8, 4, 179);
            FixturePiece(EFinish::Roof, X, Y, 374, 48, 60, 34);
            FixturePiece(EFinish::White, X, Y - 18, 111, 11, 5, 8);
            for (const double Height : {148.0, 301.0, 339.0})
            {
                FixturePiece(EFinish::Frame, X, Y, Height, 43, 51, 5);
                FixturePiece(EFinish::Concrete, X, Y - 27, Height, 28, 5, 3);
            }
            const int32 Post = RegisterFixture(EFinish::Blue, EFinish::Cyan, 39.f);
            (Side < 0.0 ? Frame.Posts.X : Frame.Posts.Y) = Post;
        }
        FixturePiece(EFinish::Frame, X, 0, 404, 42, 559, 25, true);
        FixturePiece(EFinish::Aqua, X, 0, 389, 11, 475, 7);
        FixturePiece(EFinish::Frame, X, 0, 558, 33, 55, 309, true);
        FixturePiece(EFinish::Aqua, X, -29, 553, 10, 4, 197);
        for (const double Y : {-194.0, 194.0})
        {
            FixturePiece(EFinish::Frame, X, Y, 380, 35, 52, 16);
            FixturePiece(EFinish::Amber, X, Y, 370, 24, 39, 4);
            for (int32 Louver = -2; Louver <= 2; ++Louver)
            {
                FixturePiece(EFinish::Roof, X, Y + Louver * 7.0, 366, 27, 2, 5);
            }
        }
        Frame.Truss = RegisterFixture(EFinish::Frame, EFinish::Aqua, 54.f);
    }

    const FVector2D Courses[] = {{86, 530}, {139, 508}, {193, 482}, {247, 456}, {302, 430}};
    // The western seam follows the diagonal plaza approach. A bay owns every course across its depth.
    const double WestSeams[] = {-255.0, -330.0, -353.0, -390.0, -420.0};
    static_assert(UE_ARRAY_COUNT(WestSeams) == UE_ARRAY_COUNT(Courses));
    const double EaveSeam = WestSeams[UE_ARRAY_COUNT(WestSeams) - 1];
    constexpr double EastSeam = 130.0;
    constexpr int32 BayCount = 3;
    const auto RoofPiece = [&](int32 Bay, double WestSeam, EFinish Finish, double X, double Y, double Z,
        double Width, double Depth, double Height, bool bBlocks = false)
    {
        const double Edges[] = {-490.0, WestSeam, EastSeam, 490.0};
        const double Left = FMath::Max(Edges[Bay], X - Width * .5);
        const double Right = FMath::Min(Edges[Bay + 1], X + Width * .5);
        if (Right > Left)
        {
            FixturePiece(Finish, (Left + Right) * .5, Y, Z, Right - Left, Depth, Height, bBlocks);
        }
    };
    for (const double Side : {-1.0, 1.0})
    {
        for (int32 Bay = 0; Bay < BayCount; ++Bay)
        {
            for (int32 Row = 0; Row < UE_ARRAY_COUNT(Courses); ++Row)
            {
                const FVector2D Course = Courses[Row];
                const double Seam = WestSeams[Row];
                RoofPiece(Bay, Seam, Row % 2 == 0 ? EFinish::Blue : EFinish::Slate, 0, Side * Course.X, Course.Y,
                    858 + 14 * Row, 55, 21, true);
                RoofPiece(Bay, Seam, EFinish::Frame, 0, Side * (Course.X + 27), Course.Y - 10, 863 + 14 * Row, 8, 12);
                for (const double X : {-392.0, -196.0, 0.0, 196.0, 392.0})
                {
                    RoofPiece(Bay, Seam, EFinish::Roof, X, Side * Course.X, Course.Y + 13, 15, 54, 6);
                }
            }
            RoofPiece(Bay, EaveSeam, EFinish::Cyan, 0, Side * 331, 438, 929, 7, 10);
            RoofPiece(Bay, EaveSeam, EFinish::White, 0, Side * 311, 415, 888, 9, 6);
            ExchangeCanopyRoof.Add(RegisterFixture(EFinish::Blue, EFinish::Cyan, 55.f));
        }
    }
    for (int32 Bay = 0; Bay < BayCount; ++Bay)
    {
        const double Seam = WestSeams[0];
        RoofPiece(Bay, Seam, EFinish::Frame, 0, 0, 570, 879, 116, 51, true);
        RoofPiece(Bay, Seam, EFinish::DarkGlass, 0, 0, 603, 839, 91, 17, true);
        RoofPiece(Bay, Seam, EFinish::Aqua, 0, -52, 587, 864, 8, 9);
        RoofPiece(Bay, Seam, EFinish::Aqua, 0, 52, 587, 864, 8, 9);
        for (const double X : {-458.0, 458.0})
        {
            RoofPiece(Bay, Seam, EFinish::Amber, X, 0, 570, 19, 14, 17);
        }
        const int32 Ridge = RegisterFixture(EFinish::Frame, EFinish::Aqua, 59.f);
        ExchangeCanopyRoof.Add(Ridge);
        if (Bay == 1) { ExchangeCanopyCenterRidge = Ridge; }
    }
    for (const int32 Bay : ExchangeCanopyRoof)
    {
        ExchangeCanopyBounds += Breakables[Bay].Bounds;
    }

    FixturePiece(EFinish::Frame, 0, -281, 354, 263, 25, 86, true);
    FixturePiece(EFinish::DarkGlass, 0, -295, 354, 254, 5, 75);
    FixturePiece(EFinish::Aqua, 0, -299, 393, 248, 3, 5);
    FixturePiece(EFinish::Blue, 0, -299, 313, 248, 3, 5);
    for (const double Side : {-1.0, 1.0})
    {
        FixturePiece(EFinish::Amber, Side * 19, -300, 355, 28, 5, 28, false, Side * -45);
    }
    for (const double Side : {-1.0, 1.0})
    {
        for (int32 Index = 0; Index < 4; ++Index)
        {
            FixturePiece(EFinish::White, Side * (48 + 15 * Index), -300, 355, 9, 4, 3);
        }
    }

    ExchangeCanopyFrames[1].Sign = RegisterFixture(EFinish::DarkGlass, EFinish::Aqua, 24.f);

    for (const double X : {-277.0, 277.0})
    {
        FixturePiece(EFinish::Frame, X, 144, 84, 15, 51, 48);
        FixturePiece(EFinish::Frame, X + 56, 144, 84, 15, 51, 48);
        FixturePiece(EFinish::Plum, X + 28, 144, 115, 99, 52, 14, true);
        FixturePiece(EFinish::Blue, X + 28, 169, 134, 99, 8, 32);
        FixturePiece(EFinish::Amber, X + 28, 116, 114, 73, 3, 3);
        RegisterFixture(EFinish::Plum, EFinish::Amber, 18.f);
    }
    for (const double X : {-180.0, 180.0})
    {
        FixturePiece(EFinish::Frame, X, -233, 118, 31, 30, 113, true);
        FixturePiece(EFinish::Plum, X, -233, 173, 45, 34, 22);
        FixturePiece(EFinish::Aqua, X, -251, 173, 31, 3, 12);
        RegisterFixture(EFinish::Frame, EFinish::Aqua, 20.f);
    }

    constexpr double WaterX = -180.0;
    constexpr double WaterY = -756.0;
    const FVector PoolCenter = Center + FVector(WaterX, WaterY, 44.5);
    Support(EFinish::Frame, WaterX, WaterY, 20, 555, 409, 36);
    auto* Water = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Riverlight/Art/NeonSiege/M_CurrentExchangeRunnel.M_CurrentExchangeRunnel"));
    const bool bRunnelMaterial = Water != nullptr;
    if (!Water)
    {
        Water = LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/Riverlight/Art/RelayWaterfront/M_ArchiveCanalFlow.M_ArchiveCanalFlow"));
    }
    auto* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    auto* Flow = Water && Plane ? UMaterialInstanceDynamic::Create(Water, this) : nullptr;
    if (Flow)
    {
        if (!bRunnelMaterial)
        {
            Flow->SetScalarParameterValue(TEXT("BankX"), static_cast<float>(PoolCenter.X - 255.5));
            Flow->SetScalarParameterValue(TEXT("FlowSpeed"), .84f);
            Flow->SetVectorParameterValue(TEXT("Color"), FLinearColor(.037f, .138f, .202f));
        }
        auto* Surface = NewObject<UStaticMeshComponent>(this, TEXT("CurrentExchangeFlowingPool"));
        AddInstanceComponent(Surface);
        Surface->SetupAttachment(CityRoot);
        Surface->SetRelativeLocation(PoolCenter);
        Surface->SetRelativeScale3D(FVector(5.11, 3.64, 1.0));
        Surface->SetStaticMesh(Plane);
        Surface->SetMaterial(0, Flow);
        Surface->SetMobility(EComponentMobility::Movable);
        Surface->SetCollisionProfileName(TEXT("NoCollision"));
        Surface->SetGenerateOverlapEvents(false);
        Surface->SetCanEverAffectNavigation(false);
        Surface->SetCastShadow(false);
        Surface->RegisterComponent();
        ++PieceCount;
    }
    else
    {
        Piece(EFinish::DarkGlass, WaterX, WaterY, 39, 512, 365, 5);
    }
    for (const double Side : {-1.0, 1.0})
    {
        FixturePiece(EFinish::Roof, WaterX, WaterY + Side * 190, 45, 552, 21, 20, true);
        FixturePiece(EFinish::DarkGlass, WaterX, WaterY + Side * 181, 49.5, 514, 8, 8);
        for (int32 Slab = -4; Slab <= 4; ++Slab)
        {
            const double X = WaterX + Slab * 58.0;
            FixturePiece(Slab % 3 == 0 ? EFinish::Concrete : EFinish::Slate,
                X, WaterY + Side * 191, 56, 54.4, 24, 3.6);
            FixturePiece(EFinish::Frame, X + 22.0, WaterY + Side * 201, 51.7, 3, 4, 10);
            if (Slab % 2 == 0)
            {
                FixturePiece(Side < 0.0 ? EFinish::Amber : EFinish::Aqua,
                    X, WaterY + Side * 176, 46.5, 21, 2.1, 2.1);
            }
        }
        RegisterFixture(EFinish::Roof, EFinish::Cyan, 29.f);
        FixturePiece(EFinish::Roof, WaterX + Side * 267, WaterY, 45, 19, 379, 20, true);
        FixturePiece(EFinish::Slate, WaterX + Side * 263, WaterY, 57, 25, 354, 5);
        FixturePiece(EFinish::Frame, WaterX + Side * 246, WaterY, 53, 16, 68, 17);
        FixturePiece(EFinish::DarkGlass, WaterX + Side * 238, WaterY, 49, 8, 54, 8);
        for (int32 Grate = -3; Grate <= 3; ++Grate)
        {
            FixturePiece(EFinish::Concrete, WaterX + Side * 233, WaterY + Grate * 7.4,
                50, 5, 2.2, 9);
        }
        FixturePiece(Side < 0.0 ? EFinish::Aqua : EFinish::Amber, WaterX + Side * 239,
            WaterY, 56, 2.6, 34, 2);
        RegisterFixture(EFinish::Roof, EFinish::White, 29.f);
    }
    for (const double X : {-482.0, 126.0})
    {
        for (const double Y : {-914.0, -602.0})
        {
            FixturePiece(EFinish::Concrete, X, Y, 28, 42, 43, 51, true);
            FixturePiece(EFinish::Frame, X, Y, 56, 29, 30, 8);
            FixturePiece(EFinish::DarkGlass, X, Y, 68, 24, 25, 16);
            FixturePiece(EFinish::Amber, X, Y - 12.5, 68, 15, 2.5, 10);
            FixturePiece(EFinish::Amber, X, Y + 12.5, 68, 15, 2.5, 10);
            FixturePiece(EFinish::Roof, X, Y, 78, 31, 32, 5);
            RegisterFixture(EFinish::Concrete, EFinish::Amber, 19.f);
        }
    }

    for (int32 Step = 0; Step < 7; ++Step)
    {
        Piece(EFinish::Concrete, 182, -515 - Step * 124, 5.3, 104, 53, 2.4);
        Piece(EFinish::Amber, 251, -515 - Step * 124, 5.0, 14, 22, 2.0);
    }
    for (int32 Step = 0; Step < 6; ++Step)
    {
        Piece(EFinish::Cyan, 526 + Step * 79, -188, 4.5, 55, 6, 2);
    }

    Breakables[ExchangeCanopyCenterRidge].FixtureLight = &AddPracticalLight(TEXT("CurrentExchangeCanopyAmber"),
        FVector(1180, 1160, 389), FLinearColor(1.0f, .56f, .31f), 340.f, 825.f);
    AddPracticalLight(TEXT("CurrentExchangePoolTeal"), PoolCenter + FVector(-200, 60, 114),
        FLinearColor(.16f, .66f, .82f), 200.f, 535.f);
    AddPracticalLight(TEXT("CurrentExchangePoolLantern"), PoolCenter + FVector(215, -133, 113),
        FLinearColor(1.f, .61f, .33f), 118.f, 415.f);
    UE_LOG(LogTemp, Display, TEXT("Neon Siege Current Exchange built. Pieces=%d Flow=%d Runnel=%d PracticalLights=3"),
        PieceCount, Flow != nullptr, bRunnelMaterial);
}


void ARiverlightNeonBattleCity::ReleaseExchangeFixtures(TArrayView<const int32> Parts, const FVector& Direction,
    const TCHAR* Structure, double LandingZ)
{
    TArray<int32, TInlineAllocator<4>> Released;
    FBox Bounds(ForceInit);
    for (const int32 Index : Parts)
    {
        if (Breakables.IsValidIndex(Index) && !Breakables[Index].bBroken)
        {
            Released.Add(Index);
            Bounds += Breakables[Index].Bounds;
        }
    }
    if (Released.IsEmpty())
    {
        return;
    }

    TArray<TPair<ARiverlightFlightSurveyor*, int32>, TInlineAllocator<2>> Riders;
    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        const auto* Player = It->Get();
        auto* Pilot = Player ? Cast<ARiverlightFlightSurveyor>(Player->GetPawn()) : nullptr;
        const auto* Movement = Pilot ? Pilot->GetCharacterMovement() : nullptr;
        if (Movement && Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor())
        {
            const FHitResult& Floor = Movement->CurrentFloor.HitResult;
            const int32 Support = FindBreakableIndex(Floor.GetComponent(), Floor.Item);
            if (Released.Contains(Support))
            {
                Riders.Emplace(Pilot, Support);
            }
        }
    }

    FVector Out = GetActorTransform().InverseTransformVectorNoScale(Direction).GetSafeNormal2D();
    if (Out.IsNearlyZero())
    {
        Out = FVector::ForwardVector;
    }
    const FVector Center = Bounds.GetCenter();
    const double Footprint = FMath::Min(Bounds.GetSize().X, Bounds.GetSize().Y);
    if (!CreateFallingStructure(Released, {Center, Out, Footprint, LandingZ}))
    {
        const FVector At = GetActorTransform().TransformPosition(FVector(Center.X, Center.Y, LandingZ));
        EmitDebris(At, Bounds.GetSize(), Direction, Breakables[Released[0]].Body, Released[0], 78.f, true);
        StartDebrisCleanup();
    }
    FChangedCityBatches ChangedBatches;
    for (const int32 Index : Released)
    {
        HideBrokenPart(Breakables[Index], ChangedBatches);
    }
    for (auto* Batch : ChangedBatches)
    {
        Batch->MarkRenderStateDirty();
    }
    for (const auto& Rider : Riders)
    {
        auto* Pilot = Rider.Key;
        Pilot->RefreshNeonGroundSupport();
        const auto* Movement = Pilot->GetCharacterMovement();
        UE_LOG(LogTemp, Display, TEXT("Neon %s rider support=%d falling=%d z=%.2f."),
            Structure, Rider.Value, Movement->IsFalling(), Pilot->GetActorLocation().Z);
    }
}

int32 ARiverlightNeonBattleCity::GetStandingExchangeCanopyTrusses() const
{
    int32 Standing = 0;
    for (const auto& Frame : ExchangeCanopyFrames)
    {
        Standing += !Breakables[Frame.Truss].bBroken;
    }
    return Standing;
}

void ARiverlightNeonBattleCity::RefreshExchangeCanopyLight()
{
    auto* Light = Breakables[ExchangeCanopyCenterRidge].FixtureLight;
    if (Light)
    {
        const bool bWarning = GetStandingExchangeCanopyTrusses() < ExchangeCanopyFrames.Num();
        Light->SetLightColor(bWarning ? FLinearColor(1.f, .15f, .07f) : FLinearColor(1.f, .56f, .31f));
        Light->SetIntensity(bWarning ? 490.f : 340.f);
    }
}

void ARiverlightNeonBattleCity::HandleExchangeFixtureSupportLoss(int32 Index, const FVector& Direction)
{
    for (int32 FrameIndex = 0; FrameIndex < ExchangeCanopyFrames.Num(); ++FrameIndex)
    {
        const auto& Frame = ExchangeCanopyFrames[FrameIndex];
        if (Index != Frame.Posts.X && Index != Frame.Posts.Y && Index != Frame.Truss)
        {
            continue;
        }
        TArray<int32, TInlineAllocator<2>> Attached;
        if ((Index == Frame.Posts.X || Index == Frame.Truss) && Frame.Sign != INDEX_NONE)
        {
            Attached.Add(Frame.Sign);
        }
        if (Breakables[Frame.Posts.X].bBroken && Breakables[Frame.Posts.Y].bBroken)
        {
            Attached.Add(Frame.Truss);
        }
        ReleaseExchangeFixtures(Attached, Direction);

        const int32 LostFrames = ExchangeCanopyFrames.Num() - GetStandingExchangeCanopyTrusses();
        if (LostFrames >= 2)
        {
            ReleaseExchangeFixtures(ExchangeCanopyRoof, Direction);
        }
        RefreshExchangeCanopyLight();
        UE_LOG(LogTemp, Display, TEXT("Neon Exchange canopy support struck frame=%d part=%s lost_trusses=%d."),
            FrameIndex, Index == Frame.Posts.X ? TEXT("south") : Index == Frame.Posts.Y ? TEXT("north") : TEXT("truss"), LostFrames);
        if (const UCapsuleComponent* Capsule = GetDesktopProbeCapsule())
        {
            ReportCanopySupportCollision(*Capsule, TEXT("support_hit"), FallingTowerSections.Num());
            ReportCanopyCapsuleCollision(*Capsule, TEXT("support_hit"));
        }
        return;
    }
}

bool ARiverlightNeonBattleCity::IsIntactExchangeCanopyRoof(const FHitResult& Hit) const
{
    const int32 Part = FindBreakableIndex(Hit.GetComponent(), Hit.Item);
    return ExchangeCanopyRoof.Contains(Part) && IsTraversalSurfaceIntact(Hit.GetComponent(), Hit.Item);
}

UPointLightComponent& ARiverlightNeonBattleCity::AddPracticalLight(const TCHAR* Name, const FVector& Location,
    const FLinearColor& Color, float Intensity, float Radius)
{
    auto* Light = NewObject<UPointLightComponent>(this, Name);
    AddInstanceComponent(Light);
    Light->SetupAttachment(CityRoot);
    Light->SetRelativeLocation(Location);
    Light->SetMobility(EComponentMobility::Movable);
    Light->SetCastShadows(false);
    Light->SetLightColor(Color);
    Light->SetIntensity(Intensity);
    Light->SetAttenuationRadius(Radius);
    Light->RegisterComponent();
    return *Light;
}

void ARiverlightNeonBattleCity::BuildMeridianSpan()
{
    enum class ESpanModule : uint8
    {
        Deck, SouthRail, NorthRail, Fixed, WestLanding, WestSouthLeg, WestNorthLeg, EastLanding, EastSouthLeg,
        EastNorthLeg, ArchRib, ArchCrossbar, ArchSign
    };
    constexpr int32 BayCount = 8;
    constexpr int32 ArchRibCount = 16;
    constexpr int32 CrossbarCount = 4;
    constexpr float ArchRibResistance = 73.f;
    constexpr float CrossbarResistance = 62.f;
    constexpr float SignResistance = 38.f;
    constexpr float DeckResistance = 86.f;
    constexpr float RailResistance = 28.f;
    constexpr float LegResistance = 88.f;
    constexpr float SupportedLandingResistance = 101.f;
    struct FSpanPiece
    {
        EFinish Finish;
        FVector Center;
        FVector Size;
        double Pitch;
        double Yaw;
        bool bBlocks;
        int32 Bay;
        ESpanModule Module;
    };
    struct FSpanBay
    {
        int32 Parts[3] = {INDEX_NONE, INDEX_NONE, INDEX_NONE};
    };

    FSpanBay Bays[BayCount];
    TArray<FCityPiece> ArchRibs[ArchRibCount];
    TArray<FCityPiece> Crossbars[CrossbarCount];
    TArray<FCityPiece> Sign;
    TMap<ESpanModule, int32> EndParts;
    TMap<ESpanModule, int32> LandingCaps;
    int32 CameraCasings = 0;
    const FSpanPiece Pieces[] = {
#include "RiverlightMeridianSpanPieces.inl"
    };
    for (const FSpanPiece& Piece : Pieces)
    {
        const FTransform Transform(FRotator(Piece.Pitch, Piece.Yaw, 0), Piece.Center, Piece.Size * .01);
        if (Piece.Module == ESpanModule::Fixed)
        {
            MeshBatch(Piece.Finish, Piece.bBlocks).AddInstance(Transform);
            continue;
        }

        TArray<FCityPiece>* ArchAssembly = nullptr;
        switch (Piece.Module)
        {
        case ESpanModule::ArchRib:
            check(Piece.Bay >= 0 && Piece.Bay < ArchRibCount);
            ArchAssembly = &ArchRibs[Piece.Bay];
            break;
        case ESpanModule::ArchCrossbar:
            check(Piece.Bay >= 0 && Piece.Bay < CrossbarCount);
            ArchAssembly = &Crossbars[Piece.Bay];
            break;
        case ESpanModule::ArchSign:
            ArchAssembly = &Sign;
            break;
        default:
            break;
        }
        if (ArchAssembly)
        {
            check(!Piece.bBlocks && (!ArchAssembly->IsEmpty() || Piece.Finish == EFinish::Frame));
            const bool bBlocksCamera = Piece.Finish == EFinish::Frame || Piece.Finish == EFinish::Plum;
            auto& Batch = MeshBatch(Piece.Finish, false, false, bBlocksCamera);
            ArchAssembly->Add({&Batch, Batch.AddInstance(Transform), Transform, false, bBlocksCamera});
            CameraCasings += bBlocksCamera;
            continue;
        }

        const bool bBayPiece = Piece.Bay != INDEX_NONE;
        check(!bBayPiece || (Piece.Bay >= 0 && Piece.Bay < BayCount && Piece.Module < ESpanModule::Fixed));
        const bool bLanding = Piece.Module == ESpanModule::WestLanding || Piece.Module == ESpanModule::EastLanding;
        int32& Primary = bBayPiece ? Bays[Piece.Bay].Parts[static_cast<uint8>(Piece.Module)]
            : EndParts.FindOrAdd(Piece.Module, INDEX_NONE);
        if (Piece.bBlocks)
        {
            int32& PartIndex = bLanding && Primary != INDEX_NONE ? LandingCaps.FindOrAdd(Piece.Module, INDEX_NONE) : Primary;
            check(PartIndex == INDEX_NONE && Piece.Pitch == 0.0 && Piece.Yaw == 0.0);
            const bool bDeck = Piece.Module == ESpanModule::Deck;
            const float Resistance = bDeck ? DeckResistance : bBayPiece ? RailResistance
                : bLanding ? SupportedLandingResistance : LegResistance;
            PartIndex = Breakables.Num();
            auto& Part = AddBreakable(Piece.Finish, Piece.Center, Piece.Size, Resistance);
            Part.Accent = bDeck ? EFinish::Violet : bBayPiece ? EFinish::Aqua : EFinish::Amber;
            Part.Collision->ComponentTags.Add(SpanTraversalSurface);
        }
        else
        {
            check(Breakables.IsValidIndex(Primary));
            auto& Batch = MeshBatch(Piece.Finish, false);
            Breakables[Primary].Pieces.Add({&Batch, Batch.AddInstance(Transform), Transform});
        }
    }
    const auto RegisterDecoration = [&](TArray<FCityPiece>& Assembly, EFinish Accent, float Resistance)
    {
        check(!Assembly.IsEmpty());
        const FTransform HitVolume = Assembly[0].Transform;
        const int32 Index = AddDecorativeBreakable(EFinish::Frame, Accent, HitVolume, Resistance, MoveTemp(Assembly));
        SpanArchBounds += Breakables[Index].Bounds;
    };
    for (auto& Rib : ArchRibs)
    {
        RegisterDecoration(Rib, EFinish::Aqua, ArchRibResistance);
    }
    for (auto& Crossbar : Crossbars)
    {
        RegisterDecoration(Crossbar, EFinish::White, CrossbarResistance);
    }
    RegisterDecoration(Sign, EFinish::Amber, SignResistance);

    for (const auto& Bay : Bays)
    {
        check(Breakables.IsValidIndex(Bay.Parts[0]) && Breakables.IsValidIndex(Bay.Parts[1])
            && Breakables.IsValidIndex(Bay.Parts[2]));
        SpanRailsByDeck.Add(Bay.Parts[0], FIntPoint(Bay.Parts[1], Bay.Parts[2]));
    }
    SpanLandings[0] = {
        FIntPoint(EndParts.FindChecked(ESpanModule::WestSouthLeg), EndParts.FindChecked(ESpanModule::WestNorthLeg)),
        FIntPoint(EndParts.FindChecked(ESpanModule::WestLanding), LandingCaps.FindChecked(ESpanModule::WestLanding)), Bays[0].Parts[0]};
    SpanLandings[1] = {
        FIntPoint(EndParts.FindChecked(ESpanModule::EastSouthLeg), EndParts.FindChecked(ESpanModule::EastNorthLeg)),
        FIntPoint(EndParts.FindChecked(ESpanModule::EastLanding), LandingCaps.FindChecked(ESpanModule::EastLanding)), Bays[BayCount - 1].Parts[0]};
    AddPracticalLight(TEXT("MeridianSignageWash"), {1250, 2460, 2000}, {.22f, .58f, 1.0f}, 660.f, 1560.f);
    UE_LOG(LogTemp, Display, TEXT("Neon Meridian arch camera occluders=%d."), CameraCasings);
    UE_LOG(LogTemp, Display, TEXT("Neon Siege Meridian Span built. Pieces=%d BreakableDecks=%d BreakableRails=%d PylonLegs=4 Landings=2 ArchRibs=%d Crossbars=%d Signs=1"),
        UE_ARRAY_COUNT(Pieces), SpanRailsByDeck.Num(), SpanRailsByDeck.Num() * 2, ArchRibCount, CrossbarCount);
}

FString ARiverlightNeonBattleCity::GetMeridianSpanCue(const FVector& WorldPosition) const
{
    const FVector At = GetActorTransform().InverseTransformPosition(WorldPosition);
    if (ExchangeCanopyBounds.IsValid && At.Z >= 0.0 && At.Z <= ExchangeCanopyBounds.Max.Z + 420.0
        && ExchangeCanopyBounds.ExpandBy(305.0).IsInsideOrOnXY(At))
    {
        const int32 Standing = GetStandingExchangeCanopyTrusses();
        if (Standing <= 1)
        {
            return TEXT("EXCHANGE CANOPY  |  Roof released");
        }
        if (Standing == 2)
        {
            return TEXT("EXCHANGE CANOPY  |  One truss lost  |  Roof still supported");
        }
    }
    const FMeridianGridLot* NearestLot = nullptr;
    const FMeridianGridBand* NearestBand = nullptr;
    double NearestDistance = FMath::Square(620.0);
    for (const FMeridianGridLot& Grid : MeridianGridLots)
    {
        const double Distance = FVector::DistSquared2D(At, Grid.Bounds.GetClosestPointTo(At));
        if (Distance < NearestDistance)
        {
            if (const auto* Band = Grid.Bands.FindByPredicate([&](const FMeridianGridBand& Candidate)
                { return At.Z >= Candidate.Floor && At.Z < Candidate.Top; }))
            {
                NearestLot = &Grid;
                NearestBand = Band;
                NearestDistance = Distance;
            }
        }
    }
    if (NearestBand)
    {
        int32 Open = 0;
        for (const auto& Face : NearestBand->Panels)
        {
            for (const int32 PartIndex : Face)
            {
                Open += Breakables[PartIndex].bBroken;
            }
        }
        const TCHAR* LotName = NearestLot->Slot == 0 ? TEXT("")
            : NearestLot->Slot == 1 ? TEXT("East lot  |  ") : TEXT("North lot  |  ");
        return FString::Printf(TEXT("MERIDIAN EAST GRID  |  %s%s  |  %d/12 bays open"), LotName,
            NearestBand->Story == 0 ? TEXT("Street") : TEXT("Upper"), Open);
    }
    if (At.Z >= 0.0 && At.Z < 1869.0)
    {
        for (const FSpanLanding& Landing : SpanLandings)
        {
            if (!Breakables.IsValidIndex(Landing.Slabs.X) || !Breakables[Landing.Slabs.X].Bounds.ExpandBy(420.0).IsInsideOrOnXY(At))
            {
                continue;
            }
            const int32 Standing = static_cast<int32>(!Breakables[Landing.Legs.X].bBroken) + !Breakables[Landing.Legs.Y].bBroken;
            return Standing == 0 ? TEXT("MERIDIAN PYLON  |  Landing released")
                : FString::Printf(TEXT("MERIDIAN PYLON  |  Supports %d/2  |  Aim a power strike above the footing"), Standing);
        }
    }
    if (At.Z > 2435.0 && SpanArchBounds.IsValid && SpanArchBounds.ExpandBy(490.0).IsInsideOrOn(At))
    {
        return TEXT("MERIDIAN ARCH  |  Charged chi and power strikes can break the ribs");
    }
    if (At.Z < 2020.0 || At.Z > 2435.0)
    {
        return {};
    }
    for (const auto& Bay : SpanRailsByDeck)
    {
        const auto& Deck = Breakables[Bay.Key];
        if (Deck.Bounds.IsInsideOrOnXY(At))
        {
            if (Deck.bBroken)
            {
                return TEXT("MERIDIAN SPAN  |  Deck gap");
            }
            const int32 Rails = static_cast<int32>(!Breakables[Bay.Value.X].bBroken) + !Breakables[Bay.Value.Y].bBroken;
            return FString::Printf(TEXT("MERIDIAN SPAN  |  Rails %d/2  |  Aim a power strike down to breach"), Rails);
        }
    }
    return {};
}

void ARiverlightNeonBattleCity::BuildMeridianSky()
{
    auto* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    auto* Material = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Riverlight/Art/NeonSiege/M_MeridianCampingSky.M_MeridianCampingSky"));
    if (!Material)
    {
        UE_LOG(LogTemp, Warning, TEXT("Neon Siege Milky Way material unavailable; loading the procedural sky."));
        Material = LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/Riverlight/Art/NeonSiege/M_MeridianNightSky.M_MeridianNightSky"));
    }
    if (!Sphere || !Material)
    {
        UE_LOG(LogTemp, Warning, TEXT("Neon Siege Meridian sky could not resolve its cooked assets."));
        return;
    }

    auto* Dome = NewObject<UStaticMeshComponent>(this, TEXT("MeridianNightSky"));
    AddInstanceComponent(Dome);
    Dome->SetupAttachment(CityRoot);
    Dome->SetRelativeLocation(FVector(0, 0, 3000));
    Dome->SetRelativeScale3D(FVector(1900));
    Dome->SetMobility(EComponentMobility::Movable);
    Dome->SetStaticMesh(Sphere);
    Dome->SetMaterial(0, Material);
    Dome->SetCollisionProfileName(TEXT("NoCollision"));
    Dome->SetGenerateOverlapEvents(false);
    Dome->SetCanEverAffectNavigation(false);
    Dome->SetCastShadow(false);
    Dome->SetReceivesDecals(false);
    Dome->RegisterComponent();
}

void ARiverlightNeonBattleCity::BuildDistrict()
{
    FRandomStream Random(8802273);
    const EFinish Bodies[] = {EFinish::Slate, EFinish::Blue, EFinish::Jade, EFinish::Plum};
    const EFinish Accents[] = {EFinish::Cyan, EFinish::Aqua, EFinish::Violet, EFinish::Amber};
    const FVector HeroLots[] = {
        {-4050, -1580, 0}, {4050, 1580, 0}, {-1510, 4100, 0},
        {1510, -4100, 0}, {-4000, 4450, 0}, {4000, -4450, 0},
        {-9320, -9440, 0}, {9370, 9420, 0}, {-9410, 9180, 0}, {9100, -9440, 0},
        {14700, -4420, 0}, {-14700, 4420, 0}, {-4420, -14700, 0}, {4420, 14700, 0}
    };

    for (int32 Row = -3; Row <= 3; ++Row)
    {
        for (int32 Column = -3; Column <= 3; ++Column)
        {
            if (FMath::Abs(Row) + FMath::Abs(Column) < 2)
            {
                continue;
            }
            const FVector LotCenter(Row * 5200.0, Column * 5200.0, 0);
            Place(EFinish::Concrete, LotCenter + FVector(0, 0, .55), {3910, 3910, 1.1});
            for (int32 Lot = 0; Lot < 3; ++Lot)
            {
                const double X = Lot == 0 ? -920.0 : 700.0;
                const double Y = Lot == 2 ? 950.0 : -780.0;
                const FVector Center = LotCenter + FVector(X + Random.FRandRange(-155.f, 155.f),
                    Y + Random.FRandRange(-145.f, 145.f), 0);
                bool bOverlapsHeroLot = false;
                for (const FVector& Hero : HeroLots)
                {
                    const FVector Delta = Center - Hero;
                    bOverlapsHeroLot |= FMath::Abs(Delta.X) < 1810.0 && FMath::Abs(Delta.Y) < 1810.0;
                }
                if (bOverlapsHeroLot)
                {
                    continue;
                }
                const double Height = Random.FRandRange(3550.f, 12600.f);
                BuildTower(Center, Random.FRandRange(990.f, 1510.f),
                    Random.FRandRange(1020.f, 1490.f), Height,
                    Bodies[Random.RandRange(0, 3)], Accents[Random.RandRange(0, 3)], false, Random,
                    Row == 1 && Column == 1 ? Lot : INDEX_NONE, Row == 2 && Column == 1 && Lot == 0);
            }
        }
    }

    const double Heights[] = {
        6500, 8100, 7150, 7900, 8550, 9000,
        11400, 12600, 11900, 10400, 11000, 9700, 12300, 10800
    };
    static_assert(UE_ARRAY_COUNT(HeroLots) == UE_ARRAY_COUNT(Heights));
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(HeroLots); ++Index)
    {
        const FVector Lot = HeroLots[Index];
        const double Width = 1420.0 + (Index % 3) * 125.0;
        const double Depth = 1450.0 + (Index % 2) * 185.0;
        Place(EFinish::Roof, Lot + FVector(0, 0, .78), {Width + 570, Depth + 570, 1.5});
        BuildTower(Lot, Width, Depth, Heights[Index], Bodies[Index % 4], Accents[Index % 4], true, Random);
    }
    BuildMeridianGridRelay();
}

ARiverlightNeonBattleCity::EFinish ARiverlightNeonBattleCity::CurtainWallFinish(EFinish Body)
{
    const int32 Index = static_cast<int32>(Body);
    const int32 First = static_cast<int32>(EFinish::Slate);
    const int32 Last = static_cast<int32>(EFinish::Jade);
    return Index >= First && Index <= Last
        ? static_cast<EFinish>(static_cast<int32>(EFinish::CurtainSlate) + Index - First) : Body;
}

void ARiverlightNeonBattleCity::AddMeridianGridSkin(FTowerColumn& Tower, FMeridianGridBand& Band,
    int32 Slot, EFinish Body, EFinish Accent, double Width, double Depth)
{
    constexpr double CornerWidth = 58.0;
    constexpr double Thickness = 32.0;
    constexpr float SkinResistance = 60.f;
    const FVector Lot = Tower.Center;
    const double Height = Band.Top - Band.Floor;
    for (int32 Face = 0; Face < 4; ++Face)
    {
        const bool bXFace = Face < 2;
        const double Side = Face % 2 == 0 ? -1.0 : 1.0;
        const double Normal = Side * ((bXFace ? Width : Depth) * .5 - Thickness * .5);
        const double Span = ((bXFace ? Depth : Width) - CornerWidth * 2.0) / 3.0;
        for (int32 Bay = 0; Bay < 3; ++Bay)
        {
            const double Across = (Bay - 1) * Span;
            const FVector At = Lot + (bXFace ? FVector(Normal, Across, Band.Floor + Height * .5)
                : FVector(Across, Normal, Band.Floor + Height * .5));
            const FVector Size = bXFace ? FVector(Thickness, Span, Height) : FVector(Span, Thickness, Height);
            const int32 PartIndex = AddTowerSection(CurtainWallFinish(Body), At, Size, Accent, SkinResistance);
            Tower.Sections.Add(PartIndex);
            Band.Panels[Face][Bay] = PartIndex;
            auto& Skin = Breakables[PartIndex];
            Skin.Body = Body;
            Skin.MeridianGridSlot = Slot;
            Skin.MeridianGridStory = Band.Story;
            Skin.MeridianGridFace = Face;
            Skin.MeridianGridBay = Bay;

            const FVector Outward = bXFace ? FVector(Side, 0, 0) : FVector(0, Side, 0);
            const double Inset = Span * .5 - 7.0;
            const FVector Seam = At + Outward * (Thickness * .5 + 1.5)
                + (bXFace ? FVector(0, Inset, 0) : FVector(Inset, 0, 0));
            Skin.Pieces.Add(Place(Accent, Seam, bXFace ? FVector(3, 4, Height - 20.0) : FVector(4, 3, Height - 20.0)));
        }
    }
}

int32 ARiverlightNeonBattleCity::AddMeridianGridLanding(int32 Slot, const TCHAR* Side, const FVector& Wall,
    const FVector2D& DeckSize, double Out, EFinish Accent)
{
    constexpr double DeckThickness = 38.0;
    constexpr float SupportResistance = 54.f;
    const double Length = DeckSize.X;
    const double Width = DeckSize.Y;
    const FVector Center = Wall + FVector(Out * Length * .5, 0, 0);
    auto& Landing = MeridianGridLandings.AddDefaulted_GetRef();
    Landing.Deck = Breakables.Num();
    // The deck stays whole until both of its own brackets fail.
    auto& Deck = AddBreakable(EFinish::Slate, Center - FVector(0, 0, DeckThickness * .5),
        {Length, Width, DeckThickness}, 0.f, true);
    Deck.Accent = Accent;
    Deck.Pieces.Add(Place(EFinish::Frame, Center - FVector(0, 0, 45), {Length - 24, Width - 56, 14}));
    for (const double Edge : {-1.0, 1.0})
    {
        const FVector Rim = Center + FVector(0, Edge * (Width * .5 - 7.0), 0);
        Deck.Pieces.Add(Place(EFinish::Frame, Rim - FVector(0, 0, 13), {Length, 15, 17}));
        Deck.Pieces.Add(Place(Accent, Rim + FVector(0, 0, 1), {Length - 14, 5, 3}));
    }
    Deck.Pieces.Add(Place(Accent, Wall + FVector(Out * (Length - 10.0), 0, -8.0), {7, Width - 18, 9}));

    for (int32 Support = 0; Support < 2; ++Support)
    {
        const double Offset = (Support == 0 ? -.35 : .35) * Width;
        const FVector Anchor = Wall + FVector(Out * 33.0, Offset, -180.0);
        (Support == 0 ? Landing.Supports.X : Landing.Supports.Y) = Breakables.Num();
        auto& Bracket = AddBreakable(EFinish::Frame, Anchor, {66, 76, 284}, SupportResistance);
        Bracket.Accent = Accent;
        Bracket.Pieces.Add(Place(Accent, Anchor + FVector(Out * 36.0, 0, 0), {5, 10, 224}));
        const FVector Heel = Wall + FVector(Out * 46.0, Offset, -306.0);
        const FVector Top = Center + FVector(Out * Length * .24, Offset, -44.0);
        const FVector Span = Top - Heel;
        auto& BeamBatch = MeshBatch(EFinish::Frame, false);
        const FTransform Beam(Span.Rotation(), (Heel + Top) * .5, {Span.Size() * .01, .43, .39});
        Bracket.Pieces.Add({&BeamBatch, BeamBatch.AddInstance(Beam), Beam});
    }

    UE_LOG(LogTemp, Display, TEXT("Neon Meridian East Grid landing lot=1,1,%d side=%s deck=%d supports=%d,%d x=%.2f y=%.2f z=%.2f length=%.2f width=%.2f."),
        Slot, Side, Landing.Deck, Landing.Supports.X, Landing.Supports.Y, Center.X, Center.Y, Center.Z, Length, Width);
    return Landing.Deck;
}

void ARiverlightNeonBattleCity::BuildMeridianGridRelay()
{
    const auto* East = MeridianGridLots.FindByPredicate([](const FMeridianGridLot& Lot) { return Lot.Slot == 1; });
    if (!East || !MeridianGridLandings.IsValidIndex(1))
    {
        return;
    }
    const auto* Upper = East->Bands.FindByPredicate([](const FMeridianGridBand& Band) { return Band.Story == 2; });
    const FBox& Previous = Breakables[MeridianGridLandings[1].Deck].Bounds;
    const double NearY = Previous.Max.Y;
    const double FarY = East->Bounds.Max.Y;
    if (!Upper || FarY - NearY < 160.0)
    {
        return;
    }

    // The shelf meets the side of the neighboring landing without overlapping its collision.
    AddMeridianGridLanding(1, TEXT("west relay"), {East->Bounds.Min.X, (NearY + FarY) * .5, Upper->Floor},
        {350.0, FarY - NearY}, -1.0, Breakables[Upper->Panels[0][2]].Accent);
    BuildMeridianGridUpperLink({East->Bounds.Min.X, FarY, Upper->Floor});
}

void ARiverlightNeonBattleCity::BuildMeridianGridUpperLink(const FVector& DepartureWall)
{
    const auto* North = MeridianGridLots.FindByPredicate([](const FMeridianGridLot& Lot) { return Lot.Slot == 2; });
    const auto* Upper = North ? North->Bands.FindByPredicate(
        [](const FMeridianGridBand& Band) { return Band.Story == 2; }) : nullptr;
    if (!Upper)
    {
        return;
    }

    const double NorthWallX = North->Bounds.Min.X;
    const double NearY = North->Bounds.Min.Y;
    const double X = FMath::Min(DepartureWall.X, NorthWallX) - 160.0;
    const FVector Start(X, DepartureWall.Y - 4.0, DepartureWall.Z);
    const FVector End(X, NearY + 4.0, Upper->Floor);
    const FVector Span = End - Start;
    if (Span.Y < 240.0 || FMath::Abs(Span.Z) > Span.Y * .45)
    {
        return;
    }

    const EFinish Accent = Breakables[Upper->Panels[0][0]].Accent;
    AddMeridianGridLanding(2, TEXT("west reception"), {NorthWallX, NearY + 210.0, Upper->Floor},
        {350.0, 420.0}, -1.0, Accent);

    constexpr double Width = 270.0;
    constexpr double Thickness = 38.0;
    const double Length = Span.Size();
    const FQuat Rotation = FRotationMatrix::MakeFromXY(FVector::ForwardVector, Span).ToQuat();
    const FVector Top = (Start + End) * .5;
    const FVector Center = Top - Rotation.GetAxisZ() * (Thickness * .5);
    const FVector Size(Width, Length, Thickness);
    auto& Link = MeridianGridLandings.AddDefaulted_GetRef();
    Link.Deck = Breakables.AddDefaulted();
    {
        auto& Ramp = Breakables[Link.Deck];
        Ramp.Body = EFinish::Slate;
        Ramp.Accent = Accent;
        Ramp.bFailureFrame = true;
        const FTransform Tread(Rotation, Center, Size * .01);
        Ramp.Bounds = FBox(FVector(-50), FVector(50)).TransformBy(Tread);
        AddDamageProxy(Link.Deck, Center, Size * .5, Rotation);
        const auto AddRampPiece = [&](EFinish Finish, const FVector& LocalCenter, const FVector& Dimensions)
        {
            auto& Batch = MeshBatch(Finish, false);
            const FTransform Transform(Rotation, Top + Rotation.RotateVector(LocalCenter), Dimensions * .01);
            Ramp.Pieces.Add({&Batch, Batch.AddInstance(Transform), Transform});
        };
        AddRampPiece(EFinish::Slate, {0, 0, -Thickness * .5}, Size);
        for (const double Edge : {-1.0, 1.0})
        {
            const double Rim = Edge * (Width * .5 - 8.0);
            AddRampPiece(EFinish::Frame, {Rim, 0, -28}, {15, Length, 34});
            AddRampPiece(Accent, {Rim, 0, 1}, {5, Length - 16, 3});
        }
        for (const double Along : {-.32, 0.0, .32})
        {
            AddRampPiece(EFinish::Frame, {0, Along * Length, -48}, {Width - 22, 20, 23});
        }
    }

    for (int32 Support = 0; Support < 2; ++Support)
    {
        const FVector At = FMath::Lerp(Start, End, Support == 0 ? .24 : .76);
        const double Footing = At.Z - 272.0;
        Place(EFinish::Concrete, {At.X, At.Y, Footing * .5}, {134, 156, Footing}, true);
        Place(EFinish::Frame, {At.X, At.Y, 30}, {214, 212, 60}, true);
        (Support == 0 ? Link.Supports.X : Link.Supports.Y) = Breakables.Num();
        auto& Collar = AddBreakable(EFinish::Frame, At - FVector(0, 0, 152), {118, 124, 240}, 62.f);
        Collar.Accent = Accent;
        for (const double Side : {-1.0, 1.0})
        {
            Collar.Pieces.Add(Place(Accent, At + FVector(Side * 60, 0, -152), {4, 42, 166}));
        }
    }

    UE_LOG(LogTemp, Display, TEXT("Neon Meridian East Grid ramp deck=%d supports=%d,%d start=%s end=%s width=%.0f."),
        Link.Deck, Link.Supports.X, Link.Supports.Y, *Start.ToCompactString(), *End.ToCompactString(), Width);
}

void ARiverlightNeonBattleCity::BuildMeridianGridExit()
{
    const auto* North = MeridianGridLots.FindByPredicate([](const FMeridianGridLot& Lot) { return Lot.Slot == 2; });
    const auto* Upper = North ? North->Bands.FindByPredicate(
        [](const FMeridianGridBand& Band) { return Band.Story == 2; }) : nullptr;
    if (!Upper)
    {
        return;
    }

    const auto& EastBay = Breakables[Upper->Panels[1][0]];
    const double BayY = EastBay.Bounds.GetCenter().Y;
    MeridianGridEastExit = AddMeridianGridLanding(2, TEXT("east exit"), {North->Bounds.Max.X, BayY, Upper->Floor},
        {560.0, 416.0}, 1.0, EastBay.Accent);
}

void ARiverlightNeonBattleCity::BuildMeridianEastRoofSupports()
{
    if (!Breakables.IsValidIndex(MeridianEastRoof.Cap) || !Breakables.IsValidIndex(MeridianEastRoof.Crown))
    {
        return;
    }

    const auto& Roof = Breakables[MeridianEastRoof.Cap];
    const FBox RoofBounds = Roof.Bounds;
    const double RimY = Breakables[MeridianEastRoof.Crown].Bounds.Max.Y;
    const EFinish Accent = Roof.Accent;
    const int32 TowerIndex = Roof.TowerColumn;
    const int32 RoofStory = Roof.TowerStory;
    auto& Tower = TowerColumns[TowerIndex];
    const double Z = RoofBounds.Min.Z - 100.0;
    const double X = RoofBounds.GetCenter().X;

    for (int32 Side = 0; Side < 2; ++Side)
    {
        const FVector Center(X + (Side == 0 ? -210.0 : 210.0), RimY + 30.0, Z);
        const int32 Support = Breakables.Num();
        (Side == 0 ? MeridianEastRoof.Supports.X : MeridianEastRoof.Supports.Y) = Support;
        // Include these in the original roof story when a lower tower band fails.
        Tower.Sections.Add(Support);
        auto& Bracket = AddBreakable(EFinish::Frame, Center, {110, 60, 200}, 54.f);
        Bracket.Accent = Accent;
        Bracket.TowerColumn = TowerIndex;
        Bracket.TowerStory = RoofStory;
        Bracket.Pieces.Add(Place(EFinish::Slate, Center + FVector(0, 26, 82), {118, 67, 25}));
        Bracket.Pieces.Add(Place(Accent, Center + FVector(0, 31.5, 24), {80, 4, 18}));

        auto& BraceBatch = MeshBatch(EFinish::Frame, false);
        for (const double Inset : {-39.0, 39.0})
        {
            const FVector Heel = Center + FVector(Inset, -20, -85);
            const FVector Toe = Center + FVector(Inset, 55, 82);
            const FVector Diagonal = Toe - Heel;
            const FTransform Beam(Diagonal.Rotation(), (Heel + Toe) * .5, {Diagonal.Size() * .01, .16, .20});
            Bracket.Pieces.Add({&BraceBatch, BraceBatch.AddInstance(Beam), Beam});
        }
        UE_LOG(LogTemp, Display, TEXT("Neon Meridian east roof bracket support=%d cap=%d crown=%d center=%s."),
            Support, MeridianEastRoof.Cap, MeridianEastRoof.Crown, *Center.ToCompactString());
    }
}

void ARiverlightNeonBattleCity::HandleMeridianEastRoofSupportLoss(int32 Index, const FVector& Direction)
{
    const FIntPoint Supports = MeridianEastRoof.Supports;
    if (Index != Supports.X && Index != Supports.Y)
    {
        return;
    }
    const int32 Standing = static_cast<int32>(!Breakables[Supports.X].bBroken) + !Breakables[Supports.Y].bBroken;
    if (Standing == 0)
    {
        // Release the solid crown with the cap so the original shoulder is the next floor.
        const int32 UpperAssembly[] = {MeridianEastRoof.Cap, MeridianEastRoof.Crown};
        const double ShoulderZ = Breakables[MeridianEastRoof.Crown].Bounds.Min.Z;
        ReleaseExchangeFixtures(UpperAssembly, Direction, TEXT("Meridian east roof"), ShoulderZ);
    }
    UE_LOG(LogTemp, Display, TEXT("Neon Meridian east roof support=%d cap=%d crown=%d standing=%d released=%d."),
        Index, MeridianEastRoof.Cap, MeridianEastRoof.Crown, Standing, Breakables[MeridianEastRoof.Cap].bBroken);
}

void ARiverlightNeonBattleCity::HandleMeridianGridSupportLoss(int32 Index, const FVector& Direction)
{
    for (const auto& Landing : MeridianGridLandings)
    {
        if (Index != Landing.Supports.X && Index != Landing.Supports.Y)
        {
            continue;
        }
        const int32 Standing = static_cast<int32>(!Breakables[Landing.Supports.X].bBroken)
            + static_cast<int32>(!Breakables[Landing.Supports.Y].bBroken);
        if (Standing == 0)
        {
            const int32 Deck[] = {Landing.Deck};
            ReleaseExchangeFixtures(Deck, Direction, TEXT("Meridian Grid landing"));
        }
        UE_LOG(LogTemp, Display, TEXT("Neon Meridian Grid landing support=%d deck=%d standing=%d released=%d."),
            Index, Landing.Deck, Standing, Breakables[Landing.Deck].bBroken);
        return;
    }
}

void ARiverlightNeonBattleCity::BuildTower(const FVector& Lot, double Width, double Depth,
    double Height, EFinish Body, EFinish Accent, bool bBreachable, FRandomStream& Random,
    int32 MeridianGridSlot, bool bMeridianEastRoof)
{
    if (bBreachable)
    {
        BuildBreachableTower(Lot, Width, Depth, Height, Body, Accent);
        return;
    }
    const double Shoulder = Height * .69;
    const double Crown = Height * .89;
    const EFinish Wall = CurtainWallFinish(Body);
    const int32 BandCount = FMath::CeilToInt32(Shoulder / 1120.0);
    const double BandHeight = Shoulder / BandCount;
    const int32 TowerIndex = TowerColumns.AddDefaulted();
    auto& Column = TowerColumns[TowerIndex];
    Column.Center = Lot;
    Column.Footprint = FMath::Min(Width, Depth);
    TArray<int32, TInlineAllocator<16>> SolidBands;
    SolidBands.Init(INDEX_NONE, BandCount);
    FMeridianGridLot* GridLot = nullptr;
    if (MeridianGridSlot != INDEX_NONE)
    {
        GridLot = &MeridianGridLots.AddDefaulted_GetRef();
        GridLot->Slot = MeridianGridSlot;
        GridLot->Bounds = FBox(Lot - FVector(Width * .5, Depth * .5, 0),
            Lot + FVector(Width * .5, Depth * .5, Height));
    }
    for (int32 Index = 0; Index < BandCount; ++Index)
    {
        const double Bottom = Index * BandHeight;
        const double Top = (Index + 1) * BandHeight;
        auto& Story = Column.Stories.AddDefaulted_GetRef();
        Story.FirstSection = Column.Sections.Num();
        Story.Bottom = Bottom;
        Story.Top = Top;
        FMeridianGridBand* GridBand = nullptr;
        if (GridLot && (Index == 0 || Index == 2))
        {
            GridBand = &GridLot->Bands.AddDefaulted_GetRef();
            GridBand->Story = Index;
            GridBand->Floor = Bottom;
            GridBand->Top = Top;
            AddMeridianGridSkin(Column, *GridBand, GridLot->Slot, Body, Accent, Width, Depth);
        }
        else
        {
            const int32 Section = AddTowerSection(Wall, Lot + FVector(0, 0, (Bottom + Top) * .5),
                {Width, Depth, Top - Bottom}, Accent, 56.f);
            Column.Sections.Add(Section);
            SolidBands[Index] = Section;
            auto& Band = Breakables[Section];
            Band.Body = Body;
            Band.TowerColumn = TowerIndex;
            Band.TowerStory = Index;
        }

        const double RibTop = Index + 1 == BandCount ? Top + 38.0 : Top;
        const double LightBottom = FMath::Max(11.0, Bottom);
        const double LightTop = FMath::Min(Shoulder + 27.0, RibTop);
        for (const double X : {-1.0, 1.0})
        {
            for (const double Y : {-1.0, 1.0})
            {
                const FVector Corner(X * (Width * .5 - 29.0), Y * (Depth * .5 - 29.0), 0.0);
                const FVector Rib = Lot + Corner + FVector(0, 0, (Bottom + RibTop) * .5);
                const FVector RibSize(58, 58, RibTop - Bottom);
                int32 RibOwner = SolidBands[Index];
                if (GridBand)
                {
                    RibOwner = AddTowerSection(EFinish::Frame, Rib, RibSize, Accent, 78.f, true);
                    Column.Sections.Add(RibOwner);
                    Story.Pillars[(X > 0 ? 2 : 0) + (Y > 0 ? 1 : 0)] = RibOwner;
                    auto& Pillar = Breakables[RibOwner];
                    Pillar.TowerColumn = TowerIndex;
                    Pillar.TowerStory = Index;
                    Pillar.RequiredPanels[0] = GridBand->Panels[X > 0 ? 1 : 0][Y > 0 ? 2 : 0];
                    Pillar.RequiredPanels[1] = GridBand->Panels[Y > 0 ? 3 : 2][X > 0 ? 2 : 0];
                }
                auto& RibPart = Breakables[RibOwner];
                if (!GridBand)
                {
                    RibPart.Pieces.Add(Place(EFinish::Frame, Rib, RibSize));
                }
                const FVector Edge = Lot + Corner + FVector(0, 0, (LightBottom + LightTop) * .5);
                RibPart.Pieces.Add(Place(Accent, Edge + FVector(X * 32, Y * 7, 0), {7, 12, LightTop - LightBottom}));
                RibPart.Pieces.Add(Place(Accent, Edge + FVector(X * 7, Y * 32, 0), {12, 7, LightTop - LightBottom}));
            }
        }
    }

    const auto AppendUpperStory = [&](int32 Section)
    {
        auto& Story = Column.Stories.AddDefaulted_GetRef();
        Story.FirstSection = Column.Sections.Num();
        auto& Part = Breakables[Section];
        Story.Bottom = Part.Bounds.Min.Z;
        Story.Top = Part.Bounds.Max.Z;
        Part.TowerColumn = TowerIndex;
        Part.TowerStory = Column.Stories.Num() - 1;
        Column.Sections.Add(Section);
    };
    AppendUpperStory(AddTowerSection(EFinish::Frame, Lot + FVector(-Width * .07, Depth * .05, (Shoulder + Crown) * .5),
        {Width * .81, Depth * .75, Crown - Shoulder}, Accent, 62.f));
    const FVector Roof = Lot + FVector(-Width * .12, Depth * .06, Height);
    const int32 CrownSection = AddTowerSection(Wall,
        Roof - FVector(0, 0, (Height - Crown) * .5), {Width * .58, Depth * .54, Height - Crown}, Accent, 64.f);
    Breakables[CrownSection].Body = Body;
    AppendUpperStory(CrownSection);
    const int32 RoofSection = AddTowerSection(EFinish::Roof, Roof, {Width * .64, Depth * .61, 28}, Accent, 48.f);
    AppendUpperStory(RoofSection);
    if (bMeridianEastRoof)
    {
        MeridianEastRoof.Cap = RoofSection;
        MeridianEastRoof.Crown = CrownSection;
    }
    auto& Cap = Breakables[RoofSection];
    Cap.Pieces.Add(Place(Accent, Roof + FVector(0, -Depth * .309, 12), {Width * .62, 10, 11}));
    Cap.Pieces.Add(Place(EFinish::Frame, Roof + FVector(0, 0, 84), {25, 25, 145}));
    Cap.Pieces.Add(Place(EFinish::Red, Roof + FVector(0, 0, 158), {22, 22, 16}));

    for (double Level = 320.0; Level < Shoulder - 48.0; Level += 425.0)
    {
        const int32 StoryIndex = FMath::Clamp(FMath::FloorToInt32(Level / BandHeight), 0, BandCount - 1);
        const int32 Solid = SolidBands[StoryIndex];
        const FMeridianGridBand* Grid = Solid == INDEX_NONE
            ? GridLot->Bands.FindByPredicate([StoryIndex](const FMeridianGridBand& Band) { return Band.Story == StoryIndex; })
            : nullptr;
        const auto AddStrip = [&](EFinish Finish, int32 Face, const FVector& At, const FVector& Size)
        {
            if (!Grid)
            {
                Breakables[Solid].Pieces.Add(Place(Finish, At, Size));
                return;
            }
            const int32 Across = Face < 2 ? 1 : 0;
            for (int32 Bay = 0; Bay < 3; ++Bay)
            {
                auto& Skin = Breakables[Grid->Panels[Face][Bay]];
                const double Start = FMath::Max(At[Across] - Size[Across] * .5, Skin.Bounds.Min[Across]);
                const double End = FMath::Min(At[Across] + Size[Across] * .5, Skin.Bounds.Max[Across]);
                if (End > Start)
                {
                    FVector PartAt = At;
                    FVector PartSize = Size;
                    PartAt[Across] = (Start + End) * .5;
                    PartSize[Across] = End - Start;
                    Skin.Pieces.Add(Place(Finish, PartAt, PartSize));
                }
            }
        };
        for (const double Side : {-1.0, 1.0})
        {
            const int32 XFace = Side < 0 ? 0 : 1;
            const int32 YFace = Side < 0 ? 2 : 3;
            AddStrip(EFinish::DarkGlass, XFace, Lot + FVector(Side * (Width * .5 + 1), 0, Level),
                {5, Depth * .86, 121});
            AddStrip(EFinish::DarkGlass, YFace, Lot + FVector(0, Side * (Depth * .5 + 1), Level),
                {Width * .86, 5, 121});
            for (int32 Bay = -2; Bay <= 2; ++Bay)
            {
                if (Random.FRand() > .61f)
                {
                    AddStrip(Accent, XFace, Lot + FVector(Side * (Width * .5 + 5), Bay * Depth * .151, Level + 22),
                        {4, Depth * .115, 19});
                }
                if (Random.FRand() > .69f)
                {
                    AddStrip(Accent, YFace, Lot + FVector(Bay * Width * .151, Side * (Depth * .5 + 5), Level - 19),
                        {Width * .115, 4, 19});
                }
            }
        }
    }
    if (GridLot)
    {
        if (GridLot->Slot == 0)
        {
            if (const auto* Upper = GridLot->Bands.FindByPredicate(
                [](const FMeridianGridBand& Band) { return Band.Story == 2; }))
            {
                const double CenterY = GridLot->Bounds.GetCenter().Y;
                AddMeridianGridLanding(0, TEXT("west"), {GridLot->Bounds.Min.X, CenterY, Upper->Floor},
                    {760, 520}, -1.0, Accent);
                AddMeridianGridLanding(0, TEXT("east"), {GridLot->Bounds.Max.X, CenterY, Upper->Floor},
                    {310, 520}, 1.0, Accent);
            }
        }
        UE_LOG(LogTemp, Display, TEXT("Neon Meridian East Grid lot=1,1,%d x=%.2f y=%.2f width=%.2f depth=%.2f band=%.2f skins=%d."),
            GridLot->Slot, Lot.X, Lot.Y, Width, Depth, BandHeight, GridLot->Bands.Num() * 12);
    }
}

void ARiverlightNeonBattleCity::BuildBreachableTower(const FVector& Lot, double Width,
    double Depth, double Height, EFinish Body, EFinish Accent)
{
    const EFinish Wall = CurtainWallFinish(Body);
    const int32 TowerIndex = TowerColumns.AddDefaulted();
    LandmarkColumns.Add(TowerIndex);
    auto& Tower = TowerColumns[TowerIndex];
    Tower.Center = Lot;
    Tower.Footprint = FMath::Min(Width, Depth);
    const int32 TowerStart = Breakables.Num();

    struct FTier
    {
        FVector Offset;
        double Width;
        double Depth;
        double Bottom;
        double Top;
    };
    const FTier Tiers[] = {
        {FVector::ZeroVector, Width, Depth, 0.0, Height * .51},
        {{-Width * .035, Depth * .035, 0}, Width * .81, Depth * .78, Height * .51, Height * .79},
        {{-Width * .08, Depth * .075, 0}, Width * .62, Depth * .57, Height * .79, Height}
    };
    constexpr double RibWidth = 58.0;
    constexpr double RingHeight = 26.0;
    constexpr int32 BaysPerFace = 3;
    const auto Corner = [](const FTier& Tier, double X, double Y)
    {
        return Tier.Offset + FVector(X * (Tier.Width * .5 - 29.0), Y * (Tier.Depth * .5 - 29.0), 0);
    };
    const auto PlaceRing = [&](const FTier& Tier, double Z, double Thickness,
        int32 FirstFace, int32 FrameSlot)
    {
        // Keep the existing WorldStatic ring geometry as a load-dependent assembly.
        const int32 FixedIndex = Breakables.AddDefaulted();
        auto& Fixed = Breakables[FixedIndex];
        Fixed.bTowerSection = true;
        Fixed.Accent = Accent;
        const auto PlaceAnchor = [&](const FVector& Center, const FVector& Size)
        {
            auto& Assembly = Breakables[FixedIndex];
            Assembly.Bounds += FBox(Center - Size * .5, Center + Size * .5);
            Assembly.Pieces.Add(Place(EFinish::Frame, Center, Size, true));
        };
        for (int32 Face = 0; Face < 4; ++Face)
        {
            const bool bXFace = Face < 2;
            const double Side = Face % 2 == 0 ? -1.0 : 1.0;
            const double Lip = FrameSlot == 1 ? 15.0 : 0.0;
            const double FaceNormal = Side * ((bXFace ? Tier.Width : Tier.Depth) * .5 - 19.0 + Lip);
            const double Length = bXFace ? Tier.Depth : Tier.Width - 76.0;
            const FVector Center = Lot + Tier.Offset + (bXFace
                ? FVector(FaceNormal, 0, Z) : FVector(0, FaceNormal, Z));
            const FVector Across = bXFace ? FVector::RightVector : FVector::ForwardVector;
            const auto Dimensions = [bXFace, Thickness](double WidthOfPiece)
            {
                return bXFace ? FVector(38, WidthOfPiece, Thickness) : FVector(WidthOfPiece, 38, Thickness);
            };
            if (FrameSlot == INDEX_NONE)
            {
                PlaceAnchor(Center, Dimensions(Length));
                continue;
            }
            const double CenterLength = Length * .42;
            const double AnchorLength = (Length - CenterLength) * .5;
            for (const double End : {-1.0, 1.0})
            {
                PlaceAnchor(Center + Across * (End * (CenterLength + AnchorLength) * .5), Dimensions(AnchorLength));
            }
            auto& FaceState = FacadeFaces[FirstFace + Face];
            FaceState.Frames[FrameSlot] = Breakables.Num();
            auto& Frame = AddBreakable(EFinish::Frame, Center, Dimensions(CenterLength), 0.f, true);
            Frame.Accent = Accent;
            const FVector TrimSize = bXFace ? FVector(5, CenterLength * .87, 7)
                : FVector(CenterLength * .87, 5, 7);
            Frame.Pieces.Add(Place(Accent, Center + FaceState.Outward * 21.0, TrimSize));
        }
    };

    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Tiers); ++Index)
    {
        const FTier& Tier = Tiers[Index];
        const int32 TierStart = Breakables.Num() - TowerStart;
        const int32 FirstFace = FacadeFaces.AddDefaulted(4);
        FacadeFaces[FirstFace].Outward = -FVector::ForwardVector;
        FacadeFaces[FirstFace + 1].Outward = FVector::ForwardVector;
        FacadeFaces[FirstFace + 2].Outward = -FVector::RightVector;
        FacadeFaces[FirstFace + 3].Outward = FVector::RightVector;
        const double TierHeight = Tier.Top - Tier.Bottom;
        for (const double X : {-1.0, 1.0})
        {
            for (const double Y : {-1.0, 1.0})
            {
                const FVector CornerBase = Corner(Tier, X, Y);
                if (Index > 0)
                {
                    const FVector LowerCorner = Corner(Tiers[Index - 1], X, Y);
                    const FVector Span = CornerBase - LowerCorner;
                    AddTowerSection(EFinish::Frame, Lot + LowerCorner + Span * .5 + FVector(0, 0, Tier.Bottom),
                        {FMath::Abs(Span.X) + RibWidth, FMath::Abs(Span.Y) + RibWidth, 37}, Accent, 78.f, true);
                }
            }
        }

        const int32 Rows = FMath::CeilToInt32(TierHeight / 690.0);
        const double Pitch = TierHeight / Rows;
        for (int32 Row = 0; Row < Rows; ++Row)
        {
            const double Bottom = Tier.Bottom + Row * Pitch;
            const int32 StoryIndex = Tower.Stories.Num();
            auto& Story = Tower.Stories.AddDefaulted_GetRef();
            Story.FirstSection = Row == 0 ? TierStart : Breakables.Num() - TowerStart;
            Story.Bottom = Bottom;
            Story.Top = Bottom + Pitch;
            const double Inset = Row > 0 || Index > 0 ? RingHeight : 0.0;
            if (Inset > 0)
            {
                PlaceRing(Tier, Bottom + RingHeight * .5, RingHeight, FirstFace, Row == 1 ? 0 : INDEX_NONE);
            }
            const double PanelHeight = Pitch - Inset;
            const double Z = Bottom + Inset + PanelHeight * .5;
            int32 PanelIds[4][BaysPerFace] = {};
            for (const bool bXFace : {false, true})
            {
                const double HalfNormal = (bXFace ? Tier.Width : Tier.Depth) * .5;
                const double Span = ((bXFace ? Tier.Depth : Tier.Width) - RibWidth * 2.0) / BaysPerFace;
                for (const double Side : {-1.0, 1.0})
                {
                    const double Normal = Side * (HalfNormal - 15.0);
                    const FVector Out = bXFace ? FVector(Side, 0, 0) : FVector(0, Side, 0);
                    for (int32 Bay = 0; Bay < BaysPerFace; ++Bay)
                    {
                        const double Along = (Bay - 1) * Span;
                        const FVector Center = Lot + Tier.Offset + (bXFace
                            ? FVector(Normal, Along, Z) : FVector(Along, Normal, Z));
                        const FVector Size = bXFace ? FVector(32, Span - 2, PanelHeight - 2)
                            : FVector(Span - 2, 32, PanelHeight - 2);
                        const int32 Face = (bXFace ? 0 : 2) + (Side > 0.0 ? 1 : 0);
                        PanelIds[Face][Bay] = Breakables.Num();
                        auto& Part = AddBreakable(Wall, Center, Size, 18.f);
                        Part.Body = Body;
                        Part.Accent = Accent;
                        Part.FacadeFace = FirstFace + Face;
                        ++FacadeFaces[Part.FacadeFace].Panels;
                        const FVector Window = bXFace ? FVector(5, Span - 28, PanelHeight * .27)
                            : FVector(Span - 28, 5, PanelHeight * .27);
                        Part.Pieces.Add(Place(EFinish::DarkGlass, Center + Out * 18 + FVector(0, 0, PanelHeight * .22), Window));
                        Part.Pieces.Add(Place(EFinish::DarkGlass, Center + Out * 18 - FVector(0, 0, PanelHeight * .17), Window));
                        Part.Pieces.Add(Place(Accent, Center + Out * 21 + FVector(0, 0, PanelHeight * .03),
                            bXFace ? FVector(4, Span - 34, 10) : FVector(Span - 34, 4, 10)));
                    }
                }
            }

            // A column segment belongs to one story and its two adjacent end bays.
            for (const int32 X : {-1, 1})
            {
                for (const int32 Y : {-1, 1})
                {
                    const FVector At = Lot + Corner(Tier, X, Y) + FVector(0, 0, Bottom + Pitch * .5);
                    const int32 Rib = AddTowerSection(EFinish::Frame, At, {RibWidth, RibWidth, Pitch},
                        Accent, 59.f, true);
                    Story.Pillars[(X > 0 ? 2 : 0) + (Y > 0 ? 1 : 0)] = Rib;
                    auto& Column = Breakables[Rib];
                    Column.TowerColumn = TowerIndex;
                    Column.TowerStory = StoryIndex;
                    Column.RequiredPanels[0] = PanelIds[X > 0 ? 1 : 0][Y > 0 ? BaysPerFace - 1 : 0];
                    Column.RequiredPanels[1] = PanelIds[Y > 0 ? 3 : 2][X > 0 ? BaysPerFace - 1 : 0];
                    if (Index == 0 && Row == 0 && X > 0 && Y < 0 && Lot.Equals(FVector(-1510, 4100, 0), .5))
                    {
                        LoadPathColumn = Rib;
                    }
                    const double TrimHeight = FMath::Max(8.0, Pitch - 18.0);
                    Column.Pieces.Add(Place(Accent, At + FVector(X * 31, Y * 7, 0), {5, 9, TrimHeight}));
                    Column.Pieces.Add(Place(Accent, At + FVector(X * 7, Y * 31, 0), {9, 5, TrimHeight}));
                }
            }
        }
        PlaceRing(Tier, Tier.Top - 62.0, 50.0, FirstFace, 1);
    }

    auto& CapStory = Tower.Stories.AddDefaulted_GetRef();
    CapStory.FirstSection = Breakables.Num() - TowerStart;
    CapStory.Bottom = Height;
    CapStory.Top = Height + 167.0;
    const FTier& Top = Tiers[UE_ARRAY_COUNT(Tiers) - 1];
    const FVector Roof = Lot + Top.Offset + FVector(0, 0, Height);
    const FVector2D DeckSize((Top.Width + 48) * .5, (Top.Depth + 48) * .5);
    for (const int32 X : {-1, 1})
    {
        for (const int32 Y : {-1, 1})
        {
            const FVector At = Roof + FVector(X * DeckSize.X * .5, Y * DeckSize.Y * .5, 0);
            const int32 Deck = AddTowerSection(EFinish::Roof, At, {DeckSize.X, DeckSize.Y, 32},
                Accent, 72.f, true);
            if (Y < 0)
            {
                Breakables[Deck].Pieces.Add(Place(Accent, Roof + FVector(X * DeckSize.X * .5,
                    -Top.Depth * .5 - 24, 11), {DeckSize.X - 7, 10, 12}));
            }
        }
    }
    const int32 Mast = AddTowerSection(EFinish::Frame, Roof + FVector(0, 0, 82), {22, 22, 140},
        Accent, 64.f, true);
    Breakables[Mast].Pieces.Add(Place(EFinish::Red, Roof + FVector(0, 0, 158), {20, 20, 18}));
    Tower.Sections.Reserve(Breakables.Num() - TowerStart);
    for (int32 Part = TowerStart; Part < Breakables.Num(); ++Part)
    {
        Tower.Sections.Add(Part);
    }
}

void ARiverlightNeonBattleCity::BuildTraffic()
{
    FRandomStream Random(6095318);
    const EFinish CarPaint[] = {EFinish::Slate, EFinish::Blue, EFinish::Plum, EFinish::Jade};
    const auto ParkCar = [&](const FVector& ParkedAt, bool bAlongX, double Facing)
    {
        const FVector Ahead = (bAlongX ? FVector::ForwardVector : FVector::RightVector) * Facing;
        const FVector Body = bAlongX ? FVector(428, 176, 78) : FVector(176, 428, 78);
        auto& Car = AddBreakable(CarPaint[Random.RandRange(0, 3)], ParkedAt + FVector(0, 0, 57), Body, 11.f);
        const FVector Canopy = bAlongX ? FVector(218, 148, 31) : FVector(148, 218, 31);
        const FVector LightBar = bAlongX ? FVector(8, 134, 12) : FVector(134, 8, 12);
        Car.Pieces.Add(Place(EFinish::DarkGlass, ParkedAt - Ahead * 28 + FVector(0, 0, 108), Canopy));
        Car.Pieces.Add(Place(EFinish::White, ParkedAt + Ahead * 215 + FVector(0, 0, 66), LightBar));
        Car.Pieces.Add(Place(EFinish::Red, ParkedAt - Ahead * 215 + FVector(0, 0, 67), LightBar));
    };

    for (int32 Street = -3; Street <= 3; ++Street)
    {
        const double Axis = Street * 5200.0 + 2600.0;
        for (int32 Block = -3; Block <= 3; ++Block)
        {
            const double Offset = Block * 5200.0 + 1210.0;
            if (FMath::Abs(Axis) + FMath::Abs(Offset) < 9000.0)
            {
                continue;
            }
            if ((Street + Block) % 3 == 0)
            {
                ParkCar({Axis + 378.0, Offset, 0.0}, false, 1.0);
            }
            if ((Street - Block) % 4 == 0)
            {
                ParkCar({Offset, Axis - 378.0, 0.0}, true, -1.0);
            }
            if ((Street + Block) % 2 == 0)
            {
                AddStreetLight({Axis - 585.0, Offset + 440.0, 0.0}, EFinish::White);
            }
        }
    }

    ParkCar({2720, 820, 0}, true, -1.0);
    ParkCar({-2710, -785, 0}, true, 1.0);
    ParkCar({815, -2760, 0}, false, 1.0);
    ParkCar({-830, 2760, 0}, false, -1.0);
    for (const double Side : {-1.0, 1.0})
    {
        AddStreetLight({Side * 2180.0, Side * 1580.0, 0}, EFinish::Aqua);
        AddStreetLight({Side * 1580.0, Side * -2180.0, 0}, EFinish::Violet);
    }
}

void ARiverlightNeonBattleCity::AddStreetLight(const FVector& Location, EFinish Accent)
{
    auto& Pole = AddBreakable(EFinish::Frame, Location + FVector(0, 0, 211), {29, 29, 422}, 8.f);
    Pole.Pieces.Add(Place(EFinish::Roof, Location + FVector(0, 40, 414), {27, 109, 22}));
    Pole.Pieces.Add(Place(Accent, Location + FVector(0, 80, 398), {21, 45, 13}));
    Pole.Pieces.Add(Place(Accent, Location + FVector(15, 0, 112), {4, 8, 130}));
}

void ARiverlightNeonBattleCity::BuildLighting()
{
    const auto AddDirectional = [&](const TCHAR* Name, const FRotator& Rotation,
        const FLinearColor& Color, float Intensity)
    {
        auto* Light = NewObject<UDirectionalLightComponent>(this, Name);
        AddInstanceComponent(Light);
        Light->SetupAttachment(CityRoot);
        Light->SetRelativeRotation(Rotation);
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetLightColor(Color);
        Light->SetIntensity(Intensity);
        Light->SetCastShadows(false);
        Light->RegisterComponent();
    };
    AddDirectional(TEXT("CityMoonKey"), FRotator(-56, -38, 0), FLinearColor(.59f, .78f, 1.0f), 3.7f);
    AddDirectional(TEXT("CityWarmBounce"), FRotator(-24, 148, 0), FLinearColor(1.0f, .48f, .71f), 1.45f);
    AddDirectional(TEXT("CitySteelFill"), FRotator(-11, 85, 0), FLinearColor(.19f, .71f, .80f), .54f);

    for (const FVector At : {FVector(-1670, -1460, 515), FVector(1670, 1460, 515),
        FVector(-1460, 1670, 515), FVector(1460, -1670, 515)})
    {
        auto* Light = NewObject<UPointLightComponent>(this);
        AddInstanceComponent(Light);
        Light->SetupAttachment(CityRoot);
        Light->SetRelativeLocation(At);
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetCastShadows(false);
        Light->SetLightColor(At.X > 0.0 ? FLinearColor(.14f, .77f, 1.0f) : FLinearColor(.91f, .22f, .68f));
        Light->SetIntensity(1750.f);
        Light->SetAttenuationRadius(2400.f);
        Light->RegisterComponent();
    }

    auto* World = GetWorld();
    if (auto* Haze = World->SpawnActor<AExponentialHeightFog>(GetActorLocation(), FRotator::ZeroRotator))
    {
        Haze->SetOwner(this);
        LightingActors.Add(Haze);
        auto* LightFog = Haze->GetComponent();
        LightFog->SetFogInscatteringColor(FLinearColor(.028f, .05f, .105f));
        LightFog->SetFogDensity(.016f);
        LightFog->SetFogHeightFalloff(.18f);
        LightFog->SetStartDistance(1220.f);
    }
    if (auto* Post = World->SpawnActor<APostProcessVolume>())
    {
        Post->SetOwner(this);
        LightingActors.Add(Post);
        Post->bUnbound = true;
        Post->Settings.bOverride_AutoExposureMinBrightness = true;
        Post->Settings.bOverride_AutoExposureMaxBrightness = true;
        Post->Settings.AutoExposureMinBrightness = .12f;
        Post->Settings.AutoExposureMaxBrightness = .12f;
        Post->Settings.bOverride_BloomIntensity = true;
        Post->Settings.BloomIntensity = .37f;
        Post->Settings.bOverride_VignetteIntensity = true;
        Post->Settings.VignetteIntensity = .19f;
    }
}

bool ARiverlightNeonBattleCity::CanBreakPart(int32 Index, float Strength) const
{
    const auto& Part = Breakables[Index];
    if (Part.bBroken || Strength < Part.Resistance || Index == MeridianEastRoof.Cap || Index == MeridianEastRoof.Crown)
    {
        return false;
    }
    if (!Part.bFailureFrame)
    {
        return true;
    }
    const auto IsClosed = [this](int32 Panel) { return Panel != INDEX_NONE && !Breakables[Panel].bBroken; };
    return Part.bTowerSection && Strength >= 74.f
        && !IsClosed(Part.RequiredPanels[0]) && !IsClosed(Part.RequiredPanels[1]);
}

void ARiverlightNeonBattleCity::StartDebrisCleanup()
{
    if (!GetWorldTimerManager().IsTimerActive(CleanupTimer))
    {
        GetWorldTimerManager().SetTimer(CleanupTimer, this, &ThisClass::AgeDebris, .10f, true);
    }
}

const UCapsuleComponent* ARiverlightNeonBattleCity::GetDesktopProbeCapsule() const
{
    const UWorld* World = GetWorld();
    const auto* Controller = World && World->GetNetMode() == NM_Standalone ? World->GetFirstPlayerController() : nullptr;
    const auto* Character = Controller && Controller->IsLocalController() ? Cast<ACharacter>(Controller->GetPawn()) : nullptr;
    return Character ? Character->GetCapsuleComponent() : nullptr;
}

void ARiverlightNeonBattleCity::ReportMeridianGridCollision(const UCapsuleComponent& Capsule, const TCHAR* Phase, int32 Slot) const
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NeonGridFacadeCapsule), false, Capsule.GetOwner());
    FCollisionResponseParams Responses;
    Capsule.InitSweepCollisionParams(Query, Responses);
    const FCollisionShape Shape = Capsule.GetCollisionShape();
    const auto Sweep = [&](FHitResult& Hit, const FVector& LocalStart, const FVector& LocalEnd)
    {
        return GetWorld()->SweepSingleByChannel(Hit, GetActorTransform().TransformPosition(LocalStart),
            GetActorTransform().TransformPosition(LocalEnd), Capsule.GetComponentQuat(),
            Capsule.GetCollisionObjectType(), Shape, Query, Responses);
    };
    for (const FMeridianGridLot& Grid : MeridianGridLots)
    {
        if (Slot != INDEX_NONE && Grid.Slot != Slot)
        {
            continue;
        }
        for (const FMeridianGridBand& Band : Grid.Bands)
        {
            uint32 Expected = 0;
            uint32 Matched = 0;
            uint32 Other = 0;
            const double FloorCapsuleZ = Band.Floor + Shape.GetCapsuleHalfHeight() + 8.0;
            const auto SweepAcross = [&](FHitResult& Hit, FVector Start, FVector End)
            {
                // A neighboring platform can stand slightly above the floor inside the opening.
                double Floor = Band.Floor;
                for (const auto& Landing : MeridianGridLandings)
                {
                    const auto& Deck = Breakables[Landing.Deck];
                    const double Top = Deck.Bounds.Max.Z;
                    if (!Deck.bBroken && Top > Floor && Top <= Band.Floor + Shape.GetCapsuleRadius())
                    {
                        const FBox Footprint = Deck.Bounds.ExpandBy(Shape.GetCapsuleRadius());
                        if (Footprint.IsInsideOrOnXY(Start) || Footprint.IsInsideOrOnXY(End))
                        {
                            Floor = Top;
                        }
                    }
                }
                Start.Z = End.Z = FloorCapsuleZ + Floor - Band.Floor;
                return Sweep(Hit, Start, End);
            };
            for (int32 Face = 0; Face < 4; ++Face)
            {
                const bool bXFace = Face < 2;
                const double Side = Face % 2 == 0 ? -1.0 : 1.0;
                const FVector Out = bXFace ? FVector(Side, 0, 0) : FVector(0, Side, 0);
                for (int32 Bay = 0; Bay < 3; ++Bay)
                {
                    const int32 PartIndex = Band.Panels[Face][Bay];
                    const auto& Skin = Breakables[PartIndex];
                    const uint32 Bit = 1u << (Face * 3 + Bay);
                    Expected |= Skin.bBroken ? 0u : Bit;
                    const FVector Center = Skin.Bounds.GetCenter();
                    FHitResult Hit;
                    if (SweepAcross(Hit, Center + Out * 143.0, Center - Out * 115.0))
                    {
                        if (Hit.IsValidBlockingHit() && FindBreakableIndex(Hit.GetComponent(), Hit.Item) == PartIndex)
                        {
                            Matched |= Bit;
                        }
                        else
                        {
                            Other |= Bit;
                        }
                    }
                }
            }

            FVector Center = Grid.Bounds.GetCenter();
            Center.Z = FloorCapsuleZ;
            FHitResult Through, Landing;
            const bool bCrossBlocked = SweepAcross(Through, FVector(Grid.Bounds.Min.X - 143.0, Center.Y, 0),
                FVector(Grid.Bounds.Max.X + 143.0, Center.Y, 0));
            const bool bHasFloor = Sweep(Landing, Center + FVector(0, 0, 34), Center - FVector(0, 0, 31))
                && Landing.IsValidBlockingHit() && Landing.ImpactNormal.Z > .85;
            UE_LOG(LogTemp, Display,
                TEXT("Neon Meridian East Grid capsule phase=%s story=%d expected=%03x matched=%03x other=%03x through_clear=%d floor=%d crossing_item=%d lot=1,1,%d."),
                Phase, Band.Story, Expected, Matched, Other, !bCrossBlocked, bHasFloor, Through.Item, Grid.Slot);
            if (Grid.Slot == 2 && Band.Story == 2)
            {
                const double BayY = Breakables[Band.Panels[0][0]].Bounds.GetCenter().Y;
                const FVector Reception(Grid.Bounds.Min.X - 143.0, BayY, FloorCapsuleZ);
                const FVector Exit(Grid.Bounds.Max.X + 143.0, BayY, FloorCapsuleZ);
                const auto HasLanding = [&](const FVector& At)
                {
                    FHitResult Support;
                    return Sweep(Support, At + FVector(0, 0, 34), At - FVector(0, 0, 31))
                        && Support.ImpactNormal.Z > .85 && IsIntactMeridianGridLanding(Support);
                };
                FHitResult Crossing;
                const bool bBlocked = SweepAcross(Crossing, Reception, Exit);
                UE_LOG(LogTemp, Display, TEXT("Neon Meridian East Grid exit capsule phase=%s lot=1,1,2 story=2 bay=0 through_clear=%d entry_floor=%d exit_floor=%d crossing_item=%d."),
                    Phase, !bBlocked, HasLanding(Reception), HasLanding(Exit), Crossing.Item);
            }
        }
    }
}

void ARiverlightNeonBattleCity::ReportCanopySupportCollision(const UCapsuleComponent& Capsule,
    const TCHAR* Phase, int32 ActiveDrops) const
{
    if (ExchangeCanopyFrames.IsEmpty())
    {
        return;
    }

    FCollisionQueryParams Query(SCENE_QUERY_STAT(NeonCanopySupportCapsule), false, Capsule.GetOwner());
    FCollisionResponseParams Responses;
    Capsule.InitSweepCollisionParams(Query, Responses);
    const FCollisionShape Shape = Capsule.GetCollisionShape();
    const auto Probe = [&](int32 PartIndex, bool bTruss, uint32 Bit, uint32& Matched, uint32& Other)
    {
        const auto& Part = Breakables[PartIndex];
        int32 BlocksToSkip = bTruss ? 0 : 1; // Use the transverse beam or the post shaft above its footing.
        for (const FCityPiece& Piece : Part.Pieces)
        {
            if (!Piece.bBlocks || BlocksToSkip-- > 0)
            {
                continue;
            }
            const FVector Center = Piece.Transform.GetLocation()
                + (bTruss ? FVector(0, 120, -44) : FVector(0, 0, -48));
            FHitResult Hit;
            if (GetWorld()->SweepSingleByChannel(Hit,
                GetActorTransform().TransformPosition(Center - FVector(90, 0, 0)),
                GetActorTransform().TransformPosition(Center + FVector(90, 0, 0)),
                Capsule.GetComponentQuat(), Capsule.GetCollisionObjectType(), Shape, Query, Responses))
            {
                if (Hit.IsValidBlockingHit() && FindBreakableIndex(Hit.GetComponent(), Hit.Item) == PartIndex)
                {
                    Matched |= Bit;
                }
                else
                {
                    Other |= Bit;
                }
            }
            break;
        }
    };
    uint32 Posts = 0, PostHits = 0, PostOther = 0;
    uint32 Trusses = 0, TrussHits = 0, TrussOther = 0;
    for (int32 FrameIndex = 0; FrameIndex < ExchangeCanopyFrames.Num(); ++FrameIndex)
    {
        const auto& Frame = ExchangeCanopyFrames[FrameIndex];
        const uint32 South = 1u << (FrameIndex * 2);
        const uint32 North = South << 1;
        const uint32 Beam = 1u << FrameIndex;
        Posts |= Breakables[Frame.Posts.X].bBroken ? 0u : South;
        Posts |= Breakables[Frame.Posts.Y].bBroken ? 0u : North;
        Trusses |= Breakables[Frame.Truss].bBroken ? 0u : Beam;
        Probe(Frame.Posts.X, false, South, PostHits, PostOther);
        Probe(Frame.Posts.Y, false, North, PostHits, PostOther);
        Probe(Frame.Truss, true, Beam, TrussHits, TrussOther);
    }
    uint32 Roof = 0;
    bool bRidgeLight = false;
    for (int32 Bay = 0; Bay < ExchangeCanopyRoof.Num(); ++Bay)
    {
        const auto& Part = Breakables[ExchangeCanopyRoof[Bay]];
        Roof |= Part.bBroken ? 0u : 1u << Bay;
        bRidgeLight |= Part.FixtureLight && Part.FixtureLight->IsVisible();
    }
    UE_LOG(LogTemp, Display, TEXT("Neon Exchange canopy supports phase=%s posts=%02x post_hits=%02x post_other=%02x trusses=%x truss_hits=%x truss_other=%x roof=%03x ridge_light=%d active_drops=%d."),
        Phase, Posts, PostHits, PostOther, Trusses, TrussHits, TrussOther, Roof, bRidgeLight, ActiveDrops);
}

void ARiverlightNeonBattleCity::ReportCanopyCapsuleCollision(const UCapsuleComponent& Capsule,
    const TCHAR* Phase, const FHitResult* Contact) const
{
    const int32 ContactBay = Contact
        ? ExchangeCanopyRoof.Find(FindBreakableIndex(Contact->GetComponent(), Contact->Item)) : INDEX_NONE;
    if (ExchangeCanopyRoof.IsEmpty() || (Contact && ContactBay == INDEX_NONE))
    {
        return;
    }
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NeonExchangeCanopyCapsule), false, Capsule.GetOwner());
    FCollisionResponseParams Responses;
    Capsule.InitSweepCollisionParams(Query, Responses);
    const FCollisionShape Shape = Capsule.GetCollisionShape();
    uint32 Expected = 0;
    uint32 Blocked = 0;
    uint32 Other = 0;
    for (int32 Bay = 0; Bay < ExchangeCanopyRoof.Num(); ++Bay)
    {
        const int32 BreakableIndex = ExchangeCanopyRoof[Bay];
        const FBreakable& Part = Breakables[BreakableIndex];
        const FCityPiece* Course = nullptr;
        int32 CoursesSeen = 0;
        for (const FCityPiece& Piece : Part.Pieces)
        {
            if (Piece.bBlocks)
            {
                Course = &Piece;
                if (++CoursesSeen == 3) { break; }
            }
        }
        if (!Course)
        {
            continue;
        }
        FVector LocalTop = Course->Transform.GetLocation() + FVector(0, 0, Course->Transform.GetScale3D().Z * 50.0);
        if (Bay == 6)
        {
            // The midpoint of the west ridge sits on the surviving truss mast.
            LocalTop.X -= 62.0;
        }
        const FVector Surface = GetActorTransform().TransformPosition(LocalTop);
        const FVector Above = Surface + FVector(0, 0, Shape.GetCapsuleHalfHeight());
        constexpr double SweepPadding = 26.0;
        FHitResult Hit;
        const bool bHit = GetWorld()->SweepSingleByChannel(Hit, Above + FVector(0, 0, SweepPadding),
            Above - FVector(0, 0, SweepPadding), Capsule.GetComponentQuat(), Capsule.GetCollisionObjectType(),
            Shape, Query, Responses);
        const uint32 Bit = 1u << Bay;
        Expected |= Part.bBroken ? 0u : Bit;
        if (bHit && Hit.IsValidBlockingHit() && Hit.GetActor() == this
            && FindBreakableIndex(Hit.GetComponent(), Hit.Item) == BreakableIndex)
        {
            Blocked |= Bit;
        }
        else if (bHit)
        {
            Other |= Bit;
        }
    }
    UE_LOG(LogTemp, Display,
        TEXT("Neon canopy capsule phase=%s contact_bay=%d contact_item=%d expected=%03x blocked=%03x other=%03x."),
        Phase, ContactBay, Contact ? Contact->Item : INDEX_NONE, Expected, Blocked, Other);
}

bool ARiverlightNeonBattleCity::BreakContact(const FHitResult& Hit, const FVector& Direction, float Strength,
    FBox* RemovedBounds)
{
    if (!bBuilt || !HasAuthority() || Hit.bStartPenetrating || Hit.GetActor() != this
        || !FMath::IsFinite(Strength) || Strength < 8.f || IsSpectrumSanctuary(Hit.ImpactPoint))
    {
        return false;
    }
    const int32 Index = FindBreakableIndex(Hit.GetComponent(), Hit.Item);
    if (!Breakables.IsValidIndex(Index) || !CanBreakPart(Index, Strength))
    {
        return false;
    }
    if (RemovedBounds)
    {
        // A street fixture can own many pieces. Record the struck collider before its instance is hidden.
        *RemovedBounds = Hit.GetComponent()->Bounds.GetBox();
        if (const auto* Batch = Cast<UInstancedStaticMeshComponent>(Hit.GetComponent()); Batch && Batch->GetStaticMesh())
        {
            FTransform Instance;
            *RemovedBounds = Batch->GetInstanceTransform(Hit.Item, Instance, true)
                ? Batch->GetStaticMesh()->GetBoundingBox().TransformBy(Instance) : FBox(ForceInit);
        }
    }
    BreakPart(Index, Hit.ImpactPoint, Direction, Strength, Strength >= PoweredFacadeStrength);
    StartDebrisCleanup();
    return true;
}

bool ARiverlightNeonBattleCity::BreakAlong(const FVector& Start, const FVector& End, float Strength)
{
    if (!bBuilt || !HasAuthority() || !FMath::IsFinite(Strength) || Strength < 8.f
        || Start.ContainsNaN() || End.ContainsNaN() || Start.Equals(End, 1.0))
    {
        return false;
    }

    const FTransform& Transform = GetActorTransform();
    const FVector Origin = Transform.InverseTransformPosition(Start);
    const FVector Delta = Transform.InverseTransformVector(End - Start).GetClampedToMaxSize(MaxImpactLength);
    const double Radius = FMath::Lerp(8.0, 28.0, FMath::Clamp((static_cast<double>(Strength) - 18.0) / 82.0, 0.0, 1.0));
    const FVector LocalEnd = Origin + Delta;
    if (CrossesSpectrumSanctuary(Start, Transform.TransformPosition(LocalEnd), Radius))
    {
        return false;
    }
    const FVector Padding(Radius);
    const FBox CityBounds(FVector(-20400, -20400, -300), FVector(20400, 20400, 13600));
    const FBox SweepBounds(Origin.ComponentMin(LocalEnd) - Padding, Origin.ComponentMax(LocalEnd) + Padding);
    if (!CityBounds.Intersect(SweepBounds))
    {
        return false;
    }
    const FIntVector Min = DamageCell(SweepBounds.Min.ComponentMax(CityBounds.Min));
    const FIntVector Max = DamageCell(SweepBounds.Max.ComponentMin(CityBounds.Max));

    struct FCandidate
    {
        int32 Index;
        double Entry;
    };
    TArray<FCandidate, TInlineAllocator<48>> Hits;
    TArray<int32, TInlineAllocator<80>> Seen;
    for (int32 X = Min.X; X <= Max.X; ++X)
    {
        for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
        {
            for (int32 Z = Min.Z; Z <= Max.Z; ++Z)
            {
                const auto* Bucket = DamageCells.Find({X, Y, Z});
                if (!Bucket)
                {
                    continue;
                }
                for (const int32 Index : *Bucket)
                {
                    const auto& Part = Breakables[Index];
                    if (Part.bBroken || Seen.Contains(Index))
                    {
                        continue;
                    }
                    Seen.Add(Index);
                    double Entry;
                    const double ContactRadius = Part.bFailureFrame ? 0.0 : Radius;
                    if (!EntryFraction(Origin, Delta, Part.Bounds.ExpandBy(ContactRadius), Entry))
                    {
                        continue;
                    }
                    if (Part.bArchitecturalTrim)
                    {
                        const FTransform& Pose = Part.Collision->GetRelativeTransform();
                        const FVector HalfSize = Part.Collision->GetUnscaledBoxExtent() + FVector(ContactRadius);
                        if (!EntryFraction(Pose.InverseTransformPositionNoScale(Origin),
                            Pose.InverseTransformVectorNoScale(Delta), FBox(-HalfSize, HalfSize), Entry))
                        {
                            continue;
                        }
                    }
                    else if (Part.bStreetFixture && !FindFixtureEntry(Part, Origin, Delta, ContactRadius, Entry))
                    {
                        continue;
                    }
                    Hits.Add({Index, Entry});
                }
            }
        }
    }
    if (Hits.IsEmpty())
    {
        return false;
    }
    Hits.Sort([](const FCandidate& A, const FCandidate& B)
    {
        return A.Entry == B.Entry ? A.Index < B.Index : A.Entry < B.Entry;
    });

    const FVector ImpactVector = Transform.TransformVector(Delta);
    FHitResult Structure;
    const bool bStoppedByStructure = GetWorld()->LineTraceSingleByObjectType(Structure, Start,
        Start + ImpactVector, FCollisionObjectQueryParams(ECC_WorldStatic),
        FCollisionQueryParams(SCENE_QUERY_STAT(NeonCityImpact), false));
    const double Limit = bStoppedByStructure ? Structure.Time : 1.0;
    const int32 Budget = Strength >= 80.f ? 6 : Strength >= 60.f ? 4 : 1;
    float Energy = FMath::Min(Strength, 100.f);
    int32 Broken = 0;
    for (const auto& Hit : Hits)
    {
        const auto& Part = Breakables[Hit.Index];
        if (Part.bBroken)
        {
            continue;
        }
        if (Hit.Entry > Limit || Broken >= Budget || Energy < Part.Resistance || !CanBreakPart(Hit.Index, Strength))
        {
            break;
        }
        const FVector LocalImpact = Part.Bounds.GetClosestPointTo(Origin + Delta * Hit.Entry);
        BreakPart(Hit.Index, Transform.TransformPosition(LocalImpact),
            ImpactVector.GetSafeNormal(), Energy, Strength >= PoweredFacadeStrength);
        Energy -= Part.Resistance * .68f;
        ++Broken;
    }
    if (Broken > 0)
    {
        StartDebrisCleanup();
    }
    return Broken > 0;
}

void ARiverlightNeonBattleCity::HideBrokenPart(FBreakable& Part, FChangedCityBatches& ChangedBatches)
{
    Part.bBroken = true;
    if (Part.Collision)
    {
        Part.Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }
    if (Part.FixtureLight)
    {
        Part.FixtureLight->SetVisibility(false);
    }
    ++BrokenCount;
    BrokenFrameCount += Part.bFailureFrame ? 1 : 0;
    BrokenSupportCount += Part.bFailureFrame && Part.bTowerSection;
    for (const auto& Piece : Part.Pieces)
    {
        FTransform Hidden = Piece.Transform;
        // Zero scale removes the Chaos body without changing the instance ID.
        Hidden.SetScale3D((Part.bTowerSection || Piece.bBlocks || Piece.bBlocksCamera) ? FVector::ZeroVector : FVector(.0001));
        Piece.Batch->UpdateInstanceTransform(Piece.Index, Hidden, false, false, true);
        ChangedBatches.AddUnique(Piece.Batch);
    }
}

void ARiverlightNeonBattleCity::BreakPart(int32 Index, const FVector& Impact,
    const FVector& Direction, float Strength, bool bPowered)
{
    auto& Part = Breakables[Index];
    if (Part.bBroken)
    {
        return;
    }
    FChangedCityBatches ChangedBatches;
    HideBrokenPart(Part, ChangedBatches);
    if (Part.ExchangeGardenBed != INDEX_NONE)
    {
        UE_LOG(LogTemp, Display, TEXT("Neon Exchange garden bed broke. Bed=%d Pieces=%d Strength=%.1f."),
            Part.ExchangeGardenBed, Part.Pieces.Num(), Strength);
    }
    QueueTowerSupportFailure(Index, Direction);
    if (Breakables.IsValidIndex(LoadPathColumn))
    {
        const auto& Column = Breakables[LoadPathColumn];
        if (Index == LoadPathColumn || Index == Column.RequiredPanels[0] || Index == Column.RequiredPanels[1])
        {
            RefreshLoadPathExhibit();
        }
    }
    for (auto* Batch : ChangedBatches)
    {
        Batch->MarkRenderStateDirty();
    }

    const FSpanLanding* Pylon = nullptr;
    for (const FSpanLanding& Landing : SpanLandings)
    {
        if (Index == Landing.Legs.X || Index == Landing.Legs.Y)
        {
            Pylon = &Landing;
            break;
        }
    }
    const bool bLocalImpact = Part.bTowerSection || Pylon || Part.bArchitecturalTrim || Part.bStreetFixture;
    const FVector Center = bLocalImpact ? Impact : GetActorTransform().TransformPosition(Part.Bounds.GetCenter());
    const FVector Size = bLocalImpact ? Part.Bounds.GetSize().ComponentMin(FVector(475.0, 475.0, 420.0)) : Part.Bounds.GetSize();
    const FIntPoint* SpanRails = SpanRailsByDeck.Find(Index);
    const bool bHeavyChunks = bPowered || Part.bFailureFrame;
    const bool bGridSkin = Part.MeridianGridSlot != INDEX_NONE;
    const bool bStructure = Pylon || SpanRails || Part.bFailureFrame || (Part.bTowerSection && !bGridSkin)
        || (Part.bArchitecturalTrim && !Part.bStreetFixture);
    if (bStructure || bGridSkin || Part.bStreetFixture || (bPowered && Part.FacadeFace != INDEX_NONE))
    {
        OnFacadeBroken.Broadcast(Center, Direction, bStructure);
    }
    const int32 ChunkCount = bHeavyChunks && !Part.bFailureFrame ? 5 : 3;
    for (int32 Chip = 0; Chip < ChunkCount; ++Chip)
    {
        const EFinish Finish = Chip % 3 == 2 ? Part.Accent : Part.Body;
        EmitDebris(Center, Size, Direction, Finish, Index * 11 + Chip, Strength, bHeavyChunks && Chip == 0);
    }
    if (Part.bFailureFrame && Part.bTowerSection)
    {
        const FVector Across = FVector::CrossProduct(FVector::UpVector, Direction).GetSafeNormal();
        const double Now = GetWorld()->GetTimeSeconds();
        for (int32 Fragment = 0; Fragment < 4 && Cascades.Num() < MaxCascades; ++Fragment)
        {
            const double Side = (Fragment % 2 == 0 ? 1.0 : -1.0) * (18.0 + Fragment * 11.0);
            const FVector At = Center + Across * Side + Direction * 35.0 - FVector(0, 0, Fragment * 28.0);
            Cascades.Add({At, FVector(44.0, 61.0, 71.0), Direction, Part.Accent,
                Now + .09 + Fragment * .10, Index * 11 + 7 + Fragment});
        }
    }
    if (bPowered && Part.FacadeFace != INDEX_NONE)
    {
        RecordFacadeFailure(Part.FacadeFace);
    }
    if (SpanRails)
    {
        // Rails belong to the damaged deck alone. Adjacent bays and their collision remain independent.
        for (const int32 Rail : {SpanRails->X, SpanRails->Y})
        {
            const FVector RailCenter = GetActorTransform().TransformPosition(Breakables[Rail].Bounds.GetCenter());
            BreakPart(Rail, RailCenter, FVector::DownVector, Strength * .65f, false);
        }
    }
    if (Pylon)
    {
        const double Now = GetWorld()->GetTimeSeconds();
        const FVector Axis = Part.Bounds.GetCenter();
        for (int32 Layer = 0; Layer < 3 && Cascades.Num() < MaxCascades; ++Layer)
        {
            const double Height = FMath::Lerp(Part.Bounds.Min.Z, Part.Bounds.Max.Z, .28 + .28 * Layer);
            const FVector At = GetActorTransform().TransformPosition(FVector(Axis.X, Axis.Y, Height));
            Cascades.Add({At, FVector(126, 122, 270), Direction, Layer == 2 ? Part.Accent : Part.Body,
                Now + .12 + Layer * .11, Index * 11 + 7 + Layer});
        }
    }
    if (bGridSkin)
    {
        UE_LOG(LogTemp, Display, TEXT("Neon Meridian East Grid skin broke story=%d face=%d bay=%d strength=%.1f parts=%d lot=1,1,%d."),
            Part.MeridianGridStory, Part.MeridianGridFace, Part.MeridianGridBay, Strength, Part.Pieces.Num(), Part.MeridianGridSlot);
        if (const UCapsuleComponent* Capsule = GetDesktopProbeCapsule())
        {
            ReportMeridianGridCollision(*Capsule, TEXT("skin_break"), Part.MeridianGridSlot);
        }
    }
    if (Part.bStreetFixture)
    {
        HandleExchangeFixtureSupportLoss(Index, Direction);
    }
    HandleMeridianGridSupportLoss(Index, Direction);
    HandleMeridianEastRoofSupportLoss(Index, Direction);
    if (Pylon && Breakables[Pylon->Legs.X].bBroken && Breakables[Pylon->Legs.Y].bBroken)
    {
        // Release only the unsupported landing and the overlapping end bay. The end bay releases its own rails.
        for (const int32 Released : {Pylon->Slabs.X, Pylon->Slabs.Y, Pylon->EndDeck})
        {
            const FVector ReleaseCenter = GetActorTransform().TransformPosition(Breakables[Released].Bounds.GetCenter());
            BreakPart(Released, ReleaseCenter, FVector::DownVector, Strength, true);
        }
    }
}

void ARiverlightNeonBattleCity::RecordFacadeFailure(int32 FacadeIndex)
{
    auto& Face = FacadeFaces[FacadeIndex];
    ++Face.PoweredBreaks;
    const int32 Thresholds[] = {FMath::Max(3, (Face.Panels + 3) / 4), FMath::Max(5, (Face.Panels + 1) / 2)};
    for (int32 Stage = 0; Stage < UE_ARRAY_COUNT(Thresholds); ++Stage)
    {
        const int32 FrameIndex = Face.Frames[Stage];
        if (Face.PoweredBreaks < Thresholds[Stage] || FrameIndex == INDEX_NONE ||
            Breakables[FrameIndex].bBroken)
        {
            continue;
        }
        const auto& Frame = Breakables[FrameIndex];
        const FVector Center = GetActorTransform().TransformPosition(Frame.Bounds.GetCenter());
        const FVector Out = GetActorTransform().TransformVectorNoScale(Face.Outward);
        const FVector Across = FVector::CrossProduct(FVector::UpVector, Out);
        BreakPart(FrameIndex, Center, Out, 80.f, false);

        const double Now = GetWorld()->GetTimeSeconds();
        for (int32 Step = 1; Step <= 3 && Cascades.Num() < MaxCascades; ++Step)
        {
            const FVector Drift = Across * (Step % 2 ? 73.0 : -52.0) + Out * (22.0 + Step * 15.0)
                - FVector::UpVector * (54.0 + Step * 94.0);
            Cascades.Add({Center + Drift, FVector(90, 90, 138), Out, Frame.Accent,
                Now + Step * .15, FrameIndex * 11 + 5 + Step});
        }
        UE_LOG(LogTemp, Display, TEXT("Neon Siege facade frame failed. Face=%d Stage=%d PoweredPanels=%d TotalFrameBreaks=%d"),
            FacadeIndex, Stage + 1, Face.PoweredBreaks, BrokenFrameCount);
    }
}

void ARiverlightNeonBattleCity::EmitDebris(const FVector& Center, const FVector& Size,
    const FVector& Direction, EFinish Finish, int32 Seed, float Strength, bool bLarge)
{
    FDebris* Item = Debris.FindByPredicate([](const FDebris& Candidate) { return Candidate.Expires == 0.0; });
    if (!Item && Debris.Num() < MaxDebrisPieces)
    {
        Item = &Debris.AddDefaulted_GetRef();
        auto* Mesh = NewObject<UStaticMeshComponent>(this);
        AddInstanceComponent(Mesh);
        Mesh->SetMobility(EComponentMobility::Movable);
        Mesh->SetStaticMesh(Cube);
        Mesh->SetCollisionObjectType(ECC_PhysicsBody);
        Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
        Mesh->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
        Mesh->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetCastShadow(false);
        Mesh->SetLinearDamping(.42f);
        Mesh->SetAngularDamping(.86f);
        Mesh->RegisterComponent();
        Item->Mesh = Mesh;
    }
    if (!Item)
    {
        Item = &Debris[DebrisCursor++ % MaxDebrisPieces];
        HideDebris(*Item);
    }

    FRandomStream Random(88783 + Seed * 1297);
    const FVector Offset(Random.FRandRange(-.28f, .28f), Random.FRandRange(-.28f, .28f),
        Random.FRandRange(-.19f, .28f));
    const double Scale = bLarge ? .57 : .23;
    const double HorizontalCap = bLarge ? 235.0 : 91.0;
    const double VerticalCap = bLarge ? 216.0 : 101.0;
    const FVector ChunkSize(FMath::Clamp(Size.X * Scale, 11.0, HorizontalCap),
        FMath::Clamp(Size.Y * Scale, 11.0, HorizontalCap), FMath::Clamp(Size.Z * Scale, 12.0, VerticalCap));
    auto& Mesh = *Item->Mesh;
    Mesh.SetMaterial(0, Finishes[static_cast<int32>(Finish)]);
    Mesh.SetWorldTransform(FTransform(FRotator(Random.FRandRange(-25.f, 25.f),
        Random.FRandRange(-50.f, 50.f), Random.FRandRange(-15.f, 15.f)),
        Center + Offset * Size + Direction * 42.0, ChunkSize * .01), false, nullptr, ETeleportType::TeleportPhysics);
    Mesh.SetHiddenInGame(false);
    Mesh.SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Mesh.SetSimulatePhysics(true);
    Mesh.SetPhysicsLinearVelocity(Direction * (260.0 + Strength * 5.0)
        + FVector(Random.FRandRange(-185.f, 185.f), Random.FRandRange(-185.f, 185.f), Random.FRandRange(130.f, 360.f)));
    Mesh.SetPhysicsAngularVelocityInDegrees(
        FVector(Random.FRandRange(-240.f, 240.f), Random.FRandRange(-190.f, 190.f), Random.FRandRange(-220.f, 220.f)));
    Item->Expires = GetWorld()->GetTimeSeconds() + DebrisLife + (bLarge ? .6 : 0.0);
}

void ARiverlightNeonBattleCity::HideDebris(FDebris& Item)
{
    if (Item.Expires != 0.0)
    {
        Item.Mesh->SetSimulatePhysics(false);
        Item.Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Item.Mesh->SetHiddenInGame(true);
        Item.Expires = 0.0;
    }
}

void ARiverlightNeonBattleCity::AgeDebris()
{
    ReleaseUnsupportedTowers();
    const double Now = GetWorld()->GetTimeSeconds();
    for (int32 Index = Cascades.Num() - 1; Index >= 0; --Index)
    {
        const auto& Pulse = Cascades[Index];
        if (Pulse.DueAt <= Now)
        {
            EmitDebris(Pulse.Center, Pulse.Size, Pulse.Direction, Pulse.Accent, Pulse.Seed, 65.f);
            Cascades.RemoveAtSwap(Index, 1, EAllowShrinking::No);
        }
    }
    bool bRemaining = !Cascades.IsEmpty() || !TowerCollapseQueue.IsEmpty();
    for (auto& Item : Debris)
    {
        if (Item.Expires <= Now)
        {
            HideDebris(Item);
        }
        bRemaining |= Item.Expires != 0.0;
    }
    if (!bRemaining)
    {
        GetWorldTimerManager().ClearTimer(CleanupTimer);
    }
}

void ARiverlightNeonBattleCity::ResetDamage()
{
    const int32 DropsBeforeReset = FallingTowerSections.Num();
    ClearTowerDrops();
    TArray<UInstancedStaticMeshComponent*, TInlineAllocator<24>> ChangedBatches;
    int32 RestoredGardenBeds = 0;
    for (auto& Part : Breakables)
    {
        if (!Part.bBroken)
        {
            continue;
        }
        Part.bBroken = false;
        RestoredGardenBeds += Part.ExchangeGardenBed != INDEX_NONE;
        for (const auto& Piece : Part.Pieces)
        {
            Piece.Batch->UpdateInstanceTransform(Piece.Index, Piece.Transform, false, false, true);
            ChangedBatches.AddUnique(Piece.Batch);
        }
        if (Part.FixtureLight)
        {
            Part.FixtureLight->SetVisibility(true);
        }
        if (Part.Collision && Part.ExchangeGardenBed == INDEX_NONE)
        {
            Part.Collision->SetCollisionEnabled(Part.bArchitecturalTrim
                ? ECollisionEnabled::QueryOnly : ECollisionEnabled::QueryAndPhysics);
        }
    }
    for (auto* Batch : ChangedBatches)
    {
        Batch->MarkRenderStateDirty();
    }
    for (auto& Item : Debris)
    {
        HideDebris(Item);
    }
    for (auto& Face : FacadeFaces)
    {
        Face.PoweredBreaks = 0;
    }
    Cascades.Reset();
    GetWorldTimerManager().ClearTimer(CleanupTimer);
    DebrisCursor = 0;
    BrokenCount = 0;
    BrokenFrameCount = 0;
    BrokenSupportCount = 0;
    ResetLearningFields();
    RefreshLoadPathExhibit();
    if (ExchangeCanopyCenterRidge != INDEX_NONE)
    {
        RefreshExchangeCanopyLight();
    }
    if (RestoredGardenBeds > 0)
    {
        UE_LOG(LogTemp, Display, TEXT("Neon Exchange garden beds restored. Beds=%d."), RestoredGardenBeds);
    }
    if (const UCapsuleComponent* Capsule = GetDesktopProbeCapsule())
    {
        ReportCanopySupportCollision(*Capsule, TEXT("reset"), DropsBeforeReset);
        ReportMeridianGridCollision(*Capsule, TEXT("reset"));
    }
}

void ARiverlightNeonBattleCity::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    GetWorldTimerManager().ClearTimer(CleanupTimer);
    ClearTowerDrops();
    if (EndPlayReason == EEndPlayReason::Destroyed)
    {
        for (const auto& Light : LightingActors)
        {
            if (Light.IsValid())
            {
                Light->Destroy();
            }
        }
    }
    Super::EndPlay(EndPlayReason);
}

#include "RiverlightNeonTowerCollapse.inl"
#include "RiverlightNeonExchangeGardens.inl"
#include "RiverlightNeonLearningFields.inl"
#include "RiverlightNeonLoadPath.inl"
#include "RiverlightNeonSpectrumSpire.inl"
