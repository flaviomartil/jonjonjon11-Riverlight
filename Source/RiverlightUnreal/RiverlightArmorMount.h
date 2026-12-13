#pragma once

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "ProceduralMeshComponent.h"

inline UProceduralMeshComponent& MountRiverlightArmorPanel(ACharacter& Owner, USkeletalMeshComponent& Skin,
    FName Name, FName Bone)
{
    auto* Panel = NewObject<UProceduralMeshComponent>(&Owner,
        MakeUniqueObjectName(&Owner, UProceduralMeshComponent::StaticClass(), Name), RF_Transient);
    Owner.AddInstanceComponent(Panel);
    Panel->SetupAttachment(&Skin, Bone);
    Panel->SetMobility(EComponentMobility::Movable);
    Panel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Panel->SetGenerateOverlapEvents(false);
    Panel->SetCanEverAffectNavigation(false);
    Panel->SetOwnerNoSee(Skin.bOwnerNoSee);
    return *Panel;
}
