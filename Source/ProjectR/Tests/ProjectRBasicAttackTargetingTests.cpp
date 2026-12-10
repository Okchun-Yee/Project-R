#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AIController.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "AbilitySystem/Abilities/ProjectRAbility_BasicAttack.h"
#include "AbilitySystem/Abilities/ProjectRAbility_Dodge.h"
#include "AbilitySystem/ProjectRAbilitySet.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRActionStateViewComponent.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "Animation/AnimMontage.h"
#include "Animation/ProjectRAnimNotifyState_HitWindow.h"
#include "Enemy/ProjectREnemy.h"
#include "Enemy/ProjectREnemyData.h"
#include "Engine/World.h"
#include "Input/ProjectRInputRouterComponent.h"
#include "Movement/ProjectRMoveCommandComponent.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestCharacter.h"
#include "Tests/Support/ProjectRTestWorld.h"
#include "UObject/UnrealType.h"

namespace ProjectRBasicAttackTargetingTests
{
using namespace ProjectRGameplayTags;
using EIntent = EProjectRInputIntent;

struct FFixture
{
	FProjectRTestWorld TestWorld;
	UWorld& World;
	AProjectRTestCharacter& Attacker;
	UProjectRAbilitySystemComponent& ASC;
	UProjectRInputRouterComponent* Router;
	UProjectRMoveCommandComponent* Move;
	FGameplayAbilitySpecHandle AttackHandle;
	FDelegateHandle EndHandle;
	int32 Ends = 0;
	bool bCanceled = false;

	explicit FFixture(bool bPhysics = false)
		: TestWorld(bPhysics), World(TestWorld.Get()),
		Attacker(*World.SpawnActor<AProjectRTestCharacter>()),
		ASC(*CastChecked<UProjectRAbilitySystemComponent>(Attacker.GetAbilitySystemComponent()))
	{
		Attacker.SetTestTeamId(FGenericTeamId(0));
		AAIController* Controller = World.SpawnActor<AAIController>();
		Controller->Possess(&Attacker);
		auto* View = NewObject<UProjectRActionStateViewComponent>(&Attacker);
		Attacker.AddInstanceComponent(View);
		View->bShowDebug = false;
		View->RegisterComponent();
		Move = NewObject<UProjectRMoveCommandComponent>(&Attacker);
		Attacker.AddInstanceComponent(Move);
		Move->RegisterComponent();
		Router = NewObject<UProjectRInputRouterComponent>(Controller);
		Controller->AddInstanceComponent(Router);
		Router->bShowDebug = false;
		Router->RegisterComponent();
		if (!Attacker.HasActorBegunPlay()) { Attacker.DispatchBeginPlay(); }
		if (!Controller->HasActorBegunPlay()) { Controller->DispatchBeginPlay(); }
		UProjectRAbilitySet* Set = NewObject<UProjectRAbilitySet>();
		Set->Abilities = {{UProjectRAbility_BasicAttack::StaticClass(), Event_Input_BasicAttack},
			{UProjectRAbility_Dodge::StaticClass(), Event_Input_Dodge}};
		TArray<FGameplayAbilitySpecHandle> Handles;
		Set->GiveToAbilitySystem(ASC, &Handles);
		AttackHandle = Handles[0];
		EndHandle = ASC.OnAbilityEnded.AddLambda([this](const FAbilityEndedData& Data)
		{
			if (Data.AbilityThatEnded->IsA<UProjectRAbility_BasicAttack>())
			{
				++Ends;
				bCanceled = Data.bWasCancelled;
			}
		});
	}

	~FFixture()
	{
		ASC.OnAbilityEnded.Remove(EndHandle);
		ASC.CancelAllAbilities();
	}

	AProjectREnemy& Enemy(FVector Location)
	{
		const FTransform Transform(Location);
		auto* Result = World.SpawnActorDeferred<AProjectREnemy>(AProjectREnemy::StaticClass(), Transform,
			nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		check(Result);
		auto* Data = NewObject<UProjectREnemyData>(Result);
		Data->MaxHealth = 100.f;
		FindFProperty<FObjectProperty>(AProjectREnemy::StaticClass(), TEXT("EnemyData"))->SetObjectPropertyValue_InContainer(Result, Data);
		Result->FinishSpawning(Transform);
		return *Result;
	}

	void Attack(AActor* Target, TOptional<FVector> Location = TOptional<FVector>())
	{
		FGameplayEventData Payload;
		Payload.EventTag = Event_Input_BasicAttack;
		Payload.Target = Target;
		if (Location.IsSet())
		{
			auto* Data = new FGameplayAbilityTargetData_LocationInfo();
			Data->TargetLocation.LocationType = EGameplayAbilityTargetingLocationType::LiteralTransform;
			Data->TargetLocation.LiteralTransform.SetLocation(Location.GetValue());
			Payload.TargetData.Add(Data);
		}
		ASC.HandleGameplayEvent(Payload.EventTag, &Payload);
	}

	UGameplayAbility* Ability() { return ASC.FindAbilitySpecFromHandle(AttackHandle)->GetPrimaryInstance(); }
	bool Active() { return ASC.FindAbilitySpecFromHandle(AttackHandle)->IsActive(); }
	bool Has(FGameplayTag Tag) { return ASC.HasMatchingGameplayTag(Tag); }
	void Advance(float Seconds) { TestWorld.Advance(Seconds); }
	void Window()
	{
		// Same asset-free hit-window injection as ProjectRBasicAttackHitTests.
		auto* Montage = NewObject<UAnimMontage>(Ability());
		FindFProperty<FObjectPropertyBase>(UProjectRGameplayAbility::StaticClass(), TEXT("ActionPhaseMontage"))->SetObjectPropertyValue_InContainer(Ability(), Montage);
		auto* Notify = NewObject<UProjectRAnimNotifyState_HitWindow>(Ability());
		Notify->NotifyBegin(Attacker.GetMesh(), Montage, 0.1f, FAnimNotifyEventReference());
		Notify->NotifyEnd(Attacker.GetMesh(), Montage, FAnimNotifyEventReference());
	}

	static float Health(AProjectREnemy& Target)
	{
		return Target.GetAbilitySystemComponent()->GetSetChecked<UProjectRAttributeSet>()->GetHealth();
	}
};
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRBasicAttackFacingTest, "ProjectR.Combat.BasicAttackTargeting.Facing", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRBasicAttackFacingTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Ground"), TEXT("MissingLocation"), TEXT("NearLocation"), TEXT("HostileInRange"),
		TEXT("SameTeam"), TEXT("NoTeamTarget"), TEXT("NoTeamSource"), TEXT("DeadTarget"), TEXT("NonTeamActor"), TEXT("RangeBoundary2D")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRBasicAttackFacingTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRBasicAttackTargetingTests;
	FFixture F;
	F.Attacker.SetActorRotation(FRotator(0.f, 25.f, 0.f));
	AActor* Target = nullptr;
	if (Parameters != TEXT("Ground") && Parameters != TEXT("MissingLocation") && Parameters != TEXT("NearLocation"))
	{
		if (Parameters == TEXT("NonTeamActor")) { Target = F.World.SpawnActor<AActor>(); }
		else
		{
			AProjectREnemy& Enemy = F.Enemy(FVector(0.f, 120.f, 0.f));
			Target = &Enemy;
			if (Parameters == TEXT("SameTeam") || Parameters == TEXT("NoTeamTarget"))
			{
				auto* Team = FindFProperty<FStructProperty>(AProjectRCharacterBase::StaticClass(), TEXT("TeamId"));
				*Team->ContainerPtrToValuePtr<FGenericTeamId>(&Enemy) = Parameters == TEXT("SameTeam") ? FGenericTeamId(0) : FGenericTeamId::NoTeam;
			}
			if (Parameters == TEXT("NoTeamSource")) { F.Attacker.SetTestTeamId(FGenericTeamId::NoTeam); }
			if (Parameters == TEXT("DeadTarget")) { Enemy.GetAbilitySystemComponent()->AddLooseGameplayTag(State_Dead); }
			if (Parameters == TEXT("RangeBoundary2D")) { Enemy.SetActorLocation(FVector(0.f, 150.f, 1000.f)); }
		}
	}
	const bool bKeepFacing = Parameters == TEXT("MissingLocation") || Parameters == TEXT("NearLocation");
	const bool bTargetFacing = Parameters == TEXT("HostileInRange") || Parameters == TEXT("RangeBoundary2D");
	TOptional<FVector> Location;
	if (Parameters != TEXT("MissingLocation"))
	{
		Location = Parameters == TEXT("NearLocation") ? F.Attacker.GetActorLocation() + FVector(0.000001f, 0.f, 500.f) : FVector(-500.f, 0.f, 1000.f);
	}
	F.Attack(Target, Location);
	TestTrue(TEXT("Attack active"), F.Active());
	TestTrue(TEXT("Immediate swing"), F.Has(Phase_BasicAttack_Swing));
	TestTrue(TEXT("Swing blocks movement"), F.Has(Block_Move));
	TestFalse(TEXT("No approach"), F.Has(Phase_BasicAttack_Approach));
	TestTrue(TEXT("Yaw uses live hostile location, fallback payload or current facing"),
		FMath::IsNearlyEqual(F.Attacker.GetActorRotation().Yaw, bKeepFacing ? 25.f : bTargetFacing ? 90.f : 180.f, 0.01f));
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRBasicAttackApproachTest, "ProjectR.Combat.BasicAttackTargeting.Approach", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRBasicAttackApproachTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("EnterRange"), TEXT("MoveRequested"), TEXT("TargetLost"), TEXT("TargetDead"), TEXT("Timeout"), TEXT("DodgeCancel")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRBasicAttackApproachTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRBasicAttackTargetingTests;
	FFixture F(true);
	AProjectREnemy& Enemy = F.Enemy(FVector(0.f, 700.f, 0.f));
	AProjectREnemy& Bystander = F.Enemy(FVector(120.f, 0.f, 0.f));
	F.Attack(&Enemy, FVector(-500.f, 0.f, 0.f));
	TestTrue(TEXT("Approach starts"), F.Has(Phase_BasicAttack_Approach));
	TestFalse(TEXT("Approach permits movement"), F.Has(Block_Move));
	TestFalse(TEXT("Swing has not started"), F.Has(Phase_BasicAttack_Swing));
	F.Window();
	TestEqual(TEXT("Hit event during approach deals no damage"), FFixture::Health(Enemy), 100.f);
	TestEqual(TEXT("Even a hostile inside the forward sweep is safe during approach"), FFixture::Health(Bystander), 100.f);
	F.Advance(0.6f);
	TestTrue(TEXT("Approach outlives swing fallback duration"), F.Active());
	if (Parameters == TEXT("EnterRange"))
	{
		Enemy.SetActorLocation(F.Attacker.GetActorLocation() + FVector(0.f, 120.f, 0.f));
		F.Advance(0.07f);
		TestTrue(TEXT("In range starts swing"), F.Has(Phase_BasicAttack_Swing));
		TestTrue(TEXT("Swing blocks movement"), F.Has(Block_Move));
		TestTrue(TEXT("Faces target at transition"), FMath::IsNearlyEqual(F.Attacker.GetActorRotation().Yaw, 90.f, 0.01f));
		F.Window();
		TestEqual(TEXT("Turned swing hits target once"), FFixture::Health(Enemy), 90.f);
		F.Advance(0.6f);
	}
	else if (Parameters == TEXT("MoveRequested"))
	{
		F.Router->HandleIntent(EIntent::Move, FVector(500.f, 0.f, 0.f));
		TestFalse(TEXT("Move ends approach immediately"), F.Active());
		TestTrue(TEXT("Pending move is ready for next tick"), F.Router->HasPendingMove());
		AddExpectedError(TEXT("UNavigationSystemV1::SimpleMoveToActor called for NavSys:None"), EAutomationExpectedErrorFlags::Contains, 1);
		F.Advance(0.07f);
		TestFalse(TEXT("Pending move flushed"), F.Router->HasPendingMove());
		TestEqual(TEXT("Move command ran"), F.Move->GetMoveState(), EProjectRMoveState::Move);
	}
	else if (Parameters == TEXT("TargetLost")) { Enemy.Destroy(); F.Advance(0.07f); }
	else if (Parameters == TEXT("TargetDead")) { Enemy.GetAbilitySystemComponent()->AddLooseGameplayTag(State_Dead); F.Advance(0.07f); }
	else if (Parameters == TEXT("Timeout"))
	{
		F.Advance(2.5f);
		TestTrue(TEXT("Approach remains active beyond the old three-second timeout"), F.Active());
		F.Advance(2.f);
	}
	else
	{
		F.Router->HandleIntent(EIntent::Dodge, FVector(500.f, 0.f, 0.f));
		TestTrue(TEXT("Dodge takes over"), F.Has(State_Dodge));
	}
	TestFalse(TEXT("Attack ended"), F.Active());
	TestFalse(TEXT("Approach tag cleaned"), F.Has(Phase_BasicAttack_Approach));
	TestFalse(TEXT("Swing tag cleaned"), F.Has(Phase_BasicAttack_Swing));
	TestEqual(TEXT("Ended once"), F.Ends, 1);
	TestEqual(TEXT("Only dodge cancels"), F.bCanceled, Parameters == TEXT("DodgeCancel"));
	F.Advance(5.2f);
	TestEqual(TEXT("Cleared approach timer cannot end again"), F.Ends, 1);
	TestFalse(TEXT("No stale timer starts a swing"), F.Has(Phase_BasicAttack_Swing));
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRBasicAttackTargetRouterTest, "ProjectR.Combat.BasicAttackTargeting.Router", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRBasicAttackTargetRouterTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Immediate"), TEXT("Buffered"), TEXT("Held"), TEXT("BufferedInvalid"), TEXT("HeldInvalid")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRBasicAttackTargetRouterTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRBasicAttackTargetingTests;
	FFixture F;
	AProjectREnemy& Enemy = F.Enemy(FVector(0.f, 120.f, 0.f));
	const FVector Click(-500.f, 0.f, 0.f);
	const bool bBuffered = Parameters.StartsWith(TEXT("Buffered"));
	const bool bInvalid = Parameters.EndsWith(TEXT("Invalid"));
	if (bBuffered) { F.Attack(nullptr); F.Advance(0.4f); }
	F.Router->HandleIntent(EIntent::Attack, Click, &Enemy);
	if (bBuffered) { F.Router->HandleIntent(EIntent::AttackReleased, Click, &Enemy); }
	if (Parameters == TEXT("Immediate"))
	{
		const auto* Ability = CastChecked<UProjectRGameplayAbility>(F.Ability());
		TestTrue(TEXT("Event target propagated"), Ability->GetActivationEventData().Target == &Enemy);
		const auto* Data = static_cast<const FGameplayAbilityTargetData_LocationInfo*>(Ability->GetActivationEventData().TargetData.Get(0));
		TestEqual(TEXT("Location payload preserved alongside actor"), Data->TargetLocation.GetTargetingTransform().GetLocation(), Click);
	}
	else
	{
		if (bInvalid) { Enemy.Destroy(); }
		else { Enemy.SetActorLocation(FVector(120.f, 0.f, 0.f)); }
		F.Advance(0.15f);
		// Buffered input arrives in the final 0.1 s of the first swing, within the default window.
		if (!bBuffered) { F.Advance(0.4f); }
		F.Advance(0.03f);
		TestTrue(TEXT("Buffered or held attack activated"), F.Active());
		const auto* Ability = CastChecked<UProjectRGameplayAbility>(F.Ability());
		TestTrue(TEXT("Weak target propagated or discarded when destroyed"), Ability->GetActivationEventData().Target == (bInvalid ? nullptr : &Enemy));
		TestTrue(TEXT("Repeat uses current target position or saved fallback location"), FMath::IsNearlyEqual(F.Attacker.GetActorRotation().Yaw, bInvalid ? 180.f : 0.f, 0.01f));
	}
	F.Router->HandleIntent(EIntent::AttackReleased, Click);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRBasicAttackHeldCursorTest, "ProjectR.Combat.BasicAttackTargeting.HeldCursor", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRBasicAttackHeldCursorTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Target"), TEXT("Ground"), TEXT("BeforeHold"), TEXT("AfterRelease")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRBasicAttackHeldCursorTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRBasicAttackTargetingTests;
	FFixture F;
	AProjectREnemy& OriginalTarget = F.Enemy(FVector(120.f, 0.f, 0.f));
	AProjectREnemy& UpdatedTarget = F.Enemy(FVector(0.f, 120.f, 0.f));
	const FVector OriginalLocation(500.f, 0.f, 0.f);
	const FVector UpdatedLocation(-500.f, 0.f, 0.f);
	const bool bBeforeHold = Parameters == TEXT("BeforeHold");
	const bool bAfterRelease = Parameters == TEXT("AfterRelease");
	const bool bGround = Parameters == TEXT("Ground");
	if (bBeforeHold)
	{
		F.Router->UpdateHeldAttack(UpdatedLocation, &UpdatedTarget);
		F.Advance(0.1f);
		TestFalse(TEXT("Update before hold does not activate an attack"), F.Active());
		TestFalse(TEXT("Update before hold does not begin a hold"), F.Router->IsAttackHeld());
	}
	F.Router->HandleIntent(EIntent::Attack, OriginalLocation, &OriginalTarget);
	if (bAfterRelease) { F.Router->HandleIntent(EIntent::AttackReleased, OriginalLocation); }
	if (!bBeforeHold) { F.Router->UpdateHeldAttack(UpdatedLocation, bGround ? nullptr : &UpdatedTarget); }
	TestTrue(TEXT("Cursor update does not rotate the current swing"), FMath::IsNearlyEqual(F.Attacker.GetActorRotation().Yaw, 0.f, 0.01f));
	TestFalse(TEXT("Cursor update does not buffer an attack"), F.Router->GetBufferedIntent().IsSet());
	F.Advance(0.6f);
	if (bAfterRelease)
	{
		TestFalse(TEXT("Update after release does not resume holding"), F.Router->IsAttackHeld());
		TestFalse(TEXT("Update after release does not repeat"), F.Active());
		TestEqual(TEXT("Only the released swing finished"), F.Ends, 1);
		// A later press must still use its own input, not the ignored update.
		F.Router->HandleIntent(EIntent::Attack, OriginalLocation, &OriginalTarget);
		F.Advance(0.6f);
	}
	TestTrue(TEXT("Held attack repeats"), F.Active());
	const auto* Ability = CastChecked<UProjectRGameplayAbility>(F.Ability());
	const FGameplayEventData& Payload = Ability->GetActivationEventData();
	const bool bIgnored = bBeforeHold || bAfterRelease;
	TestTrue(TEXT("Repeat uses the latest held target, including ground clearing it"),
		Payload.Target == (bIgnored ? &OriginalTarget : bGround ? nullptr : &UpdatedTarget));
	const auto* Data = static_cast<const FGameplayAbilityTargetData_LocationInfo*>(Payload.TargetData.Get(0));
	TestEqual(TEXT("Repeat uses the latest held location"), Data->TargetLocation.GetTargetingTransform().GetLocation(),
		bIgnored ? OriginalLocation : UpdatedLocation);
	TestTrue(TEXT("Next swing faces the updated target or ground point"),
		FMath::IsNearlyEqual(F.Attacker.GetActorRotation().Yaw, bIgnored ? 0.f : bGround ? 180.f : 90.f, 0.01f));
	F.Router->HandleIntent(EIntent::AttackReleased, OriginalLocation);
	return true;
}
#endif
