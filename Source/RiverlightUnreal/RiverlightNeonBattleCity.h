#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "RiverlightNeonBattleCity.generated.h"

class UBoxComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UPointLightComponent;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTextRenderComponent;

DECLARE_MULTICAST_DELEGATE_ThreeParams(FRiverlightNeonFacadeBroken, const FVector&, const FVector&, bool);

UCLASS()
class RIVERLIGHTUNREAL_API ARiverlightNeonBattleCity : public AActor
{
    GENERATED_BODY()

public:
    ARiverlightNeonBattleCity();

    void BuildCity(bool bUseStaticCollision = false);
    bool IsCityBuilt() const { return bBuilt; }
    bool IsVaultHurdle(const FHitResult& Hit) const;
    bool IsClimbTerrace(const FHitResult& Hit) const;
    bool IsDestructibleLedge(const FHitResult& Hit) const;
    bool IsIntactMeridianDeck(const FHitResult& Hit) const;
    bool IsIntactMeridianGridLanding(const FHitResult& Hit) const;
    bool IsIntactMeridianGridEastExit(const FHitResult& Hit) const;
    bool IsIntactMeridianEastRoof(const FHitResult& Hit) const;
    bool GetMeridianGridWestApproach(FVector& WorldFoot) const;
    bool GetMeridianEastRoofApproach(FVector& WorldFoot) const;
    bool IsIntactExchangeCanopyRoof(const FHitResult& Hit) const;
    bool IsTraversalSurfaceIntact(const UPrimitiveComponent* Surface, int32 Item) const;
    bool IsTraversableCityWall(const FHitResult& Hit) const;
    static FBox CurrentExchangeArrivalBounds()
    {
        return FBox(FVector(-1780.0, -1150.0, -120.0), FVector(2460.0, 2450.0, 880.0));
    }
    static FVector SpectrumSpireCenter() { return {-1400.0, -5300.0, 0.0}; }
    static constexpr double SpectrumSafeRadius = 920.0;
    static constexpr double SpectrumCrownZ = 9504.0;
    bool IsSpectrumSanctuary(const FVector& Position) const;
    bool CrossesSpectrumSanctuary(const FVector& From, const FVector& To, double Padding = 0.0) const;

    bool BreakAlong(const FVector& Start, const FVector& End, float Strength);
    bool BreakContact(const FHitResult& Hit, const FVector& Direction, float Strength, FBox* RemovedBounds = nullptr);
    void ReportCanopyCapsuleCollision(const class UCapsuleComponent& Capsule, const TCHAR* Phase,
        const FHitResult* Contact = nullptr) const;
    int32 GetBrokenCount() const { return BrokenCount; }
    int32 GetBrokenFrameCount() const { return BrokenFrameCount; }
    int32 GetBrokenSupportCount() const { return BrokenSupportCount; }
    void UpdateLearningFields(const FVector& VisitorWorldPosition, float DeltaSeconds);
    FString GetLoadPathCue(const FVector& WorldPosition) const;
    FString GetMeridianSpanCue(const FVector& WorldPosition) const;
    double GetCurrentExchangeSupportZ(const FVector& WorldPosition) const;
    void ResetDamage();
    FRiverlightNeonFacadeBroken OnFacadeBroken;

protected:
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    enum class EFinish : uint8
    {
        Road, Concrete, Frame, DarkGlass, Slate, Blue, Plum, Jade, Roof,
        Cyan, Aqua, Violet, Amber, White, Red,
        CurtainSlate, CurtainBlue, CurtainPlum, CurtainJade, Count
    };

    struct FCityPiece
    {
        UInstancedStaticMeshComponent* Batch = nullptr;
        int32 Index = INDEX_NONE;
        FTransform Transform;
        bool bBlocks = false;
        bool bBlocksCamera = false;
    };

    struct FBreakable
    {
        UBoxComponent* Collision = nullptr;
        UPointLightComponent* FixtureLight = nullptr;
        FBox Bounds{ForceInit};
        TArray<FCityPiece, TInlineAllocator<4>> Pieces;
        EFinish Body = EFinish::Frame;
        EFinish Accent = EFinish::Cyan;
        float Resistance = 0.f;
        int32 FacadeFace = INDEX_NONE;
        int32 TowerColumn = INDEX_NONE;
        int32 TowerStory = INDEX_NONE;
        int32 RequiredPanels[2] = {INDEX_NONE, INDEX_NONE};
        int32 ExchangeGardenBed = INDEX_NONE;
        int32 MeridianGridSlot = INDEX_NONE;
        int32 MeridianGridStory = INDEX_NONE;
        int32 MeridianGridFace = INDEX_NONE;
        int32 MeridianGridBay = INDEX_NONE;
        bool bFailureFrame = false;
        bool bTowerSection = false;
        bool bArchitecturalTrim = false;
        bool bStreetFixture = false;
        bool bBroken = false;
    };

    struct FTowerStory
    {
        int32 FirstSection = 0;
        int32 Pillars[4] = {INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE};
        double Bottom = 0.0;
        double Top = 0.0;
    };

    struct FTowerColumn
    {
        TArray<int32, TInlineAllocator<12>> Sections;
        TArray<FTowerStory, TInlineAllocator<12>> Stories;
        FVector Center = FVector::ZeroVector;
        FVector ReleaseDirection = FVector::ForwardVector;
        double Footprint = 0.0;
        int32 PendingSupport = INDEX_NONE;
    };

    struct FStructureDrop
    {
        FVector Center;
        FVector Direction;
        double Footprint;
        double LandingZ;
        double Delay = 0.0;
        int32 TowerColumn = INDEX_NONE;
    };

    struct FFallingTowerSection
    {
        USceneComponent* Root = nullptr;
        TArray<UInstancedStaticMeshComponent*, TInlineAllocator<6>> Meshes;
        FVector Pivot = FVector::ZeroVector;
        FVector Direction = FVector::ForwardVector;
        double StartsAt = 0.0;
        double LandingZ = 0.0;
        double LeanRadians = 0.0;
        double DriftDistance = 0.0;
        int32 TowerColumn = INDEX_NONE;
        int32 Seed = 0;
        EFinish Body = EFinish::Frame;
        EFinish Accent = EFinish::Cyan;
    };

    using FChangedCityBatches = TArray<UInstancedStaticMeshComponent*, TInlineAllocator<8>>;

    struct FFacadeFace
    {
        FVector Outward{ForceInit};
        int32 Panels = 0;
        int32 PoweredBreaks = 0;
        int32 Frames[2] = {INDEX_NONE, INDEX_NONE};
    };

    struct FCascade
    {
        FVector Center;
        FVector Size;
        FVector Direction;
        EFinish Accent;
        double DueAt;
        int32 Seed;
    };

    struct FDebris
    {
        UStaticMeshComponent* Mesh = nullptr;
        double Expires = 0.0;
    };

    UInstancedStaticMeshComponent& MeshBatch(EFinish Finish, bool bBlocks, bool bTowerSection = false, bool bCameraOnly = false);
    FCityPiece Place(EFinish Finish, const FVector& Center, const FVector& Size,
        bool bBlocks = false, double Yaw = 0.0);
    FBreakable& AddBreakable(EFinish Finish, const FVector& Center, const FVector& Size,
        float Resistance, bool bFailureFrame = false);
    int32 AddTowerSection(EFinish Finish, const FVector& Center, const FVector& Size,
        EFinish Accent, float Resistance, bool bStructural = false);
    void IndexBreakable(int32 Index);
    static EFinish CurtainWallFinish(EFinish Body);
    void BuildGround();
    void BuildCurrentExchange();
    void BuildCentralDojo(UMaterialInterface* Alloy, UMaterialInterface* Emitter);
    void BuildLearningFields();
    void ResetLearningFields();
    void BuildExchangeGardens();
    void BuildMeridianSpan();
    UBoxComponent& AddDamageProxy(int32 Index, const FVector& Center, const FVector& HalfSize,
        const FQuat& Rotation = FQuat::Identity);
    int32 AddDecorativeBreakable(EFinish Body, EFinish Accent, const FTransform& HitVolume,
        float Resistance, TArray<FCityPiece>&& Pieces);
    int32 AddStreetFixture(EFinish Body, EFinish Accent, float Resistance, TArray<FCityPiece>&& Pieces);
    static bool FindFixtureEntry(const FBreakable& Part, const FVector& From, const FVector& Delta,
        double Radius, double& Entry);
    void HandleExchangeFixtureSupportLoss(int32 Index, const FVector& Direction);
    void ReleaseExchangeFixtures(TArrayView<const int32> Parts, const FVector& Direction,
        const TCHAR* Structure = TEXT("Exchange canopy"), double LandingZ = 60.0);
    int32 GetStandingExchangeCanopyTrusses() const;
    void RefreshExchangeCanopyLight();
    void BuildMeridianSky();
    UPointLightComponent& AddPracticalLight(const TCHAR* Name, const FVector& Location, const FLinearColor& Color,
        float Intensity, float Radius);
    void BuildDistrict();
    void BuildSpectrumSpire();
    void BuildLoadPathExhibit();
    void RefreshLoadPathExhibit();
    struct FMeridianGridBand
    {
        int32 Story = INDEX_NONE;
        double Floor = 0.0;
        double Top = 0.0;
        int32 Panels[4][3] = {};
    };
    struct FMeridianGridLot
    {
        int32 Slot = INDEX_NONE;
        FBox Bounds{ForceInit};
        TArray<FMeridianGridBand, TInlineAllocator<2>> Bands;
    };
    void BuildTower(const FVector& Lot, double Width, double Depth, double Height,
        EFinish Body, EFinish Accent, bool bBreachable, FRandomStream& Random,
        int32 MeridianGridSlot = INDEX_NONE, bool bMeridianEastRoof = false);
    int32 AddMeridianGridLanding(int32 Slot, const TCHAR* Side, const FVector& Wall,
        const FVector2D& DeckSize, double Out, EFinish Accent);
    void BuildMeridianGridRelay();
    void BuildMeridianGridUpperLink(const FVector& DepartureWall);
    void BuildMeridianGridExit();
    void BuildMeridianEastRoofSupports();
    void HandleMeridianGridSupportLoss(int32 Index, const FVector& Direction);
    void HandleMeridianEastRoofSupportLoss(int32 Index, const FVector& Direction);
    void AddMeridianGridSkin(FTowerColumn& Tower, FMeridianGridBand& Band, int32 Slot, EFinish Body,
        EFinish Accent, double Width, double Depth);
    const class UCapsuleComponent* GetDesktopProbeCapsule() const;
    void ReportMeridianGridCollision(const UCapsuleComponent& Capsule, const TCHAR* Phase, int32 Slot = INDEX_NONE) const;
    void ReportCanopySupportCollision(const UCapsuleComponent& Capsule, const TCHAR* Phase, int32 ActiveDrops) const;
    void BuildBreachableTower(const FVector& Lot, double Width, double Depth, double Height,
        EFinish Body, EFinish Accent);
    void BuildTraffic();
    void BuildLighting();
    void AddStreetLight(const FVector& Location, EFinish Accent);
    int32 FindBreakableIndex(const UPrimitiveComponent* Surface, int32 Item) const;
    bool CanBreakPart(int32 Index, float Strength) const;
    void StartDebrisCleanup();
    void BreakPart(int32 Index, const FVector& Impact, const FVector& Direction, float Strength, bool bPowered);
    void HideBrokenPart(FBreakable& Part, FChangedCityBatches& ChangedBatches);
    int32 GetStandingPillars(const FTowerStory& Story) const;
    FString GetLandmarkSupportCue(const FVector& LocalPosition) const;
    void QueueTowerSupportFailure(int32 Index, const FVector& Direction);
    void ReleaseUnsupportedTowers();
    bool CreateFallingStructure(TArrayView<const int32> Sections, const FStructureDrop& Drop);
    void AdvanceTowerDrops();
    void ClearTowerDrops();
    static void DestroyTowerDrop(FFallingTowerSection& Section);
    void RecordFacadeFailure(int32 FacadeIndex);
    void EmitDebris(const FVector& Center, const FVector& Size, const FVector& Direction,
        EFinish Finish, int32 Seed, float Strength, bool bLarge = false);
    void AgeDebris();
    static void HideDebris(FDebris& Item);

    struct FLearningBlock
    {
        FVector Home;
        float Height = 0.f;
        float Velocity = 0.f;
    };

    struct FLearningField
    {
        FVector Center;
        UInstancedStaticMeshComponent* Batch = nullptr;
        TArray<FLearningBlock> Blocks;
        float Damping = 0.f;
        bool bCalm = true;
        bool bNeedsPresent = false;
    };

    FLearningField LearningFields[2];
    TOptional<FVector> PreviousFieldVisitor;
    float LearningFieldStepDebt = 0.f;
    float LearningFieldPresentDebt = 0.f;

    UPROPERTY()
    TObjectPtr<USceneComponent> CityRoot;

    UPROPERTY()
    TObjectPtr<UStaticMesh> Cube;

    UPROPERTY()
    TArray<TObjectPtr<UMaterialInterface>> Finishes;

    UPROPERTY()
    TMap<int32, TObjectPtr<UInstancedStaticMeshComponent>> MeshBatches;

    UPROPERTY()
    TArray<TWeakObjectPtr<AActor>> LightingActors;

    UPROPERTY()
    TObjectPtr<UTextRenderComponent> LoadPathBoard;

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> LoadPathCoreLight;

    int32 LoadPathColumn = INDEX_NONE;
    uint8 LoadPathDisplayState = MAX_uint8;

    FCityPiece VaultHurdle;
    FCityPiece ClimbTerrace;
    // Capture the supporting shapes as they are placed.
    FBox ExchangeSupportBounds{ForceInit};
    TArray<FBox, TInlineAllocator<10>> ExchangeSupportSlabs;

    TArray<FBreakable> Breakables;
    TArray<FFacadeFace> FacadeFaces;
    TArray<FTowerColumn> TowerColumns;
    TArray<int32> LandmarkColumns;
    TArray<FMeridianGridLot, TInlineAllocator<3>> MeridianGridLots;
    struct FMeridianGridLanding
    {
        int32 Deck = INDEX_NONE;
        FIntPoint Supports{INDEX_NONE, INDEX_NONE};
    };
    TArray<FMeridianGridLanding, TInlineAllocator<6>> MeridianGridLandings;
    int32 MeridianGridEastExit = INDEX_NONE;
    struct FMeridianEastRoof
    {
        int32 Cap = INDEX_NONE;
        int32 Crown = INDEX_NONE;
        FIntPoint Supports{INDEX_NONE, INDEX_NONE};
    } MeridianEastRoof;
    TArray<int32> TowerCollapseQueue;
    TArray<FFallingTowerSection> FallingTowerSections;
    FTimerHandle TowerDropTimer;
    TMap<int32, FIntPoint> SpanRailsByDeck;
    struct FSpanLanding
    {
        FIntPoint Legs{INDEX_NONE, INDEX_NONE};
        FIntPoint Slabs{INDEX_NONE, INDEX_NONE};
        int32 EndDeck = INDEX_NONE;
    };
    FSpanLanding SpanLandings[2];
    FBox SpanArchBounds{ForceInit};
    struct FExchangeCanopyFrame
    {
        FIntPoint Posts{INDEX_NONE, INDEX_NONE};
        int32 Truss = INDEX_NONE;
        int32 Sign = INDEX_NONE;
    };
    TArray<FExchangeCanopyFrame, TInlineAllocator<3>> ExchangeCanopyFrames;
    TArray<int32, TInlineAllocator<9>> ExchangeCanopyRoof;
    FBox ExchangeCanopyBounds{ForceInit};
    int32 ExchangeCanopyCenterRidge = INDEX_NONE;
    TMap<FIntVector, TArray<int32>> DamageCells;
    TMap<const UPrimitiveComponent*, int32> BreakableProxies;
    TMap<const UPrimitiveComponent*, TMap<int32, int32>> BreakableInstances;
    TArray<FDebris> Debris;
    TArray<FCascade> Cascades;
    FTimerHandle CleanupTimer;
    int32 DebrisCursor = 0;
    int32 TowerSections = 0;
    int32 BrokenCount = 0;
    int32 BrokenFrameCount = 0;
    int32 BrokenSupportCount = 0;
    bool bBuilt = false;
    bool bStaticCollision = false;
};
