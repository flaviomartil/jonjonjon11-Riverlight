void ARiverlightNeonBattleDirector::AddFlash(const FVector& Location, const FVector& Direction,
    float Radius, float Length, EFlashStyle Style)
{
    FFlash& Flash = Flashes[FlashCursor];
    FlashCursor = (FlashCursor + 1) % CombatFlashSlots;
    Flash.Location = Location;
    Flash.Direction = Direction.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
    Flash.Radius = Radius;
    Flash.Length = Length;
    Flash.Style = Style;
    Flash.Life = Flash.Duration = Length > 300.f ? .33f : .20f;
}

void ARiverlightNeonBattleDirector::RecordFacadeEffect(const FVector& Location,
    const FVector& Direction, bool bFrameFailure)
{
    const int32 First = CombatFlashSlots;
    const int32 End = First + FacadeFlashSlots;
    for (int32 Index = First; Index < End; ++Index)
    {
        const FFlash& Existing = Flashes[Index];
        if (!bFrameFailure && Existing.Life > .20f &&
            FVector::DistSquared(Existing.Location, Location) < FMath::Square(130.0))
        {
            return;
        }
    }

    FFlash& Flash = Flashes[First + FacadeFlashCursor];
    FacadeFlashCursor = (FacadeFlashCursor + 1) % FacadeFlashSlots;
    Flash.Location = Location;
    Flash.Direction = Direction.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
    Flash.Radius = bFrameFailure ? 150.f : 68.f;
    Flash.Length = bFrameFailure ? 285.f : 157.f;
    Flash.Style = EFlashStyle::Facade;
    Flash.Life = Flash.Duration = bFrameFailure ? .43f : .31f;
}

void ARiverlightNeonBattleDirector::PresentChi()
{
    for (int32 Index = 0; Index < ChiShotSlots; ++Index)
    {
        const FChiShot& Shot = ChiShots[Index];
        if (Shot.Remaining <= 0.f)
        {
            continue;
        }
        const bool bCharged = Shot.Charge > 0.f;
        const FQuat Frame = Shot.Direction.ToOrientationQuat();
        const double Size = bCharged ? FMath::Lerp(.61, .95, static_cast<double>(Shot.Charge)) : .27;
        Batches[ChiCore].Transforms[Index] = FTransform(Frame, Shot.Position, FVector(Size * 1.28, Size, Size));
        Batches[ChiWake].Transforms[Index] = FTransform(Frame,
            Shot.Position - Shot.Direction * (bCharged ? 94.0 : 47.0),
            bCharged ? FVector(1.65, .20, .20) : FVector(.83, .083, .083));
        if (bCharged)
        {
            Batches[ChiBloom].Transforms[Index] = FTransform(Frame, Shot.Position - Shot.Direction * 15.0,
                FVector(Size * 1.58, Size * 1.12, Size * 1.12));
        }
    }
    if (ChiPreviewCharge > 0.f)
    {
        const double Pulse = FMath::Sin(Elapsed * 18.0) * .022;
        const double Size = .12 + ChiPreviewCharge * .40 + Pulse;
        Batches[ChiBloom].Transforms[ChiShotSlots] = FTransform(FQuat::Identity, ChiPreviewHand, FVector(Size));
    }
}

void ARiverlightNeonBattleDirector::PresentImpact(int32 Index, const FFlash& Flash)
{
    const double Remaining = FMath::Clamp(Flash.Life / Flash.Duration, 0.f, 1.f);
    const double Age = 1.0 - Remaining;
    const double Expansion = 1.0 - Remaining * Remaining;
    const double Fade = FMath::Sqrt(Remaining);
    const FVector Forward = Flash.Direction;
    const bool bFacade = Flash.Style == EFlashStyle::Facade;
    const bool bSmash = Flash.Style == EFlashStyle::Smash;
    const bool bRail = Flash.Style == EFlashStyle::Rail;
    const bool bKick = Flash.Style == EFlashStyle::Kick;
    const bool bRing = bSmash || bKick || bRail;
    const double CoreScale = Flash.Style == EFlashStyle::Trail || bRail ? 1.0 : .44;
    const double Width = Flash.Radius * (.64 + 1.1 * Age) * Fade * CoreScale;
    const double CoreLength = Flash.Length * Fade * CoreScale * (bSmash ? .55 : bRail ? 1.0 : .90);
    if (!bFacade)
    {
        Batches[Impact].Transforms[Index] = FTransform(Forward.Rotation(), Flash.Location,
            FVector(CoreLength, Width, Width) * .01);
    }
    if (Flash.Style == EFlashStyle::Trail)
    {
        return;
    }

    const FVector Normal = bKick ? (Forward * .46 + FVector::UpVector).GetSafeNormal() : Forward;
    const FMatrix Frame = FRotationMatrix::MakeFromX(Normal);
    const FVector Right = Frame.GetScaledAxis(EAxis::Y);
    const FVector Up = Frame.GetScaledAxis(EAxis::Z);
    const double Drift = bRail ? 75.0 : bSmash ? Flash.Length * .24 : Flash.Length * .27;
    const FVector Center = Flash.Location + Forward * (Drift * Age);

    if (bRing)
    {
        auto& Rings = Batches[ImpactRing].Transforms;
        const int32 Count = bSmash || bRail ? ImpactRingSegments : 8;
        const double AngularStep = UE_DOUBLE_TWO_PI / ImpactRingSegments;
        const double RingRadius = Flash.Radius * (.60 + (bRail ? 1.7 : bSmash ? 3.5 : 2.7) * Expansion);
        const double Thickness = (bSmash ? 13.0 : 8.0) * Fade;
        const double SegmentLength = RingRadius * AngularStep * (bSmash ? .91 : .79);
        for (int32 Part = 0; Part < Count; ++Part)
        {
            const double Angle = Part * AngularStep + (bKick ? Age * 1.2 : 0.0);
            const FVector Radial = Right * FMath::Cos(Angle) + Up * FMath::Sin(Angle);
            const FVector Tangent = FVector::CrossProduct(Normal, Radial);
            const FQuat Rotation = FRotationMatrix::MakeFromXZ(Tangent, Normal).ToQuat();
            Rings[Index * ImpactRingSegments + Part] = FTransform(Rotation, Center + Radial * RingRadius,
                FVector(SegmentLength, Thickness, Thickness * .67) * .01);
        }
    }

    auto& Rays = Batches[bFacade ? FacadeRays : ImpactRays].Transforms;
    const int32 Segments = bFacade ? ImpactRingSegments : ImpactRaySegments;
    const int32 Start = (bFacade ? Index - CombatFlashSlots : Index) * Segments;
    for (int32 Ray = 0; Ray < Segments; ++Ray)
    {
        const double Angle = UE_DOUBLE_TWO_PI * static_cast<double>(Ray) / Segments + .39 * (Index % 7);
        const FVector Radial = Right * FMath::Cos(Angle) + Up * FMath::Sin(Angle);
        const double Distance = Flash.Radius * (.31 + Expansion * (bFacade ? 2.7 : bSmash ? 2.4 : 1.8));
        const double Thickness = (bFacade ? 5.5 : bSmash ? 6.2 : 3.8) * Fade;
        const double RayLength = (bFacade ? 112.0 : bSmash ? 145.0 : 57.0) * Fade * (1.0 - (Ray % 3) * .18);
        const FVector Heading = Radial * .77 + Forward * (bFacade ? -.54 : .76);
        const FVector At = Center + Radial * Distance;
        Rays[Start + Ray] = FTransform(Heading.Rotation(), At,
            FVector(RayLength, Thickness, Thickness) * .01);
    }
}
