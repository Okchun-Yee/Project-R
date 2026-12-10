#pragma once

#include "CoreMinimal.h"
#include "ProjectRCharacter.h"
#include "ProjectRTestPlayerCharacter.generated.h"

// Exists for automation tests only; reflected like AProjectRTestCharacter in every build.
UCLASS(NotPlaceable, NotBlueprintable, Transient)
class AProjectRTestPlayerCharacter : public AProjectRCharacter
{
	GENERATED_BODY()
};
