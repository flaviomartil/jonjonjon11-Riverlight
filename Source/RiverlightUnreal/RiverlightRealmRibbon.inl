#pragma once

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/RotationMatrix.h"

namespace RiverlightRealmRibbon
{
    namespace Detail
    {
        constexpr double ClimbFraction = .24;
        constexpr double HeightRatio = .23;
        constexpr double HeightLimit = 25600.0;
        constexpr int32 ColorCount = 6;
        inline const FName RibbonTag(TEXT("RiverlightRealmRibbon"));

        struct FFlightArc
        {
            FVector HorizontalSide;
            double Height;
            double LateralTravel;
        };

        inline FFlightArc ArcFor(const FVector& From, const FVector& To, double Lane)
        {
            const FVector Delta = To - From;
            const double Distance = Delta.Size2D();
            FVector Axis = Delta.GetSafeNormal2D();
            // Choose the same physical side when a rider travels in the opposite direction.
            if (Axis.X < 0.0 || (Axis.X == 0.0 && Axis.Y < 0.0))
            {
                Axis = -Axis;
            }
            const FVector Side = FVector::CrossProduct(FVector::UpVector, Axis)
                .GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector::RightVector);
            return {Side, FMath::Min(Distance * HeightRatio, HeightLimit),
                FMath::Min(Distance * .018, 2100.0) + Lane};
        }

        inline double Ramp(double Time)
        {
            const double X = FMath::Clamp(Time / ClimbFraction, 0.0, 1.0);
            return X * X * X * (10.0 + X * (-15.0 + X * 6.0));
        }

        inline double RampSlope(double Time)
        {
            const double X = FMath::Clamp(Time / ClimbFraction, 0.0, 1.0);
            return 30.0 * FMath::Square(X * (1.0 - X)) / ClimbFraction;
        }

        inline double LateralEnvelope(double Time)
        {
            return 16.0 * FMath::Square(Time * (1.0 - Time));
        }

        inline double LateralSlope(double Time)
        {
            return 32.0 * Time * (1.0 - Time) * (1.0 - 2.0 * Time);
        }
    }

    inline FVector FlightPosition(const FVector& From, const FVector& To, double Progress, double Lane = 0.0)
    {
        const double Time = FMath::Clamp(Progress, 0.0, 1.0);
        const Detail::FFlightArc Arc = Detail::ArcFor(From, To, Lane);
        const double Height = Arc.Height * Detail::Ramp(Time) * Detail::Ramp(1.0 - Time)
            * (.88 + .12 * FMath::Sin(UE_DOUBLE_PI * Time));
        return FMath::Lerp(From, To, Time) + FVector::UpVector * Height
            + Arc.HorizontalSide * (Arc.LateralTravel * Detail::LateralEnvelope(Time));
    }

    inline FVector FlightTangent(const FVector& From, const FVector& To, double Progress, double Lane = 0.0)
    {
        const double Time = FMath::Clamp(Progress, 0.0, 1.0);
        const Detail::FFlightArc Arc = Detail::ArcFor(From, To, Lane);
        const double Rise = Detail::Ramp(Time);
        const double Descend = Detail::Ramp(1.0 - Time);
        const double Crown = .88 + .12 * FMath::Sin(UE_DOUBLE_PI * Time);
        const double CrownSlope = .12 * UE_DOUBLE_PI * FMath::Cos(UE_DOUBLE_PI * Time);
        const double RiseSlope = Detail::RampSlope(Time) * Descend - Rise * Detail::RampSlope(1.0 - Time);
        const double Vertical = Arc.Height * (RiseSlope * Crown + Rise * Descend * CrownSlope);
        const FVector Direction = To - From + FVector::UpVector * Vertical
            + Arc.HorizontalSide * (Arc.LateralTravel * Detail::LateralSlope(Time));
        return Direction.GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector::ForwardVector);
    }

    inline int32 BuildDressing(AActor& Owner, USceneComponent& Root, UStaticMesh& Cube, UMaterialInterface& Emitter,
        const FVector& CityStation, const FVector& BayStation)
    {
        TInlineComponentArray<UInstancedStaticMeshComponent*> Previous(&Owner);
        if (FVector::DistSquared(CityStation, BayStation) < FMath::Square(800.0))
        {
            return 0;
        }

        // Color runs from cyan and violet at the night side to coral and gold at the shore.
        constexpr double Waypoints[] = {.018, .052, .104, .172, .265, .374, .486, .598, .707, .817, .902, .952, .982};
        const FLinearColor Colors[] = {{.065f, 1.45f, 2.80f}, {.25f, .49f, 2.45f}, {.86f, .22f, 1.81f},
            {1.80f, .24f, .73f}, {2.25f, .61f, .20f}, {1.95f, 1.15f, .39f}};
        static_assert(UE_ARRAY_COUNT(Colors) == Detail::ColorCount);
        TArray<FTransform> Instances[Detail::ColorCount];
        const FTransform RootTransform = Root.GetComponentTransform();

        auto Bar = [&RootTransform](TArray<FTransform>& Batch, const FVector& A, const FVector& B,
            double Width, double Thickness)
        {
            const FVector Delta = B - A;
            const FVector Scale(Delta.Size() * .01, Width * .01, Thickness * .01);
            const FTransform World(FRotationMatrix::MakeFromX(Delta).ToQuat(), (A + B) * .5, Scale);
            Batch.Add(World.GetRelativeTransform(RootTransform));
        };

        for (const double Progress : Waypoints)
        {
            const FVector At = FlightPosition(CityStation, BayStation, Progress);
            const FVector Forward = FlightTangent(CityStation, BayStation, Progress);
            const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward)
                .GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector::RightVector);
            const FVector Up = FVector::CrossProduct(Forward, Right);
            const double Radius = 315.0 + 575.0 * FMath::Sin(UE_DOUBLE_PI * Progress);
            const int32 ColorIndex = FMath::Min(Detail::ColorCount - 1,
                FMath::FloorToInt32(Progress * Detail::ColorCount));
            TArray<FTransform>& Batch = Instances[ColorIndex];

            // Leave the sky, horizon and route center open between two broken arc wings.
            for (const double Sign : {-1.0, 1.0})
            {
                auto Point = [&](double Angle)
                {
                    return At + Right * (Sign * Radius * FMath::Cos(Angle))
                        + Up * (Radius * FMath::Sin(Angle));
                };
                for (int32 Segment = 0; Segment < 6; ++Segment)
                {
                    const double Angle = FMath::DegreesToRadians(9.0 + Segment * 9.0);
                    Bar(Batch, Point(Angle), Point(Angle + FMath::DegreesToRadians(7.0)), 17.0, 21.0);
                }
                const FVector Trail = At + Right * Sign * (Radius + 84.0) + Up * 135.0;
                Bar(Batch, Trail - Forward * (Radius * .68), Trail + Forward * (Radius * .80), 14.0, 14.0);
            }
        }

        int32 Count = 0;
        for (int32 Index = 0; Index < Detail::ColorCount; ++Index)
        {
            if (Instances[Index].IsEmpty())
            {
                continue;
            }
            auto* Component = NewObject<UInstancedStaticMeshComponent>(&Owner);
            Component->ComponentTags.Add(Detail::RibbonTag);
            Component->SetupAttachment(&Root);
            Component->SetMobility(Root.GetMobility());
            Component->SetStaticMesh(&Cube);
            if (UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(&Emitter, Component))
            {
                Material->SetVectorParameterValue(TEXT("Color"), Colors[Index]);
                Component->SetMaterial(0, Material);
            }
            else
            {
                Component->SetMaterial(0, &Emitter);
            }
            Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Component->SetGenerateOverlapEvents(false);
            Component->SetCanEverAffectNavigation(false);
            Component->SetCastShadow(false);
            Component->SetCullDistances(16500, 20500);
            Owner.AddInstanceComponent(Component);
            Component->AddInstances(Instances[Index], false, false, false);
            Component->RegisterComponent();
            Count += Component->GetInstanceCount();
        }
        for (UInstancedStaticMeshComponent* Instance : Previous)
        {
            if (Instance->ComponentHasTag(Detail::RibbonTag))
            {
                Instance->DestroyComponent();
            }
        }
        return Count;
    }
}
