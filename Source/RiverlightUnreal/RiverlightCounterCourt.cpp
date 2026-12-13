#include "RiverlightCounterCourt.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
constexpr double OverlayHeight = 3.8;
constexpr double LaneHalfWidth = 117.0;

FVector AtMat(FVector Position)
{
    Position.Z = OverlayHeight;
    return Position;
}

void AddInlay(UInstancedStaticMeshComponent& Marks, const FVector& From, const FVector& To, double Width)
{
    const FVector Direction = To - From;
    const FVector Dimensions(Direction.Size2D(), Width, 0.45);
    Marks.AddInstance(FTransform(Direction.Rotation(), (From + To) * 0.5, Dimensions / 100.0), true);
}

void AddStance(UInstancedStaticMeshComponent& Marks, const FVector& Anchor)
{
    Marks.ClearInstances();
    for (double XSign : {-1.0, 1.0})
    {
        for (double YSign : {-1.0, 1.0})
        {
            const FVector Corner = Anchor + FVector(48.0 * XSign, 45.0 * YSign, 0);
            AddInlay(Marks, Corner, Corner - FVector(22.0 * XSign, 0, 0), 3.6);
            AddInlay(Marks, Corner, Corner - FVector(0, 22.0 * YSign, 0), 3.6);
        }
    }
}
}

ARiverlightCounterCourt::ARiverlightCounterCourt()
{
    PrimaryActorTick.bCanEverTick = false;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("CounterCourtRoot")));

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> BaseMaterial(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    StudentMarks = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("StudentMarks"));
    TutorMarks = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("TutorMarks"));
    AttackLane = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("AttackLane"));
    for (auto* Marks : {StudentMarks.Get(), TutorMarks.Get(), AttackLane.Get()})
    {
        Marks->SetupAttachment(GetRootComponent());
        Marks->SetMobility(EComponentMobility::Movable);
        Marks->SetStaticMesh(Cube.Object);
        Marks->SetMaterial(0, BaseMaterial.Object);
        Marks->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Marks->SetGenerateOverlapEvents(false);
        Marks->SetCanEverAffectNavigation(false);
        Marks->SetCastShadow(false);
        Marks->SetVisibility(false);
    }
}

void ARiverlightCounterCourt::BeginPlay()
{
    Super::BeginPlay();
    const auto Tint = [](UInstancedStaticMeshComponent& Marks, const TCHAR* Hex)
    {
        if (auto* Material = Marks.CreateDynamicMaterialInstance(0))
        {
            Material->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FColor::FromHex(Hex)));
            Material->SetScalarParameterValue(TEXT("Roughness"), 0.8f);
        }
    };
    Tint(*StudentMarks, TEXT("95DCD2"));
    Tint(*TutorMarks, TEXT("EDB58D"));
    Tint(*AttackLane, TEXT("FF9870"));

    RebuildStances();
    RebuildTelegraph();
    UpdateVisibility();
}

void ARiverlightCounterCourt::SetLessonVisible(bool bVisible)
{
    bLessonVisible = bVisible;
    if (!bVisible)
    {
        bTelegraphVisible = false;
    }
    UpdateVisibility();
}

void ARiverlightCounterCourt::SetStanceAnchors(FVector Student, FVector Tutor)
{
    Student = AtMat(Student);
    Tutor = AtMat(Tutor);
    if (!Student.ContainsNaN() && !Tutor.ContainsNaN() && (!StudentAnchor.Equals(Student) || !TutorAnchor.Equals(Tutor)))
    {
        StudentAnchor = Student;
        TutorAnchor = Tutor;
        if (HasActorBegunPlay())
        {
            RebuildStances();
        }
    }
}

void ARiverlightCounterCourt::SetTelegraph(FVector Origin, FVector End, bool bVisible, double HeightCm)
{
    Origin = AtMat(Origin);
    End = AtMat(End);
    Origin.Z += HeightCm;
    End.Z += HeightCm;
    bTelegraphVisible = bVisible && !Origin.ContainsNaN() && !End.ContainsNaN() && FVector::DistSquared2D(Origin, End) >= FMath::Square(32.0);
    if (bTelegraphVisible && (!Origin.Equals(LaneOrigin, 0.1) || !End.Equals(LaneEnd, 0.1)))
    {
        LaneOrigin = Origin;
        LaneEnd = End;
        if (HasActorBegunPlay())
        {
            RebuildTelegraph();
        }
    }
    UpdateVisibility();
}

void ARiverlightCounterCourt::RebuildStances()
{
    AddStance(*StudentMarks, AtMat(StudentAnchor));
    AddStance(*TutorMarks, AtMat(TutorAnchor));
}

void ARiverlightCounterCourt::RebuildTelegraph()
{
    AttackLane->ClearInstances();
    const FVector Delta = LaneEnd - LaneOrigin;
    if (Delta.IsNearlyZero())
    {
        return;
    }

    const FVector Forward = Delta.GetSafeNormal2D();
    const FVector Across(-Forward.Y, Forward.X, 0);
    const FVector Lift(0, 0, 0.55);
    // Two broken rails leave the floor open. The arrowheads point along the committed attack bearing.
    for (double Side : {-1.0, 1.0})
    {
        const FVector EdgeOffset = Across * (Side * LaneHalfWidth) + Lift;
        for (int32 Dash = 0; Dash < 4; ++Dash)
        {
            const double Start = 0.10 + Dash * 0.205;
            AddInlay(*AttackLane, LaneOrigin + EdgeOffset + Delta * Start,
                LaneOrigin + EdgeOffset + Delta * (Start + 0.12), 4.2);
        }
        for (double Fraction : {0.42, 0.73})
        {
            const FVector Tip = LaneOrigin + Delta * Fraction + Lift;
            AddInlay(*AttackLane, Tip - Forward * 18.0 + Across * (Side * 15.0), Tip, 3.8);
        }
    }
}

void ARiverlightCounterCourt::UpdateVisibility()
{
    StudentMarks->SetVisibility(bLessonVisible);
    TutorMarks->SetVisibility(bLessonVisible);
    AttackLane->SetVisibility(bLessonVisible && bTelegraphVisible);
}
