#include "AbilitySystem/ProjectRActionStateViewComponent.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "Abilities/GameplayAbility.h"
#include "Engine/Engine.h"
#include "GameFramework/Actor.h"
#include "ProjectRGameplayTags.h"

UProjectRActionStateViewComponent::UProjectRActionStateViewComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

UAbilitySystemComponent* UProjectRActionStateViewComponent::GetOwnerASC() const
{
	const IAbilitySystemInterface* Interface = Cast<IAbilitySystemInterface>(GetOwner());
	return Interface ? Interface->GetAbilitySystemComponent() : nullptr;
}

EProjectRActionState UProjectRActionStateViewComponent::GetActionState() const
{
	using namespace ProjectRGameplayTags;
	const UAbilitySystemComponent* ASC = GetOwnerASC();
	if (!ASC) { return EProjectRActionState::None; }
	if (ASC->HasMatchingGameplayTag(State_Dodge)) { return EProjectRActionState::Dodge; }
	if (ASC->HasMatchingGameplayTag(State_Casting)) { return EProjectRActionState::Casting; }
	if (ASC->HasMatchingGameplayTag(State_Aiming)) { return EProjectRActionState::Aiming; }
	if (ASC->HasMatchingGameplayTag(State_BasicAttack)) { return EProjectRActionState::BasicAttack; }
	return EProjectRActionState::None;
}

void UProjectRActionStateViewComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const UAbilitySystemComponent* ASC = GetOwnerASC();
	if (!ASC) { return; }
	FGameplayTagContainer OwnedTags;
	ASC->GetOwnedGameplayTags(OwnedTags);
	FGameplayTagContainer States;
	FGameplayTagContainer DebugTags;
	for (const FGameplayTag Tag : OwnedTags)
	{
		const FString Name = Tag.ToString();
		if (Name.StartsWith(TEXT("State."))) { States.AddTag(Tag); }
		if (Name.StartsWith(TEXT("State.")) || Name.StartsWith(TEXT("Block.")) || Name.StartsWith(TEXT("Status.")) || Name.StartsWith(TEXT("Phase.")))
		{
			DebugTags.AddTag(Tag);
		}
	}
	// PreActivate adds the incoming owned tags before canceling the previous ability.
	// Observe settled state in Tick, never in a tag-change callback.
	const bool bOverlap = States.Num() >= 2;
	if (bOverlap && !bHadOverlap)
	{
		UE_LOG(LogProjectRAbility, Warning, TEXT("Overlapping action states on %s: %s"), *GetNameSafe(GetOwner()), *States.ToString());
	}
	bHadOverlap = bOverlap;
#if !UE_BUILD_SHIPPING
	if (GEngine)
	{
		const uint64 WarningKey = (static_cast<uint64>(GetUniqueID()) << 1);
		const uint64 DebugKey = WarningKey + 1;
		if (bOverlap)
		{
			GEngine->AddOnScreenDebugMessage(WarningKey, -1.f, FColor::Red, FString::Printf(TEXT("Action state overlap: %s"), *States.ToString()));
		}
		else { GEngine->RemoveOnScreenDebugMessage(WarningKey); }
		if (bShowDebug)
		{
			TArray<FString> ActiveNames;
			for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
			{
				if (Spec.IsActive()) { ActiveNames.Add(GetNameSafe(Spec.Ability->GetClass())); }
			}
			GEngine->AddOnScreenDebugMessage(DebugKey, -1.f, FColor::White, FString::Printf(TEXT("%s: %s | Active: %s"), *GetNameSafe(GetOwner()), *DebugTags.ToString(), *FString::Join(ActiveNames, TEXT(", "))));
		}
		else { GEngine->RemoveOnScreenDebugMessage(DebugKey); }
	}
#endif
}
