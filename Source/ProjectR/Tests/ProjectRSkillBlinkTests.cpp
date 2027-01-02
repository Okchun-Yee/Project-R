#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "Combat/ProjectRCrystal.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestCharacter.h"
#include "Tests/Support/ProjectRTestSkills.h"

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRSkillBlinkTest, "ProjectR.Combat.SkillBlink", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRSkillBlinkTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("ClampThroughEnemy"), TEXT("Short"), TEXT("Forward"), TEXT("Wall"), TEXT("Blocked"),
		TEXT("Departure"), TEXT("SizeScale"), TEXT("Recovery"), TEXT("OtherActors")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRSkillBlinkTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRGameplayTags;
	FProjectRPointAreaFixture F;
	const bool bScaled = Parameters == TEXT("SizeScale");
	const auto Handle = F.ASC->GiveAbility(FGameplayAbilitySpec(UProjectRTestBlink::StaticClass(), 1));
	auto* Blink = CastChecked<UProjectRTestBlink>(F.ASC->FindAbilitySpecFromHandle(Handle)->GetPrimaryInstance());
	Blink->Configure(bScaled ? 2.f : 1.f);
	FVector Cursor(1200.f, 0.f, 500.f);
	FVector Expected(800.f, 0.f, 0.f);
	if (Parameters == TEXT("Short"))
	{
		Cursor = FVector(0.f, 150.f, -700.f);
		Expected = FVector(0.f, 150.f, 0.f);
	}
	if (Parameters == TEXT("Forward"))
	{
		Cursor = FVector::ZeroVector;
		F.Source->SetActorRotation(FRotator(0.f, 90.f, 0.f));
		Expected = FVector(0.f, 800.f, 0.f);
	}
	const bool bBlocked = Parameters == TEXT("Blocked");
	if (Parameters == TEXT("Wall") || bBlocked)
	{
		auto* Wall = F.World.SpawnActor<AActor>();
		auto* Box = NewObject<UBoxComponent>(Wall);
		Wall->SetRootComponent(Box);
		Wall->AddInstanceComponent(Box);
		Box->SetBoxExtent(FVector(10.f, 300.f, 300.f));
		Box->SetCollisionObjectType(ECC_WorldStatic);
		Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Box->SetCollisionResponseToAllChannels(ECR_Block);
		Box->RegisterComponent();
		const float CapsuleRadius = F.Source->GetCapsuleComponent()->GetScaledCapsuleRadius();
		Wall->SetActorLocation(FVector(bBlocked ? CapsuleRadius + 11.f : 300.f, 0.f, 0.f));
		Expected.X = bBlocked ? 0.f : 290.f - CapsuleRadius - 3.f;
		if (bBlocked) { F.Target->SetActorLocation(FVector(0.f, 150.f, 0.f)); }
	}
	AProjectRProjectile* Shot = nullptr;
	AProjectRCrystal* Crystal = nullptr;
	if (Parameters == TEXT("OtherActors"))
	{
		FProjectRProjectileParams Params;
		Params.Payload = F.Payload(5.f);
		Params.Direction = FVector::RightVector;
		Params.MaxRange = 900.f;
		Params.Speed = 500.f;
		Params.Radius = 10.f;
		Shot = AProjectRProjectile::Launch(F.World, AProjectRProjectile::StaticClass(), FVector::ZeroVector, Params);
		Crystal = AProjectRCrystal::Place(F.World, AProjectRCrystal::StaticClass(), FVector(300.f, 0.f, 0.f), F.Payload(5.f));
		if (!TestNotNull(TEXT("Projectile"), Shot) || !TestNotNull(TEXT("Crystal"), Crystal)) { return false; }
	}
	AProjectRTestCharacter* ArrivalTarget = nullptr;
	if (bScaled || Parameters == TEXT("Departure"))
	{
		F.Target->SetActorLocation(FVector(0.f, bScaled ? 320.f : 150.f, 0.f));
		ArrivalTarget = F.Spawn(Expected + FVector(0.f, 140.f, 0.f), 1);
	}
	F.Source->GetCharacterMovement()->Velocity = FVector(100.f, 0.f, 0.f);
	FGameplayEventData Event;
	auto* Location = new FGameplayAbilityTargetData_LocationInfo();
	Location->TargetLocation.LocationType = EGameplayAbilityTargetingLocationType::LiteralTransform;
	Location->TargetLocation.LiteralTransform.SetLocation(Cursor);
	Event.TargetData.Add(Location);
	if (!TestTrue(TEXT("E activated"), F.ASC->TriggerAbilityFromGameplayEvent(Handle, F.ASC->AbilityActorInfo.Get(),
		Event_Input_Skill_E, &Event, *F.ASC))) { return false; }
	TestTrue(TEXT("Immediate horizontal destination"), F.Source->GetActorLocation().Equals(Expected, 2.f));
	TestTrue(TEXT("Faces travel"), F.Source->GetActorForwardVector().Equals(bBlocked ? FVector::ForwardVector : Expected.GetSafeNormal(), 0.01f));
	TestTrue(TEXT("Stopped"), F.Source->GetVelocity().IsNearlyZero());
	Blink->OpenWindow();
	TestTrue(TEXT("Window does not blink again"), F.Source->GetActorLocation().Equals(Expected, 2.f));
	TestEqual(TEXT("Departure damage only once"), F.Health(), (ArrivalTarget || bBlocked) ? 90.f : 100.f);
	if (ArrivalTarget)
	{
		TestEqual(TEXT("Arrival untouched"), ArrivalTarget->GetAbilitySystemComponent()->GetSetChecked<UProjectRAttributeSet>()->GetHealth(), 100.f);
	}
	if (Shot)
	{
		TestTrue(TEXT("Shot still at launch"), IsValid(Shot) && Shot->GetActorLocation().IsNearlyZero());
		TestTrue(TEXT("Crystal still in place"), IsValid(Crystal) && AProjectRCrystal::FindForSource(F.World, F.ASC) == Crystal
			&& Crystal->GetActorLocation().Equals(FVector(300.f, 0.f, 0.f)));
	}
	if (Parameters == TEXT("Recovery"))
	{
		TestFalse(TEXT("No aiming"), F.ASC->HasMatchingGameplayTag(State_Aiming));
		TestFalse(TEXT("No armor"), F.ASC->HasMatchingGameplayTag(Status_SuperArmor));
		TestFalse(TEXT("No invincibility"), F.ASC->HasMatchingGameplayTag(Status_Invincible));
		TestTrue(TEXT("Movement blocked"), F.ASC->HasMatchingGameplayTag(Block_Move));
		TestEqual(TEXT("E cooldown"), Blink->GetCooldownTimeRemaining(), 5.f, 0.01f);
		F.TestWorld.Advance(0.45f);
		TestFalse(TEXT("Recovery ended"), F.ASC->HasMatchingGameplayTag(Block_Move));
		TestFalse(TEXT("Cooldown still blocks E"), Blink->CheckCooldown(Handle, F.ASC->AbilityActorInfo.Get()));
	}
	return true;
}
#endif
