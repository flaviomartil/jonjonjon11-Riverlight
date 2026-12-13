#include "RiverlightDojoWardrobe.h"
#include "RiverlightCyberspace.h"
#include "RiverlightArmorMount.h"
#include "RiverlightPanelGeometry.h"


#include "RiverlightDojoFighter.h"
#include "RiverlightJacketCloth.h"

#include "Algo/Reverse.h"
#include "Components/SkeletalMeshComponent.h"
#include "Containers/ArrayView.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/Color.h"
#include "ProceduralMeshComponent.h"
#include "ReferenceSkeleton.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightDojoWardrobe, Log, All);

namespace
{
    const FName DressedTag(TEXT("RiverlightDojoOriginalUniform"));
    constexpr int32 RingSteps = 28;
    constexpr double FullCircle = UE_DOUBLE_TWO_PI;
    constexpr double FrontAngle = UE_DOUBLE_PI * 0.5;

    enum EClothDye : int32 { Coat, Facing, Shirt, Trousers, Stitch, Sash, SashEdge, Count };

    struct FUniform
    {
        const TCHAR* Id;
        const TCHAR* Swatches[Count];
        bool bRival;
        bool bInstructor = false;
    };

    const FUniform Harbor{TEXT("harbor_wrap"),
        {TEXT("287C77"), TEXT("A9C7B6"), TEXT("3C4C50"), TEXT("48595F"), TEXT("7DA5A2"), TEXT("B67B45"), TEXT("DEB47E")}, false};
    const FUniform Ridge{TEXT("ridge_jacket"),
        {TEXT("8B4F50"), TEXT("DFC6A2"), TEXT("453439"), TEXT("958572"), TEXT("C9B6A0"), TEXT("4B626A"), TEXT("92B3B4")}, true};
    const FUniform Anya{TEXT("sedge_indigo"),
        {TEXT("39395F"), TEXT("8D91AA"), TEXT("262A41"), TEXT("4E505C"), TEXT("BBAB82"), TEXT("AC8046"), TEXT("E7C48B")}, true, true};

    struct FGarmentBand
    {
        TArray<FVector> Positions;
        TArray<int32> Triangles;
        TArray<FVector> Normals;

        void Face(TArray<FVector> Points, const FVector& Outward)
        {
            FVector Normal = FVector::CrossProduct(Points[2] - Points[0], Points[1] - Points[0]).GetSafeNormal();
            if (FVector::DotProduct(Normal, Outward) < 0.0)
            {
                Algo::Reverse(Points);
                Normal *= -1.0;
            }
            const int32 Start = Positions.Num();
            for (const FVector& Position : Points)
            {
                Positions.Add(Position);
                Normals.Add(Normal);
            }
            for (int32 Corner = 2; Corner < Points.Num(); ++Corner)
            {
                Triangles.Append({Start, Start + Corner - 1, Start + Corner});
            }
        }
    };

    struct FGarment
    {
        FGarmentBand Bands[Count];

        FGarmentBand& operator[](EClothDye Dye) { return Bands[Dye]; }
    };

    struct FMannyFrame
    {
        explicit FMannyFrame(const FReferenceSkeleton& InSkeleton) : Skeleton(InSkeleton)
        {
            const TArray<FTransform>& Local = Skeleton.GetRefBonePose();
            Reference.SetNumUninitialized(Local.Num());
            for (int32 Index = 0; Index < Local.Num(); ++Index)
            {
                const int32 Parent = Skeleton.GetParentIndex(Index);
                Reference[Index] = Parent == INDEX_NONE ? Local[Index] : Local[Index] * Reference[Parent];
            }
        }

        int32 Index(const TCHAR* Bone) const { return Skeleton.FindBoneIndex(FName(Bone)); }

        FVector Point(const TCHAR* Bone) const { return Reference[Index(Bone)].GetTranslation(); }

        const FReferenceSkeleton& Skeleton;
        TArray<FTransform> Reference;
    };

    struct FBodyBasis
    {
        explicit FBodyBasis(const FMannyFrame& Rig, bool bVRoid = false)
        {
            Hip = Rig.Point(bVRoid ? TEXT("J_Bip_C_Hips") : TEXT("pelvis"));
            const FVector NearShoulder = Rig.Point(bVRoid ? TEXT("J_Bip_L_UpperArm") : TEXT("upperarm_l"));
            const FVector FarShoulder = Rig.Point(bVRoid ? TEXT("J_Bip_R_UpperArm") : TEXT("upperarm_r"));
            Shoulders = (NearShoulder + FarShoulder) * 0.5;
            Up = (Rig.Point(bVRoid ? TEXT("J_Bip_C_Head") : TEXT("head")) - Hip).GetSafeNormal();
            Forward = FVector::CrossProduct(FarShoulder - NearShoulder, Up).GetSafeNormal();
            Right = FVector::CrossProduct(Up, Forward).GetSafeNormal();
            HipWidth = FMath::Clamp(FVector::Distance(Rig.Point(bVRoid ? TEXT("J_Bip_L_UpperLeg") : TEXT("thigh_l")),
                Rig.Point(bVRoid ? TEXT("J_Bip_R_UpperLeg") : TEXT("thigh_r"))) * 0.5 + 9.0, 16.2, 22.0);
            ChestWidth = FMath::Clamp(FVector::Distance(NearShoulder, FarShoulder) * 0.5 + 6.0, 22.0, 30.0);
        }

        FVector Hip;
        FVector Shoulders;
        FVector Right;
        FVector Forward;
        FVector Up;
        double HipWidth;
        double ChestWidth;
    };

    struct FRing
    {
        double Along;
        double Width;
        double Depth;
        double Fold;
        EClothDye Dye;
    };

    FVector TubePoint(const FVector& Center, const FVector& Across, const FVector& Forward,
        const FRing& Ring, double Angle, int32 Row)
    {
        const double Folds = Ring.Fold * (0.62 * FMath::Cos(Angle * 5.0 + Row * 0.66)
            + 0.38 * FMath::Sin(Angle * 8.0 - Row * 0.9));
        return Center + Across * ((Ring.Width + Folds) * FMath::Cos(Angle))
            + Forward * ((Ring.Depth + Folds) * FMath::Sin(Angle));
    }

    void SewTube(FGarment& Garment, const FVector& Start, const FVector& Axis, const FVector& Across,
        const FVector& Forward, TConstArrayView<FRing> Rings)
    {
        for (int32 Row = 1; Row < Rings.Num(); ++Row)
        {
            const FRing& Back = Rings[Row - 1];
            const FRing& Front = Rings[Row];
            const FVector A = Start + Axis * Back.Along;
            const FVector B = Start + Axis * Front.Along;
            for (int32 Step = 0; Step < RingSteps; ++Step)
            {
                const double Low = FullCircle * Step / RingSteps;
                const double High = FullCircle * (Step + 1) / RingSteps;
                const double Middle = (Low + High) * 0.5;
                Garment[Front.Dye].Face({TubePoint(A, Across, Forward, Back, Low, Row - 1), TubePoint(B, Across, Forward, Front, Low, Row),
                    TubePoint(B, Across, Forward, Front, High, Row), TubePoint(A, Across, Forward, Back, High, Row - 1)},
                    Across * FMath::Cos(Middle) + Forward * FMath::Sin(Middle));
            }
        }
    }

    struct FAssembly
    {
        ARiverlightDojoFighter& Owner;
        USkeletalMeshComponent& Skin;
        UMaterialInterface& Canvas;
        const FMannyFrame& Bones;
        const FUniform& Uniform;
        int32 Panels = 0;
        int32 Sections = 0;

        UMaterialInstanceDynamic& MakeMaterial(UObject& Outer, EClothDye Dye) const
        {
            auto* Material = UMaterialInstanceDynamic::Create(&Canvas, &Outer);
            Material->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FColor::FromHex(Uniform.Swatches[Dye])));
            Material->SetScalarParameterValue(TEXT("Roughness"), Dye == Sash || Dye == SashEdge ? 0.73f : 0.91f);
            return *Material;
        }

        void Attach(FGarment& Garment, const TCHAR* Panel, const TCHAR* Bone)
        {
            UProceduralMeshComponent* Layer = NewObject<UProceduralMeshComponent>(&Owner, Panel);
            Owner.AddInstanceComponent(Layer);
            Layer->SetupAttachment(&Skin, FName(Bone));
            Layer->SetMobility(EComponentMobility::Movable);
            Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Layer->SetGenerateOverlapEvents(false);
            Layer->SetCanEverAffectNavigation(false);
            const FTransform& Reference = Bones.Reference[Bones.Index(Bone)];
            int32 Part = 0;
            for (int32 Dye = 0; Dye < Count; ++Dye)
            {
                FGarmentBand& Band = Garment.Bands[Dye];
                if (Band.Triangles.IsEmpty())
                {
                    continue;
                }
                for (FVector& Position : Band.Positions)
                {
                    Position = Reference.InverseTransformPosition(Position);
                }
                for (FVector& Normal : Band.Normals)
                {
                    Normal = Reference.InverseTransformVectorNoScale(Normal);
                }
                Layer->CreateMeshSection_LinearColor(Part, Band.Positions, Band.Triangles, Band.Normals, {}, {}, {}, false);
                Layer->SetMaterial(Part++, &MakeMaterial(*Layer, static_cast<EClothDye>(Dye)));
            }
            Layer->RegisterComponent();
            ++Panels;
            Sections += Part;
        }
    };

    void ConfigureAnyaHem(URiverlightJacketCloth& Hem, const FMannyFrame& Rig, const FBodyBasis& Body,
        UMaterialInterface& Outer, UMaterialInterface& Lining, bool bVRoid, bool bRefit)
    {
        const FTransform& Reference = Rig.Reference[Rig.Index(bVRoid ? TEXT("J_Bip_C_Hips") : TEXT("pelvis"))];
        const FVector Outward = -Body.Forward;
        // The imported top reaches below the hips. Its back is shallower at the sides.
        const FVector Top = Body.Hip + Body.Up * (bVRoid ? -4.9 : 7.0) + Outward * (bVRoid ? 9.0 : 16.4);
        const FVector HalfWidth = Body.Right * (bVRoid ? 12.0 : FMath::Min(14.5, Body.HipWidth * 0.83));
        const FVector Down = (-Body.Up + Outward * (bVRoid ? 0.17 : 0.26)).GetSafeNormal();
        Hem.Configure(Reference.InverseTransformPosition(Top - HalfWidth), Reference.InverseTransformPosition(Top + HalfWidth),
            Reference.InverseTransformVectorNoScale(Down), Reference.InverseTransformVectorNoScale(Outward),
            bVRoid ? 20.0f : 24.0f, Outer, Lining, bVRoid ? 4.8f : 0.0f, bRefit);
    }

    void FitAnyaJacketHem(FAssembly& Wardrobe, const FBodyBasis& Body)
    {
        const FName Pelvis(TEXT("pelvis"));
        auto* Hem = NewObject<URiverlightJacketCloth>(&Wardrobe.Owner, TEXT("AnyaJacketHem"));
        Wardrobe.Owner.AddInstanceComponent(Hem);
        Hem->SetupAttachment(&Wardrobe.Skin, Pelvis);
        Hem->RegisterComponent();
        Hem->AddTickPrerequisiteActor(&Wardrobe.Owner);
        UMaterialInterface& Outer = Wardrobe.MakeMaterial(*Hem, Coat);
        UMaterialInterface& Lining = Wardrobe.MakeMaterial(*Hem, SashEdge);
        ConfigureAnyaHem(*Hem, Wardrobe.Bones, Body, Outer, Lining, false, false);
    }

    void CutJacket(FAssembly& Wardrobe, const FBodyBasis& Body)
    {
        FGarment Garment;
        const bool bRival = Wardrobe.Uniform.bRival;
        const double Height = FVector::DotProduct(Body.Shoulders - Body.Hip, Body.Up);
        const double Broad = Body.ChestWidth + (bRival ? 2.1 : 0.3);
        const FRing Base[] = {{-4.0, Body.HipWidth - 1.0, 12.0, 0.7, Shirt}, {Height * 0.25, Body.HipWidth, 13.5, 0.6, Shirt},
            {Height * 0.59, Broad - 2.9, 15.0, 0.8, Shirt}, {Height * 0.82, Broad - 1.2, 15.0, 0.9, Shirt},
            {Height * 0.95, Broad - 2.1, 13.6, 0.5, Shirt}, {Height * 1.09, 10.0, 9.3, 0.4, Shirt},
            {Height * 1.19, 9.5, 8.4, 0.4, Shirt}};
        SewTube(Garment, Body.Hip, Body.Up, Body.Right, Body.Forward, Base);

        const double Hem = bRival && !Wardrobe.Uniform.bInstructor ? -7.1 : 1.4;
        const FRing CoatShape[] = {{Hem, Body.HipWidth + 1.6, 14.0, 1.2, Coat},
            {Height * 0.24, Body.HipWidth + 0.9, 14.9, 1.5, Coat}, {Height * 0.52, Broad - 1.7, 16.6, 1.0, Coat},
            {Height * 0.77, Broad, 17.4, 1.0, Coat}, {Height * 0.94, Broad - 0.1, 14.8, 1.7, Coat},
            {Height * 1.065, bRival ? 16.5 : 13.2, 10.7, 1.0, Coat},
            {Height * (bRival ? 1.23 : 1.16), bRival ? 12.0 : 10.5, 9.6, 0.7, Coat}};
        const double HarborOpening[] = {9, 3, 14, 26, 39, 61, 67};
        const double RidgeOpening[] = {6, 9, 16, 12, 18, 25, 31};
        auto Cuff = [&Body, &CoatShape, &HarborOpening, &RidgeOpening, bRival](int32 Row, int32 Sector)
        {
            const double Aperture = FMath::DegreesToRadians(bRival ? RidgeOpening[Row] : HarborOpening[Row]);
            const double Sweep = FMath::DegreesToRadians((bRival ? 6.0 : -14.0) + Row * 2.5);
            const double Angle = FrontAngle + Sweep + Aperture + (FullCircle - 2.0 * Aperture) * Sector / RingSteps;
            return TubePoint(Body.Hip + Body.Up * CoatShape[Row].Along, Body.Right, Body.Forward, CoatShape[Row], Angle, Row);
        };
        for (int32 Row = 1; Row < UE_ARRAY_COUNT(CoatShape); ++Row)
        {
            for (int32 Step = 0; Step < RingSteps; ++Step)
            {
                const FVector Center = Body.Hip + Body.Up * ((CoatShape[Row - 1].Along + CoatShape[Row].Along) * 0.5);
                const FVector A = Cuff(Row - 1, Step);
                const FVector B = Cuff(Row, Step);
                const FVector C = Cuff(Row, Step + 1);
                const FVector D = Cuff(Row - 1, Step + 1);
                const bool bEdge = Step == 0 || Step == RingSteps - 1 || (bRival && Row == UE_ARRAY_COUNT(CoatShape) - 1);
                const bool bSeam = Step == 6 || (bRival && Step == 20);
                Garment[bEdge ? Facing : bSeam ? Stitch : Coat].Face({A, B, C, D}, (A + B + C + D) * 0.25 - Center);
            }
        }
        Wardrobe.Attach(Garment, TEXT("AcademyJacketPanels"), TEXT("spine_03"));
    }

    void SewRibbon(FGarmentBand& Cloth, const FVector& Origin, const FVector& Axis, const FVector& Across, const FVector& Outward,
        double Length, double Width, double Drift)
    {
        const FVector Center = Origin + Axis * (Length * 0.57) + Across * (Drift * 0.35) + Outward * 2.2;
        const FVector Tip = Origin + Axis * Length + Across * Drift + Outward * 1.5;
        const TArray<FVector> Top{Origin - Across * (Width * 0.5), Origin + Across * (Width * 0.5),
            Center + Across * (Width * 0.49), Center - Across * (Width * 0.49)};
        const TArray<FVector> Bottom{Center - Across * (Width * 0.49), Center + Across * (Width * 0.49),
            Tip + Across * (Width * 0.31), Tip - Across * (Width * 0.42)};
        Cloth.Face(Top, Outward);
        Cloth.Face(Top, -Outward);
        Cloth.Face(Bottom, Outward);
        Cloth.Face(Bottom, -Outward);
    }

    void TieSash(FAssembly& Wardrobe, const FBodyBasis& Body)
    {
        FGarment Garment;
        const bool bRival = Wardrobe.Uniform.bRival;
        const double Width = Body.HipWidth;
        const FRing HipShape[] = {{-13.0, Width - 0.7, 10.3, 0.9, Trousers}, {-10.0, Width + 0.7, 12.4, 1.6, Trousers},
            {-5.4, Width + 1.7, 14.2, 1.1, Trousers}, {-5.0, Width + 2.1, 14.5, 0.8, SashEdge},
            {-3.6, Width + 2.6, 15.4, 0.9, SashEdge}, {bRival ? 6.2 : 4.5, Width + 2.3, 15.3, 0.8, Sash},
            {bRival ? 7.25 : 5.55, Width + 2.4, 15.1, 0.8, SashEdge}, {bRival ? 8.2 : 6.5, Width + 1.8, 14.5, 0.7, Sash}};
        SewTube(Garment, Body.Hip, Body.Up, Body.Right, Body.Forward, HipShape);

        const double Side = bRival ? 1.0 : -1.0;
        const FVector Root = Body.Hip + Body.Right * Side * (Width + 1.0) - Body.Forward * 4.0 + Body.Up * 0.5;
        if (!Wardrobe.Uniform.bInstructor)
        {
            SewRibbon(Garment[Sash], Root, -Body.Up, Body.Forward, Body.Right * Side, bRival ? 17.0 : 23.0, 11.0, -5.7);
            SewRibbon(Garment[SashEdge], Root + Body.Forward * 6.0, -Body.Up, Body.Forward, Body.Right * Side,
                bRival ? 13.0 : 14.0, 7.0, 7.4);
        }
        const FRing Knot[] = {{-4.3, 4.4, 4.4, 0.6, SashEdge}, {-1.2, 7.4, 5.7, 1.0, Sash},
            {1.5, 6.1, 4.9, 0.8, Sash}, {3.2, 4.2, 3.5, 0.7, SashEdge}};
        SewTube(Garment, Root, Body.Right * Side, Body.Forward, Body.Up, Knot);
        Wardrobe.Attach(Garment, TEXT("AcademySashAndTabs"), TEXT("pelvis"));
    }

    void SewLimbs(FAssembly& Wardrobe, const FBodyBasis& Body)
    {
        const bool bRival = Wardrobe.Uniform.bRival;
        struct FSide
        {
            const TCHAR* Shoulder;
            const TCHAR* Elbow;
            const TCHAR* Wrist;
            const TCHAR* Hip;
            const TCHAR* Knee;
            const TCHAR* Ankle;
            const TCHAR* UpperSleeve;
            const TCHAR* LowerSleeve;
            const TCHAR* UpperTrousers;
            const TCHAR* LowerTrousers;
            bool bLeft;
        };
        const FSide Sides[] = {
            {TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"),
                TEXT("AcademyLeftSleeve"), TEXT("AcademyLeftWrap"), TEXT("AcademyLeftTrouser"), TEXT("AcademyLeftGaiter"), true},
            {TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"),
                TEXT("AcademyRightSleeve"), TEXT("AcademyRightWrap"), TEXT("AcademyRightTrouser"), TEXT("AcademyRightGaiter"), false},
        };

        auto Install = [&Wardrobe, &Body](const TCHAR* Panel, const TCHAR* Joint, const FVector& A, const FVector& B,
            TConstArrayView<FRing> Profile)
        {
            FGarment Garment;
            const FVector Axis = (B - A).GetSafeNormal();
            const FVector Forward = FVector::VectorPlaneProject(Body.Forward, Axis).GetSafeNormal();
            const FVector Across = FVector::CrossProduct(Forward, Axis).GetSafeNormal();
            SewTube(Garment, A, Axis, Across, Forward, Profile);
            Wardrobe.Attach(Garment, Panel, Joint);
        };

        for (const FSide& Side : Sides)
        {
            const FVector Shoulder = Wardrobe.Bones.Point(Side.Shoulder);
            const FVector Elbow = Wardrobe.Bones.Point(Side.Elbow);
            const FVector Wrist = Wardrobe.Bones.Point(Side.Wrist);
            const FVector Hip = Wardrobe.Bones.Point(Side.Hip);
            const FVector Knee = Wardrobe.Bones.Point(Side.Knee);
            const FVector Ankle = Wardrobe.Bones.Point(Side.Ankle);
            const double Arm = FVector::Distance(Shoulder, Elbow);
            const double Wrap = FVector::Distance(Elbow, Wrist);
            const double Thigh = FVector::Distance(Hip, Knee);
            const double Shin = FVector::Distance(Knee, Ankle);

            const double SleeveEnd = Arm * (Wardrobe.Uniform.bInstructor ? 0.52 : bRival ? 0.73 : Side.bLeft ? 0.57 : 0.43);
            const double ShoulderWidth = bRival ? 12.3 : 10.5;
            const FRing Sleeve[] = {{-3.8, 10.0, 10.7, 1.0, Coat}, {1.8, ShoulderWidth, 11.1, 1.2, Coat},
                {SleeveEnd * 0.54, 9.6, 9.1, 1.5, Coat}, {SleeveEnd - 2.5, 8.1, 8.0, 1.0, Coat},
                {SleeveEnd, 8.4, 8.25, 0.6, bRival || Side.bLeft ? Facing : Stitch}};
            Install(Side.UpperSleeve, Side.Shoulder, Shoulder, Elbow, Sleeve);

            const double WrapStart = Wrap * (bRival ? 0.26 : 0.63);
            const FRing Forearm[] = {{WrapStart, bRival ? 7.2 : 6.6, 6.4, 0.45, Sash},
                {WrapStart + 2.0, 7.1, 6.6, 0.44, SashEdge}, {Wrap * 0.78, 6.75, 6.5, 0.5, Sash},
                {Wrap - 3.2, 6.0, 5.8, 0.4, Sash}, {Wrap - 2.0, 5.9, 5.8, 0.35, SashEdge}};
            Install(Side.LowerSleeve, Side.Elbow, Elbow, Wrist, Forearm);

            const double Fullness = bRival ? 1.45 : 0.0;
            const FRing Trouser[] = {{-5.4, 12.3 + Fullness, 12.6, 1.6, Trousers}, {Thigh * 0.18, 13.5 + Fullness, 13.6, 1.6, Trousers},
                {Thigh * 0.51, 12.6 + Fullness, 12.0, 2.0, Trousers}, {Thigh * 0.75, 11.0 + Fullness, 10.3, 1.75, Trousers},
                {Thigh * 0.90, 9.25 + Fullness, 8.9, 1.45, Trousers}, {Thigh + 4.3, 8.8, 8.8, 0.9, bRival ? Stitch : Trousers}};
            Install(Side.UpperTrousers, Side.Hip, Hip, Knee, Trouser);

            const FRing Gaiter[] = {{-5.1, 8.35 + Fullness * 0.45, 8.6, 0.8, Trousers}, {Shin * 0.17, 9.7 + Fullness * 0.6, 9.6, 1.2, Trousers},
                {Shin * 0.5, 9.15 + Fullness * 0.6, 9.2, 1.6, Trousers}, {Shin * 0.73, 7.8 + Fullness * 0.6, 7.6, 1.25, Trousers},
                {Shin - 8.1, 7.0, 6.9, 0.6, bRival ? Stitch : Trousers}, {Shin - 5.8, 6.9, 6.7, 0.55, bRival ? Facing : Stitch},
                {Shin - 4.4, 6.5, 6.3, 0.5, Trousers}};
            Install(Side.LowerTrousers, Side.Knee, Knee, Ankle, Gaiter);
        }
    }
}

void RefitRiverlightAnyaHem(ARiverlightDojoFighter& Fighter, USkeletalMeshComponent& Skin, bool bVRoid)
{
    auto* Hem = Fighter.FindComponentByClass<URiverlightJacketCloth>();
    const auto* Mesh = Skin.GetSkeletalMeshAsset();
    if (!Hem || !Mesh || Hem->GetAttachParent() == &Skin)
    {
        return;
    }
    auto* Outer = Hem->GetMaterial(0);
    auto* Lining = Hem->GetMaterial(1);
    const TCHAR* Hips = bVRoid ? TEXT("J_Bip_C_Hips") : TEXT("pelvis");
    const FMannyFrame Rig(Mesh->GetRefSkeleton());
    const TCHAR* Required[] = {Hips, bVRoid ? TEXT("J_Bip_C_Head") : TEXT("head"),
        bVRoid ? TEXT("J_Bip_L_UpperArm") : TEXT("upperarm_l"), bVRoid ? TEXT("J_Bip_R_UpperArm") : TEXT("upperarm_r"),
        bVRoid ? TEXT("J_Bip_L_UpperLeg") : TEXT("thigh_l"), bVRoid ? TEXT("J_Bip_R_UpperLeg") : TEXT("thigh_r")};
    for (const TCHAR* Bone : Required)
    {
        if (Rig.Index(Bone) == INDEX_NONE)
        {
            return;
        }
    }
    if (Outer && Lining)
    {
        USceneComponent* PreviousParent = Hem->GetAttachParent();
        if (Hem->AttachToComponent(&Skin, FAttachmentTransformRules::SnapToTargetIncludingScale, FName(Hips)))
        {
            if (PreviousParent)
            {
                Hem->RemoveTickPrerequisiteComponent(PreviousParent);
            }
            ConfigureAnyaHem(*Hem, Rig, FBodyBasis(Rig, bVRoid), *Outer, *Lining, bVRoid, true);
        }
    }
}

void DressRiverlightDojoFighter(ARiverlightDojoFighter& Fighter, ERiverlightDojoUniform Choice)
{
    if (Fighter.ActorHasTag(DressedTag) || Fighter.GetNetMode() == NM_DedicatedServer)
    {
        return;
    }
    const FUniform& Uniform = Choice == ERiverlightDojoUniform::AnyaSedge ? Anya
        : Choice == ERiverlightDojoUniform::Rival ? Ridge : Harbor;
    const TCHAR* Role = Uniform.bInstructor ? TEXT("instructor") : Uniform.bRival ? TEXT("rival") : TEXT("student");
    USkeletalMeshComponent* Skin = Fighter.GetMesh();
    const USkeletalMesh* Source = Skin ? Skin->GetSkeletalMeshAsset() : nullptr;
    UMaterialInterface* Canvas = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Source || !Canvas)
    {
        UE_LOG(LogRiverlightDojoWardrobe, Warning, TEXT("Riverlight dojo wardrobe role=%s kit=%s status=unavailable reason=mesh_or_material"), Role, Uniform.Id);
        return;
    }
    const FMannyFrame Bones(Source->GetRefSkeleton());
    const TCHAR* Required[] = {TEXT("pelvis"), TEXT("spine_03"), TEXT("head"), TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"),
        TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r")};
    for (const TCHAR* Bone : Required)
    {
        if (Bones.Index(Bone) == INDEX_NONE)
        {
            UE_LOG(LogRiverlightDojoWardrobe, Warning, TEXT("Riverlight dojo wardrobe role=%s kit=%s status=unavailable reason=missing_bone_%s"), Role, Uniform.Id, Bone);
            return;
        }
    }

    const FBodyBasis Body(Bones);
    FAssembly Wardrobe{Fighter, *Skin, *Canvas, Bones, Uniform};
    CutJacket(Wardrobe, Body);
    TieSash(Wardrobe, Body);
    SewLimbs(Wardrobe, Body);
    if (Uniform.bInstructor)
    {
        FitAnyaJacketHem(Wardrobe, Body);
    }
    Fighter.Tags.Add(DressedTag);
    UE_LOG(LogRiverlightDojoWardrobe, Display,
        TEXT("Riverlight dojo wardrobe role=%s kit=%s rig=%s panels=%d sections=%d collision=off socket_driven=1 status=ready"),
        Role, Uniform.Id, *Source->GetName(), Wardrobe.Panels, Wardrobe.Sections);
}

#include "RiverlightRobotArmor.inl"
