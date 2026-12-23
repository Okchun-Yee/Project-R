#include "Tests/Support/ProjectRTestPlayerController.h"

#if WITH_DEV_AUTOMATION_TESTS
void AProjectRTestPlayerController::SetTestMoveInput(float HeldTime, const FVector& Destination)
{
	FollowTime = HeldTime;
	CachedDestination = Destination;
}
#endif
