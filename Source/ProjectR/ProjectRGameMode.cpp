// Copyright Epic Games, Inc. All Rights Reserved.

#include "ProjectRGameMode.h"
#include "ProjectR.h"
#include "ProjectRCharacter.h"
#include "Engine/World.h"
#include "Kismet/KismetSystemLibrary.h"
#include "TimerManager.h"

AProjectRGameMode::AProjectRGameMode()
{
}

void AProjectRGameMode::HandlePlayerDeath(AProjectRCharacter* Player, float DeathAnimDuration)
{
	FTimerManager& Timers = GetWorld()->GetTimerManager();
	if (bGameOver || Timers.TimerExists(GameOverTimer)) { return; }
	const float Delay = FMath::Max(0.f, DeathAnimDuration) + FMath::Max(0.f, GameOverDelay);
	UE_LOG(LogProjectR, Log, TEXT("Game over scheduled for %s in %g seconds"), *GetNameSafe(Player), Delay);
	if (Delay > 0.f)
	{
		Timers.SetTimer(GameOverTimer, this, &ThisClass::OnGameOver, Delay, false);
	}
	else
	{
		// SetTimer with a zero rate clears the timer; use next tick instead.
		GameOverTimer = Timers.SetTimerForNextTick(this, &ThisClass::OnGameOver);
	}
}

void AProjectRGameMode::OnGameOver()
{
	if (bGameOver) { return; }
	bGameOver = true;
	UE_LOG(LogProjectR, Log, TEXT("Game over"));
	EndGame();
}

void AProjectRGameMode::EndGame()
{
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}
