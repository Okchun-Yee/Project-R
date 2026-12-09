#include "AbilitySystem/Abilities/ProjectRAbility_Dodge.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "ProjectRGameplayTags.h"

using namespace ProjectRGameplayTags;

UProjectRAbility_Dodge::UProjectRAbility_Dodge()
{
	SetAssetTags(FGameplayTagContainer(Ability_Dodge));
	ActivationBlockedTags.AddTag(State_Dodge);
	ActivationBlockedTags.AddTag(Status_HitStun);
	CancelAbilitiesWithTag.AddTag(Ability_BasicAttack);
	CancelAbilitiesWithTag.AddTag(Ability_Skill);
	ActivationOwnedTags.AddTag(State_Dodge);
	ActivationOwnedTags.AddTag(Block_Move);
}

void UProjectRAbility_Dodge::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	StartActionPhase(Montage, MontagePlayRate, DodgeDuration);
}
