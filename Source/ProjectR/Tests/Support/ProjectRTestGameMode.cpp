#include "Tests/Support/ProjectRTestGameMode.h"

AProjectRTestGameMode::AProjectRTestGameMode()
{
	DefaultPawnClass = nullptr;
}

void AProjectRTestGameMode::EndGame()
{
	++EndGameCalls;
}
