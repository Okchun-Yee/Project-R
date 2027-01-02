#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Input/ProjectRInputRouterComponent.h"
#include "Tests/Support/ProjectRTestPawn.h"
#include "AbilitySystem/ProjectRAbilitySet.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRActionStateViewComponent.h"
#include "AbilitySystem/Abilities/ProjectRAbility_BasicAttack.h"
#include "AbilitySystem/Abilities/ProjectRAbility_Dodge.h"
#include "Tests/Support/ProjectRTestSkills.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "AIController.h"
#include "Engine/World.h"
#include "Movement/ProjectRMoveCommandComponent.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestWorld.h"

namespace ProjectRInputRouterTests
{
using namespace ProjectRGameplayTags;
using EIntent = EProjectRInputIntent;
using EState = EProjectRActionState;

struct FEvent
{
	FGameplayTag Tag;
	FGameplayEventData Payload;
};

struct FFixture
{
	// Declared first so the world outlives fixture cleanup and the other members.
	FProjectRTestWorld TestWorld;
	UWorld* World;
	AProjectRTestPawn* Pawn;
	AAIController* Controller;
	UProjectRAbilitySystemComponent* ASC;
	UProjectRActionStateViewComponent* View;
	UProjectRMoveCommandComponent* Move;
	UProjectRInputRouterComponent* Router;
	TArray<FEvent> Events;
	TArray<int32> EventCountsAtEnd;
	FDelegateHandle EventHandle;
	FDelegateHandle EndHandle;
	const FVector Location = FVector(123.f, -456.f, 78.f);
	int32 Granted;

	FFixture() : World(&TestWorld.Get())
	{
		Pawn = SpawnPawn();
		ASC = Pawn->GetProjectRAbilitySystemComponent();
		View = Pawn->GetActionStateViewComponent();
		Move = Pawn->GetMoveCommandComponent();
		Controller = World->SpawnActor<AAIController>();
		Controller->Possess(Pawn);
		Router = NewObject<UProjectRInputRouterComponent>(Controller);
		Controller->AddInstanceComponent(Router);
		Router->bShowDebug = false;
		Router->RegisterComponent();
		if (!Controller->HasActorBegunPlay()) { Controller->DispatchBeginPlay(); }
		UProjectRAbilitySet* Set = NewObject<UProjectRAbilitySet>();
		Set->Abilities = {
			{UProjectRAbility_BasicAttack::StaticClass(), Event_Input_BasicAttack},
			{UProjectRAbility_Dodge::StaticClass(), Event_Input_Dodge},
			{UProjectRAbility_Skill_TestA::StaticClass(), Event_Input_Skill_Q},
			{UProjectRAbility_Skill_TestB::StaticClass(), Event_Input_Skill_W}};
		Granted = Set->GiveToAbilitySystem(*ASC);
		EventHandle = ASC->AddGameplayEventTagContainerDelegate(FGameplayTagContainer(),
			FGameplayEventTagMulticastDelegate::FDelegate::CreateLambda([this](FGameplayTag Tag, const FGameplayEventData* Data)
			{
				Events.Add({Tag, *Data});
			}));
		// The router's end delegate is registered first. Any inline dispatch would already be visible here.
		EndHandle = ASC->OnAbilityEnded.AddLambda([this](const FAbilityEndedData&) { EventCountsAtEnd.Add(Events.Num()); });
	}

	AProjectRTestPawn* SpawnPawn()
	{
		AProjectRTestPawn* Result = World->SpawnActor<AProjectRTestPawn>();
		Result->GetProjectRAbilitySystemComponent()->InitAbilityActorInfo(Result, Result);
		Result->GetActionStateViewComponent()->bShowDebug = false;
		// A mapless world has no game mode to dispatch actor BeginPlay.
		if (!Result->HasActorBegunPlay()) { Result->DispatchBeginPlay(); }
		return Result;
	}

	~FFixture()
	{
		ASC->RemoveGameplayEventTagContainerDelegate(FGameplayTagContainer(), EventHandle);
		ASC->OnAbilityEnded.Remove(EndHandle);
	}

	void Send(FGameplayTag Tag)
	{
		FGameplayEventData Payload;
		Payload.EventTag = Tag;
		ASC->HandleGameplayEvent(Tag, &Payload);
	}

	void Start(EState State)
	{
		if (State == EState::BasicAttack) { Send(Event_Input_BasicAttack); }
		else if (State == EState::Dodge) { Send(Event_Input_Dodge); }
		else if (State == EState::Aiming || State == EState::Casting)
		{
			Send(Event_Input_Skill_Q);
			if (State == EState::Casting) { Send(Event_Input_Confirm); }
		}
		Events.Reset();
	}

	bool Input(EIntent Intent) { return Router->HandleIntent(Intent, Location); }

	void Advance(float Seconds)
	{
		TestWorld.Advance(Seconds);
	}

	int32 Count(FGameplayTag Tag) const
	{
		return Events.FilterByPredicate([Tag](const FEvent& Event) { return Event.Tag == Tag; }).Num();
	}

	void ExpectPath(FAutomationTestBase& Test)
	{
		// With no navigation, an accepted request still proves the move component was called.
		Test.AddExpectedError(TEXT("UNavigationSystemV1::SimpleMoveToActor called for NavSys:None"), EAutomationExpectedErrorFlags::Contains, 1);
	}
};

FGameplayTag IntentTag(EIntent Intent)
{
	switch (Intent)
	{
	case EIntent::Attack: return Event_Input_BasicAttack;
	case EIntent::Skill_Q: return Event_Input_Skill_Q;
	case EIntent::Skill_W: return Event_Input_Skill_W;
	case EIntent::Skill_E: return Event_Input_Skill_E;
	case EIntent::Skill_R: return Event_Input_Skill_R;
	case EIntent::Dodge: return Event_Input_Dodge;
	default: return FGameplayTag();
	}
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRChargeMoveTest, "ProjectR.Combat.SkillCharged.Move",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectRChargeMoveTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRInputRouterTests;
	FFixture F;
	const auto Handle = F.ASC->GiveAbility(FGameplayAbilitySpec(UProjectRTestChargedProjectile::StaticClass(), 1));
	auto* Skill = CastChecked<UProjectRTestChargedProjectile>(F.ASC->FindAbilitySpecFromHandle(Handle)->GetPrimaryInstance());
	Skill->Configure();
	if (!TestTrue(TEXT("Aim Q"), F.ASC->TryActivateAbility(Handle))) { return false; }
	AddExpectedError(TEXT("UNavigationSystemV1::SimpleMoveToActor called for NavSys:None"), EAutomationExpectedErrorFlags::Contains, 2);
	F.Move->RequestMoveTo(F.Location);
	TestEqual(TEXT("Already moving"), F.Move->GetMoveState(), EProjectRMoveState::Move);
	F.Input(EIntent::Attack);
	TestEqual(TEXT("Charge stops movement"), F.Move->GetMoveState(), EProjectRMoveState::Idle);
	TestTrue(TEXT("Charging"), Skill->IsCharging());
	TestFalse(TEXT("Confirm is not held attack"), F.Router->IsAttackHeld());
	TestEqual(TEXT("Movement blocked"), F.Move->RequestMoveTo(F.Location), EProjectRMoveRequestResult::Blocked);
	TestTrue(TEXT("Move cancels and passes"), F.Input(EIntent::Move));
	TestFalse(TEXT("Charge ended"), Skill->IsActive());
	TestFalse(TEXT("No cooldown"), F.ASC->HasMatchingGameplayTag(Cooldown_Skill_Q));
	F.Input(EIntent::AttackReleased);
	F.Advance(0.6f);
	TestEqual(TEXT("No repeated attack"), F.Count(Event_Input_BasicAttack), 0);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRInputRouterTest, "ProjectR.Input.Router", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRInputRouterTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	const TArray<FString> States = {TEXT("None"), TEXT("BasicAttack"), TEXT("Aiming"), TEXT("Casting"), TEXT("Dodge")};
	const TArray<FString> Intents = {TEXT("Move"), TEXT("Attack"), TEXT("Skill_Q"), TEXT("Skill_W"), TEXT("Skill_E"), TEXT("Skill_R"), TEXT("Dodge")};
	for (const FString& State : States)
	{
		for (const FString& Intent : Intents)
		{
			const FString Case = TEXT("Rules.") + State + TEXT(".") + Intent;
			OutBeautifiedNames.Add(Case);
			OutTestCommands.Add(Case);
		}
	}
	const TArray<FString> Cases = {
		TEXT("Expiry"), TEXT("LateCastingBuffer"), TEXT("LatestSkillWins"), TEXT("PendingReplacedByAttack"), TEXT("AttackReplacedByPending"),
		TEXT("BufferedAttackSupersededBySkill"), TEXT("BufferedAttackSupersededByDodge"),
		TEXT("ReadyPendingMoveSupersededByDodge"),
		TEXT("PendingNormalEnd"), TEXT("PendingCanceledEnd"), TEXT("FlushKeepsBlocked"), TEXT("FlushKeepsIgnored"),
		TEXT("HoldRepeat"), TEXT("ReleaseStopsRepeat"), TEXT("BufferedReleaseStaysReleased"), TEXT("HoldSlotPriority"), TEXT("HoldBufferedPriority"), TEXT("CancelNeverRepeats"),
		TEXT("AttackReleased"), TEXT("ReleaseOutsideAttack"), TEXT("ConfirmIsNotHeld"), TEXT("Payload"), TEXT("MovePressState"),
		TEXT("PawnChange"), TEXT("PawnChangeClearsTimer"), TEXT("EndPlayClearsTimer"), TEXT("MissingPieces"), TEXT("BlockMoveRejected")};
	OutBeautifiedNames.Append(Cases);
	OutTestCommands.Append(Cases);
}

bool FProjectRInputRouterTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRInputRouterTests;
	FFixture F;
	TestEqual(TEXT("Test ability set grants four slots"), F.Granted, 4);
	auto Buffered = [this, &F](EIntent Intent)
	{
		const TOptional<EIntent> Actual = F.Router->GetBufferedIntent();
		if (TestTrue(TEXT("Combat buffer exists"), Actual.IsSet())) { TestEqual(TEXT("Buffered intent"), Actual.GetValue(), Intent); }
		TestFalse(TEXT("Shared slot is not a pending move"), F.Router->HasPendingMove());
	};
	auto Empty = [this, &F]()
	{
		TestFalse(TEXT("No combat buffer"), F.Router->GetBufferedIntent().IsSet());
		TestFalse(TEXT("No pending move"), F.Router->HasPendingMove());
	};
	if (Parameters.StartsWith(TEXT("Rules.")))
	{
		TArray<FString> Parts;
		Parameters.ParseIntoArray(Parts, TEXT("."));
		const TArray<FString> StateNames = {TEXT("None"), TEXT("BasicAttack"), TEXT("Aiming"), TEXT("Casting"), TEXT("Dodge")};
		const TArray<FString> IntentNames = {TEXT("Move"), TEXT("Attack"), TEXT("AttackReleased"), TEXT("Skill_Q"), TEXT("Skill_W"), TEXT("Skill_E"), TEXT("Skill_R"), TEXT("Dodge")};
		const EState State = static_cast<EState>(StateNames.IndexOfByKey(Parts[1]));
		const EIntent Intent = static_cast<EIntent>(IntentNames.IndexOfByKey(Parts[2]));
		F.Start(State);
		TestEqual(TEXT("Fixture reaches requested state"), F.View->GetActionState(), State);
		enum EDecision { Pass, Ignore, Buffer, Pending, Confirm, CancelMove };
		// Independent expectations transcribed from the task table; skill columns also cover empty E/R slots.
		const EDecision ExpectedDecisions[5][7] = {
			{Pass, Pass, Pass, Pass, Pass, Pass, Pass},
			{Pending, Buffer, Pass, Pass, Pass, Pass, Pass},
			{CancelMove, Confirm, Pass, Pass, Pass, Pass, Pass},
			{Ignore, Ignore, Buffer, Buffer, Buffer, Buffer, Pass},
			{Ignore, Buffer, Buffer, Buffer, Buffer, Buffer, Ignore}};
		const int32 Column = Intent == EIntent::Move ? 0 : Intent == EIntent::Attack ? 1 : static_cast<int32>(Intent) - 1;
		const EDecision Decision = ExpectedDecisions[static_cast<int32>(State)][Column];
		const bool bBuffer = Decision == Buffer;
		const bool bIgnore = Decision == Ignore;
		if (bBuffer) { F.Advance(State == EState::Dodge ? 0.15f : 0.35f); }
		const bool bMovePass = Intent == EIntent::Move && (State == EState::None || State == EState::Aiming);
		if (bMovePass) { F.ExpectPath(*this); }
		TestEqual(TEXT("Only passing moves return accepted"), F.Input(Intent), bMovePass);
		if (bBuffer)
		{
			Buffered(Intent);
			TestEqual(TEXT("Buffered input sends no event before flush"), F.Events.Num(), 0);
			F.Advance(0.20f);
			TestEqual(TEXT("Buffered event dispatches once after end"), F.Count(IntentTag(Intent)), 1);
			Empty();
		}
		else if (bIgnore)
		{
			TestEqual(TEXT("Ignored input sends nothing"), F.Events.Num(), 0);
			Empty();
			TestFalse(TEXT("Ignored attack does not become held"), F.Router->IsAttackHeld());
		}
		else if (Intent == EIntent::Move && State == EState::BasicAttack)
		{
			TestTrue(TEXT("Move held in shared slot"), F.Router->HasPendingMove());
			TestEqual(TEXT("MoveRequested sent once"), F.Count(Event_Input_MoveRequested), 1);
			TestEqual(TEXT("Move waits for swing"), F.Move->GetMoveState(), EProjectRMoveState::Idle);
		}
		else if (Intent == EIntent::Move)
		{
			TestEqual(TEXT("Move component received request"), F.Move->GetMoveState(), EProjectRMoveState::Move);
			TestEqual(TEXT("Only aiming move sends Cancel"), F.Count(Event_Input_Cancel), State == EState::Aiming ? 1 : 0);
			TestEqual(TEXT("Move leaves no action state"), F.View->GetActionState(), EState::None);
		}
		else
		{
			const FGameplayTag ExpectedTag = Intent == EIntent::Attack && State == EState::Aiming ? FGameplayTag(Event_Input_Confirm) : IntentTag(Intent);
			TestEqual(TEXT("One passing event"), F.Events.Num(), 1);
			TestEqual(TEXT("Correct event routed"), F.Count(ExpectedTag), 1);
			if (Intent == EIntent::Attack && State == EState::Aiming)
			{
				TestEqual(TEXT("Confirm enters casting"), F.View->GetActionState(), EState::Casting);
				TestFalse(TEXT("Confirm does not hold attack"), F.Router->IsAttackHeld());
			}
		}
	}
	else if (Parameters == TEXT("Expiry"))
	{
		F.Start(EState::Casting);
		F.Input(EIntent::Skill_W);
		TestTrue(TEXT("Positive remaining window"), F.Router->GetBufferedTimeRemaining() > 0.f);
		F.Advance(0.22f);
		Empty();
		TestEqual(TEXT("Expired buffer reports zero time"), F.Router->GetBufferedTimeRemaining(), 0.f);
		F.Advance(0.4f);
		TestEqual(TEXT("Expired skill never sends event"), F.Events.Num(), 0);
	}
	else if (Parameters == TEXT("LateCastingBuffer"))
	{
		F.Start(EState::Casting);
		F.Advance(0.35f);
		F.Input(EIntent::Skill_W);
		TestEqual(TEXT("No inline dispatch"), F.Events.Num(), 0);
		F.Advance(0.20f);
		TestEqual(TEXT("Late skill dispatches after casting"), F.Count(Event_Input_Skill_W), 1);
		TestEqual(TEXT("New skill aiming"), F.View->GetActionState(), EState::Aiming);
		if (TestTrue(TEXT("Casting end recorded"), !F.EventCountsAtEnd.IsEmpty()))
		{
			TestEqual(TEXT("No activation inside end callback"), F.EventCountsAtEnd[0], 0);
		}
	}
	else if (Parameters == TEXT("LatestSkillWins"))
	{
		F.Start(EState::Casting);
		F.Advance(0.35f);
		F.Input(EIntent::Skill_Q);
		F.Advance(0.02f);
		F.Input(EIntent::Skill_W);
		Buffered(EIntent::Skill_W);
		F.Advance(0.20f);
		TestEqual(TEXT("Older skill not sent"), F.Count(Event_Input_Skill_Q), 0);
		TestEqual(TEXT("Latest skill sent"), F.Count(Event_Input_Skill_W), 1);
	}
	else if (Parameters == TEXT("BufferedAttackSupersededBySkill") || Parameters == TEXT("BufferedAttackSupersededByDodge"))
	{
		const bool bSkill = Parameters == TEXT("BufferedAttackSupersededBySkill");
		// Keep the old entry alive beyond the entire dodge, so expiry cannot hide a replay bug.
		F.Router->BufferWindow = 1.f;
		F.Start(EState::BasicAttack);
		F.Input(EIntent::Attack);
		Buffered(EIntent::Attack);
		bool bAttackCanceled = false;
		const FDelegateHandle CancelHandle = F.ASC->OnAbilityEnded.AddLambda([&bAttackCanceled](const FAbilityEndedData& Data)
		{
			if (Data.AbilityThatEnded && Data.AbilityThatEnded->IsA<UProjectRAbility_BasicAttack>())
			{
				bAttackCanceled = Data.bWasCancelled;
			}
		});
		F.Input(bSkill ? EIntent::Skill_Q : EIntent::Dodge);
		F.ASC->OnAbilityEnded.Remove(CancelHandle);
		TestTrue(TEXT("Immediate input cancels the basic attack"), bAttackCanceled);
		TestEqual(TEXT("New input passes once"), F.Count(bSkill ? FGameplayTag(Event_Input_Skill_Q) : FGameplayTag(Event_Input_Dodge)), 1);
		Empty();
		F.Advance(0.03f);
		TestEqual(TEXT("Queued flush never confirms the new skill"), F.Count(Event_Input_Confirm), 0);
		TestEqual(TEXT("Queued flush preserves the new action"), F.View->GetActionState(), bSkill ? EState::Aiming : EState::Dodge);
		Empty();
		F.Advance(0.4f);
		TestEqual(TEXT("Superseded attack never activates"), F.Count(Event_Input_BasicAttack), 0);
		TestEqual(TEXT("No delayed confirm"), F.Count(Event_Input_Confirm), 0);
		TestEqual(TEXT("Skill stays aiming; dodge finishes idle"), F.View->GetActionState(), bSkill ? EState::Aiming : EState::None);
		Empty();
	}
	else if (Parameters == TEXT("PendingReplacedByAttack") || Parameters == TEXT("AttackReplacedByPending"))
	{
		F.Start(EState::BasicAttack);
		F.Advance(0.35f);
		const bool bPendingLast = Parameters == TEXT("AttackReplacedByPending");
		F.Input(bPendingLast ? EIntent::Attack : EIntent::Move);
		F.Input(bPendingLast ? EIntent::Move : EIntent::Attack);
		F.Input(EIntent::AttackReleased);
		if (bPendingLast)
		{
			TestTrue(TEXT("Pending move replaces combat buffer"), F.Router->HasPendingMove());
			TestFalse(TEXT("No separate combat slot"), F.Router->GetBufferedIntent().IsSet());
			F.ExpectPath(*this);
		}
		else { Buffered(EIntent::Attack); }
		F.Advance(0.20f);
		TestEqual(TEXT("Only winning attack is dispatched"), F.Count(Event_Input_BasicAttack), bPendingLast ? 0 : 1);
		TestEqual(TEXT("Only winning move is run"), F.Move->GetMoveState(), bPendingLast ? EProjectRMoveState::Move : EProjectRMoveState::Idle);
		Empty();
	}
	else if (Parameters == TEXT("ReadyPendingMoveSupersededByDodge"))
	{
		F.Start(EState::BasicAttack);
		F.Input(EIntent::Move);
		TestTrue(TEXT("Right click stores pending move"), F.Router->HasPendingMove());
		FGameplayAbilitySpec* Spec = F.ASC->FindAbilitySpecFromClass(UProjectRAbility_BasicAttack::StaticClass());
		UGameplayAbility* Attack = Spec ? Spec->GetPrimaryInstance() : nullptr;
		if (!TestNotNull(TEXT("Active basic attack instance"), Attack)) { return false; }
		UFunction* EndFunction = Attack->FindFunction(TEXT("K2_EndAbility"));
		if (!TestNotNull(TEXT("Reflected normal-end function"), EndFunction)) { return false; }
		bool bEndedNormally = false;
		const FDelegateHandle NormalEndHandle = F.ASC->OnAbilityEnded.AddLambda([&bEndedNormally](const FAbilityEndedData& Data)
		{
			if (Data.AbilityThatEnded && Data.AbilityThatEnded->IsA<UProjectRAbility_BasicAttack>())
			{
				bEndedNormally = !Data.bWasCancelled;
			}
		});
		// End the real ability normally outside World.Tick, using its reflected End Ability
		// entry point (protected in C++). This leaves its next-tick flush queued deterministically.
		Attack->ProcessEvent(EndFunction, nullptr);
		F.ASC->OnAbilityEnded.Remove(NormalEndHandle);
		TestTrue(TEXT("Attack ended normally"), bEndedNormally);
		TestEqual(TEXT("Normal end clears action state"), F.View->GetActionState(), EState::None);
		TestTrue(TEXT("Pending move still waits for queued flush"), F.Router->HasPendingMove());
		TestEqual(TEXT("No move before flush"), F.Move->GetMoveState(), EProjectRMoveState::Idle);
		F.Input(EIntent::Dodge);
		TestEqual(TEXT("Dodge passes before flush"), F.Count(Event_Input_Dodge), 1);
		TestEqual(TEXT("Dodge is active"), F.View->GetActionState(), EState::Dodge);
		Empty();
		F.Advance(0.03f);
		TestEqual(TEXT("First flush cannot run old move"), F.Move->GetMoveState(), EProjectRMoveState::Idle);
		Empty();
		// No expected navigation warning: the discarded move must never reach RequestMoveTo.
		F.Advance(0.4f);
		TestEqual(TEXT("Dodge finishes normally"), F.View->GetActionState(), EState::None);
		TestEqual(TEXT("Post-dodge flush never runs old move"), F.Move->GetMoveState(), EProjectRMoveState::Idle);
		TestEqual(TEXT("Only original move intent was sent"), F.Count(Event_Input_MoveRequested), 1);
		Empty();
	}
	else if (Parameters == TEXT("PendingNormalEnd") || Parameters == TEXT("PendingCanceledEnd"))
	{
		F.Start(EState::BasicAttack);
		F.Input(EIntent::Move);
		F.Advance(0.25f);
		TestTrue(TEXT("Pending move outlives buffer window"), F.Router->HasPendingMove());
		if (Parameters == TEXT("PendingCanceledEnd"))
		{
			F.Input(EIntent::Skill_Q);
			Empty();
			F.Advance(0.4f);
			TestEqual(TEXT("Canceled swing never moves"), F.Move->GetMoveState(), EProjectRMoveState::Idle);
		}
		else
		{
			F.ExpectPath(*this);
			F.Advance(0.35f);
			Empty();
			TestEqual(TEXT("Normal swing runs pending move"), F.Move->GetMoveState(), EProjectRMoveState::Move);
		}
	}
	else if (Parameters == TEXT("FlushKeepsBlocked") || Parameters == TEXT("FlushKeepsIgnored"))
	{
		F.Start(EState::Dodge);
		F.Input(Parameters == TEXT("FlushKeepsIgnored") ? EIntent::Attack : EIntent::Skill_W);
		const FGameplayTag ExtraState = Parameters == TEXT("FlushKeepsIgnored") ? FGameplayTag(State_Casting) : FGameplayTag(State_Dodge);
		// Keep a real state tag through a real ability-end notification, without overlapping states during a tick.
		F.ASC->AddLooseGameplayTag(ExtraState);
		F.ASC->CancelAllAbilities();
		F.Advance(0.03f);
		Buffered(Parameters == TEXT("FlushKeepsIgnored") ? EIntent::Attack : EIntent::Skill_W);
		TestEqual(TEXT("Still disallowed entry sends nothing"), F.Events.Num(), 0);
		TestTrue(TEXT("Flush did not refresh expiry"), F.Router->GetBufferedTimeRemaining() < 0.2f);
		F.ASC->RemoveLooseGameplayTag(ExtraState);
		F.Advance(0.2f);
		Empty();
	}
	else if (Parameters == TEXT("HoldRepeat") || Parameters == TEXT("ReleaseStopsRepeat") || Parameters == TEXT("CancelNeverRepeats"))
	{
		F.Input(EIntent::Attack);
		TestTrue(TEXT("Attack press marks held"), F.Router->IsAttackHeld());
		if (Parameters == TEXT("ReleaseStopsRepeat")) { F.Input(EIntent::AttackReleased); }
		if (Parameters == TEXT("CancelNeverRepeats")) { F.ASC->CancelAllAbilities(); }
		F.Advance(0.55f);
		const bool bRepeat = Parameters == TEXT("HoldRepeat");
		TestEqual(TEXT("Only a held normal end repeats"), F.Count(Event_Input_BasicAttack), bRepeat ? 2 : 1);
		TestEqual(TEXT("Repeat state"), F.View->GetActionState(), bRepeat ? EState::BasicAttack : EState::None);
		if (bRepeat)
		{
			if (TestTrue(TEXT("End recorded"), !F.EventCountsAtEnd.IsEmpty()))
			{
				TestEqual(TEXT("Repeat deferred beyond end callback"), F.EventCountsAtEnd[0], 1);
			}
			const FGameplayAbilityTargetData* Target = F.Events.Last().Payload.TargetData.Get(0);
			if (TestNotNull(TEXT("Repeated attack has payload"), Target)) { TestEqual(TEXT("Repeat uses last attack location"), Target->GetEndPoint(), F.Location); }
			F.Input(EIntent::AttackReleased);
			F.Advance(0.55f);
			TestEqual(TEXT("Release also stops subsequent repeats"), F.Count(Event_Input_BasicAttack), 2);
		}
	}
	else if (Parameters == TEXT("BufferedReleaseStaysReleased"))
	{
		F.Start(EState::Dodge);
		F.Advance(0.15f);
		F.Input(EIntent::Attack);
		F.Input(EIntent::AttackReleased);
		TestFalse(TEXT("Release clears held during dodge"), F.Router->IsAttackHeld());
		F.Advance(0.2f);
		TestEqual(TEXT("Buffered tap still attacks once"), F.Count(Event_Input_BasicAttack), 1);
		TestFalse(TEXT("Flush does not restore held flag"), F.Router->IsAttackHeld());
		F.Advance(0.6f);
		TestEqual(TEXT("Buffered tap never repeats"), F.Count(Event_Input_BasicAttack), 1);
	}
	else if (Parameters == TEXT("HoldSlotPriority"))
	{
		F.Input(EIntent::Attack);
		F.Input(EIntent::Move);
		F.ExpectPath(*this);
		F.Advance(0.55f);
		TestEqual(TEXT("Pending slot suppresses repeat on this end"), F.Count(Event_Input_BasicAttack), 1);
		TestEqual(TEXT("Pending move wins"), F.Move->GetMoveState(), EProjectRMoveState::Move);
	}
	else if (Parameters == TEXT("HoldBufferedPriority"))
	{
		F.Input(EIntent::Attack);
		F.Advance(0.35f);
		F.Input(EIntent::Attack);
		F.Advance(0.20f);
		TestEqual(TEXT("Buffered attack suppresses extra hold-repeat"), F.Count(Event_Input_BasicAttack), 2);
		TestEqual(TEXT("Buffered attack activated"), F.View->GetActionState(), EState::BasicAttack);
		Empty();
	}
	else if (Parameters == TEXT("AttackReleased") || Parameters == TEXT("ReleaseOutsideAttack"))
	{
		if (Parameters == TEXT("AttackReleased")) { F.Input(EIntent::Attack); }
		F.Events.Reset();
		F.Input(EIntent::AttackReleased);
		TestFalse(TEXT("Release clears held flag"), F.Router->IsAttackHeld());
		TestEqual(TEXT("Release during basic attack or idle"), F.Count(Event_Input_AttackReleased), Parameters == TEXT("AttackReleased") ? 1 : 0);
	}
	else if (Parameters == TEXT("ConfirmIsNotHeld"))
	{
		F.Start(EState::Aiming);
		F.Input(EIntent::AttackReleased);
		TestEqual(TEXT("Aiming forwards release"), F.Count(Event_Input_AttackReleased), 1);
		F.Input(EIntent::Attack);
		TestFalse(TEXT("Confirm never holds attack"), F.Router->IsAttackHeld());
		F.Advance(0.6f);
		TestEqual(TEXT("Confirm never repeats basic attack"), F.Count(Event_Input_BasicAttack), 0);
	}
	else if (Parameters == TEXT("Payload"))
	{
		F.Input(EIntent::Skill_Q);
		for (const FGameplayAbilitySpec& Spec : F.ASC->GetActivatableAbilities())
		{
			if (Spec.Ability->GetClass() == UProjectRAbility_Skill_TestA::StaticClass())
			{
				const UProjectRAbility_Skill_TestA* Skill = Cast<UProjectRAbility_Skill_TestA>(Spec.GetPrimaryInstance());
				if (TestNotNull(TEXT("Skill instance activated by router"), Skill))
				{
					const FGameplayAbilityTargetData* Target = Skill->GetActivationEventData().TargetData.Get(0);
					if (TestNotNull(TEXT("Target data copied by ability"), Target))
					{
						TestEqual(TEXT("LocationInfo target shape"), Target->GetScriptStruct(), FGameplayAbilityTargetData_LocationInfo::StaticStruct());
						TestEqual(TEXT("Cursor location preserved"), Target->GetEndPoint(), F.Location);
						const auto* LocationInfo = static_cast<const FGameplayAbilityTargetData_LocationInfo*>(Target);
						TestEqual(TEXT("Literal transform target type"), LocationInfo->TargetLocation.LocationType.GetValue(), EGameplayAbilityTargetingLocationType::LiteralTransform);
					}
				}
			}
		}
	}
	else if (Parameters == TEXT("MovePressState"))
	{
		TestTrue(TEXT("Idle permits stop on move press"), F.Router->CanStartMove());
		F.Start(EState::BasicAttack);
		TestFalse(TEXT("Attack press does not stop movement"), F.Router->CanStartMove());
		F.ASC->CancelAllAbilities();
		F.Start(EState::Aiming);
		TestTrue(TEXT("Aiming permits stop on press"), F.Router->CanStartMove());
		F.Send(Event_Input_Confirm);
		TestFalse(TEXT("Casting press does not stop movement"), F.Router->CanStartMove());
		F.Input(EIntent::Dodge);
		TestFalse(TEXT("Dodge press does not stop movement"), F.Router->CanStartMove());
	}
	else if (Parameters == TEXT("PawnChange") || Parameters == TEXT("PawnChangeClearsTimer"))
	{
		F.Input(EIntent::Attack);
		F.Input(EIntent::Move);
		if (Parameters == TEXT("PawnChangeClearsTimer")) { F.ASC->CancelAllAbilities(); }
		AProjectRTestPawn* NewPawn = F.SpawnPawn();
		F.Controller->Possess(NewPawn);
		TestFalse(TEXT("Old ASC end delegate unbound"), F.ASC->OnAbilityEnded.IsBoundToObject(F.Router));
		TestTrue(TEXT("New ASC end delegate bound"), NewPawn->GetProjectRAbilitySystemComponent()->OnAbilityEnded.IsBoundToObject(F.Router));
		Empty();
		TestFalse(TEXT("Pawn change clears held attack"), F.Router->IsAttackHeld());
		// A surviving old-pawn end delegate would schedule a flush for this new pawn.
		F.ASC->CancelAllAbilities();
		F.Advance(0.05f);
		TestEqual(TEXT("New pawn remains idle after old end/timer"), NewPawn->GetActionStateViewComponent()->GetActionState(), EState::None);
		F.ExpectPath(*this);
		TestTrue(TEXT("Router accepts move on new pawn"), F.Input(EIntent::Move));
		TestEqual(TEXT("New move component used"), NewPawn->GetMoveCommandComponent()->GetMoveState(), EProjectRMoveState::Move);
		TestEqual(TEXT("Old move component untouched"), F.Move->GetMoveState(), EProjectRMoveState::Idle);
	}
	else if (Parameters == TEXT("EndPlayClearsTimer"))
	{
		F.Start(EState::Dodge);
		F.Input(EIntent::Skill_W);
		F.ASC->CancelAllAbilities();
		F.Router->DestroyComponent();
		TestFalse(TEXT("EndPlay unbinds ASC end delegate"), F.ASC->OnAbilityEnded.IsBoundToObject(F.Router));
		F.Advance(0.05f);
		TestEqual(TEXT("Destroyed router's queued flush sends nothing"), F.Events.Num(), 0);
		F.Send(Event_Input_Dodge);
		F.ASC->CancelAllAbilities();
		F.Events.Reset();
		F.Advance(0.05f);
		TestEqual(TEXT("Destroyed router unbound from later ends"), F.Events.Num(), 0);
	}
	else if (Parameters == TEXT("MissingPieces"))
	{
		APawn* IncompletePawn = F.World->SpawnActor<APawn>();
		AddExpectedError(TEXT("missing pawn/ASC/action state/move command"), EAutomationExpectedErrorFlags::Contains, 1);
		F.Controller->Possess(IncompletePawn);
		F.Input(EIntent::Attack);
		F.Input(EIntent::Skill_Q);
		TestEqual(TEXT("Missing pieces drop all events"), F.Events.Num(), 0);
		TestFalse(TEXT("Dropped attack is not held"), F.Router->IsAttackHeld());
		Empty();
	}
	else if (Parameters == TEXT("BlockMoveRejected"))
	{
		F.ASC->AddLooseGameplayTag(Block_Move);
		TestFalse(TEXT("Move return is false for blocked request"), F.Input(EIntent::Move));
		TestEqual(TEXT("Blocked move leaves Idle"), F.Move->GetMoveState(), EProjectRMoveState::Idle);
	}
	else { AddError(TEXT("Unknown input router case")); }
	return true;
}
#endif
