#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayAbilitySpec.h"
#include "ProjectRAbilitySet.generated.h"

class UProjectRGameplayAbility;
class UProjectRAbilitySystemComponent;
class UGameplayEffect;

USTRUCT(BlueprintType)
struct PROJECTR_API FProjectRAbilitySetEntry
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly)
	TSubclassOf<UProjectRGameplayAbility> AbilityClass;

	UPROPERTY(EditDefaultsOnly, meta=(Categories="Event.Input,Event.Hit.React,Event.AI"))
	FGameplayTag TriggerEventTag;
};

UCLASS()
class PROJECTR_API UProjectRAbilitySet : public UPrimaryDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditDefaultsOnly)
	TArray<FProjectRAbilitySetEntry> Abilities;

	UPROPERTY(EditDefaultsOnly)
	TArray<TSubclassOf<UGameplayEffect>> Effects;

	int32 GiveToAbilitySystem(UProjectRAbilitySystemComponent& ASC, TArray<FGameplayAbilitySpecHandle>* OutHandles = nullptr) const;
};
