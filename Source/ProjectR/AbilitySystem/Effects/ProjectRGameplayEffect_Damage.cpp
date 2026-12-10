#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "GameplayEffectComponents/TargetTagRequirementsGameplayEffectComponent.h"
#include "ProjectRGameplayTags.h"

UProjectRGameplayEffect_Damage::UProjectRGameplayEffect_Damage()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;
	FSetByCallerFloat Damage;
	Damage.DataTag = ProjectRGameplayTags::SetByCaller_Damage;
	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UProjectRAttributeSet::GetIncomingDamageAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(Damage);

	UTargetTagRequirementsGameplayEffectComponent* Requirements = CreateDefaultSubobject<UTargetTagRequirementsGameplayEffectComponent>(TEXT("TargetTagRequirements"));
	Requirements->ApplicationTagRequirements.IgnoreTags.AddTag(ProjectRGameplayTags::State_Dodge);
	Requirements->ApplicationTagRequirements.IgnoreTags.AddTag(ProjectRGameplayTags::State_Dead);
	Requirements->ApplicationTagRequirements.IgnoreTags.AddTag(ProjectRGameplayTags::Status_Invincible);
	GEComponents.Add(Requirements);
}
