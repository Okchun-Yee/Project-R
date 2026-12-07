#include "AbilitySystem/Abilities/ProjectRAbility_BasicAttack.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "ProjectRGameplayTags.h"

using namespace ProjectRGameplayTags;

UProjectRAbility_BasicAttack::UProjectRAbility_BasicAttack()
{
	SetAssetTags(FGameplayTagContainer(Ability_BasicAttack));
	ActivationBlockedTags.AddTag(State_Casting);
	ActivationBlockedTags.AddTag(State_Dodge);
	ActivationBlockedTags.AddTag(State_Aiming);
	ActivationOwnedTags.AddTag(State_BasicAttack);
}

void UProjectRAbility_BasicAttack::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	AddDirectTag(Phase_BasicAttack_Swing);
	AddDirectTag(Block_Move);
	UAbilityTask_WaitGameplayEvent* Move = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, Event_Input_MoveRequested, nullptr, false, true);
	Move->EventReceived.AddDynamic(this, &UProjectRAbility_BasicAttack::OnMoveRequested);
	Move->ReadyForActivation();
	UAbilityTask_WaitGameplayEvent* Released = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, Event_Input_AttackReleased, nullptr, false, true);
	Released->EventReceived.AddDynamic(this, &UProjectRAbility_BasicAttack::OnAttackReleased);
	Released->ReadyForActivation();
	UAbilityTask_WaitDelay* Phase = UAbilityTask_WaitDelay::WaitDelay(this, SwingDuration);
	Phase->OnFinish.AddDynamic(this, &UProjectRAbility_BasicAttack::OnPhaseFinished);
	Phase->ReadyForActivation();
	UAbilityTask_WaitDelay* Safety = UAbilityTask_WaitDelay::WaitDelay(this, SwingDuration + 1.0f);
	Safety->OnFinish.AddDynamic(this, &UProjectRAbility_BasicAttack::OnSafetyNet);
	Safety->ReadyForActivation();
}

void UProjectRAbility_BasicAttack::OnPhaseFinished()
{
	EndAbilityWithReason(EProjectRAbilityEndReason::Finished, bEndAfterSwing ? TEXT("Swing finished after move request") : TEXT("Swing finished"));
}

void UProjectRAbility_BasicAttack::OnSafetyNet()
{
	EndAbilityWithReason(EProjectRAbilityEndReason::Failed, TEXT("Phase safety net expired"));
}

void UProjectRAbility_BasicAttack::ResetRuntimeState()
{
	Super::ResetRuntimeState();
	bEndAfterSwing = false;
}

void UProjectRAbility_BasicAttack::OnMoveRequested(FGameplayEventData Payload)
{
	UE_LOG(LogProjectRAbility, Log, TEXT("Move requested during swing"));
	bEndAfterSwing = true;
}

void UProjectRAbility_BasicAttack::OnAttackReleased(FGameplayEventData Payload)
{
	UE_LOG(LogProjectRAbility, Log, TEXT("Attack released during swing"));
}
