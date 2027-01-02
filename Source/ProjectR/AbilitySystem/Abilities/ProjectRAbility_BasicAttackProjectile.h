#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/ProjectRAbility_BasicAttack.h"
#include "ProjectRAbility_BasicAttackProjectile.generated.h"

class AProjectRProjectile;

UCLASS()
class PROJECTR_API UProjectRAbility_BasicAttackProjectile : public UProjectRAbility_BasicAttack
{
	GENERATED_BODY()
public:
	UProjectRAbility_BasicAttackProjectile();

protected:
	virtual void ResetRuntimeState() override;
	virtual void OnHitWindowBegin() override;

	UPROPERTY(EditDefaultsOnly, Category="Projectile")
	TSubclassOf<AProjectRProjectile> ProjectileClass;

	UPROPERTY(EditDefaultsOnly, Category="Projectile", meta=(ClampMin="0.01"))
	float ProjectileSpeed = 2000.f;

	UPROPERTY(EditDefaultsOnly, Category="Projectile", meta=(ClampMin="0.01"))
	float ProjectileRange = 800.f;

	UPROPERTY(EditDefaultsOnly, Category="Projectile", meta=(ClampMin="0.01"))
	float ProjectileRadius = 20.f;

private:
	bool bFired = false;
};
