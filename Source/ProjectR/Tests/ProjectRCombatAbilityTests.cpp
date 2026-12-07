#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AbilitySystem/ProjectRAbilitySet.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/Abilities/ProjectRAbility_BasicAttack.h"
#include "AbilitySystem/Abilities/ProjectRAbility_Dodge.h"
#include "AbilitySystem/Abilities/ProjectRAbility_SkillTest.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "CoreGlobals.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "ProjectRGameplayTags.h"

namespace ProjectRCombatTests
{
using namespace ProjectRGameplayTags;

struct FEndRecord
{
	FName AbilityClass;
	bool bCanceled;
	int32 MoveCount;
	int32 PhaseCount;
};

struct FFixture
{
	UWorld& World;
	UProjectRAbilitySystemComponent& ASC;
	TArray<FEndRecord> Ends;
	FDelegateHandle EndHandle;
	int32 Granted = 0;

	static UWorld& CreateWorld()
	{
		const UWorld::InitializationValues Values = UWorld::InitializationValues()
			.AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false)
			.CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false);
		UWorld* Result = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(Result);
		Result->InitializeActorsForPlay(FURL());
		Result->BeginPlay();
		return *Result;
	}

	static UProjectRAbilitySystemComponent& CreateASC(UWorld& InWorld)
	{
		AActor* Actor = InWorld.SpawnActor<AActor>();
		UProjectRAbilitySystemComponent* Component = NewObject<UProjectRAbilitySystemComponent>(Actor);
		Actor->AddInstanceComponent(Component);
		Component->RegisterComponent();
		// A mapless world has no game mode to dispatch BeginPlay for its actors.
		if (!Actor->HasActorBegunPlay()) { Actor->DispatchBeginPlay(); }
		Component->InitAbilityActorInfo(Actor, Actor);
		return *Component;
	}

	FFixture() : World(CreateWorld()), ASC(CreateASC(World))
	{
		UProjectRAbilitySet* Set = NewObject<UProjectRAbilitySet>();
		Set->Abilities = {
			{UProjectRAbility_BasicAttack::StaticClass(), Event_Input_BasicAttack},
			{UProjectRAbility_Dodge::StaticClass(), Event_Input_Dodge},
			{UProjectRAbility_Skill_TestA::StaticClass(), Event_Input_Skill_Q},
			{UProjectRAbility_Skill_TestB::StaticClass(), Event_Input_Skill_W}};
		TArray<FGameplayAbilitySpecHandle> Handles;
		Granted = Set->GiveToAbilitySystem(ASC, &Handles);
		check(Handles.Num() == Granted);
		EndHandle = ASC.OnAbilityEnded.AddLambda([this](const FAbilityEndedData& Data)
		{
			Ends.Add({Data.AbilityThatEnded->GetClass()->GetFName(), Data.bWasCancelled,
				ASC.GetTagCount(Block_Move), ASC.GetTagCount(FGameplayTag::RequestGameplayTag(TEXT("Phase")))});
		});
	}

	~FFixture()
	{
		ASC.OnAbilityEnded.Remove(EndHandle);
		ASC.CancelAllAbilities();
		GEngine->DestroyWorldContext(&World);
		World.DestroyWorld(false);
	}

	int32 Send(FGameplayTag Tag, FGameplayEventData Data = FGameplayEventData())
	{
		Data.EventTag = Tag;
		return ASC.HandleGameplayEvent(Tag, &Data);
	}

	void Advance(float Seconds = 0.7f)
	{
		for (int32 Step = 0; Step < FMath::CeilToInt(Seconds / 0.01f); ++Step)
		{
			// TimerManager ticks once per engine frame; these steps run synchronously.
			// Keep the global frame counter moving forward across tests.
			++GFrameCounter;
			World.Tick(LEVELTICK_All, 0.01f);
		}
	}

	int32 ActiveCount() const
	{
		int32 Count = 0;
		for (const FGameplayAbilitySpec& Spec : ASC.GetActivatableAbilities()) { Count += Spec.IsActive() ? 1 : 0; }
		return Count;
	}

	bool Active(UClass* Class) const
	{
		for (const FGameplayAbilitySpec& Spec : ASC.GetActivatableAbilities())
		{
			if (Spec.Ability->GetClass() == Class) { return Spec.IsActive(); }
		}
		return false;
	}

	UProjectRAbility_Skill_TestA* SkillA() const
	{
		for (const FGameplayAbilitySpec& Spec : ASC.GetActivatableAbilities())
		{
			if (Spec.Ability->GetClass() == UProjectRAbility_Skill_TestA::StaticClass())
			{
				return Cast<UProjectRAbility_Skill_TestA>(Spec.GetPrimaryInstance());
			}
		}
		return nullptr;
	}

	int32 StateCount() const
	{
		FGameplayTagContainer Tags;
		ASC.GetOwnedGameplayTags(Tags);
		int32 Count = 0;
		for (FGameplayTag Tag : Tags)
		{
			if (Tag.ToString().StartsWith(TEXT("State."))) { ++Count; }
		}
		return Count;
	}
};
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRCombatAbilitiesTest, "ProjectR.Combat.Abilities", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRCombatAbilitiesTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	const TArray<FString> Cases = {
		TEXT("IdleBasicAttack"), TEXT("IdleSkill"), TEXT("IdleDodge"),
		TEXT("BasicToSkill"), TEXT("BasicToDodge"), TEXT("AimingToDodge"), TEXT("CastingToDodge"),
		TEXT("RejectBasicToBasic"), TEXT("RejectCastingToBasic"), TEXT("RejectCastingToSkill"),
		TEXT("RejectDodgeToBasic"), TEXT("RejectDodgeToSkill"), TEXT("RejectDodgeToDodge"), TEXT("RejectAimingToBasic"),
		TEXT("BlockMove"), TEXT("MoveRequested"), TEXT("AttackReleased"), TEXT("Confirm"), TEXT("Cancel"), TEXT("HitStun"),
		TEXT("SlotSwitch"), TEXT("SameSlot"), TEXT("NoSelfCancel"), TEXT("EmptySlot"), TEXT("TriggerIsolation"),
		TEXT("Payload"), TEXT("InFlightReturn"), TEXT("CleanupFinished"), TEXT("CleanupCanceled"),
		TEXT("ValidationParent"), TEXT("ValidationDuplicate"), TEXT("ValidationMissingClass"),
		TEXT("CastingIgnoresInput"), TEXT("ReactivationResetsState")};
	OutBeautifiedNames.Append(Cases);
	OutTestCommands.Append(Cases);
}

bool FProjectRCombatAbilitiesTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRCombatTests;
	FFixture F;
	TestEqual(TEXT("Four abilities granted"), F.Granted, 4);
	auto State = [this, &F](FGameplayTag Tag, bool bMove, bool bSwing = false)
	{
		TestTrue(TEXT("Expected state present"), F.ASC.HasMatchingGameplayTag(Tag));
		TestEqual(TEXT("One active spec"), F.ActiveCount(), 1);
		TestEqual(TEXT("One state tag"), F.StateCount(), 1);
		TestEqual(TEXT("Movement block matches phase"), F.ASC.HasMatchingGameplayTag(Block_Move), bMove);
		TestEqual(TEXT("Swing matches phase"), F.ASC.HasMatchingGameplayTag(Phase_BasicAttack_Swing), bSwing);
	};
	auto Ended = [this, &F](UClass* Class, bool bCanceled)
	{
		TestFalse(TEXT("Previous spec inactive"), F.Active(Class));
		if (TestTrue(TEXT("End recorded"), !F.Ends.IsEmpty()))
		{
			TestEqual(TEXT("Ended class"), F.Ends.Last().AbilityClass, Class->GetFName());
			TestEqual(TEXT("Cancellation flag"), F.Ends.Last().bCanceled, bCanceled);
		}
	};
	auto Clear = [this, &F]()
	{
		TestEqual(TEXT("No active abilities"), F.ActiveCount(), 0);
		TestEqual(TEXT("No state tags"), F.StateCount(), 0);
		TestEqual(TEXT("No movement block"), F.ASC.GetTagCount(Block_Move), 0);
		TestEqual(TEXT("No phase tags"), F.ASC.GetTagCount(FGameplayTag::RequestGameplayTag(TEXT("Phase"))), 0);
	};
	auto Start = [this, &F](FGameplayTag Slot)
	{
		TestEqual(TEXT("Slot activates once"), F.Send(Slot), 1);
	};
	if (Parameters.StartsWith(TEXT("Idle")))
	{
		const bool bBasic = Parameters == TEXT("IdleBasicAttack");
		const bool bSkill = Parameters == TEXT("IdleSkill");
		Start(bBasic ? FGameplayTag(Event_Input_BasicAttack) : bSkill ? FGameplayTag(Event_Input_Skill_Q) : FGameplayTag(Event_Input_Dodge));
		State(bBasic ? FGameplayTag(State_BasicAttack) : bSkill ? FGameplayTag(State_Aiming) : FGameplayTag(State_Dodge), !bSkill, bBasic);
		if (bSkill) { F.Send(Event_Input_Confirm); State(State_Casting, true); }
		F.Advance();
		Ended(bBasic ? UProjectRAbility_BasicAttack::StaticClass() : bSkill ? UProjectRAbility_Skill_TestA::StaticClass() : UProjectRAbility_Dodge::StaticClass(), false);
		Clear();
	}
	else if (Parameters == TEXT("BasicToSkill") || Parameters == TEXT("BasicToDodge") || Parameters == TEXT("AimingToDodge") || Parameters == TEXT("CastingToDodge") || Parameters == TEXT("SlotSwitch"))
	{
		const bool bBasic = Parameters.StartsWith(TEXT("Basic"));
		const bool bToSkill = Parameters == TEXT("BasicToSkill") || Parameters == TEXT("SlotSwitch");
		Start(bBasic ? FGameplayTag(Event_Input_BasicAttack) : FGameplayTag(Event_Input_Skill_Q));
		if (Parameters == TEXT("CastingToDodge")) { F.Send(Event_Input_Confirm); }
		Start(Parameters == TEXT("SlotSwitch") ? FGameplayTag(Event_Input_Skill_W) : bToSkill ? FGameplayTag(Event_Input_Skill_Q) : FGameplayTag(Event_Input_Dodge));
		Ended(bBasic ? UProjectRAbility_BasicAttack::StaticClass() : UProjectRAbility_Skill_TestA::StaticClass(), true);
		State(bToSkill ? FGameplayTag(State_Aiming) : FGameplayTag(State_Dodge), !bToSkill);
		if (Parameters == TEXT("SlotSwitch")) { TestTrue(TEXT("TestB owns new aiming state"), F.Active(UProjectRAbility_Skill_TestB::StaticClass())); }
	}
	else if (Parameters.StartsWith(TEXT("Reject")) || Parameters == TEXT("SameSlot"))
	{
		const bool bDodge = Parameters.StartsWith(TEXT("RejectDodge"));
		const bool bCasting = Parameters.StartsWith(TEXT("RejectCasting"));
		const bool bBasic = Parameters == TEXT("RejectBasicToBasic");
		Start(bDodge ? FGameplayTag(Event_Input_Dodge) : bBasic ? FGameplayTag(Event_Input_BasicAttack) : FGameplayTag(Event_Input_Skill_Q));
		if (bCasting) { F.Send(Event_Input_Confirm); }
		const FGameplayTag Slot = Parameters == TEXT("SameSlot") ? FGameplayTag(Event_Input_Skill_Q) : Parameters.EndsWith(TEXT("Skill")) ? FGameplayTag(Event_Input_Skill_W) : Parameters.EndsWith(TEXT("ToDodge")) ? FGameplayTag(Event_Input_Dodge) : FGameplayTag(Event_Input_BasicAttack);
		TestEqual(TEXT("Blocked or active-slot input rejected"), F.Send(Slot), 0);
		TestTrue(TEXT("No ability ended"), F.Ends.IsEmpty());
		State(bDodge ? FGameplayTag(State_Dodge) : bBasic ? FGameplayTag(State_BasicAttack) : bCasting ? FGameplayTag(State_Casting) : FGameplayTag(State_Aiming), bDodge || bBasic || bCasting, bBasic);
	}
	else if (Parameters == TEXT("BlockMove"))
	{
		Start(Event_Input_BasicAttack); State(State_BasicAttack, true, true); F.Advance();
		Start(Event_Input_Skill_Q); State(State_Aiming, false);
		F.Send(Event_Input_Confirm); State(State_Casting, true); F.Advance();
		Start(Event_Input_Dodge); State(State_Dodge, true); F.Advance(); Clear();
	}
	else if (Parameters == TEXT("MoveRequested") || Parameters == TEXT("AttackReleased") || Parameters == TEXT("CleanupFinished") || Parameters == TEXT("CleanupCanceled"))
	{
		Start(Event_Input_BasicAttack);
		if (Parameters == TEXT("MoveRequested") || Parameters == TEXT("AttackReleased"))
		{
			TestEqual(TEXT("In-flight event activates no spec"), F.Send(Parameters == TEXT("MoveRequested") ? FGameplayTag(Event_Input_MoveRequested) : FGameplayTag(Event_Input_AttackReleased)), 0);
			State(State_BasicAttack, true, true);
		}
		const bool bCanceled = Parameters == TEXT("CleanupCanceled");
		if (bCanceled) { Start(Event_Input_Skill_Q); } else { F.Advance(); }
		Ended(UProjectRAbility_BasicAttack::StaticClass(), bCanceled);
		if (!F.Ends.IsEmpty())
		{
			TestEqual(TEXT("Move cleared before end notification"), F.Ends.Last().MoveCount, 0);
			TestEqual(TEXT("Phase cleared before end notification"), F.Ends.Last().PhaseCount, 0);
		}
		if (bCanceled) { State(State_Aiming, false); } else { Clear(); }
		// Advance beyond the canceled ability's safety timer to detect surviving tasks.
		F.Advance(2.f);
		TestEqual(TEXT("Only one end notification"), F.Ends.Num(), 1);
	}
	else if (Parameters == TEXT("Confirm") || Parameters == TEXT("Cancel") || Parameters == TEXT("InFlightReturn") || Parameters == TEXT("CastingIgnoresInput") || Parameters == TEXT("ReactivationResetsState"))
	{
		Start(Event_Input_Skill_Q);
		UProjectRAbility_Skill_TestA* Skill = F.SkillA();
		if (TestNotNull(TEXT("Skill instance"), Skill))
		{
			TestFalse(TEXT("Not committed while aiming"), Skill->WasCommittedThisActivation());
			const bool bCancel = Parameters == TEXT("Cancel");
			TestEqual(TEXT("In-flight event returns zero"), F.Send(bCancel ? FGameplayTag(Event_Input_Cancel) : FGameplayTag(Event_Input_Confirm)), 0);
			TestEqual(TEXT("Commit matches confirm"), Skill->WasCommittedThisActivation(), !bCancel);
			if (!bCancel)
			{
				State(State_Casting, true);
				if (Parameters == TEXT("CastingIgnoresInput"))
				{
					F.Send(Event_Input_Confirm); F.Send(Event_Input_Cancel);
					State(State_Casting, true); TestTrue(TEXT("Casting not ended by input"), F.Ends.IsEmpty());
				}
				F.Advance();
			}
			Ended(UProjectRAbility_Skill_TestA::StaticClass(), false); Clear();
			if (Parameters == TEXT("ReactivationResetsState"))
			{
				Start(Event_Input_Skill_Q);
				TestFalse(TEXT("Commit reset on reused instance"), Skill->WasCommittedThisActivation());
				F.Send(Event_Input_Cancel); Clear();
			}
		}
	}
	else if (Parameters == TEXT("HitStun"))
	{
		F.ASC.AddLooseGameplayTag(Status_HitStun);
		TestEqual(TEXT("Hit stun blocks dodge"), F.Send(Event_Input_Dodge), 0);
		Clear(); F.ASC.RemoveLooseGameplayTag(Status_HitStun);
	}
	else if (Parameters == TEXT("EmptySlot"))
	{
		TestFalse(TEXT("E has no spec"), F.ASC.HasAbilityForTriggerEvent(Event_Input_Skill_E));
		TestTrue(TEXT("Q has a spec"), F.ASC.HasAbilityForTriggerEvent(Event_Input_Skill_Q));
		TestEqual(TEXT("Empty slot activates nothing"), F.Send(Event_Input_Skill_E), 0); Clear();
	}
	else if (Parameters == TEXT("NoSelfCancel") || Parameters == TEXT("TriggerIsolation") || Parameters == TEXT("Payload"))
	{
		FGameplayEventData Data;
		const FVector Click(123.f, -456.f, 78.f);
		if (Parameters == TEXT("Payload"))
		{
			FGameplayAbilityTargetData_LocationInfo* Location = new FGameplayAbilityTargetData_LocationInfo();
			Location->TargetLocation.LocationType = EGameplayAbilityTargetingLocationType::LiteralTransform;
			Location->TargetLocation.LiteralTransform.SetLocation(Click);
			Data.TargetData.Add(Location);
		}
		TestEqual(TEXT("Q activates exactly one spec"), F.Send(Event_Input_Skill_Q, Data), 1);
		State(State_Aiming, false);
		TestTrue(TEXT("Only TestA active"), F.Active(UProjectRAbility_Skill_TestA::StaticClass()));
		TestFalse(TEXT("TestB inactive"), F.Active(UProjectRAbility_Skill_TestB::StaticClass()));
		TestTrue(TEXT("No self cancel"), F.Ends.IsEmpty());
		if (Parameters == TEXT("Payload"))
		{
			UProjectRAbility_Skill_TestA* Skill = F.SkillA();
			if (TestNotNull(TEXT("Payload instance"), Skill))
			{
				const FGameplayAbilityTargetData* Target = Skill->GetActivationEventData().TargetData.Get(0);
				if (TestNotNull(TEXT("Copied target data"), Target)) { TestEqual(TEXT("Click location preserved"), Target->GetEndPoint(), Click); }
				F.Send(Event_Input_Cancel); Start(Event_Input_Skill_Q);
				TestEqual(TEXT("Payload reset on reused instance"), Skill->GetActivationEventData().TargetData.Num(), 0);
			}
		}
	}
	else if (Parameters.StartsWith(TEXT("Validation")))
	{
		UProjectRAbilitySet* Invalid = NewObject<UProjectRAbilitySet>();
		const bool bParent = Parameters == TEXT("ValidationParent");
		const bool bMissing = Parameters == TEXT("ValidationMissingClass");
		FProjectRAbilitySetEntry Entry;
		if (!bMissing) { Entry.AbilityClass = UProjectRAbility_Skill_TestA::StaticClass(); }
		Entry.TriggerEventTag = bParent ? FGameplayTag::RequestGameplayTag(TEXT("Event.Input.Skill")) : FGameplayTag(Event_Input_Skill_Q);
		Invalid->Abilities.Add(Entry);
		AddExpectedError(bParent ? TEXT("Ability set invalid slot trigger") : bMissing ? TEXT("Ability set entry missing class") : TEXT("Ability set duplicate slot trigger"), EAutomationExpectedErrorFlags::Contains, 1);
		TestEqual(TEXT("Invalid entry skipped"), Invalid->GiveToAbilitySystem(F.ASC), 0);
		TestEqual(TEXT("Original grants preserved"), F.ASC.GetActivatableAbilities().Num(), 4); Clear();
	}
	else { AddError(TEXT("Unknown combat ability case")); }
	TestTrue(TEXT("At most one state remains at case end"), F.StateCount() <= 1);
	return true;
}
#endif
