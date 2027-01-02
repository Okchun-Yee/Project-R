#pragma once

#include "CoreMinimal.h"
#include "Components/DecalComponent.h"
#include "ProjectRAimIndicatorComponent.generated.h"

// Numeric values are shared with the decal material.
enum class EProjectRAimShape : uint8 { None = 0, Line = 1, Cone = 2, Circle = 3 };

struct PROJECTR_API FProjectRAimShape
{
	EProjectRAimShape Shape = EProjectRAimShape::None;
	float Range = 0.f;
	float AngleDegrees = 0.f;
	float HalfWidth = 0.f;
	float Radius = 0.f;

	float HalfAngle() const { return FMath::Clamp(AngleDegrees, 0.f, 360.f) * 0.5f; }
	// Local X projects down, Y spans the width and Z points along the aim.
	FVector GetExtents() const;
	FTransform GetDecalTransform(const FVector& OwnerLocation, double FeetZ, double FacingYaw,
		const TOptional<FVector>& AimLocation) const;
};

UCLASS()
class PROJECTR_API UProjectRAimIndicatorComponent : public UDecalComponent
{
	GENERATED_BODY()
public:
	UProjectRAimIndicatorComponent(const FObjectInitializer& ObjectInitializer);

	void BeginAim(const UObject* Requester, const FProjectRAimShape& Shape);
	void UpdateShape(const UObject* Requester, const FProjectRAimShape& Shape);
	void EndAim(const UObject* Requester);
	bool IsAiming() const { return ActiveRequester.IsValid(); }
	bool IsAimingFor(const UObject* Requester) const { return Requester && ActiveRequester.Get() == Requester; }
	void SetAimLocation(const FVector& Location);
	TOptional<FVector> GetAimLocation() const { return IsAiming() ? AimLocation : TOptional<FVector>(); }
	const FProjectRAimShape& GetShape() const { return ActiveShape; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	void ClearAim();

	UPROPERTY(EditDefaultsOnly, Category="Aim")
	TObjectPtr<UMaterialInterface> AimMaterial;

	UPROPERTY(EditDefaultsOnly, Category="Aim")
	FLinearColor AimColor = FLinearColor(0.35f, 0.8f, 1.f);

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> AimInstance;

	TWeakObjectPtr<const UObject> ActiveRequester;
	FProjectRAimShape ActiveShape;
	TOptional<FVector> AimLocation;
	bool bWarnedMissingMaterial = false;
};
