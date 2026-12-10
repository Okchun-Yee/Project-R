#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include <atomic>
#include "AIController.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "AbilitySystem/Abilities/ProjectRAbility_BasicAttack.h"
#include "Animation/AnimMontage.h"
#include "Animation/ProjectRAnimNotifyState_HitWindow.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Enemy/ProjectREnemy.h"
#include "Enemy/ProjectREnemyData.h"
#include "Engine/World.h"
#include "Misc/OutputDevice.h"
#include "Misc/OutputDeviceRedirector.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestCharacter.h"
#include "Tests/Support/ProjectRTestWorld.h"
#include "UObject/UnrealType.h"

namespace ProjectRBasicAttackHitTests
{
using namespace ProjectRGameplayTags;

struct FFixture
{
	FProjectRTestWorld TestWorld;
	UWorld& World;
	AProjectRTestCharacter& Attacker;
	UAbilitySystemComponent& ASC;
	FGameplayAbilitySpecHandle AbilityHandle;
	UAnimMontage* Montage = nullptr;
	UProjectRAnimNotifyState_HitWindow* Notify = nullptr;

	explicit FFixture(bool bPhysics = true)
		: TestWorld(bPhysics), World(TestWorld.Get()),
		Attacker(*World.SpawnActor<AProjectRTestCharacter>()), ASC(*Attacker.GetAbilitySystemComponent())
	{
		Attacker.SetTestTeamId(FGenericTeamId(0));
		World.SpawnActor<AAIController>()->Possess(&Attacker);
		AbilityHandle = ASC.GiveAbility(FGameplayAbilitySpec(UProjectRAbility_BasicAttack::StaticClass(), 1));
	}

	~FFixture()
	{
		ASC.CancelAllAbilities();
	}

	AProjectREnemy& SpawnEnemy(FVector Location)
	{
		const FTransform Transform(Location);
		AProjectREnemy* Enemy = World.SpawnActorDeferred<AProjectREnemy>(
			AProjectREnemy::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		check(Enemy);
		UProjectREnemyData* Data = NewObject<UProjectREnemyData>(Enemy);
		Data->MaxHealth = 100.f;
		FObjectProperty* Property = FindFProperty<FObjectProperty>(AProjectREnemy::StaticClass(), TEXT("EnemyData"));
		check(Property);
		Property->SetObjectPropertyValue_InContainer(Enemy, Data);
		Enemy->FinishSpawning(Transform);
		check(Enemy->GetController());
		return *Enemy;
	}

	bool Activate()
	{
		if (!ASC.TryActivateAbility(AbilityHandle)) { return false; }
		UGameplayAbility* Ability = ASC.FindAbilitySpecFromHandle(AbilityHandle)->GetPrimaryInstance();
		// Match ActiveAbility's asset-free fixture: only inject the montage identity.
		FObjectPropertyBase* Phase = FindFProperty<FObjectPropertyBase>(UProjectRGameplayAbility::StaticClass(), TEXT("ActionPhaseMontage"));
		check(Phase && Ability);
		Montage = NewObject<UAnimMontage>(Ability);
		Phase->SetObjectPropertyValue_InContainer(Ability, Montage);
		Notify = NewObject<UProjectRAnimNotifyState_HitWindow>(Ability);
		return true;
	}

	void BeginWindow()
	{
		Notify->NotifyBegin(Attacker.GetMesh(), Montage, 0.1f, FAnimNotifyEventReference());
	}

	void EndWindow()
	{
		Notify->NotifyEnd(Attacker.GetMesh(), Montage, FAnimNotifyEventReference());
	}

	static float Health(const AProjectRCharacterBase& Character)
	{
		return Character.GetAbilitySystemComponent()->GetSetChecked<UProjectRAttributeSet>()->GetHealth();
	}

	static void SetEnemyTeam(AProjectREnemy& Enemy, FGenericTeamId Team)
	{
		FStructProperty* Property = FindFProperty<FStructProperty>(AProjectRCharacterBase::StaticClass(), TEXT("TeamId"));
		check(Property);
		*Property->ContainerPtrToValuePtr<FGenericTeamId>(&Enemy) = Team;
	}
};

struct FAbilityLogCounter : FOutputDevice
{
	std::atomic<int32> Count{0};
	FAbilityLogCounter() { GLog->Flush(); GLog->AddOutputDevice(this); }
	~FAbilityLogCounter() { GLog->Flush(); GLog->RemoveOutputDevice(this); }
	int32 GetCount() const { GLog->Flush(); return Count.load(std::memory_order_relaxed); }
	virtual void Serialize(const TCHAR* Message, ELogVerbosity::Type Verbosity, const FName& Category) override
	{
		if (Category == FName(TEXT("LogProjectRAbility")) && Verbosity <= ELogVerbosity::Log)
		{
			Count.fetch_add(1, std::memory_order_relaxed);
		}
	}
};
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRBasicAttackHitGeometryTest, "ProjectR.Combat.BasicAttackHit.Geometry", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRBasicAttackHitGeometryTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	const TArray<FString> Cases = {TEXT("Front"), TEXT("Behind"), TEXT("Beside"), TEXT("BeyondRange"), TEXT("ActorForward")};
	OutBeautifiedNames.Append(Cases);
	OutTestCommands.Append(Cases);
}

bool FProjectRBasicAttackHitGeometryTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRBasicAttackHitTests;
	FFixture F;
	TestNotNull(TEXT("Opt-in world has physics"), F.World.GetPhysicsScene());
	TestNull(TEXT("Opt-in physics world still has no render scene"), F.World.Scene);
	FVector Location(120.f, 0.f, 0.f);
	if (Parameters == TEXT("Behind")) { Location = FVector(-200.f, 0.f, 0.f); }
	if (Parameters == TEXT("Beside")) { Location = FVector(100.f, 250.f, 0.f); }
	if (Parameters == TEXT("BeyondRange")) { Location = FVector(350.f, 0.f, 0.f); }
	if (Parameters == TEXT("ActorForward"))
	{
		F.Attacker.SetActorRotation(FRotator(30.f, 90.f, 0.f));
		Location = FVector(0.f, 120.f, 0.f);
	}
	AProjectREnemy& Enemy = F.SpawnEnemy(Location);
	TestNotNull(TEXT("Enemy initialized by possession"), Enemy.GetController());
	TestEqual(TEXT("Enemy starts at full health"), FFixture::Health(Enemy), 100.f);
	if (!TestTrue(TEXT("Attack activated"), F.Activate())) { return false; }
	FAbilityLogCounter Logs;
	F.BeginWindow();
	F.EndWindow();
	const bool bHit = Parameters == TEXT("Front") || Parameters == TEXT("ActorForward");
	TestEqual(TEXT("Only targets in the forward sweep take default damage"), FFixture::Health(Enemy), bHit ? 90.f : 100.f);
	TestEqual(TEXT("Sweep ignores attacker"), FFixture::Health(F.Attacker), 100.f);
	// Two preserved window logs, plus damage execution and hit logs only on a hit.
	TestEqual(TEXT("Empty sweep adds no ability logs"), Logs.GetCount(), bHit ? 4 : 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRBasicAttackHitMultipleTest, "ProjectR.Combat.BasicAttackHit.MultipleTargetsAndWindows", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectRBasicAttackHitMultipleTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRBasicAttackHitTests;
	FFixture F;
	AProjectREnemy& First = F.SpawnEnemy(FVector(120.f, -50.f, 0.f));
	AProjectREnemy& Second = F.SpawnEnemy(FVector(120.f, 50.f, 0.f));
	// Give the first enemy a second query collider to prove per-actor deduplication.
	USphereComponent* Extra = NewObject<USphereComponent>(&First);
	First.AddInstanceComponent(Extra);
	Extra->SetupAttachment(First.GetRootComponent());
	Extra->SetSphereRadius(20.f);
	Extra->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Extra->SetCollisionObjectType(ECC_Pawn);
	Extra->SetCollisionResponseToAllChannels(ECR_Overlap);
	Extra->RegisterComponent();
	TArray<FHitResult> Hits;
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_Pawn);
	F.World.SweepMultiByObjectType(Hits, FVector::ZeroVector, FVector(150.f, 0.f, 0.f), FQuat::Identity,
		ObjectParams, FCollisionShape::MakeSphere(60.f),
		FCollisionQueryParams(SCENE_QUERY_STAT(ProjectRBasicAttackHitTest), false, &F.Attacker));
	int32 FirstHits = 0;
	for (const FHitResult& Hit : Hits) { if (Hit.GetActor() == &First) { ++FirstHits; } }
	TestTrue(TEXT("Fixture actually reports multiple components on first target"), FirstHits >= 2);
	if (!TestTrue(TEXT("Attack activated"), F.Activate())) { return false; }
	F.BeginWindow();
	TestEqual(TEXT("First damaged once at begin despite two colliders"), FFixture::Health(First), 90.f);
	TestEqual(TEXT("Second damaged once at begin"), FFixture::Health(Second), 90.f);
	F.EndWindow();
	TestEqual(TEXT("Window end adds no damage"), FFixture::Health(First), 90.f);
	F.BeginWindow();
	F.EndWindow();
	TestTrue(TEXT("Same activation remains active"), F.ASC.FindAbilitySpecFromHandle(F.AbilityHandle)->IsActive());
	TestEqual(TEXT("First can be hit again in second window"), FFixture::Health(First), 80.f);
	TestEqual(TEXT("Second can be hit again in second window"), FFixture::Health(Second), 80.f);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRBasicAttackHitFilterTest, "ProjectR.Combat.BasicAttackHit.Filter", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRBasicAttackHitFilterTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	const TArray<FString> Cases = {TEXT("SameTeam"), TEXT("NoTeamTarget"), TEXT("NoTeamSource"), TEXT("Dodge")};
	OutBeautifiedNames.Append(Cases);
	OutTestCommands.Append(Cases);
}

bool FProjectRBasicAttackHitFilterTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRBasicAttackHitTests;
	FFixture F;
	AProjectREnemy& Enemy = F.SpawnEnemy(FVector(120.f, 0.f, 0.f));
	if (Parameters == TEXT("SameTeam")) { FFixture::SetEnemyTeam(Enemy, FGenericTeamId(0)); }
	if (Parameters == TEXT("NoTeamTarget")) { FFixture::SetEnemyTeam(Enemy, FGenericTeamId::NoTeam); }
	if (Parameters == TEXT("NoTeamSource")) { F.Attacker.SetTestTeamId(FGenericTeamId::NoTeam); }
	if (Parameters == TEXT("Dodge")) { Enemy.GetAbilitySystemComponent()->AddLooseGameplayTag(State_Dodge); }
	if (!TestTrue(TEXT("Attack activated"), F.Activate())) { return false; }
	F.BeginWindow();
	F.EndWindow();
	TestEqual(TEXT("Filtered or immune target retains full health"), FFixture::Health(Enemy), 100.f);
	if (Parameters == TEXT("Dodge"))
	{
		Enemy.GetAbilitySystemComponent()->RemoveLooseGameplayTag(State_Dodge);
		F.BeginWindow();
		F.EndWindow();
		TestEqual(TEXT("Damage resumes when effect no longer rejects dodge"), FFixture::Health(Enemy), 90.f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRBasicAttackHitNoPhysicsTest, "ProjectR.Combat.BasicAttackHit.NoPhysicsScene", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectRBasicAttackHitNoPhysicsTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRBasicAttackHitTests;
	FFixture F(false);
	AProjectREnemy& Enemy = F.SpawnEnemy(FVector(120.f, 0.f, 0.f));
	TestNull(TEXT("Default world has no physics scene"), F.World.GetPhysicsScene());
	TestNull(TEXT("Default world has no render scene"), F.World.Scene);
	if (!TestTrue(TEXT("Attack activated"), F.Activate())) { return false; }
	FAbilityLogCounter Logs;
	F.BeginWindow();
	F.EndWindow();
	TestEqual(TEXT("No physics safely leaves target undamaged"), FFixture::Health(Enemy), 100.f);
	TestEqual(TEXT("Only unchanged begin/end logs; no sweep or damage logs"), Logs.GetCount(), 2);
	return true;
}
#endif
