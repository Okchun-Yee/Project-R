#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AbilitySystem/ProjectRAbilitySet.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/Abilities/ProjectRAbility_BasicAttack.h"
#include "AbilitySystem/Abilities/ProjectRAbility_Dodge.h"
#include "AbilitySystem/Abilities/ProjectRAbility_SkillTest.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "Components/SceneComponent.h"
#include "CoreGlobals.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestPawn.h"
#include "UObject/UnrealType.h"

namespace ProjectRDodgeTests
{
using namespace ProjectRGameplayTags;

struct FFixture
{
	UWorld& World;
	AProjectRTestPawn& Pawn;
	UProjectRAbilitySystemComponent& ASC;
	TArray<bool> CanceledEnds;
	FDelegateHandle EndHandle;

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

	FFixture() : World(CreateWorld()), Pawn(*World.SpawnActor<AProjectRTestPawn>()), ASC(*Pawn.GetProjectRAbilitySystemComponent())
	{
		// The shared test pawn has no root; add one so facing can be observed.
		USceneComponent* Root = NewObject<USceneComponent>(&Pawn);
		Pawn.AddInstanceComponent(Root);
		Pawn.SetRootComponent(Root);
		Root->RegisterComponent();
		if (!Pawn.HasActorBegunPlay()) { Pawn.DispatchBeginPlay(); }
		ASC.InitAbilityActorInfo(&Pawn, &Pawn);
		UProjectRAbilitySet* Set = NewObject<UProjectRAbilitySet>();
		Set->Abilities = {
			{UProjectRAbility_BasicAttack::StaticClass(), Event_Input_BasicAttack},
			{UProjectRAbility_Dodge::StaticClass(), Event_Input_Dodge},
			{UProjectRAbility_Skill_TestA::StaticClass(), Event_Input_Skill_Q}};
		Set->GiveToAbilitySystem(ASC);
		EndHandle = ASC.OnAbilityEnded.AddLambda([this](const FAbilityEndedData& Data)
		{
			CanceledEnds.Add(Data.bWasCancelled);
		});
	}

	~FFixture()
	{
		ASC.OnAbilityEnded.Remove(EndHandle);
		ASC.CancelAllAbilities();
		GEngine->DestroyWorldContext(&World);
		World.DestroyWorld(false);
	}

	int32 Send(FGameplayTag Tag = Event_Input_Dodge, FGameplayEventData Data = FGameplayEventData())
	{
		Data.EventTag = Tag;
		return ASC.HandleGameplayEvent(Tag, &Data);
	}

	void Advance(float Seconds)
	{
		for (int32 Step = 0; Step < FMath::CeilToInt(Seconds / 0.01f); ++Step)
		{
			// TimerManager ticks once per engine frame; never restore the global counter.
			++GFrameCounter;
			World.Tick(LEVELTICK_All, 0.01f);
		}
	}
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRDodgeCooldownTest, "ProjectR.Dodge.Cooldown.BlocksThenReleases", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectRDodgeCooldownTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRDodgeTests;
	FFixture F;
	TestEqual(TEXT("First dodge activates"), F.Send(), 1);
	TestTrue(TEXT("Cooldown tag granted immediately"), F.ASC.HasMatchingGameplayTag(Cooldown_Dodge));
	F.Advance(0.4f);
	TestFalse(TEXT("Action phase has ended"), F.ASC.HasMatchingGameplayTag(State_Dodge));
	TestTrue(TEXT("Cooldown survives action end"), F.ASC.HasMatchingGameplayTag(Cooldown_Dodge));
	TestEqual(TEXT("Second dodge blocked after action end"), F.Send(), 0);
	F.Advance(4.5f);
	TestTrue(TEXT("Cooldown still present before five seconds"), F.ASC.HasMatchingGameplayTag(Cooldown_Dodge));
	TestEqual(TEXT("Still blocked just before expiry"), F.Send(), 0);
	F.Advance(0.2f);
	TestFalse(TEXT("Cooldown tag removed after five seconds from activation"), F.ASC.HasMatchingGameplayTag(Cooldown_Dodge));
	TestEqual(TEXT("Dodge activates after expiry"), F.Send(), 1);
	TestEqual(TEXT("New activation grants exactly one cooldown tag"), F.ASC.GetTagCount(Cooldown_Dodge), 1);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRDodgeDisabledCooldownTest, "ProjectR.Dodge.Cooldown.Disabled", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRDodgeDisabledCooldownTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	const TArray<FString> Cases = {TEXT("ZeroDuration"), TEXT("InvalidTag"), TEXT("BasicAttack"), TEXT("Skill")};
	OutBeautifiedNames.Append(Cases);
	OutTestCommands.Append(Cases);
}

bool FProjectRDodgeDisabledCooldownTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRDodgeTests;
	FFixture F;
	const bool bBasic = Parameters == TEXT("BasicAttack");
	const bool bSkill = Parameters == TEXT("Skill");
	UClass* Class = bBasic ? UProjectRAbility_BasicAttack::StaticClass() : bSkill ? UProjectRAbility_Skill_TestA::StaticClass() : UProjectRAbility_Dodge::StaticClass();
	FGameplayAbilitySpec* Spec = F.ASC.FindAbilitySpecFromClass(Class);
	if (!TestNotNull(TEXT("Granted spec"), Spec)) { return false; }
	auto* Ability = Cast<UProjectRGameplayAbility>(Spec->GetPrimaryInstance());
	if (!TestNotNull(TEXT("Instanced ability"), Ability)) { return false; }
	FFloatProperty* Duration = FindFProperty<FFloatProperty>(Class, TEXT("CooldownDuration"));
	FStructProperty* Tag = FindFProperty<FStructProperty>(Class, TEXT("CooldownTag"));
	if (!TestNotNull(TEXT("Duration property"), Duration) || !TestNotNull(TEXT("Tag property"), Tag)) { return false; }
	if (Parameters == TEXT("InvalidTag"))
	{
		*Tag->ContainerPtrToValuePtr<FGameplayTag>(Ability) = FGameplayTag();
	}
	else
	{
		if (bBasic || bSkill)
		{
			TestEqual(TEXT("Existing ability defaults to zero cooldown"), Duration->GetPropertyValue_InContainer(Ability), 0.f);
		}
		Duration->SetPropertyValue_InContainer(Ability, 0.f);
		*Tag->ContainerPtrToValuePtr<FGameplayTag>(Ability) = Cooldown_Dodge;
	}
	// A matching tag on the ASC must not block an ability whose cooldown is disabled.
	F.ASC.AddLooseGameplayTag(Cooldown_Dodge);
	TestTrue(TEXT("Disabled cooldown check always passes"), Ability->CheckCooldown(Spec->Handle, F.ASC.AbilityActorInfo.Get()));
	TestTrue(TEXT("Disabled cooldown exposes no blocking tags"), Ability->GetCooldownTags()->IsEmpty());
	const FGameplayTag Event = bBasic ? FGameplayTag(Event_Input_BasicAttack) : bSkill ? FGameplayTag(Event_Input_Skill_Q) : FGameplayTag(Event_Input_Dodge);
	TestEqual(TEXT("Ability activates despite matching loose tag"), F.Send(Event), 1);
	// Also exercise the shared apply path explicitly for abilities that do not commit on activation.
	Ability->ApplyCooldown(Spec->Handle, F.ASC.AbilityActorInfo.Get(), Ability->GetCurrentActivationInfo());
	TestEqual(TEXT("No cooldown effect created"), F.ASC.GetActiveEffects(FGameplayEffectQuery()).Num(), 0);
	TestEqual(TEXT("Only the original loose tag exists"), F.ASC.GetTagCount(Cooldown_Dodge), 1);
	if (bSkill) { F.Send(Event_Input_Confirm); }
	F.Advance(0.7f);
	TestFalse(TEXT("Action ends"), Spec->IsActive());
	TestEqual(TEXT("Can activate again without a cooldown wait"), F.Send(Event), 1);
	F.ASC.RemoveLooseGameplayTag(Cooldown_Dodge);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRDodgeDirectionTest, "ProjectR.Dodge.Direction", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRDodgeDirectionTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	const TArray<FString> Cases = {TEXT("CursorTarget"), TEXT("MissingTargetFallback"), TEXT("ZeroDistanceFallback"), TEXT("VerticalTargetFallback")};
	OutBeautifiedNames.Append(Cases);
	OutTestCommands.Append(Cases);
}

bool FProjectRDodgeDirectionTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRDodgeTests;
	FFixture F;
	F.Pawn.SetActorLocation(FVector(120.f, -230.f, 40.f));
	F.Pawn.SetActorRotation(FRotator(0.f, 37.f, 0.f));
	const FVector Forward = F.Pawn.GetActorForwardVector();
	const bool bCursor = Parameters == TEXT("CursorTarget");
	FGameplayEventData Payload;
	if (Parameters != TEXT("MissingTargetFallback"))
	{
		auto* Target = new FGameplayAbilityTargetData_LocationInfo();
		Target->TargetLocation.LocationType = EGameplayAbilityTargetingLocationType::LiteralTransform;
		const FVector Offset = bCursor ? FVector(-300.f, 400.f, 800.f) : Parameters == TEXT("VerticalTargetFallback") ? FVector(0.f, 0.f, 800.f) : FVector::ZeroVector;
		Target->TargetLocation.LiteralTransform.SetLocation(F.Pawn.GetActorLocation() + Offset);
		Payload.TargetData.Add(Target);
	}
	TestEqual(TEXT("Dodge activates"), F.Send(Event_Input_Dodge, Payload), 1);
	const FVector Expected = bCursor ? FVector(-0.6f, 0.8f, 0.f) : Forward;
	TestTrue(TEXT("Faces flattened cursor direction or original forward immediately"), F.Pawn.GetActorForwardVector().Equals(Expected, 0.001f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRDodgeNoMovementTest, "ProjectR.Dodge.NoCharacterMovement.EndsNormally", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectRDodgeNoMovementTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRDodgeTests;
	FFixture F;
	TestNull(TEXT("Test pawn has no character movement"), F.Pawn.FindComponentByClass<UCharacterMovementComponent>());
	const FVector Start = F.Pawn.GetActorLocation();
	TestEqual(TEXT("Dodge activates without movement component"), F.Send(), 1);
	TestTrue(TEXT("Owns dodge state"), F.ASC.HasMatchingGameplayTag(State_Dodge));
	TestTrue(TEXT("Owns movement block"), F.ASC.HasMatchingGameplayTag(Block_Move));
	F.Advance(0.2f);
	TestTrue(TEXT("Action remains active before fallback expires"), F.ASC.HasMatchingGameplayTag(State_Dodge));
	F.Advance(0.2f);
	TestFalse(TEXT("Dodge state cleared after fallback"), F.ASC.HasMatchingGameplayTag(State_Dodge));
	TestFalse(TEXT("Movement block cleared"), F.ASC.HasMatchingGameplayTag(Block_Move));
	if (TestEqual(TEXT("Exactly one ability end"), F.CanceledEnds.Num(), 1))
	{
		TestFalse(TEXT("End was normal"), F.CanceledEnds[0]);
	}
	TestTrue(TEXT("Cooldown outlives action"), F.ASC.HasMatchingGameplayTag(Cooldown_Dodge));
	TestTrue(TEXT("No displacement without movement component"), F.Pawn.GetActorLocation().Equals(Start));
	F.Advance(1.2f);
	TestEqual(TEXT("No later safety-net end"), F.CanceledEnds.Num(), 1);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRDodgeMovementCompletionTest, "ProjectR.Dodge.CharacterMovement.Completion", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRDodgeMovementCompletionTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	const TArray<FString> Cases = {TEXT("PhaseFinishesFirst"), TEXT("MovementFinishesFirst")};
	OutBeautifiedNames.Append(Cases);
	OutTestCommands.Append(Cases);
}

bool FProjectRDodgeMovementCompletionTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRDodgeTests;
	FFixture F;
	ACharacter* Character = F.World.SpawnActor<ACharacter>();
	if (!TestNotNull(TEXT("Real character spawned"), Character)) { return false; }
	// Flying and disabled collision isolate GAS root motion from floors, gravity and possession.
	Character->SetActorEnableCollision(false);
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	if (!TestNotNull(TEXT("Real character movement component"), Movement)) { return false; }
	Movement->bRunPhysicsWithNoController = true;
	Movement->SetMovementMode(MOVE_Flying);
	if (!Character->HasActorBegunPlay()) { Character->DispatchBeginPlay(); }
	auto* ASC = NewObject<UProjectRAbilitySystemComponent>(Character);
	Character->AddInstanceComponent(ASC);
	ASC->RegisterComponent();
	ASC->InitAbilityActorInfo(Character, Character);
	TestTrue(TEXT("GAS uses the character movement component"), ASC->AbilityActorInfo->MovementComponent.Get() == Movement);
	auto* Set = NewObject<UProjectRAbilitySet>();
	Set->Abilities = {{UProjectRAbility_Dodge::StaticClass(), Event_Input_Dodge}};
	Set->GiveToAbilitySystem(*ASC);
	FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromClass(UProjectRAbility_Dodge::StaticClass());
	if (!TestNotNull(TEXT("Granted character dodge"), Spec)) { return false; }
	UGameplayAbility* Ability = Spec->GetPrimaryInstance();
	if (!TestNotNull(TEXT("Instanced character dodge"), Ability)) { return false; }
	FFloatProperty* PhaseDuration = FindFProperty<FFloatProperty>(Ability->GetClass(), TEXT("DodgeDuration"));
	FFloatProperty* MoveDuration = FindFProperty<FFloatProperty>(Ability->GetClass(), TEXT("DodgeMoveDuration"));
	FFloatProperty* Distance = FindFProperty<FFloatProperty>(Ability->GetClass(), TEXT("DodgeDistance"));
	if (!TestNotNull(TEXT("Phase duration property"), PhaseDuration)
		|| !TestNotNull(TEXT("Move duration property"), MoveDuration)
		|| !TestNotNull(TEXT("Distance property"), Distance)) { return false; }
	const bool bPhaseFirst = Parameters == TEXT("PhaseFinishesFirst");
	PhaseDuration->SetPropertyValue_InContainer(Ability, bPhaseFirst ? 0.1f : 0.5f);
	MoveDuration->SetPropertyValue_InContainer(Ability, 0.3f);
	Distance->SetPropertyValue_InContainer(Ability, 500.f);
	const FDelegateHandle EndHandle = ASC->OnAbilityEnded.AddLambda([&F](const FAbilityEndedData& Data)
	{
		F.CanceledEnds.Add(Data.bWasCancelled);
	});
	const FVector Start = Character->GetActorLocation();
	FGameplayEventData Payload;
	Payload.EventTag = Event_Input_Dodge;
	TestEqual(TEXT("Character dodge activates"), ASC->HandleGameplayEvent(Event_Input_Dodge, &Payload), 1);
	// In either order, the first completion must preserve the ability and both owned tags.
	F.Advance(bPhaseFirst ? 0.2f : 0.4f);
	TestTrue(TEXT("Ability remains active after only one completion"), Spec->IsActive());
	TestTrue(TEXT("State.Dodge remains until both finish"), ASC->HasMatchingGameplayTag(State_Dodge));
	TestTrue(TEXT("Block.Move remains until both finish"), ASC->HasMatchingGameplayTag(Block_Move));
	TestEqual(TEXT("No premature ability end"), F.CanceledEnds.Num(), 0);
	F.Advance(0.2f);
	TestFalse(TEXT("Ability ends after both completions"), Spec->IsActive());
	TestFalse(TEXT("State.Dodge removed"), ASC->HasMatchingGameplayTag(State_Dodge));
	TestFalse(TEXT("Block.Move removed"), ASC->HasMatchingGameplayTag(Block_Move));
	if (TestEqual(TEXT("Exactly one ability end"), F.CanceledEnds.Num(), 1))
	{
		TestFalse(TEXT("Completion ends normally"), F.CanceledEnds[0]);
	}
	const double HorizontalDistance = FVector::Dist2D(Start, Character->GetActorLocation());
	AddInfo(FString::Printf(TEXT("Character dodge horizontal displacement: %.2f cm (expected 500 cm)"), HorizontalDistance));
	// Allow one 10 ms simulation step at 500 / 0.3 cm/s; an early blend-out loses far more.
	TestTrue(TEXT("Root motion travels close to DodgeDistance (within 20 cm)"), FMath::Abs(HorizontalDistance - 500.0) <= 20.0);
	F.Advance(1.2f);
	TestEqual(TEXT("No duplicate or safety-net end"), F.CanceledEnds.Num(), 1);
	ASC->OnAbilityEnded.Remove(EndHandle);
	ASC->CancelAllAbilities();
	return true;
}
#endif
