#include "RiverlightCyberspace.h"

#include "RiverlightPanelGeometry.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RiverlightLiveCourtyard.h"
#include "ProceduralMeshComponent.h"

namespace
{
using namespace RiverlightPanel;
enum EFinish { Ceramic, Alloy, Edge, Mat, Cyan, Amber, FinishCount };
const FLinearColor Colors[] = {
    {0.028f, 0.041f, 0.057f}, {0.10f, 0.15f, 0.20f}, {0.22f, 0.30f, 0.35f},
    {0.068f, 0.091f, 0.105f}, {0.035f, 0.78f, 1.32f}, {1.85f, 0.46f, 0.085f}
};

struct FSector
{
    AActor& Stage;
    USceneComponent& Root;
    UStaticMesh& Cube;
    UMaterialInstanceDynamic* Materials[FinishCount];
    FMesh Shapes[FinishCount];

    void Shell(EFinish Finish, const FVector& At, const FVector& Size, double Yaw = 0.0, double Lean = 0.0)
    {
        const FVector Front = FRotator(0, Yaw, 0).RotateVector(FVector::ForwardVector);
        const FVector Across = FVector::CrossProduct(FVector::UpVector, Front);
        const double W = Size.Y * 0.5, D = Size.X * 0.5, H = Size.Z * 0.5;
        const double C = FMath::Min(W, D) * 0.30;
        Shapes[Finish].Loft(At, FVector::UpVector, Across, Front, {
            {-H, W * .88, D * .88, C}, {-H * .64, W, D, C},
            {H * .56, W, D, C, Lean * .85}, {H, W * .84, D * .77, C, Lean}
        });
    }

    void Solid(const TCHAR* Name, const FVector& At, const FVector& Size, EFinish Finish, FName Tag = NAME_None)
    {
        auto* Mesh = NewObject<UStaticMeshComponent>(&Stage, Name);
        Stage.AddInstanceComponent(Mesh);
        Mesh->SetupAttachment(&Root);
        Mesh->SetMobility(EComponentMobility::Static);
        Mesh->SetStaticMesh(&Cube);
        Mesh->SetMaterial(0, Materials[Finish]);
        Mesh->SetRelativeTransform(FTransform(FQuat::Identity, At, Size / 100.0));
        Mesh->SetCollisionProfileName(TEXT("BlockAll"));
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetHiddenInGame(!Tag.IsNone());
        if (!Tag.IsNone())
        {
            Mesh->ComponentTags.Add(Tag);
        }
        Mesh->RegisterComponent();
    }

    void Label(const TCHAR* Name, const TCHAR* Text, const FVector& At, float Size)
    {
        auto* Sign = NewObject<UTextRenderComponent>(&Stage, Name);
        Stage.AddInstanceComponent(Sign);
        Sign->SetupAttachment(&Root);
        Sign->SetRelativeLocation(At);
        Sign->SetRelativeRotation(FRotator(0, 180, 0));
        Sign->SetHorizontalAlignment(EHTA_Center);
        Sign->SetVerticalAlignment(EVRTA_TextCenter);
        Sign->SetTextRenderColor(FColor(176, 217, 233));
        Sign->SetText(FText::FromString(Text));
        Sign->SetWorldSize(Size);
        Sign->RegisterComponent();
    }

    void Finish()
    {
        auto* Mesh = NewObject<UProceduralMeshComponent>(&Stage, TEXT("SectorPanelGeometry"));
        Stage.AddInstanceComponent(Mesh);
        Mesh->SetupAttachment(&Root);
        Mesh->SetCollisionProfileName(TEXT("NoCollision"));
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetMobility(EComponentMobility::Static);
        for (int32 I = 0; I < FinishCount; ++I)
        {
            const FMesh& Shape = Shapes[I];
            if (!Shape.Indices.IsEmpty())
            {
                Mesh->CreateMeshSection_LinearColor(I, Shape.Positions, Shape.Indices, Shape.Normals, {}, {}, {}, false);
                Mesh->SetMaterial(I, Materials[I]);
            }
        }
        Mesh->RegisterComponent();
    }
};

void LightSector(UWorld& World, bool bTraining)
{
    if (auto* Key = World.SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-49, 142, 0)))
    {
        auto* Light = CastChecked<UDirectionalLightComponent>(Key->GetLightComponent());
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetIntensity(bTraining ? 13500.f : 10500.f);
        Light->SetLightColor(FLinearColor(.76f, .88f, 1.f));
    }
    if (auto* Rim = World.SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-18, -51, 0)))
    {
        auto* Light = CastChecked<UDirectionalLightComponent>(Rim->GetLightComponent());
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetCastShadows(false);
        Light->SetIntensity(2300.f);
        Light->SetLightColor(FLinearColor(1.f, .66f, .43f));
    }
    if (auto* Haze = World.SpawnActor<AExponentialHeightFog>(FVector(0, 0, -190), FRotator::ZeroRotator))
    {
        auto* Fog = Haze->GetComponent();
        Fog->SetFogDensity(.022f);
        Fog->SetFogHeightFalloff(.15f);
        Fog->SetStartDistance(1700.f);
        Fog->SetFogInscatteringColor(FLinearColor(.027f, .062f, .097f));
    }
    if (auto* Exposure = World.SpawnActor<APostProcessVolume>())
    {
        Exposure->bUnbound = true;
        Exposure->Settings.bOverride_AutoExposureMinBrightness = true;
        Exposure->Settings.bOverride_AutoExposureMaxBrightness = true;
        Exposure->Settings.AutoExposureMinBrightness = 10.0f;
        Exposure->Settings.AutoExposureMaxBrightness = 10.0f;
        Exposure->Settings.bOverride_MotionBlurAmount = true;
        Exposure->Settings.MotionBlurAmount = 0.f;
    }
}

bool BuildSector(UWorld& World, bool bTraining)
{
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Body = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Riverlight/Art/Cyberspace/M_SectorAlloy.M_SectorAlloy"));
    auto* Emission = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Riverlight/Art/Cyberspace/M_SectorEmitter.M_SectorEmitter"));
    if (!Cube || !Body || !Emission)
    {
        return false;
    }
    auto* Stage = World.SpawnActor<AActor>();
    if (!Stage)
    {
        return false;
    }
    Stage->Tags.Add(TEXT("RiverlightCyberspace"));
    auto* Root = NewObject<USceneComponent>(Stage, TEXT("SectorRoot"));
    Stage->AddInstanceComponent(Root);
    Stage->SetRootComponent(Root);
    Root->SetMobility(EComponentMobility::Static);
    Root->RegisterComponent();
    FSector Sector{*Stage, *Root, *Cube, {}, {}};
    for (int32 I = 0; I < FinishCount; ++I)
    {
        auto* Material = UMaterialInstanceDynamic::Create(I < Cyan ? Body : Emission, Stage);
        Material->SetVectorParameterValue(TEXT("Color"), Colors[I]);
        Material->SetScalarParameterValue(TEXT("Metallic"), I == Alloy || I == Edge ? .58f : .08f);
        Material->SetScalarParameterValue(TEXT("Roughness"), I == Mat ? .88f : .46f);
        Sector.Materials[I] = Material;
    }

    TArray<AActor*> LegacyArt;
    UGameplayStatics::GetAllActorsWithTag(&World,
        bTraining ? TEXT("RiverlightAcademyArt") : TEXT("RiverlightSunlitOutdoorArt"), LegacyArt);
    for (AActor* Actor : LegacyArt)
    {
        Actor->SetActorHiddenInGame(true);
        Actor->SetActorEnableCollision(false);
    }
    if (bTraining)
    {
        Sector.Solid(TEXT("AcademyFloorCollision"), {15,0,-60}, {2300,1850,120}, Ceramic);
        Sector.Shell(Alloy, {0,0,0.8}, {1260,836,1.6});
        for (double X : {-410., 0., 410.})
        {
            Sector.Shell(Mat, {X,0,2.1}, {405,793,1.7});
        }
        for (double Side : {-1., 1.})
        {
            Sector.Shell(Amber, {0,Side*393,3.05}, {1192,3,0.5});
            for (int32 Meter = -5; Meter <= 5; ++Meter)
            {
                Sector.Shell(Amber, {Meter*100.,Side*381,3.1}, {4,24,0.5});
            }
        }
        for (int32 I = 0; I < 8; ++I)
        {
            const double Angle = I * UE_DOUBLE_PI / 4.;
            Sector.Shell(Amber, {100*FMath::Cos(Angle),100*FMath::Sin(Angle),3.2}, {27,4,0.5}, I*45.+90.);
        }
        const FVector Marker = ARiverlightLiveCourtyard::RelayGroupMarker;
        Sector.Shell(Alloy, Marker + FVector(0, 0, 3.1), {74, 62, 1});
        for (const double Offset : {-21., 0., 21.})
        {
            Sector.Shell(Amber, Marker + FVector(Offset, 0, 3.8), {7, 42, 0.6});
        }
        Sector.Solid(TEXT("RelayRunWall"), {-966,647,116}, {68,492,232}, Ceramic, TEXT("RiverlightWallRun"));
        Sector.Shell(Alloy, {-966,647,116}, {76,505,63});
        Sector.Shell(Ceramic, {-966,647,116}, {70,494,232});
        Sector.Shell(Cyan, {-930,647,122}, {3,442,2});
        Sector.Shell(Amber, {-928,470,143}, {3,80,8});
        Sector.Shell(Amber, {-928,430,143}, {3,5,20});
        Sector.Shell(Amber, {-928,510,143}, {3,5,20});
        Sector.Solid(TEXT("RelayMantleDeck"), {-709,700,120}, {189,198,240}, Ceramic, TEXT("RiverlightWallClimb"));
        Sector.Shell(Ceramic, {-709,700,116}, {194,203,232});
        Sector.Shell(Alloy, {-709,700,60}, {198,206,63});
        Sector.Shell(Edge, {-709,700,228}, {190,199,24});
        Sector.Shell(Amber, {-709,601,230}, {148,3,3});
        Sector.Label(TEXT("TransitDrills"), TEXT("TRAVERSE BAY"), {-930,720,195}, 15);
        // Split inlays toward the straight wall lane and the deck face.
        for (double Y : {436., 478., 520., 562.})
        {
            Sector.Shell(Cyan, {-874,Y,2.5}, {4,22,1.2});
            Sector.Shell(Amber, {-709,Y,2.5}, {19,4,1.2});
        }
        Sector.Shell(Amber, {-733,597,181}, {4,3,32});
        Sector.Shell(Amber, {-685,597,181}, {4,3,32});
        Sector.Solid(TEXT("RelayVaultHurdle"), {-484,556,26}, {142,22,52}, Alloy, TEXT("RiverlightRelayVault"));
        Sector.Shell(Alloy, {-484,556,25}, {142,22,50});
        Sector.Shell(Cyan, {-484,556,51}, {142,22,2});
        for (double X : {-552., -416.})
        {
            Sector.Shell(Cyan, {X,481,2.4}, {3,111,1});
            Sector.Shell(Cyan, {X,620,2.4}, {3,91,1});
        }
        Sector.Shell(Alloy, {632,625,278}, {472,74,68}, -12, -42);
        Sector.Shell(Edge, {723,710,328}, {434,55,42}, -12, -29);
        Sector.Shell(Cyan, {590,602,253}, {275,3,2}, -12);
        Sector.Label(TEXT("RelayTitle"), TEXT("RELAY COURT"), {420,620,280}, 26);
    }
    else
    {
        Sector.Solid(TEXT("MeadowFloor"), {1450,0,-50}, {8100,6000,100}, Ceramic);
        for (int32 I = 0; I < 7; ++I)
        {
            const double X = -900. + I * 216.;
            Sector.Shell(Alloy, {X,0,.85}, {209,330,1.7});
            for (double Side : {-1., 1.})
            {
                Sector.Shell(Cyan, {X,Side*156,1.6}, {180,3,1});
            }
        }
        // Keep the centerline gate and exhibit clear. The receiver spans the far-side terraces.
        Sector.Shell(Ceramic, {790,-517,34}, {1030,372,68}, -12, -75);
        Sector.Shell(Alloy, {833,-643,103}, {752,288,106}, -12, -110);
        Sector.Shell(Edge, {935,-760,220}, {523,193,175}, -12, -90);
        Sector.Shell(Ceramic, {1110,512,52}, {1190,516,105}, 18, -50);
        Sector.Shell(Alloy, {1320,615,146}, {881,345,144}, 18, -165);
        Sector.Shell(Cyan, {790,-531,104}, {468,4,3}, -12);
        for (int32 I = 0; I < 4; ++I)
        {
            Sector.Shell(I == 0 ? Edge : Alloy, {989+I*171.,-475+I*106.,382+I*86.},
                {950-I*113.,122-I*13.,68-I*7.}, 31, -66);
        }
        Sector.Shell(Amber, {210,-178,2}, {146,10,2}, -7);
        Sector.Shell(Amber, {220,178,2}, {116,10,2}, 7);
        Sector.Label(TEXT("IngressTitle"), TEXT("LATCHPOINT"), {530,-455,186}, 29);
    }

    for (int32 I = 0; I < 6; ++I)
    {
        const double X = (bTraining ? 1770. : 2330.) + I * 510.;
        const double Y = I % 2 == 0 ? -880. - I * 115. : 920. + I * 196.;
        Sector.Shell(Ceramic, {X,Y,35+I*77.}, {1520,210+I*41.,113}, Y < 0 ? -24 : 15, -160);
        Sector.Shell(Alloy, {X+218,Y,193+I*77.}, {965,117,55}, Y < 0 ? -24 : 15, -46);
    }
    Sector.Finish();
    LightSector(World, bTraining);
    return true;
}
}

bool RiverlightCyberspace::IsArrival(const UWorld& World)
{
    return World.WorldType == EWorldType::Game && World.GetNetMode() == NM_Standalone
        && World.GetMapName().EndsWith(TEXT("SunlitRuin"));
}

bool RiverlightCyberspace::BuildArrival(UWorld& World)
{
    return BuildSector(World, false);
}

bool RiverlightCyberspace::BuildTraining(UWorld& World)
{
    return BuildSector(World, true);
}
