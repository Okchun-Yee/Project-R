#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/TimerHandle.h"
#include "GameplayTagContainer.h"
#include "Misc/Optional.h"
#include "ProjectRInputRouterComponent.generated.h"

class APawn;
class UAbilitySystemComponent;
class UProjectRActionStateViewComponent;
class UProjectRMoveCommandComponent;
struct FAbilityEndedData;

UENUM()
enum class EProjectRInputIntent : uint8 { Move, Attack, AttackReleased, Skill_Q, Skill_W, Skill_E, Skill_R, Dodge };

UCLASS(ClassGroup=(Input), meta=(BlueprintSpawnableComponent))
class PROJECTR_API UProjectRInputRouterComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UProjectRInputRouterComponent();

	// True only when this call actually submits an accepted path move (for the cursor FX).
	bool HandleIntent(EProjectRInputIntent Intent, const FVector& Location, AActor* Target = nullptr);
	void UpdateHeldAttack(const FVector& Location, AActor* Target = nullptr);
	bool CanStartMove();
	TOptional<EProjectRInputIntent> GetBufferedIntent() const;
	float GetBufferedTimeRemaining() const;
	bool HasPendingMove() const;
	bool IsAttackHeld() const { return bAttackHeld; }

	UPROPERTY(EditAnywhere, Category="Input", meta=(ClampMin="0.0"))
	float BufferWindow = 0.2f;

	UPROPERTY(EditAnywhere, Category="Debug")
	bool bShowDebug = true;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY()
	TObjectPtr<APawn> BoundPawn;
	UPROPERTY()
	TObjectPtr<UAbilitySystemComponent> ASC;
	UPROPERTY()
	TObjectPtr<UProjectRActionStateViewComponent> StateView;
	UPROPERTY()
	TObjectPtr<UProjectRMoveCommandComponent> MoveCommand;

	struct FSlot
	{
		EProjectRInputIntent Intent;
		FVector Location;
		double ExpiresAt;
		TWeakObjectPtr<AActor> Target;
		bool bMoveReady = false;
	};
	// Lazy expiry keeps the gameplay logic independent of debug ticking.
	mutable TOptional<FSlot> Slot;
	FDelegateHandle AbilityEndedHandle;
	FTimerHandle FlushTimer;
	FVector LastAttackLocation = FVector::ZeroVector;
	UPROPERTY(Transient)
	TWeakObjectPtr<AActor> LastAttackTarget;
	bool bAttackHeld = false;
	bool bRepeatAfterNormalAttack = false;
	bool bLoggedMissingPieces = false;

	bool ResolvePawn();
	UFUNCTION()
	void OnPawnChanged(APawn* OldPawn, APawn* NewPawn);
	void ResetPawn();
	void ExpireSlot() const;
	void Store(EProjectRInputIntent Intent, const FVector& Location, AActor* Target);
	bool Route(EProjectRInputIntent Intent, const FVector& Location, bool bFromSlot, AActor* Target);
	void SendEvent(FGameplayTag Tag, const FVector& Location, AActor* Target = nullptr);
	void OnAbilityEnded(const FAbilityEndedData& Data);
	void Flush();
};
