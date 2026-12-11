#pragma once

#include "CoreMinimal.h"
#include "ProjectRCharacterBase.h"
#include "ProjectREnemy.generated.h"

class UProjectREnemyData;

UCLASS()
class PROJECTR_API AProjectREnemy : public AProjectRCharacterBase
{
	GENERATED_BODY()

public:
	AProjectREnemy();
	const UProjectREnemyData* GetEnemyData() const { return EnemyData; }

protected:
	UPROPERTY(EditDefaultsOnly, Category="Enemy")
	TObjectPtr<UProjectREnemyData> EnemyData;

	virtual float GetInitialMaxHealth() const override;
	virtual void HandleDamaged(float Damage) override;
	virtual void HandleDeath() override;
};
