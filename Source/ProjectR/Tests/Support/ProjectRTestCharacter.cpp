#include "Tests/Support/ProjectRTestCharacter.h"

#if WITH_DEV_AUTOMATION_TESTS
void AProjectRTestCharacter::SetTestTeamId(FGenericTeamId NewTeamId)
{
	TeamId = NewTeamId;
}
#endif
