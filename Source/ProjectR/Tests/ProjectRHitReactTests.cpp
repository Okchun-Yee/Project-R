#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AIController.h"
#include "AbilitySystem/Abilities/ProjectRAbility_BasicAttack.h"
#include "AbilitySystem/Abilities/ProjectRAbility_Dodge.h"
#include "AbilitySystem/Abilities/ProjectRAbility_HitReact.h"
#include "AbilitySystem/Abilities/ProjectRAbility_SkillTest.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "AbilitySystem/ProjectRAbilitySet.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRActionStateViewComponent.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Input/ProjectRInputRouterComponent.h"
#include "Movement/ProjectRMoveCommandComponent.h"
#include "ProjectRCharacter.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestCharacter.h"
#include "Tests/Support/ProjectRTestPlayerCharacter.h"
#include "Tests/Support/ProjectRTestWorld.h"
#include "UObject/UnrealType.h"

namespace ProjectRHitReactTests
{
using namespace ProjectRGameplayTags;

struct FFixture
{
	FProjectRTestWorld TestWorld;
	AProjectRCharacter* Player = nullptr;
	UProjectRAbilitySystemComponent* ASC = nullptr;
	UProjectRInputRouterComponent* Router = nullptr;
	FDelegateHandle EndHandle;
	int32 ReactEnds = 0;
	int32 CanceledActions = 0;

	FFixture()
	{
		// A concrete native subclass exercises the real player HandleDamaged override
		// without depending on Content assets or Blueprint defaults.
		Player = TestWorld.Get().SpawnActorDeferred<AProjectRTestPlayerCharacter>(AProjectRTestPlayerCharacter::StaticClass(), FTransform::Identity,
			nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Player) { return; }
		Player->AutoPossessAI = EAutoPossessAI::Disabled;
		Player->AutoPossessPlayer = EAutoReceiveInput::Disabled;
		FindFProperty<FFloatProperty>(AProjectRCharacterBase::StaticClass(), TEXT("DefaultMaxHealth"))->SetPropertyValue_InContainer(Player, 100.f);
		UProjectRAbilitySet* Set = NewObject<UProjectRAbilitySet>(Player);
		Set->Abilities = {
			{UProjectRAbility_BasicAttack::StaticClass(), Event_Input_BasicAttack},
			{UProjectRAbility_Dodge::StaticClass(), Event_Input_Dodge},
			{UProjectRAbility_Skill_TestA::StaticClass(), Event_Input_Skill_Q},
			{UProjectRAbility_HitReact::StaticClass(), Event_Hit_React}};
		FindFProperty<FObjectProperty>(AProjectRCharacterBase::StaticClass(), TEXT("StartupAbilitySet"))->SetObjectPropertyValue_InContainer(Player, Set);
		Player->FinishSpawning(FTransform::Identity);
		AAIController* Controller = TestWorld.Get().SpawnActor<AAIController>();
		Controller->Possess(Player);
		ASC = CastChecked<UProjectRAbilitySystemComponent>(Player->GetAbilitySystemComponent());
		Player->FindComponentByClass<UProjectRActionStateViewComponent>()->bShowDebug = false;
		Router = NewObject<UProjectRInputRouterComponent>(Controller);
		Controller->AddInstanceComponent(Router);
		Router->bShowDebug = false;
		Router->RegisterComponent();
		if (!Player->HasActorBegunPlay()) { Player->DispatchBeginPlay(); }
		if (!Controller->HasActorBegunPlay()) { Controller->DispatchBeginPlay(); }
		EndHandle = ASC->OnAbilityEnded.AddLambda([this](const FAbilityEndedData& Data)
		{
			if (Data.AbilityThatEnded->IsA<UProjectRAbility_HitReact>()) { ++ReactEnds; }
			else if (Data.bWasCancelled) { ++CanceledActions; }
		});
	}

	~FFixture()
	{
		if (ASC)
		{
			ASC->OnAbilityEnded.Remove(EndHandle);
			ASC->CancelAllAbilities();
		}
	}

	int32 Send(FGameplayTag Tag, AActor* Target = nullptr)
	{
		FGameplayEventData Payload;
		Payload.EventTag = Tag;
		Payload.Target = Target;
		return ASC->HandleGameplayEvent(Tag, &Payload);
	}

	void Damage(float Amount = 10.f)
	{
		FGameplayEffectSpecHandle Spec = ASC->MakeOutgoingSpec(UProjectRGameplayEffect_Damage::StaticClass(), 1.f, ASC->MakeEffectContext());
		check(Spec.IsValid());
		Spec.Data->SetSetByCallerMagnitude(SetByCaller_Damage, Amount);
		ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	}

	bool Has(FGameplayTag Tag) const { return ASC->HasMatchingGameplayTag(Tag); }
	float Health() const { return ASC->GetSetChecked<UProjectRAttributeSet>()->GetHealth(); }
	bool Active(UClass* Class) const { return ASC->FindAbilitySpecFromClass(Class)->IsActive(); }
	UGameplayAbility* React() const { return ASC->FindAbilitySpecFromClass(UProjectRAbility_HitReact::StaticClass())->GetPrimaryInstance(); }
};
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRHitReactInterruptTest, "ProjectR.Combat.HitReact.Interrupt", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRHitReactInterruptTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Idle"), TEXT("BasicAttack"), TEXT("Approach"), TEXT("Aiming"), TEXT("Casting"), TEXT("Moving")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRHitReactInterruptTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHitReactTests;
	FFixture F;
	if (!TestNotNull(TEXT("Concrete player fixture"), F.ASC)) { return false; }
	const bool bAttack = Parameters == TEXT("BasicAttack") || Parameters == TEXT("Approach");
	const bool bSkill = Parameters == TEXT("Aiming") || Parameters == TEXT("Casting");
	if (bAttack)
	{
		AActor* Target = nullptr;
		if (Parameters == TEXT("Approach"))
		{
			auto* Enemy = F.TestWorld.Get().SpawnActor<AProjectRTestCharacter>();
			Enemy->SetTestTeamId(FGenericTeamId(1));
			Enemy->SetActorLocation(FVector(1000.f, 0.f, 0.f));
			Target = Enemy;
		}
		TestEqual(TEXT("Attack activates"), F.Send(Event_Input_BasicAttack, Target), 1);
		TestEqual(TEXT("Correct attack phase"), F.Has(Phase_BasicAttack_Approach), Parameters == TEXT("Approach"));
	}
	if (bSkill)
	{
		TestEqual(TEXT("Skill activates"), F.Send(Event_Input_Skill_Q), 1);
		if (Parameters == TEXT("Casting")) { F.Send(Event_Input_Confirm); }
		TestTrue(TEXT("Correct skill phase"), F.Has(Parameters == TEXT("Casting") ? State_Casting : State_Aiming));
	}
	if (Parameters == TEXT("Moving"))
	{
		TestEqual(TEXT("Follow begins"), F.Player->GetMoveCommandComponent()->UpdateFollow(FVector(500.f, 0.f, 0.f)), EProjectRMoveRequestResult::Accepted);
	}
	F.Player->GetCharacterMovement()->Velocity = FVector(300.f, 0.f, 0.f);
	F.Damage();
	TestEqual(TEXT("Damage applied"), F.Health(), 90.f);
	TestTrue(TEXT("Hit react active"), F.Active(UProjectRAbility_HitReact::StaticClass()));
	TestEqual(TEXT("Exactly one hit stun tag"), F.ASC->GetTagCount(Status_HitStun), 1);
	TestEqual(TEXT("Only hit react owns move block after cancellation"), F.ASC->GetTagCount(Block_Move), 1);
	TestFalse(TEXT("Basic attack canceled"), F.Active(UProjectRAbility_BasicAttack::StaticClass()));
	TestFalse(TEXT("Skill canceled"), F.Active(UProjectRAbility_Skill_TestA::StaticClass()));
	TestEqual(TEXT("Action ended as canceled"), F.CanceledActions, bAttack || bSkill ? 1 : 0);
	TestFalse(TEXT("Approach cleared"), F.Has(Phase_BasicAttack_Approach));
	TestFalse(TEXT("Swing cleared"), F.Has(Phase_BasicAttack_Swing));
	TestEqual(TEXT("Velocity stopped immediately"), F.Player->GetCharacterMovement()->Velocity, FVector::ZeroVector);
	TestEqual(TEXT("Move state stopped"), F.Player->GetMoveCommandComponent()->GetMoveState(), EProjectRMoveState::Idle);
	TestTrue(TEXT("Pending movement input consumed"), F.Player->GetPendingMovementInputVector().IsNearlyZero());
	F.TestWorld.Advance(0.2f);
	TestTrue(TEXT("Stun held during fallback"), F.Has(Status_HitStun) && F.Has(Block_Move));
	F.TestWorld.Advance(0.3f);
	TestFalse(TEXT("Stun released"), F.Has(Status_HitStun));
	TestFalse(TEXT("Movement released"), F.Has(Block_Move));
	TestEqual(TEXT("Reaction ends once"), F.ReactEnds, 1);
	F.TestWorld.Advance(1.1f);
	TestEqual(TEXT("Old action timers cannot end reaction again"), F.ReactEnds, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRHitReactInputTest, "ProjectR.Combat.HitReact.InputIgnored", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectRHitReactInputTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHitReactTests;
	FFixture F;
	if (!TestNotNull(TEXT("Concrete player fixture"), F.ASC)) { return false; }
	F.Damage();
	for (FGameplayTag Tag : {FGameplayTag(Event_Input_BasicAttack), FGameplayTag(Event_Input_Skill_Q), FGameplayTag(Event_Input_Dodge)})
	{
		TestEqual(TEXT("Combat event blocked by stun"), F.Send(Tag), 0);
	}
	using EIntent = EProjectRInputIntent;
	for (EIntent Intent : {EIntent::Attack, EIntent::Skill_Q, EIntent::Dodge, EIntent::Move})
	{
		F.Router->HandleIntent(Intent, FVector(500.f, 0.f, 0.f));
		TestFalse(TEXT("Stun input does not enter buffer"), F.Router->GetBufferedIntent().IsSet());
		TestFalse(TEXT("Stun input does not queue movement"), F.Router->HasPendingMove());
	}
	TestEqual(TEXT("Path move rejected"), F.Player->GetMoveCommandComponent()->RequestMoveTo(FVector(500.f, 0.f, 0.f)), EProjectRMoveRequestResult::Blocked);
	TestEqual(TEXT("Held move rejected"), F.Player->GetMoveCommandComponent()->UpdateFollow(FVector(500.f, 0.f, 0.f)), EProjectRMoveRequestResult::Blocked);
	F.TestWorld.Advance(0.6f);
	TestFalse(TEXT("Rejected attack never replays"), F.Active(UProjectRAbility_BasicAttack::StaticClass()));
	TestFalse(TEXT("Rejected skill never replays"), F.Active(UProjectRAbility_Skill_TestA::StaticClass()));
	TestFalse(TEXT("Rejected dodge never replays"), F.Active(UProjectRAbility_Dodge::StaticClass()));
	TestEqual(TEXT("Fresh attack works after stun"), F.Send(Event_Input_BasicAttack), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRHitReactRestartTest, "ProjectR.Combat.HitReact.Restart", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectRHitReactRestartTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHitReactTests;
	FFixture F;
	if (!TestNotNull(TEXT("Concrete player fixture"), F.ASC)) { return false; }
	F.Damage();
	UGameplayAbility* FirstInstance = F.React();
	F.TestWorld.Advance(0.25f);
	F.Damage();
	TestEqual(TEXT("Both hits damage health"), F.Health(), 80.f);
	TestEqual(TEXT("Retrigger reuses instance"), F.React(), FirstInstance);
	TestEqual(TEXT("Old activation ended before restart"), F.ReactEnds, 1);
	TestEqual(TEXT("Restart does not accumulate stun tags"), F.ASC->GetTagCount(Status_HitStun), 1);
	TestEqual(TEXT("Restart does not accumulate move blocks"), F.ASC->GetTagCount(Block_Move), 1);
	F.TestWorld.Advance(0.2f);
	TestTrue(TEXT("Still stunned past first deadline"), F.Has(Status_HitStun) && F.Has(Block_Move));
	TestEqual(TEXT("Old delay cannot end replacement"), F.ReactEnds, 1);
	F.TestWorld.Advance(0.25f);
	TestFalse(TEXT("Second reaction releases stun"), F.Has(Status_HitStun));
	TestFalse(TEXT("Second reaction releases movement"), F.Has(Block_Move));
	TestEqual(TEXT("Replacement ends once"), F.ReactEnds, 2);
	F.TestWorld.Advance(1.1f);
	TestEqual(TEXT("Old safety tasks cannot end again"), F.ReactEnds, 2);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRHitReactGuardTest, "ProjectR.Combat.HitReact.Guards", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRHitReactGuardTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("SuperArmor"), TEXT("Invincible"), TEXT("Dodge"), TEXT("Lethal"), TEXT("Zero"), TEXT("Negative"), TEXT("Dead")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRHitReactGuardTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHitReactTests;
	FFixture F;
	if (!TestNotNull(TEXT("Concrete player fixture"), F.ASC)) { return false; }
	FGameplayTag Guard;
	if (Parameters == TEXT("SuperArmor")) { Guard = Status_SuperArmor; }
	if (Parameters == TEXT("Invincible")) { Guard = Status_Invincible; }
	if (Parameters == TEXT("Dodge")) { Guard = State_Dodge; }
	if (Parameters == TEXT("Dead")) { Guard = State_Dead; }
	if (Guard.IsValid()) { F.ASC->AddLooseGameplayTag(Guard); }
	const bool bLethal = Parameters == TEXT("Lethal");
	const float Amount = bLethal ? 100.f : Parameters == TEXT("Zero") ? 0.f : Parameters == TEXT("Negative") ? -10.f : 10.f;
	F.Damage(Amount);
	TestEqual(TEXT("Guarded damage health"), F.Health(), bLethal ? 0.f : Parameters == TEXT("SuperArmor") ? 90.f : 100.f);
	TestFalse(TEXT("No hit react"), F.Active(UProjectRAbility_HitReact::StaticClass()));
	TestFalse(TEXT("No stun"), F.Has(Status_HitStun));
	// Lethal damage runs HandleDeath, which keeps its own Block.Move; hit react must add none.
	TestEqual(TEXT("Only death blocks movement"), F.ASC->GetTagCount(Block_Move), bLethal ? 1 : 0);
	TestEqual(TEXT("No reaction ever ended"), F.ReactEnds, 0);
	if (Parameters == TEXT("SuperArmor") || Parameters == TEXT("Dead"))
	{
		TestEqual(TEXT("Guard also rejects explicit reaction event"), F.Send(Event_Hit_React), 0);
	}
	if (Parameters == TEXT("SuperArmor") || Parameters == TEXT("Invincible"))
	{
		F.ASC->RemoveLooseGameplayTag(Guard);
		F.Damage();
		TestTrue(TEXT("Reaction resumes when guard removed"), F.Has(Status_HitStun));
		TestEqual(TEXT("Damage resumes when guard removed"), F.Health(), Parameters == TEXT("SuperArmor") ? 80.f : 90.f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRHitReactNoAnimTest, "ProjectR.Combat.HitReact.MontageWithoutAnimInstance", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectRHitReactNoAnimTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHitReactTests;
	FFixture F;
	if (!TestNotNull(TEXT("Concrete player fixture"), F.ASC)) { return false; }
	UGameplayAbility* Ability = F.React();
	FindFProperty<FObjectProperty>(UProjectRAbility_HitReact::StaticClass(), TEXT("Montage"))->SetObjectPropertyValue_InContainer(Ability, NewObject<UAnimMontage>(Ability));
	FindFProperty<FFloatProperty>(UProjectRAbility_HitReact::StaticClass(), TEXT("HitReactDuration"))->SetPropertyValue_InContainer(Ability, 0.2f);
	TestNull(TEXT("Fixture has no anim instance"), F.Player->GetMesh()->GetAnimInstance());
	F.Damage();
	F.TestWorld.Advance(0.1f);
	TestTrue(TEXT("Fallback holds stun"), F.Has(Status_HitStun));
	F.TestWorld.Advance(0.2f);
	TestFalse(TEXT("Configured fallback ends stun"), F.Has(Status_HitStun));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRHitReactArmorDuringStunTest, "ProjectR.Combat.HitReact.SuperArmorDuringStun", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectRHitReactArmorDuringStunTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHitReactTests;
	FFixture F;
	if (!TestNotNull(TEXT("Concrete player fixture"), F.ASC)) { return false; }
	F.Damage();
	F.TestWorld.Advance(0.25f);
	F.ASC->AddLooseGameplayTag(Status_SuperArmor);
	F.Damage();
	TestEqual(TEXT("Armor still allows damage"), F.Health(), 80.f);
	TestEqual(TEXT("Armor prevents retrigger"), F.ReactEnds, 0);
	TestTrue(TEXT("Existing stun remains until its deadline"), F.Has(Status_HitStun));
	F.TestWorld.Advance(0.25f);
	TestFalse(TEXT("Armor hit did not extend stun"), F.Has(Status_HitStun));
	TestEqual(TEXT("Original reaction ends once"), F.ReactEnds, 1);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRHitReactCleanupTest, "ProjectR.Combat.HitReact.Cleanup", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRHitReactCleanupTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Cancel"), TEXT("Death")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRHitReactCleanupTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHitReactTests;
	FFixture F;
	if (!TestNotNull(TEXT("Concrete player fixture"), F.ASC)) { return false; }
	F.Damage();
	if (Parameters == TEXT("Death")) { F.Damage(100.f); }
	else { F.ASC->CancelAllAbilities(); }
	TestFalse(TEXT("Hit react canceled"), F.Active(UProjectRAbility_HitReact::StaticClass()));
	TestFalse(TEXT("Stun cleaned up"), F.Has(Status_HitStun));
	TestEqual(TEXT("Reaction move block cleaned up; death keeps its own"), F.ASC->GetTagCount(Block_Move), Parameters == TEXT("Death") ? 1 : 0);
	TestEqual(TEXT("One end"), F.ReactEnds, 1);
	F.TestWorld.Advance(1.6f);
	TestEqual(TEXT("Canceled tasks never fire another end"), F.ReactEnds, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRHitReactSlotTest, "ProjectR.Combat.HitReact.AbilitySetValidation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectRHitReactSlotTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHitReactTests;
	FFixture F;
	if (!TestNotNull(TEXT("Concrete player fixture"), F.ASC)) { return false; }
	TestTrue(TEXT("Non-input reaction slot granted"), F.ASC->HasAbilityForTriggerEvent(Event_Hit_React));
	UProjectRAbilitySet* Set = NewObject<UProjectRAbilitySet>();
	Set->Abilities = {{UProjectRAbility_HitReact::StaticClass(), Event_Hit_React}};
	AddExpectedError(TEXT("Ability set duplicate slot trigger"), EAutomationExpectedErrorFlags::Contains, 1);
	TestEqual(TEXT("Duplicate reaction slot rejected"), Set->GiveToAbilitySystem(*F.ASC), 0);
	Set->Abilities = {{nullptr, Event_Hit_React}};
	AddExpectedError(TEXT("Ability set entry missing class"), EAutomationExpectedErrorFlags::Contains, 1);
	TestEqual(TEXT("Missing reaction class rejected"), Set->GiveToAbilitySystem(*F.ASC), 0);
	TestEqual(TEXT("Original reaction still triggers once"), F.Send(Event_Hit_React), 1);
	return true;
}
#endif
