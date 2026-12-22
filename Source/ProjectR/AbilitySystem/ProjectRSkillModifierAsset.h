#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "AbilitySystem/ProjectRSkillModifierComponent.h"
#include "ProjectRSkillModifierAsset.generated.h"

// Runes, items and skill trees equip this through AddModifierAsset.
UCLASS(BlueprintType)
class PROJECTR_API UProjectRSkillModifierAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Skill")
	FProjectRSkillModifier Modifier;
};
