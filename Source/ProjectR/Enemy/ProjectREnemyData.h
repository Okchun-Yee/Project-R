#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "ProjectREnemyData.generated.h"

UCLASS()
class PROJECTR_API UProjectREnemyData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, Category="Attributes", meta=(ClampMin="1"))
	float MaxHealth = 100.f;
};
