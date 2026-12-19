#pragma once

#include "CoreMinimal.h"
#include "StateTreeEvaluatorBase.h"
#include "ProjectRStateTreeEvaluator_EnemyContext.generated.h"

class AAIController;

USTRUCT()
struct FProjectRStateTreeEnemyContextInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category=Context)
	TObjectPtr<AAIController> AIController = nullptr;

	UPROPERTY(EditAnywhere, Category=Output)
	TObjectPtr<AActor> Target = nullptr;

	UPROPERTY(EditAnywhere, Category=Output)
	float TargetDistance = 0.f;

	UPROPERTY(EditAnywhere, Category=Output)
	bool bHasTarget = false;

	UPROPERTY(EditAnywhere, Category=Output)
	bool bInAttackRange = false;

	UPROPERTY(EditAnywhere, Category=Output)
	FVector HomeLocation = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category=Output)
	float AttackInterval = 0.f;

	UPROPERTY(EditAnywhere, Category=Output)
	float RoamWaitTime = 0.f;

	UPROPERTY(EditAnywhere, Category=Output)
	float RoamSpeed = 0.f;

	UPROPERTY(EditAnywhere, Category=Output)
	float ChaseSpeed = 0.f;
};

USTRUCT(meta=(DisplayName="Enemy Context", Category="ProjectR|AI"))
struct PROJECTR_API FProjectRStateTreeEvaluator_EnemyContext : public FStateTreeEvaluatorCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FProjectRStateTreeEnemyContextInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual void TreeStart(FStateTreeExecutionContext& Context) const override;
	virtual void Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
};
