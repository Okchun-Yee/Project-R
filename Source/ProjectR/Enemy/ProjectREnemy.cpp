#include "Enemy/ProjectREnemy.h"
#include "AI/ProjectREnemyAIController.h"
#include "Enemy/ProjectREnemyData.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"

AProjectREnemy::AProjectREnemy()
{
	TeamId = FGenericTeamId(1);
	AIControllerClass = AProjectREnemyAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
}

float AProjectREnemy::GetInitialMaxHealth() const
{
	if (EnemyData)
	{
		if (!EnemyData->HitReactMontage || !EnemyData->DeathMontage)
		{
			UE_LOG(LogProjectRAbility, Warning, TEXT("Missing enemy feedback montage on %s: HitReact %s, Death %s"),
				*GetName(), *GetNameSafe(EnemyData->HitReactMontage.Get()), *GetNameSafe(EnemyData->DeathMontage.Get()));
		}
		return EnemyData->MaxHealth;
	}

	UE_LOG(LogProjectRAbility, Warning, TEXT("No enemy data on %s; using default max health"), *GetName());
	return Super::GetInitialMaxHealth();
}

void AProjectREnemy::HandleDamaged(float Damage)
{
	if (IsDead()) { return; }
	if (HasHitReactAbility())
	{
		Super::HandleDamaged(Damage);
		return;
	}
	if (EnemyData && EnemyData->HitReactMontage)
	{
		PlayAnimMontage(EnemyData->HitReactMontage);
	}
}

void AProjectREnemy::HandleDeath()
{
	if (IsDead())
	{
		return;
	}
	Super::HandleDeath();
	if (!EnemyData)
	{
		return;
	}
	if (EnemyData->DeathMontage)
	{
		if (UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance())
		{
			// Clear hit react immediately so it cannot blend over the death pose.
			AnimInstance->Montage_Stop(0.f);
		}
		PlayAnimMontage(EnemyData->DeathMontage);
	}
	if (EnemyData->CorpseLifeSpan > 0.f)
	{
		SetLifeSpan(EnemyData->CorpseLifeSpan);
	}
}
