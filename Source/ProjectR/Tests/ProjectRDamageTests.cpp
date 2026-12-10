#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AIController.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "AbilitySystem/Abilities/ProjectRAbility_BasicAttack.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "Components/CapsuleComponent.h"
#include "Enemy/ProjectREnemy.h"
#include "Enemy/ProjectREnemyData.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ProjectRCharacter.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestWorld.h"
#include "UObject/UnrealType.h"

namespace ProjectRDamageTests
{
using namespace ProjectRGameplayTags;

struct FFixture
{
	// The world outlives actors, ability callbacks, and attribute delegate cleanup.
	FProjectRTestWorld TestWorld;
	AProjectREnemy& Enemy;
	UAbilitySystemComponent& ASC;
	const UProjectRAttributeSet& Attributes;

	static AProjectREnemy& Spawn(UWorld& World, bool bWithData, float MaxHealth)
	{
		AProjectREnemy* Enemy = World.SpawnActorDeferred<AProjectREnemy>(
			AProjectREnemy::StaticClass(), FTransform::Identity, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		check(Enemy);
		if (bWithData)
		{
			UProjectREnemyData* Data = NewObject<UProjectREnemyData>(Enemy);
			Data->MaxHealth = MaxHealth;
			// Supply the same defaults a Blueprint would, before auto possession.
			FObjectProperty* Property = FindFProperty<FObjectProperty>(AProjectREnemy::StaticClass(), TEXT("EnemyData"));
			check(Property);
			Property->SetObjectPropertyValue_InContainer(Enemy, Data);
		}
		Enemy->FinishSpawning(FTransform::Identity);
		return *Enemy;
	}

	FFixture(bool bWithData = true, float MaxHealth = 100.f)
		: Enemy(Spawn(TestWorld.Get(), bWithData, MaxHealth)),
		ASC(*Enemy.GetAbilitySystemComponent()), Attributes(*ASC.GetSetChecked<UProjectRAttributeSet>())
	{
	}

	~FFixture()
	{
		ASC.CancelAllAbilities();
	}

	void Damage(float Amount)
	{
		FGameplayEffectSpecHandle Spec = ASC.MakeOutgoingSpec(UProjectRGameplayEffect_Damage::StaticClass(), 1.f, ASC.MakeEffectContext());
		check(Spec.IsValid());
		Spec.Data->SetSetByCallerMagnitude(SetByCaller_Damage, Amount);
		ASC.ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	}
};
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRDamageInitializationTest, "ProjectR.Damage.Initialization", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRDamageInitializationTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	const TArray<FString> Cases = {TEXT("EnemyData"), TEXT("Fallback")};
	OutBeautifiedNames.Append(Cases);
	OutTestCommands.Append(Cases);
}

bool FProjectRDamageInitializationTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRDamageTests;
	const bool bWithData = Parameters == TEXT("EnemyData");
	FFixture F(bWithData, 150.f);
	TestNotNull(TEXT("Spawned enemy auto possesses with the engine AI controller"), Cast<AAIController>(F.Enemy.GetController()));
	TestEqual(TEXT("MaxHealth initialized through possession"), F.Attributes.GetMaxHealth(), bWithData ? 150.f : 100.f);
	TestEqual(TEXT("Health starts full"), F.Attributes.GetHealth(), F.Attributes.GetMaxHealth());
	TestEqual(TEXT("Meta attribute starts empty"), F.Attributes.GetIncomingDamage(), 0.f);
	TestFalse(TEXT("Enemy starts alive"), F.Enemy.IsDead());
	TestEqual(TEXT("No enemy startup abilities"), F.ASC.GetActivatableAbilities().Num(), 0);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRDamageAmountTest, "ProjectR.Damage.Amount", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRDamageAmountTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	const TArray<FString> Cases = {TEXT("Positive"), TEXT("Zero"), TEXT("Negative")};
	OutBeautifiedNames.Append(Cases);
	OutTestCommands.Append(Cases);
}

bool FProjectRDamageAmountTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRDamageTests;
	FFixture F;
	const float Amount = Parameters == TEXT("Positive") ? 10.f : Parameters == TEXT("Negative") ? -10.f : 0.f;
	F.Damage(Amount);
	TestEqual(TEXT("Only positive damage lowers health"), F.Attributes.GetHealth(), Amount > 0.f ? 90.f : 100.f);
	TestEqual(TEXT("Damage meta attribute is consumed even for ignored amounts"), F.Attributes.GetIncomingDamage(), 0.f);
	F.Damage(10.f);
	TestEqual(TEXT("Next effect has no leftover damage"), F.Attributes.GetHealth(), Amount > 0.f ? 80.f : 90.f);
	TestFalse(TEXT("Nonlethal damage leaves target alive"), F.Enemy.IsDead());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRDamageDeathTest, "ProjectR.Damage.Death", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectRDamageDeathTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRDamageTests;
	FFixture F;
	int32 DeathNotifications = 0;
	UProjectRAttributeSet& Attributes = const_cast<UProjectRAttributeSet&>(F.Attributes);
	const FDelegateHandle Handle = Attributes.OnOutOfHealth.AddLambda([&DeathNotifications]() { ++DeathNotifications; });
	const FGameplayAbilitySpecHandle Ability = F.ASC.GiveAbility(FGameplayAbilitySpec(UProjectRAbility_BasicAttack::StaticClass(), 1));
	TestTrue(TEXT("Ability can activate while alive"), F.ASC.TryActivateAbility(Ability));
	F.Enemy.GetCharacterMovement()->Velocity = FVector(100.f, 0.f, 0.f);
	F.Damage(150.f);
	TestEqual(TEXT("Overkill clamps health to zero"), F.Attributes.GetHealth(), 0.f);
	TestTrue(TEXT("Dead state visible through public API"), F.Enemy.IsDead());
	TestEqual(TEXT("Death grants one dead tag"), F.ASC.GetTagCount(State_Dead), 1);
	TestEqual(TEXT("Death notifies once"), DeathNotifications, 1);
	TestFalse(TEXT("Death cancels active ability"), F.ASC.FindAbilitySpecFromHandle(Ability)->IsActive());
	TestEqual(TEXT("Movement stopped"), F.Enemy.GetCharacterMovement()->Velocity, FVector::ZeroVector);
	TestEqual(TEXT("Movement disabled"), F.Enemy.GetCharacterMovement()->MovementMode.GetValue(), MOVE_None);
	TestEqual(TEXT("Capsule collision disabled"), F.Enemy.GetCapsuleComponent()->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
	TestFalse(TEXT("Granted ability cannot activate after death"), F.ASC.TryActivateAbility(Ability));
	// Observe modifier execution as well as health: dead targets reject the GE entirely.
	F.ASC.SetNumericAttributeBase(UProjectRAttributeSet::GetIncomingDamageAttribute(), 7.f);
	F.Damage(10.f);
	TestEqual(TEXT("Later damage did not execute or consume the meta attribute"), F.Attributes.GetIncomingDamage(), 7.f);
	TestEqual(TEXT("Later damage leaves health zero"), F.Attributes.GetHealth(), 0.f);
	TestEqual(TEXT("Death still notified once"), DeathNotifications, 1);
	TestEqual(TEXT("Dead tag not added twice"), F.ASC.GetTagCount(State_Dead), 1);
	Attributes.OnOutOfHealth.Remove(Handle);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRDamageDodgeTest, "ProjectR.Damage.DodgeInvulnerability", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectRDamageDodgeTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRDamageTests;
	FFixture F;
	F.ASC.AddLooseGameplayTag(State_Dodge);
	F.ASC.SetNumericAttributeBase(UProjectRAttributeSet::GetIncomingDamageAttribute(), 7.f);
	F.Damage(10.f);
	TestEqual(TEXT("Dodge prevents damage"), F.Attributes.GetHealth(), 100.f);
	TestEqual(TEXT("Blocked GE never executes its modifier"), F.Attributes.GetIncomingDamage(), 7.f);
	F.ASC.SetNumericAttributeBase(UProjectRAttributeSet::GetIncomingDamageAttribute(), 0.f);
	F.ASC.RemoveLooseGameplayTag(State_Dodge);
	F.Damage(10.f);
	TestEqual(TEXT("Damage resumes after dodge"), F.Attributes.GetHealth(), 90.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRDamageRepossessTest, "ProjectR.Damage.Repossession", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectRDamageRepossessTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRDamageTests;
	FFixture F;
	F.Damage(10.f);
	F.Enemy.GetController()->UnPossess();
	AAIController* Controller = F.TestWorld.Get().SpawnActor<AAIController>();
	if (!TestNotNull(TEXT("Replacement controller"), Controller)) { return false; }
	Controller->Possess(&F.Enemy);
	TestEqual(TEXT("Second possession succeeds"), F.Enemy.GetController(), static_cast<AController*>(Controller));
	TestEqual(TEXT("Second possession preserves health"), F.Attributes.GetHealth(), 90.f);
	F.Damage(100.f);
	Controller->UnPossess();
	Controller->Possess(&F.Enemy);
	TestEqual(TEXT("Dead character is not refilled on possession"), F.Attributes.GetHealth(), 0.f);
	TestTrue(TEXT("Dead tag survives possession"), F.Enemy.IsDead());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRDamageTeamTest, "ProjectR.Damage.Teams", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectRDamageTeamTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRDamageTests;
	FFixture F;
	TestEqual(TEXT("Player CDO team"), GetDefault<AProjectRCharacter>()->GetGenericTeamId().GetId(), uint8(0));
	TestEqual(TEXT("Enemy team"), F.Enemy.GetGenericTeamId().GetId(), uint8(1));
	TestEqual(TEXT("Enemy supports placed and spawned auto possession"), GetDefault<AProjectREnemy>()->AutoPossessAI, EAutoPossessAI::PlacedInWorldOrSpawned);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRDamageClampTest, "ProjectR.Damage.AttributeClamps", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectRDamageClampTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRDamageTests;
	FFixture F;
	F.ASC.SetNumericAttributeBase(UProjectRAttributeSet::GetHealthAttribute(), 200.f);
	TestEqual(TEXT("Health changes clamp to max"), F.Attributes.GetHealth(), 100.f);
	F.ASC.SetNumericAttributeBase(UProjectRAttributeSet::GetHealthAttribute(), -10.f);
	TestEqual(TEXT("Health changes clamp to zero"), F.Attributes.GetHealth(), 0.f);
	F.ASC.SetNumericAttributeBase(UProjectRAttributeSet::GetMaxHealthAttribute(), 0.f);
	TestEqual(TEXT("MaxHealth stays at least one"), F.Attributes.GetMaxHealth(), 1.f);
	return true;
}
#endif
