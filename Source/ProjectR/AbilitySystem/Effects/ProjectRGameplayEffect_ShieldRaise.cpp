#include "AbilitySystem/Effects/ProjectRGameplayEffect_ShieldRaise.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "GameplayEffectComponents/TargetTagsGameplayEffectComponent.h"
#include "ProjectRGameplayTags.h"

namespace
{
	constexpr float ShieldRaiseDamageMultiplier = 0.3f;
}

UProjectRGameplayEffect_ShieldRaise::UProjectRGameplayEffect_ShieldRaise()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UProjectRAttributeSet::GetFrontDamageTakenAttribute();
	Modifier.ModifierOp = EGameplayModOp::MultiplyCompound;
	Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(ShieldRaiseDamageMultiplier));

	FInheritedTagContainer Tags;
	Tags.AddTag(ProjectRGameplayTags::Status_SuperArmor);
	auto* TargetTags = CreateDefaultSubobject<UTargetTagsGameplayEffectComponent>(TEXT("TargetTags"));
	TargetTags->SetAndApplyTargetTagChanges(Tags);
	GEComponents.Add(TargetTags);
}
