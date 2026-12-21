#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/ProjectRAbility_Skill.h"
#include "ProjectRAbility_SkillCone.generated.h"

UCLASS()
class PROJECTR_API UProjectRAbility_SkillCone : public UProjectRAbility_Skill
{
	GENERATED_BODY()

protected:
	virtual void OnHitWindowBegin() override;

	UPROPERTY(EditDefaultsOnly, Category="Debug")
	bool bDrawHitArea = false;
};
