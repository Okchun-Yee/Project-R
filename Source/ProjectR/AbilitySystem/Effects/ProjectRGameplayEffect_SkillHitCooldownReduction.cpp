#include "AbilitySystem/Effects/ProjectRGameplayEffect_SkillHitCooldownReduction.h"
#include "AbilitySystem/ProjectRAttributeSet.h"

namespace
{
	constexpr float SkillHitCooldownReductionSeconds = 1.f;
}

UProjectRGameplayEffect_SkillHitCooldownReduction::UProjectRGameplayEffect_SkillHitCooldownReduction()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UProjectRAttributeSet::GetSkillHitCooldownReductionAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(SkillHitCooldownReductionSeconds));
}
