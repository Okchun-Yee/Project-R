#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/UserWidgetPool.h"
#include "ProjectRHUDWidget.generated.h"

class UAbilitySystemComponent;
class UProjectRHealthBarWidget;
class UProjectRChargeGaugeWidget;
class UCanvasPanel;
class UProjectRDamageNumberWidget;
class UProjectRPassiveIconWidget;
class UProjectRTimedIconWidget;

UCLASS(Abstract)
class PROJECTR_API UProjectRHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UProjectRHUDWidget(const FObjectInitializer& ObjectInitializer);
	void SetPlayerAbilitySystem(UAbilitySystemComponent* InAbilitySystem);
	void ShowDamageNumber(const AActor* DamagedActor, const FVector& WorldLocation, float Damage, bool bPlayerDamaged, bool bExtraDamage);
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

protected:
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UProjectRHealthBarWidget> PlayerHealthBar;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UProjectRChargeGaugeWidget> ChargeGauge;

	UPROPERTY(EditDefaultsOnly, Category="UI")
	FVector2D ChargeGaugeOffset = FVector2D(48.f, 0.f);

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UProjectRPassiveIconWidget> PassiveIcon;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UCanvasPanel> DamageNumberLayer;

	UPROPERTY(EditDefaultsOnly, Category="UI")
	TSubclassOf<UProjectRDamageNumberWidget> DamageNumberClass;

	UPROPERTY(EditDefaultsOnly, Category="UI", meta=(ClampMin="0"))
	float StackWindow = 0.15f;

	UPROPERTY(EditDefaultsOnly, Category="UI")
	FVector2D StackOffset = FVector2D(0.f, -24.f);

	UPROPERTY(EditDefaultsOnly, Category="UI", meta=(ClampMin="0"))
	float ExtraStackOverlap = 2.f;

	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	UPROPERTY(Transient)
	FUserWidgetPool DamageNumberPool;

	// Every timed icon placed in this widget, so icons can be added without code changes.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UProjectRTimedIconWidget>> TimedIcons;

	bool bWarnedMissingDamageNumberSetup = false;
	void FindTimedIcons();
	void PositionDamageNumber(UProjectRDamageNumberWidget& NumberWidget);
};
