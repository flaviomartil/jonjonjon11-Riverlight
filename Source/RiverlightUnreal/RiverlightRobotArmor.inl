#include "RiverlightMeridianPilotStyle.h"

namespace
{
using namespace RiverlightPanel;
const FName RobotPanelTag(TEXT("RiverlightRobotPanel"));

struct FRobotKit
{
    ACharacter& Fighter;
    USkeletalMeshComponent& Skin;
    const FMannyFrame& Rig;
    const FBodyBasis& Frame;
    UMaterialInstanceDynamic* Finish[4];
    bool bHeavy;
    bool bMeridian;

    void Attach(const TCHAR* Name, const TCHAR* Bone, std::initializer_list<FMesh*> Sections)
    {
        auto& Plate = MountRiverlightArmorPanel(Fighter, Skin, FName(Name), FName(Bone));
        Plate.ComponentTags.Add(RobotPanelTag);
        const FTransform& Bind = Rig.Reference[Rig.Index(Bone)];
        int32 Index = 0;
        for (FMesh* Section : Sections)
        {
            if (!Section->Indices.IsEmpty())
            {
                for (FVector& Point : Section->Positions)
                {
                    Point = Bind.InverseTransformPosition(Point);
                }
                for (FVector& Normal : Section->Normals)
                {
                    Normal = Bind.InverseTransformVectorNoScale(Normal);
                }
                Plate.CreateMeshSection_LinearColor(Index, Section->Positions, Section->Indices, Section->Normals, {}, {}, {}, false);
                Plate.SetMaterial(Index, Finish[Index]);
            }
            ++Index;
        }
        Plate.RegisterComponent();
    }

    void Helmet()
    {
        const FVector Head = Rig.Point(TEXT("head"));
        const FVector& U = Frame.Up;
        const FVector& R = Frame.Right;
        const FVector& F = Frame.Forward;
        FMesh Shell, Socket, Jaw, Optic;
        if (bMeridian)
        {
            Shell.Loft(Head, U, R, F, {{-3,7.1,8.8,3.3,1.7}, {3,10.7,11.1,4.3,.6},
                {13,11.8,12.0,4.6,-.4}, {19,10.2,10.5,4.2,-1.6}, {23,6.8,8.4,3.1,-3.1}});
            const FVector Brow = Head + U * 11.8;
            Socket.Loft(Brow + F * 12.0, F, R, U, {{-.5,9.3,1.8,.9}, {1.75,8.7,1.6,.65}});
            for (const double Side : {-1.0, 1.0})
            {
                Optic.Loft(Brow + F * 13.68 + R * (Side * 4.4), F, R, U,
                    {{0,3.55,.78,.42}, {.45,3.20,.64,.39}});
            }
            Jaw.Loft(Head + F * 8.4, U, R, F,
                {{-2,6.8,4.4,2.3}, {2,8.3,5.3,2.6}, {7,9.4,4.0,2.0}});
        }
        else if (bHeavy)
        {
            Shell.Loft(Head, U, R, F, {{-5,8.7,10.1,3.5,2.5}, {0,13.7,13,5,1},
                {15,14.5,13.6,4.7,-1}, {22,11.8,11.2,4.7,-3}, {23.5,8.1,8.4,3.4,-3.5}});
            Socket.Loft(Head + F*12.8, F, R, U, {{-2,11,4.5,2.3,10}, {1.6,11,4.5,2.3,10}});
            for (double Side : {-1.,1.})
            {
                Optic.Loft(Head + F*14.55 + R*(Side*5.4), F, R, U,
                    {{0,3.8,1.05,.48,10.9}, {0.28,3.4,.76,.35,10.9}});
            }
            Jaw.Loft(Head + F*9., U, R, F, {{-4,8,4.4,2.6}, {1,11,5.2,2.6}, {6,12,4.5,2.3}});
        }
        else
        {
            Shell.Loft(Head, U, R, F, {{-3,7.7,9.1,3.4,1.8}, {2,10.9,11.9,4.2,0.3},
                {14,11.2,12.4,4.8,-.7}, {21,8.9,10.5,4.2,-2.3}, {23,5.4,8.1,3.4,-3.2}});
            Socket.Loft(Head + F*11.85, F, R, U, {{-1.4,8.6,3.8,2.3,11.4}, {1.4,8.1,3.5,2.0,11.4}});
            Optic.Loft(Head + F*13.36, F, R, U, {{0,6.4,1.36,.72,12}, {.28,5.9,1.05,.55,12}});
            Jaw.Loft(Head + F*8., U, R, F, {{-2,6.1,4.2,2.2}, {3,8.8,4.9,2.3}, {7,9.1,4.3,2.1}});
        }
        Attach(TEXT("RobotHelmet"), TEXT("head"), {&Shell,&Socket,&Jaw,&Optic});
    }

    void Torso()
    {
        const FVector& U = Frame.Up;
        const FVector& R = Frame.Right;
        const FVector& F = Frame.Forward;
        const FVector Origin = Frame.Shoulders - U * 13;
        const double W = Frame.ChestWidth * (bHeavy ? .96 : .79);
        FMesh Shell, Channel, Collar, Emitter;
        Shell.Loft(Origin, U, R, F, {{-15,W*.55,11,5,1}, {-8,W*.74,15,7,1},
            {5,W,17,7,1.5}, {13,W*.9,15.5,6.8,-1}, {17,W*.57,10.7,5.2,-1}});
        if (bHeavy)
        {
            for (double Side : {-1.,1.})
            {
                Collar.Loft(Origin + R*(Side*W*.48) + F*13, U,R,F,
                    {{-7,W*.35,5,3.8}, {2,W*.47,8,4.6}, {11,W*.45,8,4.4,-1.2}, {15,W*.28,4.8,2.6}});
            }
        }
        else
        {
            Collar.Loft(Origin + F*12, U,R,F, {{-12,5.6,5.6,3}, {-3,W*.55,7.8,5},
                {9,W*.7,7.2,5,-1.3}, {13,W*.49,4.9,3.4,-2}});
        }
        Channel.Loft(Origin + F*20.5, U,R,F, {{1,4.6,1.4,1.0}, {8,5.8,1.7,1.05}});
        Emitter.Loft(Origin + F*22.25, U,R,F, {{3,2.3,.6,.29}, {7,3.1,.6,.3}});
        Attach(TEXT("RobotThorax"), TEXT("spine_03"), {&Shell,&Channel,&Collar,&Emitter});
        FMesh Hip, HipChannel, HipRim;
        Hip.Loft(Frame.Hip - U*2, U,R,F, {{-8,11,8,4}, {-3,Frame.HipWidth*.82,12,5.3},
            {4,Frame.HipWidth*.86,12.4,5.4}, {7,Frame.HipWidth*.72,10,4.5}});
        HipChannel.Loft(Frame.Hip + F*11, U,R,F, {{-4,8.4,2.1,1.4}, {3,11,2.7,1.7}});
        HipRim.Loft(Frame.Hip + F*13.8, U,R,F, {{-1,6.9,1.1,.8}, {1,8,1.1,.8}});
        Attach(TEXT("RobotPelvis"), TEXT("pelvis"), {&Hip,&HipChannel,&HipRim});
    }

    void MeridianDorsalRibs()
    {
        const FVector& Up = Frame.Up;
        const FVector& Right = Frame.Right;
        const FVector Back = -Frame.Forward;
        FMesh Empty, Ribs, Light;
        for (int32 Row = 0; Row < 3; ++Row)
        {
            const double HalfLength = 5.3 - Row * .65;
            for (const double Side : {-1.0, 1.0})
            {
                const FVector Axis = (Right * Side - Up * .27).GetSafeNormal();
                const FVector Height = FVector::CrossProduct(Back, Axis).GetSafeNormal();
                const FVector At = Frame.Shoulders - Up * (9.0 + 8.4 * Row)
                    + Back * (17.6 - Row * .65) + Right * (Side * (8.0 - Row * .62));
                Ribs.Loft(At, Axis, Height, Back, {{-HalfLength,1.35,1.32,.62},
                    {-HalfLength * .63,1.73,1.55,.74}, {HalfLength,1.08,1.05,.49}});
                Light.Loft(At + Back * 1.49, Axis, Height, Back, {{-HalfLength * .74,.57,.24,.16},
                    {HalfLength * .69,.41,.19,.13}});
            }
        }
        Attach(TEXT("MeridianDorsalRibs"), TEXT("spine_03"), {&Empty,&Empty,&Ribs,&Light});
    }

    void Limb(const TCHAR* Name, const TCHAR* Bone, const TCHAR* End, double Radius,
        bool bShoulder, bool bForearm)
    {
        const FVector Start = Rig.Point(Bone);
        const FVector Segment = Rig.Point(End) - Start;
        const FVector Axis = Segment.GetSafeNormal();
        const FVector F = FVector::VectorPlaneProject(Frame.Forward, Axis).GetSafeNormal();
        const FVector R = FVector::CrossProduct(Axis, F);
        const double L = Segment.Size();
        const double W = Radius * (bHeavy ? 1.12 : 1.0);
        FMesh Shell, Channel, Plate, Emitter;
        if (bMeridian && bShoulder)
        {
            Shell.Loft(Start + F * (W * .12), Axis, R, F, {{-L*.11,W*.78,W*.83,W*.33},
                {L*.065,W*1.40,W*.96,W*.49}, {L*.31,W*1.23,W*.89,W*.45},
                {L*.62,W*.84,W*.68,W*.31}, {L*.79,W*.56,W*.50,W*.24}});
            Plate.Loft(Start + F * (W * .79), Axis, R, F, {{-L*.055,W*.75,W*.32,W*.19},
                {L*.12,W*1.31,W*.63,W*.34}, {L*.38,W*1.09,W*.49,W*.28},
                {L*.67,W*.48,W*.27,W*.16}});
        }
        else
        {
            Shell.Loft(Start, Axis,R,F, {{L*.19,W*.74,W*.69,W*.25},
                {L*.30,W,W*.87,W*.34}, {L*.67,W*.89,W*.78,W*.32}, {L*.79,W*.66,W*.61,W*.24}});
            const double Cap = bShoulder && bHeavy ? W*1.55 : W*1.04;
            const double CapStart = bShoulder && bHeavy ? -L*.12 : L*.22;
            Plate.Loft(Start + F*(W*.58), Axis,R,F, {{CapStart,Cap*.63,W*.27,W*.14},
                {L*.32,Cap,W*.51,W*.21}, {L*.59,Cap*.83,W*.45,W*.2},
                {L*.72,Cap*.52,W*.25,W*.13}});
        }
        if (bForearm)
        {
            Channel.Loft(Start + F*(W*1.03), Axis,R,F, {{L*.35,2.6,1.0,.75}, {L*.59,2.0,1,.7}});
            Emitter.Loft(Start + F*(W*1.03+1.02), Axis,R,F, {{L*.39,1.25,.42,.26}, {L*.54,.85,.42,.24}});
        }
        Attach(Name, Bone, {&Shell,&Channel,&Plate,&Emitter});
    }
};

bool FitRobotKit(ACharacter& Fighter, bool bHeavy, bool bServiceMachine, bool bMeridian)
{
    auto* Skin = Fighter.GetMesh();
    auto* Source = Skin ? Skin->GetSkeletalMeshAsset() : nullptr;
    auto* Alloy = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Riverlight/Art/Cyberspace/M_SectorAlloy.M_SectorAlloy"));
    auto* Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Riverlight/Art/Cyberspace/M_SectorEmitter.M_SectorEmitter"));
    if (!Source || !Alloy || !Glow)
    {
        return false;
    }

    const FMannyFrame Rig(Source->GetRefSkeleton());
    const TCHAR* Required[] = {TEXT("head"),TEXT("spine_03"),TEXT("pelvis"),
        TEXT("upperarm_l"),TEXT("lowerarm_l"),TEXT("hand_l"),TEXT("thigh_l"),TEXT("calf_l"),TEXT("foot_l"),
        TEXT("upperarm_r"),TEXT("lowerarm_r"),TEXT("hand_r"),TEXT("thigh_r"),TEXT("calf_r"),TEXT("foot_r")};
    for (const TCHAR* Bone : Required)
    {
        if (Rig.Index(Bone) == INDEX_NONE)
        {
            return false;
        }
    }

    TArray<UProceduralMeshComponent*> OldPanels;
    Fighter.GetComponents(OldPanels);
    for (auto* Panel : OldPanels)
    {
        if (Panel->ComponentHasTag(RobotPanelTag))
        {
            Fighter.RemoveInstanceComponent(Panel);
            Panel->DestroyComponent();
        }
    }
    const FBodyBasis Frame(Rig);
    FRobotKit Kit{Fighter, *Skin, Rig, Frame, {}, bHeavy, bMeridian};
    const FLinearColor Palette[] = {
        bHeavy ? FLinearColor(.11f,.10f,.085f) : FLinearColor(.062f,.10f,.135f),
        FLinearColor(.014f,.019f,.026f),
        bHeavy ? FLinearColor(.32f,.27f,.18f) : FLinearColor(.19f,.33f,.39f),
        bHeavy ? FLinearColor(2.1f,.53f,.11f) : FLinearColor(.09f,.9f,1.48f)
    };
    const FLinearColor ServicePalette[] = {{.14f,.075f,.088f}, {.025f,.014f,.025f}, {.54f,.23f,.10f}, {2.8f,.055f,.024f}};
    namespace Meridian = RiverlightMeridianPilotStyle;
    const FLinearColor MeridianPalette[] = {Meridian::Shell, Meridian::Shade, Meridian::Cobalt, Meridian::Optic};
    const FLinearColor* ChosenPalette = bMeridian ? MeridianPalette : bServiceMachine ? ServicePalette : Palette;
    for (int32 I = 0; I < UE_ARRAY_COUNT(Kit.Finish); ++I)
    {
        auto* Finish = UMaterialInstanceDynamic::Create(I == 3 ? Glow : Alloy, &Fighter);
        Finish->SetVectorParameterValue(TEXT("Color"), ChosenPalette[I]);
        Finish->SetScalarParameterValue(TEXT("Metallic"), I == 1 ? .08f : .50f);
        Finish->SetScalarParameterValue(TEXT("Roughness"), I == 1 ? .59f : .38f);
        Kit.Finish[I] = Finish;
    }
    Kit.Helmet();
    Kit.Torso();
    if (bMeridian)
    {
        Kit.MeridianDorsalRibs();
        const int32 MaterialCount = FMath::Min(Skin->GetNumMaterials(), static_cast<int32>(UE_ARRAY_COUNT(Meridian::MannyPaint)));
        for (int32 Slot = 0; Slot < MaterialCount; ++Slot)
        {
            if (auto* Paint = Skin->CreateDynamicMaterialInstance(Slot))
            {
                Paint->SetVectorParameterValue(TEXT("Paint Tint"), Meridian::MannyPaint[Slot]);
                Paint->SetVectorParameterValue(TEXT("LogoTint"), Meridian::MannyLogo);
            }
        }
    }
    Kit.Limb(TEXT("RobotUpperArmL"), TEXT("upperarm_l"), TEXT("lowerarm_l"), 8.2, true, false);
    Kit.Limb(TEXT("RobotUpperArmR"), TEXT("upperarm_r"), TEXT("lowerarm_r"), 8.2, true, false);
    Kit.Limb(TEXT("RobotForearmL"), TEXT("lowerarm_l"), TEXT("hand_l"), 7.3, false, true);
    Kit.Limb(TEXT("RobotForearmR"), TEXT("lowerarm_r"), TEXT("hand_r"), 7.3, false, true);
    Kit.Limb(TEXT("RobotThighL"), TEXT("thigh_l"), TEXT("calf_l"), 10.2, false, false);
    Kit.Limb(TEXT("RobotThighR"), TEXT("thigh_r"), TEXT("calf_r"), 10.2, false, false);
    Kit.Limb(TEXT("RobotShinL"), TEXT("calf_l"), TEXT("foot_l"), 8.8, false, false);
    Kit.Limb(TEXT("RobotShinR"), TEXT("calf_r"), TEXT("foot_r"), 8.8, false, false);
    const TCHAR* Style = bMeridian ? TEXT("Meridian Pilot")
        : bServiceMachine ? TEXT("Tide Lamp Service") : bHeavy ? TEXT("Bulwark") : TEXT("Needle");
    UE_LOG(LogRiverlightDojoWardrobe, Display, TEXT("Riverlight robot fit=%s mesh=%s collision=off"), Style, *Source->GetName());
    return true;
}
}

bool RiverlightCyberspace::FitRobot(ACharacter& Fighter, bool bHeavy, bool bServiceMachine)
{
    return FitRobotKit(Fighter, bHeavy, bServiceMachine, false);
}

bool RiverlightCyberspace::FitMeridianPilot(ACharacter& Fighter)
{
    return FitRobotKit(Fighter, false, false, true);
}
