#pragma once

#include "CoreMinimal.h"
#include "Tasks/StateTreeAITask.h"
#include "ProjectRStateTreeTask_ActivateAttack.generated.h"

class AAIController;
class UAbilitySystemComponent;
struct FProjectRAttackWaitState;

USTRUCT()
struct FProjectRStateTreeActivateAttackInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category=Context)
	TObjectPtr<AAIController> AIController = nullptr;

	UPROPERTY(EditAnywhere, Category=Parameter, meta=(ClampMin="0.01"))
	float SafetyTimeout = 5.f;

	UPROPERTY(Transient)
	TWeakObjectPtr<UAbilitySystemComponent> ASC;

	TSharedPtr<FProjectRAttackWaitState> WaitState;
	FDelegateHandle ActivatedHandle;
	FDelegateHandle EndedHandle;
	float Elapsed = 0.f;

	EStateTreeRunStatus StartAttack();
	EStateTreeRunStatus UpdateAttack(float DeltaTime);
	void Cleanup();
};

USTRUCT(meta=(DisplayName="Activate Attack", Category="ProjectR|AI"))
struct PROJECTR_API FProjectRStateTreeTask_ActivateAttack : public FStateTreeAIActionTaskBase
{
	GENERATED_BODY()
	using FInstanceDataType = FProjectRStateTreeActivateAttackInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};
