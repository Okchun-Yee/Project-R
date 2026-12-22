#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/ProjectRAbility_Skill.h"
#include "AbilitySystem/Abilities/ProjectRAbility_SkillCone.h"
#include "GameplayEffect.h"
#include "ProjectRTestSkills.generated.h"

// Exist for automation tests only because the skill base class is abstract.
UCLASS(NotBlueprintable, Transient)
class UProjectRAbility_Skill_TestA : public UProjectRAbility_Skill
{
	GENERATED_BODY()
};

UCLASS(NotBlueprintable, Transient)
class UProjectRAbility_Skill_TestB : public UProjectRAbility_Skill
{
	GENERATED_BODY()
};

UCLASS(NotBlueprintable, Transient)
class UProjectRAbility_SkillCone_Test : public UProjectRAbility_SkillCone
{
	GENERATED_BODY()
public:
	float TestTrailScale() const { return GetTrailScale(); }
};

// Intentionally has no damage tag requirements, so tests detect incorrectly forwarded targets.
UCLASS(NotBlueprintable, Transient)
class UProjectRGameplayEffect_TestSkillOnHitHealth : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UProjectRGameplayEffect_TestSkillOnHitHealth();
};
