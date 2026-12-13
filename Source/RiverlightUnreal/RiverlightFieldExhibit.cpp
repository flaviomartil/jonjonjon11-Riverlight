#include "RiverlightFieldExhibit.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightField, Log, All);

namespace
{
	constexpr double CentimetersToMeters = 0.01;
	constexpr double CoulombConstant = 8.9875517923e9;
	constexpr double ChargeMagnitudeCoulombs = 1.0e-9;
	constexpr double SourceExclusionRadiusCentimeters = 17.0;
	constexpr double TraceStepCentimeters = 7.0;
	constexpr int32 RadialSeedCount = 8;
	constexpr int32 MaxTraceSteps = 96;
	const FVector PositivePosition(0.0, -92.0, 0.0);
	const FVector InitialNegativePosition(0.0, 92.0, 0.0);
	const FVector ProbePosition(-12.0, 0.0, 83.0);
	const FVector SignLift(0.0, 0.0, 38.0);

	FVector PointChargeContribution(const FVector& SampleCentimeters, const FVector& SourceCentimeters, double ChargeCoulombs)
	{
		// Port of contributions()/vector() in the delivered Riverlight-Electric-Field.html lesson.
		// The 2D lesson combined k and the nanocoulomb conversion. Here all three axes use SI.
		const FVector DisplacementMeters = (SampleCentimeters - SourceCentimeters) * CentimetersToMeters;
		constexpr double ExclusionMeters = SourceExclusionRadiusCentimeters * CentimetersToMeters;
		const double RadiusSquared = FMath::Max(DisplacementMeters.SizeSquared(), FMath::Square(ExclusionMeters));
		const double RadiusCubed = RadiusSquared * FMath::Sqrt(RadiusSquared);
		return DisplacementMeters * (CoulombConstant * ChargeCoulombs / RadiusCubed);
	}

	bool IsInsideDisplay(const FVector& Position)
	{
		return FMath::Abs(Position.X) <= 151.0 && FMath::Abs(Position.Y) <= 240.0
			&& Position.Z >= -128.0 && Position.Z <= 164.0;
	}

	FTransform MakeTraceMeshTransform(const FBox& MeshBounds, const FVector& Center, const FVector& Direction,
		double Width, double Length)
	{
		const FVector Dimensions = MeshBounds.GetSize();
		const FVector Scale(Width / Dimensions.X, Width / Dimensions.Y, Length / Dimensions.Z);
		const FQuat Rotation = FQuat::FindBetweenNormals(FVector::UpVector, Direction);
		return FTransform(Rotation, Center - Rotation.RotateVector(MeshBounds.GetCenter() * Scale), Scale);
	}
}

ARiverlightFieldExhibit::ARiverlightFieldExhibit()
	: NegativePosition(InitialNegativePosition)
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("ExhibitRoot"));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Engine/BasicShapes/Cone.Cone"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Shape(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Emissive(TEXT("/Engine/EngineMaterials/EmissiveMeshMaterial.EmissiveMeshMaterial"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> TextMaterial(TEXT("/Engine/EngineMaterials/UnlitText.UnlitText"));
	ShapeMaterial = Shape.Object;
	EmissiveMaterial = Emissive.Object;

	const auto ConfigureVisual = [this](UPrimitiveComponent* Component)
	{
		Component->SetupAttachment(RootComponent);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetGenerateOverlapEvents(false);
		Component->SetCanEverAffectNavigation(false);
		Component->SetCastShadow(false);
	};
	const auto ConfigureSphere = [&ConfigureVisual, Mesh = Sphere.Object.Get()](UStaticMeshComponent* Component, double Scale)
	{
		ConfigureVisual(Component);
		Component->SetStaticMesh(Mesh);
		Component->SetRelativeScale3D(FVector(Scale));
	};
	PositiveCharge = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PositiveCharge"));
	NegativeCharge = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("NegativeCharge"));
	Probe = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FieldProbe"));
	ConfigureSphere(PositiveCharge, 0.34);
	ConfigureSphere(NegativeCharge, 0.34);
	ConfigureSphere(Probe, 0.12);

	FieldSegments = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("FieldCurves"));
	DirectionMarkers = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("DirectionMarkers"));
	ConfigureVisual(FieldSegments);
	ConfigureVisual(DirectionMarkers);
	FieldSegments->SetStaticMesh(Cylinder.Object);
	DirectionMarkers->SetStaticMesh(Cone.Object);

	const auto ConfigureText = [&ConfigureVisual, Material = TextMaterial.Object.Get()](UTextRenderComponent* Component,
		const TCHAR* Text, const FColor& Color, float WorldSize)
	{
		ConfigureVisual(Component);
		Component->SetTextMaterial(Material);
		Component->SetText(FText::FromString(Text));
		Component->SetTextRenderColor(Color);
		Component->SetHorizontalAlignment(EHTA_Center);
		Component->SetVerticalAlignment(EVRTA_TextCenter);
		Component->SetWorldSize(WorldSize);
		Component->SetRelativeRotation(FRotator(0.0, 180.0, 0.0));
	};
	PositiveSign = CreateDefaultSubobject<UTextRenderComponent>(TEXT("PositiveSign"));
	NegativeSign = CreateDefaultSubobject<UTextRenderComponent>(TEXT("NegativeSign"));
	ProbeLabel = CreateDefaultSubobject<UTextRenderComponent>(TEXT("ProbeLabel"));
	ConfigureText(PositiveSign, TEXT("+1 nC"), FColor(255, 154, 105), 22.0f);
	ConfigureText(NegativeSign, TEXT("-1 nC"), FColor(121, 233, 255), 22.0f);
	ConfigureText(ProbeLabel, TEXT("Probe"), FColor(255, 229, 146), 17.0f);
}

void ARiverlightFieldExhibit::BeginPlay()
{
	Super::BeginPlay();
	const auto ApplyTint = [this](UMeshComponent* Component, UMaterialInterface* Base, const FLinearColor& Color)
	{
		if (UMaterialInstanceDynamic* Tint = UMaterialInstanceDynamic::Create(Base, this))
		{
			Tint->SetVectorParameterValue(TEXT("Color"), Color);
			Component->SetMaterial(0, Tint);
		}
	};
	ApplyTint(PositiveCharge, EmissiveMaterial, FLinearColor(1.25f, 0.19f, 0.048f));
	ApplyTint(NegativeCharge, EmissiveMaterial, FLinearColor(0.055f, 0.72f, 1.18f));
	ApplyTint(Probe, EmissiveMaterial, FLinearColor(1.4f, 0.86f, 0.19f));
	ApplyTint(FieldSegments, ShapeMaterial, FLinearColor(0.021f, 0.41f, 0.44f));
	ApplyTint(DirectionMarkers, ShapeMaterial, FLinearColor(0.65f, 0.86f, 0.23f));
	SetRevealed(false);

	const double AtOneMeter = PointChargeContribution(FVector(100.0, 0.0, 0.0), FVector::ZeroVector, ChargeMagnitudeCoulombs).Size();
	const double AtTwoMeters = PointChargeContribution(FVector(200.0, 0.0, 0.0), FVector::ZeroVector, ChargeMagnitudeCoulombs).Size();
	UE_LOG(LogRiverlightField, Display, TEXT("RiverlightField event=inverse_square charge_nc=1 at_1m_n_per_c=%.6f at_2m_n_per_c=%.6f ratio=%.6f"),
		AtOneMeter, AtTwoMeters, AtTwoMeters / AtOneMeter);
}

void ARiverlightFieldExhibit::SetRevealed(bool bReveal)
{
	const bool bWasRevealed = bRevealed;
	bRevealed = bReveal;
	SetActorHiddenInGame(!bRevealed);
	SetActorTickEnabled(bRevealed);
	if (bRevealed)
	{
		RebuildDisplay();
		UE_LOG(LogRiverlightField, Display, TEXT("RiverlightField event=reveal separation_m=%.2f probe_n_per_c=%.6f curves=%d segments=%d"),
			FVector::Distance(PositivePosition, NegativePosition) * CentimetersToMeters, GetProbeMagnitude(),
			DirectionMarkers->GetInstanceCount(), FieldSegments->GetInstanceCount());
	}
	else
	{
		NegativePosition = InitialNegativePosition;
		if (bWasRevealed)
		{
			UE_LOG(LogRiverlightField, Display, TEXT("RiverlightField event=reset separation_m=%.2f probe_n_per_c=%.6f"),
				FVector::Distance(PositivePosition, NegativePosition) * CentimetersToMeters, GetProbeMagnitude());
		}
	}
}

void ARiverlightFieldExhibit::OffsetNegative(float DeltaCentimeters)
{
	if (!bRevealed || !FMath::IsFinite(DeltaCentimeters))
	{
		return;
	}
	const double NextY = FMath::Clamp(NegativePosition.Y + DeltaCentimeters, 50.0, 160.0);
	if (FMath::IsNearlyEqual(NextY, NegativePosition.Y))
	{
		return;
	}
	NegativePosition.Y = NextY;
	RebuildDisplay();
	UE_LOG(LogRiverlightField, Display, TEXT("RiverlightField event=move negative_y_cm=%.1f separation_m=%.2f probe_n_per_c=%.6f"),
		NegativePosition.Y, FVector::Distance(PositivePosition, NegativePosition) * CentimetersToMeters, GetProbeMagnitude());
}

FString ARiverlightFieldExhibit::GetProbeReadout() const
{
	return FString::Printf(TEXT("Charge separation %.2f m    |E| at probe %.2f N/C"),
		FVector::Distance(PositivePosition, NegativePosition) * CentimetersToMeters, GetProbeMagnitude());
}

double ARiverlightFieldExhibit::GetProbeMagnitude() const
{
	return SampleField(ProbePosition).Size();
}

FVector ARiverlightFieldExhibit::SampleField(const FVector& SampleCentimeters) const
{
	return PointChargeContribution(SampleCentimeters, PositivePosition, ChargeMagnitudeCoulombs)
		+ PointChargeContribution(SampleCentimeters, NegativePosition, -ChargeMagnitudeCoulombs);
}

void ARiverlightFieldExhibit::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	if (!Controller || !Controller->PlayerCameraManager)
	{
		return;
	}
	const FVector ViewLocation = Controller->PlayerCameraManager->GetCameraLocation();
	for (UTextRenderComponent* Label : { PositiveSign.Get(), NegativeSign.Get(), ProbeLabel.Get() })
	{
		const FVector LabelToView = ViewLocation - Label->GetComponentLocation();
		Label->SetWorldRotation(FRotator(0.0, LabelToView.Rotation().Yaw, 0.0));
	}
}

void ARiverlightFieldExhibit::RebuildDisplay()
{
	PositiveCharge->SetRelativeLocation(PositivePosition);
	NegativeCharge->SetRelativeLocation(NegativePosition);
	Probe->SetRelativeLocation(ProbePosition);
	PositiveSign->SetRelativeLocation(PositivePosition + SignLift);
	NegativeSign->SetRelativeLocation(NegativePosition + SignLift);
	ProbeLabel->SetRelativeLocation(ProbePosition + FVector(0.0, 0.0, 18.0));

	const UStaticMesh* SegmentMesh = FieldSegments->GetStaticMesh();
	const UStaticMesh* MarkerMesh = DirectionMarkers->GetStaticMesh();
	if (!SegmentMesh || !MarkerMesh)
	{
		return;
	}
	const FBox SegmentBounds = SegmentMesh->GetBoundingBox();
	const FBox MarkerBounds = MarkerMesh->GetBoundingBox();
	TArray<FTransform> Segments;
	Segments.Reserve((RadialSeedCount + 1) * MaxTraceSteps);
	TArray<FTransform> Markers;
	Markers.Reserve(RadialSeedCount + 1);
	for (int32 SeedIndex = 0; SeedIndex <= RadialSeedCount; ++SeedIndex)
	{
		const double Azimuth = 2.0 * PI * SeedIndex / RadialSeedCount;
		const FVector Outward(FMath::Cos(Azimuth), 0.0, FMath::Sin(Azimuth));
		const FVector SeedDirection = SeedIndex == RadialSeedCount ? FVector::YAxisVector
			: (FVector::YAxisVector * 0.58 + Outward).GetSafeNormal();
		TArray<FVector, TInlineAllocator<MaxTraceSteps + 1>> Path;
		Path.Add(PositivePosition + SeedDirection * (SourceExclusionRadiusCentimeters + 2.0));
		for (int32 Step = 0; Step < MaxTraceSteps; ++Step)
		{
			const FVector Position = Path.Last();
			const FVector Direction = SampleField(Position).GetSafeNormal();
			const FVector Midpoint = Position + Direction * (TraceStepCentimeters * 0.5);
			const FVector MidpointDirection = SampleField(Midpoint).GetSafeNormal();
			const FVector Next = Position + MidpointDirection * TraceStepCentimeters;
			if (!IsInsideDisplay(Next) || MidpointDirection.IsNearlyZero()
				|| FVector::DistSquared(Next, NegativePosition) <= FMath::Square(SourceExclusionRadiusCentimeters))
			{
				break;
			}
			Path.Add(Next);
			Segments.Add(MakeTraceMeshTransform(SegmentBounds, (Position + Next) * 0.5,
				MidpointDirection, 2.4, TraceStepCentimeters + 0.5));
		}
		if (Path.Num() >= 5)
		{
			const int32 MarkerIndex = Path.Num() * 2 / 5;
			const FVector Forward = (Path[MarkerIndex + 1] - Path[MarkerIndex]).GetSafeNormal();
			Markers.Add(MakeTraceMeshTransform(MarkerBounds, Path[MarkerIndex], Forward, 7.4, 14.0));
		}
	}
	FieldSegments->ClearInstances();
	DirectionMarkers->ClearInstances();
	FieldSegments->AddInstances(Segments, false, false, false);
	DirectionMarkers->AddInstances(Markers, false, false, false);
}
