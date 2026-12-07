#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "ProjectRGameplayAbility.generated.h"

enum class EProjectRAbilityEndReason : uint8 { Finished, Canceled, Failed };

UCLASS(Abstract)
class PROJECTR_API UProjectRGameplayAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UProjectRGameplayAbility();
	const TArray<FAbilityTriggerData>& GetClassAbilityTriggers() const { return AbilityTriggers; }
	const FGameplayEventData& GetActivationEventData() const { return ActivationEventData; }

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	virtual void ResetRuntimeState();
	void AddDirectTag(FGameplayTag Tag);
	void RemoveDirectTag(FGameplayTag Tag);
	void EndAbilityWithReason(EProjectRAbilityEndReason Reason, const TCHAR* Detail);

private:
	FGameplayTagContainer DirectTags;
	UPROPERTY()
	FGameplayEventData ActivationEventData;
	TOptional<EProjectRAbilityEndReason> RequestedEndReason;
	FString EndDetail;
};
