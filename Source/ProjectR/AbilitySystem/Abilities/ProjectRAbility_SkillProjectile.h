#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/ProjectRAbility_SkillCharged.h"
#include "ProjectRAbility_SkillProjectile.generated.h"

class AProjectRProjectile;

UCLASS()
class PROJECTR_API UProjectRAbility_SkillProjectile : public UProjectRAbility_SkillCharged
{
	GENERATED_BODY()
public:
	UProjectRAbility_SkillProjectile();

protected:
	virtual FProjectRAimShape GetAimShape() const override;
	virtual bool DoesRangeScaleTrail() const override { return false; }
	virtual void OnCastConfirmed() override;
	virtual void OnHitWindowBegin() override;

	UPROPERTY(EditDefaultsOnly, Category="Projectile")
	TSubclassOf<AProjectRProjectile> ProjectileClass;
	UPROPERTY(EditDefaultsOnly, Category="Projectile", meta=(ClampMin="0.01"))
	float ProjectileSpeed = 1600.f;
	UPROPERTY(EditDefaultsOnly, Category="Projectile", meta=(ClampMin="0.01"))
	float ProjectileRadius = 20.f;
	UPROPERTY(EditDefaultsOnly, Category="Projectile")
	TArray<float> StageDamageRates;
	UPROPERTY(EditDefaultsOnly, Category="Projectile")
	TArray<float> StageExplosionRadii;

private:
	bool bLaunchPending = false;
};
