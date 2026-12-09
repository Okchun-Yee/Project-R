#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/ProjectRGameplayAbility.h"
#include "ProjectRAbility_Dodge.generated.h"

UCLASS()
class PROJECTR_API UProjectRAbility_Dodge : public UProjectRGameplayAbility
{
	GENERATED_BODY()
public:
	UProjectRAbility_Dodge();

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	UPROPERTY(EditDefaultsOnly, Category="Animation")
	TObjectPtr<UAnimMontage> Montage;
	UPROPERTY(EditDefaultsOnly, Category="Animation", meta=(ClampMin="0.01"))
	float MontagePlayRate = 1.0f;

	// Used only when no montage plays.
	UPROPERTY(EditDefaultsOnly, Category="Tuning", meta=(ClampMin="0.01"))
	float DodgeDuration = 0.3f;
};
