#include "Tests/Support/ProjectRTestEnemy.h"
#include "Enemy/ProjectREnemyData.h"

#if WITH_DEV_AUTOMATION_TESTS
void AProjectRTestEnemy::SetTestEnemyData(UProjectREnemyData* Data)
{
	EnemyData = Data;
}

void AProjectRTestEnemyAIController::StopEnemyLogic(const FString& Reason)
{
	++StopCount;
	Super::StopEnemyLogic(Reason);
}

void UProjectRTestEnemyAttack::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	++ActivationCount;
	if (bEndImmediately) { FinishAttack(); }
}

void UProjectRTestEnemyAttack::FinishAttack()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, false, false);
}
#endif
