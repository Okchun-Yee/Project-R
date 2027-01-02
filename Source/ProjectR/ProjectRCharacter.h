// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ProjectRCharacterBase.h"
#include "ProjectRCharacter.generated.h"

class UAnimMontage;
class UProjectRAimIndicatorComponent;
class UCameraComponent;
class UProjectRCharacterData;
class USpringArmComponent;
class UProjectRActionStateViewComponent;
class UProjectRMoveCommandComponent;
class UProjectRSkillModifierComponent;

/**
 *  A controllable top-down perspective character
 */
UCLASS(abstract)
class AProjectRCharacter : public AProjectRCharacterBase
{
	GENERATED_BODY()

private:

	UPROPERTY(Transient)
	TObjectPtr<const UProjectRCharacterData> CharacterData;

	UPROPERTY(VisibleAnywhere, Category="Abilities")
	TObjectPtr<UProjectRActionStateViewComponent> ActionStateViewComponent;

	UPROPERTY(VisibleAnywhere, Category="Abilities")
	TObjectPtr<UProjectRSkillModifierComponent> SkillModifierComponent;

	UPROPERTY(VisibleAnywhere, Category="Movement")
	TObjectPtr<UProjectRMoveCommandComponent> MoveCommandComponent;

	UPROPERTY(VisibleAnywhere, Category="Abilities")
	TObjectPtr<UProjectRAimIndicatorComponent> AimIndicatorComponent;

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

protected:

	UPROPERTY(EditDefaultsOnly, Category="Feedback")
	TObjectPtr<UAnimMontage> DeathMontage;

	virtual void PostInitializeComponents() override;
	virtual const UProjectRAbilitySet* GetStartupAbilitySet() const override;
	virtual float GetInitialMaxHealth() const override;
	virtual void HandleDeath() override;

public:

	/** Constructor */
	AProjectRCharacter();

	void SetCharacterData(const UProjectRCharacterData* InData);
	const UProjectRCharacterData* GetCharacterData() const { return CharacterData.Get(); }
	UAnimMontage* GetDeathMontage() const;

	UProjectRAimIndicatorComponent* GetAimIndicatorComponent() const { return AimIndicatorComponent.Get(); }

	/** Initialization */
	virtual void BeginPlay() override;

	/** Update */
	virtual void Tick(float DeltaSeconds) override;

	/** Positive mouse wheel input zooms in */
	void AddZoomInput(float AxisValue);

	UProjectRSkillModifierComponent* GetSkillModifierComponent() const { return SkillModifierComponent.Get(); }

	UProjectRMoveCommandComponent* GetMoveCommandComponent() const { return MoveCommandComponent.Get(); }

	/** Returns the camera component **/
	UCameraComponent* GetTopDownCameraComponent() const { return TopDownCameraComponent.Get(); }

	/** Returns the Camera Boom component **/
	USpringArmComponent* GetCameraBoom() const { return CameraBoom.Get(); }

};

