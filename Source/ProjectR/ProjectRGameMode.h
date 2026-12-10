// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "ProjectRGameMode.generated.h"

class AProjectRCharacter;

/**
 *  Simple Game Mode for a top-down perspective game
 *  Sets the default gameplay framework classes
 *  Check the Blueprint derived class for the set values
 */
UCLASS(abstract)
class AProjectRGameMode : public AGameModeBase
{
	GENERATED_BODY()

private:

	FTimerHandle GameOverTimer;
	bool bGameOver = false;
	void OnGameOver();

protected:

	UPROPERTY(EditDefaultsOnly, Category="GameOver", meta=(ClampMin="0"))
	float GameOverDelay = 3.f;

	virtual void EndGame();

public:

	/** Constructor */
	AProjectRGameMode();

	void HandlePlayerDeath(AProjectRCharacter* Player, float DeathAnimDuration);
};



