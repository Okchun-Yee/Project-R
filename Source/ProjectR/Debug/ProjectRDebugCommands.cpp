#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "Containers/UnrealString.h"
#include "ProjectR.h"
#include "ProjectRGameplayTags.h"

namespace ProjectRDebugCommands
{
void DamagePlayer(const TArray<FString>& Args, UWorld* World)
{
	float Amount = 10.f;
	if (Args.Num() > 1 || (Args.Num() == 1 && !LexTryParseString(Amount, *Args[0])) || !FMath::IsFinite(Amount) || Amount <= 0.f)
	{
		UE_LOG(LogProjectR, Warning, TEXT("ProjectR.DamagePlayer: expected one positive finite damage amount (default 10)"));
		return;
	}
	if (!World)
	{
		UE_LOG(LogProjectR, Warning, TEXT("ProjectR.DamagePlayer: no world"));
		return;
	}
	ULocalPlayer* LocalPlayer = World->GetFirstLocalPlayerFromController();
	APlayerController* Controller = LocalPlayer ? LocalPlayer->GetPlayerController(World) : nullptr;
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (!Pawn)
	{
		UE_LOG(LogProjectR, Warning, TEXT("ProjectR.DamagePlayer: no local player pawn"));
		return;
	}
	UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn);
	if (!ASC)
	{
		UE_LOG(LogProjectR, Warning, TEXT("ProjectR.DamagePlayer: no ability system on %s"), *Pawn->GetName());
		return;
	}
	UE_LOG(LogProjectR, Log, TEXT("ProjectR.DamagePlayer: requested %g damage on %s"), Amount, *Pawn->GetName());
	FGameplayEffectSpecHandle Spec = ASC->MakeOutgoingSpec(UProjectRGameplayEffect_Damage::StaticClass(), 1.f, ASC->MakeEffectContext());
	if (!Spec.IsValid())
	{
		UE_LOG(LogProjectR, Warning, TEXT("ProjectR.DamagePlayer: could not create damage spec"));
		return;
	}
	Spec.Data->SetSetByCallerMagnitude(ProjectRGameplayTags::SetByCaller_Damage, Amount);
	const float Before = ASC->GetNumericAttribute(UProjectRAttributeSet::GetHealthAttribute());
	ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	const float After = ASC->GetNumericAttribute(UProjectRAttributeSet::GetHealthAttribute());
	// Instant effects do not retain an active effect handle; observe executed health instead.
	UE_LOG(LogProjectR, Log, TEXT("ProjectR.DamagePlayer: %s (health %g -> %g)"), After < Before ? TEXT("applied") : TEXT("ignored"), Before, After);
}

FAutoConsoleCommandWithWorldAndArgs DamagePlayerCommand(
	TEXT("ProjectR.DamagePlayer"), TEXT("Damage the first local player through GAS. Usage: ProjectR.DamagePlayer [Amount=10]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&DamagePlayer));
}
#endif
