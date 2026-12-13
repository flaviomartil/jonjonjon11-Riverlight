#include "RiverlightLaunchPursuitScene.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
UInstancedStaticMeshComponent& AddBatch(AActor& Stage, USceneComponent& Root, UStaticMesh& Cube,
    UMaterialInterface& Material, const TCHAR* Name, const TCHAR* Color, bool bCastShadow)
{
    auto* Batch = NewObject<UInstancedStaticMeshComponent>(&Stage, Name);
    Stage.AddInstanceComponent(Batch);
    Batch->SetupAttachment(&Root);
    Batch->SetMobility(EComponentMobility::Static);
    Batch->SetStaticMesh(&Cube);
    Batch->SetCollisionProfileName(TEXT("NoCollision"));
    Batch->SetCanEverAffectNavigation(false);
    Batch->SetGenerateOverlapEvents(false);
    Batch->SetCastShadow(bCastShadow);
    if (auto* Tint = UMaterialInstanceDynamic::Create(&Material, Batch))
    {
        Tint->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FColor::FromHex(Color)));
        Tint->SetScalarParameterValue(TEXT("Roughness"), 0.84f);
        Batch->SetMaterial(0, Tint);
    }
    Batch->RegisterComponent();
    return *Batch;
}

void AddBox(UInstancedStaticMeshComponent& Batch, const FVector& Center, const FVector& Size, double Yaw = 0.0)
{
    Batch.AddInstance(FTransform(FRotator(0.0, Yaw, 0.0), Center, Size * 0.01));
}

void AddPlaqueText(AActor& Stage, USceneComponent& Root, const TCHAR* Name, const FVector& Position,
    const FText& Copy, float Size, const FColor& Color)
{
    auto* Text = NewObject<UTextRenderComponent>(&Stage, Name);
    Stage.AddInstanceComponent(Text);
    Text->SetupAttachment(&Root);
    Text->SetMobility(EComponentMobility::Static);
    Text->SetRelativeLocationAndRotation(Position, FRotator(0.0, 180.0, 0.0));
    Text->SetHorizontalAlignment(EHTA_Center);
    Text->SetVerticalAlignment(EVRTA_TextCenter);
    Text->SetText(Copy);
    Text->SetTextRenderColor(Color);
    Text->SetWorldSize(Size);
    Text->SetCastShadow(false);
    Text->SetCanEverAffectNavigation(false);
    Text->RegisterComponent();
}
}

void BuildRiverlightLaunchPursuitScene(UWorld& World)
{
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Cube || !Material)
    {
        return;
    }

    AActor* Stage = World.SpawnActor<AActor>(FVector::ZeroVector, FRotator::ZeroRotator);
    if (!Stage)
    {
        return;
    }
    Stage->Tags.Add(TEXT("RiverlightLaunchPursuitScene"));
    auto* Root = NewObject<USceneComponent>(Stage, TEXT("LaunchPursuitSceneRoot"));
    Stage->SetRootComponent(Root);
    Stage->AddInstanceComponent(Root);
    Root->SetMobility(EComponentMobility::Static);
    Root->RegisterComponent();

    auto& PaintedWood = AddBatch(*Stage, *Root, *Cube, *Material, TEXT("LaunchPursuitPaintedWood"), TEXT("284643"), true);
    auto& Brass = AddBatch(*Stage, *Root, *Cube, *Material, TEXT("LaunchPursuitBrass"), TEXT("BDA071"), false);

    // The plaque sits clear of both the centerline sparring lane and the raised footwork lane.
    const FVector Plaque(-210.0, 203.0, 116.0);
    AddBox(PaintedWood, Plaque, FVector(10.0, 168.0, 93.0));
    AddBox(Brass, Plaque + FVector(0.0, 0.0, 47.5), FVector(13.0, 172.0, 4.0));
    AddBox(Brass, Plaque + FVector(-5.4, 0.0, 13.0), FVector(1.4, 145.0, 1.4));
    for (const double Side : {-1.0, 1.0})
    {
        AddBox(PaintedWood, FVector(Plaque.X, Plaque.Y + Side * 65.0, 35.0), FVector(10.0, 10.0, 70.0));
        AddBox(Brass, FVector(Plaque.X, Plaque.Y + Side * 65.0, 4.0), FVector(23.0, 21.0, 8.0));
    }

    const FColor Cream(250, 236, 201);
    const FColor Gold(239, 199, 135);
    AddPlaqueText(*Stage, *Root, TEXT("LaunchPursuitTitle"), Plaque + FVector(-5.6, 0.0, 29.0),
        NSLOCTEXT("RiverlightLaunchPursuit", "PlaqueTitle", "Launch Pursuit"), 18.5f, Gold);
    AddPlaqueText(*Stage, *Root, TEXT("LaunchPursuitRise"), Plaque + FVector(-5.6, 0.0, 2.0),
        NSLOCTEXT("RiverlightLaunchPursuit", "PlaqueRise", "I  Rising strike"), 14.5f, Cream);
    AddPlaqueText(*Stage, *Root, TEXT("LaunchPursuitLift"), Plaque + FVector(-5.6, 0.0, -15.0),
        NSLOCTEXT("RiverlightLaunchPursuit", "PlaqueLift", "G  Lift / land"), 14.5f, Cream);
    AddPlaqueText(*Stage, *Root, TEXT("LaunchPursuitStrike"), Plaque + FVector(-5.6, 0.0, -32.0),
        NSLOCTEXT("RiverlightLaunchPursuit", "PlaqueStrike", "J  Follow-up strike"), 14.5f, Cream);

    // Thin paired inlays point toward the partner while leaving the Academy's floor and meter marks visible.
    for (const double X : {-343.0, -168.0, 16.0})
    {
        for (const double EdgeY : {-107.0, 107.0})
        {
            AddBox(Brass, FVector(X, EdgeY - 5.0, 3.05), FVector(17.0, 2.7, 0.70), 34.0);
            AddBox(Brass, FVector(X, EdgeY + 5.0, 3.05), FVector(17.0, 2.7, 0.70), -34.0);
        }
    }
}
