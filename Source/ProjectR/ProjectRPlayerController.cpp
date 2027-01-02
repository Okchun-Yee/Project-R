// Copyright Epic Games, Inc. All Rights Reserved.

#include "ProjectRPlayerController.h"
#include "Combat/ProjectRAimIndicatorComponent.h"
#include "Input/ProjectRInputRouterComponent.h"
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
	InputRouter = CreateDefaultSubobject<UProjectRInputRouterComponent>(TEXT("Input Router"));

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

			auto BindCombat = [this, EnhancedInputComponent](UInputAction* Action, EProjectRInputIntent Intent, FName Name)
			{
				if (Action)
				{
					EnhancedInputComponent->BindAction(Action, ETriggerEvent::Started, this, &AProjectRPlayerController::OnCombatPressed, Intent);
				}
				else if (!LoggedMissingActions.Contains(Name))
				{
					LoggedMissingActions.Add(Name);
					UE_LOG(LogProjectR, Warning, TEXT("'%s' has no %s assigned; this combat input is disabled."), *GetNameSafe(this), *Name.ToString());
				}
			};
			BindCombat(AttackAction, EProjectRInputIntent::Attack, TEXT("AttackAction"));
			BindCombat(SkillQAction, EProjectRInputIntent::Skill_Q, TEXT("SkillQAction"));
			BindCombat(SkillWAction, EProjectRInputIntent::Skill_W, TEXT("SkillWAction"));
			BindCombat(SkillEAction, EProjectRInputIntent::Skill_E, TEXT("SkillEAction"));
			BindCombat(SkillRAction, EProjectRInputIntent::Skill_R, TEXT("SkillRAction"));
			BindCombat(DodgeAction, EProjectRInputIntent::Dodge, TEXT("DodgeAction"));
			if (AttackAction)
			{
				EnhancedInputComponent->BindAction(AttackAction, ETriggerEvent::Triggered, this, &AProjectRPlayerController::OnAttackTriggered);
				EnhancedInputComponent->BindAction(AttackAction, ETriggerEvent::Completed, this, &AProjectRPlayerController::OnAttackReleased);
				EnhancedInputComponent->BindAction(AttackAction, ETriggerEvent::Canceled, this, &AProjectRPlayerController::OnAttackReleased);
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
	if (FindMoveCommandComponent())
	{
		UpdateCachedDestination();
	}
}

void AProjectRPlayerController::OnSetDestinationTriggered()
{
	FollowTime += GetWorld()->GetDeltaSeconds();
	if (UProjectRMoveCommandComponent* Component = FindMoveCommandComponent())
	{
		UpdateCachedDestination();
		if (FollowTime > ShortPressThreshold) { Component->UpdateFollow(CachedDestination); }
	}
}

void AProjectRPlayerController::OnSetDestinationReleased()
{
	if (UProjectRMoveCommandComponent* Component = FindMoveCommandComponent())
	{
		if (FollowTime <= ShortPressThreshold)
		{
			if (InputRouter->HandleIntent(EProjectRInputIntent::Move, CachedDestination))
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

void AProjectRPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	const AProjectRCharacter* ProjectRCharacter = Cast<AProjectRCharacter>(GetPawn());
	UProjectRAimIndicatorComponent* Indicator = ProjectRCharacter ? ProjectRCharacter->GetAimIndicatorComponent() : nullptr;
	if (!Indicator || !Indicator->IsAiming()) { return; }

	const AActor* Target = GetCombatInputTarget();
	Indicator->SetAimLocation(Target ? Target->GetActorLocation() : GetCombatInputLocation());
}

FVector AProjectRPlayerController::GetCombatInputLocation() const
{
	FHitResult Hit;
	if (GetHitResultUnderCursor(ECC_Visibility, true, Hit)) { return Hit.Location; }
	return GetPawn() ? GetPawn()->GetActorLocation() : FVector::ZeroVector;
}

void AProjectRPlayerController::OnCombatPressed(EProjectRInputIntent Intent)
{
	AActor* Target = GetCombatInputTarget();
	InputRouter->HandleIntent(Intent, Target ? Target->GetActorLocation() : GetCombatInputLocation(), Target);
}

void AProjectRPlayerController::OnAttackTriggered()
{
	AActor* Target = GetCombatInputTarget();
	InputRouter->UpdateHeldAttack(Target ? Target->GetActorLocation() : GetCombatInputLocation(), Target);
}

void AProjectRPlayerController::OnAttackReleased()
{
	AActor* Target = GetCombatInputTarget();
	InputRouter->HandleIntent(EProjectRInputIntent::AttackReleased, Target ? Target->GetActorLocation() : GetCombatInputLocation(), Target);
}

AActor* AProjectRPlayerController::GetCombatInputTarget() const
{
	FHitResult Hit;
	const TArray<TEnumAsByte<EObjectTypeQuery>> ObjectTypes = {UEngineTypes::ConvertToObjectType(ECC_Pawn)};
	return GetHitResultUnderCursorForObjects(ObjectTypes, true, Hit) ? Cast<APawn>(Hit.GetActor()) : nullptr;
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
