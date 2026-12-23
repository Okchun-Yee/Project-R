#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "Navigation/PathFollowingComponent.h"
#include "ProjectRMoveCommandComponent.generated.h"

class APawn;
class AController;
class UAbilitySystemComponent;

UENUM(BlueprintType)
enum class EProjectRMoveState : uint8 { Idle, Move };

UENUM(BlueprintType)
enum class EProjectRMoveRequestResult : uint8 { Accepted, Blocked, NoController };

UCLASS(ClassGroup=(Movement), meta=(BlueprintSpawnableComponent))
class PROJECTR_API UProjectRMoveCommandComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	// Moves the owner to Location along a NavMesh path. Used for a short click.
	EProjectRMoveRequestResult RequestMoveTo(const FVector& Location);

	// Steers the owner toward Location for one frame. Call every frame while the move input is held.
	EProjectRMoveRequestResult UpdateFollow(const FVector& Location);

	// Ends the follow move and returns to Idle without stopping the owner. Used when the held input is released.
	void EndFollow();

	// Stops any path move and pending move input immediately, then returns to Idle.
	void StopMove();

	// Returns the current move state.
	EProjectRMoveState GetMoveState() const { return MoveState; }

	// Returns true while the owner has the Block.Move gameplay tag.
	bool IsMoveBlocked() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY()
	TObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY()
	TObjectPtr<UPathFollowingComponent> BoundPathFollowingComponent;

	FDelegateHandle BlockMoveHandle;
	FDelegateHandle PathFinishedHandle;
	EProjectRMoveState MoveState = EProjectRMoveState::Idle;
	bool bLoggedBlockedRequest = false;
	bool bPathMoveActive = false;
	// The shared path following component may now be following a basic attack request.
	FAIRequestID PathMoveRequestID = FAIRequestID::InvalidRequest;

	// Shared check for every move request. Returns the possessing controller through OutController when accepted.
	EProjectRMoveRequestResult CheckRequest(AController*& OutController);

	// Moves the path completion subscription to the path following component of Controller. Pass nullptr to unbind.
	void BindPathFollowing(AController* Controller);

	// Stops movement when Block.Move is added.
	void OnBlockMoveChanged(FGameplayTag Tag, int32 NewCount);

	// Returns to Idle when the active path move finishes.Ignores aborts caused by a new move request.
	void OnPathFinished(FAIRequestID RequestID, const FPathFollowingResult& Result);

	UFUNCTION()
	void OnControllerChanged(APawn* Pawn, AController* OldController, AController* NewController);
};
