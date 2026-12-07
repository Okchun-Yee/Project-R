#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "ProjectRAbilitySystemComponent.generated.h"

DECLARE_LOG_CATEGORY_EXTERN(LogProjectRAbility, Log, All);

UCLASS()
class PROJECTR_API UProjectRAbilitySystemComponent : public UAbilitySystemComponent
{
	GENERATED_BODY()

public:
	bool HasAbilityForTriggerEvent(FGameplayTag EventTag) const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void OnAbilityFailed(const UGameplayAbility* Ability, const FGameplayTagContainer& FailureTags);

	FDelegateHandle AbilityFailedHandle;
};
