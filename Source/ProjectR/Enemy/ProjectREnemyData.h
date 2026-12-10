#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "ProjectREnemyData.generated.h"

class UAnimMontage;

UCLASS()
class PROJECTR_API UProjectREnemyData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, Category="Attributes", meta=(ClampMin="1"))
	float MaxHealth = 100.f;

	UPROPERTY(EditDefaultsOnly, Category="Feedback")
	TObjectPtr<UAnimMontage> HitReactMontage;

	UPROPERTY(EditDefaultsOnly, Category="Feedback")
	TObjectPtr<UAnimMontage> DeathMontage;

	// Seconds after death until destruction; zero keeps the corpse.
	UPROPERTY(EditDefaultsOnly, Category="Feedback", meta=(ClampMin="0"))
	float CorpseLifeSpan = 5.f;
};
