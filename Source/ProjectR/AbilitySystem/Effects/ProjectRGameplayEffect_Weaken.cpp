#include "AbilitySystem/Effects/ProjectRGameplayEffect_Weaken.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_BattleShout.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "GameplayEffectComponents/TargetTagsGameplayEffectComponent.h"
#include "ProjectRGameplayTags.h"

UProjectRGameplayEffect_Weaken::UProjectRGameplayEffect_Weaken()
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;
	FSetByCallerFloat Duration;
	Duration.DataTag = ProjectRGameplayTags::SetByCaller_Duration;
	DurationMagnitude = FGameplayEffectModifierMagnitude(Duration);

	// SetStackingType is editor-only in UE 5.8.
	PRAGMA_DISABLE_DEPRECATION_WARNINGS
	StackingType = EGameplayEffectStackingType::AggregateByTarget;
	PRAGMA_ENABLE_DEPRECATION_WARNINGS
	StackLimitCount = 1;
	StackDurationRefreshPolicy = EGameplayEffectStackingDurationPolicy::RefreshOnSuccessfulApplication;
	GEComponents.Add(CreateDefaultSubobject<UProjectRShoutRequirements>(TEXT("ShoutRequirements")));

	FInheritedTagContainer Tags;
	Tags.AddTag(ProjectRGameplayTags::Status_Weaken);
	auto* TargetTags = CreateDefaultSubobject<UTargetTagsGameplayEffectComponent>(TEXT("TargetTags"));
	TargetTags->SetAndApplyTargetTagChanges(Tags);
	GEComponents.Add(TargetTags);

	FSetByCallerFloat DamageRate;
	DamageRate.DataTag = ProjectRGameplayTags::SetByCaller_BaseDamageRate;
	FGameplayModifierInfo& DamageModifier = Modifiers.AddDefaulted_GetRef();
	DamageModifier.Attribute = UProjectRAttributeSet::GetBaseDamageRateAttribute();
	DamageModifier.ModifierOp = EGameplayModOp::MultiplyCompound;
	DamageModifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(DamageRate);
}
