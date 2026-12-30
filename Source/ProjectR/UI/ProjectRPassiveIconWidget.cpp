#include "UI/ProjectRPassiveIconWidget.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "AbilitySystemComponent.h"

void UProjectRPassiveIconWidget::SetAbilitySystem(UAbilitySystemComponent* InAbilitySystem)
{
	BoundAbilitySystem = InAbilitySystem;
	Refresh();
}

bool UProjectRPassiveIconWidget::IsPassiveActive() const
{
	const UAbilitySystemComponent* AbilitySystem = BoundAbilitySystem.Get();
	const UProjectRAttributeSet* Attributes = AbilitySystem ? AbilitySystem->GetSet<UProjectRAttributeSet>() : nullptr;
	if (!Attributes) { return false; }
	// Without a health condition the passive always applies (Knight).
	return Attributes->GetCastSuperArmorHealthRatio() <= 0.f || Attributes->IsCastSuperArmorHealthMet();
}

void UProjectRPassiveIconWidget::Refresh()
{
	SetRenderOpacity(IsPassiveActive() ? 1.f : InactiveOpacity);
	SetVisibility(ESlateVisibility::HitTestInvisible);
}
