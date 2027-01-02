#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/ProjectRGameplayAbility.h"
#include "AbilitySystem/ProjectRSkillData.h"
#include "AbilitySystem/ProjectRSkillModifierComponent.h"
#include "Combat/ProjectRAimIndicatorComponent.h"
#include "ProjectRAbility_Skill.generated.h"

class UCharacterMovementComponent;
class UNiagaraSystem;
class UNiagaraComponent;
class USoundBase;
class UAudioComponent;
struct FHitResult;

UCLASS(Abstract)
class PROJECTR_API UProjectRAbility_Skill : public UProjectRGameplayAbility
{
	GENERATED_BODY()
public:
	UProjectRAbility_Skill();

	bool WasCommittedThisActivation() const { return bCommitted; }

protected:
	virtual FProjectRAimShape GetAimShape() const { return {}; }
	TOptional<FProjectRSkillRow> GetCurrentFinalValues() const;
	TOptional<FVector> GetLiveAimLocation() const;

	const TOptional<FVector>& GetConfirmedLocation() const { return ConfirmedLocation; }
	FVector ResolveGroundPoint(const FVector& Start, float Range, float SearchExtent, bool& bInPlace, bool& bProjected) const;
	FVector ProjectGroundPoint(const FVector& Point, float SearchExtent, bool& bProjected) const;
	virtual void HandleConfirm(const FGameplayEventData& Payload) { ConfirmCast(&Payload); }
	bool CommitSkill();
	void ConfirmCast(const FGameplayEventData* Payload, TOptional<FVector> FallbackLocation = {});
	virtual void OnCastConfirmed() {}
	// Separate from confirmation so fixed-duration skills can own their animation lifetime.
	virtual void StartCastActionPhase();

	UPROPERTY(EditDefaultsOnly, Category="Skill")
	bool bCastOnActivate = false;

	// Zero blocks movement while casting. Positive values allow this share of normal speed.
	UPROPERTY(EditDefaultsOnly, Category="Skill", meta=(ClampMin="0"))
	float CastMoveSpeedRate = 0.f;

	// Protect the committed cast from interruption even without a low-health passive.
	UPROPERTY(EditDefaultsOnly, Category="Skill")
	bool bSuperArmorWhileCasting = false;

	// Finds pawns within Radius of Origin. AngleDegrees of 360 or more covers a full circle.
	// Forward must be normalized. Returns one hit per overlapped component.
	// ApplyDamageToHits skips duplicate actors and invalid targets.
	TArray<FHitResult> FindTargetsInArea(const FVector& Origin, const FVector& Forward, float Radius, float AngleDegrees) const;

	virtual FProjectRDamagePayload MakeDamagePayload(float DamageAmount) override;
	void ApplyOnHitEffects(TConstArrayView<AActor*> DamagedActors);
	// Skills whose Range measures travel distance return false.
	virtual bool DoesRangeScaleTrail() const { return true; }
	float GetTrailScale() const { return ActiveTrailScale; }
	float GetEffectScale() const { return ActiveEffectScale; }
	virtual void PlayCastVfx();
	virtual void StopCastVfx();
	virtual void PlayCastSound();
	virtual void StopCastSound();
	virtual void PlayImpactVfx(const FVector& Location, const FRotator& Rotation);
	virtual void PlayAreaVfx(float Radius, float AngleDegrees);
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
	// Niagara user float shared by the trail, cast and impact effects.
	UPROPERTY(EditDefaultsOnly, Category="VFX")
	FName TrailScaleParameter = TEXT("SkillScale");

	UPROPERTY(EditDefaultsOnly, Category="VFX")
	TObjectPtr<UNiagaraSystem> CastVfx;
	UPROPERTY(EditDefaultsOnly, Category="VFX")
	FName CastVfxSocket = NAME_None;
	// Offsets are relative to CastVfxSocket (socket space).
	UPROPERTY(EditDefaultsOnly, Category="VFX")
	FVector CastVfxLocationOffset = FVector::ZeroVector;
	UPROPERTY(EditDefaultsOnly, Category="VFX")
	FRotator CastVfxRotationOffset = FRotator::ZeroRotator;
	UPROPERTY(EditDefaultsOnly, Category="VFX")
	TObjectPtr<UNiagaraSystem> ImpactVfx;
	// Offsets are relative to the supplied impact rotation.
	UPROPERTY(EditDefaultsOnly, Category="VFX")
	FVector ImpactVfxLocationOffset = FVector::ZeroVector;
	UPROPERTY(EditDefaultsOnly, Category="VFX")
	FRotator ImpactVfxRotationOffset = FRotator::ZeroRotator;

	UPROPERTY(EditDefaultsOnly, Category="VFX")
	TObjectPtr<UNiagaraSystem> AreaVfx;
	// Offset from the feet in the caster's yaw frame.
	UPROPERTY(EditDefaultsOnly, Category="VFX")
	FVector AreaVfxLocationOffset = FVector::ZeroVector;
	// Niagara user floats for reach in centimeters and full angle in degrees.
	UPROPERTY(EditDefaultsOnly, Category="VFX")
	FName AreaRangeParameter = TEXT("SkillRange");
	UPROPERTY(EditDefaultsOnly, Category="VFX")
	FName AreaAngleParameter = TEXT("SkillAngle");

	// A montage Play Sound notify leaves no component for us to stop on cancellation.
	UPROPERTY(EditDefaultsOnly, Category="Sound")
	TObjectPtr<USoundBase> CastSound;
	UPROPERTY(EditDefaultsOnly, Category="Sound", meta=(ClampMin="0.0"))
	float CastSoundFadeOut = 0.1f;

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
	void AddOnHitSpecs(FProjectRDamagePayload& Payload);
	void RestoreCastMoveSpeed();
	UPROPERTY(Transient)
	TObjectPtr<UCharacterMovementComponent> CastMovement;
	float PreviousMaxWalkSpeed = 0.f;

	bool ShouldGrantCastSuperArmor() const;
	const FProjectRSkillRow* FindSkillRow() const;
	void EndAim();
	UPROPERTY(Transient)
	TWeakObjectPtr<UProjectRAimIndicatorComponent> AimIndicator;
	// Stops only the trail; unlike OnHitWindowEnd it runs no subclass hit-window logic.
	void StopTrail();
	TOptional<FProjectRSkillRow> ActiveValues;
	TOptional<FVector> ConfirmedLocation;
	UPROPERTY(Transient)
	TArray<FProjectRSkillOnHitEffect> ActiveOnHitEffects;
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> ActiveTrail;
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> ActiveCastVfx;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> ActiveCastSound;
	float ActiveTrailScale = 1.f;
	float ActiveEffectScale = 1.f;
	bool bCastSocketWarningLogged = false;
	bool bTrailSocketWarningLogged = false;
	mutable bool bSkillRowWarningLogged = false;

	UFUNCTION()
	void OnConfirm(FGameplayEventData Payload);
	UFUNCTION()
	void OnCancel(FGameplayEventData Payload);
	bool bAiming = false;
	bool bCommitted = false;
};
