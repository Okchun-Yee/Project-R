#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/ProjectRGameplayAbility.h"
#include "AbilitySystem/ProjectRSkillData.h"
#include "AbilitySystem/ProjectRSkillModifierComponent.h"
#include "ProjectRAbility_Skill.generated.h"

class UNiagaraSystem;
class UNiagaraComponent;

UCLASS(Abstract)
class PROJECTR_API UProjectRAbility_Skill : public UProjectRGameplayAbility
{
	GENERATED_BODY()
public:
	UProjectRAbility_Skill();

	bool WasCommittedThisActivation() const { return bCommitted; }

protected:
	void ConfirmCast(const FGameplayEventData* Payload);
	virtual void OnCastConfirmed() {}
	// Separate from confirmation so fixed-duration skills can own their animation lifetime.
	virtual void StartCastActionPhase();

	UPROPERTY(EditDefaultsOnly, Category="Skill")
	bool bCastOnActivate = false;

	void ApplyOnHitEffects(TConstArrayView<AActor*> DamagedActors);
	float GetTrailScale() const { return ActiveTrailScale; }
	virtual void OnHitWindowBegin() override;
	virtual void OnHitWindowEnd() override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	UPROPERTY(EditDefaultsOnly, Category="VFX")
	TObjectPtr<UNiagaraSystem> TrailVfx;
	UPROPERTY(EditDefaultsOnly, Category="VFX")
	FName TrailSocket = TEXT("WeaponSocket_R");
	// Offsets are relative to TrailSocket (socket space), like the montage notify offsets.
	UPROPERTY(EditDefaultsOnly, Category="VFX")
	FVector TrailLocationOffset = FVector::ZeroVector;
	UPROPERTY(EditDefaultsOnly, Category="VFX")
	FRotator TrailRotationOffset = FRotator::ZeroRotator;
	UPROPERTY(EditDefaultsOnly, Category="VFX")
	FName TrailScaleParameter = TEXT("SkillScale");

	virtual float GetCooldownDuration() const override;
	const FProjectRSkillRow* GetActiveValues() const { return ActiveValues.IsSet() ? &ActiveValues.GetValue() : nullptr; }

	UPROPERTY(EditDefaultsOnly, Category="Skill", meta=(RowType="/Script/ProjectR.ProjectRSkillRow"))
	FDataTableRowHandle SkillRow;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void ResetRuntimeState() override;

	UPROPERTY(EditDefaultsOnly, Category="Animation")
	TObjectPtr<UAnimMontage> Montage;
	UPROPERTY(EditDefaultsOnly, Category="Animation", meta=(ClampMin="0.01"))
	float MontagePlayRate = 1.0f;

	// Used only when no montage plays.
	UPROPERTY(EditDefaultsOnly, Category="Tuning", meta=(ClampMin="0.01"))
	float CastDuration = 0.5f;

private:
	const FProjectRSkillRow* FindSkillRow() const;
	TOptional<FProjectRSkillRow> GetCurrentFinalValues() const;
	// Stops only the trail; unlike OnHitWindowEnd it runs no subclass hit-window logic.
	void StopTrail();
	TOptional<FProjectRSkillRow> ActiveValues;
	UPROPERTY(Transient)
	TArray<FProjectRSkillOnHitEffect> ActiveOnHitEffects;
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> ActiveTrail;
	float ActiveTrailScale = 1.f;
	bool bTrailSocketWarningLogged = false;
	mutable bool bSkillRowWarningLogged = false;

	UFUNCTION()
	void OnConfirm(FGameplayEventData Payload);
	UFUNCTION()
	void OnCancel(FGameplayEventData Payload);
	bool bAiming = false;
	bool bCommitted = false;
};
