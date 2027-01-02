#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "Combat/ProjectRDamagePayload.h"
#include "Engine/DataTable.h"
#include "ProjectRGameplayAbility.generated.h"

class UAnimMontage;
struct FHitResult;

enum class EProjectRAbilityEndReason : uint8 { Finished, Canceled, Failed };

UCLASS(Abstract)
class PROJECTR_API UProjectRGameplayAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UProjectRGameplayAbility();
	const TArray<FAbilityTriggerData>& GetClassAbilityTriggers() const { return AbilityTriggers; }
	const FGameplayEventData& GetActivationEventData() const { return ActivationEventData; }
	virtual const FGameplayTagContainer* GetCooldownTags() const override;
	virtual bool CheckCooldown(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	virtual void ApplyCooldown(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) const override;

protected:
	// Requires valid source and target teams, both set and different.
	bool IsHostile(const AActor* Target) const;
	// Reports the target ability system's dead tag; false without an ability system.
	bool IsDead(AActor* Target) const;
	// Changes avatar yaw only; an overlapping point leaves its rotation unchanged.
	void FacePoint(const FVector& Point);
	// Reads the first location target datum; failure leaves OutLocation unchanged.
	static bool GetEventLocation(const FGameplayEventData& Payload, FVector& OutLocation);
	TSharedPtr<FProjectRSkillHitState> SkillHitState;
	// Capture before ending the ability. Later activations reuse this same instance.
	virtual FProjectRDamagePayload MakeDamagePayload(float DamageAmount);
	// Returns each successfully damaged actor once; only character hits receive feedback.
	TArray<AActor*> ApplyDamageToHits(TConstArrayView<FHitResult> Hits, float DamageAmount, bool bPlayHitStop = true);

	UPROPERTY(EditDefaultsOnly, Category="Feedback", meta=(RowType="/Script/ProjectR.ProjectRHitFeedbackRow"))
	FDataTableRowHandle HitFeedback;

	const FProjectRHitFeedbackRow* FindHitFeedback(FName& OutRowName);

	virtual float GetCooldownDuration() const;

	UPROPERTY(EditDefaultsOnly, Category="Cooldown", meta=(ClampMin="0"))
	float CooldownDuration = 0.f;
	UPROPERTY(EditDefaultsOnly, Category="Cooldown")
	FGameplayTag CooldownTag;

	// Resets per-activation state (instances are reused), stores the trigger payload, then calls Super.
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	// On the real end only (not deferred by a scope lock): stops the action phase, logs the reason, removes direct tags.
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
	// Stops the action phase before Super so montage task callbacks cannot end the ability a second time.
	virtual void CancelAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateCancelAbility) override;

	// Plays a montage when the avatar has an anim instance; otherwise uses the fallback timer.
	// A safety-net timer (expected length + 1 s) ends the ability as Failed if the phase never finishes.
	void StartActionPhase(UAnimMontage* Montage, float PlayRate, float FallbackDuration);
	// Called once when the action phase ends normally. Default ends the ability as Finished.
	virtual void OnActionPhaseFinished();
	virtual void OnHitWindowBegin();
	virtual void OnHitWindowEnd();
	// Clears per-activation state. Called on every activation; overrides must call Super.
	virtual void ResetRuntimeState();
	// Adds a loose tag to the owner's ASC and records it so EndAbility removes it.
	void AddDirectTag(FGameplayTag Tag);
	// Removes a loose tag only if this ability added it.
	void RemoveDirectTag(FGameplayTag Tag);
	// Ends with an explicit reason and log detail. Canceled and Failed end with bWasCancelled = true.
	void EndAbilityWithReason(EProjectRAbilityEndReason Reason, const TCHAR* Detail);

private:
	FGameplayEffectSpecHandle MakeDamageSpec(float DamageAmount);
	void CaptureFeedback(FProjectRDamagePayload& Payload);

	// Configuration warnings persist across activations of this instance.
	bool bHitFeedbackWarningLogged = false;
	bool bStartedAttackerHitStop = false;

	// Rebuilt from Blueprint defaults on each query; never mutate the shared effect CDO.
	mutable FGameplayTagContainer CooldownTags;

	UFUNCTION()
	void HandleActionPhaseFinished();	// Montage blend-out/completion or fallback timer: runs OnActionPhaseFinished once.
	UFUNCTION()
	void OnActionMontageInterrupted();	// Montage was interrupted (for example, by another montage): ends as Canceled.
	UFUNCTION()
	void OnActionMontageCancelled();	// Montage task could not start playback: ends as Failed.
	UFUNCTION()
	void OnActionSafetyNet();			// Phase outlived its expected length: ends as Failed.

	// Hit window begin/end from the anim notify state; accepted only for this phase's montage.
	UFUNCTION()
	void OnHitWindowEvent(FGameplayEventData Payload);
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActionPhaseMontage;
	bool bActionPhaseRunning = false;

	FGameplayTagContainer DirectTags;
	UPROPERTY()
	FGameplayEventData ActivationEventData;
	TOptional<EProjectRAbilityEndReason> RequestedEndReason;
	FString EndDetail;
};
