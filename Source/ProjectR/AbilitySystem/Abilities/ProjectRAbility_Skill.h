#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/ProjectRGameplayAbility.h"
#include "ProjectRAbility_Skill.generated.h"

UCLASS(Abstract)
class PROJECTR_API UProjectRAbility_Skill : public UProjectRGameplayAbility
{
	GENERATED_BODY()
public:
	UProjectRAbility_Skill();

	bool WasCommittedThisActivation() const { return bCommitted; }

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void ResetRuntimeState() override;

	UPROPERTY(EditDefaultsOnly, Category="Tuning", meta=(ClampMin="0.01"))
	float CastDuration = 0.5f;

private:
	UFUNCTION()
	void OnPhaseFinished();
	UFUNCTION()
	void OnSafetyNet();
	UFUNCTION()
	void OnConfirm(FGameplayEventData Payload);
	UFUNCTION()
	void OnCancel(FGameplayEventData Payload);
	bool bAiming = false;
	bool bCommitted = false;
};
