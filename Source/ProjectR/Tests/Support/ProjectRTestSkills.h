#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/ProjectRAbility_Skill.h"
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
