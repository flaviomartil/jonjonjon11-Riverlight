#pragma once

class ARiverlightDojoFighter;
class USkeletalMeshComponent;

enum class ERiverlightDojoUniform { Student, Rival, AnyaSedge };

void DressRiverlightDojoFighter(ARiverlightDojoFighter& Fighter, ERiverlightDojoUniform Choice);
void RefitRiverlightAnyaHem(ARiverlightDojoFighter& Fighter, USkeletalMeshComponent& Skin, bool bVRoid);
