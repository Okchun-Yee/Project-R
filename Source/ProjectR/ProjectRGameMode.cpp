// Copyright Epic Games, Inc. All Rights Reserved.

#include "ProjectRGameMode.h"
#include "ProjectR.h"
#include "ProjectRCharacter.h"
#include "ProjectRCharacterData.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "Kismet/KismetSystemLibrary.h"
#include "UObject/Package.h"
#include "TimerManager.h"

AProjectRGameMode::AProjectRGameMode()
{
}

const UProjectRCharacterData* AProjectRGameMode::FindCharacterData(FName CharacterID) const
{
	if (CharacterID.IsNone()) { return nullptr; }
	for (const UProjectRCharacterData* Data : Characters)
	{
		if (Data && Data->CharacterID == CharacterID) { return Data; }
	}
	return nullptr;
}

FString AProjectRGameMode::GetAvailableCharacterIDs() const
{
	TArray<FString> IDs;
	for (const UProjectRCharacterData* Data : Characters)
	{
		if (Data && !Data->CharacterID.IsNone()) { IDs.Add(Data->CharacterID.ToString()); }
	}
	return IDs.IsEmpty() ? FString(TEXT("none")) : FString::Join(IDs, TEXT(", "));
}

bool AProjectRGameMode::RestartWithCharacter(FName CharacterID)
{
	const UProjectRCharacterData* Data = FindCharacterData(CharacterID);
	if (!Data)
	{
		UE_LOG(LogProjectR, Warning, TEXT("Unknown character ID '%s'. Available IDs: %s"),
			*CharacterID.ToString(), *GetAvailableCharacterIDs());
		return false;
	}

	// FName lookup ignores case, so use the spelling from the character data for travel.
	const FString ID = Data->CharacterID.ToString();
	UE_LOG(LogProjectR, Log, TEXT("Restarting with character '%s'"), *ID);
	OpenCharacterLevel(TEXT("Character=") + ID);
	return true;
}

void AProjectRGameMode::OpenCharacterLevel(const FString& Options)
{
	UWorld* World = GetWorld();
	const FString PackageName = UWorld::RemovePIEPrefix(World->GetPackage()->GetName());
	// Absolute travel drops the previous game's URL options.
	UGameplayStatics::OpenLevel(World, FName(*PackageName), true, Options);
}

const UProjectRCharacterData* AProjectRGameMode::GetStartCharacterData() const
{
	const FString Option = UGameplayStatics::ParseOption(OptionsString, TEXT("Character"));
	if (!Option.IsEmpty())
	{
		if (const UProjectRCharacterData* Data = FindCharacterData(FName(*Option))) { return Data; }
		UE_LOG(LogProjectR, Warning, TEXT("Unknown character ID '%s', using default"), *Option);
	}
	return DefaultCharacter.Get();
}

APawn* AProjectRGameMode::SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform)
{
	const UProjectRCharacterData* Data = GetStartCharacterData();
	UClass* PawnClass = Data ? GetDefaultPawnClassForController(NewPlayer) : nullptr;
	if (!PawnClass || !PawnClass->IsChildOf(AProjectRCharacter::StaticClass()))
	{
		return Super::SpawnDefaultPawnAtTransform_Implementation(NewPlayer, SpawnTransform);
	}

	// Keep GameModeBase's class-defined collision handling while deferring initialization.
	FActorSpawnParameters SpawnInfo;
	SpawnInfo.Instigator = GetInstigator();
	SpawnInfo.ObjectFlags |= RF_Transient;
	SpawnInfo.bDeferConstruction = true;
	AProjectRCharacter* Player = GetWorld()->SpawnActor<AProjectRCharacter>(PawnClass, SpawnTransform, SpawnInfo);
	if (Player)
	{
		Player->SetCharacterData(Data);
		Player->FinishSpawning(SpawnTransform);
	}
	if (!IsValid(Player))
	{
		UE_LOG(LogProjectR, Warning, TEXT("SpawnDefaultPawnAtTransform: Couldn't spawn Pawn of type %s at %s"),
			*GetNameSafe(PawnClass), *SpawnTransform.ToHumanReadableString());
		return nullptr;
	}
	return Player;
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
