#pragma once

#include "CoreMinimal.h"
#include "AI/ProjectREnemyAIController.h"
#include "AbilitySystem/ProjectRGameplayAbility.h"
#include "Enemy/ProjectREnemy.h"
#include "Combat/ProjectRHitFeedback.h"
#include "Engine/HitResult.h"
#include "ProjectRTestEnemy.generated.h"

// Native fixtures avoid enemy Blueprints and StateTree assets in automation.
UCLASS(NotPlaceable, NotBlueprintable, Transient)
class AProjectRTestEnemy : public AProjectREnemy
{
	GENERATED_BODY()
public:
#if WITH_DEV_AUTOMATION_TESTS
	void SetTestEnemyData(UProjectREnemyData* Data);
	int32 HitMontageCount = 0;
	int32 HitFeedbackCount = 0;
	FProjectRHitFeedbackRow LastHitFeedback;
	FHitResult LastHit;
	TWeakObjectPtr<const AActor> LastHitFeedbackAttacker;
	virtual void ReceiveHitFeedback(const FProjectRHitFeedbackRow& Feedback, const AActor* Attacker, const FHitResult& Hit) override;
	virtual float PlayAnimMontage(UAnimMontage* AnimMontage, float InPlayRate = 1.f, FName StartSectionName = NAME_None) override;
#endif
};

UCLASS(NotPlaceable, NotBlueprintable, Transient)
class AProjectRTestEnemyAIController : public AProjectREnemyAIController
{
	GENERATED_BODY()
public:
#if WITH_DEV_AUTOMATION_TESTS
	int32 StopCount = 0;
protected:
	virtual void StopEnemyLogic(const FString& Reason) override;
#endif
};

UCLASS(NotBlueprintable, Transient)
class UProjectRTestEnemyAttack : public UProjectRGameplayAbility
{
	GENERATED_BODY()
public:
#if WITH_DEV_AUTOMATION_TESTS
	bool bEndImmediately = false;
	int32 ActivationCount = 0;
	void FinishAttack();
protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
#endif
};
