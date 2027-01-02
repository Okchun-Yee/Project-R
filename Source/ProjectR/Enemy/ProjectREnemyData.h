#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "ProjectREnemyData.generated.h"

class UAnimMontage;
class UStateTree;

UCLASS()
class PROJECTR_API UProjectREnemyData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// Common idle, roam and combat tree; null disables AI logic.
	UPROPERTY(EditDefaultsOnly, Category="AI")
	TObjectPtr<UStateTree> StateTree;

	// Optional linked subtree override for AI.State.Combat.
	UPROPERTY(EditDefaultsOnly, Category="AI")
	TObjectPtr<UStateTree> CombatStateTree;

	// Acquisition distance in cm; zero disables detection.
	UPROPERTY(EditDefaultsOnly, Category="AI", meta=(ClampMin="0"))
	float DetectionRadius = 0.f;

	// Loss distance in cm; clamped to at least DetectionRadius at runtime.
	UPROPERTY(EditDefaultsOnly, Category="AI", meta=(ClampMin="0"))
	float LoseRadius = 0.f;

	// Seconds to pursue an attacker regardless of distance. Zero disables pursuit on hit.
	UPROPERTY(EditDefaultsOnly, Category="AI", meta=(ClampMin="0"))
	float HitChaseDuration = 5.f;

	// Distance in cm; zero disables attacks. Must not exceed the attack ability's range.
	UPROPERTY(EditDefaultsOnly, Category="AI", meta=(ClampMin="0"))
	float AttackRange = 0.f;

	// Seconds to wait after an attack ends.
	UPROPERTY(EditDefaultsOnly, Category="AI", meta=(ClampMin="0"))
	float AttackInterval = 0.f;

	// Reachable roam radius around home in cm; zero disables roaming.
	UPROPERTY(EditDefaultsOnly, Category="AI", meta=(ClampMin="0"))
	float RoamRadius = 0.f;

	// Minimum 2D roam distance from the current location in cm; zero accepts any point.
	UPROPERTY(EditDefaultsOnly, Category="AI", meta=(ClampMin="0"))
	float MinRoamDistance = 0.f;

	// Seconds to wait between roam moves.
	UPROPERTY(EditDefaultsOnly, Category="AI", meta=(ClampMin="0"))
	float RoamWaitTime = 0.f;

	// Max walk speed while roaming; zero uses the Blueprint default.
	UPROPERTY(EditDefaultsOnly, Category="AI", meta=(ClampMin="0"))
	float RoamSpeed = 0.f;

	// Max walk speed while chasing or attacking; zero uses the Blueprint default.
	UPROPERTY(EditDefaultsOnly, Category="AI", meta=(ClampMin="0"))
	float ChaseSpeed = 0.f;

	UPROPERTY(EditDefaultsOnly, Category="Attributes", meta=(ClampMin="1"))
	float MaxHealth = 100.f;

	UPROPERTY(EditDefaultsOnly, Category="Feedback")
	TObjectPtr<UAnimMontage> HitReactMontage;

	UPROPERTY(EditDefaultsOnly, Category="Feedback")
	TObjectPtr<UAnimMontage> DeathMontage;

	// Seconds after death until destruction; zero keeps the corpse.
	UPROPERTY(EditDefaultsOnly, Category="Feedback", meta=(ClampMin="0"))
	float CorpseLifeSpan = 5.f;
};
