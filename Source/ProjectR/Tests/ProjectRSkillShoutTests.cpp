#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AIController.h"
#include "AbilitySystem/Abilities/ProjectRAbility_BasicAttack.h"
#include "AbilitySystem/Abilities/ProjectRAbility_HitReact.h"
#include "AbilitySystem/Abilities/ProjectRAbility_SkillShout.h"
#include "AbilitySystem/Abilities/ProjectRAbility_SkillCone.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_BattleShout.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Weaken.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_ShieldRaise.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "AbilitySystem/ProjectRAbilitySet.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "Animation/ProjectRAnimNotifyState_HitWindow.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "Combat/ProjectRHitFeedback.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestCharacter.h"
#include "Tests/Support/ProjectRTestWorld.h"
#include "UObject/UnrealType.h"

namespace ProjectRSkillShoutTests
{
using namespace ProjectRGameplayTags;
using FAttributes = UProjectRAttributeSet;

// A pointer to the inherited getter reads the actual cast without a test-only production API.
struct FSkillAccess : UProjectRAbility_Skill
{
	static const FProjectRSkillRow* Snapshot(const UProjectRAbility_Skill* Skill)
	{
		const auto Getter = &FSkillAccess::GetActiveValues;
		return (Skill->*Getter)();
	}
};

template<typename T>
T* Ability(AProjectRTestCharacter* Character)
{
	auto* Spec = Character->GetAbilitySystemComponent()->FindAbilitySpecFromClass(T::StaticClass());
	return CastChecked<T>(Spec->GetPrimaryInstance());
}

template<typename T>
void SetRow(UProjectRGameplayAbility* AbilityInstance, FName Property, const T& Values)
{
	auto* Table = NewObject<UDataTable>(AbilityInstance);
	Table->RowStruct = T::StaticStruct();
	Table->AddRow(TEXT("Test"), Values);
	auto* Row = FindFProperty<FStructProperty>(AbilityInstance->GetClass(), Property)->ContainerPtrToValuePtr<FDataTableRowHandle>(AbilityInstance);
	Row->DataTable = Table;
	Row->RowName = TEXT("Test");
}

void Send(AProjectRTestCharacter* Character, FGameplayTag Tag)
{
	FGameplayEventData Payload;
	Payload.EventTag = Tag;
	Character->GetAbilitySystemComponent()->HandleGameplayEvent(Tag, &Payload);
}

void Notify(AProjectRTestCharacter* Character, UProjectRGameplayAbility* Instance)
{
	// Give the fallback phase a montage identity so the production notify routes the event.
	auto* Montage = NewObject<UAnimMontage>(Instance);
	FindFProperty<FObjectPropertyBase>(Instance->GetClass(), TEXT("ActionPhaseMontage"))->SetObjectPropertyValue_InContainer(Instance, Montage);
	auto* Window = NewObject<UProjectRAnimNotifyState_HitWindow>(Instance);
	Window->NotifyBegin(Character->GetMesh(), Montage, 0.1f, FAnimNotifyEventReference());
}

float Health(AProjectRTestCharacter* Character)
{
	return Character->GetAbilitySystemComponent()->GetSetChecked<FAttributes>()->GetHealth();
}

float DamageRate(AProjectRTestCharacter* Character)
{
	return FAttributes::ReadBaseDamageRate(Character->GetAbilitySystemComponent());
}

void Kill(AProjectRTestCharacter* Character)
{
	auto* ASC = Character->GetAbilitySystemComponent();
	FGameplayEffectSpec Damage(GetDefault<UProjectRGameplayEffect_Damage>(), ASC->MakeEffectContext(), 1.f);
	Damage.SetSetByCallerMagnitude(SetByCaller_Damage, 100.f);
	ASC->ApplyGameplayEffectSpecToSelf(Damage);
}

struct FFixture
{
	FProjectRTestWorld World{true};
	AProjectRTestCharacter* Caster;
	UAbilitySystemComponent* ASC;
	UProjectRAbility_SkillShout* Shout;

	FFixture()
	{
		Caster = Spawn(FVector::ZeroVector, 0);
		ASC = Caster->GetAbilitySystemComponent();
		Shout = Ability<UProjectRAbility_SkillShout>(Caster);
		FProjectRSkillRow Values;
		Values.Range = 150.f;
		Values.SizeScale = 2.f;
		SetRow(Shout, TEXT("SkillRow"), Values);
		World.Advance(0.01f);
	}

	~FFixture() { ASC->CancelAllAbilities(); }

	AProjectRTestCharacter* Spawn(FVector Location, uint8 Team = 1)
	{
		const FTransform Transform(Location);
		auto* Character = World.Get().SpawnActorDeferred<AProjectRTestCharacter>(
			AProjectRTestCharacter::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		Character->AutoPossessAI = EAutoPossessAI::Disabled;
		auto* Set = NewObject<UProjectRAbilitySet>(Character);
		Set->Abilities = {
			{UProjectRAbility_HitReact::StaticClass(), Event_Hit_React},
			{UProjectRAbility_BasicAttack::StaticClass(), Event_Input_BasicAttack},
			{UProjectRAbility_SkillShout::StaticClass(), Event_Input_Skill_E},
			{UProjectRAbility_SkillCone::StaticClass(), Event_Input_Skill_R}};
		FindFProperty<FObjectPropertyBase>(Character->GetClass(), TEXT("StartupAbilitySet"))->SetObjectPropertyValue_InContainer(
			Character, Set);
		Character->FinishSpawning(Transform);
		Character->SetTestTeamId(FGenericTeamId(Team));
		World.Get().SpawnActor<AAIController>()->Possess(Character);
		if (!Character->HasActorBegunPlay()) { Character->DispatchBeginPlay(); }
		// Keep the test positions stable without a floor.
		Character->GetCharacterMovement()->GravityScale = 0.f;
		Character->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
		Character->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
		SetRow(Ability<UProjectRAbility_BasicAttack>(Character), TEXT("HitFeedback"), FProjectRHitFeedbackRow());
		return Character;
	}

	void Tune(FName Name, float Value)
	{
		FindFProperty<FFloatProperty>(Shout->GetClass(), Name)->SetPropertyValue_InContainer(Shout, Value);
	}

	void ApplyShout()
	{
		Send(Caster, Event_Input_Skill_E);
		Notify(Caster, Shout);
		ASC->CancelAllAbilities();
	}

	float Speed() const { return FAttributes::ReadAttackSpeedRate(ASC); }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRShoutAttributesTest, "ProjectR.Combat.SkillShout.Attributes", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRShoutAttributesTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillShoutTests;
	FFixture F;
	TestEqual(TEXT("Default damage"), DamageRate(F.Caster), 1.f);
	TestEqual(TEXT("Default speed"), F.Speed(), 1.f);
	auto* Empty = NewObject<UAbilitySystemComponent>(F.Caster);
	TestEqual(TEXT("No set damage"), FAttributes::ReadBaseDamageRate(Empty), 1.f);
	TestEqual(TEXT("No set speed"), FAttributes::ReadAttackSpeedRate(Empty), 1.f);
	TestEqual(TEXT("No ASC damage"), FAttributes::ReadBaseDamageRate(nullptr), 1.f);
	TestEqual(TEXT("No ASC speed"), FAttributes::ReadAttackSpeedRate(nullptr), 1.f);
	F.ASC->SetNumericAttributeBase(FAttributes::GetBaseDamageRateAttribute(), -1.f);
	F.ASC->SetNumericAttributeBase(FAttributes::GetAttackSpeedRateAttribute(), -1.f);
	TestEqual(TEXT("Damage floor"), DamageRate(F.Caster), 0.f);
	TestEqual(TEXT("Speed floor"), F.Speed(), 0.01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRShoutDamageOrderAndSnapshotTest, "ProjectR.Combat.SkillShout.DamageOrderAndSnapshot", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRShoutDamageOrderAndSnapshotTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillShoutTests;
	FFixture F;
	auto* Cone = Ability<UProjectRAbility_SkillCone>(F.Caster);
	FProjectRSkillRow Row;
	Row.Damage = 35.f;
	Row.Cooldown = 3.f;
	Row.Range = 240.f;
	Row.Angle = 110.f;
	Row.SizeScale = 1.5f;
	SetRow(Cone, TEXT("SkillRow"), Row);
	F.ApplyShout();
	Send(F.Caster, Event_Input_Skill_R);
	Send(F.Caster, Event_Input_Confirm);
	const auto* Unmodified = FSkillAccess::Snapshot(Cone);
	if (!TestNotNull(TEXT("Cast without modifier component"), Unmodified)) { return false; }
	TestEqual(TEXT("Base bonus alone"), Unmodified->Damage, 35.f * 1.15f);
	F.ASC->CancelAllAbilities();

	auto* Mods = NewObject<UProjectRSkillModifierComponent>(F.Caster);
	Mods->RegisterComponent();
	FProjectRSkillModifier Modifier;
	Modifier.TargetSkillID = TEXT("Test");
	auto& Change = Modifier.Changes.AddDefaulted_GetRef();
	Change.Add = 10.f;
	Change.Ratio = 0.2f;
	Mods->AddModifier(Modifier);
	Change.Add = 0.f;
	Mods->AddModifier(Modifier);

	F.Tune(TEXT("EffectDuration"), 0.2f);
	F.ApplyShout();
	for (int32 CastIndex = 0; CastIndex < 2; ++CastIndex)
	{
		Send(F.Caster, Event_Input_Skill_R);
		Send(F.Caster, Event_Input_Confirm);
		if (!TestTrue(TEXT("Cone confirmed"), Cone->IsActive() && Cone->WasCommittedThisActivation())) { return false; }
		const float Rate = CastIndex == 0 ? 1.15f : 1.f;
		const float Expected = (35.f * Rate + 10.f) * 1.4f;
		const auto* Values = FSkillAccess::Snapshot(Cone);
		if (!TestNotNull(TEXT("Cast snapshot"), Values)) { return false; }
		TestEqual(TEXT("Rate precedes flat and ratio bonuses"), Values->Damage, Expected, 0.001f);
		TestEqual(TEXT("Cooldown"), Values->Cooldown, Row.Cooldown);
		TestEqual(TEXT("Range"), Values->Range, Row.Range);
		TestEqual(TEXT("Angle"), Values->Angle, Row.Angle);
		TestEqual(TEXT("Size"), Values->SizeScale, Row.SizeScale);
		F.World.Advance(0.3f);
		TestEqual(TEXT("Shout expired"), DamageRate(F.Caster), 1.f);
		Values = FSkillAccess::Snapshot(Cone);
		if (!TestNotNull(TEXT("Still casting"), Values)) { return false; }
		TestEqual(TEXT("Confirmed damage retained"), Values->Damage, Expected, 0.001f);
		F.ASC->CancelAllAbilities();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRShoutBasicAttackTest, "ProjectR.Combat.SkillShout.BasicAttack", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRShoutBasicAttackTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillShoutTests;
	FFixture F;
	auto* Target = F.Spawn(FVector(120, 0, 0));
	auto* Attack = Ability<UProjectRAbility_BasicAttack>(F.Caster);
	Send(F.Caster, Event_Input_BasicAttack);
	Notify(F.Caster, Attack);
	TestEqual(TEXT("Normal hit"), Health(Target), 90.f);
	F.World.Advance(0.46f);
	TestTrue(TEXT("Normal swing lasts half a second"), Attack->IsActive());
	F.World.Advance(0.1f);
	TestFalse(TEXT("Normal swing ended"), Attack->IsActive());

	F.Tune(TEXT("EffectDuration"), 0.7f);
	F.ApplyShout();
	Send(F.Caster, Event_Input_BasicAttack);
	Notify(F.Caster, Attack);
	TestEqual(TEXT("Buffed hit"), Health(Target), 78.5f);
	F.World.Advance(0.4f);
	TestTrue(TEXT("Fast swing still in progress"), Attack->IsActive());
	F.World.Advance(0.06f);
	TestFalse(TEXT("Fast swing ends before normal swing"), Attack->IsActive());

	Send(F.Caster, Event_Input_BasicAttack);
	F.World.Advance(0.3f);
	TestEqual(TEXT("Speed expired mid-swing"), F.Speed(), 1.f);
	Notify(F.Caster, Attack);
	TestEqual(TEXT("Contact uses current damage"), Health(Target), 68.5f);
	F.World.Advance(0.16f);
	TestFalse(TEXT("Running swing kept fast timing"), Attack->IsActive());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRShoutNotifyAndTargetsTest, "ProjectR.Combat.SkillShout.NotifyAndTargets", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRShoutNotifyAndTargetsTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillShoutTests;
	FFixture F;
	auto* Enemy = F.Spawn(FVector(-260, 0, 0));
	auto* Outside = F.Spawn(FVector(500, 0, 0));
	auto* Ally = F.Spawn(FVector(0, 120, 0), 0);
	auto* Dead = F.Spawn(FVector(0, -120, 0));
	Kill(Dead);
	TestTrue(TEXT("Enemy dead before cast"), Dead->IsDead());
	Send(F.Caster, Event_Input_Skill_E);
	TestTrue(TEXT("E casts immediately"), F.ASC->HasMatchingGameplayTag(State_Casting));
	F.World.Advance(0.25f);
	TestEqual(TEXT("No early buff"), DamageRate(F.Caster), 1.f);
	TestEqual(TEXT("No early weaken"), DamageRate(Enemy), 1.f);
	F.ASC->CancelAllAbilities();
	Notify(F.Caster, F.Shout);
	TestEqual(TEXT("Late notify ignored"), F.Speed(), 1.f);
	TestEqual(TEXT("Canceled shout missed"), DamageRate(Enemy), 1.f);

	Send(F.Caster, Event_Input_Skill_E);
	Notify(F.Caster, F.Shout);
	TestEqual(TEXT("Damage bonus"), DamageRate(F.Caster), 1.15f);
	TestEqual(TEXT("Speed bonus"), F.Speed(), 1.15f);
	TestEqual(TEXT("Behind caster in scaled radius"), DamageRate(Enemy), 0.85f);
	TestEqual(TEXT("Outside"), DamageRate(Outside), 1.f);
	TestEqual(TEXT("Ally"), DamageRate(Ally), 1.f);
	TestEqual(TEXT("Dead enemy"), DamageRate(Dead), 1.f);
	TestEqual(TEXT("No damage"), Health(Enemy), 100.f);
	TestFalse(TEXT("No stun"), Enemy->GetAbilitySystemComponent()->HasMatchingGameplayTag(Status_HitStun));
	Enemy->SetActorLocation(FVector(-600, 0, 0));
	Outside->SetActorLocation(FVector(120, 0, 0));
	F.Tune(TEXT("AttackSpeedBonus"), 0.5f);
	Notify(F.Caster, F.Shout);
	F.ASC->CancelAllAbilities();
	F.World.Advance(0.1f);
	TestEqual(TEXT("Duplicate notify cannot refresh bonus"), F.Speed(), 1.15f);
	TestEqual(TEXT("Leaving retains weaken after cancel"), DamageRate(Enemy), 0.85f);
	TestEqual(TEXT("Late entrant unaffected"), DamageRate(Outside), 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRShoutEmptyAreaTest, "ProjectR.Combat.SkillShout.EmptyArea", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRShoutEmptyAreaTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillShoutTests;
	FFixture F;
	F.ApplyShout();
	TestEqual(TEXT("No enemies needed"), F.Speed(), 1.15f);
	SetRow(F.Shout, TEXT("SkillRow"), FProjectRSkillRow());
	F.Tune(TEXT("BaseDamageBonus"), 0.3f);
	F.ApplyShout();
	TestEqual(TEXT("No reach needed"), DamageRate(F.Caster), 1.3f);
	auto* Row = FindFProperty<FStructProperty>(F.Shout->GetClass(), TEXT("SkillRow"))->ContainerPtrToValuePtr<FDataTableRowHandle>(F.Shout);
	*Row = FDataTableRowHandle();
	F.Tune(TEXT("AttackSpeedBonus"), 0.4f);
	F.ApplyShout();
	TestEqual(TEXT("No row needed"), F.Speed(), 1.4f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRShoutWeakenAndGuardTest, "ProjectR.Combat.SkillShout.WeakenAndGuard", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRShoutWeakenAndGuardTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillShoutTests;
	FFixture F;
	auto* Enemy = F.Spawn(FVector(120, 0, 0));
	Enemy->SetActorRotation(FRotator(0, 180, 0));
	F.ApplyShout();
	auto* Attack = Ability<UProjectRAbility_BasicAttack>(Enemy);
	Send(Enemy, Event_Input_BasicAttack);
	Notify(Enemy, Attack);
	TestEqual(TEXT("Weakened attack"), Health(F.Caster), 91.5f);
	F.World.Advance(0.6f);
	F.ASC->ApplyGameplayEffectToSelf(GetDefault<UProjectRGameplayEffect_ShieldRaise>(), 1.f, F.ASC->MakeEffectContext());
	Send(Enemy, Event_Input_BasicAttack);
	Notify(Enemy, Attack);
	TestEqual(TEXT("Front guard multiplies weakened hit"), Health(F.Caster), 91.5f - 10.f * 0.85f * 0.3f, 0.001f);
	Enemy->GetAbilitySystemComponent()->CancelAllAbilities();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRShoutDurationAndRefreshTest, "ProjectR.Combat.SkillShout.DurationAndRefresh", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRShoutDurationAndRefreshTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillShoutTests;
	FFixture F;
	auto* Enemy = F.Spawn(FVector(120, 0, 0));
	F.ApplyShout();
	F.World.Advance(7.8f);
	TestEqual(TEXT("Default duration covers 7.8 seconds"), F.Speed(), 1.15f);
	TestEqual(TEXT("Enemy still weakened"), DamageRate(Enemy), 0.85f);
	F.Tune(TEXT("BaseDamageBonus"), 0.25f);
	F.Tune(TEXT("AttackSpeedBonus"), 0.35f);
	F.Tune(TEXT("EnemyDamageReduction"), 0.4f);
	F.ApplyShout();
	F.World.Advance(0.5f);
	TestEqual(TEXT("Latest damage replaces first"), DamageRate(F.Caster), 1.25f);
	TestEqual(TEXT("Latest speed replaces first"), F.Speed(), 1.35f);
	TestEqual(TEXT("Latest weaken replaces first"), DamageRate(Enemy), 0.6f);
	for (auto* Character : {F.Caster, Enemy})
	{
		auto* Component = Character->GetAbilitySystemComponent();
		const auto Handles = Component->GetActiveEffects(FGameplayEffectQuery());
		if (!TestEqual(TEXT("Single effect"), Handles.Num(), 1)) { return false; }
		TestEqual(TEXT("Single stack"), Component->GetCurrentStackCount(Handles[0]), 1);
	}
	F.World.Advance(7.3f);
	TestEqual(TEXT("Full duration renewed"), F.Speed(), 1.35f);
	TestEqual(TEXT("Weaken renewed"), DamageRate(Enemy), 0.6f);
	F.World.Advance(0.4f);
	TestEqual(TEXT("Damage reset"), DamageRate(F.Caster), 1.f);
	TestEqual(TEXT("Speed reset"), F.Speed(), 1.f);
	TestEqual(TEXT("Weaken expired"), DamageRate(Enemy), 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRShoutDeathTest, "ProjectR.Combat.SkillShout.Death", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRShoutDeathTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillShoutTests;
	FFixture F;
	auto* First = F.Spawn(FVector(120, 0, 0));
	auto* Second = F.Spawn(FVector(-120, 0, 0));
	Send(F.Caster, Event_Input_Skill_E);
	Notify(F.Caster, F.Shout);
	F.World.Advance(0.6f);
	TestFalse(TEXT("Shout finished naturally"), F.Shout->IsActive());
	TestEqual(TEXT("First weakened"), DamageRate(First), 0.85f);
	TestEqual(TEXT("Second weakened"), DamageRate(Second), 0.85f);
	Kill(First);
	TestTrue(TEXT("First died"), First->IsDead());
	TestEqual(TEXT("Dead target cleared"), DamageRate(First), 1.f);
	TestEqual(TEXT("Other target still weakened"), DamageRate(Second), 0.85f);
	Kill(F.Caster);
	TestTrue(TEXT("Caster died"), F.Caster->IsDead());
	TestEqual(TEXT("Caster damage reset"), DamageRate(F.Caster), 1.f);
	TestEqual(TEXT("Caster speed reset"), F.Speed(), 1.f);
	TestEqual(TEXT("Inactive ability cleared weaken"), DamageRate(Second), 1.f);

	for (const UGameplayEffect* Effect : TArray<const UGameplayEffect*>{
		GetDefault<UProjectRGameplayEffect_BattleShout>(), GetDefault<UProjectRGameplayEffect_Weaken>()})
	{
		FGameplayEffectSpec Spec(Effect, F.ASC->MakeEffectContext(), 1.f);
		Spec.SetSetByCallerMagnitude(SetByCaller_Duration, 8.f);
		Spec.SetSetByCallerMagnitude(SetByCaller_BaseDamageRate, 0.5f);
		Spec.SetSetByCallerMagnitude(SetByCaller_AttackSpeedRate, 0.5f);
		TestFalse(TEXT("Dead owner rejects effect"), F.ASC->ApplyGameplayEffectSpecToSelf(Spec).IsValid());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRShoutReplacementTest, "ProjectR.Combat.SkillShout.Replacement", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRShoutReplacementTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillShoutTests;
	FFixture F;
	auto* Enemy = F.Spawn(FVector(120, 0, 0));
	auto* Ally = F.Spawn(FVector(0, 120, 0), 0);
	F.ApplyShout();
	auto* OtherShout = Ability<UProjectRAbility_SkillShout>(Ally);
	FProjectRSkillRow Row;
	Row.Range = 300.f;
	SetRow(OtherShout, TEXT("SkillRow"), Row);
	Send(Ally, Event_Input_Skill_E);
	Notify(Ally, OtherShout);
	Kill(F.Caster);
	TestEqual(TEXT("Earlier caster cannot remove refreshed weaken"), DamageRate(Enemy), 0.85f);
	Kill(Ally);
	TestEqual(TEXT("Latest caster owns removal"), DamageRate(Enemy), 1.f);
	return true;
}
#endif
