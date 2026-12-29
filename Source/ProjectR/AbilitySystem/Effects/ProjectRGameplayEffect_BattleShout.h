#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "GameplayEffectComponents/TargetTagRequirementsGameplayEffectComponent.h"
#include "ProjectRGameplayEffect_BattleShout.generated.h"

UCLASS()
class PROJECTR_API UProjectRGameplayEffect_BattleShout : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UProjectRGameplayEffect_BattleShout();
};

UCLASS()
class UProjectRShoutRequirements : public UTargetTagRequirementsGameplayEffectComponent
{
	GENERATED_BODY()

public:
	UProjectRShoutRequirements();
	virtual bool OnActiveGameplayEffectAdded(FActiveGameplayEffectsContainer& Container, FActiveGameplayEffect& Effect) const override;
};
