#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Pawn.h"
#include "ProjectRTestPawn.generated.h"

class UProjectRAbilitySystemComponent;
class UProjectRActionStateViewComponent;
class UProjectRMoveCommandComponent;

// Exists for automation tests only; provides the real components without Blueprint assets.
UCLASS(NotPlaceable, NotBlueprintable, Transient)
class AProjectRTestPawn : public APawn, public IAbilitySystemInterface
{
	GENERATED_BODY()
public:
	AProjectRTestPawn();
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	UProjectRAbilitySystemComponent* GetProjectRAbilitySystemComponent() const { return ASC.Get(); }
	UProjectRActionStateViewComponent* GetActionStateViewComponent() const { return StateView.Get(); }
	UProjectRMoveCommandComponent* GetMoveCommandComponent() const { return MoveCommand.Get(); }

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UProjectRAbilitySystemComponent> ASC;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UProjectRActionStateViewComponent> StateView;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UProjectRMoveCommandComponent> MoveCommand;
};
