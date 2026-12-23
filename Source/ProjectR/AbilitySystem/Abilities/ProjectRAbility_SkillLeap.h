#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/ProjectRAbility_Skill.h"
#include "TimerManager.h"
#include "ProjectRAbility_SkillLeap.generated.h"

class ACharacter;
class UAbilityTask_ApplyRootMotionJumpForce;
class UCapsuleComponent;

UCLASS()
class PROJECTR_API UProjectRAbility_SkillLeap : public UProjectRAbility_Skill
{
	GENERATED_BODY()
protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void StartCastActionPhase() override;
	virtual void OnActionPhaseFinished() override;
	virtual void ResetRuntimeState() override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
	// Only the landing applies damage, regardless of montage notifies.
	virtual void OnHitWindowBegin() override {}
	virtual void OnHitWindowEnd() override {}

	UPROPERTY(EditDefaultsOnly, Category="Leap", meta=(ClampMin="0"))
	float LeapHeight = 250.f;
	UPROPERTY(EditDefaultsOnly, Category="Leap", meta=(ClampMin="0.01"))
	float LeapDuration = 0.6f;
	UPROPERTY(EditDefaultsOnly, Category="Leap", meta=(ClampMin="0"))
	float ImpactRadius = 250.f;
	UPROPERTY(EditDefaultsOnly, Category="Leap", meta=(ClampMin="0"))
	float NavSearchExtent = 300.f;
	UPROPERTY(EditDefaultsOnly, Category="Leap")
	FName LandSectionName = TEXT("Slam");
	UPROPERTY(EditDefaultsOnly, Category="Debug")
	bool bDrawHitArea = false;

private:
	UFUNCTION()
	void CaptureConfirm(FGameplayEventData Payload);
	UFUNCTION()
	void OnLeapFinished();
	void OnLeapTimeout();
	void StopLeap();

	UPROPERTY(Transient)
	TObjectPtr<ACharacter> LeapingCharacter;
	UPROPERTY(Transient)
	TObjectPtr<UCapsuleComponent> LeapCapsule;
	UPROPERTY(Transient)
	TObjectPtr<UAbilityTask_ApplyRootMotionJumpForce> MovementTask;
	TOptional<FVector> ConfirmPoint;
	FTimerHandle LeapTimeout;
	ECollisionResponse SavedPawnResponse = ECR_Block;
	bool bLeaping = false;
	bool bActionFinished = false;
};
