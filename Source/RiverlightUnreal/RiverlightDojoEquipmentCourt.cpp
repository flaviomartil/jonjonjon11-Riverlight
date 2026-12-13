#include "RiverlightDojoEquipmentCourt.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/Color.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightEquipmentCourt, Log, All);

namespace RiverlightEquipmentCourt
{
    const FVector MeleeOrigin(330.0, -575.0, 100.0);
    const FVector MeleeTarget(590.0, -575.0, 126.0);
    const FVector PulseOrigin(315.0, 575.0, 100.0);
    const FVector PulseTarget(650.0, 575.0, 100.0);
}

namespace
{
    UInstancedStaticMeshComponent& Batch(AActor& Station, UStaticMesh& Cube, UMaterialInterface& Material,
        const TCHAR* Name, const TCHAR* Color, bool bShadow = false)
    {
        UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(&Station, Name);
        Station.AddInstanceComponent(Component);
        Component->SetupAttachment(Station.GetRootComponent());
        Component->SetMobility(EComponentMobility::Static);
        Component->SetStaticMesh(&Cube);
        Component->SetCollisionProfileName(TEXT("NoCollision"));
        Component->SetGenerateOverlapEvents(false);
        Component->SetCastShadow(bShadow);
        UMaterialInstanceDynamic* Tint = UMaterialInstanceDynamic::Create(&Material, Component);
        Tint->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FColor::FromHex(Color)));
        Tint->SetScalarParameterValue(TEXT("Roughness"), 0.84f);
        Component->SetMaterial(0, Tint);
        Component->RegisterComponent();
        return *Component;
    }

    void Place(UInstancedStaticMeshComponent& Batch, const FVector& Center, const FVector& Size, double Yaw = 0.0)
    {
        Batch.AddInstance(FTransform(FRotator(0.0, Yaw, 0.0), Center, Size / 100.0));
    }

    void AddSign(AActor& Station, UInstancedStaticMeshComponent& Stone, UInstancedStaticMeshComponent& Trim,
        const FVector& Center, const TCHAR* Name, const FText& NameText)
    {
        Place(Stone, Center, FVector(14.0, 150.0, 48.0));
        Place(Trim, Center + FVector(-8.0, 0.0, -17.0), FVector(3.0, 146.0, 4.0));
        for (const double Side : {-1.0, 1.0})
        {
            Place(Stone, FVector(Center.X, Center.Y + Side * 58.0, 46.0), FVector(12.0, 12.0, 92.0));
            Place(Stone, FVector(Center.X, Center.Y + Side * 58.0, 6.0), FVector(27.0, 30.0, 12.0));
        }

        UTextRenderComponent* Text = NewObject<UTextRenderComponent>(&Station, Name);
        Station.AddInstanceComponent(Text);
        Text->SetupAttachment(Station.GetRootComponent());
        Text->SetMobility(EComponentMobility::Static);
        Text->SetRelativeLocation(Center + FVector(-8.2, 0.0, 2.0));
        Text->SetRelativeRotation(FRotator(0.0, 180.0, 0.0));
        Text->SetHorizontalAlignment(EHTA_Center);
        Text->SetVerticalAlignment(EVRTA_TextCenter);
        Text->SetTextRenderColor(FColor(245, 232, 196));
        Text->SetWorldSize(15.5f);
        Text->SetText(NameText);
        Text->SetCastShadow(false);
        Text->RegisterComponent();
    }

    void MarkLane(UInstancedStaticMeshComponent& Pad, UInstancedStaticMeshComponent& Insets,
        const FVector& Origin, const FVector& Target, double Start, double End, bool bPulse)
    {
        const double Y = Origin.Y;
        Place(Pad, FVector((Start + End) * 0.5, Y, 1.3), FVector(End - Start, 176.0, 2.1));
        for (const double Side : {-1.0, 1.0})
        {
            Place(Insets, FVector((Start + End) * 0.5, Y + Side * 82.0, 2.7), FVector(End - Start - 8.0, 4.0, 0.6));
            Place(Insets, FVector(Origin.X, Y + Side * 17.0, 2.8), FVector(30.0, 6.0, 0.6));
        }
        for (const double X : {Start + 4.0, End - 4.0})
        {
            Place(Insets, FVector(X, Y, 2.7), FVector(4.0, 167.0, 0.6));
        }

        if (bPulse)
        {
            for (int32 Marker = 1; Marker <= 3; ++Marker)
            {
                const double X = Origin.X + 100.0 * Marker;
                for (const double Side : {-1.0, 1.0})
                {
                    Place(Insets, FVector(X, Y + Side * 73.0, 2.8), FVector(4.0, 17.0, 0.6));
                }
            }
            for (const double Radius : {37.0, 53.0})
            {
                for (int32 Segment = 0; Segment < 24; ++Segment)
                {
                    const double Degrees = Segment * 15.0;
                    const double Radians = FMath::DegreesToRadians(Degrees);
                    Place(Insets, FVector(Target.X + Radius * FMath::Cos(Radians), Y + Radius * FMath::Sin(Radians), 2.8),
                        FVector(Radius * 0.23, 3.2, 0.6), Degrees + 90.0);
                }
            }
        }
        else
        {
            for (const double Side : {-1.0, 1.0})
            {
                Place(Insets, FVector(Target.X + Side * 22.0, Y + 22.0, 2.8), FVector(60.0, 4.3, 0.6), -Side * 45.0);
                Place(Insets, FVector(Target.X + Side * 22.0, Y - 22.0, 2.8), FVector(60.0, 4.3, 0.6), Side * 45.0);
            }
        }
    }
}

void BuildRiverlightDojoEquipmentCourt(UWorld& World)
{
    using namespace RiverlightEquipmentCourt;
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Cube || !Material)
    {
        UE_LOG(LogRiverlightEquipmentCourt, Error, TEXT("Equipment court could not load the basic cube and material."));
        return;
    }

    AActor* Station = World.SpawnActor<AActor>(FVector::ZeroVector, FRotator::ZeroRotator);
    if (!Station)
    {
        return;
    }
    Station->Tags.Add(TEXT("RiverlightDojoEquipmentCourt"));
    USceneComponent* Root = NewObject<USceneComponent>(Station, TEXT("EquipmentCourtRoot"));
    Station->SetRootComponent(Root);
    Station->AddInstanceComponent(Root);
    Root->SetMobility(EComponentMobility::Static);
    Root->RegisterComponent();

    auto& SteelPad = Batch(*Station, *Cube, *Material, TEXT("SteelPracticePad"), TEXT("42585C"));
    auto& SteelInsets = Batch(*Station, *Cube, *Material, TEXT("TealPracticeMarks"), TEXT("8EBCBA"));
    auto& OchrePad = Batch(*Station, *Cube, *Material, TEXT("OchrePulsePad"), TEXT("98703F"));
    auto& OchreInsets = Batch(*Station, *Cube, *Material, TEXT("GoldPulseMarks"), TEXT("EBC486"));
    auto& Signboards = Batch(*Station, *Cube, *Material, TEXT("EquipmentCourtSigns"), TEXT("4D3C32"), true);

    MarkLane(SteelPad, SteelInsets, MeleeOrigin, MeleeTarget, 277.0, 653.0, false);
    MarkLane(OchrePad, OchreInsets, PulseOrigin, PulseTarget, 270.0, 710.0, true);
    AddSign(*Station, Signboards, SteelInsets, FVector(325.0, -729.0, 102.0), TEXT("BladePracticeSign"),
        NSLOCTEXT("RiverlightEquipmentCourt", "BladePractice", "Blade practice"));
    AddSign(*Station, Signboards, OchreInsets, FVector(325.0, 729.0, 102.0), TEXT("PulseGallerySign"),
        NSLOCTEXT("RiverlightEquipmentCourt", "PulseGallery", "Pulse gallery"));

    UE_LOG(LogRiverlightEquipmentCourt, Display,
        TEXT("Equipment court ready melee_origin=%s melee_target=%s melee_interval_cm=%.0f pulse_origin=%s pulse_target=%s pulse_interval_cm=%.0f scenery_collision=off"),
        *MeleeOrigin.ToCompactString(), *MeleeTarget.ToCompactString(), FVector::Dist2D(MeleeOrigin, MeleeTarget),
        *PulseOrigin.ToCompactString(), *PulseTarget.ToCompactString(), FVector::Distance(PulseOrigin, PulseTarget));
}
