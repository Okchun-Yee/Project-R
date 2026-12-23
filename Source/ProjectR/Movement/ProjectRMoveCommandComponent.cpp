#include "Movement/ProjectRMoveCommandComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Blueprint/AIBlueprintHelperLibrary.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "ProjectR.h"
#include "ProjectRGameplayTags.h"

void UProjectRMoveCommandComponent::BeginPlay()
{
	Super::BeginPlay();
	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (!ensureMsgf(OwnerPawn, TEXT("Move command component requires a pawn owner"))) { return; }
	OwnerPawn->ReceiveControllerChangedDelegate.AddDynamic(this, &ThisClass::OnControllerChanged);
	BindPathFollowing(OwnerPawn->GetController());
	// Also searches actor components when the owner has no ability system interface.
	AbilitySystemComponent = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
	if (AbilitySystemComponent)
	{
		BlockMoveHandle = AbilitySystemComponent->RegisterGameplayTagEvent(ProjectRGameplayTags::Block_Move, EGameplayTagEventType::NewOrRemoved)
			.AddUObject(this, &ThisClass::OnBlockMoveChanged);
		if (IsMoveBlocked()) { OnBlockMoveChanged(ProjectRGameplayTags::Block_Move, 1); }
	}
}

void UProjectRMoveCommandComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->RegisterGameplayTagEvent(ProjectRGameplayTags::Block_Move, EGameplayTagEventType::NewOrRemoved).Remove(BlockMoveHandle);
	}
	if (APawn* OwnerPawn = Cast<APawn>(GetOwner()))
	{
		OwnerPawn->ReceiveControllerChangedDelegate.RemoveDynamic(this, &ThisClass::OnControllerChanged);
	}
	BindPathFollowing(nullptr);
	Super::EndPlay(EndPlayReason);
}

bool UProjectRMoveCommandComponent::IsMoveBlocked() const
{
	return AbilitySystemComponent && AbilitySystemComponent->HasMatchingGameplayTag(ProjectRGameplayTags::Block_Move);
}

EProjectRMoveRequestResult UProjectRMoveCommandComponent::CheckRequest(AController*& OutController)
{
	if (IsMoveBlocked())
	{
		if (!bLoggedBlockedRequest)
		{
			UE_LOG(LogProjectR, Log, TEXT("Move request rejected on %s: Block.Move is present"), *GetNameSafe(GetOwner()));
			bLoggedBlockedRequest = true;
		}
		return EProjectRMoveRequestResult::Blocked;
	}
	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	OutController = OwnerPawn ? OwnerPawn->GetController() : nullptr;
	if (!OutController)
	{
		UE_LOG(LogProjectR, Warning, TEXT("Move request rejected on %s: no possessing controller"), *GetNameSafe(GetOwner()));
		return EProjectRMoveRequestResult::NoController;
	}
	BindPathFollowing(OutController);
	return EProjectRMoveRequestResult::Accepted;
}

EProjectRMoveRequestResult UProjectRMoveCommandComponent::RequestMoveTo(const FVector& Location)
{
	AController* Controller = nullptr;
	const EProjectRMoveRequestResult Result = CheckRequest(Controller);
	if (Result != EProjectRMoveRequestResult::Accepted) { return Result; }
	bPathMoveActive = true;
	MoveState = EProjectRMoveState::Move;
	UAIBlueprintHelperLibrary::SimpleMoveToLocation(Controller, Location);
	PathMoveRequestID = BoundPathFollowingComponent ? BoundPathFollowingComponent->GetCurrentRequestId() : FAIRequestID::InvalidRequest;
	return Result;
}

EProjectRMoveRequestResult UProjectRMoveCommandComponent::UpdateFollow(const FVector& Location)
{
	AController* Controller = nullptr;
	const EProjectRMoveRequestResult Result = CheckRequest(Controller);
	if (Result != EProjectRMoveRequestResult::Accepted) { return Result; }
	// Abort broadcasts completion synchronously; it must not end the follow taking over.
	bPathMoveActive = false;
	if (BoundPathFollowingComponent && PathMoveRequestID.IsValid())
	{
		// Keep velocity so taking over from a path does not stutter.
		BoundPathFollowingComponent->AbortMove(*this, FPathFollowingResultFlags::UserAbort, PathMoveRequestID, EPathFollowingVelocityMode::Keep);
	}
	PathMoveRequestID = FAIRequestID::InvalidRequest;
	APawn* OwnerPawn = CastChecked<APawn>(GetOwner());
	OwnerPawn->AddMovementInput((Location - OwnerPawn->GetActorLocation()).GetSafeNormal(), 1.f, false);
	MoveState = EProjectRMoveState::Move;
	return Result;
}

void UProjectRMoveCommandComponent::EndFollow()
{
	bPathMoveActive = false;
	PathMoveRequestID = FAIRequestID::InvalidRequest;
	MoveState = EProjectRMoveState::Idle;
}

void UProjectRMoveCommandComponent::StopMove()
{
	if (APawn* OwnerPawn = Cast<APawn>(GetOwner()))
	{
		if (AController* Controller = OwnerPawn->GetController()) { Controller->StopMovement(); }
		OwnerPawn->ConsumeMovementInputVector();
	}
	EndFollow();
}

void UProjectRMoveCommandComponent::OnBlockMoveChanged(FGameplayTag Tag, int32 NewCount)
{
	bLoggedBlockedRequest = false;
	if (NewCount > 0)
	{
		StopMove();
		UE_LOG(LogProjectR, Log, TEXT("Movement stopped on %s: Block.Move added"), *GetNameSafe(GetOwner()));
	}
}

void UProjectRMoveCommandComponent::BindPathFollowing(AController* Controller)
{
	UPathFollowingComponent* NewComponent = Controller ? Controller->FindComponentByClass<UPathFollowingComponent>() : nullptr;
	if (BoundPathFollowingComponent == NewComponent) { return; }
	PathMoveRequestID = FAIRequestID::InvalidRequest;
	if (BoundPathFollowingComponent) { BoundPathFollowingComponent->OnRequestFinished.Remove(PathFinishedHandle); }
	BoundPathFollowingComponent = NewComponent;
	PathFinishedHandle.Reset();
	if (BoundPathFollowingComponent)
	{
		PathFinishedHandle = BoundPathFollowingComponent->OnRequestFinished.AddUObject(this, &ThisClass::OnPathFinished);
	}
}

void UProjectRMoveCommandComponent::OnControllerChanged(APawn* Pawn, AController* OldController, AController* NewController)
{
	EndFollow();
	BindPathFollowing(NewController);
}

void UProjectRMoveCommandComponent::OnPathFinished(FAIRequestID RequestID, const FPathFollowingResult& Result)
{
	if (RequestID == PathMoveRequestID) { PathMoveRequestID = FAIRequestID::InvalidRequest; }
	// SimpleMove aborts the previous request synchronously when replacing a path.
	// Only the new path's actual completion should clear the movement state.
	if (bPathMoveActive && !Result.HasFlag(FPathFollowingResultFlags::NewRequest)) { EndFollow(); }
}
