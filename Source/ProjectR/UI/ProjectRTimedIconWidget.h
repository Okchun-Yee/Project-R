#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ActiveGameplayEffectHandle.h"
#include "GameplayTagContainer.h"
#include "ProjectRTimedIconWidget.generated.h"

class UAbilitySystemComponent;
class UProgressBar;
class UTextBlock;

// Shows the remaining time of the active effect that grants EffectTag, such as a cooldown or a timed buff.
// The HUD widget calls Refresh: a collapsed widget does not tick, so it could never show itself again.
UCLASS(Abstract)
class PROJECTR_API UProjectRTimedIconWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetAbilitySystem(UAbilitySystemComponent* InAbilitySystem);
	void Refresh();

protected:
	UFUNCTION(BlueprintImplementableEvent)
	void OnTimeReduced();

	UPROPERTY(EditAnywhere, Category="UI", meta=(Categories="Cooldown,Status"))
	FGameplayTag EffectTag;

	// Set per instance, because all icons share one Widget Blueprint.
	UPROPERTY(EditAnywhere, Category="UI")
	FText Label;

	// Skill slots stay visible; dodge and buff icons appear only while time remains.
	UPROPERTY(EditAnywhere, Category="UI")
	bool bHideWhenInactive = false;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> LabelText;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> TimeText;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UProgressBar> TimeBar;

	// Also runs in the designer, so the label shows in the preview.
	virtual void NativePreConstruct() override;

private:
	TWeakObjectPtr<UAbilitySystemComponent> BoundAbilitySystem;
	// Avoids rebuilding the text every frame.
	int32 DisplayedSeconds = INDEX_NONE;

	// Returns false and zeros when no matching effect has time left.
	bool ReadRemainingTime(float Now, float& OutRemaining, float& OutDuration, FActiveGameplayEffectHandle& OutHandle) const;
	FActiveGameplayEffectHandle PreviousHandle;
	float PreviousEndTime = 0.f;
};
