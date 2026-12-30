#pragma once

#include "CoreMinimal.h"
#include "ProjectRCharacterBase.h"
#include "ProjectREnemy.generated.h"

class UProjectREnemyData;
class UWidgetComponent;
struct FGameplayTag;

UCLASS()
class PROJECTR_API AProjectREnemy : public AProjectRCharacterBase
{
	GENERATED_BODY()

public:
	AProjectREnemy();
	const UProjectREnemyData* GetEnemyData() const { return EnemyData; }
	UWidgetComponent* GetHealthBarComponent() const { return HealthBarComponent.Get(); }

protected:
	UPROPERTY(VisibleAnywhere, Category="UI")
	TObjectPtr<UWidgetComponent> HealthBarComponent;

	UPROPERTY(EditDefaultsOnly, Category="Enemy")
	TObjectPtr<UProjectREnemyData> EnemyData;

	virtual void BeginPlay() override;
	virtual float GetInitialMaxHealth() const override;
	virtual void HandleDamaged(float Damage, bool bExtraDamage) override;
	virtual void HandleDeath() override;

private:
	void HandleWeakenChanged(FGameplayTag Tag, int32 NewCount);
};
