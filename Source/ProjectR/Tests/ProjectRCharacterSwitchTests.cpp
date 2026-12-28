#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AIController.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/OutputDeviceRedirector.h"
#include "ProjectRCharacterData.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestGameMode.h"
#include "Tests/Support/ProjectRTestPlayerCharacter.h"
#include "Tests/Support/ProjectRTestWorld.h"

namespace ProjectRCharacterSwitchTests
{
AProjectRTestGameMode* ConfigureMode(UWorld& World)
{
	auto* Mode = World.GetAuthGameMode<AProjectRTestGameMode>();
	if (!Mode) { return nullptr; }
	auto* Knight = NewObject<UProjectRCharacterData>(Mode);
	Knight->CharacterID = TEXT("Knight");
	auto* Ranger = NewObject<UProjectRCharacterData>(Mode);
	Ranger->CharacterID = TEXT("Ranger");
	Ranger->MaxHealth = 210.f;
	Mode->Characters = {nullptr, Knight, NewObject<UProjectRCharacterData>(Mode), Ranger};
	Mode->DefaultCharacter = Knight;
	Mode->DefaultPawnClass = AProjectRTestPlayerCharacter::StaticClass();
	return Mode;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRCharacterSwitchRestartTest, "ProjectR.Character.Switch.Restart",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRCharacterSwitchRestartTest::RunTest(const FString& Parameters)
{
	FProjectRTestWorld World(false, AProjectRTestGameMode::StaticClass());
	auto* Mode = ProjectRCharacterSwitchTests::ConfigureMode(World.Get());
	if (!TestNotNull(TEXT("Test game mode"), Mode)) { return false; }

	TestTrue(TEXT("Valid ID"), Mode->RestartWithCharacter(TEXT("Ranger")));
	TestEqual(TEXT("One restart"), Mode->OpenCharacterLevelCalls, 1);
	TestTrue(TEXT("Only the character option"), Mode->LastCharacterOptions.Equals(TEXT("Character=Ranger"), ESearchCase::CaseSensitive));

	Mode->OptionsString = TEXT("?Character=Ranger");
	TestTrue(TEXT("Same character"), Mode->RestartWithCharacter(TEXT("Ranger")));
	TestEqual(TEXT("Same character restarts again"), Mode->OpenCharacterLevelCalls, 2);

	Mode->LastCharacterOptions.Reset();
	TestTrue(TEXT("Same character with different case"), Mode->RestartWithCharacter(TEXT("rAnGeR")));
	TestEqual(TEXT("Different case restarts once"), Mode->OpenCharacterLevelCalls, 3);
	TestTrue(TEXT("Stored spelling"), Mode->LastCharacterOptions.Equals(TEXT("Character=Ranger"), ESearchCase::CaseSensitive));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRCharacterSwitchIDsTest, "ProjectR.Character.Switch.IDs",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRCharacterSwitchIDsTest::RunTest(const FString& Parameters)
{
	FProjectRTestWorld World(false, AProjectRTestGameMode::StaticClass());
	auto* Mode = ProjectRCharacterSwitchTests::ConfigureMode(World.Get());
	if (!TestNotNull(TEXT("Test game mode"), Mode)) { return false; }

	TestEqual(TEXT("Only named entries in order"), Mode->GetAvailableCharacterIDs(), FString(TEXT("Knight, Ranger")));
	AddExpectedMessagePlain(TEXT("Unknown character ID 'None'. Available IDs: Knight, Ranger"), ELogVerbosity::Warning);
	TestFalse(TEXT("None rejected"), Mode->RestartWithCharacter(NAME_None));
	AddExpectedMessagePlain(TEXT("Unknown character ID 'Missing'. Available IDs: Knight, Ranger"), ELogVerbosity::Warning);
	TestFalse(TEXT("Unknown rejected"), Mode->RestartWithCharacter(TEXT("Missing")));
	TestEqual(TEXT("No restart"), Mode->OpenCharacterLevelCalls, 0);
	Mode->Characters.Reset();
	TestEqual(TEXT("Empty list"), Mode->GetAvailableCharacterIDs(), FString(TEXT("none")));
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRCharacterSwitchPlayerTest, "ProjectR.Character.Switch.Player",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRCharacterSwitchPlayerTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Spawn"), TEXT("Dead")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRCharacterSwitchPlayerTest::RunTest(const FString& Parameters)
{
	FProjectRTestWorld World(false, AProjectRTestGameMode::StaticClass());
	auto* Mode = ProjectRCharacterSwitchTests::ConfigureMode(World.Get());
	if (!TestNotNull(TEXT("Test game mode"), Mode)) { return false; }

	const bool bSpawn = Parameters == TEXT("Spawn");
	if (bSpawn)
	{
		if (!TestTrue(TEXT("Switch accepted"), Mode->RestartWithCharacter(TEXT("Ranger")))) { return false; }
		// OpenLevel adds the leading separator before InitGame receives the options.
		Mode->OptionsString = TEXT("?") + Mode->LastCharacterOptions;
	}

	// These transient records only configure ID and health, so the pawn uses its fallbacks.
	AddExpectedMessagePlain(TEXT("Missing character mesh"), ELogVerbosity::Warning);
	AddExpectedMessagePlain(TEXT("Missing character anim class"), ELogVerbosity::Warning);
	AddExpectedMessagePlain(TEXT("Missing player death montage"), ELogVerbosity::Warning);
	AddExpectedMessagePlain(TEXT("No startup ability set"), ELogVerbosity::Warning);
	auto* Controller = World.Get().SpawnActor<AAIController>();
	if (!TestNotNull(TEXT("Controller"), Controller)) { return false; }
	auto* Player = Cast<AProjectRTestPlayerCharacter>(Mode->SpawnDefaultPawnAtTransform(Controller, FTransform::Identity));
	if (!TestNotNull(TEXT("Spawned player"), Player)) { return false; }
	Controller->Possess(Player);
	auto* ASC = Player->GetAbilitySystemComponent();
	if (bSpawn)
	{
		TestTrue(TEXT("Selected data"), Player->GetCharacterData() == Mode->FindCharacterData(TEXT("Ranger")));
		TestEqual(TEXT("Selected health applied"), ASC->GetSetChecked<UProjectRAttributeSet>()->GetHealth(), 210.f);
		return true;
	}

	TestTrue(TEXT("Default before switching"), Player->GetCharacterData() == Mode->DefaultCharacter.Get());
	auto Spec = ASC->MakeOutgoingSpec(UProjectRGameplayEffect_Damage::StaticClass(), 1.f, ASC->MakeEffectContext());
	if (!TestTrue(TEXT("Damage spec"), Spec.IsValid())) { return false; }
	Spec.Data->SetSetByCallerMagnitude(ProjectRGameplayTags::SetByCaller_Damage, 100.f);
	ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	TestTrue(TEXT("Player died"), Player->IsDead());
	TestTrue(TEXT("Switch while game over is pending"), Mode->RestartWithCharacter(TEXT("Ranger")));
	TestEqual(TEXT("One restart after death"), Mode->OpenCharacterLevelCalls, 1);
	return true;
}

#if !UE_BUILD_SHIPPING
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRCharacterSwitchConsoleTest, "ProjectR.Character.Switch.Console",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRCharacterSwitchConsoleTest::RunTest(const FString& Parameters)
{
	IConsoleObject* Object = IConsoleManager::Get().FindConsoleObject(TEXT("ProjectR.Character"));
	IConsoleCommand* Command = Object ? Object->AsCommand() : nullptr;
	if (!TestNotNull(TEXT("Character command registered"), Command)) { return false; }

	FProjectRTestWorld World(false, AProjectRTestGameMode::StaticClass());
	auto* Mode = ProjectRCharacterSwitchTests::ConfigureMode(World.Get());
	if (!TestNotNull(TEXT("Test game mode"), Mode)) { return false; }
	Command->Execute({TEXT("Ranger")}, &World.Get(), *GLog);
	TestEqual(TEXT("Valid command restarts once"), Mode->OpenCharacterLevelCalls, 1);
	TestTrue(TEXT("Command forwards ID"), Mode->LastCharacterOptions.Equals(TEXT("Character=Ranger"), ESearchCase::CaseSensitive));

	AddExpectedMessagePlain(TEXT("Unknown character ID 'Missing'. Available IDs: Knight, Ranger"), ELogVerbosity::Warning);
	Command->Execute({TEXT("Missing")}, &World.Get(), *GLog);
	AddExpectedMessagePlain(TEXT("Usage: ProjectR.Character <CharacterID>. Available IDs: Knight, Ranger"),
		ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 2);
	Command->Execute({}, &World.Get(), *GLog);
	Command->Execute({TEXT("Knight"), TEXT("Ranger")}, &World.Get(), *GLog);
	TestEqual(TEXT("Invalid commands never restart"), Mode->OpenCharacterLevelCalls, 1);

	AddExpectedMessagePlain(TEXT("ProjectR.Character: no world"), ELogVerbosity::Warning);
	Command->Execute({TEXT("Knight")}, nullptr, *GLog);
	FProjectRTestWorld NoMode;
	if (!TestNull(TEXT("No game mode installed"), NoMode.Get().GetAuthGameMode())) { return false; }
	AddExpectedMessagePlain(TEXT("ProjectR.Character: no ProjectR game mode"), ELogVerbosity::Warning);
	Command->Execute({TEXT("Knight")}, &NoMode.Get(), *GLog);
	return true;
}
#endif
#endif
