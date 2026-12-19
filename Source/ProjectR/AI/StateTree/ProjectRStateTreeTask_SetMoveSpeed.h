#pragma once

#include "CoreMinimal.h"
#include "Tasks/StateTreeAITask.h"
#include "ProjectRStateTreeTask_SetMoveSpeed.generated.h"

class AAIController;

USTRUCT()
struct FProjectRStateTreeSetMoveSpeedInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category=Context)
	TObjectPtr<AAIController> AIController = nullptr;

	UPROPERTY(EditAnywhere, Category=Input)
	float Speed = 0.f;
};

USTRUCT(meta=(DisplayName="Set Move Speed", Category="ProjectR|AI"))
struct PROJECTR_API FProjectRStateTreeTask_SetMoveSpeed : public FStateTreeAITaskBase
{
	GENERATED_BODY()
	using FInstanceDataType = FProjectRStateTreeSetMoveSpeedInstanceData;
	FProjectRStateTreeTask_SetMoveSpeed() { bShouldCallTick = false; }
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};
