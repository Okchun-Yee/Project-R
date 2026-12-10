#include "ProjectRCharacterBase.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRAbilitySet.h"

AProjectRCharacterBase::AProjectRCharacterBase()
{
	AbilitySystemComponent = CreateDefaultSubobject<UProjectRAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
}

UAbilitySystemComponent* AProjectRCharacterBase::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent.Get();
}

void AProjectRCharacterBase::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);

	AbilitySystemComponent->InitAbilityActorInfo(this, this);

	int32 GrantedAbilities = 0;
	if (!bStartupAbilitiesGranted)
	{
		if (StartupAbilitySet)
		{
			GrantedAbilities = StartupAbilitySet->GiveToAbilitySystem(*AbilitySystemComponent);
		}
		else
		{
			UE_LOG(LogProjectRAbility, Warning, TEXT("No startup ability set on %s"), *GetName());
		}
		bStartupAbilitiesGranted = true;
	}

	UE_LOG(LogProjectRAbility, Log, TEXT("ASC initialized on %s, granted %d abilities"), *GetName(), GrantedAbilities);
}
