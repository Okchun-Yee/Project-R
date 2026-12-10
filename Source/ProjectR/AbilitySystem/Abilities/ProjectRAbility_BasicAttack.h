#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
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
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
	virtual void OnActionPhaseFinished() override;
	virtual void OnHitWindowBegin() override;

	UPROPERTY(EditDefaultsOnly, Category="Tuning", meta=(ClampMin="0"))
	float Damage = 10.f;
	UPROPERTY(EditDefaultsOnly, Category="Tuning", meta=(ClampMin="0"))
	float AttackRange = 150.f;
	UPROPERTY(EditDefaultsOnly, Category="Tuning", meta=(ClampMin="0"))
	float ApproachTimeout = 5.f;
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
	bool IsHostile(const AActor* Target) const;
	bool IsDead(AActor* Target) const;
	void FacePoint(const FVector& Point);
	void StartSwing();
	void CheckApproach();
	void StopApproach(const TCHAR* Reason);
	UPROPERTY(Transient)
	TWeakObjectPtr<AActor> ApproachTarget;
	FTimerHandle ApproachTimer;
	double ApproachStartedAt = 0.0;
	bool bApproaching = false;
	UFUNCTION()
	void OnMoveRequested(FGameplayEventData Payload);
	UFUNCTION()
	void OnAttackReleased(FGameplayEventData Payload);
	bool bEndAfterSwing = false;
};
