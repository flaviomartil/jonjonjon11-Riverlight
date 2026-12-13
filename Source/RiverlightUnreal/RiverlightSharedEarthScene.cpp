#include "RiverlightSharedEarthScene.h"

#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "RiverlightEarthSurveyScene.h"
#include "RiverlightSharedEarthTravel.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightSharedEarthScene, Log, All);

namespace
{
    const FName GateTag(TEXT("RiverlightSharedEarthGate"));
    const FName BerthTag(TEXT("RiverlightKestrelBerth"));
    const FName BerthMissionSign(TEXT("KestrelMission"));
    constexpr double SeatOffsetY = 80.0;
    constexpr double MooringSide = 1.0;
    constexpr double BeaconSide = -1.0;
    constexpr double ArrivalHeight = 100.0;
    constexpr double GateFrameX = -86.0;
    constexpr double PylonSpacing = 176.0;

    class FTransferGateDressing
    {
    public:
        FTransferGateDressing(AActor& Stage, const FVector& Center)
            : Owner(Stage), Origin(Center)
        {
            Root = NewObject<USceneComponent>(&Owner, TEXT("SharedEarthGateRoot"));
            Owner.SetRootComponent(Root);
            Owner.AddInstanceComponent(Root);
            Root->SetMobility(EComponentMobility::Static);
            Root->RegisterComponent();
        }

        UInstancedStaticMeshComponent& Group(const TCHAR* Name, UStaticMesh& Mesh, UMaterialInterface& Base,
            const TCHAR* Hex, float Radiance = 1.0f)
        {
            auto* Instances = NewObject<UInstancedStaticMeshComponent>(&Owner, Name);
            Owner.AddInstanceComponent(Instances);
            Instances->SetupAttachment(Root);
            Instances->SetMobility(EComponentMobility::Static);
            Instances->SetStaticMesh(&Mesh);
            Instances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Instances->SetGenerateOverlapEvents(false);
            Instances->SetCastShadow(Radiance == 1.0f);
            auto* Tinted = UMaterialInstanceDynamic::Create(&Base, Instances);
            FLinearColor Color = FLinearColor::FromSRGBColor(FColor::FromHex(Hex)) * Radiance;
            Color.A = 1.0f;
            Tinted->SetVectorParameterValue(TEXT("Color"), Color);
            Tinted->SetScalarParameterValue(TEXT("Roughness"), 0.68f);
            Instances->SetMaterial(0, Tinted);
            Instances->RegisterComponent();
            return *Instances;
        }

        void Place(UInstancedStaticMeshComponent& Batch, const FVector& Position, const FVector& Size,
            const FRotator& Rotation = FRotator::ZeroRotator)
        {
            Batch.AddInstance(FTransform(Rotation, Origin + Position, Size / 100.0));
            ++InstanceCount;
        }

        void Beam(UInstancedStaticMeshComponent& Batch, const FVector& From, const FVector& To, double Width, double Depth)
        {
            const FVector Span = To - From;
            Place(Batch, (From + To) * 0.5, FVector(Span.Length(), Width, Depth), Span.Rotation());
        }

        void Sign(const TCHAR* Name, const FText& Label, const FVector& Position, float Height, const FColor& Color,
            const FRotator& Rotation = FRotator::ZeroRotator)
        {
            auto* Sign = NewObject<UTextRenderComponent>(&Owner, Name);
            Owner.AddInstanceComponent(Sign);
            Sign->SetupAttachment(Root);
            Sign->SetMobility(EComponentMobility::Static);
            Sign->SetRelativeLocation(Origin + Position);
            Sign->SetRelativeRotation(Rotation);
            Sign->SetHorizontalAlignment(EHTA_Center);
            Sign->SetVerticalAlignment(EVRTA_TextCenter);
            Sign->SetWorldSize(Height);
            Sign->SetTextRenderColor(Color);
            Sign->SetText(Label);
            Sign->SetCastShadow(false);
            Sign->RegisterComponent();
        }

        void AddPawnCollision(const TCHAR* Name, const FVector& Position, const FVector& HalfExtent)
        {
            auto* Collider = NewObject<UBoxComponent>(&Owner, Name);
            Owner.AddInstanceComponent(Collider);
            Collider->SetupAttachment(Root);
            Collider->SetMobility(EComponentMobility::Static);
            Collider->SetRelativeLocation(Origin + Position);
            Collider->SetBoxExtent(HalfExtent);
            Collider->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
            Collider->SetCollisionObjectType(ECC_WorldStatic);
            Collider->SetCollisionResponseToAllChannels(ECR_Ignore);
            Collider->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
            Collider->SetGenerateOverlapEvents(false);
            Collider->RegisterComponent();
        }

        int32 InstanceCount = 0;

    private:
        AActor& Owner;
        FVector Origin;
        USceneComponent* Root = nullptr;
    };

    void BuildGate(UWorld& World, bool bDeck)
    {
        for (TActorIterator<AActor> It(&World); It; ++It)
        {
            if (It->ActorHasTag(GateTag))
            {
                return;
            }
        }
        auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
        auto* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
        auto* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
        auto* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
        if (!Cube || !Cylinder || !Sphere || !Material)
        {
            UE_LOG(LogRiverlightSharedEarthScene, Error, TEXT("Shared Earth gate render assets are unavailable."));
            return;
        }
        auto* Owner = World.SpawnActor<AActor>(FVector::ZeroVector, FRotator::ZeroRotator);
        if (!Owner)
        {
            return;
        }
        Owner->Tags.Add(GateTag);
        const FVector Center = RiverlightSharedEarthScene::GateCenter(bDeck);
        FTransferGateDressing Gate(*Owner, Center);
        auto& Stone = Gate.Group(TEXT("TransferGateFoundation"), *Cube, *Material, bDeck ? TEXT("626F74") : TEXT("8B7E6D"));
        auto& Frame = Gate.Group(TEXT("TransferGateFrame"), *Cube, *Material, bDeck ? TEXT("2A4954") : TEXT("31554F"));
        auto& Panel = Gate.Group(TEXT("TransferGatePanel"), *Cube, *Material, TEXT("142A30"));
        auto& Brass = Gate.Group(TEXT("TransferGateBrass"), *Cube, *Material, TEXT("B69057"));
        auto& Collar = Gate.Group(TEXT("TransferGateCollar"), *Cylinder, *Material, TEXT("655948"));
        auto& Mooring = Gate.Group(TEXT("MooringLane"), *Cube, *Material, TEXT("547F80"));
        auto& Beacon = Gate.Group(TEXT("BeaconLane"), *Cube, *Material, TEXT("A97B50"));
        UMaterialInterface* Emissive = GEngine ? GEngine->EmissiveMeshMaterial.Get() : nullptr;
        auto& Lamp = Gate.Group(TEXT("TransferGateLanterns"), *Sphere, Emissive ? *Emissive : *Material,
            TEXT("F6CE8B"), Emissive ? (bDeck ? 2200.0f : 9.0f) : 1.0f);

        Gate.Place(Frame, FVector(GateFrameX, 0, 286), FVector(43, 393, 31));
        Gate.Place(Brass, FVector(GateFrameX + 22, 0, 280), FVector(4, 378, 4));
        Gate.Place(Frame, FVector(GateFrameX - 2, 0, 350), FVector(75, 406, 14));
        Gate.Place(Panel, FVector(GateFrameX + 24, 0, 322), FVector(13, 321, 59));
        Gate.Place(Brass, FVector(GateFrameX + 32, 0, 296), FVector(2, 319, 3));
        Gate.Place(Brass, FVector(GateFrameX + 32, 0, 347), FVector(2, 319, 3));
        Gate.Sign(TEXT("SharedEarthGateTitle"), bDeck ? NSLOCTEXT("SharedEarthScene", "Academy", "Academy")
            : NSLOCTEXT("SharedEarthScene", "EarthSurvey", "Earth Survey"),
            FVector(GateFrameX + 33, 0, 330), 26.f, FColor(255, 241, 209));
        Gate.Sign(TEXT("SharedEarthGateSubtitle"), NSLOCTEXT("SharedEarthScene", "Transfer", "TWO-SEAT TRANSFER"),
            FVector(GateFrameX + 33, 0, 308), 12.f, FColor(165, 225, 218));

        for (const double Side : {MooringSide, BeaconSide})
        {
            const double Y = Side * PylonSpacing;
            Gate.Place(Stone, FVector(GateFrameX, Y, 13), FVector(60, 54, 26));
            Gate.Place(Brass, FVector(GateFrameX, Y, 29), FVector(46, 43, 6));
            Gate.Place(Frame, FVector(GateFrameX, Y, 149), FVector(36, 34, 242));
            Gate.Place(Brass, FVector(GateFrameX + 19, Y, 137), FVector(4, 12, 174));
            Gate.Beam(Frame, FVector(GateFrameX, Y, 211), FVector(GateFrameX, Side * 116, 278), 17, 21);
            Gate.Place(Frame, FVector(GateFrameX + 28, Y, 244), FVector(49, 14, 11));
            Gate.Place(Collar, FVector(GateFrameX + 51, Y, 231), FVector(19, 19, 9));
            Gate.Place(Lamp, FVector(GateFrameX + 51, Y, 215), FVector(24, 24, 28));
            Gate.Place(Collar, FVector(GateFrameX + 51, Y, 197), FVector(16, 16, 6));

            // The terrain/deck owns walking collision. Slightly raised inlays mark the two clear landing capsules.
            const bool bMooring = Side == MooringSide;
            auto& Lane = bMooring ? Mooring : Beacon;
            const double ArrivalX = RiverlightSharedEarthScene::GateArrival(bDeck, bMooring ? 0 : 1).GetLocation().X - Center.X;
            const double LaneY = Side * SeatOffsetY;
            Gate.Place(Lane, FVector(ArrivalX, LaneY, 2.3), FVector(106, 108, 1.0));
            for (const double Edge : {-1.0, 1.0})
            {
                Gate.Place(Brass, FVector(ArrivalX, LaneY + Edge * 51.0, 3.0), FVector(106, 3, 0.7));
            }
            Gate.Place(Lane, FVector((GateFrameX + ArrivalX - 54) * 0.5, LaneY, 2.2),
                FVector(ArrivalX - 54 - GateFrameX, 11, 0.8));
            Gate.AddPawnCollision(bMooring ? TEXT("MooringPostCollision") : TEXT("BeaconPostCollision"),
                FVector(GateFrameX, Y, 127), FVector(19.0, 19.0, 127.0));
        }

        if (!bDeck)
        {
            constexpr double RailX = -1104.0;
            constexpr double NearY = 240.0;
            constexpr double FarY = 670.0;
            constexpr double RailSpan = FarY - NearY;
            const double LocalX = RailX - Center.X;
            const double LocalMidY = (NearY + FarY) * 0.5 - Center.Y;

            // The overlook faces the platform edge beside the transfer gate. The bridge remains north of the rail.
            Gate.Place(Frame, FVector(LocalX, LocalMidY, 115), FVector(20, RailSpan, 13));
            Gate.Place(Frame, FVector(LocalX, LocalMidY, 64), FVector(11, RailSpan, 9));
            Gate.Place(Brass, FVector(LocalX + 10, LocalMidY, 115), FVector(2.5, RailSpan - 12, 3));
            for (int32 Post = 0; Post < 5; ++Post)
            {
                const double LocalY = NearY + 14.0 + Post * (RailSpan - 28.0) / 4.0 - Center.Y;
                Gate.Place(Stone, FVector(LocalX, LocalY, 8), FVector(32, 28, 16));
                Gate.Place(Frame, FVector(LocalX, LocalY, 59), FVector(14, 14, 107));
            }
            Gate.AddPawnCollision(TEXT("AcademyGateEdgeRail"), FVector(LocalX, LocalMidY, 61),
                FVector(10, RailSpan * 0.5, 61));
            UE_LOG(LogRiverlightSharedEarthScene, Display,
                TEXT("Riverlight shared-earth event=gate_guard site=academy x_cm=%.0f min_y_cm=%.0f max_y_cm=%.0f pawn_block=1"),
                RailX, NearY, FarY);
        }

        UE_LOG(LogRiverlightSharedEarthScene, Display,
            TEXT("Riverlight shared-earth event=gate_scene site=%s netmode=%d gate_x_cm=%.0f gate_y_cm=%.0f floor_z_cm=%.0f instances=%d"),
            bDeck ? TEXT("deck") : TEXT("academy"), static_cast<int32>(World.GetNetMode()),
            Center.X, Center.Y, Center.Z, Gate.InstanceCount);
    }
}

void RiverlightSharedEarthScene::BuildAcademyGate(UWorld& World)
{
    BuildGate(World, false);
}

void RiverlightSharedEarthScene::BuildWatchGate(UWorld& World, bool bAtWatch)
{
    const FName Tag(TEXT("RiverlightSharedWatchGate"));
    for (TActorIterator<AActor> It(&World); It; ++It)
    {
        if (It->ActorHasTag(Tag))
        {
            return;
        }
    }
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    auto* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Cube || !Sphere || !Material)
    {
        return;
    }
    auto* Owner = World.SpawnActor<AActor>();
    if (!Owner)
    {
        return;
    }
    Owner->Tags.Add(Tag);
    FTransferGateDressing Gate(*Owner, bAtWatch ? RiverlightSharedEarthTravel::WatchReturnGate
        : RiverlightSharedEarthTravel::AcademyWatchGate);
    auto& Stone = Gate.Group(TEXT("WatchGateStone"), *Cube, *Material, TEXT("544663"));
    auto& Trim = Gate.Group(TEXT("WatchGateLanes"), *Cube, *Material, TEXT("B87DCA"), 1.5f);
    auto& Lamp = Gate.Group(TEXT("WatchGateLanterns"), *Sphere, *Material, TEXT("DCA7EF"), 2.0f);
    Gate.Place(Stone, FVector(0, -105, 108), FVector(27, 27, 216));
    Gate.Place(Stone, FVector(0, 105, 108), FVector(27, 27, 216));
    Gate.Place(Stone, FVector(0, 0, 226), FVector(24, 236, 43));
    Gate.Place(Trim, FVector(0, -72, 1), FVector(172, 7, 2));
    Gate.Place(Trim, FVector(0, 72, 1), FVector(172, 7, 2));
    Gate.Place(Lamp, FVector(0, -105, 260), FVector(26));
    Gate.Place(Lamp, FVector(0, 105, 260), FVector(26));
    const FText Label = FText::FromString(bAtWatch ? TEXT("ACADEMY  /  H + H") : TEXT("COASTAL WATCH  /  H + H"));
    Gate.Sign(TEXT("WatchGateFront"), Label, FVector(14, 0, 226), 16.f, FColor(246, 223, 255));
    Gate.Sign(TEXT("WatchGateBack"), Label, FVector(-14, 0, 226), 16.f, FColor(246, 223, 255),
        FRotator(0, 180, 0));
}

void RiverlightSharedEarthScene::BuildDeck(UWorld& World)
{
    BuildRiverlightEarthSurveyScene(World);
    BuildGate(World, true);
}

FText RiverlightSharedEarthScene::KestrelMissionName(bool bLargeBody)
{
    return bLargeBody ? NSLOCTEXT("SharedEarthScene", "KestrelLargeBody", "Large Body Diversion")
        : NSLOCTEXT("SharedEarthScene", "KestrelConvoy", "Convoy Guard");
}

void RiverlightSharedEarthScene::BuildKestrelBerth(UWorld& World, bool bLargeBody)
{
    for (TActorIterator<AActor> It(&World); It; ++It)
    {
        if (It->ActorHasTag(BerthTag))
        {
            TInlineComponentArray<UTextRenderComponent*> Signs;
            It->GetComponents(Signs);
            for (UTextRenderComponent* Sign : Signs)
            {
                if (Sign->GetFName() == BerthMissionSign)
                {
                    Sign->SetText(KestrelMissionName(bLargeBody));
                    break;
                }
            }
            return;
        }
    }

    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Cube || !Material)
    {
        return;
    }
    auto* Owner = World.SpawnActor<AActor>(FVector::ZeroVector, FRotator::ZeroRotator);
    if (!Owner)
    {
        return;
    }
    Owner->Tags.Add(BerthTag);
    const FVector Center = KestrelBerthCenter();
    FTransferGateDressing Berth(*Owner, Center);
    auto& Structure = Berth.Group(TEXT("BerthStructure"), *Cube, *Material, TEXT("284D57"));
    auto& Marking = Berth.Group(TEXT("BerthMarking"), *Cube, *Material, TEXT("E1B269"));
    auto& Floor = Berth.Group(TEXT("BerthFloor"), *Cube, *Material, TEXT("41676C"));

    Berth.Place(Floor, FVector(0.0, -5.0, 2.8), FVector(230.0, 144.0, 1.5));
    for (const double Edge : {-1.0, 1.0})
    {
        Berth.Place(Marking, FVector(Edge * 111.0, -5.0, 3.9), FVector(6.0, 144.0, 1.8));
        Berth.Place(Marking, FVector(Edge * 60.0, -78.0, 4.0), FVector(56.0, 7.0, 1.8));
        Berth.Place(Structure, FVector(Edge * 106.0, 77.0, 91.0), FVector(13.0, 13.0, 182.0));
    }
    Berth.Place(Structure, FVector(0.0, 77.0, 164.0), FVector(226.0, 14.0, 46.0));
    Berth.Place(Marking, FVector(0.0, 69.5, 185.0), FVector(218.0, 2.0, 3.0));
    Berth.Sign(TEXT("KestrelBerth"), NSLOCTEXT("SharedEarthScene", "KestrelBerth", "KESTREL BERTH"),
        FVector(0.0, 68.0, 171.0), 19.0f, FColor(255, 241, 209), FRotator(0.0, -90.0, 0.0));
    Berth.Sign(TEXT("KestrelMission"), KestrelMissionName(bLargeBody),
        FVector(0.0, 68.0, 151.0), 13.0f, FColor(255, 205, 128), FRotator(0.0, -90.0, 0.0));
    Berth.Sign(TEXT("LunarCrewChoice"), NSLOCTEXT("SharedEarthScene", "LunarCrewChoice", "L / L   LUNAR SURVEY"),
        FVector(0.0, 68.0, 131.0), 12.0f, FColor(152, 237, 219), FRotator(0.0, -90.0, 0.0));
    Berth.AddPawnCollision(TEXT("KestrelBerthRail"), FVector(0.0, 85.0, 56.0), FVector(118.0, 8.0, 56.0));
    UE_LOG(LogRiverlightSharedEarthScene, Display,
        TEXT("Riverlight shared-defense event=berth_scene netmode=%d x_cm=%.0f y_cm=%.0f floor_z_cm=%.0f"),
        static_cast<int32>(World.GetNetMode()), Center.X, Center.Y, Center.Z);
}

FVector RiverlightSharedEarthScene::GateCenter(bool bDeck)
{
    return bDeck ? FVector(-770.0, 0.0, 0.0) : FVector(-920.0, 350.0, 0.0);
}

FTransform RiverlightSharedEarthScene::GateArrival(bool bDeck, int32 Seat)
{
    const double Side = Seat == 0 ? MooringSide : BeaconSide;
    return FTransform(FRotator::ZeroRotator, GateCenter(bDeck) + FVector(bDeck ? 85.0 : 75.0, Side * SeatOffsetY, ArrivalHeight));
}

FVector RiverlightSharedEarthScene::InstrumentCenter()
{
    return FVector(50.0, 0.0, 0.0);
}

FVector RiverlightSharedEarthScene::KestrelBerthCenter()
{
    return FVector(-510.0, 315.0, 0.0);
}
