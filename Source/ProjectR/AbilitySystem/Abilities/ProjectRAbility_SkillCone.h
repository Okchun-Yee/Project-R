#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/ProjectRAbility_Skill.h"
#include "ProjectRAbility_SkillCone.generated.h"

UCLASS()
class PROJECTR_API UProjectRAbility_SkillCone : public UProjectRAbility_Skill
{
	GENERATED_BODY()

protected:
	virtual FProjectRAimShape GetAimShape() const override;
	virtual void OnHitWindowBegin() override;

	// Zero keeps damage-only cones from displacing their targets.
	UPROPERTY(EditDefaultsOnly, Category="Knockback", meta=(ClampMin="0"))
	float KnockbackDistance = 0.f;

	// Tune push speed independently of the cast animation.
	UPROPERTY(EditDefaultsOnly, Category="Knockback", meta=(ClampMin="0.01"))
	float KnockbackDuration = 0.25f;

	UPROPERTY(EditDefaultsOnly, Category="Debug")
	bool bDrawHitArea = false;
};
