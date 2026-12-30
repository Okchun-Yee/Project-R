#include "AbilitySystem/Effects/ProjectRGameplayEffect_BattleShout.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "GameplayEffectComponents/TargetTagsGameplayEffectComponent.h"
#include "ProjectRGameplayTags.h"

UProjectRShoutRequirements::UProjectRShoutRequirements()
{
	ApplicationTagRequirements.IgnoreTags.AddTag(ProjectRGameplayTags::State_Dead);
	RemovalTagRequirements.RequireTags.AddTag(ProjectRGameplayTags::State_Dead);
}

bool UProjectRShoutRequirements::OnActiveGameplayEffectAdded(FActiveGameplayEffectsContainer& Container, FActiveGameplayEffect& Effect) const
{
	// UE 5.8 replaces the spec on refresh but skips aggregator updates for an unchanged stack count.
	Effect.EventSet.OnStackChanged.AddLambda([](FActiveGameplayEffectHandle Handle, int32 NewCount, int32 OldCount)
	{
		UAbilitySystemComponent* OwnerASC = Handle.GetOwningAbilitySystemComponent();
		if (OwnerASC && NewCount == OldCount)
		{
			// Recalculate from the new spec without overwriting any caller values.
			OwnerASC->UpdateActiveGameplayEffectSetByCallerMagnitudes(Handle, {});
		}
	});
	return Super::OnActiveGameplayEffectAdded(Container, Effect);
}

UProjectRGameplayEffect_BattleShout::UProjectRGameplayEffect_BattleShout()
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

	// The HUD finds the remaining time through this tag.
	FInheritedTagContainer Tags;
	Tags.AddTag(ProjectRGameplayTags::Status_BattleShout);
	auto* TargetTags = CreateDefaultSubobject<UTargetTagsGameplayEffectComponent>(TEXT("TargetTags"));
	TargetTags->SetAndApplyTargetTagChanges(Tags);
	GEComponents.Add(TargetTags);

	FSetByCallerFloat DamageRate;
	DamageRate.DataTag = ProjectRGameplayTags::SetByCaller_BaseDamageRate;
	FGameplayModifierInfo& DamageModifier = Modifiers.AddDefaulted_GetRef();
	DamageModifier.Attribute = UProjectRAttributeSet::GetBaseDamageRateAttribute();
	DamageModifier.ModifierOp = EGameplayModOp::Additive;
	DamageModifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(DamageRate);

	FSetByCallerFloat SpeedRate;
	SpeedRate.DataTag = ProjectRGameplayTags::SetByCaller_AttackSpeedRate;
	FGameplayModifierInfo& SpeedModifier = Modifiers.AddDefaulted_GetRef();
	SpeedModifier.Attribute = UProjectRAttributeSet::GetAttackSpeedRateAttribute();
	SpeedModifier.ModifierOp = EGameplayModOp::Additive;
	SpeedModifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(SpeedRate);
}
