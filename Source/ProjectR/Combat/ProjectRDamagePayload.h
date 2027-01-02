#pragma once

#include "CoreMinimal.h"
#include "Combat/ProjectRHitFeedback.h"
#include "GameplayEffectTypes.h"
#include "ProjectRDamagePayload.generated.h"

class UAbilitySystemComponent;
struct FHitResult;

namespace ProjectRDamage
{
	bool IsHostile(const AActor* Source, const AActor* Target);
	bool IsDead(AActor* Target);
}

// Shared by all hits of one cast, even after the ability instance is reused.
struct FProjectRSkillHitState
{
	FGameplayTag CooldownTag;
	bool bConsumed = false;

	void OnDamage(UAbilitySystemComponent& Source);
};

USTRUCT()
struct PROJECTR_API FProjectRDamagePayload
{
	GENERATED_BODY()

	// A delayed hit must not keep its caster alive.
	UPROPERTY()
	TWeakObjectPtr<UAbilitySystemComponent> SourceASC;

	UPROPERTY()
	FGameplayEffectSpecHandle DamageSpec;

	UPROPERTY()
	TArray<FGameplayEffectSpecHandle> OnHitSpecs;

	// Store the payload as a UPROPERTY so this row copy retains its sound and Niagara assets.
	UPROPERTY()
	FProjectRHitFeedbackRow Feedback;

	TSharedPtr<FProjectRSkillHitState> SkillHitState;
	FName FeedbackGrade;
	bool bHasFeedback = false;

	TArray<AActor*> ApplyToRadius(UWorld& World, const FVector& Center, float Radius, bool bPlayHitStop) const;
	TArray<AActor*> ApplyDamage(TConstArrayView<FHitResult> Hits, TArray<FHitResult>& OutFeedbackHits) const;
	void ApplyOnHitEffects(TConstArrayView<AActor*> Targets) const;
	void PlayTargetFeedback(TConstArrayView<FHitResult> Hits, bool bPlayHitStop) const;

private:
	friend class UProjectRGameplayAbility;

	// Immediate hits build the spec lazily and stop the attacker between target feedback and sound.
	TArray<AActor*> ApplyDamageWithSpec(TConstArrayView<FHitResult> Hits, TArray<FHitResult>& OutFeedbackHits,
		TFunctionRef<FGameplayEffectSpecHandle()> GetSpec) const;
	void PlayFeedback(TConstArrayView<FHitResult> Hits, bool bPlayHitStop, TFunctionRef<void(float)> OnTargetsPlayed) const;
};
