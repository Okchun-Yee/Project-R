#include "UI/ProjectRChargeGaugeWidget.h"
#include "AbilitySystem/Abilities/ProjectRAbility_SkillCharged.h"
#include "AbilitySystemComponent.h"
#include "Components/ProgressBar.h"

void UProjectRChargeGaugeWidget::SetAbilitySystem(UAbilitySystemComponent* InAbilitySystem)
{
	AbilitySystem = InAbilitySystem;
	Refresh();
}

void UProjectRChargeGaugeWidget::Refresh()
{
	UProjectRAbility_SkillCharged* Charging = nullptr;
	if (const UAbilitySystemComponent* ASC = AbilitySystem.Get())
	{
		for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
		{
			if (!Spec.IsActive()) { continue; }
			auto* Skill = Cast<UProjectRAbility_SkillCharged>(Spec.GetPrimaryInstance());
			if (Skill && Skill->IsCharging())
			{
				Charging = Skill;
				break;
			}
		}
	}
	SetVisibility(Charging ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (ChargeBar) { ChargeBar->SetPercent(Charging ? Charging->GetChargeRatio() : 0.f); }
	const int32 Stage = Charging ? Charging->GetChargeStage() : INDEX_NONE;
	if (DisplayedSkill.Get() != Charging || DisplayedStage != Stage)
	{
		DisplayedSkill = Charging;
		DisplayedStage = Stage;
		if (Charging) { OnStageChanged(Stage); }
	}
}
