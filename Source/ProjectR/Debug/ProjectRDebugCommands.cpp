#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "AbilitySystem/ProjectRSkillModifierComponent.h"
#include "AbilitySystem/ProjectRSkillModifierAsset.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "Containers/UnrealString.h"
#include "ProjectR.h"
#include "ProjectRGameMode.h"
#include "ProjectRGameplayTags.h"

namespace ProjectRDebugCommands
{
void SwitchCharacter(const TArray<FString>& Args, UWorld* World)
{
	if (!World)
	{
		UE_LOG(LogProjectR, Warning, TEXT("ProjectR.Character: no world"));
		return;
	}
	auto* Mode = World->GetAuthGameMode<AProjectRGameMode>();
	if (!Mode)
	{
		UE_LOG(LogProjectR, Warning, TEXT("ProjectR.Character: no ProjectR game mode"));
		return;
	}
	if (Args.Num() != 1)
	{
		UE_LOG(LogProjectR, Warning, TEXT("Usage: ProjectR.Character <CharacterID>. Available IDs: %s"),
			*Mode->GetAvailableCharacterIDs());
		return;
	}
	Mode->RestartWithCharacter(FName(*Args[0]));
}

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

UProjectRSkillModifierComponent* GetPlayerModifiers(UWorld* World)
{
	ULocalPlayer* Player = World ? World->GetFirstLocalPlayerFromController() : nullptr;
	APlayerController* Controller = Player ? Player->GetPlayerController(World) : nullptr;
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	UProjectRSkillModifierComponent* Modifiers = Pawn ? Pawn->FindComponentByClass<UProjectRSkillModifierComponent>() : nullptr;
	if (!Modifiers)
	{
		UE_LOG(LogProjectR, Warning, TEXT("ProjectR.SkillModifier: no modifier component on the first local player"));
	}
	return Modifiers;
}

void AddSkillModifier(const TArray<FString>& Args, UWorld* World)
{
	const TCHAR* Usage = TEXT("Usage: ProjectR.SkillModifier.Add <SkillID|All> <Damage|Cooldown|Range|Angle|SizeScale> <Add|Ratio> <Value>");
	FProjectRSkillStatChange Change;
	float Value = 0.f;
	const TCHAR* Stats[] = {TEXT("Damage"), TEXT("Cooldown"), TEXT("Range"), TEXT("Angle"), TEXT("SizeScale")};
	int32 StatIndex = INDEX_NONE;
	if (Args.Num() == 4)
	{
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Stats); ++Index)
		{
			if (Args[1].Equals(Stats[Index], ESearchCase::IgnoreCase)) { StatIndex = Index; break; }
		}
	}
	if (Args.Num() != 4 || Args[0].IsEmpty() || FName(*Args[0]).IsNone() || StatIndex == INDEX_NONE ||
		(!Args[2].Equals(TEXT("Add"), ESearchCase::IgnoreCase) && !Args[2].Equals(TEXT("Ratio"), ESearchCase::IgnoreCase)) ||
		!LexTryParseString(Value, *Args[3]) || !FMath::IsFinite(Value))
	{
		UE_LOG(LogProjectR, Warning, TEXT("%s"), Usage);
		return;
	}
	Change.Stat = static_cast<EProjectRSkillStat>(StatIndex);
	if (Args[2].Equals(TEXT("Add"), ESearchCase::IgnoreCase)) { Change.Add = Value; }
	else { Change.Ratio = Value; }
	if (UProjectRSkillModifierComponent* Modifiers = GetPlayerModifiers(World))
	{
		FProjectRSkillModifier Modifier;
		Modifier.TargetSkillID = Args[0].Equals(TEXT("All"), ESearchCase::IgnoreCase) ? NAME_None : FName(*Args[0]);
		Modifier.Changes.Add(Change);
		Modifiers->AddModifier(Modifier);
	}
}

void ClearSkillModifiers(const TArray<FString>& Args, UWorld* World)
{
	if (!Args.IsEmpty())
	{
		UE_LOG(LogProjectR, Warning, TEXT("Usage: ProjectR.SkillModifier.Clear"));
		return;
	}
	if (UProjectRSkillModifierComponent* Modifiers = GetPlayerModifiers(World)) { Modifiers->RemoveAllModifiers(); }
}

void AddSkillModifierAsset(const TArray<FString>& Args, UWorld* World)
{
	if (Args.Num() != 1 || Args[0].IsEmpty())
	{
		UE_LOG(LogProjectR, Warning, TEXT("Usage: ProjectR.SkillModifier.AddAsset <ObjectPath>"));
		return;
	}
	UProjectRSkillModifierComponent* Modifiers = GetPlayerModifiers(World);
	if (!Modifiers) { return; }
	UProjectRSkillModifierAsset* Asset = LoadObject<UProjectRSkillModifierAsset>(nullptr, *Args[0]);
	if (!Asset)
	{
		UE_LOG(LogProjectR, Warning, TEXT("ProjectR.SkillModifier.AddAsset: could not load modifier asset '%s'"), *Args[0]);
		return;
	}
	Modifiers->AddModifierAsset(Asset);
}

FAutoConsoleCommandWithWorldAndArgs AddSkillModifierAssetCommand(
	TEXT("ProjectR.SkillModifier.AddAsset"), TEXT("Usage: ProjectR.SkillModifier.AddAsset <ObjectPath>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&AddSkillModifierAsset));

FAutoConsoleCommandWithWorldAndArgs AddSkillModifierCommand(
	TEXT("ProjectR.SkillModifier.Add"), TEXT("Usage: ProjectR.SkillModifier.Add <SkillID|All> <Damage|Cooldown|Range|Angle|SizeScale> <Add|Ratio> <Value>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&AddSkillModifier));
FAutoConsoleCommandWithWorldAndArgs ClearSkillModifiersCommand(
	TEXT("ProjectR.SkillModifier.Clear"), TEXT("Usage: ProjectR.SkillModifier.Clear"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ClearSkillModifiers));

FAutoConsoleCommandWithWorldAndArgs CharacterCommand(
	TEXT("ProjectR.Character"), TEXT("Restart the current level. Usage: ProjectR.Character <CharacterID>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SwitchCharacter));

FAutoConsoleCommandWithWorldAndArgs DamagePlayerCommand(
	TEXT("ProjectR.DamagePlayer"), TEXT("Damage the first local player through GAS. Usage: ProjectR.DamagePlayer [Amount=10]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&DamagePlayer));
}
#endif
