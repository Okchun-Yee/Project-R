#include "Combat/ProjectRAimIndicatorComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProjectR.h"
#include "ProjectRCharacterBase.h"

FVector FProjectRAimShape::GetExtents() const
{
	constexpr float ProjectionHalfDepth = 100.f;
	switch (Shape)
	{
	case EProjectRAimShape::Line:
		if (Range > 0.f && HalfWidth > 0.f) { return FVector(ProjectionHalfDepth, HalfWidth, Range * 0.5f); }
		break;
	case EProjectRAimShape::Cone:
		if (Range > 0.f && AngleDegrees > 0.f) { return FVector(ProjectionHalfDepth, Range, Range); }
		break;
	case EProjectRAimShape::Circle:
		if (Radius > 0.f) { return FVector(ProjectionHalfDepth, Radius, Radius); }
		break;
	default:
		break;
	}
	return FVector::ZeroVector;
}

FTransform FProjectRAimShape::GetDecalTransform(const FVector& OwnerLocation, double FeetZ, double FacingYaw,
	const TOptional<FVector>& AimLocation) const
{
	FVector Offset = AimLocation.Get(OwnerLocation) - OwnerLocation;
	Offset.Z = 0.0;
	const double Yaw = Offset.IsNearlyZero() ? FacingYaw : Offset.Rotation().Yaw;
	const FRotator Rotation(-90.0, Yaw, 0.0);
	FVector Center(OwnerLocation.X, OwnerLocation.Y, FeetZ);
	const FVector Extents = GetExtents();
	if (Shape == EProjectRAimShape::Line)
	{
		Center += Rotation.RotateVector(FVector::UpVector) * Extents.Z;
	}
	else if (Shape == EProjectRAimShape::Circle)
	{
		Center += Offset.GetClampedToMaxSize(FMath::Max(0.f, Range));
	}
	return FTransform(Rotation, Center, Extents);
}

UProjectRAimIndicatorComponent::UProjectRAimIndicatorComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetAbsolute(true, true, true);
	DecalSize = FVector::OneVector; // The world transform carries the half extents.
	SetVisibility(false);
}

void UProjectRAimIndicatorComponent::BeginAim(const UObject* Requester, const FProjectRAimShape& Shape)
{
	if (!IsValid(Requester)) { return; }
	ActiveRequester = Requester;
	AimLocation.Reset();
	SetComponentTickEnabled(true);
	UpdateShape(Requester, Shape);
}

void UProjectRAimIndicatorComponent::UpdateShape(const UObject* Requester, const FProjectRAimShape& Shape)
{
	if (!IsAimingFor(Requester)) { return; }
	ActiveShape = Shape;
	SetVisibility(false);
	if (Shape.GetExtents().IsZero()) { return; }
	if (!AimMaterial)
	{
		if (!bWarnedMissingMaterial)
		{
			UE_LOG(LogProjectR, Warning, TEXT("Missing AimMaterial on %s; aiming without a decal"), *GetNameSafe(GetOwner()));
			bWarnedMissingMaterial = true;
		}
		return;
	}
	if (!GetWorld() || !GetWorld()->Scene) { return; }
	if (!AimInstance)
	{
		AimInstance = UMaterialInstanceDynamic::Create(AimMaterial, this);
		if (!AimInstance) { return; }
		SetDecalMaterial(AimInstance);
	}
	AimInstance->SetScalarParameterValue(TEXT("Shape"), static_cast<float>(Shape.Shape));
	AimInstance->SetScalarParameterValue(TEXT("HalfAngle"), Shape.HalfAngle());
	AimInstance->SetVectorParameterValue(TEXT("Color"), AimColor);
}

void UProjectRAimIndicatorComponent::SetAimLocation(const FVector& Location)
{
	if (IsAiming() && !Location.ContainsNaN()) { AimLocation = Location; }
}

void UProjectRAimIndicatorComponent::EndAim(const UObject* Requester)
{
	if (IsAimingFor(Requester)) { ClearAim(); }
}

void UProjectRAimIndicatorComponent::ClearAim()
{
	ActiveRequester.Reset();
	AimLocation.Reset();
	ActiveShape = {};
	SetVisibility(false);
	SetComponentTickEnabled(false);
}

void UProjectRAimIndicatorComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const AActor* Owner = GetOwner();
	const AProjectRCharacterBase* Character = Cast<AProjectRCharacterBase>(Owner);
	if (!IsAiming() || !IsValid(Owner) || (Character && Character->IsDead()))
	{
		ClearAim();
		return;
	}
	if (!AimInstance || ActiveShape.GetExtents().IsZero()) { return; }
	const FVector Origin = Owner->GetActorLocation();
	const double FeetZ = Character ? Origin.Z - Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : Origin.Z;
	SetWorldTransform(ActiveShape.GetDecalTransform(Origin, FeetZ, Owner->GetActorRotation().Yaw, AimLocation));
	SetVisibility(true);
}
