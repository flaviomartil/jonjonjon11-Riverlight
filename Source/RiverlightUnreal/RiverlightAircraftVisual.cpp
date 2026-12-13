#include "RiverlightAircraftVisual.h"

#include "Algo/Reverse.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Containers/ArrayView.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/Color.h"
#include "Math/RotationMatrix.h"
#include "ProceduralMeshComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightAircraftVisual, Log, All);

namespace
{
    struct FSurface
    {
        TArray<FVector> Positions;
        TArray<int32> Triangles;
        TArray<FVector> Normals;
        TArray<FVector2D> UVs;

        void Face(TArray<FVector> Polygon, const FVector& Outward)
        {
            FVector Normal = FVector::CrossProduct(Polygon[2] - Polygon[0], Polygon[1] - Polygon[0]).GetSafeNormal();
            if (FVector::DotProduct(Normal, Outward) < 0.0)
            {
                Algo::Reverse(Polygon);
                Normal = -Normal;
            }

            const FVector Along = (Polygon[1] - Polygon[0]).GetSafeNormal();
            const FVector Across = FVector::CrossProduct(Normal, Along);
            const int32 Start = Positions.Num();
            for (const FVector& Vertex : Polygon)
            {
                Positions.Add(Vertex);
                Normals.Add(Normal);
                UVs.Emplace(FVector::DotProduct(Along, Vertex) / 100.0, FVector::DotProduct(Across, Vertex) / 100.0);
            }
            for (int32 Vertex = 2; Vertex < Polygon.Num(); ++Vertex)
            {
                Triangles.Append({Start, Start + Vertex - 1, Start + Vertex});
            }
        }
    };

    struct FSection
    {
        double X;
        double Height;
        double HalfWidth;
        double HalfHeight;

        FVector Point(double Angle) const
        {
            return FVector(X, HalfWidth * FMath::Cos(Angle), Height + HalfHeight * FMath::Sin(Angle));
        }
    };

    void Loft(FSurface& Upper, FSurface& Lower, TConstArrayView<FSection> Sections)
    {
        constexpr int32 Segments = 24;
        constexpr double Step = UE_DOUBLE_TWO_PI / Segments;
        TArray<FVector> Tail;
        TArray<FVector> Nose;
        for (int32 Segment = 0; Segment < Segments; ++Segment)
        {
            const double First = Step * Segment;
            const double Next = Step * (Segment + 1);
            const double Mid = (First + Next) * 0.5;
            const FVector Outward(0.0, FMath::Cos(Mid), FMath::Sin(Mid));
            Tail.Add(Sections[0].Point(First));
            Nose.Add(Sections.Last().Point(First));
            FSurface& Surface = Outward.Z < -0.38 ? Lower : Upper;
            for (int32 Ring = 1; Ring < Sections.Num(); ++Ring)
            {
                const FSection& Back = Sections[Ring - 1];
                const FSection& Front = Sections[Ring];
                Surface.Face({Back.Point(First), Front.Point(First), Front.Point(Next), Back.Point(Next)}, Outward);
            }
        }
        Lower.Face(MoveTemp(Tail), -FVector::ForwardVector);
        Upper.Face(MoveTemp(Nose), FVector::ForwardVector);
    }

    void Extrude(FSurface& Surface, const TArray<FVector>& Outline, const FVector& Thickness)
    {
        FVector Center = FVector::ZeroVector;
        TArray<FVector> OtherSide;
        for (const FVector& Point : Outline)
        {
            Center += Point;
            OtherSide.Add(Point + Thickness);
        }
        Center /= Outline.Num();
        Surface.Face(Outline, -Thickness);
        Surface.Face(OtherSide, Thickness);
        for (int32 Segment = 0; Segment < Outline.Num(); ++Segment)
        {
            const int32 Next = (Segment + 1) % Outline.Num();
            Surface.Face({Outline[Segment], Outline[Next], OtherSide[Next], OtherSide[Segment]},
                (Outline[Segment] + Outline[Next]) * 0.5 - Center);
        }
    }

    void Duct(FSurface& Housing, FSurface& Lip, FSurface& Throat, const FVector& Center)
    {
        constexpr int32 Segments = 36;
        for (int32 Segment = 0; Segment < Segments; ++Segment)
        {
            const double A = UE_DOUBLE_TWO_PI * Segment / Segments;
            const double B = UE_DOUBLE_TWO_PI * (Segment + 1) / Segments;
            const double Mid = (A + B) * 0.5;
            const FVector AlongA(FMath::Cos(A), FMath::Sin(A), 0.0);
            const FVector AlongB(FMath::Cos(B), FMath::Sin(B), 0.0);
            const FVector Outward(FMath::Cos(Mid), FMath::Sin(Mid), 0.0);
            const FVector BottomA = Center + AlongA * 29.0 - FVector(0.0, 0.0, 10.0);
            const FVector BottomB = Center + AlongB * 29.0 - FVector(0.0, 0.0, 10.0);
            const FVector ShoulderA = Center + AlongA * 34.0 + FVector(0.0, 0.0, 6.0);
            const FVector ShoulderB = Center + AlongB * 34.0 + FVector(0.0, 0.0, 6.0);
            const FVector RimA = Center + AlongA * 31.0 + FVector(0.0, 0.0, 13.0);
            const FVector RimB = Center + AlongB * 31.0 + FVector(0.0, 0.0, 13.0);
            const FVector InletA = Center + AlongA * 22.0 + FVector(0.0, 0.0, 11.0);
            const FVector InletB = Center + AlongB * 22.0 + FVector(0.0, 0.0, 11.0);
            const FVector InsideA = Center + AlongA * 21.0 - FVector(0.0, 0.0, 9.5);
            const FVector InsideB = Center + AlongB * 21.0 - FVector(0.0, 0.0, 9.5);
            Housing.Face({BottomA, BottomB, ShoulderB, ShoulderA}, Outward);
            Housing.Face({BottomA, InsideA, InsideB, BottomB}, -FVector::UpVector);
            Lip.Face({ShoulderA, ShoulderB, RimB, RimA}, Outward + FVector::UpVector);
            Lip.Face({RimA, RimB, InletB, InletA}, FVector::UpVector);
            Throat.Face({InletA, InletB, InsideB, InsideA}, -Outward);
        }
    }

    UMaterialInstanceDynamic* Paint(UObject& Owner, UMaterialInterface& Base, const TCHAR* Srgb, float Roughness)
    {
        UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(&Base, &Owner);
        Material->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FColor::FromHex(Srgb)));
        Material->SetScalarParameterValue(TEXT("Roughness"), Roughness);
        return Material;
    }

    UInstancedStaticMeshComponent& Batch(AActor& Owner, USceneComponent& Root, UStaticMesh& Mesh,
        UMaterialInterface& Base, const TCHAR* Name, const TCHAR* Color, float Roughness = 0.68f)
    {
        UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(&Owner, Name);
        Owner.AddInstanceComponent(Component);
        Component->SetupAttachment(&Root);
        Component->SetMobility(EComponentMobility::Movable);
        Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Component->SetGenerateOverlapEvents(false);
        Component->SetStaticMesh(&Mesh);
        Component->SetMaterial(0, Paint(*Component, Base, Color, Roughness));
        Component->RegisterComponent();
        return *Component;
    }

    void Place(UInstancedStaticMeshComponent& Batch, const FVector& Position, const FVector& Size,
        const FRotator& Rotation = FRotator::ZeroRotator)
    {
        Batch.AddInstance(FTransform(Rotation, Position, Size / 100.0));
    }

    void Tube(UInstancedStaticMeshComponent& Batch, const FVector& Start, const FVector& End, double Width)
    {
        const FVector Run = End - Start;
        Place(Batch, (Start + End) * 0.5, FVector(Width, Width, Run.Length()),
            FRotationMatrix::MakeFromZ(Run.GetSafeNormal()).Rotator());
    }

    void BuildSkin(UProceduralMeshComponent& Component, UMaterialInterface& Material)
    {
        FSurface Ivory;
        FSurface Keel;
        FSurface Copper;
        FSurface Glass;
        constexpr FSection Body[] = {{-171, 8, 10, 7}, {-147, 7, 19, 11}, {-104, 5, 34, 15}, {-48, 4, 43, 21},
            {17, 4, 47, 23}, {79, 4, 43, 22}, {121, 5, 34, 18}, {153, 5, 22, 13}, {169, 5, 9, 7}};
        constexpr FSection Cockpit[] = {{-59, 17, 13, 8}, {-34, 28, 22, 15}, {-1, 36, 25, 21}, {37, 38, 25, 20},
            {73, 31, 23, 16}, {105, 24, 15, 8}, {117, 20, 8, 5}};
        Loft(Ivory, Keel, Body);
        Loft(Glass, Glass, Cockpit);

        for (const double Side : {-1.0, 1.0})
        {
            Extrude(Ivory, {FVector(91, Side * 30, 1), FVector(40, Side * 83, -2), FVector(-45, Side * 105, -5),
                FVector(-89, Side * 99, -5), FVector(-109, Side * 33, 2)}, FVector(0, 0, 10));
            Extrude(Copper, {FVector(37, Side * 79, -1), FVector(5, Side * 111, -5), FVector(-63, Side * 114, -5),
                FVector(-72, Side * 93, -2)}, FVector(0, 0, 11));
            Extrude(Ivory, {FVector(-113, Side * 14, 9), FVector(-119, Side * 71, 13), FVector(-155, Side * 76, 13),
                FVector(-165, Side * 16, 9)}, FVector(0, 0, 6));
            Extrude(Copper, {FVector(-114, Side * 50, 16), FVector(-141, Side * 67, 52), FVector(-159, Side * 71, 50),
                FVector(-160, Side * 57, 17)}, FVector(0, Side * 6, 0));
            Duct(Copper, Ivory, Keel, FVector(12, Side * 107, 0));
        }

        struct FPaintedSection
        {
            const FSurface& Surface;
            const TCHAR* Color;
            float Roughness;
        };
        const FPaintedSection Sections[] = {{Ivory, TEXT("F5E8C6"), 0.48f}, {Keel, TEXT("40565B"), 0.63f},
            {Copper, TEXT("D8774B"), 0.49f}, {Glass, TEXT("274C5C"), 0.23f}};
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Sections); ++Index)
        {
            const FPaintedSection& Section = Sections[Index];
            const FSurface& Surface = Section.Surface;
            Component.CreateMeshSection_LinearColor(Index, Surface.Positions, Surface.Triangles, Surface.Normals,
                Surface.UVs, {}, {}, false);
            Component.SetMaterial(Index, Paint(Component, Material, Section.Color, Section.Roughness));
        }
    }
}

void BuildRiverlightAircraftVisual(AActor& Owner, USceneComponent& VisualRoot)
{
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Cube || !Cylinder || !Sphere || !Material)
    {
        UE_LOG(LogRiverlightAircraftVisual, Error, TEXT("Aircraft visual could not load the Unreal basic shapes and surface material."));
        return;
    }

    UProceduralMeshComponent* Skin = NewObject<UProceduralMeshComponent>(&Owner, TEXT("CraftSkin"));
    Owner.AddInstanceComponent(Skin);
    Skin->SetupAttachment(&VisualRoot);
    Skin->SetMobility(EComponentMobility::Movable);
    Skin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Skin->SetGenerateOverlapEvents(false);
    BuildSkin(*Skin, *Material);
    Skin->RegisterComponent();

    auto& Alloy = Batch(Owner, VisualRoot, *Cylinder, *Material, TEXT("CraftAlloy"), TEXT("596766"), 0.4f);
    auto& Dark = Batch(Owner, VisualRoot, *Cylinder, *Material, TEXT("CraftGearAndEmitter"), TEXT("303E44"));
    auto& Vanes = Batch(Owner, VisualRoot, *Cube, *Material, TEXT("CraftLiftVanes"), TEXT("6D8888"), 0.55f);
    auto& Markings = Batch(Owner, VisualRoot, *Cube, *Material, TEXT("CraftIvoryStriping"), TEXT("F1DDB5"));
    auto& Copper = Batch(Owner, VisualRoot, *Cube, *Material, TEXT("CraftCopperStriping"), TEXT("D8774B"));
    auto& Cooling = Batch(Owner, VisualRoot, *Cube, *Material, TEXT("CraftCoolingSlots"), TEXT("365158"));
    auto& Cyan = Batch(Owner, VisualRoot, *Sphere, *Material, TEXT("CraftCyanIndicator"), TEXT("77D4D1"), 0.28f);
    auto& Coral = Batch(Owner, VisualRoot, *Sphere, *Material, TEXT("CraftPortIndicator"), TEXT("F58C70"), 0.28f);

    for (const double Side : {-1.0, 1.0})
    {
        const double Skid = Side * 51.0;
        Tube(Dark, FVector(-104, Skid, -49), FVector(107, Skid, -49), 11.0);
        Tube(Dark, FVector(101, Skid, -49), FVector(121, Skid, -35), 11.0);
        Tube(Alloy, FVector(-66, Side * 32, -4), FVector(-55, Skid, -47), 9.0);
        Tube(Alloy, FVector(65, Side * 34, -6), FVector(62, Skid, -47), 9.0);

        for (int32 Blade = 0; Blade < 5; ++Blade)
        {
            const double Degrees = Blade * 72.0 + Side * 14.0;
            const double Angle = FMath::DegreesToRadians(Degrees);
            Place(Vanes, FVector(12 + 10.0 * FMath::Cos(Angle), Side * 107.0 + 10.0 * FMath::Sin(Angle), 2.0),
                FVector(20.0, 6.0, 2.7), FRotator(0.0, Degrees + 15.0, Side * 12.0));
        }
        Place(Dark, FVector(12, Side * 107, 1), FVector(10, 10, 12));
        Place(Cyan, FVector(12, Side * 107, 8), FVector(9, 9, 5));
        Place(Side < 0.0 ? Coral : Cyan, FVector(9, Side * 137, 12), FVector(8, 6, 5));

        for (int32 Stripe = 0; Stripe < 3; ++Stripe)
        {
            Place(Markings, FVector(-67.0 + Stripe * 9.0, Side * 92.0, 9.0), FVector(4.0, 19.0, 1.6),
                FRotator(0.0, -Side * 25.0, 0.0));
            Place(Cooling, FVector(-93.0 - Stripe * 5.0, Side * 20.0, 19.0), FVector(2.4, 16.0, 1.8),
                FRotator(0.0, Side * 9.0, 0.0));
        }
        Place(Copper, FVector(-80, Side * 28.5, 20), FVector(10, 5, 2.6), FRotator(0.0, -Side * 16.0, 0.0));
    }

    Tube(Dark, FVector(109, 0, -11), FVector(171, 0, -21), 18.0);
    Tube(Alloy, FVector(162, 0, -20), FVector(173, 0, -21), 21.0);
    Place(Cyan, FVector(173.6, 0, -21), FVector(3.0, 13.2, 13.2));
    Place(Coral, FVector(-170.8, 0, 8), FVector(4.0, 10.0, 6.0));
    UE_LOG(LogRiverlightAircraftVisual, Display, TEXT("Aircraft skin ready layout=coastal_lift_duet collision=off muzzle_local_cm=(174,0,-21)"));
}
