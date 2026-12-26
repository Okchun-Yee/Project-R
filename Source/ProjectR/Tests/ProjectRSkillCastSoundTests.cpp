#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include <atomic>
#include "AIController.h"
#include "AbilitySystem/Abilities/ProjectRAbility_Dodge.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "AbilitySystem/ProjectRAbilitySet.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/OutputDevice.h"
#include "Misc/OutputDeviceRedirector.h"
#include "Components/AudioComponent.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestCharacter.h"
#include "Tests/Support/ProjectRTestSkills.h"
#include "Tests/Support/ProjectRTestWorld.h"
#include "UObject/UnrealType.h"

namespace ProjectRSkillCastSoundTests
{
using namespace ProjectRGameplayTags;

void SetFloat(UObject* Object, const TCHAR* Name, float Value)
{
	FindFProperty<FFloatProperty>(Object->GetClass(), Name)->SetPropertyValue_InContainer(Object, Value);
}

FObjectPropertyBase* CastComponentProperty()
{
	return FindFProperty<FObjectPropertyBase>(UProjectRAbility_Skill::StaticClass(), TEXT("ActiveCastSound"));
}

template <typename TSkill = UProjectRAbility_CastSound_Test>
struct TFixture
{
	FProjectRTestWorld TestWorld{true};
	AProjectRTestCharacter* Character;
	UProjectRAbilitySystemComponent* ASC;
	TSkill* Skill;
	FProjectRSkillRow* Values;
	FGameplayAbilitySpecHandle Handle;

	TFixture()
	{
		Character = Spawn();
		ASC = CastChecked<UProjectRAbilitySystemComponent>(Character->GetAbilitySystemComponent());
		auto* Set = NewObject<UProjectRAbilitySet>(Character);
		Set->Abilities = {{TSkill::StaticClass(), Event_Input_Skill_E},
			{UProjectRAbility_Dodge::StaticClass(), Event_Input_Dodge}};
		Set->GiveToAbilitySystem(*ASC);
		auto* Spec = ASC->FindAbilitySpecFromClass(TSkill::StaticClass());
		Handle = Spec->Handle;
		Skill = CastChecked<TSkill>(Spec->GetPrimaryInstance());
		auto* Table = NewObject<UDataTable>(Skill);
		Table->RowStruct = FProjectRSkillRow::StaticStruct();
		Table->AddRow(TEXT("Test"), FProjectRSkillRow());
		Values = Table->FindRow<FProjectRSkillRow>(TEXT("Test"), TEXT("Test"));
		auto* Row = FindFProperty<FStructProperty>(Skill->GetClass(), TEXT("SkillRow"))->ContainerPtrToValuePtr<FDataTableRowHandle>(Skill);
		Row->DataTable = Table;
		Row->RowName = TEXT("Test");
		*FindFProperty<FStructProperty>(Skill->GetClass(), TEXT("CooldownTag"))->ContainerPtrToValuePtr<FGameplayTag>(Skill) = Cooldown_Skill_E;
		SetFloat(Skill, TEXT("CastDuration"), 0.5f);
		TestWorld.Advance(0.01f);
	}

	~TFixture() { ASC->CancelAllAbilities(); }

	AProjectRTestCharacter* Spawn()
	{
		const FTransform Transform = FTransform::Identity;
		auto* Result = TestWorld.Get().SpawnActorDeferred<AProjectRTestCharacter>(
			AProjectRTestCharacter::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		Result->AutoPossessAI = EAutoPossessAI::Disabled;
		FindFProperty<FObjectPropertyBase>(Result->GetClass(), TEXT("StartupAbilitySet"))->SetObjectPropertyValue_InContainer(
			Result, NewObject<UProjectRAbilitySet>(Result));
		Result->FinishSpawning(Transform);
		Result->SetTestTeamId(FGenericTeamId(0));
		TestWorld.Get().SpawnActor<AAIController>()->Possess(Result);
		// Mapless worlds do not dispatch BeginPlay; components need it to tick.
		if (!Result->HasActorBegunPlay()) { Result->DispatchBeginPlay(); }
		Result->GetCharacterMovement()->GravityScale = 0.f;
		Result->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
		return Result;
	}

	void Send(FGameplayTag Tag)
	{
		FGameplayEventData Payload;
		Payload.EventTag = Tag;
		ASC->HandleGameplayEvent(Tag, &Payload);
	}

	UObject* ActiveSound() const
	{
		return CastComponentProperty()->GetObjectPropertyValue_InContainer(Skill);
	}

	UAudioComponent* InjectSound()
	{
		auto* Component = NewObject<UAudioComponent>(Character);
		Component->SetAutoActivate(false);
		Character->AddInstanceComponent(Component);
		Component->RegisterComponent();
		CastComponentProperty()->SetObjectPropertyValue_InContainer(Skill, Component);
		return Component;
	}

	void Damage(float Amount)
	{
		FGameplayEffectSpec Spec(GetDefault<UProjectRGameplayEffect_Damage>(), ASC->MakeEffectContext(), 1.f);
		Spec.SetSetByCallerMagnitude(SetByCaller_Damage, Amount);
		ASC->ApplyGameplayEffectSpecToSelf(Spec);
	}
};

struct FWarningCounter : FOutputDevice
{
	std::atomic<int32> Count{0};
	FWarningCounter() { GLog->Flush(); GLog->AddOutputDevice(this); }
	~FWarningCounter() { GLog->Flush(); GLog->RemoveOutputDevice(this); }
	int32 GetCount() const { GLog->Flush(); return Count.load(std::memory_order_relaxed); }
	virtual void Serialize(const TCHAR*, ELogVerbosity::Type Verbosity, const FName&) override
	{
		if (Verbosity == ELogVerbosity::Warning || Verbosity == ELogVerbosity::Error)
		{
			Count.fetch_add(1, std::memory_order_relaxed);
		}
	}
};
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRSkillCastSoundConfirmTest, "ProjectR.Combat.SkillCastSound.Confirm", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRSkillCastSoundConfirmTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Confirmed"), TEXT("AimCanceled"), TEXT("CommitFailed"), TEXT("SelfCast")};
	Names.Append(Cases); Commands.Append(Cases);
}
bool FProjectRSkillCastSoundConfirmTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillCastSoundTests;
	TFixture<> F;
	if (Parameters == TEXT("SelfCast"))
	{
		FindFProperty<FBoolProperty>(F.Skill->GetClass(), TEXT("bCastOnActivate"))->SetPropertyValue_InContainer(F.Skill, true);
		F.Send(Event_Input_Skill_E);
	}
	else
	{
		F.Send(Event_Input_Skill_E);
		TestTrue(TEXT("Aiming is active"), F.Skill->IsActive());
		TestEqual(TEXT("No cast while aiming"), F.Skill->PlayCalls, 0);
		if (Parameters == TEXT("AimCanceled")) { F.Send(Event_Input_Cancel); }
		else
		{
			if (Parameters == TEXT("CommitFailed"))
			{
				F.Values->Cooldown = 5.f;
				F.ASC->AddLooseGameplayTag(Cooldown_Skill_E);
				AddExpectedError(TEXT("Ability failed ProjectRAbility_CastSound_Test: Commit failed"), EAutomationExpectedErrorFlags::Contains, 1);
			}
			F.Send(Event_Input_Confirm);
		}
	}
	const bool bCast = Parameters == TEXT("Confirmed") || Parameters == TEXT("SelfCast");
	TestEqual(TEXT("Only successful confirmation plays cast sound"), F.Skill->PlayCalls, bCast ? 1 : 0);
	TestEqual(TEXT("Ability remains active only for committed casts"), F.Skill->IsActive(), bCast);
	if (bCast)
	{
		F.Send(Event_Input_Confirm);
		TestEqual(TEXT("Repeated confirm cannot replay sound"), F.Skill->PlayCalls, 1);
	}
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRSkillCastSoundCleanupTest, "ProjectR.Combat.SkillCastSound.Cleanup", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRSkillCastSoundCleanupTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Finish"), TEXT("Dodge"), TEXT("Cancel"), TEXT("Death"), TEXT("DestroyedComponent"), TEXT("Reset")};
	Names.Append(Cases); Commands.Append(Cases);
}
bool FProjectRSkillCastSoundCleanupTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillCastSoundTests;
	TFixture<> F;
	if (!TestNotNull(TEXT("Cast sound property"), CastComponentProperty())) { return false; }
	F.Send(Event_Input_Skill_E);
	F.Send(Event_Input_Confirm);
	if (!TestTrue(TEXT("Cast started"), F.Skill->IsActive())) { return false; }
	if (Parameters == TEXT("Reset")) { F.ASC->CancelAbilityHandle(F.Handle); }

	auto* Component = F.InjectSound();
	TestTrue(TEXT("Injected sound is stored"), F.ActiveSound() == Component);
	// Reset and play both stop any previous sound. Count only the cleanup under test.
	const int32 Stops = F.Skill->StopCalls;
	if (Parameters == TEXT("Finish")) { F.TestWorld.Advance(0.6f); }
	else if (Parameters == TEXT("Dodge")) { F.Send(Event_Input_Dodge); }
	else if (Parameters == TEXT("Death")) { F.Damage(1000.f); }
	else if (Parameters == TEXT("Reset")) { F.Send(Event_Input_Skill_E); }
	else
	{
		if (Parameters == TEXT("DestroyedComponent"))
		{
			Component->DestroyComponent();
			TestFalse(TEXT("Injected component destroyed"), IsValid(Component));
		}
		else { SetFloat(F.Skill, TEXT("CastSoundFadeOut"), 0.f); }
		F.ASC->CancelAbilityHandle(F.Handle);
	}
	TestEqual(TEXT("Only reset leaves a new activation aiming"), F.Skill->IsActive(), Parameters == TEXT("Reset"));
	TestTrue(TEXT("Cleanup calls stop"), F.Skill->StopCalls > Stops);
	TestNull(TEXT("Cleanup releases the component"), F.ActiveSound());
	F.Skill->TestStopCastSound();
	F.Skill->TestStopCastSound();
	TestNull(TEXT("Repeated stop is safe"), F.ActiveSound());
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRSkillCastSoundGuardTest, "ProjectR.Combat.SkillCastSound.ShieldRaise", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRSkillCastSoundGuardTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Duration"), TEXT("Dodge")};
	Names.Append(Cases); Commands.Append(Cases);
}
bool FProjectRSkillCastSoundGuardTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillCastSoundTests;
	TFixture<UProjectRAbility_GuardCastSound_Test> F;
	SetFloat(F.Skill, TEXT("GuardDuration"), 1.f);
	F.Send(Event_Input_Skill_E);
	TestEqual(TEXT("Shield Raise plays on activation"), F.Skill->PlayCalls, 1);
	auto* Component = F.InjectSound();
	const int32 Stops = F.Skill->StopCalls;
	F.TestWorld.Advance(0.6f);
	TestTrue(TEXT("Guard outlasts fallback cast duration"), F.Skill->IsActive());
	TestEqual(TEXT("No stop during guard"), F.Skill->StopCalls, Stops);
	TestTrue(TEXT("Guard retains sound"), F.ActiveSound() == Component);
	if (Parameters == TEXT("Dodge")) { F.Send(Event_Input_Dodge); }
	else { F.TestWorld.Advance(0.5f); }
	TestFalse(TEXT("Guard ended"), F.Skill->IsActive());
	TestEqual(TEXT("Guard played sound once"), F.Skill->PlayCalls, 1);
	TestTrue(TEXT("Guard end stops sound"), F.Skill->StopCalls > Stops);
	TestNull(TEXT("Guard releases sound"), F.ActiveSound());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRSkillCastSoundDefaultsTest, "ProjectR.Combat.SkillCastSound.Defaults", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRSkillCastSoundDefaultsTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillCastSoundTests;
	TFixture<> F;
	TestEqual(TEXT("Default fade in seconds"), FindFProperty<FFloatProperty>(F.Skill->GetClass(),
		TEXT("CastSoundFadeOut"))->GetPropertyValue_InContainer(F.Skill), 0.1f);
	TestNull(TEXT("Cast sound defaults to empty"), FindFProperty<FObjectPropertyBase>(F.Skill->GetClass(),
		TEXT("CastSound"))->GetObjectPropertyValue_InContainer(F.Skill));
	TInlineComponentArray<UAudioComponent*> Before(F.Character);
	FWarningCounter Warnings;
	F.Send(Event_Input_Skill_E);
	F.Send(Event_Input_Confirm);
	TestEqual(TEXT("Empty slot reached play hook"), F.Skill->PlayCalls, 1);
	TestNull(TEXT("Empty slot creates no component"), F.ActiveSound());
	TInlineComponentArray<UAudioComponent*> After(F.Character);
	TestEqual(TEXT("No audio component added"), After.Num(), Before.Num());
	F.TestWorld.Advance(0.6f);
	TestFalse(TEXT("Cast finishes normally"), F.Skill->IsActive());
	TestEqual(TEXT("Empty slot produces no warnings"), Warnings.GetCount(), 0);
	return true;
}
#endif
