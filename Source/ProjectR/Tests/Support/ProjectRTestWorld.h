#pragma once

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS
class UWorld;
class AGameModeBase;

// Owns a mapless automation world without allocating a render scene.
class FProjectRTestWorld
{
public:
	explicit FProjectRTestWorld(bool bCreatePhysicsScene = false, TSubclassOf<AGameModeBase> GameModeClass = nullptr);
	~FProjectRTestWorld();

	FProjectRTestWorld(const FProjectRTestWorld&) = delete;
	FProjectRTestWorld& operator=(const FProjectRTestWorld&) = delete;

	UWorld& Get() const { return World; }
	void Advance(float Seconds, float Step = 0.01f);

private:
	static UWorld& CreateWorld(bool bCreatePhysicsScene);
	UWorld& World;
};
#endif
