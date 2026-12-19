#include "AbilitySystem/Abilities/ProjectRAbility_HitReact.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ProjectRGameplayTags.h"

using namespace ProjectRGameplayTags;

UProjectRAbility_HitReact::UProjectRAbility_HitReact()
{
	SetAssetTags(FGameplayTagContainer(Ability_HitReact));
	ActivationOwnedTags.AddTag(Status_HitStun);
	ActivationOwnedTags.AddTag(Block_Move);
	ActivationBlockedTags.AddTag(Status_SuperArmor);
	CancelAbilitiesWithTag.AddTag(Ability_BasicAttack);
	CancelAbilitiesWithTag.AddTag(Ability_Skill);
	// GAS ends the old activation (including its montage/delay tasks) before reusing
	// this instance. Its old callbacks cannot end the replacement action phase.
	bRetriggerInstancedAbility = true;
}

void UProjectRAbility_HitReact::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	// Super logs every activation, including each restart; it also logs every end reason.
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	if (UCharacterMovementComponent* Movement = Cast<UCharacterMovementComponent>(ActorInfo->MovementComponent.Get()))
	{
		// Keep the path request: StopMovementImmediately aborts it (bStopMovementAbortPaths), which would
		// end an enemy move that its AI controller paused for the stun. The player's move command already
		// stops its own move when Block.Move is added.
		Movement->StopMovementKeepPathing();
	}
	StartActionPhase(Montage, MontagePlayRate, HitReactDuration);
}
