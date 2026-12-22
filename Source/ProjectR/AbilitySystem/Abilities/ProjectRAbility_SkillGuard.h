#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/ProjectRAbility_Skill.h"
#include "GameplayEffectTypes.h"
#include "TimerManager.h"
#include "ProjectRAbility_SkillGuard.generated.h"

class UAbilityTask_PlayMontageAndWait;

UCLASS()
class PROJECTR_API UProjectRAbility_SkillGuard : public UProjectRAbility_Skill
{
	GENERATED_BODY()

public:
	UProjectRAbility_SkillGuard();

protected:
	UPROPERTY(EditDefaultsOnly, Category="Guard", meta=(ClampMin="0.01"))
	float GuardDuration = 1.5f;
	UPROPERTY(EditDefaultsOnly, Category="Guard")
	TSubclassOf<UGameplayEffect> GuardEffect;

	virtual void OnCastConfirmed() override;
	virtual void StartCastActionPhase() override;
	virtual void ResetRuntimeState() override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	void OnGuardDurationElapsed();
	void ClearGuardRuntime();

	FActiveGameplayEffectHandle ActiveGuardEffect;
	FTimerHandle GuardTimer;
	UPROPERTY(Transient)
	TObjectPtr<UAbilityTask_PlayMontageAndWait> GuardMontageTask;
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveGuardMontage;
};
