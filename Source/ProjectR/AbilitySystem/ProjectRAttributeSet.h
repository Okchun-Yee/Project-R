#pragma once

#include "CoreMinimal.h"
#include "AttributeSet.h"
#include "AbilitySystemComponent.h"
#include "ProjectRAttributeSet.generated.h"

#define PROJECTR_ATTRIBUTE_ACCESSORS(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_GETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_SETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_INITTER(PropertyName)

DECLARE_MULTICAST_DELEGATE(FProjectROutOfHealth);
DECLARE_MULTICAST_DELEGATE_TwoParams(FProjectRDamaged, float, bool);
DECLARE_MULTICAST_DELEGATE_TwoParams(FProjectRDamageApplied, float, bool);

UCLASS()
class PROJECTR_API UProjectRAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	UProjectRAttributeSet();

	UPROPERTY(VisibleAnywhere, Category="Attributes")
	FGameplayAttributeData Health;
	PROJECTR_ATTRIBUTE_ACCESSORS(UProjectRAttributeSet, Health)

	UPROPERTY(VisibleAnywhere, Category="Attributes")
	FGameplayAttributeData MaxHealth;
	PROJECTR_ATTRIBUTE_ACCESSORS(UProjectRAttributeSet, MaxHealth)

	UPROPERTY(VisibleAnywhere, Category="Attributes")
	FGameplayAttributeData FrontDamageTaken;
	PROJECTR_ATTRIBUTE_ACCESSORS(UProjectRAttributeSet, FrontDamageTaken)

	UPROPERTY(VisibleAnywhere, Category="Attributes")
	FGameplayAttributeData BaseDamageRate;
	PROJECTR_ATTRIBUTE_ACCESSORS(UProjectRAttributeSet, BaseDamageRate)

	UPROPERTY(VisibleAnywhere, Category="Attributes")
	FGameplayAttributeData AttackSpeedRate;
	PROJECTR_ATTRIBUTE_ACCESSORS(UProjectRAttributeSet, AttackSpeedRate)

	// Seconds removed from other skill cooldowns on the first damaging hit of a cast.
	UPROPERTY(VisibleAnywhere, Category="Attributes")
	FGameplayAttributeData SkillHitCooldownReduction;
	PROJECTR_ATTRIBUTE_ACCESSORS(UProjectRAttributeSet, SkillHitCooldownReduction)

	static float ReadBaseDamageRate(const UAbilitySystemComponent* ASC);
	static float ReadAttackSpeedRate(const UAbilitySystemComponent* ASC);

	// Confirmed skills gain super armor at or below this fraction of maximum health. Zero disables it.
	UPROPERTY(VisibleAnywhere, Category="Attributes")
	FGameplayAttributeData CastSuperArmorHealthRatio;
	PROJECTR_ATTRIBUTE_ACCESSORS(UProjectRAttributeSet, CastSuperArmorHealthRatio)
	// Shared by the skill cast check and the passive icon. False when the ratio is zero.
	bool IsCastSuperArmorHealthMet() const;

	// Transient damage input, consumed and cleared after each effect executes.
	UPROPERTY()
	FGameplayAttributeData IncomingDamage;
	PROJECTR_ATTRIBUTE_ACCESSORS(UProjectRAttributeSet, IncomingDamage)

	FProjectROutOfHealth OnOutOfHealth;
	FProjectRDamaged OnDamaged;
	FProjectRDamageApplied OnDamageApplied;

	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

private:
	bool bOutOfHealthNotified = false;
};

#undef PROJECTR_ATTRIBUTE_ACCESSORS
