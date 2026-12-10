#include "Enemy/ProjectREnemy.h"
#include "Enemy/ProjectREnemyData.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"

AProjectREnemy::AProjectREnemy()
{
	TeamId = FGenericTeamId(1);
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
}

float AProjectREnemy::GetInitialMaxHealth() const
{
	if (EnemyData)
	{
		return EnemyData->MaxHealth;
	}

	UE_LOG(LogProjectRAbility, Warning, TEXT("No enemy data on %s; using default max health"), *GetName());
	return Super::GetInitialMaxHealth();
}
