#include "RiverlightWaterfrontProp.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "RiverlightDojoFighter.h"

ARiverlightWaterfrontProp::ARiverlightWaterfrontProp()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("FurnitureRoot")));
}

void ARiverlightWaterfrontProp::AddPiece(UStaticMesh& Mesh, UMaterialInterface* Material,
    const FVector& Offset, const FVector& Size)
{
    auto* Piece = NewObject<UStaticMeshComponent>(this);
    AddInstanceComponent(Piece);
    Piece->SetupAttachment(GetRootComponent());
    Piece->SetMobility(EComponentMobility::Movable);
    Piece->SetStaticMesh(&Mesh);
    Piece->SetMaterial(0, Material);
    Piece->SetRelativeLocation(Offset);
    Piece->SetRelativeScale3D(Size * 0.01);
    Piece->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Piece->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Piece->SetGenerateOverlapEvents(false);
    Piece->SetCanEverAffectNavigation(false);
    Piece->RegisterComponent();
    Pieces.Add(Piece);
}

bool ARiverlightWaterfrontProp::BreakFromThrow(const ARiverlightDojoFighter& Thrower,
    const ARiverlightDojoFighter& Receiver, const FVector& Flight, const FHitResult& Contact)
{
    // A movement sweep identifies the actual solid piece. A glancing or unrelated contact leaves the prop in place.
    const FVector IntoFace = -Contact.ImpactNormal.GetSafeNormal2D();
    const double ApproachSpeed = FVector::DotProduct(Flight, IntoFace);
    if (bBroken || !Pieces.Contains(Cast<UStaticMeshComponent>(Contact.GetComponent())) || ApproachSpeed < 85.0)
    {
        return false;
    }

    bBroken = true;
    const FVector Side = FVector::CrossProduct(FVector::UpVector, IntoFace);
    int32 Simulating = 0;
    for (int32 Index = 0; Index < Pieces.Num(); ++Index)
    {
        auto& Piece = *Pieces[Index];
        Piece.SetCollisionObjectType(ECC_PhysicsBody);
        Piece.SetCollisionResponseToAllChannels(ECR_Ignore);
        Piece.SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
        Piece.SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
        Piece.SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        Piece.SetLinearDamping(0.65f);
        Piece.SetAngularDamping(2.0f);
        Piece.SetSimulatePhysics(true);
        const double Spread = Index - (Pieces.Num() - 1) * 0.5;
        Piece.SetPhysicsLinearVelocity(IntoFace * (ApproachSpeed * 0.27) + Side * (Spread * 23.0)
            + FVector::UpVector * (35.0 + 6.0 * Index));
        Piece.SetPhysicsAngularVelocityInDegrees(Side * (90.0 + 14.0 * Index) + IntoFace * (24.0 * Spread));
        Simulating += Piece.IsSimulatingPhysics();
    }

    UE_LOG(LogTemp, Display,
        TEXT("[RiverlightWaterfrontFight] event=throw_fracture prop=%s attacker=%s receiver=%s contact=%s impact=%s normal_speed_cm_s=%.1f pieces=%d simulating=%d"),
        *GetName(), *Thrower.GetGroundSparId().ToString(), *Receiver.GetGroundSparId().ToString(),
        *GetNameSafe(Contact.GetComponent()), *Contact.ImpactPoint.ToCompactString(), ApproachSpeed, Pieces.Num(), Simulating);
    return true;
}
