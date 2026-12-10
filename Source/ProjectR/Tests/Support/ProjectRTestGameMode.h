#pragma once

#include "CoreMinimal.h"
#include "ProjectRGameMode.h"
#include "ProjectRTestGameMode.generated.h"

// Native test substitute: automation must never execute the real editor quit.
UCLASS(NotPlaceable, NotBlueprintable, Transient)
class AProjectRTestGameMode : public AProjectRGameMode
{
	GENERATED_BODY()

public:
	AProjectRTestGameMode();
	int32 EndGameCalls = 0;

protected:
	virtual void EndGame() override;
};
