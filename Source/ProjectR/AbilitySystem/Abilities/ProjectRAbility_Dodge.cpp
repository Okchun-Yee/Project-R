#include "AbilitySystem/Abilities/ProjectRAbility_Dodge.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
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
	UAbilityTask_WaitDelay* Phase = UAbilityTask_WaitDelay::WaitDelay(this, DodgeDuration);
	Phase->OnFinish.AddDynamic(this, &UProjectRAbility_Dodge::OnPhaseFinished);
	Phase->ReadyForActivation();
	UAbilityTask_WaitDelay* Safety = UAbilityTask_WaitDelay::WaitDelay(this, DodgeDuration + 1.0f);
	Safety->OnFinish.AddDynamic(this, &UProjectRAbility_Dodge::OnSafetyNet);
	Safety->ReadyForActivation();
}

void UProjectRAbility_Dodge::OnPhaseFinished()
{
	EndAbilityWithReason(EProjectRAbilityEndReason::Finished, TEXT("Phase finished"));
}

void UProjectRAbility_Dodge::OnSafetyNet()
{
	EndAbilityWithReason(EProjectRAbilityEndReason::Failed, TEXT("Phase safety net expired"));
}
