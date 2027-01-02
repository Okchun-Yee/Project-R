#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "GameplayTagContainer.h"
#include "Templates/Function.h"
#include "ProjectREnemyAIController.generated.h"

class UAbilitySystemComponent;
class UProjectREnemyData;
class UStateTreeAIComponent;
struct FGameplayEffectSpec;
struct FActiveGameplayEffectHandle;

DECLARE_LOG_CATEGORY_EXTERN(LogProjectRAI, Log, All);

namespace ProjectREnemyRoam
{
inline constexpr int32 MaxSampleAttempts = 8;

// Selects a point without navigation dependencies; failure leaves Out unchanged.
PROJECTR_API bool SelectPoint(const FVector& CurrentLocation, float MinDistance,
	TFunctionRef<bool(FVector&)> SampleCandidate, FVector& Out);
}

UCLASS()
class PROJECTR_API AProjectREnemyAIController : public AAIController
{
	GENERATED_BODY()
public:
	AProjectREnemyAIController();
#if WITH_DEV_AUTOMATION_TESTS
	bool IsPausedForHitStun() const { return bPausedForHitStun; }
#endif
	void UpdateTarget();
	bool FindRoamPoint(FVector& Out) const;
	bool TryActivateAttack();
	void ApplyMoveSpeed(float RequestedSpeed);

	AActor* GetTarget() const { return Target.Get(); }
	float GetTargetDistance() const { return TargetDistance; }
	bool HasTarget() const { return Target.IsValid(); }
	bool IsInAttackRange() const { return bInAttackRange; }
	const FVector& GetHomeLocation() const { return HomeLocation; }
	float GetDefaultMoveSpeed() const { return DefaultMoveSpeed; }
	const UProjectREnemyData* GetEnemyData() const;

protected:
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void StopEnemyLogic(const FString& Reason);

private:
	void OnDeadTagChanged(FGameplayTag Tag, int32 NewCount);
	void OnHitStunTagChanged(FGameplayTag Tag, int32 NewCount);
	void UnregisterPawnTags();
	void OnEffectApplied(UAbilitySystemComponent* Source, const FGameplayEffectSpec& Spec, FActiveGameplayEffectHandle Handle);
	void ResetHitChase();
	bool IsUsableTarget(AActor* Candidate) const;

	UPROPERTY(VisibleAnywhere, Category="AI")
	TObjectPtr<UStateTreeAIComponent> StateTreeComponent;

	UPROPERTY(Transient)
	TWeakObjectPtr<AActor> Target;

	UPROPERTY(Transient)
	TWeakObjectPtr<AActor> HitAttacker;

	double ChaseEndTime = 0.0;
	FDelegateHandle EffectAppliedHandle;

	UPROPERTY(Transient)
	TWeakObjectPtr<UAbilitySystemComponent> RegisteredASC;

	FDelegateHandle DeadTagHandle;
	FDelegateHandle HitStunTagHandle;
	FAIRequestID PausedMoveRequest = FAIRequestID::InvalidRequest;
	bool bPausedForHitStun = false;
	FVector HomeLocation = FVector::ZeroVector;
	float TargetDistance = 0.f;
	float DefaultMoveSpeed = 0.f;
	bool bInAttackRange = false;
	bool bStoppedForDeath = false;
};
