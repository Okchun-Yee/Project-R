#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ProjectRPassiveIconWidget.generated.h"

class UAbilitySystemComponent;

// Bright while the character passive applies, dim otherwise. The HUD widget calls Refresh.
UCLASS(Abstract)
class PROJECTR_API UProjectRPassiveIconWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetAbilitySystem(UAbilitySystemComponent* InAbilitySystem);
	void Refresh();

protected:
	UPROPERTY(EditDefaultsOnly, Category="UI", meta=(ClampMin="0", ClampMax="1"))
	float InactiveOpacity = 0.35f;

private:
	TWeakObjectPtr<UAbilitySystemComponent> BoundAbilitySystem;

	bool IsPassiveActive() const;
};
