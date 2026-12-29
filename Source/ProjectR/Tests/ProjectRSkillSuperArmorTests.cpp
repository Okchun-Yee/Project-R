#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AIController.h"
#include "AbilitySystem/Abilities/ProjectRAbility_BasicAttack.h"
#include "AbilitySystem/Abilities/ProjectRAbility_HitReact.h"
#include "AbilitySystem/Abilities/ProjectRAbility_SkillCone.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_FightingSpirit.h"
#include "AbilitySystem/ProjectRAbilitySet.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "Animation/AnimMontage.h"
#include "Animation/ProjectRAnimNotifyState_HitWindow.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestCharacter.h"
#include "Tests/Support/ProjectRTestWorld.h"
#include "UObject/UnrealType.h"

namespace ProjectRSkillSuperArmorTests
{
using namespace ProjectRGameplayTags;

struct FFixture
{
	FProjectRTestWorld World{true};
	AProjectRTestCharacter* Caster;
	UProjectRAbilitySystemComponent* ASC;
	UProjectRAbility_SkillCone* Skill;

	FFixture()
	{
		Caster = Spawn(FVector::ZeroVector, 0);
		ASC = CastChecked<UProjectRAbilitySystemComponent>(Caster->GetAbilitySystemComponent());
		auto* Set = NewObject<UProjectRAbilitySet>(Caster);
		Set->Abilities = {
			{UProjectRAbility_SkillCone::StaticClass(), Event_Input_Skill_R},
			{UProjectRAbility_BasicAttack::StaticClass(), Event_Input_BasicAttack},
			{UProjectRAbility_HitReact::StaticClass(), Event_Hit_React}};
		Set->GiveToAbilitySystem(*ASC);
		auto* Spec = ASC->FindAbilitySpecFromClass(UProjectRAbility_SkillCone::StaticClass());
		Skill = CastChecked<UProjectRAbility_SkillCone>(Spec->GetPrimaryInstance());
		auto* Table = NewObject<UDataTable>(Skill);
		Table->RowStruct = FProjectRSkillRow::StaticStruct();
		FProjectRSkillRow Values;
		Values.Range = 300.f;
		Values.Angle = 120.f;
		Values.Damage = 20.f;
		Table->AddRow(TEXT("Test"), Values);
		auto* Row = FindFProperty<FStructProperty>(Skill->GetClass(), TEXT("SkillRow"))->ContainerPtrToValuePtr<FDataTableRowHandle>(Skill);
		Row->DataTable = Table;
		Row->RowName = TEXT("Test");
		World.Advance(0.01f);
	}

	~FFixture() { ASC->CancelAllAbilities(); }

	AProjectRTestCharacter* Spawn(FVector Location, uint8 Team = 1)
	{
		const FTransform Transform(Location);
		auto* Character = World.Get().SpawnActorDeferred<AProjectRTestCharacter>(
			AProjectRTestCharacter::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		Character->AutoPossessAI = EAutoPossessAI::Disabled;
		FindFProperty<FObjectPropertyBase>(Character->GetClass(), TEXT("StartupAbilitySet"))->SetObjectPropertyValue_InContainer(
			Character, NewObject<UProjectRAbilitySet>(Character));
		Character->FinishSpawning(Transform);
		Character->SetTestTeamId(FGenericTeamId(Team));
		World.Get().SpawnActor<AAIController>()->Possess(Character);
		if (!Character->HasActorBegunPlay()) { Character->DispatchBeginPlay(); }
		// Isolate knockback from gravity and pawn depenetration in the mapless world.
		Character->GetCharacterMovement()->GravityScale = 0.f;
		Character->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
		Character->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
		return Character;
	}

	void Send(FGameplayTag Tag)
	{
		FGameplayEventData Payload;
		Payload.EventTag = Tag;
		ASC->HandleGameplayEvent(Tag, &Payload);
	}

	bool CastSkill()
	{
		Send(Event_Input_Skill_R);
		Send(Event_Input_Confirm);
		return Skill->IsActive() && ASC->HasMatchingGameplayTag(State_Casting);
	}

	void HitWindow()
	{
		// Bind a montage identity to the fallback phase so the real notify reaches the cone.
		auto* Montage = NewObject<UAnimMontage>(Skill);
		FindFProperty<FObjectPropertyBase>(Skill->GetClass(), TEXT("ActionPhaseMontage"))->SetObjectPropertyValue_InContainer(Skill, Montage);
		auto* Notify = NewObject<UProjectRAnimNotifyState_HitWindow>(Skill);
		Notify->NotifyBegin(Caster->GetMesh(), Montage, 0.1f, FAnimNotifyEventReference());
	}

	void EnableArmor()
	{
		FindFProperty<FBoolProperty>(Skill->GetClass(), TEXT("bSuperArmorWhileCasting"))->SetPropertyValue_InContainer(Skill, true);
	}

	void ApplyPassive()
	{
		ASC->ApplyGameplayEffectToSelf(GetDefault<UProjectRGameplayEffect_FightingSpirit>(), 1.f, ASC->MakeEffectContext());
	}

	void Damage(float Amount)
	{
		FGameplayEffectSpec Spec(GetDefault<UProjectRGameplayEffect_Damage>(), ASC->MakeEffectContext(), 1.f);
		Spec.SetSetByCallerMagnitude(SetByCaller_Damage, Amount);
		ASC->ApplyGameplayEffectSpecToSelf(Spec);
	}

	void SetHealth(float Value) { ASC->SetNumericAttributeBase(UProjectRAttributeSet::GetHealthAttribute(), Value); }
	bool Armored() const { return ASC->HasMatchingGameplayTag(Status_SuperArmor); }
	static float Health(AProjectRTestCharacter* Character)
	{
		return Character->GetAbilitySystemComponent()->GetSetChecked<UProjectRAttributeSet>()->GetHealth();
	}
};
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRCastArmorLifetimeTest, "ProjectR.Combat.SkillSuperArmor.Lifetime", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRCastArmorLifetimeTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Finish"), TEXT("Cancel"), TEXT("Death")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRCastArmorLifetimeTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillSuperArmorTests;
	FFixture F;
	F.EnableArmor();
	F.Send(Event_Input_Skill_R);
	TestTrue(TEXT("Aiming"), F.ASC->HasMatchingGameplayTag(State_Aiming));
	TestFalse(TEXT("No armor while aiming"), F.Armored());
	F.Send(Event_Input_Confirm);
	TestTrue(TEXT("Casting"), F.ASC->HasMatchingGameplayTag(State_Casting));
	TestTrue(TEXT("Confirmed cast protected"), F.Armored());
	if (Parameters == TEXT("Death"))
	{
		F.Damage(100.f);
		TestTrue(TEXT("Lethal damage kills caster"), F.Caster->IsDead());
	}
	else if (Parameters == TEXT("Cancel")) { F.ASC->CancelAllAbilities(); }
	else { F.World.Advance(0.6f); }
	TestFalse(TEXT("Cast ended"), F.Skill->IsActive());
	TestFalse(TEXT("Armor cleared"), F.Armored());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRFightingSpiritTest, "ProjectR.Combat.SkillSuperArmor.FightingSpirit", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRFightingSpiritTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillSuperArmorTests;
	FFixture F;
	F.SetHealth(25.f);
	TestTrue(TEXT("Low health cast starts"), F.CastSkill());
	TestFalse(TEXT("Low health alone grants no armor"), F.Armored());
	F.ASC->CancelAllAbilities();

	F.ApplyPassive();
	TestEqual(TEXT("Passive threshold"), F.ASC->GetSetChecked<UProjectRAttributeSet>()->GetCastSuperArmorHealthRatio(), 0.5f);
	F.Send(Event_Input_BasicAttack);
	TestTrue(TEXT("Basic attack swings"), F.ASC->HasMatchingGameplayTag(Phase_BasicAttack_Swing));
	TestFalse(TEXT("Passive excludes basic attacks"), F.Armored());
	F.ASC->CancelAllAbilities();

	// A non-100 maximum distinguishes a ratio from a fixed health cutoff.
	F.ASC->SetNumericAttributeBase(UProjectRAttributeSet::GetMaxHealthAttribute(), 200.f);
	F.SetHealth(102.f);
	TestTrue(TEXT("Cast starts at 51 percent"), F.CastSkill());
	TestFalse(TEXT("Above threshold"), F.Armored());
	F.SetHealth(100.f);
	TestFalse(TEXT("Dropping to half does not protect the current cast"), F.Armored());
	F.World.Advance(0.6f);
	TestFalse(TEXT("First cast finished"), F.Skill->IsActive());
	F.Send(Event_Input_Skill_R);
	TestFalse(TEXT("Passive excludes aiming"), F.Armored());
	F.Send(Event_Input_Confirm);
	TestTrue(TEXT("Next cast protected at exactly half"), F.Armored());
	F.SetHealth(160.f);
	TestTrue(TEXT("Healing does not remove armor"), F.Armored());
	F.World.Advance(0.6f);
	TestFalse(TEXT("Protection ends with cast"), F.Armored());
	F.SetHealth(25.f);
	TestTrue(TEXT("Cast starts below half"), F.CastSkill());
	TestTrue(TEXT("Below half protected"), F.Armored());
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRCastArmorHitTest, "ProjectR.Combat.SkillSuperArmor.HitReact", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRCastArmorHitTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Default"), TEXT("Armored")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRCastArmorHitTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillSuperArmorTests;
	FFixture F;
	const bool bProtected = Parameters == TEXT("Armored");
	if (bProtected) { F.EnableArmor(); }
	TestEqual(TEXT("Full health"), F.Health(F.Caster), 100.f);
	TestTrue(TEXT("Cast starts"), F.CastSkill());
	TestEqual(TEXT("Only opted-in cast has armor"), F.Armored(), bProtected);
	F.Damage(10.f);
	TestEqual(TEXT("Damage still applies"), F.Health(F.Caster), 90.f);
	TestEqual(TEXT("Only protected cast continues"), F.Skill->IsActive(), bProtected);
	TestEqual(TEXT("Only unprotected caster stunned"), F.ASC->HasMatchingGameplayTag(Status_HitStun), !bProtected);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRCastArmorClampTest, "ProjectR.Combat.SkillSuperArmor.Clamp", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRCastArmorClampTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillSuperArmorTests;
	FFixture F;
	const auto* Attributes = F.ASC->GetSetChecked<UProjectRAttributeSet>();
	const FGameplayAttribute Ratio = UProjectRAttributeSet::GetCastSuperArmorHealthRatioAttribute();
	TestEqual(TEXT("Disabled by default"), Attributes->GetCastSuperArmorHealthRatio(), 0.f);
	F.ASC->SetNumericAttributeBase(Ratio, 1.5f);
	TestEqual(TEXT("Upper bound"), Attributes->GetCastSuperArmorHealthRatio(), 1.f);
	F.ASC->SetNumericAttributeBase(Ratio, -0.5f);
	TestEqual(TEXT("Lower bound"), Attributes->GetCastSuperArmorHealthRatio(), 0.f);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRSkillKnockbackTest, "ProjectR.Combat.SkillKnockback", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRSkillKnockbackTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("ZeroDistance"), TEXT("Radial"), TEXT("Overlap"), TEXT("DeadAndArmored")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRSkillKnockbackTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillSuperArmorTests;
	FFixture F;
	const bool bZero = Parameters == TEXT("ZeroDistance");
	const bool bOverlap = Parameters == TEXT("Overlap");
	const bool bImmune = Parameters == TEXT("DeadAndArmored");
	constexpr float Distance = 100.f;
	if (!bZero)
	{
		FindFProperty<FFloatProperty>(F.Skill->GetClass(), TEXT("KnockbackDistance"))->SetPropertyValue_InContainer(F.Skill, Distance);
	}

	const FVector Left(160.f, -120.f, 0.f);
	const FVector Right(160.f, 120.f, 0.f);
	if (bOverlap) { F.Caster->SetActorRotation(FRotator(0.f, 90.f, 0.f)); }
	auto* First = F.Spawn(bOverlap ? FVector::ZeroVector : Left);
	auto* Second = bOverlap ? nullptr : F.Spawn(Right);
	if (bImmune)
	{
		First->GetAbilitySystemComponent()->AddLooseGameplayTag(Status_SuperArmor);
		Second->GetAbilitySystemComponent()->SetNumericAttributeBase(UProjectRAttributeSet::GetHealthAttribute(), 10.f);
	}
	if (!TestTrue(TEXT("Cone cast starts"), F.CastSkill())) { return false; }
	F.HitWindow();
	TestEqual(TEXT("First target takes damage even with armor"), F.Health(First), 80.f);
	if (Second)
	{
		TestEqual(TEXT("Second target takes damage"), F.Health(Second), bImmune ? 0.f : 80.f);
		if (bImmune) { TestTrue(TEXT("Second target killed by cone"), Second->IsDead()); }
	}
	F.World.Advance(0.35f);
	if (bOverlap)
	{
		TestTrue(TEXT("Overlap pushed forward"), First->GetActorLocation().Equals(F.Caster->GetActorForwardVector() * Distance, 5.f));
	}
	else
	{
		const float Push = bZero || bImmune ? 0.f : Distance;
		TestTrue(TEXT("Left target displacement"), First->GetActorLocation().Equals(Left + Left.GetSafeNormal2D() * Push, 5.f));
		TestTrue(TEXT("Right target displacement"), Second->GetActorLocation().Equals(Right + Right.GetSafeNormal2D() * Push, 5.f));
	}
	return true;
}
#endif
