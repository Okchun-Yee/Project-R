#include "ProjectRCharacterBase.h"
#include "Abilities/GameplayAbility.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRAbilitySet.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ProjectRGameplayTags.h"

AProjectRCharacterBase::AProjectRCharacterBase()
{
	AbilitySystemComponent = CreateDefaultSubobject<UProjectRAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AttributeSet = CreateDefaultSubobject<UProjectRAttributeSet>(TEXT("AttributeSet"));
}

UAbilitySystemComponent* AProjectRCharacterBase::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent.Get();
}

void AProjectRCharacterBase::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);

	AbilitySystemComponent->InitAbilityActorInfo(this, this);

	if (!bAttributesInitialized)
	{
		AttributeSet->OnOutOfHealth.AddUObject(this, &AProjectRCharacterBase::HandleDeath);
		AttributeSet->OnDamaged.AddUObject(this, &AProjectRCharacterBase::HandleDamaged);
		const float InitialMaxHealth = FMath::Max(1.f, GetInitialMaxHealth());
		AttributeSet->SetMaxHealth(InitialMaxHealth);
		AttributeSet->SetHealth(InitialMaxHealth);
		bAttributesInitialized = true;
		UE_LOG(LogProjectRAbility, Log, TEXT("Attributes initialized on %s: MaxHealth %g"), *GetName(), InitialMaxHealth);
	}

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

float AProjectRCharacterBase::GetInitialMaxHealth() const
{
	return DefaultMaxHealth;
}

bool AProjectRCharacterBase::IsDead() const
{
	return AbilitySystemComponent->HasMatchingGameplayTag(ProjectRGameplayTags::State_Dead);
}

void AProjectRCharacterBase::HandleDamaged(float Damage)
{
	SendHitReactEvent(Damage);
}

bool AProjectRCharacterBase::SendHitReactEvent(float Damage)
{
	if (IsDead()) { return false; }
	FGameplayEventData Payload;
	Payload.EventTag = ProjectRGameplayTags::Event_Hit_React;
	Payload.Target = this;
	Payload.EventMagnitude = Damage;
	return AbilitySystemComponent->HandleGameplayEvent(Payload.EventTag, &Payload) > 0;
}

bool AProjectRCharacterBase::HasHitReactAbility() const
{
	for (const FGameplayAbilitySpec& Spec : AbilitySystemComponent->GetActivatableAbilities())
	{
		if (Spec.Ability && Spec.Ability->GetAssetTags().HasTag(ProjectRGameplayTags::Ability_HitReact))
		{
			return true;
		}
	}
	return false;
}

void AProjectRCharacterBase::HandleDeath()
{
	if (IsDead())
	{
		return;
	}

	AbilitySystemComponent->AddLooseGameplayTag(ProjectRGameplayTags::State_Dead);
	AbilitySystemComponent->AddLooseGameplayTag(ProjectRGameplayTags::Block_Move);
	AbilitySystemComponent->CancelAllAbilities();
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	UE_LOG(LogProjectRAbility, Log, TEXT("%s died"), *GetName());
}
