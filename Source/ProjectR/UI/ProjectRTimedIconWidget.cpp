#include "UI/ProjectRTimedIconWidget.h"
#include "AbilitySystemComponent.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"

void UProjectRTimedIconWidget::NativePreConstruct()
{
	Super::NativePreConstruct();
	if (LabelText) { LabelText->SetText(Label); }
}

void UProjectRTimedIconWidget::SetAbilitySystem(UAbilitySystemComponent* InAbilitySystem)
{
	BoundAbilitySystem = InAbilitySystem;
	Refresh();
}

bool UProjectRTimedIconWidget::ReadRemainingTime(float& OutRemaining, float& OutDuration) const
{
	OutRemaining = 0.f;
	OutDuration = 0.f;
	const UAbilitySystemComponent* AbilitySystem = BoundAbilitySystem.Get();
	if (!AbilitySystem || !EffectTag.IsValid()) { return false; }
	// Owning tags include the tags that cooldowns add per spec.
	const FGameplayEffectQuery Query = FGameplayEffectQuery::MakeQuery_MatchAnyOwningTags(FGameplayTagContainer(EffectTag));
	for (const TPair<float, float>& Time : AbilitySystem->GetActiveEffectsTimeRemainingAndDuration(Query))
	{
		if (Time.Key > OutRemaining)
		{
			OutRemaining = Time.Key;
			OutDuration = Time.Value;
		}
	}
	// Rounding in world time must not show one second more than the duration.
	OutRemaining = FMath::Min(OutRemaining, OutDuration);
	return OutRemaining > 0.f;
}

void UProjectRTimedIconWidget::Refresh()
{
	float Remaining;
	float Duration;
	const bool bActive = ReadRemainingTime(Remaining, Duration);
	const int32 Seconds = FMath::CeilToInt(Remaining);
	if (TimeText && Seconds != DisplayedSeconds)
	{
		TimeText->SetText(bActive ? FText::AsNumber(Seconds) : FText::GetEmpty());
		DisplayedSeconds = Seconds;
	}
	if (TimeBar) { TimeBar->SetPercent(bActive ? Remaining / Duration : 0.f); }
	// Icons never take the mouse, because clicks are gameplay input.
	SetVisibility(bActive || !bHideWhenInactive ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}
