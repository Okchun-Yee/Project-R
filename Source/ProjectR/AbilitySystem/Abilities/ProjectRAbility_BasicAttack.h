#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/ProjectRGameplayAbility.h"
#include "ProjectRAbility_BasicAttack.generated.h"

UCLASS()
class PROJECTR_API UProjectRAbility_BasicAttack : public UProjectRGameplayAbility
{
	GENERATED_BODY()
public:
	UProjectRAbility_BasicAttack();

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void ResetRuntimeState() override;
	virtual void OnActionPhaseFinished() override;
	virtual void OnHitWindowBegin() override;

	UPROPERTY(EditDefaultsOnly, Category="Tuning", meta=(ClampMin="0"))
	float Damage = 10.f;
	UPROPERTY(EditDefaultsOnly, Category="Tuning", meta=(ClampMin="0"))
	float HitRange = 150.f;
	UPROPERTY(EditDefaultsOnly, Category="Tuning", meta=(ClampMin="0"))
	float HitRadius = 60.f;
	UPROPERTY(EditDefaultsOnly, Category="Debug")
	bool bDrawHitSweep = false;

	UPROPERTY(EditDefaultsOnly, Category="Animation")
	TObjectPtr<UAnimMontage> Montage;
	UPROPERTY(EditDefaultsOnly, Category="Animation", meta=(ClampMin="0.01"))
	float MontagePlayRate = 1.4f;

	// Used only when no montage plays.
	UPROPERTY(EditDefaultsOnly, Category="Tuning", meta=(ClampMin="0.01"))
	float SwingDuration = 0.5f;

private:
	UFUNCTION()
	void OnMoveRequested(FGameplayEventData Payload);
	UFUNCTION()
	void OnAttackReleased(FGameplayEventData Payload);
	bool bEndAfterSwing = false;
};
