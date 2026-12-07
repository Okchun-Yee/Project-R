#include "AbilitySystem/ProjectRGameplayAbility.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"

UProjectRGameplayAbility::UProjectRGameplayAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
}

void UProjectRGameplayAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	ResetRuntimeState();
	if (TriggerEventData)
	{
		ActivationEventData = *TriggerEventData;
	}
	UE_LOG(LogProjectRAbility, Log, TEXT("Activate %s"), *GetClass()->GetName());
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
}

void UProjectRGameplayAbility::AddDirectTag(FGameplayTag Tag)
{
	if (!DirectTags.HasTagExact(Tag))
	{
		GetAbilitySystemComponentFromActorInfo()->AddLooseGameplayTag(Tag);
		DirectTags.AddTag(Tag);
	}
}

void UProjectRGameplayAbility::RemoveDirectTag(FGameplayTag Tag)
{
	if (DirectTags.HasTagExact(Tag))
	{
		GetAbilitySystemComponentFromActorInfo()->RemoveLooseGameplayTag(Tag);
		DirectTags.RemoveTag(Tag);
	}
}

void UProjectRGameplayAbility::EndAbilityWithReason(EProjectRAbilityEndReason Reason, const TCHAR* Detail)
{
	RequestedEndReason = Reason;
	EndDetail = Detail;
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, Reason != EProjectRAbilityEndReason::Finished);
}

void UProjectRGameplayAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	// Super defers ends under a scope lock; clean up and log only the call that really ends.
	if (IsEndAbilityValid(Handle, ActorInfo) && ScopeLockCount == 0)
	{
		const EProjectRAbilityEndReason Reason = RequestedEndReason.Get(bWasCancelled ? EProjectRAbilityEndReason::Canceled : EProjectRAbilityEndReason::Finished);
		const TCHAR* ReasonText = Reason == EProjectRAbilityEndReason::Failed ? TEXT("Failed") : Reason == EProjectRAbilityEndReason::Canceled ? TEXT("Canceled") : TEXT("Finished");
		UE_LOG(LogProjectRAbility, Log, TEXT("End %s (%s): %s"), *GetClass()->GetName(), ReasonText, EndDetail.IsEmpty() ? TEXT("External end") : *EndDetail);
		if (Reason == EProjectRAbilityEndReason::Failed)
		{
			UE_LOG(LogProjectRAbility, Warning, TEXT("Ability failed %s: %s"), *GetClass()->GetName(), *EndDetail);
		}
		// Loose tags are not engine-owned. Remove them before Super broadcasts OnAbilityEnded.
		const FGameplayTagContainer TagsToRemove = DirectTags;
		for (const FGameplayTag Tag : TagsToRemove)
		{
			RemoveDirectTag(Tag);
		}
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UProjectRGameplayAbility::ResetRuntimeState()
{
	ActivationEventData = FGameplayEventData();
	RequestedEndReason.Reset();
	EndDetail.Reset();
}
