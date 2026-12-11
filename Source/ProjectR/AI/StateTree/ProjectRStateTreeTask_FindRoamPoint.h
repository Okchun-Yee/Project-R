#pragma once

#include "CoreMinimal.h"
#include "Tasks/StateTreeAITask.h"
#include "ProjectRStateTreeTask_FindRoamPoint.generated.h"

class AAIController;

USTRUCT()
struct FProjectRStateTreeFindRoamPointInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category=Context)
	TObjectPtr<AAIController> AIController = nullptr;

	UPROPERTY(EditAnywhere, Category=Output)
	FVector RoamPoint = FVector::ZeroVector;
};

USTRUCT(meta=(DisplayName="Find Roam Point", Category="ProjectR|AI"))
struct PROJECTR_API FProjectRStateTreeTask_FindRoamPoint : public FStateTreeAITaskBase
{
	GENERATED_BODY()
	using FInstanceDataType = FProjectRStateTreeFindRoamPointInstanceData;
	FProjectRStateTreeTask_FindRoamPoint() { bShouldCallTick = false; }
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};
