#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "AbilitySystem/Abilities/ProjectRAbility_Skill.h"
#include "ProjectRAbility_SkillCharged.generated.h"

UCLASS(Abstract)
class PROJECTR_API UProjectRAbility_SkillCharged : public UProjectRAbility_Skill
{
	GENERATED_BODY()
public:
	bool IsCharging() const { return bCharging; }
	float GetChargeRatio() const;
	int32 GetChargeStage() const { return StageIndex; }
	int32 GetStageCount() const { return StageTimes.Num() + 1; }

protected:
	virtual void HandleConfirm(const FGameplayEventData& Payload) override;
	virtual void ResetRuntimeState() override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	template<typename T>
	T StageValue(const TArray<T>& Entries, T Default) const
	{
		return Entries.IsEmpty() ? Default : Entries[FMath::Min(StageIndex, Entries.Num() - 1)];
	}

	// Ascending thresholds in seconds. Stage zero starts on press.
	UPROPERTY(EditDefaultsOnly, Category="Charge", meta=(ClampMin="0"))
	TArray<float> StageTimes;
	UPROPERTY(EditDefaultsOnly, Category="Charge", meta=(ClampMin="0"))
	float MaxHoldTime = 2.f;
	UPROPERTY(EditDefaultsOnly, Category="Charge")
	bool bCommitOnChargeStart = false;
	UPROPERTY(EditDefaultsOnly, Category="Charge")
	bool bSuperArmorWhileCharging = false;
	UPROPERTY(EditDefaultsOnly, Category="Charge")
	TObjectPtr<UAnimMontage> ChargeMontage;
	UPROPERTY(EditDefaultsOnly, Category="Charge")
	TObjectPtr<UNiagaraSystem> StageVfx;
	UPROPERTY(EditDefaultsOnly, Category="Charge")
	FName StageVfxSocket = TEXT("WeaponSocket_R");
	UPROPERTY(EditDefaultsOnly, Category="Charge")
	TObjectPtr<USoundBase> StageSound;
	UPROPERTY(EditDefaultsOnly, Category="Charge")
	float StagePitchStep = 0.12f;

	UFUNCTION(BlueprintImplementableEvent)
	void OnChargeStageReached(int32 Stage);

private:
	UFUNCTION()
	void OnRelease(FGameplayEventData Payload);
	void UpdateCharge();
	void AdvanceStages(float Elapsed);
	void NotifyStage();
	void StopCharging();
	float HeldSeconds() const;

	FTimerHandle ChargeTimer;
	TOptional<FVector> LastAim;
	double ChargeStart = 0.0;
	int32 StageIndex = 0;
	bool bCharging = false;
	bool bReleased = false;
};
