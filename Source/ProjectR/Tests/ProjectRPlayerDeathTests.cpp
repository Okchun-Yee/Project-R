#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include <atomic>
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
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/OutputDevice.h"
#include "Misc/OutputDeviceRedirector.h"
#include "Movement/ProjectRMoveCommandComponent.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestCharacter.h"
#include "Tests/Support/ProjectRTestGameMode.h"
#include "Tests/Support/ProjectRTestPlayerCharacter.h"
#include "Tests/Support/ProjectRTestWorld.h"
#include "UObject/UnrealType.h"

namespace ProjectRPlayerDeathTests
{
using namespace ProjectRGameplayTags;

struct FDeathLogs : FOutputDevice
{
	std::atomic<int32> MissingMontage{0};
	std::atomic<int32> Warnings{0};
	std::atomic<int32> Applied{0};
	std::atomic<int32> Ignored{0};
	FDeathLogs() { GLog->Flush(); GLog->AddOutputDevice(this); }
	~FDeathLogs() { GLog->Flush(); GLog->RemoveOutputDevice(this); }
	int32 Count(const std::atomic<int32>& Value) const { GLog->Flush(); return Value.load(std::memory_order_relaxed); }
	virtual void Serialize(const TCHAR* Message, ELogVerbosity::Type Verbosity, const FName& Category) override
	{
		if (Category != FName(TEXT("LogProjectR"))) { return; }
		if (FCString::Strstr(Message, TEXT("Missing player death montage"))) { ++MissingMontage; }
		if (FCString::Strstr(Message, TEXT("ProjectR.DamagePlayer:")))
		{
			if (Verbosity == ELogVerbosity::Warning) { ++Warnings; }
			if (FCString::Strstr(Message, TEXT(": applied"))) { ++Applied; }
			if (FCString::Strstr(Message, TEXT(": ignored"))) { ++Ignored; }
		}
	}
};

struct FFixture
{
	FProjectRTestWorld TestWorld;
	AProjectRTestPlayerCharacter* Player;
	UAbilitySystemComponent* ASC;

	explicit FFixture(bool bGameMode = false, bool bMontage = false)
		: TestWorld(false, bGameMode ? AProjectRTestGameMode::StaticClass() : nullptr)
	{
		Player = TestWorld.Get().SpawnActorDeferred<AProjectRTestPlayerCharacter>(AProjectRTestPlayerCharacter::StaticClass(),
			FTransform::Identity, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		check(Player);
		Player->AutoPossessAI = EAutoPossessAI::Disabled;
		Player->AutoPossessPlayer = EAutoReceiveInput::Disabled;
		UProjectRAbilitySet* Set = NewObject<UProjectRAbilitySet>(Player);
		Set->Abilities = {
			{UProjectRAbility_BasicAttack::StaticClass(), Event_Input_BasicAttack},
			{UProjectRAbility_Dodge::StaticClass(), Event_Input_Dodge},
			{UProjectRAbility_Skill_TestA::StaticClass(), Event_Input_Skill_Q},
			{UProjectRAbility_HitReact::StaticClass(), Event_Hit_React}};
		FindFProperty<FObjectProperty>(AProjectRCharacterBase::StaticClass(), TEXT("StartupAbilitySet"))->SetObjectPropertyValue_InContainer(Player, Set);
		if (bMontage)
		{
			FindFProperty<FObjectProperty>(AProjectRCharacter::StaticClass(), TEXT("DeathMontage"))->SetObjectPropertyValue_InContainer(Player, NewObject<UAnimMontage>(Player));
		}
		Player->FinishSpawning(FTransform::Identity);
		TestWorld.Get().SpawnActor<AAIController>()->Possess(Player);
		// Without a game mode the world never begins play, so components (move command block binding) need an explicit BeginPlay.
		if (!Player->HasActorBegunPlay()) { Player->DispatchBeginPlay(); }
		ASC = Player->GetAbilitySystemComponent();
		Player->FindComponentByClass<UProjectRActionStateViewComponent>()->bShowDebug = false;
	}

	float Health() const { return ASC->GetSetChecked<UProjectRAttributeSet>()->GetHealth(); }
	int32 Send(FGameplayTag Tag)
	{
		FGameplayEventData Payload;
		Payload.EventTag = Tag;
		return ASC->HandleGameplayEvent(Tag, &Payload);
	}
	void Damage(float Amount)
	{
		auto Spec = ASC->MakeOutgoingSpec(UProjectRGameplayEffect_Damage::StaticClass(), 1.f, ASC->MakeEffectContext());
		check(Spec.IsValid());
		Spec.Data->SetSetByCallerMagnitude(SetByCaller_Damage, Amount);
		ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	}
	AProjectRTestGameMode* Mode() const { return TestWorld.Get().GetAuthGameMode<AProjectRTestGameMode>(); }
};
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRPlayerDeathActionsTest, "ProjectR.Combat.PlayerDeath.BlockActions", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRPlayerDeathActionsTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Idle"), TEXT("Attack"), TEXT("HitReact"), TEXT("Moving")};
	Names.Append(Cases); Commands.Append(Cases);
}
bool FProjectRPlayerDeathActionsTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRPlayerDeathTests;
	FFixture F;
	TestNull(TEXT("Null game mode path"), F.Mode());
	if (Parameters == TEXT("Attack")) { TestEqual(TEXT("Attack begins"), F.Send(Event_Input_BasicAttack), 1); }
	if (Parameters == TEXT("HitReact")) { F.Damage(10.f); TestTrue(TEXT("Reaction begins"), F.ASC->HasMatchingGameplayTag(Status_HitStun)); }
	if (Parameters == TEXT("Moving")) { F.Player->GetMoveCommandComponent()->UpdateFollow(FVector(500.f, 0.f, 0.f)); }
	F.Player->GetCharacterMovement()->Velocity = FVector(300.f, 0.f, 0.f);
	F.Damage(100.f);
	TestTrue(TEXT("Player is dead"), F.Player->IsDead());
	TestEqual(TEXT("One permanent move block survives ability cleanup"), F.ASC->GetTagCount(Block_Move), 1);
	TestFalse(TEXT("Reaction stun cleaned up"), F.ASC->HasMatchingGameplayTag(Status_HitStun));
	TestEqual(TEXT("Death stops velocity"), F.Player->GetVelocity(), FVector::ZeroVector);
	TestEqual(TEXT("Death disables movement"), F.Player->GetCharacterMovement()->MovementMode.GetValue(), MOVE_None);
	TestEqual(TEXT("Capsule disabled"), F.Player->GetCapsuleComponent()->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
	TestEqual(TEXT("Mesh disabled"), F.Player->GetMesh()->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
	TestEqual(TEXT("Path move rejected"), F.Player->GetMoveCommandComponent()->RequestMoveTo(FVector(500.f, 0.f, 0.f)), EProjectRMoveRequestResult::Blocked);
	TestEqual(TEXT("Follow rejected"), F.Player->GetMoveCommandComponent()->UpdateFollow(FVector(500.f, 0.f, 0.f)), EProjectRMoveRequestResult::Blocked);
	for (FGameplayTag Tag : {FGameplayTag(Event_Input_BasicAttack), FGameplayTag(Event_Input_Dodge), FGameplayTag(Event_Input_Skill_Q), FGameplayTag(Event_Hit_React)})
	{
		TestEqual(TEXT("Dead player cannot activate action"), F.Send(Tag), 0);
	}
	F.Damage(10.f);
	F.TestWorld.Advance(2.f);
	TestEqual(TEXT("Health remains zero"), F.Health(), 0.f);
	TestEqual(TEXT("Canceled tasks never release death block"), F.ASC->GetTagCount(Block_Move), 1);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRPlayerDeathTimerTest, "ProjectR.Combat.PlayerDeath.GameOverTimer", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRPlayerDeathTimerTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("DurationPlusDelay"), TEXT("ZeroDelay"), TEXT("RealDeath"), TEXT("UnplayableMontage")};
	Names.Append(Cases); Commands.Append(Cases);
}
bool FProjectRPlayerDeathTimerTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRPlayerDeathTests;
	FFixture F(true, Parameters == TEXT("UnplayableMontage"));
	AProjectRTestGameMode* Mode = F.Mode();
	if (!TestNotNull(TEXT("World owns safe test game mode"), Mode)) { return false; }
	const bool bZero = Parameters == TEXT("ZeroDelay");
	FindFProperty<FFloatProperty>(AProjectRGameMode::StaticClass(), TEXT("GameOverDelay"))->SetPropertyValue_InContainer(Mode, bZero ? 0.f : 0.3f);
	const bool bDirect = Parameters == TEXT("DurationPlusDelay") || bZero;
	if (bDirect) { Mode->HandlePlayerDeath(F.Player, bZero ? 0.f : 0.4f); }
	else { F.Damage(100.f); }
	TestEqual(TEXT("Scheduling does not quit synchronously"), Mode->EndGameCalls, 0);
	if (!bZero)
	{
		F.TestWorld.Advance(0.1f);
		Mode->HandlePlayerDeath(F.Player, 10.f);
		F.TestWorld.Advance(bDirect ? 0.5f : 0.1f);
		TestEqual(TEXT("Waits for duration plus delay"), Mode->EndGameCalls, 0);
	}
	F.TestWorld.Advance(0.2f);
	TestEqual(TEXT("Original deadline fires once despite duplicate notification"), Mode->EndGameCalls, 1);
	Mode->HandlePlayerDeath(F.Player, 0.f);
	F.TestWorld.Advance(4.f);
	TestEqual(TEXT("Finished game cannot schedule another quit"), Mode->EndGameCalls, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRPlayerDeathWarningTest, "ProjectR.Combat.PlayerDeath.SetupWarning", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRPlayerDeathWarningTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRPlayerDeathTests;
	FDeathLogs Logs;
	{
		FFixture F;
		TestEqual(TEXT("Missing montage warns at first setup"), Logs.Count(Logs.MissingMontage), 1);
		F.Player->GetController()->UnPossess();
		F.TestWorld.Get().SpawnActor<AAIController>()->Possess(F.Player);
		F.Damage(10.f); F.Damage(100.f); F.Damage(10.f);
		TestEqual(TEXT("Repossession and damage never repeat warning"), Logs.Count(Logs.MissingMontage), 1);
	}
	FFixture Configured(false, true);
	TestEqual(TEXT("Configured montage has no setup warning"), Logs.Count(Logs.MissingMontage), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRPlayerDeathBaseTest, "ProjectR.Combat.PlayerDeath.BaseMoveBlock", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRPlayerDeathBaseTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRPlayerDeathTests;
	FProjectRTestWorld World;
	auto* Enemy = World.Get().SpawnActor<AProjectRTestCharacter>();
	World.Get().SpawnActor<AAIController>()->Possess(Enemy);
	UAbilitySystemComponent* ASC = Enemy->GetAbilitySystemComponent();
	auto Spec = ASC->MakeOutgoingSpec(UProjectRGameplayEffect_Damage::StaticClass(), 1.f, ASC->MakeEffectContext());
	Spec.Data->SetSetByCallerMagnitude(SetByCaller_Damage, 100.f);
	ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	TestTrue(TEXT("Shared base death tags apply to enemy characters too"), Enemy->IsDead() && ASC->HasMatchingGameplayTag(Block_Move));
	return true;
}

#if !UE_BUILD_SHIPPING
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRPlayerDeathDebugTest, "ProjectR.Combat.PlayerDeath.DebugDamage", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRPlayerDeathDebugTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRPlayerDeathTests;
	FFixture F;
	FDeathLogs Logs;
	IConsoleObject* Object = IConsoleManager::Get().FindConsoleObject(TEXT("ProjectR.DamagePlayer"));
	IConsoleCommand* Command = Object ? Object->AsCommand() : nullptr;
	if (!TestNotNull(TEXT("Development damage command registered"), Command)) { return false; }
	for (const FString& Invalid : {FString(TEXT("0")), FString(TEXT("-1")), FString(TEXT("oops")), FString(TEXT("nan")), FString(TEXT("inf"))})
	{
		Command->Execute({Invalid}, &F.TestWorld.Get(), *GLog);
	}
	Command->Execute({TEXT("10"), TEXT("20")}, &F.TestWorld.Get(), *GLog);
	Command->Execute({}, nullptr, *GLog);
	Command->Execute({}, &F.TestWorld.Get(), *GLog);
	TestEqual(TEXT("Invalid args, world and absent local player warn"), Logs.Count(Logs.Warnings), 8);

	// Only establish the native player/controller association; no viewport or input setup is needed.
	APlayerController* Controller = F.TestWorld.Get().SpawnActor<APlayerController>();
	ULocalPlayer* LocalPlayer = NewObject<ULocalPlayer>(GEngine);
	Controller->Possess(F.Player);
	Controller->Player = LocalPlayer;
	LocalPlayer->PlayerController = Controller;
	int32 Damaged = 0;
	int32 Deaths = 0;
	auto* Attributes = const_cast<UProjectRAttributeSet*>(F.ASC->GetSetChecked<UProjectRAttributeSet>());
	const auto DamageHandle = Attributes->OnDamaged.AddLambda([&](float) { ++Damaged; });
	const auto DeathHandle = Attributes->OnOutOfHealth.AddLambda([&]() { ++Deaths; });
	Command->Execute({}, &F.TestWorld.Get(), *GLog);
	TestEqual(TEXT("Default request deals ten through real damage path"), F.Health(), 90.f);
	TestTrue(TEXT("Real OnDamaged triggers hit react"), F.ASC->HasMatchingGameplayTag(Status_HitStun));
	for (FGameplayTag Guard : {FGameplayTag(Status_Invincible), FGameplayTag(State_Dodge), FGameplayTag(State_Dead)})
	{
		F.ASC->AddLooseGameplayTag(Guard);
		Command->Execute({TEXT("10")}, &F.TestWorld.Get(), *GLog);
		TestEqual(TEXT("Effect immunity rejects debug request"), F.Health(), 90.f);
		F.ASC->RemoveLooseGameplayTag(Guard);
	}
	Command->Execute({TEXT("100")}, &F.TestWorld.Get(), *GLog);
	Command->Execute({TEXT("10")}, &F.TestWorld.Get(), *GLog);
	TestTrue(TEXT("Debug lethal damage triggers real death"), F.Player->IsDead());
	TestEqual(TEXT("Only non-lethal request broadcasts damage"), Damaged, 1);
	TestEqual(TEXT("Exactly one out-of-health notification"), Deaths, 1);
	TestEqual(TEXT("Applied results logged"), Logs.Count(Logs.Applied), 2);
	TestEqual(TEXT("Ignored results logged"), Logs.Count(Logs.Ignored), 4);
	Attributes->OnDamaged.Remove(DamageHandle);
	Attributes->OnOutOfHealth.Remove(DeathHandle);
	Controller->UnPossess();
	Command->Execute({}, &F.TestWorld.Get(), *GLog);
	Controller->Possess(F.TestWorld.Get().SpawnActor<APawn>());
	Command->Execute({}, &F.TestWorld.Get(), *GLog);
	TestEqual(TEXT("Missing pawn and missing ASC also warn"), Logs.Count(Logs.Warnings), 10);
	Controller->Player = nullptr;
	LocalPlayer->PlayerController = nullptr;
	return true;
}
#endif
#endif
