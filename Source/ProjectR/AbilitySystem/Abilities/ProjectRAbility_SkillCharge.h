#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/ProjectRAbility_Skill.h"
#include "ProjectRAbility_SkillCharge.generated.h"

class ACharacter;
class UAbilityTask_ApplyRootMotionConstantForce;

UCLASS()
class PROJECTR_API UProjectRAbility_SkillCharge : public UProjectRAbility_Skill
{
	GENERATED_BODY()
protected:
	virtual FProjectRAimShape GetAimShape() const override;
	virtual void StartCastActionPhase() override;
	virtual void OnActionPhaseFinished() override;
	virtual void ResetRuntimeState() override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
	// Contact owns damage; montage windows must never cause another hit.
	virtual void OnHitWindowBegin() override {}
	virtual void OnHitWindowEnd() override {}

	UPROPERTY(EditDefaultsOnly, Category="Charge", meta=(ClampMin="0.01"))
	float ChargeSpeed = 1200.f;
	UPROPERTY(EditDefaultsOnly, Category="Charge", meta=(ClampMin="0"))
	float HitRadius = 60.f;
	UPROPERTY(EditDefaultsOnly, Category="Charge", meta=(ClampMin="0"))
	float KnockbackDistance = 200.f;
	UPROPERTY(EditDefaultsOnly, Category="Charge", meta=(ClampMin="0.01"))
	float KnockbackDuration = 0.2f;
	UPROPERTY(EditDefaultsOnly, Category="Charge")
	FName HitSectionName = TEXT("Bash");
	UPROPERTY(EditDefaultsOnly, Category="Debug")
	bool bDrawHitArea = false;

private:
	float GetScaledHitRadius(const FProjectRSkillRow& Values) const { return FMath::Max(0.f, HitRadius * Values.SizeScale); }
	UFUNCTION()
	void OnMovementUpdated(float DeltaSeconds, FVector OldLocation, FVector OldVelocity);
	UFUNCTION()
	void OnMovementFinished();
	void CheckContact();
	void StopCharge();
	void ContactTarget(const FHitResult& Hit);

	UPROPERTY(Transient)
	TObjectPtr<ACharacter> ChargingCharacter;
	UPROPERTY(Transient)
	TObjectPtr<UAbilityTask_ApplyRootMotionConstantForce> MovementTask;
	FVector ChargeDirection = FVector::ZeroVector;
	FVector ChargeStart = FVector::ZeroVector;
	FVector PreviousLocation = FVector::ZeroVector;
	float ChargeDistance = 0.f;
	float ActiveHitRadius = 0.f;
	bool bCharging = false;
	bool bActionFinished = false;
};
