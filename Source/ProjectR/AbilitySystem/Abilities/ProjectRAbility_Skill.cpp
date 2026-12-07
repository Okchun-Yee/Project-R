#include "AbilitySystem/Abilities/ProjectRAbility_Skill.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "ProjectRGameplayTags.h"

using namespace ProjectRGameplayTags;

UProjectRAbility_Skill::UProjectRAbility_Skill()
{
	SetAssetTags(FGameplayTagContainer(Ability_Skill));
	ActivationBlockedTags.AddTag(State_Casting);
	ActivationBlockedTags.AddTag(State_Dodge);
	CancelAbilitiesWithTag.AddTag(Ability_BasicAttack);
	CancelAbilitiesWithTag.AddTag(Ability_Skill);
}

void UProjectRAbility_Skill::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	bAiming = true;
	AddDirectTag(State_Aiming);
	UAbilityTask_WaitGameplayEvent* Confirm = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, Event_Input_Confirm, nullptr, false, true);
	Confirm->EventReceived.AddDynamic(this, &UProjectRAbility_Skill::OnConfirm);
	Confirm->ReadyForActivation();
	UAbilityTask_WaitGameplayEvent* Cancel = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, Event_Input_Cancel, nullptr, false, true);
	Cancel->EventReceived.AddDynamic(this, &UProjectRAbility_Skill::OnCancel);
	Cancel->ReadyForActivation();
}

void UProjectRAbility_Skill::OnPhaseFinished()
{
	EndAbilityWithReason(EProjectRAbilityEndReason::Finished, TEXT("Phase finished"));
}

void UProjectRAbility_Skill::OnSafetyNet()
{
	EndAbilityWithReason(EProjectRAbilityEndReason::Failed, TEXT("Phase safety net expired"));
}

void UProjectRAbility_Skill::ResetRuntimeState()
{
	Super::ResetRuntimeState();
	bAiming = false;
	bCommitted = false;
}

void UProjectRAbility_Skill::OnConfirm(FGameplayEventData Payload)
{
	if (!bAiming)
	{
		UE_LOG(LogProjectRAbility, Log, TEXT("Confirm ignored while casting %s"), *GetClass()->GetName());
		return;
	}
	if (!CommitAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo))
	{
		EndAbilityWithReason(EProjectRAbilityEndReason::Failed, TEXT("Commit failed"));
		return;
	}
	bCommitted = true;
	bAiming = false;
	// Add the next state first so observers never see an idle gap during this transition.
	AddDirectTag(State_Casting);
	RemoveDirectTag(State_Aiming);
	AddDirectTag(Block_Move);
	UAbilityTask_WaitDelay* Phase = UAbilityTask_WaitDelay::WaitDelay(this, CastDuration);
	Phase->OnFinish.AddDynamic(this, &UProjectRAbility_Skill::OnPhaseFinished);
	Phase->ReadyForActivation();
	UAbilityTask_WaitDelay* Safety = UAbilityTask_WaitDelay::WaitDelay(this, CastDuration + 1.0f);
	Safety->OnFinish.AddDynamic(this, &UProjectRAbility_Skill::OnSafetyNet);
	Safety->ReadyForActivation();
}

void UProjectRAbility_Skill::OnCancel(FGameplayEventData Payload)
{
	if (bAiming)
	{
		EndAbilityWithReason(EProjectRAbilityEndReason::Finished, TEXT("Aiming canceled by input"));
	}
	else
	{
		UE_LOG(LogProjectRAbility, Log, TEXT("Cancel ignored while casting %s"), *GetClass()->GetName());
	}
}
