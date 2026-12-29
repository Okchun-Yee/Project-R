#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AIController.h"
#include "AbilitySystem/Abilities/ProjectRAbility_Dodge.h"
#include "AbilitySystem/Abilities/ProjectRAbility_HitReact.h"
#include "AbilitySystem/Abilities/ProjectRAbility_SkillMultiHit.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "AbilitySystem/ProjectRAbilitySet.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRActionStateViewComponent.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "Combat/ProjectRHitFeedback.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Input/ProjectRInputRouterComponent.h"
#include "Movement/ProjectRMoveCommandComponent.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestCharacter.h"
#include "Tests/Support/ProjectRTestWorld.h"
#include "UObject/UnrealType.h"

namespace ProjectRSkillMultiHitTests
{
using namespace ProjectRGameplayTags;

struct FFixture
{
	FProjectRTestWorld World{true};
	AProjectRTestCharacter* Caster;
	UProjectRAbilitySystemComponent* ASC;
	UProjectRAbility_SkillMultiHit* Skill;
	FGameplayAbilitySpecHandle Handle;
	bool bFinished = false;
	FDelegateHandle EndHandle;

	FFixture()
	{
		Caster = Spawn(FVector::ZeroVector, 0);
		ASC = CastChecked<UProjectRAbilitySystemComponent>(Caster->GetAbilitySystemComponent());
		auto* Set = NewObject<UProjectRAbilitySet>(Caster);
		Set->Abilities = {
			{UProjectRAbility_SkillMultiHit::StaticClass(), Event_Input_Skill_W},
			{UProjectRAbility_Dodge::StaticClass(), Event_Input_Dodge}};
		Set->GiveToAbilitySystem(*ASC);
		auto* Spec = ASC->FindAbilitySpecFromClass(UProjectRAbility_SkillMultiHit::StaticClass());
		Handle = Spec->Handle;
		Skill = CastChecked<UProjectRAbility_SkillMultiHit>(Spec->GetPrimaryInstance());
		FProjectRSkillRow Values;
		Values.Range = 300.f;
		Values.Angle = 360.f;
		Values.Damage = 10.f;
		SetRow(TEXT("SkillRow"), Values);
		FProjectRHitFeedbackRow Feedback;
		Feedback.HitStopTime = 0.1f;
		SetRow(TEXT("HitFeedback"), Feedback);
		EndHandle = ASC->OnAbilityEnded.AddLambda([this](const FAbilityEndedData& Data)
		{
			if (Data.AbilityThatEnded == Skill) { bFinished = !Data.bWasCancelled; }
		});
		World.Advance(0.01f);
	}

	~FFixture()
	{
		ASC->OnAbilityEnded.Remove(EndHandle);
		ASC->CancelAllAbilities();
	}

	template<typename T>
	void SetRow(FName Property, const T& Values)
	{
		auto* Table = NewObject<UDataTable>(Skill);
		Table->RowStruct = T::StaticStruct();
		Table->AddRow(TEXT("Test"), Values);
		auto* Row = FindFProperty<FStructProperty>(Skill->GetClass(), Property)->ContainerPtrToValuePtr<FDataTableRowHandle>(Skill);
		Row->DataTable = Table;
		Row->RowName = TEXT("Test");
	}

	AProjectRTestCharacter* Spawn(FVector Location, uint8 Team = 1)
	{
		const FTransform Transform(Location);
		auto* Character = World.Get().SpawnActorDeferred<AProjectRTestCharacter>(
			AProjectRTestCharacter::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		Character->AutoPossessAI = EAutoPossessAI::Disabled;
		auto* Set = NewObject<UProjectRAbilitySet>(Character);
		Set->Abilities = {{UProjectRAbility_HitReact::StaticClass(), Event_Hit_React}};
		FindFProperty<FObjectPropertyBase>(Character->GetClass(), TEXT("StartupAbilitySet"))->SetObjectPropertyValue_InContainer(
			Character, Set);
		Character->FinishSpawning(Transform);
		Character->SetTestTeamId(FGenericTeamId(Team));
		World.Get().SpawnActor<AAIController>()->Possess(Character);
		if (!Character->HasActorBegunPlay()) { Character->DispatchBeginPlay(); }
		// Keep the test positions stable without a floor.
		Character->GetCharacterMovement()->GravityScale = 0.f;
		Character->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
		Character->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
		return Character;
	}

	void Send(FGameplayTag Tag)
	{
		FGameplayEventData Payload;
		Payload.EventTag = Tag;
		ASC->HandleGameplayEvent(Tag, &Payload);
	}

	bool Start(float Rate = 0.f)
	{
		FindFProperty<FFloatProperty>(Skill->GetClass(), TEXT("CastMoveSpeedRate"))->SetPropertyValue_InContainer(Skill, Rate);
		Send(Event_Input_Skill_W);
		return Skill->IsActive() && ASC->HasMatchingGameplayTag(State_Casting);
	}

	static float Health(AProjectRTestCharacter* Target)
	{
		return Target->GetAbilitySystemComponent()->GetSetChecked<UProjectRAttributeSet>()->GetHealth();
	}

	void Damage(float Amount)
	{
		FGameplayEffectSpec Spec(GetDefault<UProjectRGameplayEffect_Damage>(), ASC->MakeEffectContext(), 1.f);
		Spec.SetSetByCallerMagnitude(SetByCaller_Damage, Amount);
		ASC->ApplyGameplayEffectSpecToSelf(Spec);
	}
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRMultiHitTimingTest, "ProjectR.Combat.SkillMultiHit.Timing", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRMultiHitTimingTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillMultiHitTests;
	FFixture F;
	auto* Target = F.Spawn(FVector(-150.f, 0.f, 0.f));
	if (!TestTrue(TEXT("Spin starts"), F.Start())) { return false; }
	// Straddle each deadline so float rounding cannot decide which tick fires the timer.
	F.World.Advance(0.37f);
	for (int32 Index = 1; Index <= 5; ++Index)
	{
		TestTrue(TEXT("Active before deadline"), F.Skill->IsActive());
		TestEqual(TEXT("No early hit"), F.Health(Target), 100.f - 10.f * (Index - 1));
		F.World.Advance(0.06f);
		TestEqual(TEXT("Full circle hits behind exactly once"), F.Health(Target), 100.f - 10.f * Index);
		TestEqual(TEXT("Only final hit ends skill"), F.Skill->IsActive(), Index < 5);
		if (Index < 5) { F.World.Advance(0.34f); }
	}
	TestTrue(TEXT("Finished without cancellation"), F.bFinished);
	F.World.Advance(0.8f);
	TestEqual(TEXT("No extra hit"), F.Health(Target), 50.f);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRMultiHitValuesTest, "ProjectR.Combat.SkillMultiHit.Values", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRMultiHitValuesTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Missing"), TEXT("ZeroReach"), TEXT("ZeroAngle"), TEXT("ZeroDamage"), TEXT("Snapshot")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRMultiHitValuesTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillMultiHitTests;
	FFixture F;
	auto* Target = F.Spawn(FVector(150.f, 0.f, 0.f));
	auto* Row = FindFProperty<FStructProperty>(F.Skill->GetClass(), TEXT("SkillRow"))->ContainerPtrToValuePtr<FDataTableRowHandle>(F.Skill);
	const bool bSnapshot = Parameters == TEXT("Snapshot");
	if (Parameters == TEXT("Missing")) { *Row = FDataTableRowHandle(); }
	else
	{
		FProjectRSkillRow Values;
		Values.Range = 300.f;
		Values.SizeScale = Parameters == TEXT("ZeroReach") ? 0.f : 1.f;
		Values.Angle = Parameters == TEXT("ZeroAngle") ? 0.f : 360.f;
		Values.Damage = Parameters == TEXT("ZeroDamage") ? 0.f : 10.f;
		F.SetRow(TEXT("SkillRow"), Values);
	}
	if (!TestTrue(TEXT("Cast starts"), F.Start())) { return false; }
	if (bSnapshot) { *Row = FDataTableRowHandle(); }
	F.World.Advance(1.95f);
	TestTrue(TEXT("Still casting before final interval"), F.Skill->IsActive());
	F.World.Advance(0.1f);
	TestTrue(TEXT("Timer finishes cast"), F.bFinished);
	TestEqual(TEXT("Only valid confirmation damages"), F.Health(Target), bSnapshot ? 50.f : 100.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRMultiHitLocationTest, "ProjectR.Combat.SkillMultiHit.Location", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRMultiHitLocationTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillMultiHitTests;
	FFixture F;
	auto* Near = F.Spawn(FVector(150.f, 0.f, 0.f));
	auto* Far = F.Spawn(FVector(1150.f, 0.f, 0.f));
	if (!TestTrue(TEXT("Mobile cast starts"), F.Start(0.8f))) { return false; }
	F.World.Advance(0.43f);
	TestEqual(TEXT("Near hit"), F.Health(Near), 90.f);
	TestEqual(TEXT("Far out of reach"), F.Health(Far), 100.f);
	F.Caster->SetActorLocation(FVector(1000.f, 0.f, 0.f));
	F.World.Advance(1.6f);
	TestEqual(TEXT("Old target left behind"), F.Health(Near), 90.f);
	TestEqual(TEXT("New target hit four times"), F.Health(Far), 60.f);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRMultiHitFeedbackTest, "ProjectR.Combat.SkillMultiHit.Feedback", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRMultiHitFeedbackTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("FirstLands"), TEXT("FirstMisses")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRMultiHitFeedbackTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillMultiHitTests;
	FFixture F;
	const bool bMiss = Parameters == TEXT("FirstMisses");
	const FVector InRange(150.f, 0.f, 0.f);
	auto* Target = F.Spawn(bMiss ? FVector(900.f, 0.f, 0.f) : InRange);
	if (!TestTrue(TEXT("Spin starts"), F.Start())) { return false; }
	F.World.Advance(0.43f);
	if (bMiss)
	{
		TestEqual(TEXT("Miss leaves caster running"), F.Caster->CustomTimeDilation, 1.f);
		TestEqual(TEXT("Miss does no damage"), F.Health(Target), 100.f);
		Target->SetActorLocation(InRange);
		F.World.Advance(0.4f);
	}
	TestEqual(TEXT("First landed hit stops caster"), F.Caster->CustomTimeDilation, 0.f);
	TestEqual(TEXT("First landed hit stops target"), Target->CustomTimeDilation, 0.f);
	// Clear the first reaction so a stale stun cannot satisfy the later assertion.
	auto* TargetASC = Target->GetAbilitySystemComponent();
	TargetASC->CancelAllAbilities();
	TestFalse(TEXT("First stun cleared"), TargetASC->HasMatchingGameplayTag(Status_HitStun));
	F.World.Advance(0.4f);
	TestEqual(TEXT("Second hit damages"), F.Health(Target), 80.f);
	TestEqual(TEXT("No repeated caster stop"), F.Caster->CustomTimeDilation, 1.f);
	TestEqual(TEXT("No repeated target stop"), Target->CustomTimeDilation, 1.f);
	TestTrue(TEXT("Later hit still stuns"), TargetASC->HasMatchingGameplayTag(Status_HitStun));
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRMultiHitMovementTest, "ProjectR.Combat.SkillMultiHit.Movement", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRMultiHitMovementTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Finish"), TEXT("Cancel"), TEXT("Dodge"), TEXT("HitReact"), TEXT("Death"), TEXT("Removal"), TEXT("Stationary")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRMultiHitMovementTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillMultiHitTests;
	FFixture F;
	auto* Movement = F.Caster->GetCharacterMovement();
	constexpr float BaseSpeed = 713.25f;
	Movement->MaxWalkSpeed = BaseSpeed;
	const bool bStationary = Parameters == TEXT("Stationary");
	if (!TestTrue(TEXT("Cast starts"), F.Start(bStationary ? 0.f : 0.8f))) { return false; }
	TestEqual(TEXT("Only stationary cast blocks"), F.ASC->HasMatchingGameplayTag(Block_Move), bStationary);
	TestEqual(TEXT("Cast speed"), Movement->MaxWalkSpeed, bStationary ? BaseSpeed : BaseSpeed * 0.8f);
	if (Parameters == TEXT("Dodge"))
	{
		F.Send(Event_Input_Dodge);
		TestTrue(TEXT("Dodge started"), F.ASC->HasMatchingGameplayTag(State_Dodge));
	}
	else if (Parameters == TEXT("HitReact"))
	{
		F.Damage(10.f);
		TestTrue(TEXT("Caster stunned"), F.ASC->HasMatchingGameplayTag(Status_HitStun));
	}
	else if (Parameters == TEXT("Death"))
	{
		F.Damage(100.f);
		TestTrue(TEXT("Caster died"), F.Caster->IsDead());
	}
	else if (Parameters == TEXT("Removal")) { F.ASC->ClearAbility(F.Handle); }
	else if (Parameters == TEXT("Finish")) { F.World.Advance(2.05f); }
	else { F.ASC->CancelAllAbilities(); }
	TestFalse(TEXT("Cast ended"), F.ASC->HasMatchingGameplayTag(State_Casting));
	TestTrue(TEXT("Original speed restored exactly"), Movement->MaxWalkSpeed == BaseSpeed);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRMultiHitRouterTest, "ProjectR.Combat.SkillMultiHit.Router", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRMultiHitRouterTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillMultiHitTests;
	using EIntent = EProjectRInputIntent;
	FFixture F;
	auto* Move = NewObject<UProjectRMoveCommandComponent>(F.Caster);
	F.Caster->AddInstanceComponent(Move);
	Move->RegisterComponent();
	auto* View = NewObject<UProjectRActionStateViewComponent>(F.Caster);
	F.Caster->AddInstanceComponent(View);
	View->bShowDebug = false;
	View->RegisterComponent();
	auto* Controller = F.Caster->GetController();
	auto* Router = NewObject<UProjectRInputRouterComponent>(Controller);
	Controller->AddInstanceComponent(Router);
	Router->bShowDebug = false;
	Router->RegisterComponent();
	if (!Controller->HasActorBegunPlay()) { Controller->DispatchBeginPlay(); }
	const FVector Destination(800.f, 0.f, 0.f);
	// This world has no navigation system. Observe both path requests at the move command.
	AddExpectedError(TEXT("UNavigationSystemV1::SimpleMoveToActor called for NavSys:None"), EAutomationExpectedErrorFlags::Contains, 2);
	TestTrue(TEXT("Initial path requested"), Router->HandleIntent(EIntent::Move, Destination));
	TestEqual(TEXT("Path move started"), Move->GetMoveState(), EProjectRMoveState::Move);
	if (!TestTrue(TEXT("Mobile cast starts"), F.Start(0.8f))) { return false; }
	TestEqual(TEXT("Path move preserved"), Move->GetMoveState(), EProjectRMoveState::Move);
	Router->HandleIntent(EIntent::Skill_Q, Destination);
	TestTrue(TEXT("Held move allowed"), Router->CanStartMove());
	TestTrue(TEXT("New path accepted"), Router->HandleIntent(EIntent::Move, -Destination));
	TestEqual(TEXT("Skill survives movement"), Router->GetBufferedIntent().Get(EIntent::Move), EIntent::Skill_Q);
	F.ASC->AddLooseGameplayTag(Block_Move);
	TestFalse(TEXT("Held move blocked"), Router->CanStartMove());
	TestFalse(TEXT("New path ignored"), Router->HandleIntent(EIntent::Move, Destination));
	TestEqual(TEXT("Blocked move stays idle"), Move->GetMoveState(), EProjectRMoveState::Idle);
	F.ASC->RemoveLooseGameplayTag(Block_Move);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRMultiHitCancelTest, "ProjectR.Combat.SkillMultiHit.Cancel", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRMultiHitCancelTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillMultiHitTests;
	FFixture F;
	auto* Target = F.Spawn(FVector(150.f, 0.f, 0.f));
	if (!TestTrue(TEXT("First cast starts"), F.Start())) { return false; }
	F.World.Advance(0.6f);
	TestEqual(TEXT("One hit before cancel"), F.Health(Target), 90.f);
	const FTimerHandle OriginalTimer = F.Skill->HitTimer;
	FTimerManager& Timers = F.World.Get().GetTimerManager();
	TestTrue(TEXT("Timer running"), Timers.TimerExists(OriginalTimer));
	F.ASC->CancelAllAbilities();
	TestFalse(TEXT("Timer removed"), Timers.TimerExists(OriginalTimer));
	F.World.Advance(0.9f);
	TestEqual(TEXT("No damage after cancel"), F.Health(Target), 90.f);
	if (!TestTrue(TEXT("Second cast starts"), F.Start())) { return false; }
	F.World.Advance(0.43f);
	TestEqual(TEXT("Hit stop available again"), Target->CustomTimeDilation, 0.f);
	F.World.Advance(1.6f);
	TestEqual(TEXT("All five hits on recast"), F.Health(Target), 40.f);
	TestTrue(TEXT("Second cast finished"), F.bFinished);
	return true;
}
#endif
