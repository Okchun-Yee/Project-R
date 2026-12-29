#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/ProjectRAbility_Skill.h"
#include "ProjectRAbility_SkillShout.generated.h"

UCLASS()
class PROJECTR_API UProjectRAbility_SkillShout : public UProjectRAbility_Skill
{
	GENERATED_BODY()

public:
	UProjectRAbility_SkillShout();

	virtual void OnAvatarSet(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec) override;
	virtual void OnRemoveAbility(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec) override;

protected:
	virtual void OnCastConfirmed() override;
	virtual void OnHitWindowBegin() override;

	UPROPERTY(EditDefaultsOnly, Category="Shout", meta=(ClampMin="0.01"))
	float EffectDuration = 8.f;

	UPROPERTY(EditDefaultsOnly, Category="Shout", meta=(ClampMin="0"))
	float BaseDamageBonus = 0.15f;

	UPROPERTY(EditDefaultsOnly, Category="Shout", meta=(ClampMin="0"))
	float AttackSpeedBonus = 0.15f;

	UPROPERTY(EditDefaultsOnly, Category="Shout", meta=(ClampMin="0", ClampMax="1"))
	float EnemyDamageReduction = 0.15f;

	UPROPERTY(EditDefaultsOnly, Category="Debug")
	bool bDrawShoutArea = false;

private:
	bool bApplied = false;
	// These outlive the action phase, including cancellation after contact.
	UPROPERTY(Transient)
	TWeakObjectPtr<UAbilitySystemComponent> ObservedASC;
	FDelegateHandle DeathListener;
	TSet<FActiveGameplayEffectHandle> WeakenHandles;

	void OnDeathChanged(FGameplayTag Tag, int32 Count);
	void StopTracking();
	bool OwnsWeaken(FActiveGameplayEffectHandle Handle) const;
};
