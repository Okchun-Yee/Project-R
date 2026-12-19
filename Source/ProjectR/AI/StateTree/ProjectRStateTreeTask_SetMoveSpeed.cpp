#include "AI/StateTree/ProjectRStateTreeTask_SetMoveSpeed.h"
#include "AI/ProjectREnemyAIController.h"
#include "StateTreeExecutionContext.h"

EStateTreeRunStatus FProjectRStateTreeTask_SetMoveSpeed::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Instance = Context.GetInstanceData(*this);
	AProjectREnemyAIController* Controller = Cast<AProjectREnemyAIController>(Instance.AIController);
	if (!Controller) { return EStateTreeRunStatus::Failed; }
	Controller->ApplyMoveSpeed(Instance.Speed);
	// Stay running so applying a speed does not complete the state before its other tasks run.
	return EStateTreeRunStatus::Running;
}
