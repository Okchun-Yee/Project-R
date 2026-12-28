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
	int32 OpenCharacterLevelCalls = 0;
	FString LastCharacterOptions;
	int32 EndGameCalls = 0;

protected:
	virtual void OpenCharacterLevel(const FString& Options) override;
	virtual void EndGame() override;
};
