#pragma once

#include "Algo/Reverse.h"
#include "CoreMinimal.h"

// Cross sections taper independently, following the editable Keelguard loft approach.
namespace RiverlightPanel
{
struct FSection
{
    double Along;
    double Width;
    double Depth;
    double Bevel;
    double Offset = 0;
};

struct FMesh
{
    TArray<FVector> Positions;
    TArray<int32> Indices;
    TArray<FVector> Normals;

    void Face(TArray<FVector> Points, const FVector& Outward)
    {
        FVector Normal = FVector::CrossProduct(Points[2] - Points[0], Points[1] - Points[0]).GetSafeNormal();
        if (FVector::DotProduct(Normal, Outward) < 0)
        {
            Algo::Reverse(Points);
            Normal *= -1;
        }
        const int32 Start = Positions.Num();
        Positions.Append(Points);
        Normals.AddDefaulted(Points.Num());
        for (int32 I = 0; I < Points.Num(); ++I)
        {
            Normals[Start + I] = Normal;
        }
        for (int32 I = 2; I < Points.Num(); ++I)
        {
            Indices.Append({Start, Start + I - 1, Start + I});
        }
    }

    void Loft(const FVector& Origin, const FVector& Axis, const FVector& Across, const FVector& Front,
        std::initializer_list<FSection> Profile)
    {
        TArray<FVector> Prev;
        for (const FSection& Ring : Profile)
        {
            const FVector Center = Origin + Axis * Ring.Along + Front * Ring.Offset;
            const double W = Ring.Width, D = Ring.Depth, B = Ring.Bevel;
            TArray<FVector> Next;
            for (const FVector2D& P : {FVector2D(W-B,D), FVector2D(W,D-B), FVector2D(W,B-D), FVector2D(W-B,-D),
                FVector2D(B-W,-D), FVector2D(-W,B-D), FVector2D(-W,D-B), FVector2D(B-W,D)})
            {
                Next.Add(Center + Across * P.X + Front * P.Y);
            }
            if (Prev.IsEmpty())
            {
                Face(Next, -Axis);
            }
            else
            {
                for (int32 I = 0; I < 8; ++I)
                {
                    const int32 J = (I + 1) % 8;
                    Face({Prev[I], Next[I], Next[J], Prev[J]}, (Next[I] + Next[J]) * 0.5 - Center);
                }
            }
            Prev = MoveTemp(Next);
        }
        Face(MoveTemp(Prev), Axis);
    }
};
}
