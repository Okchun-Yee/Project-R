#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/ProjectRAbility_BasicAttackProjectile.h"
#include "ProjectRTestProjectiles.generated.h"

UCLASS(NotBlueprintable, Transient)
class UProjectRTestProjectileAttack : public UProjectRAbility_BasicAttackProjectile
{
	GENERATED_BODY()
public:
#if WITH_DEV_AUTOMATION_TESTS
	// Timer fallback phases have no montage notifies.
	void Release() { OnHitWindowBegin(); }
#endif
};
