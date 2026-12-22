#include "AbilitySystem/Effects/ProjectRGameplayEffect_Steadfast.h"
#include "AbilitySystem/ProjectRAttributeSet.h"

namespace
{
	constexpr float SteadfastDamageMultiplier = 0.8f;
}

UProjectRGameplayEffect_Steadfast::UProjectRGameplayEffect_Steadfast()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UProjectRAttributeSet::GetFrontDamageTakenAttribute();
	Modifier.ModifierOp = EGameplayModOp::MultiplyCompound;
	Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(SteadfastDamageMultiplier));
}
