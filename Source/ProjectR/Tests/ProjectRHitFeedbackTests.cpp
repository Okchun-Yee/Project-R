#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include <atomic>
#include "AIController.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "AbilitySystem/Abilities/ProjectRAbility_BasicAttack.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "Animation/AnimMontage.h"
#include "Animation/ProjectRAnimNotifyState_HitWindow.h"
#include "Components/CapsuleComponent.h"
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

namespace ProjectRHitFeedbackTests
{
using namespace ProjectRGameplayTags;

struct FFeedbackLogs : FOutputDevice
{
	std::atomic<int32> Warnings{0};
	std::atomic<int32> Hits{0};
	FFeedbackLogs() { GLog->Flush(); GLog->AddOutputDevice(this); }
	~FFeedbackLogs() { GLog->Flush(); GLog->RemoveOutputDevice(this); }
	int32 GetWarnings() const { GLog->Flush(); return Warnings.load(std::memory_order_relaxed); }
	int32 GetHits() const { GLog->Flush(); return Hits.load(std::memory_order_relaxed); }
	virtual void Serialize(const TCHAR* Message, ELogVerbosity::Type Verbosity, const FName& Category) override
	{
		if (Category != FName(TEXT("LogProjectRAbility"))) { return; }
		if (Verbosity == ELogVerbosity::Warning &&
			(FCString::Strstr(Message, TEXT("Missing enemy feedback montage")) || FCString::Strstr(Message, TEXT("No enemy data"))))
		{
			Warnings.fetch_add(1, std::memory_order_relaxed);
		}
		if (FCString::Strstr(Message, TEXT(" hit ")) && FCString::Strstr(Message, TEXT(": damage ")))
		{
			Hits.fetch_add(1, std::memory_order_relaxed);
		}
	}
};

struct FFixture
{
	FProjectRTestWorld TestWorld;

	explicit FFixture(bool bPhysics = false) : TestWorld(bPhysics) {}

	AProjectREnemy& SpawnEnemy(UProjectREnemyData* Data, FVector Location = FVector::ZeroVector)
	{
		const FTransform Transform(Location);
		AProjectREnemy* Enemy = TestWorld.Get().SpawnActorDeferred<AProjectREnemy>(
			AProjectREnemy::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		check(Enemy);
		// Set the reflected protected property before FinishSpawning auto possesses the enemy.
		FObjectProperty* Property = FindFProperty<FObjectProperty>(AProjectREnemy::StaticClass(), TEXT("EnemyData"));
		check(Property);
		Property->SetObjectPropertyValue_InContainer(Enemy, Data);
		Enemy->FinishSpawning(Transform);
		return *Enemy;
	}

	static void Damage(AProjectRCharacterBase& Character, float Amount)
	{
		UAbilitySystemComponent* ASC = Character.GetAbilitySystemComponent();
		FGameplayEffectSpecHandle Spec = ASC->MakeOutgoingSpec(UProjectRGameplayEffect_Damage::StaticClass(), 1.f, ASC->MakeEffectContext());
		check(Spec.IsValid());
		Spec.Data->SetSetByCallerMagnitude(SetByCaller_Damage, Amount);
		ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	}
};
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRHitFeedbackDelegateTest, "ProjectR.Combat.HitFeedback.Delegates", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRHitFeedbackDelegateTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	const TArray<FString> Cases = {TEXT("Positive"), TEXT("Lethal"), TEXT("Overkill"), TEXT("Zero"), TEXT("Negative"), TEXT("Dodge"), TEXT("Dead")};
	OutBeautifiedNames.Append(Cases);
	OutTestCommands.Append(Cases);
}

bool FProjectRHitFeedbackDelegateTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHitFeedbackTests;
	FFixture F;
	AProjectREnemy& Enemy = F.SpawnEnemy(NewObject<UProjectREnemyData>());
	UAbilitySystemComponent& ASC = *Enemy.GetAbilitySystemComponent();
	UProjectRAttributeSet& Attributes = const_cast<UProjectRAttributeSet&>(*ASC.GetSetChecked<UProjectRAttributeSet>());
	int32 Damaged = 0;
	int32 Deaths = 0;
	float ReportedDamage = 0.f;
	float HealthAtNotification = -1.f;
	float IncomingAtNotification = -1.f;
	const FDelegateHandle DamageHandle = Attributes.OnDamaged.AddLambda([&](float Amount, bool)
	{
		++Damaged;
		ReportedDamage = Amount;
		HealthAtNotification = Attributes.GetHealth();
		IncomingAtNotification = Attributes.GetIncomingDamage();
	});
	const FDelegateHandle DeathHandle = Attributes.OnOutOfHealth.AddLambda([&]() { ++Deaths; });
	const bool bDodge = Parameters == TEXT("Dodge");
	const bool bDead = Parameters == TEXT("Dead");
	if (bDodge || bDead) { ASC.AddLooseGameplayTag(bDodge ? State_Dodge : State_Dead); }
	float Amount = 10.f;
	if (Parameters == TEXT("Lethal")) { Amount = 100.f; }
	if (Parameters == TEXT("Overkill")) { Amount = 150.f; }
	if (Parameters == TEXT("Zero")) { Amount = 0.f; }
	if (Parameters == TEXT("Negative")) { Amount = -10.f; }
	FFixture::Damage(Enemy, Amount);
	const bool bPositive = Parameters == TEXT("Positive");
	const bool bLethal = Parameters == TEXT("Lethal") || Parameters == TEXT("Overkill");
	TestEqual(TEXT("Only surviving positive damage notifies"), Damaged, bPositive ? 1 : 0);
	TestEqual(TEXT("Only lethal damage notifies death"), Deaths, bLethal ? 1 : 0);
	TestEqual(TEXT("Health reflects executed damage"), Attributes.GetHealth(), bLethal ? 0.f : bPositive ? 90.f : 100.f);
	if (bPositive)
	{
		TestEqual(TEXT("Delegate carries damage amount"), ReportedDamage, 10.f);
		TestEqual(TEXT("Health updated before notification"), HealthAtNotification, 90.f);
		TestEqual(TEXT("Meta damage consumed before notification"), IncomingAtNotification, 0.f);
		Enemy.GetController()->UnPossess();
		F.TestWorld.Get().SpawnActor<AAIController>()->Possess(&Enemy);
		FFixture::Damage(Enemy, 20.f);
		TestEqual(TEXT("Next hit after repossession notifies exactly once"), Damaged, 2);
		TestEqual(TEXT("Next hit reports its own amount"), ReportedDamage, 20.f);
		TestEqual(TEXT("Repossession preserves health"), HealthAtNotification, 70.f);
	}
	if (bLethal)
	{
		FFixture::Damage(Enemy, 10.f);
		TestEqual(TEXT("Corpse never notifies damaged"), Damaged, 0);
		TestEqual(TEXT("Corpse never repeats death"), Deaths, 1);
	}
	Attributes.OnDamaged.Remove(DamageHandle);
	Attributes.OnOutOfHealth.Remove(DeathHandle);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRHitFeedbackLifeSpanTest, "ProjectR.Combat.HitFeedback.CorpseLifeSpan", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRHitFeedbackLifeSpanTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	const TArray<FString> Cases = {TEXT("Default"), TEXT("Custom"), TEXT("Zero")};
	OutBeautifiedNames.Append(Cases);
	OutTestCommands.Append(Cases);
}

bool FProjectRHitFeedbackLifeSpanTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHitFeedbackTests;
	FFixture F;
	UProjectREnemyData* Data = NewObject<UProjectREnemyData>();
	TestEqual(TEXT("Default corpse lifetime is five seconds"), Data->CorpseLifeSpan, 5.f);
	if (Parameters == TEXT("Custom")) { Data->CorpseLifeSpan = 0.5f; }
	if (Parameters == TEXT("Zero")) { Data->CorpseLifeSpan = 0.f; }
	const float LifeSpan = Data->CorpseLifeSpan;
	AProjectREnemy& Enemy = F.SpawnEnemy(Data);
	// Enable mesh queries first so the death assertion proves collision was disabled.
	Enemy.GetMesh()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	TestEqual(TEXT("Mesh starts queryable"), Enemy.GetMesh()->GetCollisionEnabled(), ECollisionEnabled::QueryOnly);
	F.TestWorld.Advance(0.2f);
	TestEqual(TEXT("No corpse timer while alive"), Enemy.GetLifeSpan(), 0.f);
	FFixture::Damage(Enemy, 100.f);
	TestEqual(TEXT("Death disables capsule collision"), Enemy.GetCapsuleComponent()->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
	TestEqual(TEXT("Death disables mesh collision"), Enemy.GetMesh()->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
	TestTrue(TEXT("Death arms configured timer"), FMath::IsNearlyEqual(Enemy.GetLifeSpan(), LifeSpan));
	// Weak pointer avoids accessing the actor after the timer destroys it.
	TWeakObjectPtr<AProjectREnemy> Corpse(&Enemy);
	if (LifeSpan > 0.f)
	{
		F.TestWorld.Advance(LifeSpan - 0.1f);
		TestTrue(TEXT("Corpse exists before deadline"), Corpse.IsValid());
		F.TestWorld.Advance(0.2f);
		TestFalse(TEXT("Corpse destroyed after deadline"), Corpse.IsValid());
	}
	else
	{
		F.TestWorld.Advance(5.2f);
		TestTrue(TEXT("Zero keeps corpse beyond default deadline"), Corpse.IsValid());
	}
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRHitFeedbackMissingTest, "ProjectR.Combat.HitFeedback.SetupWarnings", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRHitFeedbackMissingTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	const TArray<FString> Cases = {TEXT("MissingData"), TEXT("MissingBoth"), TEXT("MissingHit"), TEXT("MissingDeath"), TEXT("Complete")};
	OutBeautifiedNames.Append(Cases);
	OutTestCommands.Append(Cases);
}

bool FProjectRHitFeedbackMissingTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHitFeedbackTests;
	FFixture F;
	UProjectREnemyData* Data = nullptr;
	if (Parameters != TEXT("MissingData"))
	{
		Data = NewObject<UProjectREnemyData>();
		if (Parameters == TEXT("MissingDeath") || Parameters == TEXT("Complete")) { Data->HitReactMontage = NewObject<UAnimMontage>(Data); }
		if (Parameters == TEXT("MissingHit") || Parameters == TEXT("Complete")) { Data->DeathMontage = NewObject<UAnimMontage>(Data); }
	}
	FFeedbackLogs Logs;
	AProjectREnemy& Enemy = F.SpawnEnemy(Data);
	const int32 ExpectedWarnings = Parameters == TEXT("Complete") ? 0 : 1;
	TestEqual(TEXT("Missing feedback warns once at setup"), Logs.GetWarnings(), ExpectedWarnings);
	TestNull(TEXT("Fixture has no animation instance"), Enemy.GetMesh()->GetAnimInstance());
	Enemy.GetController()->UnPossess();
	F.TestWorld.Get().SpawnActor<AAIController>()->Possess(&Enemy);
	FFixture::Damage(Enemy, 10.f);
	FFixture::Damage(Enemy, 10.f);
	FFixture::Damage(Enemy, 100.f);
	TestTrue(TEXT("Missing data or unplayable montage safely reaches death"), Enemy.IsDead());
	TestEqual(TEXT("Repossession and damage paths never repeat setup warnings"), Logs.GetWarnings(), ExpectedWarnings);
	TestEqual(TEXT("Direct damage adds no basic attack hit log"), Logs.GetHits(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRHitFeedbackSweepTest, "ProjectR.Combat.HitFeedback.DeadSweepFilter", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectRHitFeedbackSweepTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHitFeedbackTests;
	FFixture F(true);
	UWorld& World = F.TestWorld.Get();
	AProjectRTestCharacter* Attacker = World.SpawnActor<AProjectRTestCharacter>();
	Attacker->SetTestTeamId(FGenericTeamId(0));
	World.SpawnActor<AAIController>()->Possess(Attacker);
	AProjectREnemy& Dead = F.SpawnEnemy(NewObject<UProjectREnemyData>(), FVector(120.f, -50.f, 0.f));
	AProjectREnemy& Living = F.SpawnEnemy(NewObject<UProjectREnemyData>(), FVector(120.f, 50.f, 0.f));
	FFixture::Damage(Dead, 100.f);
	// Keep an independent Pawn collider queryable to exercise the tag filter itself.
	USphereComponent* Extra = NewObject<USphereComponent>(&Dead);
	Dead.AddInstanceComponent(Extra);
	Extra->SetupAttachment(Dead.GetRootComponent());
	Extra->SetSphereRadius(20.f);
	Extra->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Extra->SetCollisionObjectType(ECC_Pawn);
	Extra->SetCollisionResponseToAllChannels(ECR_Overlap);
	Extra->RegisterComponent();
	TArray<FHitResult> Hits;
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_Pawn);
	World.SweepMultiByObjectType(Hits, FVector::ZeroVector, FVector(150.f, 0.f, 0.f), FQuat::Identity,
		ObjectParams, FCollisionShape::MakeSphere(60.f),
		FCollisionQueryParams(SCENE_QUERY_STAT(ProjectRHitFeedbackTest), false, Attacker));
	TestTrue(TEXT("Corpse actually appears in raw sweep"), Hits.ContainsByPredicate([&](const FHitResult& Hit) { return Hit.GetActor() == &Dead; }));
	UAbilitySystemComponent& ASC = *Attacker->GetAbilitySystemComponent();
	const FGameplayAbilitySpecHandle Handle = ASC.GiveAbility(FGameplayAbilitySpec(UProjectRAbility_BasicAttack::StaticClass(), 1));
	if (!TestTrue(TEXT("Attack activates"), ASC.TryActivateAbility(Handle))) { return false; }
	UGameplayAbility* Ability = ASC.FindAbilitySpecFromHandle(Handle)->GetPrimaryInstance();
	FObjectPropertyBase* Phase = FindFProperty<FObjectPropertyBase>(UProjectRGameplayAbility::StaticClass(), TEXT("ActionPhaseMontage"));
	check(Phase && Ability);
	UAnimMontage* Montage = NewObject<UAnimMontage>(Ability);
	Phase->SetObjectPropertyValue_InContainer(Ability, Montage);
	UProjectRAnimNotifyState_HitWindow* Notify = NewObject<UProjectRAnimNotifyState_HitWindow>(Ability);
	FFeedbackLogs Logs;
	Notify->NotifyBegin(Attacker->GetMesh(), Montage, 0.1f, FAnimNotifyEventReference());
	Notify->NotifyEnd(Attacker->GetMesh(), Montage, FAnimNotifyEventReference());
	TestEqual(TEXT("Living target still takes damage"), Living.GetAbilitySystemComponent()->GetSetChecked<UProjectRAttributeSet>()->GetHealth(), 90.f);
	TestEqual(TEXT("Corpse stays at zero"), Dead.GetAbilitySystemComponent()->GetSetChecked<UProjectRAttributeSet>()->GetHealth(), 0.f);
	TestEqual(TEXT("Only living target logs a hit"), Logs.GetHits(), 1);
	ASC.CancelAllAbilities();
	return true;
}
#endif
