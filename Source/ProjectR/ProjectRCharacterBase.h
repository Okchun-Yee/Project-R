#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Character.h"
#include "GenericTeamAgentInterface.h"
#include "ProjectRCharacterBase.generated.h"

class UProjectRAbilitySystemComponent;
class UProjectRAbilitySet;
class UProjectRAttributeSet;
class UProjectRHitFeedbackComponent;
struct FProjectRHitFeedbackRow;
struct FHitResult;

UCLASS(Abstract)
class PROJECTR_API AProjectRCharacterBase : public ACharacter, public IAbilitySystemInterface, public IGenericTeamAgentInterface
{
	GENERATED_BODY()

private:

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Abilities", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UProjectRAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(EditDefaultsOnly, Category="Abilities")
	TObjectPtr<UProjectRAbilitySet> StartupAbilitySet;

	UPROPERTY(VisibleAnywhere, Category="Abilities")
	TObjectPtr<UProjectRAttributeSet> AttributeSet;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Feedback", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UProjectRHitFeedbackComponent> HitFeedbackComponent;

	bool bStartupAbilitiesGranted = false;
	bool bAttributesInitialized = false;

protected:

	UPROPERTY(EditDefaultsOnly, Category="Attributes", meta=(ClampMin="1"))
	float DefaultMaxHealth = 100.f;

	UPROPERTY(EditDefaultsOnly, Category="Team")
	FGenericTeamId TeamId = FGenericTeamId::NoTeam;

	virtual float GetInitialMaxHealth() const;
	virtual const UProjectRAbilitySet* GetStartupAbilitySet() const;
	virtual void HandleDamaged(float Damage, bool bExtraDamage);
	void HandleDamageApplied(float Damage, bool bExtraDamage);
	bool SendHitReactEvent(float Damage);
	bool HasHitReactAbility() const;
	virtual void HandleDeath();

public:

	AProjectRCharacterBase();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual void PossessedBy(AController* NewController) override;
	virtual FGenericTeamId GetGenericTeamId() const override { return TeamId; }
	bool IsDead() const;
	// Pushes the character horizontally over Distance cm in Duration seconds. Returns false when it is rejected
	// (dead, Status.SuperArmor, or invalid values). Bosses use the super armor tag to stay in place.
	bool ReceiveKnockback(const FVector& Direction, float Distance, float Duration);
	UProjectRHitFeedbackComponent* GetHitFeedbackComponent() const { return HitFeedbackComponent.Get(); }
	virtual void ReceiveHitFeedback(const FProjectRHitFeedbackRow& Feedback, const AActor* Attacker, const FHitResult& Hit);
};
