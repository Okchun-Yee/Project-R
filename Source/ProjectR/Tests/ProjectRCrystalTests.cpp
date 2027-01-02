#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "AbilitySystem/ProjectRSkillModifierComponent.h"
#include "Combat/ProjectRCrystal.h"
#include "Combat/ProjectRProjectile.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestCharacter.h"
#include "Tests/Support/ProjectRTestSkills.h"

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRCrystalTest, "ProjectR.Combat.Crystal", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRCrystalTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Replacement"), TEXT("Lifetime"), TEXT("Death"), TEXT("DestroyedSource"),
		TEXT("ThreeResonances"), TEXT("RuneIsolation"), TEXT("OwnCrystal"), TEXT("OtherCrystal"), TEXT("Basic"),
		TEXT("RangeInside"), TEXT("RangeOutside"), TEXT("WallFirst"), TEXT("TargetFirst"), TEXT("TargetInside")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRCrystalTest::RunTest(const FString& Parameters)
{
	FProjectRPointAreaFixture F;
	const FVector Center = F.Target->GetActorLocation();
	if (Parameters == TEXT("RuneIsolation"))
	{
		auto* Modifiers = NewObject<UProjectRSkillModifierComponent>(F.Source);
		F.Source->AddInstanceComponent(Modifiers);
		Modifiers->RegisterComponent();
		FProjectRSkillModifier Modifier;
		auto& Effect = Modifier.OnHitEffects.AddDefaulted_GetRef();
		Effect.Effect = UProjectRGameplayEffect_Damage::StaticClass();
		Effect.Magnitude = 3.f;
		Modifiers->AddModifier(Modifier);
		F.ASC->SetNumericAttributeBase(UProjectRAttributeSet::GetBaseDamageRateAttribute(), 0.5f);
		if (!TestTrue(TEXT("W confirmed"), F.CastAt(Center, false, true))) { return false; }
		TestNull(TEXT("No early crystal"), AProjectRCrystal::FindForSource(F.World, F.ASC));
		F.ASC->SetNumericAttributeBase(UProjectRAttributeSet::GetBaseDamageRateAttribute(), 1.f);
		F.Skill->OpenWindow();
		F.ASC->CancelAllAbilities();
		TestEqual(TEXT("W includes rune"), F.Health(), 87.f);
		auto* Placed = AProjectRCrystal::FindForSource(F.World, F.ASC);
		if (!TestNotNull(TEXT("W left a crystal"), Placed)) { return false; }
		TestTrue(TEXT("Same center on the ground"), Placed->GetActorLocation().Equals(Center - FVector::UpVector * F.Source->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
		Placed->Resonate();
		TestEqual(TEXT("Captured half damage without rune"), F.Health(), 82.f);
		return true;
	}

	const auto Place = [&](const FVector& Point)
	{
		return AProjectRCrystal::Place(F.World, AProjectRCrystal::StaticClass(), Point, F.Payload(7.f));
	};
	const bool bForeign = Parameters == TEXT("OtherCrystal");
	const bool bRange = Parameters.StartsWith(TEXT("Range"));
	FVector Point(200.f, 60.f, 100.f);
	if (bRange) { Point = FVector(200.f, Parameters == TEXT("RangeInside") ? 145.f : 155.f, 100.f); }
	if (Parameters == TEXT("TargetFirst")) { Point = FVector(540.f, 0.f, 0.f); }
	if (Parameters == TEXT("TargetInside")) { Point = FVector(440.f, 0.f, 0.f); }
	AProjectRCrystal* Crystal = Place(Point);
	if (!TestNotNull(TEXT("Placed crystal"), Crystal)) { return false; }
	TestFalse(TEXT("Nonblocking"), Crystal->GetActorEnableCollision());
	if (Parameters == TEXT("Replacement"))
	{
		const auto* Other = AProjectRCrystal::Place(F.World, AProjectRCrystal::StaticClass(), Center,
			F.Payload(7.f, F.Target->GetAbilitySystemComponent()));
		auto* NewCrystal = Place(Center);
		TestFalse(TEXT("Old crystal removed"), IsValid(Crystal));
		TestTrue(TEXT("Replacement found"), IsValid(NewCrystal) && AProjectRCrystal::FindForSource(F.World, F.ASC) == NewCrystal);
		TestTrue(TEXT("Independent crystal"), IsValid(Other) && AProjectRCrystal::FindForSource(F.World, F.Target->GetAbilitySystemComponent()) == Other);
		TestEqual(TEXT("No replacement damage"), F.Health(), 100.f);
		return true;
	}
	if (Parameters == TEXT("Lifetime") || Parameters == TEXT("Death") || Parameters == TEXT("DestroyedSource"))
	{
		if (Parameters == TEXT("Lifetime"))
		{
			F.Source->GetCharacterMovement()->DisableMovement();
			F.Target->GetCharacterMovement()->DisableMovement();
			F.TestWorld.Advance(7.f, 0.1f);
			TestTrue(TEXT("Alive before expiry"), IsValid(Crystal));
			F.TestWorld.Advance(1.2f, 0.1f);
		}
		else if (Parameters == TEXT("Death")) { F.ASC->AddLooseGameplayTag(ProjectRGameplayTags::State_Dead); }
		else { F.Source->Destroy(); }
		TestFalse(TEXT("Removed"), IsValid(Crystal));
		TestEqual(TEXT("Silent removal"), F.Health(), 100.f);
		return true;
	}
	if (Parameters == TEXT("ThreeResonances"))
	{
		auto& Applied = F.Target->GetAbilitySystemComponent()->OnGameplayEffectAppliedDelegateToSelf;
		const auto Handle = Applied.AddLambda([Crystal](UAbilitySystemComponent*, const FGameplayEffectSpec&, FActiveGameplayEffectHandle)
		{
			Crystal->Resonate();
		});
		Crystal->Resonate();
		Applied.Remove(Handle);
		TestEqual(TEXT("Re-entry ignored"), F.Health(), 93.f);
		Crystal->Resonate();
		TestTrue(TEXT("One left"), IsValid(Crystal));
		Crystal->Resonate();
		TestEqual(TEXT("Three hits"), F.Health(), 79.f);
		TestFalse(TEXT("Exhausted"), IsValid(Crystal));
		return true;
	}

	FProjectRProjectileParams Shot;
	Shot.Direction = FVector::ForwardVector;
	Shot.Speed = 1000.f;
	Shot.MaxRange = bRange ? 200.f : 800.f;
	Shot.Radius = 20.f;
	Shot.ExplosionRadius = Parameters == TEXT("Basic") ? 0.f : 150.f;
	Shot.Payload = F.Payload(11.f);
	if (bForeign)
	{
		auto* Other = F.Spawn(FVector(0.f, 300.f, 0.f), 0);
		Shot.Payload = F.Payload(11.f, Other->GetAbilitySystemComponent());
	}
	if (Parameters == TEXT("WallFirst"))
	{
		auto* Wall = F.World.SpawnActor<AActor>();
		auto* Box = NewObject<UBoxComponent>(Wall);
		Wall->SetRootComponent(Box);
		Box->SetBoxExtent(FVector(5.f, 100.f, 100.f));
		Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Box->SetCollisionObjectType(ECC_WorldDynamic);
		Box->SetCollisionResponseToAllChannels(ECR_Block);
		Box->RegisterComponent();
		Wall->SetActorLocation(FVector(120.f, 0.f, 0.f));
	}
	if (bRange || Parameters == TEXT("OwnCrystal"))
	{
		F.Target->SetActorLocation(FVector(200.f, 120.f, 0.f));
	}
	auto* Projectile = AProjectRProjectile::Launch(F.World, AProjectRProjectile::StaticClass(), FVector::ZeroVector, Shot);
	if (!TestNotNull(TEXT("Launched"), Projectile)) { return false; }
	Projectile->Tick(0.25f);
	if (bForeign || Parameters == TEXT("Basic") || Parameters.StartsWith(TEXT("Target")))
	{
		if (!TestTrue(TEXT("Still flying"), IsValid(Projectile))) { return false; }
		Projectile->Tick(0.6f);
		TestEqual(TEXT("Target impact resonates only the nearby owned crystal"), F.Health(),
			Parameters == TEXT("TargetInside") ? 82.f : 89.f);
	}
	else if (Parameters == TEXT("WallFirst"))
	{
		TestEqual(TEXT("Wall explosion triggers only resonance"), F.Health(), 93.f);
	}
	else
	{
		TestEqual(TEXT("Independent explosion and in-range resonance"), F.Health(),
			Parameters == TEXT("RangeOutside") ? 89.f : 82.f);
	}
	TestFalse(TEXT("Impact finished"), IsValid(Projectile));
	return true;
}
#endif
