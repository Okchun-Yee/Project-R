#include "AbilitySystem/ProjectRAttributeSet.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "GameplayEffectExtension.h"
#include "ProjectRGameplayTags.h"

void UProjectRAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);
	if (Attribute == GetHealthAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, GetMaxHealth());
	}
	else if (Attribute == GetMaxHealthAttribute())
	{
		NewValue = FMath::Max(1.f, NewValue);
	}
}

void UProjectRAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);
	if (Data.EvaluatedData.Attribute != GetIncomingDamageAttribute())
	{
		return;
	}

	const float Damage = GetIncomingDamage();
	SetIncomingDamage(0.f);
	if (Damage <= 0.f)
	{
		return;
	}

	FGameplayTagContainer AssetTags;
	Data.EffectSpec.GetAllAssetTags(AssetTags);
	const bool bExtraDamage = AssetTags.HasTag(ProjectRGameplayTags::Damage_Extra);
	const float HealthBefore = GetHealth();
	const float HealthAfter = FMath::Clamp(HealthBefore - Damage, 0.f, GetMaxHealth());
	SetHealth(HealthAfter);
	if (HealthBefore > 0.f)
	{
		OnDamageApplied.Broadcast(Damage, bExtraDamage);
	}
	UE_LOG(LogProjectRAbility, Log, TEXT("%s received %g damage: Health %g -> %g%s"), *GetNameSafe(GetOwningActor()), Damage, HealthBefore, HealthAfter, bExtraDamage ? TEXT(" (extra)") : TEXT(""));
	if (HealthBefore > 0.f && HealthAfter == 0.f && !bOutOfHealthNotified)
	{
		bOutOfHealthNotified = true;
		OnOutOfHealth.Broadcast();
	}
	else if (HealthAfter > 0.f)
	{
		OnDamaged.Broadcast(Damage, bExtraDamage);
	}
}
