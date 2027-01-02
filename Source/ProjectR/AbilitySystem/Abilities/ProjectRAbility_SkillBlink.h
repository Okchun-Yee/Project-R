#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/ProjectRAbility_Skill.h"
#include "ProjectRAbility_SkillBlink.generated.h"

class ACharacter;

UCLASS()
class PROJECTR_API UProjectRAbility_SkillBlink : public UProjectRAbility_Skill
{
	GENERATED_BODY()
public:
	UProjectRAbility_SkillBlink();

protected:
	virtual void OnCastConfirmed() override;
	virtual bool DoesRangeScaleTrail() const override { return false; }

	UPROPERTY(EditDefaultsOnly, Category="Blink", meta=(ClampMin="0"))
	float DepartureRadius = 200.f;

	UPROPERTY(EditDefaultsOnly, Category="Blink")
	TObjectPtr<UNiagaraSystem> DepartureVfx;

	UPROPERTY(EditDefaultsOnly, Category="Blink")
	TObjectPtr<UNiagaraSystem> ArrivalVfx;

private:
	FVector ResolveDestination(ACharacter& Character, float Range) const;
};
