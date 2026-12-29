#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/ProjectRAbility_Skill.h"
#include "TimerManager.h"
#include "ProjectRAbility_SkillMultiHit.generated.h"

class UAbilityTask_PlayMontageAndWait;

UCLASS()
class PROJECTR_API UProjectRAbility_SkillMultiHit : public UProjectRAbility_Skill
{
	GENERATED_BODY()

public:
	UProjectRAbility_SkillMultiHit();

protected:
	UPROPERTY(EditDefaultsOnly, Category="MultiHit", meta=(ClampMin="1"))
	int32 HitCount = 5;
	UPROPERTY(EditDefaultsOnly, Category="MultiHit", meta=(ClampMin="0.01"))
	float HitInterval = 0.4f;
	UPROPERTY(EditDefaultsOnly, Category="Debug")
	bool bDrawHitArea = false;

	virtual void OnCastConfirmed() override;
	virtual void StartCastActionPhase() override;
	virtual void ResetRuntimeState() override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	friend class FProjectRMultiHitCancelTest;

	void OnHitInterval();
	void ClearMultiHitRuntime();

	FTimerHandle HitTimer;
	int32 HitIndex = 0;
	bool bHasLandedHit = false;

	UPROPERTY(Transient)
	TObjectPtr<UAbilityTask_PlayMontageAndWait> MultiHitMontageTask;
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveMultiHitMontage;
};
