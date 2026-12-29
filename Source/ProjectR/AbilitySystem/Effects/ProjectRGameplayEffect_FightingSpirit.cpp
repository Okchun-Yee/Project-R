#include "AbilitySystem/Effects/ProjectRGameplayEffect_FightingSpirit.h"
#include "AbilitySystem/ProjectRAttributeSet.h"

namespace
{
	constexpr float FightingSpiritHealthRatio = 0.5f;
}

UProjectRGameplayEffect_FightingSpirit::UProjectRGameplayEffect_FightingSpirit()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UProjectRAttributeSet::GetCastSuperArmorHealthRatioAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(FightingSpiritHealthRatio));
}
