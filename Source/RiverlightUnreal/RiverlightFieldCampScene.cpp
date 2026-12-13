#include "RiverlightFieldCampScene.h"

#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "RiverlightSharedEarthScene.h"
#include "UObject/UObjectGlobals.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightFieldCampScene, Log, All);

namespace
{
    const FName SceneTag(TEXT("RiverlightFieldCampConsole"));
    const FName StatusName(TEXT("FieldCampStatus"));
    constexpr int32 SeatCount = 2;
    const FName LampNames[SeatCount] = {TEXT("FieldCampMooringLamp"), TEXT("FieldCampBeaconLamp")};
    const FVector ConsoleCenter(130.0, 238.0, 0.0);
    const FVector ConsoleSize(76.0, 134.0, 183.0);
    const FVector SeatInlays[SeatCount] = {FVector(-162.0, 80.0, 3.0), FVector(-162.0, -80.0, 3.0)};
    const FColor SeatColors[SeatCount] = {FColor(120, 213, 203), FColor(231, 171, 109)};

    AActor* FindConsole(UWorld& World)
    {
        for (TActorIterator<AActor> Actor(&World); Actor; ++Actor)
        {
            if (Actor->ActorHasTag(SceneTag))
            {
                return *Actor;
            }
        }
        return nullptr;
    }

    template <typename T>
    T& AddPart(AActor& Owner, FName Name)
    {
        auto* Part = NewObject<T>(&Owner, Name);
        Owner.AddInstanceComponent(Part);
        Part->SetupAttachment(Owner.GetRootComponent());
        Part->SetMobility(EComponentMobility::Static);
        return *Part;
    }

    UMaterialInstanceDynamic& Paint(UPrimitiveComponent& Component, UMaterialInterface& Material,
        const FColor& Color, float Intensity = 1.0f)
    {
        auto& Tint = *UMaterialInstanceDynamic::Create(&Material, &Component);
        FLinearColor Value = FLinearColor::FromSRGBColor(Color) * Intensity;
        Value.A = 1.0f;
        Tint.SetVectorParameterValue(TEXT("Color"), Value);
        Tint.SetScalarParameterValue(TEXT("Roughness"), 0.67f);
        Component.SetMaterial(0, &Tint);
        return Tint;
    }

    UInstancedStaticMeshComponent& Batch(AActor& Owner, FName Name, UStaticMesh& Mesh,
        UMaterialInterface& Material, const TCHAR* Color, bool bCastShadow = true)
    {
        auto& Part = AddPart<UInstancedStaticMeshComponent>(Owner, Name);
        Part.SetStaticMesh(&Mesh);
        Part.SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part.SetGenerateOverlapEvents(false);
        Part.SetCastShadow(bCastShadow);
        Paint(Part, Material, FColor::FromHex(Color));
        Part.RegisterComponent();
        return Part;
    }

    void Place(UInstancedStaticMeshComponent& Part, const FVector& Position, const FVector& Size,
        const FRotator& Rotation = FRotator::ZeroRotator)
    {
        Part.AddInstance(FTransform(Rotation, Position, Size / 100.0));
    }

    void Label(AActor& Owner, FName Name, const FText& Caption, const FVector& Offset, float Height, FColor Color)
    {
        auto& Part = AddPart<UTextRenderComponent>(Owner, Name);
        Part.SetRelativeLocation(ConsoleCenter + Offset);
        Part.SetRelativeRotation(FRotator(0.0, 180.0, 0.0));
        Part.SetHorizontalAlignment(EHTA_Center);
        Part.SetVerticalAlignment(EVRTA_TextCenter);
        Part.SetWorldSize(Height);
        Part.SetTextRenderColor(Color);
        Part.SetText(Caption);
        Part.SetCastShadow(false);
        Part.RegisterComponent();
    }

    void AddConsoleCollision(AActor& Owner)
    {
        auto& Collision = AddPart<UBoxComponent>(Owner, TEXT("FieldCampConsoleCollision"));
        Collision.SetRelativeLocation(ConsoleCenter + FVector(0, 0, ConsoleSize.Z * 0.5));
        Collision.SetBoxExtent(ConsoleSize * 0.5);
        Collision.SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Collision.SetCollisionObjectType(ECC_WorldStatic);
        Collision.SetCollisionResponseToAllChannels(ECR_Ignore);
        Collision.SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
        Collision.SetGenerateOverlapEvents(false);
        Collision.RegisterComponent();
    }

    void AddConsoleArt(AActor& Owner, UStaticMesh& Cube, UStaticMesh& Cylinder,
        UMaterialInterface& Surface, UMaterialInterface* Emissive)
    {
        auto& Housing = Batch(Owner, TEXT("FieldCampHousing"), Cube, Surface, TEXT("293D46"));
        auto& Edge = Batch(Owner, TEXT("FieldCampBrass"), Cube, Surface, TEXT("BD945A"));
        auto& Panel = Batch(Owner, TEXT("FieldCampReadout"), Cube, Surface, TEXT("D8CBA8"));
        auto& Controls = Batch(Owner, TEXT("FieldCampControls"), Cylinder, Surface, TEXT("6D8586"));

        Place(Housing, ConsoleCenter + FVector(0, 0, 8), FVector(72, 134, 16));
        Place(Housing, ConsoleCenter + FVector(6, 0, 58), FVector(48, 92, 87));
        Place(Edge, ConsoleCenter + FVector(0, 0, 18), FVector(62, 117, 5));
        Place(Edge, ConsoleCenter + FVector(-1, 0, 104), FVector(72, 134, 11), FRotator(9, 0, 0));
        Place(Housing, ConsoleCenter + FVector(-2, 0, 112), FVector(64, 122, 10), FRotator(9, 0, 0));
        Place(Housing, ConsoleCenter + FVector(24, 0, 155), FVector(16, 134, 56));
        Place(Panel, ConsoleCenter + FVector(14, 0, 155), FVector(6, 124, 50));
        Place(Edge, ConsoleCenter + FVector(11, 0, 180), FVector(6, 132, 4));
        for (const double Side : {-1.0, 1.0})
        {
            Place(Controls, ConsoleCenter + FVector(-17, Side * 43, 118), FVector(11, 11, 6), FRotator(9, 0, 0));
            Place(Edge, ConsoleCenter + FVector(-12, Side * 38, 32), FVector(6, 14, 4));
        }

        const FColor Ink(28, 44, 50);
        Label(Owner, TEXT("FieldCampTitle"), NSLOCTEXT("FieldCampScene", "Title", "Field Camp"),
            FVector(10, 0, 167), 18.0f, Ink);
        Label(Owner, TEXT("FieldCampControl"), NSLOCTEXT("FieldCampScene", "Control", "K  Confirm together"),
            FVector(10, 0, 150), 11.0f, Ink);
        Label(Owner, StatusName, NSLOCTEXT("FieldCampScene", "NoVotes", "0 / 2 ready"),
            FVector(10, 0, 136), 11.0f, Ink);

        for (int32 Seat = 0; Seat < SeatCount; ++Seat)
        {
            const bool bMooring = Seat == 0;
            auto& Plate = Batch(Owner, bMooring ? TEXT("FieldCampMooringInlay") : TEXT("FieldCampBeaconInlay"),
                Cube, Surface, bMooring ? TEXT("83ACA5") : TEXT("BC966B"), false);
            const FVector Home = SeatInlays[Seat];
            for (const double Side : {-1.0, 1.0})
            {
                Place(Plate, Home + FVector(-31.0, Side * 32.0, 0), FVector(42, 3, 0.8));
                Place(Plate, Home + FVector(-50.5, Side * 23.5, 0), FVector(3, 20, 0.8));
                Place(Plate, Home + FVector(31.0, Side * 32.0, 0), FVector(42, 3, 0.8));
                Place(Plate, Home + FVector(50.5, Side * 23.5, 0), FVector(3, 20, 0.8));
            }

            auto& Lamp = AddPart<UStaticMeshComponent>(Owner, LampNames[Seat]);
            Lamp.SetStaticMesh(&Cube);
            Lamp.SetRelativeLocation(ConsoleCenter + FVector(-35, bMooring ? 43 : -43, 100));
            Lamp.SetRelativeScale3D(FVector(3, 20, 5) / 100.0);
            Lamp.SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Lamp.SetGenerateOverlapEvents(false);
            Lamp.SetCastShadow(false);
            Paint(Lamp, Emissive ? *Emissive : Surface, SeatColors[Seat], Emissive ? 400.0f : 0.26f);
            Lamp.RegisterComponent();
        }
    }
}

FVector RiverlightFieldCampScene::Center()
{
    return RiverlightSharedEarthScene::InstrumentCenter();
}

void RiverlightFieldCampScene::Build(UWorld& World)
{
    if (FindConsole(World))
    {
        return;
    }
    const bool bRender = !World.IsNetMode(NM_DedicatedServer);
    auto* Cube = bRender ? LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")) : nullptr;
    auto* Cylinder = bRender ? LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")) : nullptr;
    auto* Surface = bRender
        ? LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")) : nullptr;
    if (bRender && (!Cube || !Cylinder || !Surface))
    {
        UE_LOG(LogRiverlightFieldCampScene, Warning, TEXT("Field Camp console art is unavailable."));
        return;
    }
    auto* Owner = World.SpawnActor<AActor>(FVector::ZeroVector, FRotator::ZeroRotator);
    if (!Owner)
    {
        return;
    }
    Owner->Tags.Add(SceneTag);
    auto* Root = NewObject<USceneComponent>(Owner, TEXT("FieldCampRoot"));
    Owner->SetRootComponent(Root);
    Owner->AddInstanceComponent(Root);
    Root->SetMobility(EComponentMobility::Static);
    Root->RegisterComponent();
    AddConsoleCollision(*Owner);
    if (bRender)
    {
        UMaterialInterface* Emissive = GEngine ? GEngine->EmissiveMeshMaterial.Get() : nullptr;
        AddConsoleArt(*Owner, *Cube, *Cylinder, *Surface, Emissive);
    }
    UE_LOG(LogRiverlightFieldCampScene, Display, TEXT("Riverlight field-camp event=scene netmode=%d console_x_cm=%.0f console_y_cm=%.0f"),
        static_cast<int32>(World.GetNetMode()), ConsoleCenter.X, ConsoleCenter.Y);
}

void RiverlightFieldCampScene::Update(UWorld& World, uint8 ReadyMask, bool bHasRecord)
{
    AActor* Owner = FindConsole(World);
    if (!Owner)
    {
        return;
    }
    const bool bMooringReady = (ReadyMask & 1) != 0;
    const bool bBeaconReady = (ReadyMask & 2) != 0;
    if (auto* Status = FindObjectFast<UTextRenderComponent>(Owner, StatusName))
    {
        const int32 Count = static_cast<int32>(bMooringReady) + static_cast<int32>(bBeaconReady);
        Status->SetText(Count == 0 && bHasRecord
            ? NSLOCTEXT("FieldCampScene", "Written", "Camp recorded")
            : FText::Format(NSLOCTEXT("FieldCampScene", "VoteCount", "{0} / 2 ready"), FText::AsNumber(Count)));
    }
    const bool bEmissive = GEngine && GEngine->EmissiveMeshMaterial.Get() != nullptr;
    const bool Ready[SeatCount] = {bMooringReady, bBeaconReady};
    for (int32 Seat = 0; Seat < SeatCount; ++Seat)
    {
        if (auto* Lamp = FindObjectFast<UStaticMeshComponent>(Owner, LampNames[Seat]))
        {
            if (auto* Tint = Cast<UMaterialInstanceDynamic>(Lamp->GetMaterial(0)))
            {
                const bool bLit = Ready[Seat] || (ReadyMask == 0 && bHasRecord);
                const float Gain = bEmissive ? (bLit ? 4200.0f : 400.0f) : (bLit ? 1.0f : 0.26f);
                FLinearColor Value = FLinearColor::FromSRGBColor(SeatColors[Seat]) * Gain;
                Value.A = 1.0f;
                Tint->SetVectorParameterValue(TEXT("Color"), Value);
            }
        }
    }
}
