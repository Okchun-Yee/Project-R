#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "ProjectRHitFeedback.generated.h"

class USoundBase;
class UNiagaraSystem;

DECLARE_LOG_CATEGORY_EXTERN(LogProjectRFeedback, Log, All);

namespace ProjectRHitFeedback
{
	extern const FName Light;
	extern const FName EnemyLight;
}

USTRUCT(BlueprintType)
struct PROJECTR_API FProjectRHitFeedbackRow : public FTableRowBase
{
	GENERATED_BODY()

	// Seconds; zero disables the effect.
	UPROPERTY(EditAnywhere, meta=(ClampMin="0"))
	float HitStopTime = 0.f;

	UPROPERTY(EditAnywhere, meta=(ClampMin="0"))
	float FlashTime = 0.f;

	UPROPERTY(EditAnywhere)
	FLinearColor FlashColor = FLinearColor::White;

	UPROPERTY(EditAnywhere)
	TObjectPtr<USoundBase> HitSound;

	UPROPERTY(EditAnywhere)
	TObjectPtr<UNiagaraSystem> SparkVfx;

	UPROPERTY(EditAnywhere, meta=(ClampMin="0"))
	float SparkScale = 1.f;

	// Optional second effect played with the spark. Leave empty for none.
	UPROPERTY(EditAnywhere)
	TObjectPtr<UNiagaraSystem> ImpactVfx;

	UPROPERTY(EditAnywhere, meta=(ClampMin="0"))
	float ImpactScale = 1.f;
};
