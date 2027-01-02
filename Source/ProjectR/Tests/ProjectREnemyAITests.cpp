#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AI/ProjectREnemyAIController.h"
#include "AI/StateTree/ProjectRStateTreeTask_ActivateAttack.h"
#include "AbilitySystem/ProjectRAbilitySet.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Weaken.h"
#include "Components/StateTreeAIComponent.h"
#include "Enemy/ProjectREnemyData.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestCharacter.h"
#include "Tests/Support/ProjectRTestEnemy.h"
#include "Tests/Support/ProjectRTestWorld.h"

namespace ProjectREnemyAITests
{
using namespace ProjectRGameplayTags;

struct FFixture
{
	FProjectRTestWorld TestWorld;
	UProjectREnemyData* Data = nullptr;
	AProjectRTestEnemy* Enemy = nullptr;
	AProjectRTestEnemyAIController* Controller = nullptr;
	AProjectRTestCharacter* Player = nullptr;
	APlayerController* PlayerController = nullptr;
	UProjectRAbilitySystemComponent* ASC = nullptr;

	explicit FFixture(bool bLocalPlayer = true, TOptional<float> DefaultMoveSpeed = {})
	{
		UWorld& World = TestWorld.Get();
		Enemy = World.SpawnActorDeferred<AProjectRTestEnemy>(AProjectRTestEnemy::StaticClass(), FTransform::Identity,
			nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		Enemy->AutoPossessAI = EAutoPossessAI::Disabled;
		Data = NewObject<UProjectREnemyData>(Enemy);
		Enemy->SetTestEnemyData(Data);
		Enemy->FinishSpawning(FTransform::Identity);
		if (DefaultMoveSpeed.IsSet()) { Enemy->GetCharacterMovement()->MaxWalkSpeed = DefaultMoveSpeed.GetValue(); }
		Controller = World.SpawnActor<AProjectRTestEnemyAIController>();
		Controller->Possess(Enemy);
		ASC = CastChecked<UProjectRAbilitySystemComponent>(Enemy->GetAbilitySystemComponent());
		Player = World.SpawnActor<AProjectRTestCharacter>();
		Player->SetTestTeamId(FGenericTeamId(0));
		PlayerController = World.SpawnActor<APlayerController>();
		// UE 5.8 identifies a local PC by its ULocalPlayer in a world with no net driver.
		if (bLocalPlayer) { PlayerController->Player = NewObject<ULocalPlayer>(GEngine); }
		PlayerController->Possess(Player);
		MovePlayer(100.f);
	}

	~FFixture()
	{
		ASC->CancelAllAbilities();
		Controller->UnPossess();
		PlayerController->UnPossess();
	}

	void MovePlayer(float Distance, float Height = 0.f)
	{
		Player->SetActorLocation(Enemy->GetActorLocation() + FVector(Distance, 0.f, Height));
		Controller->UpdateTarget();
	}

	void EnableDetection()
	{
		Data->DetectionRadius = 100.f;
		Data->LoseRadius = 200.f;
		Data->AttackRange = 100.f;
		Controller->UpdateTarget();
	}

	UProjectRTestEnemyAttack* GrantAttack()
	{
		UProjectRAbilitySet* Set = NewObject<UProjectRAbilitySet>();
		Set->Abilities = {{UProjectRTestEnemyAttack::StaticClass(), Event_AI_Attack}};
		if (Set->GiveToAbilitySystem(*ASC) != 1) { return nullptr; }
		return Cast<UProjectRTestEnemyAttack>(ASC->FindAbilitySpecFromClass(UProjectRTestEnemyAttack::StaticClass())->GetPrimaryInstance());
	}
};
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectREnemyHitChaseTest, "ProjectR.EnemyAI.HitChase", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectREnemyHitChaseTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Expires"), TEXT("Refresh"), TEXT("Retained"), TEXT("Weaken"),
		TEXT("ZeroDuration"), TEXT("Passive"), TEXT("DeadAttacker"), TEXT("Unpossess")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectREnemyHitChaseTest::RunTest(const FString& Parameters)
{
	using namespace ProjectREnemyAITests;
	FFixture F;
	F.MovePlayer(600.f);
	F.EnableDetection();
	TestFalse(TEXT("Outside normal acquisition"), F.Controller->HasTarget());
	TestEqual(TEXT("Default chase seconds"), F.Data->HitChaseDuration, 5.f);
	F.Data->HitChaseDuration = Parameters == TEXT("ZeroDuration") ? 0.f : 0.2f;
	if (Parameters == TEXT("Passive")) { F.Data->DetectionRadius = 0.f; }
	UAbilitySystemComponent* Source = F.Player->GetAbilitySystemComponent();
	const bool bWeaken = Parameters == TEXT("Weaken");
	auto Apply = [&]()
	{
		UClass* Effect = bWeaken ? UProjectRGameplayEffect_Weaken::StaticClass() : UProjectRGameplayEffect_Damage::StaticClass();
		FGameplayEffectSpecHandle Spec = Source->MakeOutgoingSpec(Effect, 1.f, Source->MakeEffectContext());
		if (bWeaken)
		{
			Spec.Data->SetSetByCallerMagnitude(SetByCaller_Duration, 3.f);
			Spec.Data->SetSetByCallerMagnitude(SetByCaller_BaseDamageRate, 0.8f);
		}
		else { Spec.Data->SetSetByCallerMagnitude(SetByCaller_Damage, 1.f); }
		TestTrue(TEXT("Effect applied"), Source->ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), F.ASC).WasSuccessfullyApplied());
		F.Controller->UpdateTarget();
	};
	Apply();
	if (bWeaken || Parameters == TEXT("ZeroDuration") || Parameters == TEXT("Passive"))
	{
		TestFalse(TEXT("No chase"), F.Controller->HasTarget());
		return true;
	}
	TestEqual(TEXT("Hit acquires distant attacker"), F.Controller->GetTarget(), static_cast<AActor*>(F.Player));
	TestFalse(TEXT("Chasing does not extend attack range"), F.Controller->IsInAttackRange());
	if (Parameters == TEXT("DeadAttacker"))
	{
		Source->AddLooseGameplayTag(State_Dead);
		F.Controller->UpdateTarget();
		Source->RemoveLooseGameplayTag(State_Dead);
	}
	else if (Parameters == TEXT("Unpossess"))
	{
		F.Controller->UnPossess();
		F.Controller->Possess(F.Enemy);
	}
	else
	{
		F.TestWorld.Advance(0.12f);
		F.Controller->UpdateTarget();
		TestTrue(TEXT("Still chasing before expiry"), F.Controller->HasTarget());
		if (Parameters == TEXT("Refresh")) { Apply(); }
		if (Parameters == TEXT("Retained")) { F.MovePlayer(150.f); }
		F.TestWorld.Advance(0.12f);
		F.Controller->UpdateTarget();
		if (Parameters == TEXT("Refresh"))
		{
			TestTrue(TEXT("Second hit extends original deadline"), F.Controller->HasTarget());
			F.TestWorld.Advance(0.12f);
		}
		if (Parameters == TEXT("Retained"))
		{
			TestTrue(TEXT("Uses lose radius after expiry"), F.Controller->HasTarget());
			F.MovePlayer(201.f);
		}
	}
	F.Controller->UpdateTarget();
	TestFalse(TEXT("Chase ended outside lose radius"), F.Controller->HasTarget());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectREnemyAIDefaultsTest, "ProjectR.EnemyAI.Defaults", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectREnemyAIDefaultsTest::RunTest(const FString& Parameters)
{
	using namespace ProjectREnemyAITests;
	FFixture F;
	TestNull(TEXT("Default common tree"), F.Data->StateTree.Get());
	TestNull(TEXT("Default combat tree"), F.Data->CombatStateTree.Get());
	TestEqual(TEXT("Default minimum roam distance accepts any point"), F.Data->MinRoamDistance, 0.f);
	TestFalse(TEXT("Default data detects no target"), F.Controller->HasTarget());
	TestFalse(TEXT("Default data is never in attack range"), F.Controller->IsInAttackRange());
	TestNotNull(TEXT("Attack trigger accepted by ability set"), F.GrantAttack());
	TestFalse(TEXT("Default data sends no attack even with an ability"), F.Controller->TryActivateAttack());
	FVector Point;
	TestFalse(TEXT("Zero radius disables roam"), F.Controller->FindRoamPoint(Point));
	TestFalse(TEXT("No tree starts no logic"), F.Controller->FindComponentByClass<UStateTreeAIComponent>()->IsRunning());
	TestEqual(TEXT("Home recorded without tree"), F.Controller->GetHomeLocation(), F.Enemy->GetActorLocation());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectREnemyAIDetectionTest, "ProjectR.EnemyAI.DetectionHysteresis", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectREnemyAIDetectionTest::RunTest(const FString& Parameters)
{
	using namespace ProjectREnemyAITests;
	FFixture F;
	F.EnableDetection();
	TestEqual(TEXT("Acquires exactly at detection radius"), F.Controller->GetTarget(), static_cast<AActor*>(F.Player));
	F.MovePlayer(200.f, 1000.f);
	TestTrue(TEXT("Retains exactly at lose radius using 2D distance"), F.Controller->HasTarget());
	TestEqual(TEXT("Distance ignores height"), F.Controller->GetTargetDistance(), 200.f);
	F.MovePlayer(201.f);
	TestFalse(TEXT("Lost beyond lose radius"), F.Controller->HasTarget());
	TestEqual(TEXT("Lost target clears distance"), F.Controller->GetTargetDistance(), 0.f);
	F.MovePlayer(150.f);
	TestFalse(TEXT("Does not reacquire in hysteresis band"), F.Controller->HasTarget());
	F.MovePlayer(100.f);
	TestTrue(TEXT("Reacquires at detection boundary"), F.Controller->HasTarget());
	F.Data->LoseRadius = 50.f;
	F.MovePlayer(100.f);
	TestTrue(TEXT("Lose radius clamps to detection radius"), F.Controller->HasTarget());
	F.MovePlayer(101.f);
	TestFalse(TEXT("Clamped lose radius drops beyond boundary"), F.Controller->HasTarget());
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectREnemyAIInvalidTargetTest, "ProjectR.EnemyAI.InvalidTarget", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectREnemyAIInvalidTargetTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("SameTeam"), TEXT("NoTeam"), TEXT("Dead"), TEXT("NoPlayerPawn"), TEXT("NonLocal")};
	Names.Append(Cases);
	Commands.Append(Cases);
}
bool FProjectREnemyAIInvalidTargetTest::RunTest(const FString& Parameters)
{
	using namespace ProjectREnemyAITests;
	FFixture F(Parameters != TEXT("NonLocal"));
	F.EnableDetection();
	TestEqual(TEXT("Only local player acquired"), F.Controller->HasTarget(), Parameters != TEXT("NonLocal"));
	if (Parameters == TEXT("SameTeam")) { F.Player->SetTestTeamId(FGenericTeamId(1)); }
	else if (Parameters == TEXT("NoTeam")) { F.Player->SetTestTeamId(FGenericTeamId::NoTeam); }
	else if (Parameters == TEXT("Dead")) { F.Player->GetAbilitySystemComponent()->AddLooseGameplayTag(State_Dead); }
	else if (Parameters == TEXT("NoPlayerPawn")) { F.PlayerController->UnPossess(); }
	F.Controller->UpdateTarget();
	TestFalse(TEXT("Invalid target dropped"), F.Controller->HasTarget());
	TestFalse(TEXT("Invalid target cannot attack"), F.Controller->TryActivateAttack());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectREnemyAIAttackRangeTest, "ProjectR.EnemyAI.AttackRange", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectREnemyAIAttackRangeTest::RunTest(const FString& Parameters)
{
	using namespace ProjectREnemyAITests;
	FFixture F;
	F.EnableDetection();
	TestTrue(TEXT("Exactly at attack range"), F.Controller->IsInAttackRange());
	F.MovePlayer(101.f);
	TestTrue(TEXT("Target retained"), F.Controller->HasTarget());
	TestFalse(TEXT("Beyond attack range"), F.Controller->IsInAttackRange());
	F.Data->AttackRange = 0.f;
	F.MovePlayer(0.f);
	TestFalse(TEXT("Zero attack range excludes coincident target"), F.Controller->IsInAttackRange());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectREnemyAIAttackEventTest, "ProjectR.EnemyAI.AttackEvent", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectREnemyAIAttackEventTest::RunTest(const FString& Parameters)
{
	using namespace ProjectREnemyAITests;
	FFixture F;
	UProjectRTestEnemyAttack* Attack = F.GrantAttack();
	if (!TestNotNull(TEXT("Ability granted with AI event"), Attack)) { return false; }
	TestFalse(TEXT("No target returns false"), F.Controller->TryActivateAttack());
	TestEqual(TEXT("No activation without target"), Attack->ActivationCount, 0);
	F.EnableDetection();
	TestTrue(TEXT("AI attack activates arbitrary ability class"), F.Controller->TryActivateAttack());
	TestEqual(TEXT("One activation"), Attack->ActivationCount, 1);
	const FGameplayEventData& Payload = Attack->GetActivationEventData();
	TestEqual(TEXT("Event tag"), Payload.EventTag, FGameplayTag(Event_AI_Attack));
	TestEqual(TEXT("Payload target"), Payload.Target.Get(), static_cast<const AActor*>(F.Player));
	TestEqual(TEXT("Payload instigator"), Payload.Instigator.Get(), static_cast<const AActor*>(F.Enemy));
	Attack->FinishAttack();
	Attack->bEndImmediately = true;
	TestTrue(TEXT("Immediate-ending ability counts as activated"), F.Controller->TryActivateAttack());
	TestFalse(TEXT("Immediate ability ended"), Attack->IsActive());
	F.ASC->ClearAllAbilities();
	TestFalse(TEXT("No matching ability returns false"), F.Controller->TryActivateAttack());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectREnemyAIDeathTest, "ProjectR.EnemyAI.DeathStopsOnce", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectREnemyAIDeathTest::RunTest(const FString& Parameters)
{
	using namespace ProjectREnemyAITests;
	FFixture F;
	F.EnableDetection();
	TestEqual(TEXT("No stop at possession"), F.Controller->StopCount, 0);
	F.ASC->AddLooseGameplayTag(State_Dead);
	TestEqual(TEXT("Death stop path executes without tree asset"), F.Controller->StopCount, 1);
	TestFalse(TEXT("Death clears target"), F.Controller->HasTarget());
	F.ASC->AddLooseGameplayTag(State_Dead);
	F.ASC->RemoveLooseGameplayTag(State_Dead, 2);
	F.ASC->AddLooseGameplayTag(State_Dead);
	TestEqual(TEXT("Death stop executes once"), F.Controller->StopCount, 1);
	F.Controller->UpdateTarget();
	TestFalse(TEXT("Dead pawn cannot reacquire"), F.Controller->HasTarget());
	TestFalse(TEXT("Dead pawn cannot attack"), F.Controller->TryActivateAttack());
	F.Controller->UnPossess();
	const int32 StopsAfterUnpossess = F.Controller->StopCount;
	F.ASC->RemoveLooseGameplayTag(State_Dead);
	F.ASC->AddLooseGameplayTag(State_Dead);
	TestEqual(TEXT("Unpossess unregisters death callback"), F.Controller->StopCount, StopsAfterUnpossess);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectREnemyAIRoamTest, "ProjectR.EnemyAI.RoamWithoutNavigation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectREnemyAIRoamTest::RunTest(const FString& Parameters)
{
	using namespace ProjectREnemyAITests;
	FFixture F;
	FVector Point(1.f, 2.f, 3.f);
	TestFalse(TEXT("Zero radius"), F.Controller->FindRoamPoint(Point));
	F.Data->RoamRadius = 300.f;
	TestNull(TEXT("Mapless world has no navigation system"), F.TestWorld.Get().GetNavigationSystem());
	TestFalse(TEXT("Positive radius without navigation"), F.Controller->FindRoamPoint(Point));
	TestEqual(TEXT("Failed query leaves caller output unchanged"), Point, FVector(1.f, 2.f, 3.f));
	return true;
}
IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectREnemyAIRoamDistanceTest, "ProjectR.EnemyAI.RoamDistance", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectREnemyAIRoamDistanceTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("ZeroMinimum"), TEXT("FirstQualifying"), TEXT("FarthestFallback"), TEXT("NoCandidates"), TEXT("AttemptLimit")};
	Names.Append(Cases);
	Commands.Append(Cases);
}
bool FProjectREnemyAIRoamDistanceTest::RunTest(const FString& Parameters)
{
	using namespace ProjectREnemyRoam;
	const FVector CurrentLocation(100.f, 200.f, 300.f);
	const FVector OriginalOutput(1.f, 2.f, 3.f);
	FVector Out = OriginalOutput;
	TArray<TOptional<FVector>> Candidates;
	float MinDistance = 100.f;
	FVector ExpectedPoint = OriginalOutput;
	int32 ExpectedCalls = MaxSampleAttempts;
	bool bExpectedSuccess = true;
	if (Parameters == TEXT("ZeroMinimum"))
	{
		MinDistance = 0.f;
		ExpectedPoint = CurrentLocation;
		Candidates = {ExpectedPoint, CurrentLocation + FVector(200.f, 0.f, 0.f)};
		ExpectedCalls = 1;
	}
	else if (Parameters == TEXT("FirstQualifying"))
	{
		// Height cannot qualify a nearby point; the exact 2D boundary qualifies.
		ExpectedPoint = CurrentLocation + FVector(60.f, 80.f, -1000.f);
		Candidates = {CurrentLocation + FVector(1.f, 0.f, 1000.f), TOptional<FVector>(),
			ExpectedPoint, CurrentLocation + FVector(200.f, 0.f, 0.f)};
		ExpectedCalls = 3;
	}
	else if (Parameters == TEXT("FarthestFallback"))
	{
		ExpectedPoint = CurrentLocation + FVector(0.f, 90.f, 0.f);
		Candidates = {CurrentLocation + FVector(10.f, 0.f, 1000.f), ExpectedPoint,
			TOptional<FVector>(), CurrentLocation + FVector(50.f, 0.f, 0.f)};
	}
	else if (Parameters == TEXT("NoCandidates"))
	{
		bExpectedSuccess = false;
	}
	else if (Parameters == TEXT("AttemptLimit"))
	{
		TestEqual(TEXT("Named sampling limit is eight"), MaxSampleAttempts, 8);
		ExpectedPoint = CurrentLocation;
		for (int32 Attempt = 0; Attempt < MaxSampleAttempts; ++Attempt) { Candidates.Add(CurrentLocation); }
		Candidates.Add(CurrentLocation + FVector(200.f, 0.f, 0.f));
	}
	else { return false; }
	int32 Calls = 0;
	const bool bSuccess = SelectPoint(CurrentLocation, MinDistance,
		[&Candidates, &Calls](FVector& Candidate)
		{
			const int32 Index = Calls++;
			// Failed samples may write their output, but must never affect selection.
			Candidate = FVector(9999.f, 9999.f, 9999.f);
			if (!Candidates.IsValidIndex(Index) || !Candidates[Index].IsSet()) { return false; }
			Candidate = Candidates[Index].GetValue();
			return true;
		}, Out);
	TestEqual(TEXT("Selection success"), bSuccess, bExpectedSuccess);
	TestEqual(TEXT("Selected point or unchanged output"), Out, ExpectedPoint);
	TestEqual(TEXT("Sampler call count"), Calls, ExpectedCalls);
	if (Parameters == TEXT("ZeroMinimum"))
	{
		Calls = 0;
		Out = OriginalOutput;
		TestFalse(TEXT("Zero minimum does not retry a failed query"), SelectPoint(CurrentLocation, 0.f,
			[&Calls](FVector& Candidate) { ++Calls; Candidate = FVector::ZeroVector; return false; }, Out));
		TestEqual(TEXT("Failed single query count"), Calls, 1);
		TestEqual(TEXT("Failed single query preserves output"), Out, OriginalOutput);
	}
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectREnemyAIAttackWaitTest, "ProjectR.EnemyAI.AttackWait", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectREnemyAIAttackWaitTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("DelayedEnd"), TEXT("ImmediateEnd"), TEXT("Timeout"), TEXT("Exit"), TEXT("NoAbility"), TEXT("NoTarget")};
	Names.Append(Cases);
	Commands.Append(Cases);
}
bool FProjectREnemyAIAttackWaitTest::RunTest(const FString& Parameters)
{
	using namespace ProjectREnemyAITests;
	FFixture F;
	F.EnableDetection();
	UProjectRTestEnemyAttack* Attack = Parameters == TEXT("NoAbility") ? nullptr : F.GrantAttack();
	if (Parameters != TEXT("NoAbility") && !TestNotNull(TEXT("Arbitrary native attack ability"), Attack)) { return false; }
	if (Parameters == TEXT("ImmediateEnd")) { Attack->bEndImmediately = true; }
	if (Parameters == TEXT("NoTarget")) { F.MovePlayer(201.f); }
	FProjectRStateTreeActivateAttackInstanceData Instance;
	Instance.AIController = F.Controller;
	const EStateTreeRunStatus Start = Instance.StartAttack();
	if (Parameters == TEXT("NoAbility") || Parameters == TEXT("NoTarget"))
	{
		TestEqual(TEXT("Failed activation fails immediately"), Start, EStateTreeRunStatus::Failed);
	}
	else if (Parameters == TEXT("ImmediateEnd"))
	{
		TestEqual(TEXT("Synchronous end succeeds immediately"), Start, EStateTreeRunStatus::Succeeded);
	}
	else
	{
		TestEqual(TEXT("Active attack keeps task running"), Start, EStateTreeRunStatus::Running);
		TestEqual(TEXT("Wait before completion"), Instance.UpdateAttack(0.1f), EStateTreeRunStatus::Running);
		if (Parameters == TEXT("Timeout"))
		{
			TestEqual(TEXT("Default five-second safety timeout"), Instance.SafetyTimeout, 5.f);
			TestEqual(TEXT("Timeout fails task"), Instance.UpdateAttack(5.f), EStateTreeRunStatus::Failed);
		}
		else if (Parameters == TEXT("Exit"))
		{
			// ExitState delegates to Cleanup; ending after exit must not touch task memory.
			Instance.Cleanup();
			Attack->FinishAttack();
		}
		else
		{
			Attack->FinishAttack();
			TestEqual(TEXT("Ability end completes task"), Instance.UpdateAttack(0.1f), EStateTreeRunStatus::Succeeded);
		}
	}
	TestFalse(TEXT("Activation delegate removed"), Instance.ActivatedHandle.IsValid());
	TestFalse(TEXT("End delegate removed"), Instance.EndedHandle.IsValid());
	TestFalse(TEXT("Wait state released"), Instance.WaitState.IsValid());
	Instance.Cleanup();
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectREnemyAIMoveSpeedCacheTest, "ProjectR.EnemyAI.MoveSpeed.DefaultCachedOnPossess", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectREnemyAIMoveSpeedCacheTest::RunTest(const FString& Parameters)
{
	using namespace ProjectREnemyAITests;
	FFixture F(true, 517.f);
	TestEqual(TEXT("Possession caches the pawn's configured speed without a tree"), F.Controller->GetDefaultMoveSpeed(), 517.f);
	TestEqual(TEXT("Possession leaves the movement speed unchanged"), F.Enemy->GetCharacterMovement()->MaxWalkSpeed, 517.f);
	F.Controller->UnPossess();
	F.Enemy->GetCharacterMovement()->MaxWalkSpeed = 425.f;
	F.Controller->Possess(F.Enemy);
	TestEqual(TEXT("A new possession refreshes the cached default"), F.Controller->GetDefaultMoveSpeed(), 425.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectREnemyAIMoveSpeedApplyTest, "ProjectR.EnemyAI.MoveSpeed.NonZeroApplies", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectREnemyAIMoveSpeedApplyTest::RunTest(const FString& Parameters)
{
	using namespace ProjectREnemyAITests;
	FFixture F(true, 517.f);
	F.Data->RoamSpeed = 300.f;
	F.Data->ChaseSpeed = 400.f;
	F.Controller->ApplyMoveSpeed(F.Data->RoamSpeed);
	TestEqual(TEXT("Roam speed applies"), F.Enemy->GetCharacterMovement()->MaxWalkSpeed, 300.f);
	F.Controller->ApplyMoveSpeed(F.Data->ChaseSpeed);
	TestEqual(TEXT("Chase speed applies"), F.Enemy->GetCharacterMovement()->MaxWalkSpeed, 400.f);
	TestEqual(TEXT("Overrides preserve the cached default"), F.Controller->GetDefaultMoveSpeed(), 517.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectREnemyAIMoveSpeedRestoreTest, "ProjectR.EnemyAI.MoveSpeed.ZeroRestoresDefault", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectREnemyAIMoveSpeedRestoreTest::RunTest(const FString& Parameters)
{
	using namespace ProjectREnemyAITests;
	FFixture F(true, 517.f);
	F.Controller->ApplyMoveSpeed(300.f);
	TestEqual(TEXT("Non-zero override applied before restore"), F.Enemy->GetCharacterMovement()->MaxWalkSpeed, 300.f);
	F.Controller->ApplyMoveSpeed(0.f);
	TestEqual(TEXT("Zero restores the original pawn speed"), F.Enemy->GetCharacterMovement()->MaxWalkSpeed, 517.f);
	F.Controller->ApplyMoveSpeed(400.f);
	F.Controller->ApplyMoveSpeed(-1.f);
	TestEqual(TEXT("Negative requests also restore the default"), F.Enemy->GetCharacterMovement()->MaxWalkSpeed, 517.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectREnemyAIMoveSpeedDummyTest, "ProjectR.EnemyAI.MoveSpeed.DummyKeepsDefault", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectREnemyAIMoveSpeedDummyTest::RunTest(const FString& Parameters)
{
	using namespace ProjectREnemyAITests;
	FFixture F(true, 517.f);
	TestEqual(TEXT("Untouched roam speed defaults to zero"), F.Data->RoamSpeed, 0.f);
	TestEqual(TEXT("Untouched chase speed defaults to zero"), F.Data->ChaseSpeed, 0.f);
	F.Controller->ApplyMoveSpeed(F.Data->RoamSpeed);
	TestEqual(TEXT("Dummy roam speed keeps the pawn default"), F.Enemy->GetCharacterMovement()->MaxWalkSpeed, 517.f);
	F.Controller->ApplyMoveSpeed(F.Data->ChaseSpeed);
	TestEqual(TEXT("Dummy combat speed keeps the pawn default"), F.Enemy->GetCharacterMovement()->MaxWalkSpeed, 517.f);
	FVector Point;
	TestFalse(TEXT("Dummy still cannot roam"), F.Controller->FindRoamPoint(Point));
	TestFalse(TEXT("Dummy still cannot attack"), F.Controller->TryActivateAttack());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectREnemyAIMoveSpeedNoMovementTest, "ProjectR.EnemyAI.MoveSpeed.NoCharacterMovement", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectREnemyAIMoveSpeedNoMovementTest::RunTest(const FString& Parameters)
{
	using namespace ProjectREnemyAITests;
	FFixture F(true, 517.f);
	F.Controller->UnPossess();
	F.Controller->ApplyMoveSpeed(300.f);
	APawn* Pawn = F.TestWorld.Get().SpawnActor<APawn>();
	if (!TestNotNull(TEXT("Non-character pawn spawned"), Pawn)) { return false; }
	F.Controller->Possess(Pawn);
	TestEqual(TEXT("Pawn without character movement has no cached speed"), F.Controller->GetDefaultMoveSpeed(), 0.f);
	F.Controller->ApplyMoveSpeed(400.f);
	F.Controller->ApplyMoveSpeed(0.f);
	TestEqual(TEXT("Unsupported pawn requests leave cached speed unchanged"), F.Controller->GetDefaultMoveSpeed(), 0.f);
	return true;
}
#endif
