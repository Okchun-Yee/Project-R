#pragma once

#include "CoreMinimal.h"
#include "ProjectRCharacterBase.h"
#include "ProjectRTestCharacter.generated.h"

// Exists for automation tests only; reflected like AProjectRTestPawn in every build.
UCLASS(NotPlaceable, NotBlueprintable, Transient)
class AProjectRTestCharacter : public AProjectRCharacterBase
{
	GENERATED_BODY()
public:
#if WITH_DEV_AUTOMATION_TESTS
	void SetTestTeamId(FGenericTeamId NewTeamId);
#endif
};
