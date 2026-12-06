#include "AbilitySystem/ProjectRGameplayAbility.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"

UProjectRGameplayAbility::UProjectRGameplayAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
}

void UProjectRGameplayAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	ResetRuntimeState();
	UE_LOG(LogProjectRAbility, Log, TEXT("Activate %s"), *GetClass()->GetName());
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
}

void UProjectRGameplayAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	// Super defers the end while ScopeLockCount > 0 and calls EndAbility again later, and ignores
	// calls on an ability that already ended; log only the call that actually ends the ability.
	if (IsEndAbilityValid(Handle, ActorInfo) && ScopeLockCount == 0)
	{
		UE_LOG(LogProjectRAbility, Log, TEXT("End %s (%s)"), *GetClass()->GetName(), bWasCancelled ? TEXT("Canceled") : TEXT("Finished"));
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UProjectRGameplayAbility::ResetRuntimeState()
{
}
