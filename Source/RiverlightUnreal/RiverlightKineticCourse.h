#pragma once

class UWorld;
class USpringArmComponent;
class AActor;

AActor* BuildRiverlightKineticCourse(UWorld& World);
double ResolveRiverlightKineticEntryShoulder(const USpringArmComponent& Boom);
