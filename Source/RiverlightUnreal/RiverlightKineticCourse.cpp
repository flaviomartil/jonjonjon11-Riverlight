#include "RiverlightKineticCourse.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/SpringArmComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/Color.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightKineticCourse, Log, All);

namespace RiverlightKineticCourse
{
    const FBox JumpStep(FVector(-700, 182, 0), FVector(-534, 352, 145));
    const TCHAR* const JumpStepName = TEXT("KineticJumpStep");
    const FBox RunWall(FVector(-1000, 152, 0), FVector(-930, 750, 355));
    const FBox ClimbBlock(FVector(-763, 551, 0), FVector(-576, 739, 285));

    UMaterialInterface* AcademySurface(const TCHAR* Name)
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverlight/Art/Academy/Materials/%s.%s"), Name, Name);
        return LoadObject<UMaterialInterface>(nullptr, *Path, nullptr, LOAD_NoWarn);
    }

    struct FCourseGeometry
    {
        FCourseGeometry(AActor& InStage, UStaticMesh& InCube, UMaterialInterface& InBasicMaterial)
            : Stage(InStage), Cube(InCube), BasicMaterial(InBasicMaterial)
        {
            Root = NewObject<USceneComponent>(&Stage, TEXT("KineticCourseRoot"));
            Stage.SetRootComponent(Root);
            Stage.AddInstanceComponent(Root);
            Root->SetMobility(EComponentMobility::Static);
            Root->RegisterComponent();
        }

        void Solid(const TCHAR* Name, const FBox& Bounds, const TCHAR* Color, UMaterialInterface* Surface,
            FName SurfaceTag = NAME_None)
        {
            auto* Mesh = NewObject<UStaticMeshComponent>(&Stage, Name);
            Configure(*Mesh, Color, Surface);
            Mesh->SetCollisionProfileName(TEXT("BlockAll"));
            if (!SurfaceTag.IsNone())
            {
                Mesh->ComponentTags.Add(SurfaceTag);
            }
            Mesh->SetRelativeTransform(FTransform(FQuat::Identity, Bounds.GetCenter(), Bounds.GetSize() / 100.0));
            Mesh->RegisterComponent();
            UE_LOG(LogRiverlightKineticCourse, Display,
                TEXT("Riverlight kinetic course event=solid id=%s tag=%s min_x_cm=%.0f max_x_cm=%.0f min_y_cm=%.0f max_y_cm=%.0f top_z_cm=%.0f"),
                Name, *SurfaceTag.ToString(), Bounds.Min.X, Bounds.Max.X, Bounds.Min.Y, Bounds.Max.Y, Bounds.Max.Z);
        }

        UInstancedStaticMeshComponent& Finish(const TCHAR* Name, const TCHAR* Color,
            UMaterialInterface* Surface = nullptr, bool bShadow = false)
        {
            auto* Batch = NewObject<UInstancedStaticMeshComponent>(&Stage, Name);
            Configure(*Batch, Color, Surface);
            Batch->SetCollisionProfileName(TEXT("NoCollision"));
            Batch->SetCastShadow(bShadow);
            Batch->RegisterComponent();
            return *Batch;
        }

        void Label(const TCHAR* Name, const FText& Words, const FVector& At, double Yaw, float Height)
        {
            auto* Text = NewObject<UTextRenderComponent>(&Stage, Name);
            Stage.AddInstanceComponent(Text);
            Text->SetupAttachment(Root);
            Text->SetMobility(EComponentMobility::Static);
            Text->SetRelativeLocation(At);
            Text->SetRelativeRotation(FRotator(0, Yaw, 0));
            Text->SetHorizontalAlignment(EHTA_Center);
            Text->SetVerticalAlignment(EVRTA_TextCenter);
            Text->SetTextRenderColor(FColor(244, 238, 218));
            Text->SetWorldSize(Height);
            Text->SetText(Words);
            Text->SetCastShadow(false);
            Text->RegisterComponent();
        }

    private:
        void Configure(UStaticMeshComponent& Mesh, const TCHAR* Color, UMaterialInterface* Surface)
        {
            Stage.AddInstanceComponent(&Mesh);
            Mesh.SetupAttachment(Root);
            Mesh.SetMobility(EComponentMobility::Static);
            Mesh.SetStaticMesh(&Cube);
            Mesh.SetGenerateOverlapEvents(false);
            UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Surface ? Surface : &BasicMaterial, &Mesh);
            if (Material)
            {
                const FLinearColor Paint = FLinearColor::FromSRGBColor(FColor::FromHex(Color));
                Material->SetVectorParameterValue(Surface ? TEXT("Tint") : TEXT("Color"), Paint);
                Mesh.SetMaterial(0, Material);
            }
        }

        AActor& Stage;
        UStaticMesh& Cube;
        UMaterialInterface& BasicMaterial;
        USceneComponent* Root = nullptr;
    };

    void Place(UInstancedStaticMeshComponent& Batch, const FVector& Center, const FVector& Size,
        const FRotator& Rotation = FRotator::ZeroRotator)
    {
        Batch.AddInstance(FTransform(Rotation, Center, Size / 100.0));
    }

    void Line(UInstancedStaticMeshComponent& Batch, const FVector& Start, const FVector& End, double Width)
    {
        const FVector Delta = End - Start;
        Place(Batch, (Start + End) * 0.5, FVector(Delta.Size(), Width, 0.8), Delta.Rotation());
    }

    void FloorArrow(UInstancedStaticMeshComponent& Batch, const FVector& Tip, const FVector& Forward)
    {
        const FVector Side(-Forward.Y, Forward.X, 0);
        Line(Batch, Tip - Forward * 58, Tip, 4);
        Line(Batch, Tip - Forward * 23 + Side * 18, Tip, 4);
        Line(Batch, Tip - Forward * 23 - Side * 18, Tip, 4);
    }
}

double ResolveRiverlightKineticEntryShoulder(const USpringArmComponent& Boom)
{
    using namespace RiverlightKineticCourse;
    const FVector Position = Boom.GetOwner()->GetActorLocation();
    const double Shoulder = Boom.SocketOffset.Y;
    // The entry-side skirt is open beside the plinth. Leave the jump face and elevated views to the normal arm.
    if (Position.X < JumpStep.Max.X || Position.X > JumpStep.Max.X + 180.0 ||
        Position.Y < JumpStep.Min.Y - 150.0 || Position.Y >= JumpStep.Min.Y || Position.Z >= JumpStep.Max.Z)
    {
        return Shoulder;
    }

    const FRotator Aim = Boom.GetTargetRotation();
    const FVector Origin = Boom.GetComponentLocation() + Boom.TargetOffset;
    const FVector Centered = Origin - Aim.Vector() * Boom.TargetArmLength
        + Aim.RotateVector(FVector(Boom.SocketOffset.X, 0, Boom.SocketOffset.Z));
    const FVector ShoulderAxis = Aim.RotateVector(FVector::RightVector);
    const FCollisionQueryParams Params(SCENE_QUERY_STAT(KineticEntryCamera), false, Boom.GetOwner());
    // Start adjusting before the next grounded step can put the stock probe against the corner.
    const FCollisionShape Probe = FCollisionShape::MakeSphere(Boom.ProbeSize + 14.f);
    const auto Sweep = [&](double Side)
    {
        FHitResult Hit;
        Boom.GetWorld()->SweepSingleByChannel(Hit, Origin, Centered + ShoulderAxis * Side,
            FQuat::Identity, Boom.ProbeChannel, Probe, Params);
        return Hit;
    };

    const UPrimitiveComponent* Blocker = Sweep(Shoulder).GetComponent();
    static const FName Plinth(JumpStepName);
    if (!Blocker || Blocker->GetFName() != Plinth || Sweep(0.0).bBlockingHit)
    {
        return Shoulder;
    }

    // Retain as much of the normal shoulder offset as the clear sweep permits.
    double Clear = 0.0;
    double Blocked = 1.0;
    for (int32 Attempt = 0; Attempt < 5; ++Attempt)
    {
        const double Fraction = (Clear + Blocked) * 0.5;
        if (Sweep(Shoulder * Fraction).bBlockingHit)
        {
            Blocked = Fraction;
        }
        else
        {
            Clear = Fraction;
        }
    }
    return Shoulder * Clear;
}

AActor* BuildRiverlightKineticCourse(UWorld& World)
{
    using namespace RiverlightKineticCourse;

    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UMaterialInterface* BasicMaterial = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Cube || !BasicMaterial)
    {
        UE_LOG(LogRiverlightKineticCourse, Error, TEXT("Riverlight kinetic course failed to load the basic cube and material."));
        return nullptr;
    }

    AActor* Stage = World.SpawnActor<AActor>();
    if (!Stage)
    {
        return nullptr;
    }
    Stage->Tags.Add(TEXT("RiverlightKineticCourse"));
    FCourseGeometry Course(*Stage, *Cube, *BasicMaterial);
    UMaterialInterface* Stone = AcademySurface(TEXT("M_AcademyStone"));
    UMaterialInterface* Timber = AcademySurface(TEXT("M_AcademyTimber"));
    UMaterialInterface* Glow = AcademySurface(TEXT("M_AcademyGuide"));
    Course.Solid(JumpStepName, JumpStep, TEXT("777A70"), Stone);
    Course.Solid(TEXT("KineticRunWall"), RunWall, TEXT("697B78"), Stone, TEXT("RiverlightWallRun"));
    Course.Solid(TEXT("KineticClimbBlock"), ClimbBlock, TEXT("737D77"), Stone, TEXT("RiverlightWallClimb"));

    auto& Deck = Course.Finish(TEXT("KineticTimberTreads"), TEXT("9C7954"), Timber);
    auto& Dark = Course.Finish(TEXT("KineticSeamChannels"), TEXT("203235"));
    auto& Brass = Course.Finish(TEXT("KineticEdging"), TEXT("AE8756"));
    auto& Guide = Course.Finish(TEXT("KineticRecessedGuides"), TEXT("59DAE4"), Glow);
    for (int32 Slat = 0; Slat < 7; ++Slat)
    {
        const double StepY = JumpStep.Min.Y + 13.0 + 24.0 * Slat;
        const double ClimbY = ClimbBlock.Min.Y + 14.0 + 27.0 * Slat;
        Place(Deck, FVector(JumpStep.GetCenter().X, StepY, JumpStep.Max.Z + 0.45), FVector(162, 22.8, 0.9));
        Place(Deck, FVector(ClimbBlock.GetCenter().X, ClimbY, ClimbBlock.Max.Z + 0.45), FVector(183, 26, 0.9));
    }
    Place(Brass, FVector(-533.55, 267, 143.4), FVector(1, 170, 4.5));
    Place(Dark, FVector(-533.55, 267, 60), FVector(1, 151, 9));
    Place(Guide, FVector(-532.85, 267, 60), FVector(0.5, 142, 3));

    // The two faces are solid, smooth surfaces. The trim and all waymarks are nonblocking.
    for (int32 Panel = 0; Panel < 6; ++Panel)
    {
        const double Y = 202.0 + 99.0 * Panel;
        Place(Dark, FVector(-929.6, Y, 159), FVector(0.8, 91, 13));
        Place(Guide, FVector(-929, Y, 159), FVector(0.5, 83, 3.5));
        Place(Dark, FVector(-929.5, Y + 48, 186), FVector(0.9, 2.5, 236));
        Place(Brass, FVector(-929.3, Y, 341), FVector(1, 91, 4));
    }
    for (const double Y : {568.0, 722.0})
    {
        Place(Dark, FVector(-763.5, Y, 150), FVector(0.9, 11, 224));
        Place(Guide, FVector(-764.15, Y, 150), FVector(0.5, 3.5, 214));
    }
    Place(Brass, FVector(-763.5, 645, 282.5), FVector(1, 188, 5));
    Place(Dark, FVector(-763.6, 645, 266), FVector(0.9, 153, 10));
    Place(Guide, FVector(-764.25, 645, 266), FVector(0.6, 143, 3.5));

    // Follow the entry arrow, then run parallel to the wall. The finish line is before the wall ends.
    FloorArrow(Guide, FVector(-415, 157, 4.1), FVector::RightVector);
    FloorArrow(Guide, FVector(-507, 267, 4.1), -FVector::ForwardVector);
    FloorArrow(Guide, FVector(-763, 256, 4.1), -FVector::ForwardVector);
    constexpr double RunTrackX = -858;
    for (int32 Marker = 0; Marker < 6; ++Marker)
    {
        Place(Brass, FVector(RunTrackX, 217.0 + 42.0 * Marker, 3.55), FVector(5, 23, 0.9));
    }
    FloorArrow(Guide, FVector(RunTrackX, 355, 4.1), FVector::RightVector);
    Place(Dark, FVector(RunTrackX, 478, 3.4), FVector(128, 8, 1));
    Place(Guide, FVector(RunTrackX, 478, 4.05), FVector(114, 3, 0.7));
    // Dashed L-shape guides the release into safe open floor and turns the player toward the climb.
    for (int32 Marker = 0; Marker < 3; ++Marker)
    {
        Place(Brass, FVector(RunTrackX, 512.0 + 34.0 * Marker, 3.55), FVector(5, 18, 0.9));
    }
    FloorArrow(Guide, FVector(-794, 644, 4.1), FVector::ForwardVector);
    FloorArrow(Guide, FVector(-671, 569, 286.7), -FVector::RightVector);
    FloorArrow(Brass, FVector(-606, 470, 4.1), FVector(0.70, -0.71, 0).GetSafeNormal());

    auto& Signs = Course.Finish(TEXT("KineticTimberSigns"), TEXT("383833"), Timber, true);
    // Keep the entry instructions above the fighter in the close plinth view.
    const FVector EntrySign(-315, 155, 224);
    const FVector EntryBoardSize(8, 168, 55);
    const double PostHeight = EntrySign.Z - EntryBoardSize.Z * 0.5 + 1.0;
    Place(Signs, EntrySign, EntryBoardSize);
    for (const double OffsetY : {-62.0, 62.0})
    {
        Place(Signs, FVector(EntrySign.X, EntrySign.Y + OffsetY, PostHeight * 0.5), FVector(10, 10, PostHeight));
    }
    Course.Label(TEXT("KineticCourseTitle"), NSLOCTEXT("RiverlightKinetic", "Title", "Kinetic court"),
        EntrySign + FVector(-4.6, 0, 9), 180, 19);
    Course.Label(TEXT("KineticCourseEntryHint"), NSLOCTEXT("RiverlightKinetic", "Entry", "Follow the blue markers"),
        EntrySign + FVector(-4.6, 0, -11), 180, 9.5f);

    Place(Signs, FVector(-532, 267, 107), FVector(4, 151, 50));
    Course.Label(TEXT("KineticCourseJumpTitle"), NSLOCTEXT("RiverlightKinetic", "JumpTitle", "Double jump"),
        FVector(-529.7, 267, 117), 0, 15);
    Course.Label(TEXT("KineticCourseJumpHint"), NSLOCTEXT("RiverlightKinetic", "JumpHint", "Jump again in the air"),
        FVector(-529.7, 267, 99), 0, 9.5f);

    Place(Signs, FVector(-928, 285, 303), FVector(3, 203, 56));
    Course.Label(TEXT("KineticCourseRunTitle"), NSLOCTEXT("RiverlightKinetic", "RunTitle", "Wall run"),
        FVector(-926.2, 285, 315), 0, 19);
    Course.Label(TEXT("KineticCourseRunHint"), NSLOCTEXT("RiverlightKinetic", "RunHint", "Run beside the wall. Hold Jump."),
        FVector(-926.2, 285, 293), 0, 9.5f);
    Place(Signs, FVector(-928, 478, 303), FVector(3, 123, 26));
    Course.Label(TEXT("KineticCourseExitHint"), NSLOCTEXT("RiverlightKinetic", "RunExit", "Release Jump"),
        FVector(-926.2, 478, 303), 0, 12);

    Place(Signs, FVector(-765, 645, 198), FVector(3, 133, 59));
    Course.Label(TEXT("KineticCourseClimbTitle"), NSLOCTEXT("RiverlightKinetic", "ClimbTitle", "Wall climb"),
        FVector(-766.8, 645, 211), 180, 17);
    Course.Label(TEXT("KineticCourseClimbHint"), NSLOCTEXT("RiverlightKinetic", "ClimbHint", "Hold Jump and move in"),
        FVector(-766.8, 645, 194), 180, 9);
    Course.Label(TEXT("KineticCourseMantleHint"), NSLOCTEXT("RiverlightKinetic", "MantleHint", "Hang, release, then tap Jump"),
        FVector(-766.8, 645, 179), 180, 8);

    Place(Signs, FVector(-654, 573, 348), FVector(140, 9, 31));
    for (const double X : {-708.0, -600.0})
    {
        Place(Signs, FVector(X, 573, 309), FVector(8, 8, 48));
    }
    Course.Label(TEXT("KineticCourseSparringExit"), NSLOCTEXT("RiverlightKinetic", "SparringExit", "To sparring"),
        FVector(-654, 577.8, 348), 90, 15);

    UE_LOG(LogRiverlightKineticCourse, Display,
        TEXT("Riverlight kinetic course event=ready jump_approach_x_cm=-445 jump_approach_y_cm=267 run_center_x_cm=-858 run_entry_y_cm=215 run_exit_y_cm=478 climb_approach_x_cm=-850 climb_approach_y_cm=644 exit_x_cm=-671 exit_y_cm=550"));
    return Stage;
}
