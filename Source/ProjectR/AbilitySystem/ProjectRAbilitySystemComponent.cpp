#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "Abilities/GameplayAbility.h"

DEFINE_LOG_CATEGORY(LogProjectRAbility);

void UProjectRAbilitySystemComponent::BeginPlay()
{
	Super::BeginPlay();

	if (!AbilityFailedHandle.IsValid())
	{
		AbilityFailedHandle = AbilityFailedCallbacks.AddUObject(this, &UProjectRAbilitySystemComponent::OnAbilityFailed);
	}
}

void UProjectRAbilitySystemComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	AbilityFailedCallbacks.Remove(AbilityFailedHandle);
	AbilityFailedHandle.Reset();

	Super::EndPlay(EndPlayReason);
}

void UProjectRAbilitySystemComponent::OnAbilityFailed(const UGameplayAbility* Ability, const FGameplayTagContainer& FailureTags)
{
	UE_LOG(LogProjectRAbility, Log, TEXT("Activation failed %s: %s"), *GetNameSafe(Ability ? Ability->GetClass() : nullptr), *FailureTags.ToString());
}
