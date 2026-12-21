#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "ProjectRSkillData.generated.h"

USTRUCT(BlueprintType)
struct PROJECTR_API FProjectRSkillRow : public FTableRowBase
{
	GENERATED_BODY()

	// Damage applied independently to each eligible target.
	UPROPERTY(EditAnywhere, meta=(ClampMin="0"))
	float Damage = 0.f;

	// Seconds from confirmation, so aiming can still be canceled freely.
	UPROPERTY(EditAnywhere, meta=(ClampMin="0"))
	float Cooldown = 0.f;

	// Centimeters before the area size multiplier.
	UPROPERTY(EditAnywhere, meta=(ClampMin="0"))
	float Range = 0.f;

	// Full angle in degrees; independent of area size.
	UPROPERTY(EditAnywhere, meta=(ClampMin="0", ClampMax="360"))
	float Angle = 0.f;

	// Scales reach without narrowing or widening the cone.
	UPROPERTY(EditAnywhere, meta=(ClampMin="0"))
	float SizeScale = 1.f;
};
