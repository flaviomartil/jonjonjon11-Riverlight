#include "RiverlightPracticeFordScene.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/UObjectGlobals.h"

namespace
{
class FFordDressing
{
public:
    FFordDressing(AActor& InOwner, USceneComponent& InRoot, UStaticMesh& InCube, UMaterialInterface& InMaterial)
        : Owner(InOwner), Root(InRoot), Cube(InCube), Material(InMaterial)
    {
    }

    UInstancedStaticMeshComponent& Batch(const TCHAR* Name, const TCHAR* Color, float Roughness, bool bCastShadow = true)
    {
        auto* Mesh = NewObject<UInstancedStaticMeshComponent>(&Owner, FName(Name));
        Owner.AddInstanceComponent(Mesh);
        Mesh->SetupAttachment(&Root);
        Mesh->SetMobility(Root.GetMobility());
        Mesh->SetStaticMesh(&Cube);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetCastShadow(bCastShadow);
        if (auto* Tint = Mesh->CreateDynamicMaterialInstance(0, &Material))
        {
            Tint->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FColor::FromHex(Color)));
            Tint->SetScalarParameterValue(TEXT("Roughness"), Roughness);
        }
        Mesh->RegisterComponent();
        return *Mesh;
    }

    void Label(const TCHAR* Name, const FVector& Position, double Yaw)
    {
        auto* Text = NewObject<UTextRenderComponent>(&Owner, FName(Name));
        Owner.AddInstanceComponent(Text);
        Text->SetupAttachment(&Root);
        Text->SetMobility(Root.GetMobility());
        Text->SetRelativeLocationAndRotation(Position, FRotator(0, Yaw, 0));
        Text->SetHorizontalAlignment(EHTA_Center);
        Text->SetVerticalAlignment(EVRTA_TextCenter);
        Text->SetText(NSLOCTEXT("RiverlightPracticeFord", "BankControl", "E  SLUICE"));
        Text->SetTextRenderColor(FColor::FromHex(TEXT("F5E3AB")));
        Text->SetWorldSize(15.f);
        Text->SetCastShadow(false);
        Text->SetCanEverAffectNavigation(false);
        Text->RegisterComponent();
    }

    static void Box(UInstancedStaticMeshComponent& Mesh, const FVector& Position, const FVector& Size,
        const FRotator& Rotation = FRotator::ZeroRotator)
    {
        Mesh.AddInstance(FTransform(Rotation, Position, Size * 0.01));
    }

private:
    AActor& Owner;
    USceneComponent& Root;
    UStaticMesh& Cube;
    UMaterialInterface& Material;
};
}

void BuildRiverlightPracticeFordScene(AActor& Owner, USceneComponent& Root)
{
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Cube || !Material)
    {
        return;
    }

    FFordDressing Scene(Owner, Root, *Cube, *Material);
    auto& Mortar = Scene.Batch(TEXT("FordBedMortar"), TEXT("4D5D58"), 0.90f, false);
    auto& PaleStone = Scene.Batch(TEXT("FordPaleStone"), TEXT("9B9B83"), 0.87f);
    auto& MidStone = Scene.Batch(TEXT("FordMidStone"), TEXT("7F8876"), 0.89f);
    auto& DarkStone = Scene.Batch(TEXT("FordDarkStone"), TEXT("65746C"), 0.88f);
    auto& Recess = Scene.Batch(TEXT("FordDrainRecess"), TEXT("263C3C"), 0.72f);
    auto& Bronze = Scene.Batch(TEXT("FordBronzeTrim"), TEXT("BD9655"), 0.62f);
    auto& PaintedWood = Scene.Batch(TEXT("FordPaintedWood"), TEXT("2A5554"), 0.81f);

    // These shallow visuals cover the mat while CharacterMovement keeps its original floor.
    Scene.Box(Mortar, FVector(0, 0, 1.52), FVector(332, 242, 3.08));
    UInstancedStaticMeshComponent* BedColors[] = {&MidStone, &DarkStone, &PaleStone};
    for (int32 Row = 0; Row < 5; ++Row)
    {
        for (int32 Column = 0; Column < 4; ++Column)
        {
            auto& Stone = *BedColors[(Row + Column * 2) % UE_ARRAY_COUNT(BedColors)];
            Scene.Box(Stone, FVector(-131.2 + Row * 65.6, -89.7 + Column * 59.8, 3.02), FVector(64.4, 58.5, 0.32));
        }
    }

    for (int32 Side : {-1, 1})
    {
        for (int32 Joint = 0; Joint < 6; ++Joint)
        {
            const double X = -137.5 + Joint * 55.0;
            auto& Stone = Joint % 2 == 0 ? MidStone : DarkStone;
            Scene.Box(Stone, FVector(X, Side * 130.0, 11.0), FVector(53.5, 17.0, 22.0));
            Scene.Box(PaleStone, FVector(X, Side * 129.0, 23.5), FVector(54.4, 22.0, 5.0));
        }

        // Mark the banks without raising the route or adding a threshold.
        Scene.Box(PaleStone, FVector(Side * 171.0, 0, 2.98), FVector(9, 241, 0.42));
        Scene.Box(Bronze, FVector(Side * 172.0, 0, 3.25), FVector(1.5, 237, 0.26));

        const double GrateX = Side * 103.0;
        const double GrateY = Side * 113.2;
        Scene.Box(Recess, FVector(GrateX, GrateY, 13.0), FVector(53, 5.8, 24));
        for (int32 Rib = -2; Rib <= 2; ++Rib)
        {
            Scene.Box(Bronze, FVector(GrateX + Rib * 9.0, GrateY - Side * 3.2, 13.0), FVector(2.7, 2.5, 18.5));
        }
        Scene.Box(Bronze, FVector(GrateX, GrateY - Side * 3.2, 24.0), FVector(51, 3.0, 3.0));

        const FVector Control(Side * 205.0, Side * 139.0, 0);
        Scene.Box(PaleStone, Control + FVector(0, 0, 4), FVector(24, 49, 8));
        Scene.Box(PaintedWood, Control + FVector(0, 0, 28), FVector(13, 17, 51));
        Scene.Box(Bronze, Control + FVector(0, 0, 49), FVector(22, 39, 4));
        Scene.Box(PaintedWood, Control + FVector(0, 0, 66), FVector(7, 95, 30));
        Scene.Box(Bronze, Control + FVector(0, 0, 82), FVector(10, 98, 3.0));
        Scene.Label(Side < 0 ? TEXT("FordNearSluiceSign") : TEXT("FordFarSluiceSign"),
            Control + FVector(Side * 3.7, 0, 66), Side < 0 ? 180.0 : 0.0);
        Scene.Label(Side < 0 ? TEXT("FordNearSluiceReverse") : TEXT("FordFarSluiceReverse"),
            Control + FVector(-Side * 3.7, 0, 66), Side < 0 ? 0.0 : 180.0);
    }
}
