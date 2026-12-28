// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "ProjectRGameMode.generated.h"

class AProjectRCharacter;
class UProjectRCharacterData;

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
	const UProjectRCharacterData* GetStartCharacterData() const;

protected:

	UPROPERTY(EditDefaultsOnly, Category="GameOver", meta=(ClampMin="0"))
	float GameOverDelay = 3.f;

	virtual void OpenCharacterLevel(const FString& Options);
	virtual void EndGame();

public:

	/** Constructor */
	AProjectRGameMode();

	UPROPERTY(EditDefaultsOnly, Category="Character")
	TArray<TObjectPtr<UProjectRCharacterData>> Characters;

	UPROPERTY(EditDefaultsOnly, Category="Character")
	TObjectPtr<UProjectRCharacterData> DefaultCharacter;

	const UProjectRCharacterData* FindCharacterData(FName CharacterID) const;
	bool RestartWithCharacter(FName CharacterID);
	FString GetAvailableCharacterIDs() const;

	virtual APawn* SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform) override;

	void HandlePlayerDeath(AProjectRCharacter* Player, float DeathAnimDuration);
};



