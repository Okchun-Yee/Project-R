#include "Tests/Support/ProjectRTestGameMode.h"

AProjectRTestGameMode::AProjectRTestGameMode()
{
	DefaultPawnClass = nullptr;
}

void AProjectRTestGameMode::OpenCharacterLevel(const FString& Options)
{
	++OpenCharacterLevelCalls;
	LastCharacterOptions = Options;
}

void AProjectRTestGameMode::EndGame()
{
	++EndGameCalls;
}
