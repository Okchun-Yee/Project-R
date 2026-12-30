#include "UI/ProjectRHealthBarWidget.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "UI/ProjectRTimedIconWidget.h"

void UProjectRHealthBarWidget::SetAbilitySystem(UAbilitySystemComponent* InAbilitySystem)
{
	if (InAbilitySystem && BoundAbilitySystem.Get() == InAbilitySystem) { return; }
	if (UAbilitySystemComponent* PreviousAbilitySystem = BoundAbilitySystem.Get())
	{
		PreviousAbilitySystem->GetGameplayAttributeValueChangeDelegate(UProjectRAttributeSet::GetHealthAttribute()).Remove(HealthChangedHandle);
		PreviousAbilitySystem->GetGameplayAttributeValueChangeDelegate(UProjectRAttributeSet::GetMaxHealthAttribute()).Remove(MaxHealthChangedHandle);
	}
	BoundAbilitySystem = InAbilitySystem;
	if (WeakenIcon) { WeakenIcon->SetAbilitySystem(InAbilitySystem); }
	HealthChangedHandle.Reset();
	MaxHealthChangedHandle.Reset();
	if (InAbilitySystem)
	{
		HealthChangedHandle = InAbilitySystem->GetGameplayAttributeValueChangeDelegate(UProjectRAttributeSet::GetHealthAttribute())
			.AddUObject(this, &UProjectRHealthBarWidget::HandleAttributeChanged);
		MaxHealthChangedHandle = InAbilitySystem->GetGameplayAttributeValueChangeDelegate(UProjectRAttributeSet::GetMaxHealthAttribute())
			.AddUObject(this, &UProjectRHealthBarWidget::HandleAttributeChanged);
	}
	RefreshHealth();
}

void UProjectRHealthBarWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	// A collapsed icon cannot tick itself back into view.
	if (WeakenIcon) { WeakenIcon->Refresh(); }
}

float UProjectRHealthBarWidget::GetHealthPercent() const
{
	return BoundAbilitySystem.IsValid() ? HealthPercent : 0.f;
}

void UProjectRHealthBarWidget::HandleAttributeChanged(const FOnAttributeChangeData& ChangeData)
{
	RefreshHealth();
}

void UProjectRHealthBarWidget::RefreshHealth()
{
	float CurrentHealth = 0.f;
	float MaximumHealth = 0.f;
	if (UAbilitySystemComponent* CurrentAbilitySystem = BoundAbilitySystem.Get())
	{
		CurrentHealth = CurrentAbilitySystem->GetNumericAttribute(UProjectRAttributeSet::GetHealthAttribute());
		MaximumHealth = CurrentAbilitySystem->GetNumericAttribute(UProjectRAttributeSet::GetMaxHealthAttribute());
	}
	HealthPercent = MaximumHealth > 0.f ? FMath::Clamp(CurrentHealth / MaximumHealth, 0.f, 1.f) : 0.f;
	if (HealthBar) { HealthBar->SetPercent(HealthPercent); }
	if (HealthText)
	{
		HealthText->SetText(FText::Format(NSLOCTEXT("ProjectR", "HealthFraction", "{0} / {1}"),
			FText::AsNumber(FMath::CeilToInt(CurrentHealth)), FText::AsNumber(FMath::CeilToInt(MaximumHealth))));
	}
}
