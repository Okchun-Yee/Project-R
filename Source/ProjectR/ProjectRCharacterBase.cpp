#include "ProjectRCharacterBase.h"
#include "Abilities/GameplayAbility.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRAbilitySet.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "ProjectRGameplayTags.h"
#include "UI/ProjectRHUD.h"
#include "Combat/ProjectRHitFeedback.h"
#include "Combat/ProjectRHitFeedbackComponent.h"

void AProjectRCharacterBase::ReceiveHitFeedback(const FProjectRHitFeedbackRow& Feedback, const AActor* Attacker, const FHitResult& Hit)
{
	HitFeedbackComponent->PlayFlash(Feedback.FlashColor, Feedback.FlashTime);
	HitFeedbackComponent->PlaySpark(Feedback.SparkVfx.Get(), Feedback.SparkScale, Hit);
	HitFeedbackComponent->PlaySpark(Feedback.ImpactVfx.Get(), Feedback.ImpactScale, Hit);
	if (!AbilitySystemComponent->HasMatchingGameplayTag(ProjectRGameplayTags::Status_SuperArmor))
	{
		HitFeedbackComponent->StartHitStop(Feedback.HitStopTime);
	}
	UE_LOG(LogProjectRFeedback, Verbose, TEXT("%s received hit feedback from %s: flash %g, hit stop %g"), *GetName(), *GetNameSafe(Attacker), Feedback.FlashTime, Feedback.HitStopTime);
}

AProjectRCharacterBase::AProjectRCharacterBase()
{
	AbilitySystemComponent = CreateDefaultSubobject<UProjectRAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	HitFeedbackComponent = CreateDefaultSubobject<UProjectRHitFeedbackComponent>(TEXT("HitFeedbackComponent"));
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
		AttributeSet->OnDamageApplied.AddUObject(this, &AProjectRCharacterBase::HandleDamageApplied);
		const float InitialMaxHealth = FMath::Max(1.f, GetInitialMaxHealth());
		AttributeSet->SetMaxHealth(InitialMaxHealth);
		AttributeSet->SetHealth(InitialMaxHealth);
		bAttributesInitialized = true;
		UE_LOG(LogProjectRAbility, Log, TEXT("Attributes initialized on %s: MaxHealth %g"), *GetName(), InitialMaxHealth);
	}

	int32 GrantedAbilities = 0;
	if (!bStartupAbilitiesGranted)
	{
		if (const UProjectRAbilitySet* Set = GetStartupAbilitySet())
		{
			GrantedAbilities = Set->GiveToAbilitySystem(*AbilitySystemComponent);
		}
		else
		{
			UE_LOG(LogProjectRAbility, Warning, TEXT("No startup ability set on %s"), *GetName());
		}
		bStartupAbilitiesGranted = true;
	}

	UE_LOG(LogProjectRAbility, Log, TEXT("ASC initialized on %s, granted %d abilities"), *GetName(), GrantedAbilities);
}

const UProjectRAbilitySet* AProjectRCharacterBase::GetStartupAbilitySet() const
{
	return StartupAbilitySet.Get();
}

float AProjectRCharacterBase::GetInitialMaxHealth() const
{
	return DefaultMaxHealth;
}

bool AProjectRCharacterBase::IsDead() const
{
	return AbilitySystemComponent->HasMatchingGameplayTag(ProjectRGameplayTags::State_Dead);
}

bool AProjectRCharacterBase::ReceiveKnockback(const FVector& Direction, float Distance, float Duration)
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	const FVector Horizontal = Direction.GetSafeNormal2D();
	if (Direction.ContainsNaN() || Horizontal.IsNearlyZero() || !FMath::IsFinite(Distance) || !FMath::IsFinite(Duration)
		|| Distance <= 0.f || Duration <= 0.f || IsDead() || !IsValid(Movement)
		|| AbilitySystemComponent->HasMatchingGameplayTag(ProjectRGameplayTags::Status_SuperArmor))
	{
		UE_LOG(LogProjectRAbility, Verbose, TEXT("Knockback rejected on %s"), *GetName());
		return false;
	}
	static const FName KnockbackName(TEXT("ProjectRKnockback"));
	Movement->RemoveRootMotionSource(KnockbackName);
	TSharedPtr<FRootMotionSource_ConstantForce> Source = MakeShared<FRootMotionSource_ConstantForce>();
	Source->InstanceName = KnockbackName;
	Source->AccumulateMode = ERootMotionAccumulateMode::Override;
	Source->Priority = 1000;
	Source->Force = Horizontal * (Distance / Duration);
	Source->Duration = Duration;
	// Knockback owns horizontal displacement without changing the movement mode or gravity.
	Source->Settings.SetFlag(ERootMotionSourceSettingsFlags::IgnoreZAccumulate);
	Source->Settings.UnSetFlag(ERootMotionSourceSettingsFlags::DisablePartialEndTick);
	Source->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::SetVelocity;
	Source->FinishVelocityParams.SetVelocity = FVector::ZeroVector;
	const bool bStarted = Movement->ApplyRootMotionSource(Source) != uint16(ERootMotionSourceID::Invalid);
	UE_LOG(LogProjectRAbility, Log, TEXT("Knockback on %s: distance %g, duration %g, started %d"), *GetName(), Distance, Duration, bStarted);
	return bStarted;
}

void AProjectRCharacterBase::HandleDamaged(float Damage, bool bExtraDamage)
{
	if (!bExtraDamage) { SendHitReactEvent(Damage); }
}

void AProjectRCharacterBase::HandleDamageApplied(float Damage, bool bExtraDamage)
{
	APlayerController* FirstPlayerController = GetWorld()->GetFirstPlayerController();
	AProjectRHUD* PlayerHUD = FirstPlayerController ? FirstPlayerController->GetHUD<AProjectRHUD>() : nullptr;
	if (PlayerHUD)
	{
		const FVector CapsuleTop = GetCapsuleComponent()->GetComponentLocation()
			+ FVector::UpVector * GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		PlayerHUD->ShowDamageNumber(this, CapsuleTop, Damage, IsPlayerControlled(), bExtraDamage);
	}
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
