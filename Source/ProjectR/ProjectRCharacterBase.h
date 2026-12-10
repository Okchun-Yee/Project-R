#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Character.h"
#include "ProjectRCharacterBase.generated.h"

class UProjectRAbilitySystemComponent;
class UProjectRAbilitySet;

UCLASS(Abstract)
class PROJECTR_API AProjectRCharacterBase : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

private:

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Abilities", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UProjectRAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(EditDefaultsOnly, Category="Abilities")
	TObjectPtr<UProjectRAbilitySet> StartupAbilitySet;

	bool bStartupAbilitiesGranted = false;

public:

	AProjectRCharacterBase();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual void PossessedBy(AController* NewController) override;
};
