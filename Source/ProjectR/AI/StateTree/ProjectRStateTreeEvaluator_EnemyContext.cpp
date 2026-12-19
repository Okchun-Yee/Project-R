#include "AI/StateTree/ProjectRStateTreeEvaluator_EnemyContext.h"
#include "AI/ProjectREnemyAIController.h"
#include "Enemy/ProjectREnemyData.h"
#include "StateTreeExecutionContext.h"

void FProjectRStateTreeEvaluator_EnemyContext::TreeStart(FStateTreeExecutionContext& Context) const
{
	Tick(Context, 0.f);
}

void FProjectRStateTreeEvaluator_EnemyContext::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	FInstanceDataType& Instance = Context.GetInstanceData(*this);
	AProjectREnemyAIController* Controller = Cast<AProjectREnemyAIController>(Instance.AIController);
	Instance.Target = nullptr;
	Instance.TargetDistance = 0.f;
	Instance.bHasTarget = false;
	Instance.bInAttackRange = false;
	Instance.HomeLocation = FVector::ZeroVector;
	Instance.AttackInterval = 0.f;
	Instance.RoamWaitTime = 0.f;
	Instance.RoamSpeed = 0.f;
	Instance.ChaseSpeed = 0.f;
	if (!Controller) { return; }
	Controller->UpdateTarget();
	Instance.Target = Controller->GetTarget();
	Instance.TargetDistance = Controller->GetTargetDistance();
	Instance.bHasTarget = Controller->HasTarget();
	Instance.bInAttackRange = Controller->IsInAttackRange();
	Instance.HomeLocation = Controller->GetHomeLocation();
	if (const UProjectREnemyData* Data = Controller->GetEnemyData())
	{
		Instance.AttackInterval = Data->AttackInterval;
		Instance.RoamWaitTime = Data->RoamWaitTime;
		Instance.RoamSpeed = Data->RoamSpeed;
		Instance.ChaseSpeed = Data->ChaseSpeed;
	}
}
