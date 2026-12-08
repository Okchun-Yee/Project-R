#include "Tests/Support/ProjectRTestPawn.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRActionStateViewComponent.h"
#include "Movement/ProjectRMoveCommandComponent.h"

AProjectRTestPawn::AProjectRTestPawn()
{
	ASC = CreateDefaultSubobject<UProjectRAbilitySystemComponent>(TEXT("AbilitySystem"));
	StateView = CreateDefaultSubobject<UProjectRActionStateViewComponent>(TEXT("ActionStateView"));
	MoveCommand = CreateDefaultSubobject<UProjectRMoveCommandComponent>(TEXT("MoveCommand"));
}

UAbilitySystemComponent* AProjectRTestPawn::GetAbilitySystemComponent() const
{
	return ASC.Get();
}
