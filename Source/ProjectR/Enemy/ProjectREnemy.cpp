#include "Enemy/ProjectREnemy.h"
#include "AI/ProjectREnemyAIController.h"
#include "Enemy/ProjectREnemyData.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "ProjectR.h"
#include "ProjectRGameplayTags.h"
#include "UI/ProjectRHealthBarWidget.h"

AProjectREnemy::AProjectREnemy()
{
	TeamId = FGenericTeamId(1);
	AIControllerClass = AProjectREnemyAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	HealthBarComponent = CreateDefaultSubobject<UWidgetComponent>(TEXT("HealthBarComponent"));
	HealthBarComponent->SetupAttachment(GetRootComponent());
	HealthBarComponent->SetWidgetSpace(EWidgetSpace::Screen);
	HealthBarComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HealthBarComponent->SetGenerateOverlapEvents(false);
	HealthBarComponent->SetVisibility(false);
	HealthBarComponent->SetRelativeLocation(FVector(0.f, 0.f, 120.f));
	HealthBarComponent->SetDrawSize(FVector2D(120.f, 12.f));
}

void AProjectREnemy::BeginPlay()
{
	Super::BeginPlay();
	GetAbilitySystemComponent()->RegisterGameplayTagEvent(ProjectRGameplayTags::Status_Weaken, EGameplayTagEventType::NewOrRemoved)
		.AddUObject(this, &AProjectREnemy::HandleWeakenChanged);
	if (UProjectRHealthBarWidget* BarWidget = Cast<UProjectRHealthBarWidget>(HealthBarComponent->GetUserWidgetObject()))
	{
		BarWidget->SetAbilitySystem(GetAbilitySystemComponent());
	}
	else
	{
		UE_LOG(LogProjectR, Verbose, TEXT("No health bar widget on %s"), *GetName());
	}
}

void AProjectREnemy::HandleWeakenChanged(FGameplayTag Tag, int32 NewCount)
{
	if (NewCount > 0 && !IsDead()) { HealthBarComponent->SetVisibility(true); }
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

void AProjectREnemy::HandleDamaged(float Damage, bool bExtraDamage)
{
	if (IsDead()) { return; }
	HealthBarComponent->SetVisibility(true);
	if (bExtraDamage) { return; }
	if (HasHitReactAbility())
	{
		Super::HandleDamaged(Damage, bExtraDamage);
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
	HealthBarComponent->SetVisibility(false);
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
