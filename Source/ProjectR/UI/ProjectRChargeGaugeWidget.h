#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ProjectRChargeGaugeWidget.generated.h"

class UAbilitySystemComponent;
class UProgressBar;
class UProjectRAbility_SkillCharged;

UCLASS(Abstract)
class PROJECTR_API UProjectRChargeGaugeWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	void SetAbilitySystem(UAbilitySystemComponent* InAbilitySystem);
	void Refresh();

protected:
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UProgressBar> ChargeBar;

	UFUNCTION(BlueprintImplementableEvent)
	void OnStageChanged(int32 Stage);

private:
	UPROPERTY(Transient)
	TWeakObjectPtr<UAbilitySystemComponent> AbilitySystem;
	UPROPERTY(Transient)
	TWeakObjectPtr<UProjectRAbility_SkillCharged> DisplayedSkill;
	int32 DisplayedStage = INDEX_NONE;
};
