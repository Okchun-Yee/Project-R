#include "AbilitySystem/ProjectRAttributeSet.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "GameplayEffectExtension.h"
#include "GameFramework/Actor.h"
#include "ProjectRGameplayTags.h"

namespace
{
	constexpr double FrontGuardHalfAngleDegrees = 60.0;
}

UProjectRAttributeSet::UProjectRAttributeSet()
{
	InitBaseDamageRate(1.f);
	InitAttackSpeedRate(1.f);
	InitSkillHitCooldownReduction(0.f);
	InitFrontDamageTaken(1.f);
	InitCastSuperArmorHealthRatio(0.f);
}

float UProjectRAttributeSet::ReadBaseDamageRate(const UAbilitySystemComponent* ASC)
{
	const auto* Attributes = ASC ? ASC->GetSet<UProjectRAttributeSet>() : nullptr;
	return Attributes ? Attributes->GetBaseDamageRate() : 1.f;
}

bool UProjectRAttributeSet::IsCastSuperArmorHealthMet() const
{
	const float Ratio = GetCastSuperArmorHealthRatio();
	return Ratio > 0.f && GetHealth() <= GetMaxHealth() * Ratio;
}

float UProjectRAttributeSet::ReadAttackSpeedRate(const UAbilitySystemComponent* ASC)
{
	const auto* Attributes = ASC ? ASC->GetSet<UProjectRAttributeSet>() : nullptr;
	return Attributes ? Attributes->GetAttackSpeedRate() : 1.f;
}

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
	else if (Attribute == GetAttackSpeedRateAttribute())
	{
		NewValue = FMath::Max(0.01f, NewValue);
	}
	else if (Attribute == GetFrontDamageTakenAttribute() || Attribute == GetBaseDamageRateAttribute()
		|| Attribute == GetSkillHitCooldownReductionAttribute())
	{
		NewValue = FMath::Max(0.f, NewValue);
	}
	else if (Attribute == GetCastSuperArmorHealthRatioAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, 1.f);
	}
}

void UProjectRAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);
	if (Data.EvaluatedData.Attribute != GetIncomingDamageAttribute())
	{
		return;
	}

	float Damage = GetIncomingDamage();
	SetIncomingDamage(0.f);
	if (Damage <= 0.f)
	{
		return;
	}

	FGameplayTagContainer AssetTags;
	Data.EffectSpec.GetAllAssetTags(AssetTags);
	const float FrontMultiplier = GetFrontDamageTaken();
	const AActor* Defender = GetOwningActor();
	if (!FMath::IsNearlyEqual(FrontMultiplier, 1.f) && Defender
		&& !AssetTags.HasTag(ProjectRGameplayTags::Damage_Area)
		&& !AssetTags.HasTag(ProjectRGameplayTags::Damage_Periodic))
	{
		const FGameplayEffectContextHandle& Context = Data.EffectSpec.GetContext();
		FVector AttackerLocation = FVector::ZeroVector;
		bool bHasAttackerLocation = true;
		if (Context.HasOrigin())
		{
			AttackerLocation = Context.GetOrigin();
		}
		else if (const AActor* Causer = Context.GetEffectCauser())
		{
			AttackerLocation = Causer->GetActorLocation();
		}
		else if (const AActor* Instigator = Context.GetInstigator())
		{
			AttackerLocation = Instigator->GetActorLocation();
		}
		else
		{
			bHasAttackerLocation = false;
		}

		if (bHasAttackerLocation)
		{
			const FVector ToAttacker = (AttackerLocation - Defender->GetActorLocation()).GetSafeNormal2D();
			const FVector Forward = Defender->GetActorForwardVector().GetSafeNormal2D();
			const double FrontThreshold = FMath::Cos(FMath::DegreesToRadians(FrontGuardHalfAngleDegrees));
			// Overlap (including self damage) counts as front, favouring the defender.
			if (ToAttacker.IsNearlyZero() || FVector::DotProduct(Forward, ToAttacker) >= FrontThreshold - UE_SMALL_NUMBER)
			{
				const float OriginalDamage = Damage;
				Damage *= FrontMultiplier;
				UE_LOG(LogProjectRAbility, Log, TEXT("%s front guard: damage %g -> %g (x%g)"), *GetNameSafe(Defender), OriginalDamage, Damage, FrontMultiplier);
			}
		}
	}
	// Fully guarded hits follow the same no-notification path as zero incoming damage.
	if (Damage <= 0.f)
	{
		return;
	}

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
