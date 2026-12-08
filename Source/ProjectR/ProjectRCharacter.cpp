// Copyright Epic Games, Inc. All Rights Reserved.

#include "ProjectRCharacter.h"
#include "Movement/ProjectRMoveCommandComponent.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRAbilitySet.h"
#include "AbilitySystem/ProjectRActionStateViewComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Camera/CameraComponent.h"
#include "Components/DecalComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Materials/Material.h"
#include "Engine/World.h"

AProjectRCharacter::AProjectRCharacter()
{
	AbilitySystemComponent = CreateDefaultSubobject<UProjectRAbilitySystemComponent>(TEXT("AbilitySystemComponent"));

	ActionStateViewComponent = CreateDefaultSubobject<UProjectRActionStateViewComponent>(TEXT("ActionStateViewComponent"));

	MoveCommandComponent = CreateDefaultSubobject<UProjectRMoveCommandComponent>(TEXT("MoveCommandComponent"));

	// Set size for player capsule
	GetCapsuleComponent()->InitCapsuleSize(42.f, 96.0f);

	// Don't rotate character to camera direction
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	// Configure character movement
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 640.f, 0.f);
	GetCharacterMovement()->bConstrainToPlane = true;
	GetCharacterMovement()->bSnapToPlaneAtStart = true;

	// non-zero acceleration and plays the locomotion animation. (Short Click Defense)
	GetCharacterMovement()->MaxAcceleration = 1024.f;
	if (FNavMovementProperties* NavMovementProperties = GetCharacterMovement()->GetNavMovementProperties())
	{
		NavMovementProperties->bUseAccelerationForPaths = true;
		NavMovementProperties->bUseFixedBrakingDistanceForPaths = true;
		NavMovementProperties->FixedPathBrakingDistance = 200.f;
	}

	// Create the camera boom component
	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));

	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->SetUsingAbsoluteRotation(true);
	CameraBoom->TargetArmLength = 800.f;
	CameraBoom->SetRelativeRotation(FRotator(-60.f, 0.f, 0.f));
	CameraBoom->bDoCollisionTest = false;

	// Create the camera component
	TopDownCameraComponent = CreateDefaultSubobject<UCameraComponent>(TEXT("TopDownCamera"));

	TopDownCameraComponent->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	TopDownCameraComponent->bUsePawnControlRotation = false;

	// Activate ticking in order to update the cursor every frame.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
}

UAbilitySystemComponent* AProjectRCharacter::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent.Get();
}

void AProjectRCharacter::PossessedBy(AController* NewController)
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

void AProjectRCharacter::BeginPlay()
{
	Super::BeginPlay();

	// Read the component so Blueprint overrides of the starting arm length are respected.
	TargetZoomLength = FMath::Clamp(CameraBoom->TargetArmLength, MinZoomLength, MaxZoomLength);
	CameraBoom->TargetArmLength = TargetZoomLength;
}

void AProjectRCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!FMath::IsNearlyEqual(CameraBoom->TargetArmLength, TargetZoomLength))
	{
		CameraBoom->TargetArmLength = FMath::FInterpTo(CameraBoom->TargetArmLength, TargetZoomLength, DeltaSeconds, ZoomInterpSpeed);
	}
}

void AProjectRCharacter::AddZoomInput(float AxisValue)
{
	TargetZoomLength = FMath::Clamp(TargetZoomLength - AxisValue * ZoomStep, MinZoomLength, MaxZoomLength);
}
