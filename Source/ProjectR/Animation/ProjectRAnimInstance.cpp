#include "Animation/ProjectRAnimInstance.h"
#include "GameFramework/Pawn.h"

void UProjectRAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	const APawn* Pawn = TryGetPawnOwner();
	GroundSpeed = Pawn ? Pawn->GetVelocity().Size2D() : 0.0f;
	bShouldMove = Pawn && GroundSpeed > MoveSpeedThreshold;
}
