#pragma once

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS
class UWorld;

// Owns a mapless automation world without allocating a render scene.
class FProjectRTestWorld
{
public:
	FProjectRTestWorld();
	~FProjectRTestWorld();

	FProjectRTestWorld(const FProjectRTestWorld&) = delete;
	FProjectRTestWorld& operator=(const FProjectRTestWorld&) = delete;

	UWorld& Get() const { return World; }
	void Advance(float Seconds, float Step = 0.01f);

private:
	static UWorld& CreateWorld();
	UWorld& World;
};
#endif
