#include "AbilitySystem/ProjectRAbilitySet.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRGameplayAbility.h"
#include "GameplayEffect.h"
#include "ProjectRGameplayTags.h"

int32 UProjectRAbilitySet::GiveToAbilitySystem(UProjectRAbilitySystemComponent& ASC, TArray<FGameplayAbilitySpecHandle>* OutHandles) const
{
	using namespace ProjectRGameplayTags;
	const FGameplayTagContainer Slots = FGameplayTagContainer::CreateFromArray(TArray<FGameplayTag>{Event_Input_BasicAttack, Event_Input_Skill_Q, Event_Input_Skill_W, Event_Input_Skill_E, Event_Input_Skill_R, Event_Input_Dodge, Event_Hit_React, Event_AI_Attack});
	int32 Granted = 0;
	for (const FProjectRAbilitySetEntry& Entry : Abilities)
	{
		if (!Entry.AbilityClass)
		{
			UE_LOG(LogProjectRAbility, Error, TEXT("Ability set entry missing class"));
			continue;
		}
		if (!Slots.HasTagExact(Entry.TriggerEventTag))
		{
			UE_LOG(LogProjectRAbility, Error, TEXT("Ability set invalid slot trigger: %s"), *Entry.TriggerEventTag.ToString());
			continue;
		}
		if (ASC.HasAbilityForTriggerEvent(Entry.TriggerEventTag))
		{
			UE_LOG(LogProjectRAbility, Error, TEXT("Ability set duplicate slot trigger: %s"), *Entry.TriggerEventTag.ToString());
			continue;
		}
		if (!Entry.AbilityClass.GetDefaultObject()->GetClassAbilityTriggers().IsEmpty())
		{
			UE_LOG(LogProjectRAbility, Warning, TEXT("Ability class carries triggers: %s"), *Entry.AbilityClass->GetName());
		}
		FGameplayAbilitySpec Spec(Entry.AbilityClass);
		FAbilityTriggerData Trigger;
		Trigger.TriggerTag = Entry.TriggerEventTag;
		Trigger.TriggerSource = EGameplayAbilityTriggerSource::GameplayEvent;
		Spec.DynamicAbilityTriggers.Add(Trigger);
		const FGameplayAbilitySpecHandle Handle = ASC.GiveAbility(Spec);
		if (Handle.IsValid())
		{
			++Granted;
			if (OutHandles) { OutHandles->Add(Handle); }
		}
	}
	for (const TSubclassOf<UGameplayEffect>& Effect : Effects)
	{
		if (!Effect)
		{
			UE_LOG(LogProjectRAbility, Warning, TEXT("Ability set effect entry missing class"));
			continue;
		}
		ASC.ApplyGameplayEffectToSelf(Effect.GetDefaultObject(), 1.f, ASC.MakeEffectContext());
	}
	return Granted;
}
