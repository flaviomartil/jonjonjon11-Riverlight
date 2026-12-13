#include "RiverlightContactEffect.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

void FRiverlightContactEffect::Prepare(AActor& Stage, ERiverlightContactScene InScene)
{
    if (IsReady())
    {
        return;
    }
    Scene = InScene;
    bReduced = Scene != ERiverlightContactScene::Rural
        && FParse::Param(FCommandLine::Get(), TEXT("RiverlightReducedContactFX"));
    Lifetime = bReduced ? 0.10 : Scene == ERiverlightContactScene::Moon ? 0.16 : 0.20;
    auto* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UMaterialInterface* Emissive = GEngine ? GEngine->EmissiveMeshMaterial.Get() : nullptr;
    if (!Sphere || !Emissive)
    {
        UE_LOG(LogTemp, Warning, TEXT("Riverlight contact FX could not load contact effect assets"));
        return;
    }

    auto* EffectRoot = NewObject<USceneComponent>(&Stage, NAME_None, RF_Transient);
    auto* Material = UMaterialInstanceDynamic::Create(Emissive, EffectRoot);
    if (!Material)
    {
        return;
    }
    Stage.AddInstanceComponent(EffectRoot);
    EffectRoot->SetupAttachment(Stage.GetRootComponent());
    EffectRoot->SetMobility(EComponentMobility::Movable);
    EffectRoot->RegisterComponent();
    // The engine emissive material supports static meshes without the instancing usage flag.
    for (int32 Index = 0; Index < (bReduced ? 2 : 3); ++Index)
    {
        auto* Spark = NewObject<UStaticMeshComponent>(&Stage, NAME_None, RF_Transient);
        Stage.AddInstanceComponent(Spark);
        Spark->SetupAttachment(EffectRoot);
        Spark->SetMobility(EComponentMobility::Movable);
        Spark->SetStaticMesh(Sphere);
        Spark->SetMaterial(0, Material);
        Spark->SetCollisionProfileName(TEXT("NoCollision"));
        Spark->SetGenerateOverlapEvents(false);
        Spark->SetCanEverAffectNavigation(false);
        Spark->SetCastShadow(false);
        Spark->RegisterComponent();
        Sparks[Index] = Spark;
    }
    EffectRoot->SetHiddenInGame(true, true);
    Root = EffectRoot;
    Tint = Material;
}

void FRiverlightContactEffect::Play(const FVector& Point, const FVector& Direction, bool bBlocked,
    uint32 StrikerId, uint32 ReceiverId, const FVector& AcceptedPoint)
{
    auto* EffectRoot = Root.Get();
    auto* Material = Tint.Get();
    if (!EffectRoot || !Material)
    {
        return;
    }
    Clear(TEXT("replaced"));
    EffectRoot->SetWorldTransform(FTransform(Direction.Rotation(), Point));
    bGuard = bBlocked;
    const bool bMoon = Scene == ERiverlightContactScene::Moon;
    const bool bRural = Scene == ERiverlightContactScene::Rural;
    const FLinearColor Color = bBlocked ? FLinearColor(0.10f, 1.30f, 2.40f)
        : bMoon ? FLinearColor(0.56f, 0.99f, 2.40f) : FLinearColor(2.40f, 0.67f, 0.09f);
    Material->SetVectorParameterValue(TEXT("Color"), Color * (bRural ? 950.f : bReduced ? 8.f : 20.f));

    if (bBlocked)
    {
        const FVector Center = bRural ? FVector(0, 0, 5) : FVector::ZeroVector;
        Pieces[0] = FTransform(FRotator(0, 90, 0), Center, FVector(0.31, 0.060, 0.060));
        Pieces[1] = FTransform(FRotator(bRural ? 72 : 90, 0, 0), Center, FVector(0.25, 0.046, 0.046));
    }
    else
    {
        Pieces[0] = FTransform(FRotator(bRural ? 34 : 0, 0, 0), FVector(8, 0, bRural ? 8 : 0), FVector(0.34, 0.060, 0.060));
        Pieces[1] = FTransform(FRotator(14, -43, 0), FVector(6, -10, 2), FVector(0.26, 0.044, 0.044));
        Pieces[2] = FTransform(FRotator(18, 46, 0), FVector(6, 10, 4), FVector(0.24, 0.044, 0.044));
        if (bMoon)
        {
            Pieces[1] = FTransform(FRotator(0, -20, 0), FVector(8, -4, 0), FVector(0.24, 0.036, 0.036));
            Pieces[2] = FTransform(FRotator(12, 20, 0), FVector(7, 4, 2), FVector(0.20, 0.035, 0.035));
        }
    }

    UWorld* World = EffectRoot->GetWorld();
    StartedAt = World->GetTimeSeconds();
    Update();
    EffectRoot->SetHiddenInGame(false, true);
    if (auto* Third = Sparks[2].Get())
    {
        Third->SetHiddenInGame(bBlocked);
    }
    World->GetTimerManager().SetTimer(Timer, FTimerDelegate::CreateWeakLambda(EffectRoot, [this] { Update(); }),
        1.f / 30.f, true);
    if (bRural)
    {
        UE_LOG(LogTemp, Display, TEXT("Riverlight kinetic course event=contact_fx kind=%s x_cm=%.3f y_cm=%.3f z_cm=%.3f lifetime_ms=%.0f"),
            bBlocked ? TEXT("block") : TEXT("hit"), AcceptedPoint.X, AcceptedPoint.Y, AcceptedPoint.Z, Lifetime * 1000);
    }
    else
    {
        UE_LOG(LogTemp, Display, TEXT("[RiverlightContactFX] event=contact_fx scene=%s outcome=%s striker_id=%u receiver_id=%u x_cm=%.3f y_cm=%.3f z_cm=%.3f dir_x=%.3f dir_y=%.3f dir_z=%.3f lifetime_ms=%.0f reduced=%d"),
            bMoon ? TEXT("moon_ground") : TEXT("academy"), bBlocked ? TEXT("block") : TEXT("hit"), StrikerId, ReceiverId,
            Point.X, Point.Y, Point.Z, Direction.X, Direction.Y, Direction.Z, Lifetime * 1000, bReduced);
    }
}

void FRiverlightContactEffect::Update()
{
    auto* EffectRoot = Root.Get();
    if (!EffectRoot)
    {
        return;
    }
    const double Age = EffectRoot->GetWorld()->GetTimeSeconds() - StartedAt;
    if (Age >= Lifetime)
    {
        Clear(TEXT("expired"));
        return;
    }
    if (Scene == ERiverlightContactScene::Rural)
    {
        for (int32 Index = 0; Index < (bGuard ? 2 : 3); ++Index)
        {
            Sparks[Index]->SetRelativeTransform(Pieces[Index]);
        }
        const double Scale = FMath::GetMappedRangeValueClamped(FVector2D(0.08, Lifetime), FVector2D(1.0, 0.12), Age);
        EffectRoot->SetWorldScale3D(FVector(Scale));
        return;
    }

    const double Progress = Age / Lifetime;
    const double Size = (Scene == ERiverlightContactScene::Moon ? 0.73 : 1.0) * (bReduced ? 0.66 : 1.0);
    const double Fade = FMath::Square(1.0 - Progress);
    for (int32 Index = 0; Index < ((bGuard || bReduced) ? 2 : 3); ++Index)
    {
        FTransform Shape = Pieces[Index];
        const FVector Axis = Shape.GetRotation().GetForwardVector();
        Shape.SetTranslation((Shape.GetTranslation() + Axis * (bGuard ? 0.0 : 15.0 * Progress)) * Size);
        Shape.SetScale3D(Shape.GetScale3D() * FVector(1.0 + Progress, 1.0, 1.0) * Size * Fade);
        Sparks[Index]->SetRelativeTransform(Shape);
    }
}

void FRiverlightContactEffect::Clear(const TCHAR* Reason)
{
    auto* EffectRoot = Root.Get();
    if (!EffectRoot || !EffectRoot->GetWorld() || !EffectRoot->GetWorld()->GetTimerManager().TimerExists(Timer))
    {
        return;
    }
    EffectRoot->GetWorld()->GetTimerManager().ClearTimer(Timer);
    EffectRoot->SetHiddenInGame(true, true);
    if (Scene == ERiverlightContactScene::Rural)
    {
        if (FCString::Strcmp(Reason, TEXT("end_play")) != 0)
        {
            UE_LOG(LogTemp, Display, TEXT("Riverlight kinetic course event=contact_fx_clear reason=%s"), Reason);
        }
    }
    else
    {
        UE_LOG(LogTemp, Display, TEXT("[RiverlightContactFX] event=contact_fx_clear scene=%s reason=%s"),
            Scene == ERiverlightContactScene::Moon ? TEXT("moon_ground") : TEXT("academy"), Reason);
    }
}
