#include "RiverlightRuinGate.h"

#include "Algo/Reverse.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "KismetProceduralMeshLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PhysicsEngine/BodySetup.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
struct FStoneSection
{
    TArray<FVector> Positions;
    TArray<int32> Triangles;
    TArray<FVector> Normals;
    TArray<FVector2D> UVs;

    void AddFace(TArray<FVector> Face, const FVector& WantedNormal)
    {
        FVector Normal = FVector::CrossProduct(Face[2] - Face[0], Face[1] - Face[0]).GetSafeNormal();
        if (FVector::DotProduct(Normal, WantedNormal) < 0)
        {
            Algo::Reverse(Face);
            Normal = -Normal;
        }

        const FVector Along = (Face[1] - Face[0]).GetSafeNormal();
        const FVector Across = FVector::CrossProduct(Normal, Along);
        const int32 Start = Positions.Num();
        for (const FVector& Point : Face)
        {
            Positions.Add(Point);
            Normals.Add(Normal);
            UVs.Emplace(FVector::DotProduct(Point, Along) / 100, FVector::DotProduct(Point, Across) / 100);
        }
        for (int32 Index = 2; Index < Face.Num(); ++Index)
        {
            Triangles.Append({Start, Start + Index - 1, Start + Index});
        }
    }
};

UMaterialInstanceDynamic* Tint(UMaterialInterface* Base, UObject* Outer, const FLinearColor& Color)
{
    auto* Material = UMaterialInstanceDynamic::Create(Base, Outer);
    Material->SetVectorParameterValue(TEXT("Color"), Color);
    Material->SetScalarParameterValue(TEXT("Roughness"), 0.87f);
    return Material;
}
}

ARiverlightRuinGate::ARiverlightRuinGate()
{
    PrimaryActorTick.bCanEverTick = true;
    Stone = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Stone"));
    SetRootComponent(Stone);
    Stone->bUseComplexAsSimpleCollision = false;
    Stone->SetCollisionProfileName(TEXT("BlockAllDynamic"));

    static ConstructorHelpers::FObjectFinder<UMaterialInterface> StoneMaterial(
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> ChipMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
    Stone->SetMaterial(0, StoneMaterial.Object);
    SparkMesh = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("ReleaseFragments"));
    SparkMesh->SetupAttachment(Stone);
    SparkMesh->SetStaticMesh(ChipMesh.Object);
    SparkMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SparkMesh->SetCastShadow(false);
    Inlays = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("FrontInlays"));
    Inlays->SetupAttachment(Stone);
    Inlays->SetStaticMesh(ChipMesh.Object);
    Inlays->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Inlays->SetCastShadow(false);

    ReleaseLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("ReleaseLight"));
    ReleaseLight->SetupAttachment(Stone);
    ReleaseLight->SetLightColor(FLinearColor(1.0f, 0.62f, 0.22f));
    ReleaseLight->SetAttenuationRadius(400);
    ReleaseLight->SetCastShadows(false);
    ReleaseLight->SetVisibility(false);
}

void ARiverlightRuinGate::BeginPlay()
{
    Super::BeginPlay();
    UMaterialInterface* Base = Stone->GetMaterial(0);
    if (UMaterialInterface* WeatheredFace = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Riverlight/Art/SunlitRuin/Materials/M_RuinStone.M_RuinStone")))
    {
        Stone->SetMaterial(0, WeatheredFace);
    }
    else
    {
        Stone->SetMaterial(0, Tint(Base, this, FLinearColor(0.48f, 0.29f, 0.16f)));
    }
    Stone->SetMaterial(1, Tint(Base, this, FLinearColor(0.56f, 0.38f, 0.19f)));
    CutMaterial = Tint(Base, this, FLinearColor(0.13f, 0.055f, 0.024f));
    SparkMesh->SetMaterial(0, Tint(Base, this, FLinearColor(1.0f, 0.52f, 0.10f)));
    Inlays->SetMaterial(0, Tint(Base, this, FLinearColor(0.85f, 0.64f, 0.33f)));
    ResetGate();
}

void ARiverlightRuinGate::BuildIntactStone()
{
    // The convex profile gives the authored gate one closed exterior and one collision hull.
    const TArray<FVector2D> Profile = {
        {-190, 6}, {190, 6}, {190, 235}, {163, 308}, {79, 350},
        {-112, 331}, {-172, 287}, {-190, 244}
    };
    const FVector2D ProfileCenter(0, 155);
    TArray<FVector> Rings[4];
    TArray<FVector> Hull;
    for (int32 Ring = 0; Ring < 4; ++Ring)
    {
        const float Depth[] = {-31, -21, 21, 31};
        const float RimScale = (Ring == 0 || Ring == 3) ? 0.93f : 1.0f;
        for (const FVector2D& Corner : Profile)
        {
            const FVector2D Position = ProfileCenter + (Corner - ProfileCenter) * RimScale;
            const FVector Point(Depth[Ring], Position.X, Position.Y);
            Rings[Ring].Add(Point);
            Hull.Add(Point);
        }
    }

    FStoneSection Sections[2];
    Sections[0].AddFace(Rings[0], -FVector::ForwardVector);
    Sections[0].AddFace(Rings[3], FVector::ForwardVector);
    for (int32 Ring = 0; Ring < 3; ++Ring)
    {
        for (int32 Index = 0; Index < Profile.Num(); ++Index)
        {
            const int32 Next = (Index + 1) % Profile.Num();
            const FVector2D Radial = (Profile[Index] + Profile[Next]) * 0.5 - ProfileCenter;
            Sections[Ring == 1 ? 0 : 1].AddFace(
                {Rings[Ring][Index], Rings[Ring + 1][Index], Rings[Ring + 1][Next], Rings[Ring][Next]},
                FVector(0, Radial.X, Radial.Y));
        }
    }

    Stone->ClearAllMeshSections();
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Sections); ++Index)
    {
        const FStoneSection& Section = Sections[Index];
        Stone->CreateMeshSection_LinearColor(Index, Section.Positions, Section.Triangles, Section.Normals,
            Section.UVs, {}, {}, false);
    }
    Stone->SetCollisionConvexMeshes({Hull});
}

void ARiverlightRuinGate::BuildFrontInlays()
{
    Inlays->ClearInstances();
    const auto AddStroke = [this](const FVector2D& A, const FVector2D& B, double Width)
    {
        const FVector2D Center = (A + B) * 0.5;
        const FVector2D Shift = B - A;
        Inlays->AddInstance(FTransform(FQuat(FVector::ForwardVector, FMath::Atan2(Shift.Y, Shift.X)),
            FVector(-31.5, Center.X, Center.Y), FVector(0.024, Shift.Size() / 100, Width / 100)));
    };

    for (const double Side : {-1.0, 1.0})
    {
        AddStroke({Side * 153, 39}, {Side * 153, 254}, 5);
        AddStroke({Side * 141, 56}, {Side * 141, 205}, 3);
        AddStroke({Side * 44, 224}, {0, 269}, 5);
        AddStroke({Side * 44, 224}, {0, 179}, 5);
        AddStroke({Side * 25, 224}, {0, 249}, 3);
        AddStroke({Side * 25, 224}, {0, 199}, 3);
        AddStroke({Side * 61, 224}, {Side * 128, 224}, 4);
        AddStroke({Side * 91, 97}, {Side * 132, 97}, 3);
    }
    AddStroke({-130, 43}, {130, 43}, 5);
    AddStroke({-92, 293}, {94, 293}, 5);
}

void ARiverlightRuinGate::SplitInlays(const FVector& PlaneOrigin, const FVector& RetainBaseNormal)
{
    DetachedInlays = NewObject<UInstancedStaticMeshComponent>(this);
    AddInstanceComponent(DetachedInlays);
    DetachedInlays->SetupAttachment(Detached);
    DetachedInlays->SetStaticMesh(Inlays->GetStaticMesh());
    DetachedInlays->SetMaterial(0, Inlays->GetMaterial(0));
    DetachedInlays->SetCastShadow(false);
    DetachedInlays->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    DetachedInlays->RegisterComponent();

    TArray<FTransform> Retained;
    for (int32 Index = 0; Index < Inlays->GetInstanceCount(); ++Index)
    {
        FTransform Marking;
        Inlays->GetInstanceTransform(Index, Marking);
        const FVector Center = GetActorTransform().TransformPosition(Marking.GetLocation());
        const FVector Along = Marking.GetRotation().GetAxisY() * Marking.GetScale3D().Y * 50;
        const double Side = FVector::DotProduct(Center - PlaneOrigin, RetainBaseNormal);
        const double Extent = FMath::Abs(FVector::DotProduct(Along, RetainBaseNormal)) + 3;
        if (Side > Extent)
        {
            Retained.Add(Marking);
        }
        else if (Side < -Extent)
        {
            DetachedInlays->AddInstance(Marking);
        }
    }
    Inlays->ClearInstances();
    Inlays->AddInstances(Retained, false);
}

bool ARiverlightRuinGate::Cut(const FVector& PlaneOrigin, const FVector& PlaneNormal, const FVector& Contact,
    const FVector& SeamStart, const FVector& SeamEnd)
{
    if (IsCut() || FMath::Abs(PlaneNormal.Z) < 0.50)
    {
        return false;
    }

    const FVector Center = GetActorLocation();
    const double Height = -FVector::DotProduct(Center - PlaneOrigin, PlaneNormal) / PlaneNormal.Z;
    if (Height < 66 || Height > 275)
    {
        return false;
    }
    const FVector RetainBaseNormal = PlaneNormal.Z > 0 ? -PlaneNormal : PlaneNormal;
    for (const double EdgeY : {-190.0, 190.0})
    {
        const FVector Foot = Center + FVector(0, EdgeY, 24);
        if (FVector::DotProduct(Foot - PlaneOrigin, RetainBaseNormal) < 0)
        {
            return false;
        }
    }

    UProceduralMeshComponent* OtherHalf = nullptr;
    UKismetProceduralMeshLibrary::SliceProceduralMesh(Stone, PlaneOrigin, RetainBaseNormal, true, OtherHalf,
        EProcMeshSliceCapOption::CreateNewSectionForCap, CutMaterial);
    const FProcMeshSection* BaseCap = Stone->GetProcMeshSection(2);
    const FProcMeshSection* UpperCap = OtherHalf ? OtherHalf->GetProcMeshSection(2) : nullptr;
    if (!BaseCap || !UpperCap || BaseCap->ProcIndexBuffer.IsEmpty() || UpperCap->ProcIndexBuffer.IsEmpty()
        || OtherHalf->GetBodySetup()->AggGeom.ConvexElems.IsEmpty())
    {
        if (OtherHalf)
        {
            OtherHalf->DestroyComponent();
        }
        BuildIntactStone();
        UE_LOG(LogTemp, Warning, TEXT("Riverlight cut rolled back after cap/collision validation"));
        return false;
    }

    Detached = OtherHalf;
    AddInstanceComponent(Detached);
    SplitInlays(PlaneOrigin, RetainBaseNormal);
    Detached->AddWorldOffset(FVector(0, 0, 5));
    Detached->SetLinearDamping(0.36f);
    Detached->SetAngularDamping(1.25f);
    Detached->SetMassOverrideInKg(NAME_None, 180, true);
    Detached->SetSimulatePhysics(true);
    Detached->SetPhysicsLinearVelocity(FVector(-260, 255, 150));
    Detached->SetPhysicsAngularVelocityInDegrees(FVector(49, -34, 12));
    UpperInitial = Detached->GetComponentLocation();
    StartRelease(Contact, SeamStart, SeamEnd);
    UE_LOG(LogTemp, Display, TEXT("Riverlight cut accepted height_cm=%.2f normal=%s contact=%s cap_triangles=%d/%d convex=%d/%d sim=%d"),
        Height, *RetainBaseNormal.ToCompactString(), *Contact.ToCompactString(),
        BaseCap->ProcIndexBuffer.Num() / 3, UpperCap->ProcIndexBuffer.Num() / 3,
        Stone->GetBodySetup()->AggGeom.ConvexElems.Num(), Detached->GetBodySetup()->AggGeom.ConvexElems.Num(),
        Detached->IsSimulatingPhysics());
    return true;
}

void ARiverlightRuinGate::StartRelease(const FVector& Contact, const FVector& SeamStart, const FVector& SeamEnd)
{
    ReleaseAge = 0;
    ReleaseLight->SetWorldLocation(Contact - FVector(24, 0, 0));
    ReleaseLight->SetIntensity(2300);
    ReleaseLight->SetVisibility(true);
    FRandomStream Random(412);
    for (int32 Index = 0; Index < 28; ++Index)
    {
        const FVector Position = FMath::Lerp(SeamStart, SeamEnd, Index / 27.0) - FVector(5, 0, 0);
        const double Size = Random.FRandRange(0.018, 0.053);
        Sparks.Emplace(Random.VRand().Rotation(), Position, FVector(Size, Size, Size * 1.8));
        Velocities.Add(FVector(Random.FRandRange(-175, -50), Random.FRandRange(-100, 110), Random.FRandRange(20, 220)));
        SparkMesh->AddInstance(Sparks.Last(), true);
    }
}

void ARiverlightRuinGate::ResetGate()
{
    if (DetachedInlays)
    {
        DetachedInlays->DestroyComponent();
        DetachedInlays = nullptr;
    }
    if (Detached)
    {
        Detached->DestroyComponent();
        Detached = nullptr;
    }
    BuildIntactStone();
    BuildFrontInlays();
    SparkMesh->ClearInstances();
    Sparks.Reset();
    Velocities.Reset();
    ReleaseLight->SetVisibility(false);
    ReleaseAge = -1;
    bSettledLogged = false;
}

void ARiverlightRuinGate::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (ReleaseAge < 0)
    {
        return;
    }

    ReleaseAge += DeltaSeconds;
    if (ReleaseAge < 0.80)
    {
        ReleaseLight->SetIntensity(2300 * FMath::Square(FMath::Clamp(1 - ReleaseAge / 0.30f, 0.0f, 1.0f)));
        for (int32 Index = 0; Index < Sparks.Num(); ++Index)
        {
            Velocities[Index].Z -= 620 * DeltaSeconds;
            Sparks[Index].AddToTranslation(Velocities[Index] * DeltaSeconds);
            SparkMesh->UpdateInstanceTransform(Index, Sparks[Index], true, Index == Sparks.Num() - 1);
        }
    }
    else if (!Sparks.IsEmpty())
    {
        SparkMesh->ClearInstances();
        Sparks.Reset();
        Velocities.Reset();
        ReleaseLight->SetVisibility(false);
    }

    if (!bSettledLogged && ReleaseAge > 4.0 && Detached)
    {
        bSettledLogged = true;
        UE_LOG(LogTemp, Display, TEXT("Riverlight cut aftermath displacement_cm=%.2f piece_speed_cm_s=%.2f"),
            FVector::Distance(Detached->GetComponentLocation(), UpperInitial), Detached->GetPhysicsLinearVelocity().Size());
    }
}
