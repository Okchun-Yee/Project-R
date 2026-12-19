#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/UserWidgetPool.h"
#include "ProjectRHUDWidget.generated.h"

class UAbilitySystemComponent;
class UProjectRHealthBarWidget;
class UCanvasPanel;
class UProjectRDamageNumberWidget;

UCLASS(Abstract)
class PROJECTR_API UProjectRHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UProjectRHUDWidget(const FObjectInitializer& ObjectInitializer);
	void SetPlayerAbilitySystem(UAbilitySystemComponent* InAbilitySystem);
	void ShowDamageNumber(const FVector& WorldLocation, float Damage, bool bPlayerDamaged);
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

protected:
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UProjectRHealthBarWidget> PlayerHealthBar;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UCanvasPanel> DamageNumberLayer;

	UPROPERTY(EditDefaultsOnly, Category="UI")
	TSubclassOf<UProjectRDamageNumberWidget> DamageNumberClass;

	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	UPROPERTY(Transient)
	FUserWidgetPool DamageNumberPool;

	bool bWarnedMissingDamageNumberSetup = false;
	void PositionDamageNumber(UProjectRDamageNumberWidget& NumberWidget);
};
