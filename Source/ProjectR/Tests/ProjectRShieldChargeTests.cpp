#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AIController.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "AbilitySystem/Abilities/ProjectRAbility_Dodge.h"
#include "AbilitySystem/Abilities/ProjectRAbility_HitReact.h"
#include "AbilitySystem/Abilities/ProjectRAbility_SkillCharge.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "AbilitySystem/ProjectRAbilitySet.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "AbilitySystem/ProjectRSkillModifierComponent.h"
#include "Animation/AnimMontage.h"
#include "Animation/ProjectRAnimInstance.h"
#include "Animation/ProjectRAnimNotifyState_HitWindow.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestCharacter.h"
#include "Tests/Support/ProjectRTestSkills.h"
#include "Tests/Support/ProjectRTestWorld.h"
#include "UObject/UnrealType.h"

namespace ProjectRShieldChargeTests
{
using namespace ProjectRGameplayTags;

void SetFloat(UObject* Object, const TCHAR* Name, float Value)
{
	FindFProperty<FFloatProperty>(Object->GetClass(), Name)->SetPropertyValue_InContainer(Object, Value);
}

struct FFixture
{
	FProjectRTestWorld TestWorld{true};
	AProjectRTestCharacter* Character;
	UProjectRAbilitySystemComponent* ASC;
	UProjectRAbility_SkillCharge* Charge;
	UDataTable* Table;
	FGameplayAbilitySpecHandle Handle;
	TArray<bool> CanceledEnds;
	FDelegateHandle EndDelegate;

	FFixture()
	{
		Character = Spawn(FVector::ZeroVector, 0);
		ASC = CastChecked<UProjectRAbilitySystemComponent>(Character->GetAbilitySystemComponent());
		auto* Set = NewObject<UProjectRAbilitySet>(Character);
		Set->Abilities = {{UProjectRAbility_SkillCharge::StaticClass(), Event_Input_Skill_Q},
			{UProjectRAbility_Dodge::StaticClass(), Event_Input_Dodge},
			{UProjectRAbility_HitReact::StaticClass(), Event_Hit_React}};
		Set->GiveToAbilitySystem(*ASC);
		auto* Spec = ASC->FindAbilitySpecFromClass(UProjectRAbility_SkillCharge::StaticClass());
		Handle = Spec->Handle;
		Charge = CastChecked<UProjectRAbility_SkillCharge>(Spec->GetPrimaryInstance());
		Table = NewObject<UDataTable>(Charge);
		Table->RowStruct = FProjectRSkillRow::StaticStruct();
		FProjectRSkillRow Values;
		Values.Damage = 15.f;
		Values.Cooldown = 8.f;
		Values.Range = 400.f;
		Values.SizeScale = 1.f;
		Table->AddRow(TEXT("Knight_Q"), Values);
		auto* Row = FindFProperty<FStructProperty>(Charge->GetClass(), TEXT("SkillRow"))->ContainerPtrToValuePtr<FDataTableRowHandle>(Charge);
		Row->DataTable = Table;
		Row->RowName = TEXT("Knight_Q");
		*FindFProperty<FStructProperty>(Charge->GetClass(), TEXT("CooldownTag"))->ContainerPtrToValuePtr<FGameplayTag>(Charge) = Cooldown_Skill_Q;
		EndDelegate = ASC->OnAbilityEnded.AddLambda([this](const FAbilityEndedData& Data)
		{
			if (Data.AbilityThatEnded == Charge) { CanceledEnds.Add(Data.bWasCancelled); }
		});
		TestWorld.Advance(0.01f);
	}

	~FFixture()
	{
		ASC->OnAbilityEnded.Remove(EndDelegate);
		ASC->CancelAllAbilities();
	}

	AProjectRTestCharacter* Spawn(FVector Location, uint8 Team = 1)
	{
		const FTransform Transform(Location);
		auto* Result = TestWorld.Get().SpawnActorDeferred<AProjectRTestCharacter>(
			AProjectRTestCharacter::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		Result->AutoPossessAI = EAutoPossessAI::Disabled;
		// Supply an empty set so possession does not emit a missing-startup-set warning.
		FindFProperty<FObjectPropertyBase>(Result->GetClass(), TEXT("StartupAbilitySet"))->SetObjectPropertyValue_InContainer(
			Result, NewObject<UProjectRAbilitySet>(Result));
		Result->FinishSpawning(Transform);
		Result->SetTestTeamId(FGenericTeamId(Team));
		TestWorld.Get().SpawnActor<AAIController>()->Possess(Result);
		// A mapless world never dispatches BeginPlay, and without it no component ticks.
		if (!Result->HasActorBegunPlay()) { Result->DispatchBeginPlay(); }
		Result->GetCharacterMovement()->GravityScale = 0.f;
		Result->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
		// Physical pawn blocking is unrelated to the skill's hostile-contact filtering.
		Result->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
		return Result;
	}

	int32 Send(FGameplayTag Tag, TOptional<FVector> Point = {})
	{
		FGameplayEventData Payload;
		Payload.EventTag = Tag;
		if (Point.IsSet())
		{
			auto* Location = new FGameplayAbilityTargetData_LocationInfo();
			Location->TargetLocation.LocationType = EGameplayAbilityTargetingLocationType::LiteralTransform;
			Location->TargetLocation.LiteralTransform.SetLocation(Point.GetValue());
			Payload.TargetData.Add(Location);
		}
		return ASC->HandleGameplayEvent(Tag, &Payload);
	}

	void Start()
	{
		Send(Event_Input_Skill_Q);
		// A nearby click selects facing, never the travel distance.
		Send(Event_Input_Confirm, FVector(10.f, 0.f, 0.f));
	}

	void Damage(float Amount)
	{
		FGameplayEffectSpec Spec(GetDefault<UProjectRGameplayEffect_Damage>(), ASC->MakeEffectContext(), 1.f);
		Spec.SetSetByCallerMagnitude(SetByCaller_Damage, Amount);
		ASC->ApplyGameplayEffectSpecToSelf(Spec);
	}

	void Modifier(EProjectRSkillStat Stat)
	{
		auto* Component = Character->FindComponentByClass<UProjectRSkillModifierComponent>();
		if (!Component)
		{
			Component = NewObject<UProjectRSkillModifierComponent>(Character);
			Character->AddInstanceComponent(Component);
			Component->RegisterComponent();
		}
		FProjectRSkillModifier Modifier;
		Modifier.TargetSkillID = TEXT("Knight_Q");
		Modifier.Changes.Add({Stat, 0.f, 1.f});
		Component->AddModifier(Modifier);
	}

	UBoxComponent* Wall(FVector Location, FVector Extent)
	{
		auto* Actor = TestWorld.Get().SpawnActor<AActor>();
		auto* Box = NewObject<UBoxComponent>(Actor);
		Actor->SetRootComponent(Box);
		Actor->AddInstanceComponent(Box);
		Box->SetBoxExtent(Extent);
		Box->SetCollisionObjectType(ECC_WorldStatic);
		Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Box->SetCollisionResponseToAllChannels(ECR_Block);
		Box->RegisterComponent();
		Actor->SetActorLocation(Location);
		return Box;
	}

	static float Health(AProjectRTestCharacter* Target)
	{
		return Target->GetAbilitySystemComponent()->GetSetChecked<UProjectRAttributeSet>()->GetHealth();
	}
};
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRChargeDistanceTest, "ProjectR.Combat.ShieldCharge.Distance", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRChargeDistanceTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Normal"), TEXT("ShortAction"), TEXT("RangeModifier"), TEXT("SizeModifier"), TEXT("ZeroRange"), TEXT("MissingMovement")};
	Names.Append(Cases); Commands.Append(Cases);
}
bool FProjectRChargeDistanceTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRShieldChargeTests;
	FFixture F;
	if (Parameters == TEXT("RangeModifier")) { F.Modifier(EProjectRSkillStat::Range); }
	if (Parameters == TEXT("SizeModifier")) { F.Modifier(EProjectRSkillStat::SizeScale); }
	if (Parameters == TEXT("ShortAction")) { SetFloat(F.Charge, TEXT("CastDuration"), 0.03f); }
	const bool bMissingMovement = Parameters == TEXT("MissingMovement");
	const bool bZero = Parameters == TEXT("ZeroRange") || bMissingMovement;
	AProjectRTestCharacter* NoChargeTarget = bZero ? F.Spawn(FVector(60.f, 0.f, 0.f)) : nullptr;
	if (bZero) { F.Table->FindRow<FProjectRSkillRow>(TEXT("Knight_Q"), TEXT("Test"))->Range = 0.f; }
	UCharacterMovementComponent* SavedMovement = F.Character->GetCharacterMovement();
	if (bMissingMovement)
	{
		F.Table->FindRow<FProjectRSkillRow>(TEXT("Knight_Q"), TEXT("Test"))->Range = 400.f;
		SavedMovement->SetComponentTickEnabled(false);
		FindFProperty<FObjectPropertyBase>(F.Character->GetClass(), TEXT("CharacterMovement"))->SetObjectPropertyValue_InContainer(F.Character, nullptr);
	}
	F.Start();
	TestTrue(TEXT("Committed"), F.Charge->WasCommittedThisActivation());
	TestFalse(TEXT("Charge grants no armor"), F.ASC->HasMatchingGameplayTag(Status_SuperArmor));
	F.TestWorld.Advance(0.1f);
	if (!bZero)
	{
		TestTrue(TEXT("Still charging after short action"), F.Charge->IsActive());
		TestTrue(TEXT("Same speed under either modifier"), FMath::IsNearlyEqual(F.Character->GetActorLocation().X, 120.f, 3.f));
	}
	F.TestWorld.Advance(0.8f);
	const float Expected = bZero ? 0.f : Parameters == TEXT("RangeModifier") ? 800.f : 400.f;
	TestTrue(TEXT("Full row range independent of click and size"), FMath::IsNearlyEqual(F.Character->GetActorLocation().X, Expected, 3.f));
	TestFalse(TEXT("Ended"), F.Charge->IsActive());
	if (NoChargeTarget) { TestEqual(TEXT("No movement means no contact damage"), FFixture::Health(NoChargeTarget), 100.f); }
	TestEqual(TEXT("Ends once"), F.CanceledEnds.Num(), 1);
	if (F.CanceledEnds.Num()) { TestFalse(TEXT("Finished"), F.CanceledEnds[0]); }
	TestTrue(TEXT("Cooldown kept"), F.ASC->HasMatchingGameplayTag(Cooldown_Skill_Q));
	TestTrue(TEXT("Velocity zero"), F.Character->GetVelocity().IsNearlyZero());
	const FVector End = F.Character->GetActorLocation();
	F.TestWorld.Advance(0.3f);
	TestTrue(TEXT("No leftover movement"), End.Equals(F.Character->GetActorLocation(), 0.1f));
	if (bMissingMovement)
	{
		FindFProperty<FObjectPropertyBase>(F.Character->GetClass(), TEXT("CharacterMovement"))->SetObjectPropertyValue_InContainer(F.Character, SavedMovement);
	}
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRChargeContactTest, "ProjectR.Combat.ShieldCharge.Contact", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRChargeContactTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("FirstOfTwo"), TEXT("InitialContact"), TEXT("InitialNearestTwo"), TEXT("IgnoredActors"), TEXT("SuperArmor"), TEXT("Invincible"), TEXT("Dodging"), TEXT("LargeStep"), TEXT("SizeModifier"), TEXT("NormalRadius")};
	Names.Append(Cases); Commands.Append(Cases);
}
bool FProjectRChargeContactTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRShieldChargeTests;
	FFixture F;
	const bool bWide = Parameters == TEXT("SizeModifier");
	const bool bMiss = Parameters == TEXT("NormalRadius");
	if (bWide) { F.Modifier(EProjectRSkillStat::SizeScale); }
	const bool bInitial = Parameters == TEXT("InitialContact") || Parameters == TEXT("InitialNearestTwo");
	const float X = bInitial ? 60.f : 220.f;
	const FVector TargetStart(X, bWide || bMiss ? 140.f : 0.f, 0.f);
	auto* Target = F.Spawn(TargetStart);
	auto* Second = F.Spawn(FVector(Parameters == TEXT("InitialNearestTwo") ? 80.f : 360.f, 0.f, 0.f));
	if (bMiss) { Second->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision); }
	if (Parameters == TEXT("IgnoredActors"))
	{
		F.Spawn(FVector(-60.f, 0.f, 0.f));
		F.Spawn(FVector(60.f, 0.f, 0.f), 0);
		auto* Dead = F.Spawn(FVector(120.f, 0.f, 0.f));
		Dead->GetAbilitySystemComponent()->AddLooseGameplayTag(State_Dead);
	}
	const bool bArmor = Parameters == TEXT("SuperArmor");
	const bool bImmune = Parameters == TEXT("Invincible") || Parameters == TEXT("Dodging");
	if (bArmor) { Target->GetAbilitySystemComponent()->AddLooseGameplayTag(Status_SuperArmor); }
	if (bImmune) { Target->GetAbilitySystemComponent()->AddLooseGameplayTag(Parameters == TEXT("Dodging") ? FGameplayTag(State_Dodge) : FGameplayTag(Status_Invincible)); }
	F.Start();
	if (bInitial) { TestEqual(TEXT("Immediate contact damage"), FFixture::Health(Target), 85.f); }
	const float Step = Parameters == TEXT("LargeStep") ? 0.1f : 0.01f;
	F.TestWorld.Advance(0.8f, Step);
	TestEqual(TEXT("Only one damage application"), FFixture::Health(Target), bImmune || bMiss ? 100.f : 85.f);
	TestEqual(TEXT("Second target untouched"), FFixture::Health(Second), 100.f);
	if (bImmune || bArmor || bMiss) { TestTrue(TEXT("No knockback"), TargetStart.Equals(Target->GetActorLocation(), 0.1f)); }
	else { TestTrue(TEXT("Knockback reaches distance"), FMath::IsNearlyEqual(Target->GetActorLocation().X - X, 200.f, 8.f)); }
	TestFalse(TEXT("Action finishes"), F.Charge->IsActive());
	TestEqual(TEXT("One end"), F.CanceledEnds.Num(), 1);
	TestTrue(TEXT("Stops before target or travels full range on miss"), bMiss
		? FMath::IsNearlyEqual(F.Character->GetActorLocation().X, 400.f, 3.f)
		: F.Character->GetActorLocation().X < X);
	TestTrue(TEXT("Charge velocity cleared"), F.Character->GetVelocity().IsNearlyZero());
	F.TestWorld.Advance(0.4f);
	TestEqual(TEXT("No later damage"), FFixture::Health(Target), bImmune || bMiss ? 100.f : 85.f);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRChargeWallTest, "ProjectR.Combat.ShieldCharge.Wall", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRChargeWallTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Blocked"), TEXT("LargeStep"), TEXT("IgnoredResponse"), TEXT("Parallel"), TEXT("Floor"), TEXT("Step"), TEXT("TargetBeforeWall")};
	Names.Append(Cases); Commands.Append(Cases);
}
bool FProjectRChargeWallTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRShieldChargeTests;
	FFixture F;
	const bool bParallel = Parameters == TEXT("Parallel");
	const bool bStep = Parameters == TEXT("Step");
	const bool bFloor = Parameters == TEXT("Floor");
	const float HalfHeight = F.Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	if (bStep || bFloor)
	{
		F.Wall(FVector(200.f, 0.f, -HalfHeight - 12.f), FVector(1000.f, 1000.f, 10.f));
		F.Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	}
	auto* Box = F.Wall(bParallel ? FVector(200.f, F.Character->GetCapsuleComponent()->GetScaledCapsuleRadius() + 10.f, 0.f)
		: bStep ? FVector(200.f, 0.f, -HalfHeight + 10.f) : bFloor ? FVector(200.f, 500.f, 0.f) : FVector(200.f, 0.f, 0.f),
		bParallel ? FVector(300.f, 10.f, 200.f) : bStep ? FVector(10.f, 100.f, 10.f) : FVector(10.f, 150.f, 200.f));
	const bool bIgnored = Parameters == TEXT("IgnoredResponse");
	if (bIgnored) { F.Character->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Ignore); }
	const bool bBefore = Parameters == TEXT("TargetBeforeWall");
	auto* Target = F.Spawn(FVector(bBefore ? 120.f : 300.f, 0.f, 0.f));
	const bool bPass = bIgnored || bParallel || bStep || bFloor;
	if (bPass) { Target->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision); }
	F.Start();
	F.TestWorld.Advance(0.8f, Parameters == TEXT("LargeStep") ? 0.1f : 0.01f);
	TestEqual(TEXT("Only target before wall takes damage"), FFixture::Health(Target), bBefore ? 85.f : 100.f);
	TestTrue(TEXT("Wall stops capsule in front"), bPass ? FMath::IsNearlyEqual(F.Character->GetActorLocation().X, 400.f, 4.f)
		: F.Character->GetActorLocation().X <= 190.f - F.Character->GetCapsuleComponent()->GetScaledCapsuleRadius() + 1.f);
	TestFalse(TEXT("Ended"), F.Charge->IsActive());
	TestEqual(TEXT("One finish"), F.CanceledEnds.Num(), 1);
	if (F.CanceledEnds.Num()) { TestFalse(TEXT("Finished"), F.CanceledEnds[0]); }
	TestTrue(TEXT("Cooldown remains"), F.ASC->HasMatchingGameplayTag(Cooldown_Skill_Q));
	TestTrue(TEXT("No wall velocity"), F.Character->GetVelocity().IsNearlyZero());
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRChargeCancelTest, "ProjectR.Combat.ShieldCharge.CancelCleanup", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRChargeCancelTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Dodge"), TEXT("HitReact"), TEXT("Death"), TEXT("Remove"), TEXT("Cancel")};
	Names.Append(Cases); Commands.Append(Cases);
}
bool FProjectRChargeCancelTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRShieldChargeTests;
	FFixture F;
	auto* Target = F.Spawn(FVector(350.f, 0.f, 0.f));
	F.Start();
	F.TestWorld.Advance(0.05f);
	TestTrue(TEXT("Charging before interrupt"), F.Charge->IsActive());
	TestTrue(TEXT("Actually moving"), F.Character->GetActorLocation().X > 30.f);
	if (Parameters == TEXT("Dodge"))
	{
		auto* Dodge = F.ASC->FindAbilitySpecFromClass(UProjectRAbility_Dodge::StaticClass())->GetPrimaryInstance();
		SetFloat(Dodge, TEXT("DodgeDistance"), 30.f);
		TestEqual(TEXT("Dodge interrupts"), F.Send(Event_Input_Dodge), 1);
		// Cancel the replacement motion too, to isolate any remaining charge source.
		F.ASC->CancelAbilityHandle(F.ASC->FindAbilitySpecFromClass(UProjectRAbility_Dodge::StaticClass())->Handle);
	}
	else if (Parameters == TEXT("HitReact")) { F.Damage(1.f); }
	else if (Parameters == TEXT("Death")) { F.Damage(1000.f); }
	else if (Parameters == TEXT("Remove")) { F.ASC->ClearAbility(F.Handle); }
	else { F.ASC->CancelAbilityHandle(F.Handle); }
	TestFalse(TEXT("Charge canceled immediately"), F.Charge->IsActive());
	const FVector Stopped = F.Character->GetActorLocation();
	F.TestWorld.Advance(0.8f);
	TestTrue(TEXT("No leftover charge movement"), Stopped.Equals(F.Character->GetActorLocation(), 0.5f));
	TestTrue(TEXT("No velocity"), F.Character->GetVelocity().IsNearlyZero());
	TestFalse(TEXT("Charge root motion removed"), F.Character->GetCharacterMovement()->HasRootMotionSources());
	TestEqual(TEXT("No delayed damage"), FFixture::Health(Target), 100.f);
	TestEqual(TEXT("Ends once"), F.CanceledEnds.Num(), 1);
	// The engine ends a removed ability as not canceled.
	if (F.CanceledEnds.Num()) { TestEqual(TEXT("Canceled reason"), F.CanceledEnds[0], Parameters != TEXT("Remove")); }
	TestTrue(TEXT("Cooldown retained"), F.ASC->HasMatchingGameplayTag(Cooldown_Skill_Q));
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRKnockbackTest, "ProjectR.Combat.ShieldCharge.Knockback", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRKnockbackTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Distance"), TEXT("Replacement"), TEXT("ZeroDirection"), TEXT("VerticalDirection"), TEXT("ZeroDistance"), TEXT("NegativeDistance"), TEXT("ZeroDuration"), TEXT("NegativeDuration"), TEXT("Dead"), TEXT("SuperArmor"), TEXT("MissingMovement")};
	Names.Append(Cases); Commands.Append(Cases);
}
bool FProjectRKnockbackTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRShieldChargeTests;
	FFixture F;
	const bool bValid = Parameters == TEXT("Distance") || Parameters == TEXT("Replacement");
	if (Parameters == TEXT("Dead")) { F.ASC->AddLooseGameplayTag(State_Dead); }
	if (Parameters == TEXT("SuperArmor")) { F.ASC->AddLooseGameplayTag(Status_SuperArmor); }
	UCharacterMovementComponent* SavedMovement = F.Character->GetCharacterMovement();
	if (Parameters == TEXT("MissingMovement"))
	{
		FindFProperty<FObjectPropertyBase>(F.Character->GetClass(), TEXT("CharacterMovement"))->SetObjectPropertyValue_InContainer(F.Character, nullptr);
	}
	const FVector Direction = Parameters == TEXT("ZeroDirection") ? FVector::ZeroVector
		: Parameters == TEXT("VerticalDirection") ? FVector::UpVector : FVector(2.f, 0.f, 5.f);
	const float Distance = Parameters == TEXT("ZeroDistance") ? 0.f : Parameters == TEXT("NegativeDistance") ? -1.f : 200.f;
	const float Duration = Parameters == TEXT("ZeroDuration") ? 0.f : Parameters == TEXT("NegativeDuration") ? -1.f : 0.2f;
	TestEqual(TEXT("Accepted only valid knockback"), F.Character->ReceiveKnockback(Direction, Distance, Duration), bValid);
	if (Parameters == TEXT("MissingMovement"))
	{
		FindFProperty<FObjectPropertyBase>(F.Character->GetClass(), TEXT("CharacterMovement"))->SetObjectPropertyValue_InContainer(F.Character, SavedMovement);
	}
	if (Parameters == TEXT("Replacement"))
	{
		F.TestWorld.Advance(0.05f);
		const FVector Before = F.Character->GetActorLocation();
		TestTrue(TEXT("Replacement starts"), F.Character->ReceiveKnockback(FVector::RightVector, 100.f, 0.2f));
		F.TestWorld.Advance(0.3f);
		TestTrue(TEXT("Old direction stopped"), FMath::IsNearlyEqual(F.Character->GetActorLocation().X, Before.X, 2.f));
		TestTrue(TEXT("Replacement covers new distance"), FMath::IsNearlyEqual(F.Character->GetActorLocation().Y - Before.Y, 100.f, 8.f));
	}
	else
	{
		F.TestWorld.Advance(0.35f);
		TestTrue(TEXT("Distance reached or rejection stationary"), FMath::IsNearlyEqual(F.Character->GetActorLocation().X, bValid ? 200.f : 0.f, 8.f));
		TestTrue(TEXT("Only horizontal motion"), FMath::IsNearlyZero(F.Character->GetActorLocation().Z, 0.1f));
	}
	TestTrue(TEXT("Finish velocity zero"), F.Character->GetVelocity().IsNearlyZero());
	const FVector End = F.Character->GetActorLocation();
	F.TestWorld.Advance(0.2f);
	TestTrue(TEXT("No residual motion"), End.Equals(F.Character->GetActorLocation(), 0.1f));
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRChargeActionTest, "ProjectR.Combat.ShieldCharge.ActionPhase", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRChargeActionTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("HitSection"), TEXT("MissingHitSection"), TEXT("ActionFinishedBeforeContact"), TEXT("HitWindowsDoNotDamage")};
	Names.Append(Cases); Commands.Append(Cases);
}
bool FProjectRChargeActionTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRShieldChargeTests;
	FFixture F;
	const bool bMontage = Parameters == TEXT("HitSection") || Parameters == TEXT("MissingHitSection");
	UAnimMontage* Montage = nullptr;
	UAnimInstance* Anim = nullptr;
	if (bMontage)
	{
		auto* Mesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/KayKit/Adventurers/SK_Knight.SK_Knight"));
		auto* Original = LoadObject<UAnimMontage>(nullptr, TEXT("/Game/ProjectR/Characters/Player/AM_BasicAttack.AM_BasicAttack"));
		if (!TestNotNull(TEXT("Knight mesh"), Mesh) || !TestNotNull(TEXT("Existing montage"), Original)) { return false; }
		Montage = DuplicateObject<UAnimMontage>(Original, F.Charge);
		Montage->CompositeSections.Reset();
		Montage->AddAnimCompositeSection(TEXT("Charge"), 0.f);
		if (Parameters == TEXT("HitSection")) { Montage->AddAnimCompositeSection(TEXT("Bash"), Montage->GetPlayLength() * 0.5f); }
		F.Character->GetMesh()->SetSkeletalMesh(Mesh);
		F.Character->GetMesh()->SetAnimInstanceClass(UProjectRAnimInstance::StaticClass());
		Anim = F.Character->GetMesh()->GetAnimInstance();
		if (!TestNotNull(TEXT("Animation instance"), Anim)) { return false; }
		FindFProperty<FObjectPropertyBase>(F.Charge->GetClass(), TEXT("Montage"))->SetObjectPropertyValue_InContainer(F.Charge, Montage);
	}
	if (Parameters == TEXT("ActionFinishedBeforeContact")) { SetFloat(F.Charge, TEXT("CastDuration"), 0.02f); }
	auto* Target = F.Spawn(FVector(220.f, 0.f, 0.f));
	F.Start();
	if (bMontage)
	{
		TestTrue(TEXT("Montage playing"), Anim->Montage_IsPlaying(Montage));
		Anim->Montage_SetNextSection(TEXT("Charge"), TEXT("Charge"), Montage);
	}
	if (Parameters == TEXT("HitWindowsDoNotDamage"))
	{
		// Inject only phase identity, as the existing skill fixtures do for notify tests.
		Montage = NewObject<UAnimMontage>(F.Charge);
		FindFProperty<FObjectPropertyBase>(F.Charge->GetClass(), TEXT("ActionPhaseMontage"))->SetObjectPropertyValue_InContainer(F.Charge, Montage);
		auto* Notify = NewObject<UProjectRAnimNotifyState_HitWindow>(F.Charge);
		Notify->NotifyBegin(F.Character->GetMesh(), Montage, 0.1f, FAnimNotifyEventReference());
		TestEqual(TEXT("Montage window deals no damage"), FFixture::Health(Target), 100.f);
		Notify->NotifyEnd(F.Character->GetMesh(), Montage, FAnimNotifyEventReference());
	}
	// Contact must happen through movement, independently of montage advancement in this mapless world.
	for (int32 Index = 0; Index < 20 && FFixture::Health(Target) == 100.f; ++Index) { F.TestWorld.Advance(0.01f); }
	TestEqual(TEXT("Contact damage"), FFixture::Health(Target), 85.f);
	TestTrue(TEXT("Charge movement stopped before hit phase"), F.Character->GetVelocity().IsNearlyZero());
	if (Parameters == TEXT("MissingHitSection") || Parameters == TEXT("ActionFinishedBeforeContact"))
	{
		TestFalse(TEXT("Ends immediately without a remaining action"), F.Charge->IsActive());
	}
	else
	{
		TestTrue(TEXT("Waits for action after contact"), F.Charge->IsActive());
		if (bMontage)
		{
			TestEqual(TEXT("Jumped to Bash"), Anim->Montage_GetCurrentSection(Montage), FName(TEXT("Bash")));
			// Exercise the shared completion callback without relying on mapless animation ticking.
			F.Charge->ProcessEvent(F.Charge->FindFunctionChecked(TEXT("HandleActionPhaseFinished")), nullptr);
		}
		else { F.TestWorld.Advance(0.6f); }
		TestFalse(TEXT("Action completion ends ability"), F.Charge->IsActive());
	}
	F.TestWorld.Advance(0.5f);
	TestEqual(TEXT("Contact only once"), FFixture::Health(Target), 85.f);
	TestEqual(TEXT("Ended once"), F.CanceledEnds.Num(), 1);
	if (F.CanceledEnds.Num()) { TestFalse(TEXT("Finished"), F.CanceledEnds[0]); }
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRChargeEffectsTest, "ProjectR.Combat.ShieldCharge.OnHitEffects", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRChargeEffectsTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Applied"), TEXT("Invincible"), TEXT("LethalOnHit"), TEXT("CancelFromDamage"), TEXT("CancelFromEffect")};
	Names.Append(Cases); Commands.Append(Cases);
}
bool FProjectRChargeEffectsTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRShieldChargeTests;
	FFixture F;
	auto* Target = F.Spawn(FVector(60.f, 0.f, 0.f));
	auto* Component = NewObject<UProjectRSkillModifierComponent>(F.Character);
	F.Character->AddInstanceComponent(Component);
	Component->RegisterComponent();
	FProjectRSkillModifier Modifier;
	const bool bLethal = Parameters == TEXT("LethalOnHit");
	Modifier.OnHitEffects.Add({bLethal ? UProjectRGameplayEffect_Damage::StaticClass() : UProjectRGameplayEffect_TestSkillOnHitHealth::StaticClass(), bLethal ? 200.f : -7.f});
	Component->AddModifier(Modifier);
	auto* TargetASC = Target->GetAbilitySystemComponent();
	const bool bImmune = Parameters == TEXT("Invincible");
	if (bImmune) { TargetASC->AddLooseGameplayTag(Status_Invincible); }
	const bool bCancelDamage = Parameters == TEXT("CancelFromDamage");
	const bool bCancelEffect = Parameters == TEXT("CancelFromEffect");
	const auto Delegate = TargetASC->GetGameplayAttributeValueChangeDelegate(UProjectRAttributeSet::GetHealthAttribute()).AddLambda(
		[&](const FOnAttributeChangeData& Change)
		{
			if ((bCancelDamage && Change.NewValue <= 85.f) || (bCancelEffect && Change.NewValue <= 78.f)) { F.ASC->CancelAbilityHandle(F.Handle); }
		});
	F.Start();
	TargetASC->GetGameplayAttributeValueChangeDelegate(UProjectRAttributeSet::GetHealthAttribute()).Remove(Delegate);
	TestEqual(TEXT("Effects only after successful damage while active"), FFixture::Health(Target), bImmune ? 100.f : bLethal ? 0.f : bCancelDamage ? 85.f : 78.f);
	F.TestWorld.Advance(0.8f);
	TestTrue(TEXT("Knockback only for living targets while still active"), FMath::IsNearlyEqual(Target->GetActorLocation().X, bImmune || bLethal || bCancelDamage || bCancelEffect ? 60.f : 260.f, 8.f));
	TestEqual(TEXT("Single end under reentrant cancellation"), F.CanceledEnds.Num(), 1);
	return true;
}
#endif
