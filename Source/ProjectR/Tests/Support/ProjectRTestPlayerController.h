#pragma once

#include "CoreMinimal.h"
#include "ProjectRPlayerController.h"
#include "ProjectRTestPlayerController.generated.h"

UCLASS(NotPlaceable, NotBlueprintable, Transient)
class AProjectRTestPlayerController : public AProjectRPlayerController
{
	GENERATED_BODY()
public:
#if WITH_DEV_AUTOMATION_TESTS
	using AProjectRPlayerController::OnInputStarted;
	using AProjectRPlayerController::OnSetDestinationTriggered;
	using AProjectRPlayerController::OnSetDestinationReleased;
	void SetTestMoveInput(float HeldTime, const FVector& Destination);
	float GetTestFollowTime() const { return FollowTime; }
	float GetTestShortPressThreshold() const { return ShortPressThreshold; }
	UPathFollowingComponent* GetTestPathFollowingComponent() const { return PathFollowingComponent.Get(); }
#endif
};
