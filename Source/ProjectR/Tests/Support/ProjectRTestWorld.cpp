#include "Tests/Support/ProjectRTestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CoreGlobals.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"

UWorld& FProjectRTestWorld::CreateWorld(bool bCreatePhysicsScene)
{
	const UWorld::InitializationValues Values = UWorld::InitializationValues()
		.AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false)
		.CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false)
		.InitializeScenes(false).CreateFXSystem(false).RequiresHitProxies(false);
	UWorld* NewWorld = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
	if (bCreatePhysicsScene)
	{
		// InitializeScenes(false) skips automatic physics creation too. Create only physics,
		// before actors register their colliders, without allocating a renderer scene.
		NewWorld->CreatePhysicsScene(NewWorld->GetWorldSettings());
	}
	return *NewWorld;
}

FProjectRTestWorld::FProjectRTestWorld(bool bCreatePhysicsScene, TSubclassOf<AGameModeBase> GameModeClass) : World(CreateWorld(bCreatePhysicsScene))
{
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(&World);
	FURL URL;
	if (GameModeClass)
	{
		World.SetGameInstance(NewObject<UGameInstance>(GEngine));
		URL.AddOption(*FString::Printf(TEXT("game=%s"), *GameModeClass->GetPathName()));
		World.SetGameMode(URL);
	}
	World.InitializeActorsForPlay(URL);
	World.BeginPlay();
}

FProjectRTestWorld::~FProjectRTestWorld()
{
	GEngine->DestroyWorldContext(&World);
	World.DestroyWorld(false);
}

void FProjectRTestWorld::Advance(float Seconds, float Step)
{
	for (int32 Index = 0; Index < FMath::CeilToInt(Seconds / Step); ++Index)
	{
		// TimerManager ticks once per engine frame; never restore the global counter.
		++GFrameCounter;
		World.Tick(LEVELTICK_All, Step);
	}
}
#endif
