#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AIController.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "Combat/ProjectRProjectile.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestCharacter.h"
#include "Tests/Support/ProjectRTestProjectiles.h"
#include "Tests/Support/ProjectRTestWorld.h"
#include <limits>

namespace ProjectRProjectileTests
{
using namespace ProjectRGameplayTags;

float Health(AProjectRTestCharacter* Character)
{
	return Character->GetAbilitySystemComponent()->GetSetChecked<UProjectRAttributeSet>()->GetHealth();
}

struct FFixture
{
	FProjectRTestWorld TestWorld{true};
	UWorld& World = TestWorld.Get();
	FProjectRProjectileParams Params;

	AProjectRTestCharacter* Spawn(float X, float Y = 0.f, uint8 Team = 1)
	{
		auto* Character = World.SpawnActor<AProjectRTestCharacter>(FVector(X, Y, 0.f), FRotator::ZeroRotator);
		Character->SetTestTeamId(FGenericTeamId(Team));
		World.SpawnActor<AAIController>()->Possess(Character);
		return Character;
	}

	AProjectRTestCharacter* Source = Spawn(0.f, 0.f, 0);
	AProjectRTestCharacter* Target = Spawn(400.f);
	UAbilitySystemComponent* ASC = Source->GetAbilitySystemComponent();

	FFixture()
	{
		Params.Direction = FVector(1.f, 0.f, 2.f);
		Params.Speed = 2000.f;
		Params.MaxRange = 800.f;
		Params.Radius = 20.f;
		Params.Payload.SourceASC = ASC;
		Params.Payload.DamageSpec = ASC->MakeOutgoingSpec(UProjectRGameplayEffect_Damage::StaticClass(), 1.f, ASC->MakeEffectContext());
		Params.Payload.DamageSpec.Data->SetSetByCallerMagnitude(SetByCaller_Damage, 10.f);
	}

	AProjectRProjectile* Launch()
	{
		return AProjectRProjectile::Launch(World, AProjectRProjectile::StaticClass(), Source->GetActorLocation(), Params);
	}

	AActor* Barrier(float X, ECollisionResponse Response)
	{
		AActor* Actor = World.SpawnActor<AActor>();
		auto* Box = NewObject<UBoxComponent>(Actor);
		Actor->SetRootComponent(Box);
		Box->SetBoxExtent(FVector(5.f, 100.f, 100.f));
		Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Box->SetCollisionObjectType(ECC_WorldDynamic);
		Box->SetCollisionResponseToAllChannels(Response);
		Box->RegisterComponent();
		Actor->SetActorLocation(FVector(X, 0.f, 0.f));
		return Actor;
	}
};
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRProjectileTest, "ProjectR.Combat.Projectile", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRProjectileTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("FirstHostile"), TEXT("FriendlyAndDead"), TEXT("MaxRange"),
		TEXT("Explosion"), TEXT("RangeExplosion"), TEXT("WallExplosion"), TEXT("DeadSource"), TEXT("DestroyedSource"),
		TEXT("PointBlank"), TEXT("HighSpeed"), TEXT("Wall"), TEXT("Trigger"), TEXT("Weapon"), TEXT("WeaponBeforeWall"),
		TEXT("InvalidParams"), TEXT("BasicAttackAfterEnd"), TEXT("ReentrantDamage"), TEXT("OnHitEffect")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRProjectileTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRProjectileTests;
	FFixture F;
	if (Parameters == TEXT("InvalidParams"))
	{
		AddExpectedMessagePlain(TEXT("Invalid projectile class, direction or dimensions"), ELogVerbosity::Warning,
			EAutomationExpectedMessageFlags::Contains, 14);
		TestNull(TEXT("Null class"), AProjectRProjectile::Launch(F.World, nullptr, FVector::ZeroVector, F.Params));
		const FProjectRProjectileParams Valid = F.Params;
		for (float Value : {0.f, -1.f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
		{
			F.Params.Speed = Value;
			TestNull(TEXT("Invalid speed"), F.Launch());
			F.Params = Valid;
			F.Params.MaxRange = Value;
			TestNull(TEXT("Invalid range"), F.Launch());
			F.Params = Valid;
			F.Params.Radius = Value;
			TestNull(TEXT("Invalid radius"), F.Launch());
			F.Params = Valid;
		}
		F.Params.Direction = FVector::UpVector;
		TestNull(TEXT("Zero horizontal direction"), F.Launch());
		return true;
	}
	if (Parameters == TEXT("BasicAttackAfterEnd"))
	{
		AddExpectedMessagePlain(TEXT("missing table or incompatible row struct"), ELogVerbosity::Warning);
		const auto Handle = F.ASC->GiveAbility(FGameplayAbilitySpec(UProjectRTestProjectileAttack::StaticClass(), 1));
		auto* Attack = CastChecked<UProjectRTestProjectileAttack>(F.ASC->FindAbilitySpecFromHandle(Handle)->GetPrimaryInstance());
		for (int32 Index = 0; Index < 2; ++Index)
		{
			if (!TestTrue(TEXT("Activate attack"), F.ASC->TryActivateAbility(Handle))) { return false; }
			F.ASC->SetNumericAttributeBase(UProjectRAttributeSet::GetBaseDamageRateAttribute(), 0.5f);
			Attack->Release();
			Attack->Release();
			F.ASC->SetNumericAttributeBase(UProjectRAttributeSet::GetBaseDamageRateAttribute(), 1.f);
			F.ASC->CancelAllAbilities();
			TestFalse(TEXT("Ability ended before impact"), Attack->IsActive());
			TArray<AProjectRProjectile*> Shots;
			for (TActorIterator<AProjectRProjectile> It(&F.World); It; ++It) { Shots.Add(*It); }
			if (!TestEqual(TEXT("One projectile per activation"), Shots.Num(), 1)) { return false; }
			Shots[0]->Tick(0.5f);
			TestEqual(TEXT("Release rate captured"), Health(F.Target), 100.f - 4.f * (Index + 1));
		}
		return true;
	}

	AProjectRTestCharacter* Other = nullptr;
	AProjectRTestCharacter* Friendly = nullptr;
	AProjectRTestCharacter* Dead = nullptr;
	float ExpectedHealth = 90.f;
	if (Parameters == TEXT("FirstHostile")) { Other = F.Spawn(600.f); }
	if (Parameters == TEXT("FriendlyAndDead"))
	{
		Friendly = F.Spawn(130.f, 0.f, 0);
		Dead = F.Spawn(260.f);
		Dead->GetAbilitySystemComponent()->AddLooseGameplayTag(State_Dead);
	}
	if (Parameters == TEXT("MaxRange"))
	{
		F.Params.MaxRange = 200.f;
		ExpectedHealth = 100.f;
	}
	if (Parameters.EndsWith(TEXT("Explosion")))
	{
		F.Params.ExplosionRadius = 200.f;
		// The rear pawn is within range of the endpoint or wall, but outside an explosion on the target.
		Other = Parameters == TEXT("Explosion") ? F.Spawn(350.f, 130.f) : F.Spawn(100.f, 120.f);
		if (Parameters == TEXT("RangeExplosion")) { F.Params.MaxRange = 260.f; }
		if (Parameters == TEXT("WallExplosion")) { F.Barrier(265.f, ECR_Block); }
		// Supply another Pawn collider to verify one application per actor.
		auto* Extra = NewObject<UBoxComponent>(Other);
		Extra->SetupAttachment(Other->GetRootComponent());
		Extra->SetCollisionObjectType(ECC_Pawn);
		Extra->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Extra->RegisterComponent();
	}
	if (Parameters == TEXT("OnHitEffect"))
	{
		auto Extra = F.ASC->MakeOutgoingSpec(UProjectRGameplayEffect_Damage::StaticClass(), 1.f, F.ASC->MakeEffectContext());
		Extra.Data->SetSetByCallerMagnitude(SetByCaller_Damage, 3.f);
		F.Params.Payload.OnHitSpecs.Add(Extra);
		ExpectedHealth = 87.f;
	}
	if (Parameters == TEXT("PointBlank")) { F.Target->SetActorLocation(F.Source->GetActorLocation()); }
	if (Parameters == TEXT("HighSpeed")) { F.Params.Speed = 100000.f; }
	if (Parameters == TEXT("Trigger")) { F.Barrier(200.f, ECR_Overlap); }
	if (Parameters.StartsWith(TEXT("Weapon"))) { F.Barrier(120.f, ECR_Block)->SetOwner(F.Source); }
	if (Parameters == TEXT("Wall") || Parameters == TEXT("WeaponBeforeWall"))
	{
		F.Barrier(200.f, ECR_Block);
		ExpectedHealth = 100.f;
	}

	AProjectRProjectile* Shot = F.Launch();
	if (!TestNotNull(TEXT("Projectile spawned"), Shot)) { return false; }
	TestTrue(TEXT("Horizontal launch"), Shot->GetActorForwardVector().Equals(FVector::ForwardVector));
	TestTrue(TEXT("Avatar owns and instigates"), Shot->GetOwner() == F.Source && Shot->GetInstigator() == F.Source);
	if (Parameters == TEXT("DeadSource"))
	{
		auto Lethal = F.ASC->MakeOutgoingSpec(UProjectRGameplayEffect_Damage::StaticClass(), 1.f, F.ASC->MakeEffectContext());
		Lethal.Data->SetSetByCallerMagnitude(SetByCaller_Damage, 100.f);
		F.ASC->ApplyGameplayEffectSpecToSelf(*Lethal.Data.Get());
		TestTrue(TEXT("Source died in flight"), IsValid(F.Source) && F.ASC->HasMatchingGameplayTag(State_Dead));
	}
	if (Parameters == TEXT("DestroyedSource"))
	{
		F.Source->Destroy();
		ExpectedHealth = 100.f;
		Shot->Tick(0.05f);
		if (!TestTrue(TEXT("Still flying without source"), IsValid(Shot))) { return false; }
		TestTrue(TEXT("Advanced after destruction"), Shot->GetActorLocation().Equals(FVector(100.f, 0.f, 0.f), 0.01f));
	}
	if (Parameters == TEXT("ReentrantDamage"))
	{
		F.Target->GetAbilitySystemComponent()->OnGameplayEffectAppliedDelegateToSelf.AddLambda(
			[Shot](UAbilitySystemComponent*, const FGameplayEffectSpec&, FActiveGameplayEffectHandle)
			{
				Shot->Tick(0.5f);
				Shot->Destroy();
			});
	}
	Shot->Tick(Parameters == TEXT("HighSpeed") ? 0.01f : 0.5f);
	TestFalse(TEXT("Projectile finished"), IsValid(Shot));
	TestEqual(TEXT("Target health"), Health(F.Target), ExpectedHealth);
	if (Other) { TestEqual(TEXT("Second hostile health"), Health(Other), F.Params.ExplosionRadius > 0.f ? 90.f : 100.f); }
	if (Friendly) { TestEqual(TEXT("Friendly untouched"), Health(Friendly), 100.f); }
	if (Dead) { TestEqual(TEXT("Dead untouched"), Health(Dead), 100.f); }
	return true;
}
#endif
