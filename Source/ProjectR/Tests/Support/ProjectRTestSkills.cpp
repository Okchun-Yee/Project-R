#include "Tests/Support/ProjectRTestSkills.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "ProjectRGameplayTags.h"

UProjectRGameplayEffect_TestSkillOnHitHealth::UProjectRGameplayEffect_TestSkillOnHitHealth()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;
	FSetByCallerFloat Magnitude;
	Magnitude.DataTag = ProjectRGameplayTags::SetByCaller_Damage;
	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UProjectRAttributeSet::GetHealthAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(Magnitude);
}
