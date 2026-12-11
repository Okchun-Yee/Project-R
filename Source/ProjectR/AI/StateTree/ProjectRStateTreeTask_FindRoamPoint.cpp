#include "AI/StateTree/ProjectRStateTreeTask_FindRoamPoint.h"
#include "AI/ProjectREnemyAIController.h"
#include "StateTreeExecutionContext.h"

EStateTreeRunStatus FProjectRStateTreeTask_FindRoamPoint::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Instance = Context.GetInstanceData(*this);
	Instance.RoamPoint = FVector::ZeroVector;
	AProjectREnemyAIController* Controller = Cast<AProjectREnemyAIController>(Instance.AIController);
	// Stay running on success so child states can bind RoamPoint; a child's completion ends the roam step.
	return Controller && Controller->FindRoamPoint(Instance.RoamPoint) ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Failed;
}
