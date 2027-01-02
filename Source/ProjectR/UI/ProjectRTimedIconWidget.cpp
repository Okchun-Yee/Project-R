#include "UI/ProjectRTimedIconWidget.h"
#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"

void UProjectRTimedIconWidget::NativePreConstruct()
{
	Super::NativePreConstruct();
	if (LabelText) { LabelText->SetText(Label); }
}

void UProjectRTimedIconWidget::SetAbilitySystem(UAbilitySystemComponent* InAbilitySystem)
{
	if (BoundAbilitySystem.Get() != InAbilitySystem) { PreviousHandle = FActiveGameplayEffectHandle(); }
	BoundAbilitySystem = InAbilitySystem;
	Refresh();
}

bool UProjectRTimedIconWidget::ReadRemainingTime(float Now, float& OutRemaining, float& OutDuration, FActiveGameplayEffectHandle& OutHandle) const
{
	OutRemaining = 0.f;
	OutDuration = 0.f;
	const UAbilitySystemComponent* AbilitySystem = BoundAbilitySystem.Get();
	if (!AbilitySystem || !EffectTag.IsValid()) { return false; }
	// Owning tags include the tags that cooldowns add per spec.
	const FGameplayEffectQuery Query = FGameplayEffectQuery::MakeQuery_MatchAnyOwningTags(FGameplayTagContainer(EffectTag));
	for (const auto Handle : AbilitySystem->GetActiveEffects(Query))
	{
		const FActiveGameplayEffect* Effect = AbilitySystem->GetActiveGameplayEffect(Handle);
		if (Effect && Effect->GetTimeRemaining(Now) > OutRemaining)
		{
			OutHandle = Handle;
			OutRemaining = Effect->GetTimeRemaining(Now);
			OutDuration = Effect->GetDuration();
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
	const UWorld* World = BoundAbilitySystem.IsValid() ? BoundAbilitySystem->GetWorld() : nullptr;
	const float Now = World ? World->GetTimeSeconds() : 0.f;
	FActiveGameplayEffectHandle Handle;
	const bool bActive = ReadRemainingTime(Now, Remaining, Duration, Handle);
	// Comparing deadlines discounts game time even when refreshes are far apart.
	const float EndTime = Now + Remaining;
	const bool bReduced = World && PreviousHandle.IsValid() && (!bActive || Handle == PreviousHandle)
		&& PreviousEndTime - EndTime > 0.25f;
	PreviousHandle = Handle;
	PreviousEndTime = EndTime;
	const int32 Seconds = FMath::CeilToInt(Remaining);
	if (TimeText && Seconds != DisplayedSeconds)
	{
		TimeText->SetText(bActive ? FText::AsNumber(Seconds) : FText::GetEmpty());
		DisplayedSeconds = Seconds;
	}
	if (TimeBar) { TimeBar->SetPercent(bActive ? Remaining / Duration : 0.f); }
	// Icons never take the mouse, because clicks are gameplay input.
	SetVisibility(bActive || !bHideWhenInactive ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (bReduced) { OnTimeReduced(); }
}
