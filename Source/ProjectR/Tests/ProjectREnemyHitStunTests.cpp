#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AbilitySystem/Abilities/ProjectRAbility_BasicAttack.h"
#include "AbilitySystem/Abilities/ProjectRAbility_HitReact.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "AbilitySystem/ProjectRAbilitySet.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "Animation/AnimMontage.h"
#include "Components/StateTreeAIComponent.h"
#include "Enemy/ProjectREnemyData.h"
#include "Engine/World.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationData.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestEnemy.h"
#include "Tests/Support/ProjectRTestWorld.h"
#include "UObject/UnrealType.h"

namespace ProjectREnemyHitStunTests
{
using namespace ProjectRGameplayTags;

struct FFixture
{
	FProjectRTestWorld TestWorld;
	AProjectRTestEnemy* Enemy = nullptr;
	AProjectRTestEnemyAIController* Controller = nullptr;
	UProjectRAbilitySystemComponent* ASC = nullptr;
	FDelegateHandle EndHandle;
	FDelegateHandle EventHandle;
	int32 ReactEvents = 0;
	int32 CanceledAttacks = 0;

	explicit FFixture(bool bGrantReact = true, FGameplayTag ReactSlot = Event_Hit_React)
	{
		Enemy = TestWorld.Get().SpawnActorDeferred<AProjectRTestEnemy>(AProjectRTestEnemy::StaticClass(), FTransform::Identity,
			nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		check(Enemy);
		Enemy->AutoPossessAI = EAutoPossessAI::Disabled;
		UProjectREnemyData* Data = NewObject<UProjectREnemyData>(Enemy);
		Data->HitReactMontage = NewObject<UAnimMontage>(Data);
		Data->DeathMontage = NewObject<UAnimMontage>(Data);
		Data->CorpseLifeSpan = 0.f;
		Enemy->SetTestEnemyData(Data);
		UProjectRAbilitySet* Set = NewObject<UProjectRAbilitySet>(Enemy);
		Set->Abilities = {{UProjectRAbility_BasicAttack::StaticClass(), Event_AI_Attack}};
		if (bGrantReact) { Set->Abilities.Add({UProjectRAbility_HitReact::StaticClass(), ReactSlot}); }
		FindFProperty<FObjectProperty>(AProjectRCharacterBase::StaticClass(), TEXT("StartupAbilitySet"))
			->SetObjectPropertyValue_InContainer(Enemy, Set);
		Enemy->FinishSpawning(FTransform::Identity);
		Controller = TestWorld.Get().SpawnActor<AProjectRTestEnemyAIController>();
		Controller->Possess(Enemy);
		ASC = CastChecked<UProjectRAbilitySystemComponent>(Enemy->GetAbilitySystemComponent());
		EventHandle = ASC->GenericGameplayEventCallbacks.FindOrAdd(Event_Hit_React).AddLambda(
			[this](const FGameplayEventData*) { ++ReactEvents; });
		EndHandle = ASC->OnAbilityEnded.AddLambda([this](const FAbilityEndedData& DataEnded)
		{
			if (DataEnded.AbilityThatEnded->IsA<UProjectRAbility_BasicAttack>() && DataEnded.bWasCancelled) { ++CanceledAttacks; }
		});
	}

	~FFixture()
	{
		ASC->OnAbilityEnded.Remove(EndHandle);
		ASC->GenericGameplayEventCallbacks.FindChecked(Event_Hit_React).Remove(EventHandle);
		ASC->CancelAllAbilities();
		Controller->UnPossess();
	}

	void Damage(float Amount = 10.f)
	{
		FGameplayEffectSpecHandle Spec = ASC->MakeOutgoingSpec(UProjectRGameplayEffect_Damage::StaticClass(), 1.f, ASC->MakeEffectContext());
		check(Spec.IsValid());
		Spec.Data->SetSetByCallerMagnitude(SetByCaller_Damage, Amount);
		ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	}

	bool Has(FGameplayTag Tag) const { return ASC->HasMatchingGameplayTag(Tag); }
	UStateTreeAIComponent* Tree() const { return Controller->FindComponentByClass<UStateTreeAIComponent>(); }
	UPathFollowingComponent* PathFollowing() const { return Controller->GetPathFollowingComponent(); }
	FAIRequestID StartMove()
	{
		// A scripted path needs neither navigation data nor Content assets.
		const FVector Start = Enemy->GetActorLocation();
		const FVector Goal = Start + FVector(1000.f, 0.f, 0.f);
		FNavPathSharedPtr Path = MakeShared<FNavigationPath, ESPMode::ThreadSafe>(TArray<FVector>{Start, Goal});
		FAIMoveRequest Request(Goal);
		Request.SetAcceptanceRadius(10.f);
		return PathFollowing()->RequestMove(Request, Path);
	}
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectREnemyHitStunReactionTest, "ProjectR.EnemyAI.HitStun.InterruptAttack", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectREnemyHitStunReactionTest::RunTest(const FString& Parameters)
{
	using namespace ProjectREnemyHitStunTests;
	FFixture F;
	FGameplayEventData Payload;
	Payload.EventTag = Event_AI_Attack;
	TestEqual(TEXT("Attack activates through enemy slot"), F.ASC->HandleGameplayEvent(Event_AI_Attack, &Payload), 1);
	F.Damage(12.f);
	TestEqual(TEXT("Reaction event sent exactly once"), F.ReactEvents, 1);
	TestEqual(TEXT("Damage applies"), F.ASC->GetSetChecked<UProjectRAttributeSet>()->GetHealth(), 88.f);
	TestTrue(TEXT("Hit react owns stun"), F.Has(Status_HitStun));
	TestEqual(TEXT("Active basic attack canceled once"), F.CanceledAttacks, 1);
	TestFalse(TEXT("Attack no longer active"), F.ASC->FindAbilitySpecFromClass(UProjectRAbility_BasicAttack::StaticClass())->IsActive());
	TestEqual(TEXT("Enemy data montage never played directly"), F.Enemy->HitMontageCount, 0);
	const auto* React = CastChecked<UProjectRAbility_HitReact>(F.ASC->FindAbilitySpecFromClass(UProjectRAbility_HitReact::StaticClass())->GetPrimaryInstance());
	TestEqual(TEXT("Event tag preserved"), React->GetActivationEventData().EventTag, FGameplayTag(Event_Hit_React));
	TestTrue(TEXT("Event target is damaged character"), React->GetActivationEventData().Target == F.Enemy);
	TestEqual(TEXT("Event magnitude is damage"), React->GetActivationEventData().EventMagnitude, 12.f);
	TestTrue(TEXT("Controller paused"), F.Controller->IsPausedForHitStun());
	TestEqual(TEXT("Idle path following remains idle"), F.PathFollowing()->GetStatus(), EPathFollowingStatus::Idle);
	TestTrue(TEXT("Real StateTree component reports paused without an asset"), F.Tree()->IsPaused());
	F.TestWorld.Advance(0.5f);
	TestFalse(TEXT("Duration releases stun"), F.Has(Status_HitStun));
	TestFalse(TEXT("Controller resumed"), F.Controller->IsPausedForHitStun());
	TestFalse(TEXT("Tree resumed"), F.Tree()->IsPaused());
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectREnemyHitStunGuardTest, "ProjectR.EnemyAI.HitStun.Guards", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectREnemyHitStunGuardTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("SuperArmor"), TEXT("Lethal"), TEXT("Fallback"), TEXT("BlockedFallback"), TEXT("UnmappedAbility")};
	Names.Append(Cases);
	Commands.Append(Cases);
}
bool FProjectREnemyHitStunGuardTest::RunTest(const FString& Parameters)
{
	using namespace ProjectREnemyHitStunTests;
	const bool bFallback = Parameters == TEXT("Fallback") || Parameters == TEXT("BlockedFallback");
	// A granted Ability.HitReact spec with a different trigger still suppresses fallback.
	FFixture F(!bFallback, Parameters == TEXT("UnmappedAbility") ? FGameplayTag(Event_Input_Skill_Q) : FGameplayTag(Event_Hit_React));
	if (Parameters == TEXT("SuperArmor") || Parameters == TEXT("BlockedFallback")) { F.ASC->AddLooseGameplayTag(Status_SuperArmor); }
	F.Damage(Parameters == TEXT("Lethal") ? 100.f : 10.f);
	TestEqual(TEXT("Only ability path sends event on non-lethal damage"), F.ReactEvents, bFallback || Parameters == TEXT("Lethal") ? 0 : 1);
	TestFalse(TEXT("No stun"), F.Has(Status_HitStun));
	TestFalse(TEXT("Controller not paused"), F.Controller->IsPausedForHitStun());
	TestFalse(TEXT("Tree not paused"), F.Tree()->IsPaused());
	TestEqual(TEXT("Direct montage only for enemy without hit react ability"), F.Enemy->HitMontageCount, bFallback ? 1 : 0);
	TestEqual(TEXT("Damage still applies"), F.ASC->GetSetChecked<UProjectRAttributeSet>()->GetHealth(), Parameters == TEXT("Lethal") ? 0.f : 90.f);
	if (bFallback)
	{
		F.Damage(100.f);
		TestEqual(TEXT("Lethal hit never plays fallback"), F.Enemy->HitMontageCount, 1);
		TestEqual(TEXT("Fallback never sends reaction event"), F.ReactEvents, 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectREnemyHitStunMoveTest, "ProjectR.EnemyAI.HitStun.MoveAndRetrigger", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectREnemyHitStunMoveTest::RunTest(const FString& Parameters)
{
	using namespace ProjectREnemyHitStunTests;
	FFixture F;
	const FAIRequestID Request = F.StartMove();
	if (!TestTrue(TEXT("Scripted move accepted"), Request.IsValid())) { return false; }
	TestEqual(TEXT("Move begins"), F.PathFollowing()->GetStatus(), EPathFollowingStatus::Moving);
	int32 FinishedMoves = 0;
	const FDelegateHandle FinishHandle = F.PathFollowing()->OnRequestFinished.AddLambda(
		[&FinishedMoves](FAIRequestID, const FPathFollowingResult&) { ++FinishedMoves; });
	F.Damage();
	TestEqual(TEXT("Move paused"), F.PathFollowing()->GetStatus(), EPathFollowingStatus::Paused);
	TestTrue(TEXT("Pause keeps request"), F.PathFollowing()->GetCurrentRequestId() == Request);
	F.TestWorld.Advance(0.25f);
	F.Damage();
	TestEqual(TEXT("Retrigger has one stun tag"), F.ASC->GetTagCount(Status_HitStun), 1);
	TestTrue(TEXT("Retrigger leaves controller paused"), F.Controller->IsPausedForHitStun());
	TestTrue(TEXT("Retrigger leaves tree paused"), F.Tree()->IsPaused());
	TestEqual(TEXT("Retrigger leaves move paused"), F.PathFollowing()->GetStatus(), EPathFollowingStatus::Paused);
	TestTrue(TEXT("Retrigger retains same request"), F.PathFollowing()->GetCurrentRequestId() == Request);
	F.TestWorld.Advance(0.2f);
	TestTrue(TEXT("Old deadline cannot resume replacement stun"), F.Tree()->IsPaused());
	F.TestWorld.Advance(0.25f);
	TestFalse(TEXT("Replacement stun releases pause"), F.Controller->IsPausedForHitStun());
	TestFalse(TEXT("Replacement stun resumes tree"), F.Tree()->IsPaused());
	TestEqual(TEXT("Replacement stun resumes move"), F.PathFollowing()->GetStatus(), EPathFollowingStatus::Moving);
	TestTrue(TEXT("Resume retains same request"), F.PathFollowing()->GetCurrentRequestId() == Request);
	TestEqual(TEXT("No move completion or abort during stun"), FinishedMoves, 0);
	F.PathFollowing()->OnRequestFinished.Remove(FinishHandle);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectREnemyHitStunCleanupTest, "ProjectR.EnemyAI.HitStun.Cleanup", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectREnemyHitStunCleanupTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Death"), TEXT("Unpossess"), TEXT("TagCounts"), TEXT("PossessWhileStunned")};
	Names.Append(Cases);
	Commands.Append(Cases);
}
bool FProjectREnemyHitStunCleanupTest::RunTest(const FString& Parameters)
{
	using namespace ProjectREnemyHitStunTests;
	FFixture F;
	if (!TestTrue(TEXT("Scripted move accepted"), F.StartMove().IsValid())) { return false; }
	F.ASC->AddLooseGameplayTag(Status_HitStun);
	TestTrue(TEXT("Initial tag pauses"), F.Tree()->IsPaused());
	if (Parameters == TEXT("TagCounts"))
	{
		F.ASC->AddLooseGameplayTag(Status_HitStun);
		F.ASC->RemoveLooseGameplayTag(Status_HitStun);
		TestTrue(TEXT("Remaining count holds pause"), F.Controller->IsPausedForHitStun() && F.Tree()->IsPaused());
		F.ASC->RemoveLooseGameplayTag(Status_HitStun);
		TestFalse(TEXT("Zero count releases pause"), F.Controller->IsPausedForHitStun() || F.Tree()->IsPaused());
		TestEqual(TEXT("Move resumes at zero count"), F.PathFollowing()->GetStatus(), EPathFollowingStatus::Moving);
	}
	else
	{
		if (Parameters == TEXT("Death")) { F.Damage(100.f); }
		else { F.Controller->UnPossess(); }
		TestEqual(TEXT("Stop occurs once"), F.Controller->StopCount, 1);
		TestFalse(TEXT("Stop clears stun ownership"), F.Controller->IsPausedForHitStun());
		TestEqual(TEXT("Stop aborts move"), F.PathFollowing()->GetStatus(), EPathFollowingStatus::Idle);
		if (Parameters == TEXT("PossessWhileStunned"))
		{
			F.Controller->Possess(F.Enemy);
			TestTrue(TEXT("Possession observes existing stun"), F.Controller->IsPausedForHitStun() && F.Tree()->IsPaused());
			F.ASC->RemoveLooseGameplayTag(Status_HitStun);
			TestFalse(TEXT("New registration resumes on removal"), F.Controller->IsPausedForHitStun() || F.Tree()->IsPaused());
		}
		else
		{
			F.ASC->RemoveLooseGameplayTag(Status_HitStun);
			F.ASC->AddLooseGameplayTag(Status_HitStun);
			F.ASC->RemoveLooseGameplayTag(Status_HitStun);
			TestTrue(TEXT("Late tag changes never resume stopped tree"), F.Tree()->IsPaused());
			TestEqual(TEXT("Late tag changes never restart movement"), F.PathFollowing()->GetStatus(), EPathFollowingStatus::Idle);
			TestEqual(TEXT("Stop remains once"), F.Controller->StopCount, 1);
		}
	}
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectREnemyHitStunDeathTest, "ProjectR.EnemyAI.HitStun.DeathDuringReaction", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectREnemyHitStunDeathTest::RunTest(const FString& Parameters)
{
	using namespace ProjectREnemyHitStunTests;
	FFixture F;
	if (!TestTrue(TEXT("Scripted move accepted"), F.StartMove().IsValid())) { return false; }
	F.Damage();
	TestTrue(TEXT("Reaction pauses tree"), F.Tree()->IsPaused());
	F.Damage(100.f);
	TestTrue(TEXT("Enemy dead"), F.Enemy->IsDead());
	TestFalse(TEXT("Death cancels reaction and removes stun"), F.Has(Status_HitStun));
	TestFalse(TEXT("Death clears pause ownership"), F.Controller->IsPausedForHitStun());
	TestTrue(TEXT("Ability cancellation never resumes tree after death"), F.Tree()->IsPaused());
	TestEqual(TEXT("Death stops movement"), F.PathFollowing()->GetStatus(), EPathFollowingStatus::Idle);
	TestEqual(TEXT("Death stops once"), F.Controller->StopCount, 1);
	TestEqual(TEXT("Lethal damage sends no second reaction event"), F.ReactEvents, 1);
	F.TestWorld.Advance(1.6f);
	TestTrue(TEXT("Old reaction timers never resume tree"), F.Tree()->IsPaused());
	TestEqual(TEXT("Old reaction timers never resume movement"), F.PathFollowing()->GetStatus(), EPathFollowingStatus::Idle);
	return true;
}
#endif
