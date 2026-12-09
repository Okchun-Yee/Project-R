#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "ProjectRAnimInstance.generated.h"

UCLASS(Transient, Blueprintable)
class PROJECTR_API UProjectRAnimInstance : public UAnimInstance
{
	GENERATED_BODY()
public:
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

protected:
	UPROPERTY(BlueprintReadOnly, Transient, Category="Locomotion")
	float GroundSpeed = 0.0f;
	UPROPERTY(BlueprintReadOnly, Transient, Category="Locomotion")
	bool bShouldMove = false;
	UPROPERTY(EditDefaultsOnly, Category="Locomotion", meta=(ClampMin="0.0"))
	float MoveSpeedThreshold = 3.0f;
};
