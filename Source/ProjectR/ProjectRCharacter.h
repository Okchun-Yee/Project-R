// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Character.h"
#include "ProjectRCharacter.generated.h"

class UCameraComponent;
class USpringArmComponent;
class UProjectRAbilitySystemComponent;
class UProjectRAbilitySet;
class UProjectRActionStateViewComponent;
class UProjectRMoveCommandComponent;

/**
 *  A controllable top-down perspective character
 */
UCLASS(abstract)
class AProjectRCharacter : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

private:

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Abilities", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UProjectRAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(EditDefaultsOnly, Category="Abilities")
	TObjectPtr<UProjectRAbilitySet> StartupAbilitySet;

	UPROPERTY(VisibleAnywhere, Category="Abilities")
	TObjectPtr<UProjectRActionStateViewComponent> ActionStateViewComponent;

	UPROPERTY(VisibleAnywhere, Category="Movement")
	TObjectPtr<UProjectRMoveCommandComponent> MoveCommandComponent;

	bool bStartupAbilitiesGranted = false;

	/** Top down camera */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCameraComponent> TopDownCameraComponent;

	/** Camera boom positioning the camera above the character */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USpringArmComponent> CameraBoom;

	/** Camera arm length limits and mouse wheel tuning */
	UPROPERTY(EditAnywhere, Category="Camera|Zoom", meta = (ClampMin = "0.0"))
	float MinZoomLength = 400.f;

	UPROPERTY(EditAnywhere, Category="Camera|Zoom", meta = (ClampMin = "0.0"))
	float MaxZoomLength = 1500.f;

	UPROPERTY(EditAnywhere, Category="Camera|Zoom", meta = (ClampMin = "0.0"))
	float ZoomStep = 100.f;

	UPROPERTY(EditAnywhere, Category="Camera|Zoom", meta = (ClampMin = "0.0"))
	float ZoomInterpSpeed = 10.f;

	float TargetZoomLength = 0.f;

public:

	/** Constructor */
	AProjectRCharacter();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual void PossessedBy(AController* NewController) override;

	/** Initialization */
	virtual void BeginPlay() override;

	/** Update */
	virtual void Tick(float DeltaSeconds) override;

	/** Positive mouse wheel input zooms in */
	void AddZoomInput(float AxisValue);

	UProjectRMoveCommandComponent* GetMoveCommandComponent() const { return MoveCommandComponent.Get(); }

	/** Returns the camera component **/
	UCameraComponent* GetTopDownCameraComponent() const { return TopDownCameraComponent.Get(); }

	/** Returns the Camera Boom component **/
	USpringArmComponent* GetCameraBoom() const { return CameraBoom.Get(); }

};

