// Copyright Epic Games, Inc. All Rights Reserved.

#include "ProjectRPlayerController.h"
#include "GameFramework/Pawn.h"
#include "Movement/ProjectRMoveCommandComponent.h"
#include "NiagaraSystem.h"
#include "NiagaraFunctionLibrary.h"
#include "ProjectRCharacter.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "Navigation/PathFollowingComponent.h"
#include "InputActionValue.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "ProjectR.h"

AProjectRPlayerController::AProjectRPlayerController()
{
	ShortPressThreshold = 0.5f;   // presses shorter than this use path move

	// create the path following comp
	PathFollowingComponent = CreateDefaultSubobject<UPathFollowingComponent>(TEXT("Path Following Component"));

	// configure the controller
	bShowMouseCursor = true;
	DefaultMouseCursor = EMouseCursor::Default;
	CachedDestination = FVector::ZeroVector;
	FollowTime = 0.f;
}

void AProjectRPlayerController::SetupInputComponent()
{
	// set up gameplay key bindings
	Super::SetupInputComponent();

	// Only set up input on local player controllers
	if (IsLocalPlayerController())
	{
		// Add Input Mapping Context
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
		{
			Subsystem->AddMappingContext(DefaultMappingContext, 0);
		}

		// Set up action bindings
		if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(InputComponent))
		{
			if (MoveAction)
			{
				EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Started, this, &AProjectRPlayerController::OnInputStarted);
				EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AProjectRPlayerController::OnSetDestinationTriggered);
				EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Completed, this, &AProjectRPlayerController::OnSetDestinationReleased);
				EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Canceled, this, &AProjectRPlayerController::OnSetDestinationReleased);
			}
			else
			{
				UE_LOG(LogProjectR, Warning, TEXT("'%s' has no MoveAction assigned; move input is disabled."), *GetNameSafe(this));
			}

			if (CameraZoomAction)
			{
				EnhancedInputComponent->BindAction(CameraZoomAction, ETriggerEvent::Triggered, this, &AProjectRPlayerController::OnCameraZoomTriggered);
			}
			else
			{
				UE_LOG(LogProjectR, Warning, TEXT("'%s' has no CameraZoomAction assigned; camera zoom input is disabled."), *GetNameSafe(this));
			}
		}
		else
		{
			UE_LOG(LogProjectR, Error, TEXT("'%s' Failed to find an Enhanced Input Component! This template is built to use the Enhanced Input system. If you intend to use the legacy system, then you will need to update this C++ file."), *GetNameSafe(this));
		}
	}
}

void AProjectRPlayerController::OnCameraZoomTriggered(const FInputActionValue& Value)
{
	// Named to avoid shadowing AController::Character (C4458 is an error in UE builds).
	if (AProjectRCharacter* ProjectRCharacter = Cast<AProjectRCharacter>(GetPawn()))
	{
		ProjectRCharacter->AddZoomInput(Value.Get<float>());
	}
}

UProjectRMoveCommandComponent* AProjectRPlayerController::FindMoveCommandComponent()
{
	APawn* ControlledPawn = GetPawn();
	UProjectRMoveCommandComponent* Component = ControlledPawn ? ControlledPawn->FindComponentByClass<UProjectRMoveCommandComponent>() : nullptr;
	if (!Component && !bLoggedMissingMoveComponent)
	{
		UE_LOG(LogProjectR, Warning, TEXT("'%s' has no pawn move command component; move input is disabled."), *GetNameSafe(this));
		bLoggedMissingMoveComponent = true;
	}
	return Component;
}

void AProjectRPlayerController::OnInputStarted()
{
	if (UProjectRMoveCommandComponent* Component = FindMoveCommandComponent())
	{
		Component->StopMove();
		UpdateCachedDestination();
	}
}

void AProjectRPlayerController::OnSetDestinationTriggered()
{
	FollowTime += GetWorld()->GetDeltaSeconds();
	if (UProjectRMoveCommandComponent* Component = FindMoveCommandComponent())
	{
		UpdateCachedDestination();
		Component->UpdateFollow(CachedDestination);
	}
}

void AProjectRPlayerController::OnSetDestinationReleased()
{
	if (UProjectRMoveCommandComponent* Component = FindMoveCommandComponent())
	{
		if (FollowTime <= ShortPressThreshold)
		{
			if (Component->RequestMoveTo(CachedDestination) == EProjectRMoveRequestResult::Accepted)
			{
				UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, FXCursor, CachedDestination, FRotator::ZeroRotator, FVector(1.f, 1.f, 1.f), true, true, ENCPoolMethod::None, true);
			}
		}
		else
		{
			Component->EndFollow();
		}
	}
	FollowTime = 0.f;
}

void AProjectRPlayerController::UpdateCachedDestination()
{
	// We look for the location in the world where the player has pressed the input
	FHitResult Hit;
	const bool bHitSuccessful = GetHitResultUnderCursor(ECollisionChannel::ECC_Visibility, true, Hit);

	// If we hit a surface, cache the location
	if (bHitSuccessful)
	{
		CachedDestination = Hit.Location;
	}
}
