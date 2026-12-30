#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ProjectRHealthBarWidget.generated.h"

class UAbilitySystemComponent;
class UProgressBar;
class UProjectRTimedIconWidget;
class UTextBlock;
struct FOnAttributeChangeData;

UCLASS(Abstract)
class PROJECTR_API UProjectRHealthBarWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetAbilitySystem(UAbilitySystemComponent* InAbilitySystem);
	float GetHealthPercent() const;

protected:
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UProgressBar> HealthBar;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> HealthText;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UProjectRTimedIconWidget> WeakenIcon;

	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual void RefreshHealth();

private:
	// Screen-space components destruct their widget while hidden; keep bindings until rebinding.
	TWeakObjectPtr<UAbilitySystemComponent> BoundAbilitySystem;
	FDelegateHandle HealthChangedHandle;
	FDelegateHandle MaxHealthChangedHandle;
	float HealthPercent = 0.f;

	void HandleAttributeChanged(const FOnAttributeChangeData& ChangeData);
};
