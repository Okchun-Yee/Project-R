#include "AI/StateTree/ProjectRStateTreeTask_ActivateAttack.h"
#include "AI/ProjectREnemyAIController.h"
#include "Abilities/GameplayAbility.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "GameFramework/Pawn.h"
#include "StateTreeExecutionContext.h"

struct FProjectRAttackWaitState
{
	TSet<TWeakObjectPtr<UGameplayAbility>> ActiveAbilities;
	bool bCollecting = true;
};

void FProjectRStateTreeActivateAttackInstanceData::Cleanup()
{
	if (UAbilitySystemComponent* Component = ASC.Get())
	{
		Component->AbilityActivatedCallbacks.Remove(ActivatedHandle);
		Component->OnAbilityEnded.Remove(EndedHandle);
	}
	ActivatedHandle.Reset();
	EndedHandle.Reset();
	ASC.Reset();
	WaitState.Reset();
}

EStateTreeRunStatus FProjectRStateTreeActivateAttackInstanceData::StartAttack()
{
	FProjectRStateTreeActivateAttackInstanceData& Instance = *this;
	Instance.Cleanup();
	Instance.Elapsed = 0.f;
	AProjectREnemyAIController* Controller = Cast<AProjectREnemyAIController>(Instance.AIController);
	UAbilitySystemComponent* Component = Controller ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Controller->GetPawn()) : nullptr;
	if (!Component) { return EStateTreeRunStatus::Failed; }
	Instance.ASC = Component;
	Instance.WaitState = MakeShared<FProjectRAttackWaitState>();
	const TSharedPtr<FProjectRAttackWaitState> Wait = Instance.WaitState;
	// Bind before dispatch: an arbitrary attack can end synchronously during activation.
	// Shared state stays stable even if StateTree relocates its instance data.
	Instance.ActivatedHandle = Component->AbilityActivatedCallbacks.AddLambda([Wait](UGameplayAbility* Ability)
	{
		if (Wait->bCollecting) { Wait->ActiveAbilities.Add(Ability); }
	});
	Instance.EndedHandle = Component->OnAbilityEnded.AddLambda([Wait](const FAbilityEndedData& Data)
	{
		Wait->ActiveAbilities.Remove(Data.AbilityThatEnded);
	});
	const bool bActivated = Controller->TryActivateAttack();
	Wait->bCollecting = false;
	if (!bActivated)
	{
		Instance.Cleanup();
		return EStateTreeRunStatus::Failed;
	}
	if (Wait->ActiveAbilities.IsEmpty())
	{
		Instance.Cleanup();
		return EStateTreeRunStatus::Succeeded;
	}
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FProjectRStateTreeActivateAttackInstanceData::UpdateAttack(float DeltaTime)
{
	FProjectRStateTreeActivateAttackInstanceData& Instance = *this;
	if (!Instance.ASC.IsValid() || !Instance.WaitState)
	{
		Instance.Cleanup();
		return EStateTreeRunStatus::Failed;
	}
	if (Instance.WaitState->ActiveAbilities.IsEmpty())
	{
		Instance.Cleanup();
		return EStateTreeRunStatus::Succeeded;
	}
	Instance.Elapsed += DeltaTime;
	if (Instance.Elapsed >= FMath::Max(0.01f, Instance.SafetyTimeout))
	{
		Instance.Cleanup();
		return EStateTreeRunStatus::Failed;
	}
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FProjectRStateTreeTask_ActivateAttack::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	return Context.GetInstanceData(*this).StartAttack();
}

EStateTreeRunStatus FProjectRStateTreeTask_ActivateAttack::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	return Context.GetInstanceData(*this).UpdateAttack(DeltaTime);
}

void FProjectRStateTreeTask_ActivateAttack::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	Context.GetInstanceData(*this).Cleanup();
}
