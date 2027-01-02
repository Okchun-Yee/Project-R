// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
//#include "Templates/SubclassOf.h"
#include "GameFramework/PlayerController.h"
#include "ProjectRPlayerController.generated.h"

class UNiagaraSystem;
class UInputMappingContext;
class UInputAction;
class UPathFollowingComponent;
class UProjectRMoveCommandComponent;
class UProjectRInputRouterComponent;
enum class EProjectRInputIntent : uint8;
struct FInputActionValue;

/**
 *  Player controller for a top-down perspective game.
 *  Implements point and click based controls
 */
UCLASS(abstract)
class AProjectRPlayerController : public APlayerController
{
	GENERATED_BODY()

protected:

	/** Component used for moving along a NavMesh path. */
	UPROPERTY(VisibleDefaultsOnly, Category = AI)
	TObjectPtr<UPathFollowingComponent> PathFollowingComponent;

	/** Time Threshold to know if it was a short press */
	UPROPERTY(EditAnywhere, Category="Input")
	float ShortPressThreshold;

	/** FX Class that we will spawn when clicking */
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UNiagaraSystem> FXCursor;

	/** MappingContext */
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputMappingContext> DefaultMappingContext;

	/** Mouse move input action */
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> AttackAction;
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> SkillQAction;
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> SkillWAction;
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> SkillEAction;
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> SkillRAction;
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> DodgeAction;

	UPROPERTY(VisibleAnywhere, Category="Input")
	TObjectPtr<UProjectRInputRouterComponent> InputRouter;

	TSet<FName> LoggedMissingActions;

	/** Mouse wheel zoom input action (Axis1D) */
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> CameraZoomAction;

	bool bLoggedMissingMoveComponent = false;

	/** Saved location of the character movement destination */
	FVector CachedDestination;

	/** Time that the click input has been pressed */
	float FollowTime = 0.0f;

public:

	/** Constructor */
	AProjectRPlayerController();
	UProjectRInputRouterComponent* GetInputRouterComponent() const { return InputRouter.Get(); }

protected:

	virtual void PlayerTick(float DeltaTime) override;

	/** Initialize input bindings */
	virtual void SetupInputComponent() override;

	/** Input handlers */
	void OnInputStarted();
	void OnSetDestinationTriggered();
	void OnSetDestinationReleased();
	void OnCameraZoomTriggered(const FInputActionValue& Value);
	void OnCombatPressed(EProjectRInputIntent Intent);
	void OnAttackTriggered();
	void OnAttackReleased();
	FVector GetCombatInputLocation() const;
	AActor* GetCombatInputTarget() const;

	UProjectRMoveCommandComponent* FindMoveCommandComponent();

	/** Helper function to get the move destination */
	void UpdateCachedDestination();
};


