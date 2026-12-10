#include "AbilitySystem/Effects/ProjectRGameplayEffect_Cooldown.h"
#include "ProjectRGameplayTags.h"

UProjectRGameplayEffect_Cooldown::UProjectRGameplayEffect_Cooldown()
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;
	FSetByCallerFloat Duration;
	Duration.DataTag = ProjectRGameplayTags::SetByCaller_Cooldown;
	DurationMagnitude = FGameplayEffectModifierMagnitude(Duration);
}
