#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "GameplayTagContainer.h"
#include "ProjectREnemyAIController.generated.h"

class UAbilitySystemComponent;
class UProjectREnemyData;
class UStateTreeAIComponent;

DECLARE_LOG_CATEGORY_EXTERN(LogProjectRAI, Log, All);

UCLASS()
class PROJECTR_API AProjectREnemyAIController : public AAIController
{
	GENERATED_BODY()
public:
	AProjectREnemyAIController();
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
	void UnregisterDeadTag();
	bool IsUsableTarget(AActor* Candidate) const;

	UPROPERTY(VisibleAnywhere, Category="AI")
	TObjectPtr<UStateTreeAIComponent> StateTreeComponent;

	UPROPERTY(Transient)
	TWeakObjectPtr<AActor> Target;

	UPROPERTY(Transient)
	TWeakObjectPtr<UAbilitySystemComponent> RegisteredASC;

	FDelegateHandle DeadTagHandle;
	FVector HomeLocation = FVector::ZeroVector;
	float TargetDistance = 0.f;
	float DefaultMoveSpeed = 0.f;
	bool bInAttackRange = false;
	bool bStoppedForDeath = false;
};
