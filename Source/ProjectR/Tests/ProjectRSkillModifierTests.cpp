#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include <limits>
#include "AIController.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "AbilitySystem/ProjectRAbilitySet.h"
#include "AbilitySystem/ProjectRSkillModifierComponent.h"
#include "AbilitySystem/ProjectRSkillModifierAsset.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "Tests/Support/ProjectRTestSkills.h"
#include "NiagaraComponent.h"
#include "AbilitySystem/Abilities/ProjectRAbility_SkillCone.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "Animation/AnimMontage.h"
#include "Animation/ProjectRAnimNotifyState_HitWindow.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "AbilitySystem/Abilities/ProjectRAbility_HitReact.h"
#include "Enemy/ProjectREnemy.h"
#include "Enemy/ProjectREnemyData.h"
#include "Engine/World.h"
#include "ProjectRCharacter.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestCharacter.h"
#include "Tests/Support/ProjectRTestWorld.h"
#include "UObject/UnrealType.h"

namespace ProjectRSkillModifierTests
{
using namespace ProjectRGameplayTags;

struct FFixture
{
	FProjectRTestWorld TestWorld;
	UWorld& World;
	AProjectRTestCharacter& Attacker;
	UAbilitySystemComponent& ASC;
	FGameplayAbilitySpecHandle AbilityHandle;
	UDataTable* Table = nullptr;
	UProjectRAbility_SkillCone* Ability = nullptr;
	UAnimMontage* Montage = nullptr;
	UProjectRAnimNotifyState_HitWindow* Notify = nullptr;

	explicit FFixture(bool bPhysics = true, TSubclassOf<UProjectRAbility_SkillCone> SkillClass = UProjectRAbility_SkillCone::StaticClass())
		: TestWorld(bPhysics), World(TestWorld.Get()),
		Attacker(*World.SpawnActor<AProjectRTestCharacter>()), ASC(*Attacker.GetAbilitySystemComponent())
	{
		Attacker.SetTestTeamId(FGenericTeamId(0));
		World.SpawnActor<AAIController>()->Possess(&Attacker);
		UProjectRAbilitySet* Set = NewObject<UProjectRAbilitySet>();
		Set->Abilities = {{SkillClass.Get(), Event_Input_Skill_E}};
		TArray<FGameplayAbilitySpecHandle> Handles;
		Set->GiveToAbilitySystem(*CastChecked<UProjectRAbilitySystemComponent>(&ASC), &Handles);
		AbilityHandle = Handles[0];
		Ability = CastChecked<UProjectRAbility_SkillCone>(ASC.FindAbilitySpecFromHandle(AbilityHandle)->GetPrimaryInstance());
		Table = NewObject<UDataTable>(Ability);
		Table->RowStruct = FProjectRSkillRow::StaticStruct();
		FProjectRSkillRow Row;
		Row.Damage = 20.f;
		Row.Range = 250.f;
		Row.Angle = 120.f;
		Table->AddRow(TEXT("Test"), Row);
		SetRow(Table, TEXT("Test"));
		*FindFProperty<FStructProperty>(UProjectRGameplayAbility::StaticClass(), TEXT("CooldownTag"))->ContainerPtrToValuePtr<FGameplayTag>(Ability) = Cooldown_Skill_E;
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

	FProjectRSkillRow& Row() { return *Table->FindRow<FProjectRSkillRow>(TEXT("Test"), TEXT("Test")); }

	void SetRow(UDataTable* InTable, FName Name)
	{
		auto* Handle = FindFProperty<FStructProperty>(UProjectRAbility_Skill::StaticClass(), TEXT("SkillRow"))->ContainerPtrToValuePtr<FDataTableRowHandle>(Ability);
		Handle->DataTable = InTable;
		Handle->RowName = Name;
	}

	static FGameplayEventData Payload(TOptional<FVector> Location = {})
	{
		FGameplayEventData Result;
		if (Location.IsSet())
		{
			auto* Data = new FGameplayAbilityTargetData_LocationInfo();
			Data->TargetLocation.LocationType = EGameplayAbilityTargetingLocationType::LiteralTransform;
			Data->TargetLocation.LiteralTransform.SetLocation(Location.GetValue());
			Result.TargetData.Add(Data);
		}
		return Result;
	}

	bool Aim(TOptional<FVector> Location = {})
	{
		FGameplayEventData Data = Payload(Location);
		Data.EventTag = Event_Input_Skill_E;
		return ASC.HandleGameplayEvent(Data.EventTag, &Data) == 1;
	}

	void Confirm(TOptional<FVector> Location = {})
	{
		FGameplayEventData Data = Payload(Location);
		Data.EventTag = Event_Input_Confirm;
		ASC.HandleGameplayEvent(Data.EventTag, &Data);
		// Only montage identity is injected: the fallback phase provides event listeners.
		FObjectPropertyBase* Phase = FindFProperty<FObjectPropertyBase>(UProjectRGameplayAbility::StaticClass(), TEXT("ActionPhaseMontage"));
		check(Phase);
		Montage = NewObject<UAnimMontage>(Ability);
		Phase->SetObjectPropertyValue_InContainer(Ability, Montage);
		Notify = NewObject<UProjectRAnimNotifyState_HitWindow>(Ability);
	}

	bool Activate()
	{
		if (!Aim()) { return false; }
		Confirm();
		return Ability->WasCommittedThisActivation();
	}

	void BeginWindow()
	{
		Notify->NotifyBegin(Attacker.GetMesh(), Montage, 0.1f, FAnimNotifyEventReference());
	}

	static float Health(const AProjectRCharacterBase& Character)
	{
		return Character.GetAbilitySystemComponent()->GetSetChecked<UProjectRAttributeSet>()->GetHealth();
	}


};

FProjectRSkillModifier MakeModifier(EProjectRSkillStat Stat, float Add = 0.f, float Ratio = 0.f, FName Target = NAME_None)
{
	FProjectRSkillModifier Result;
	Result.TargetSkillID = Target;
	FProjectRSkillStatChange Change;
	Change.Stat = Stat;
	Change.Add = Add;
	Change.Ratio = Ratio;
	Result.Changes.Add(Change);
	return Result;
}

UProjectRSkillModifierComponent& AttachModifiers(FFixture& F)
{
	auto* Component = NewObject<UProjectRSkillModifierComponent>(&F.Attacker);
	F.Attacker.AddInstanceComponent(Component);
	Component->RegisterComponent();
	return *Component;
}

float CooldownLength(FFixture& F)
{
	const FGameplayEffectQuery Query = FGameplayEffectQuery::MakeQuery_MatchAnyOwningTags(FGameplayTagContainer(Cooldown_Skill_E));
	const auto Durations = F.ASC.GetActiveEffectsTimeRemainingAndDuration(Query);
	return Durations.Num() == 1 ? Durations[0].Value : -1.f;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRModifierFormulaTest, "ProjectR.Combat.SkillModifier.Formula", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectRModifierFormulaTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillModifierTests;
	auto* Component = NewObject<UProjectRSkillModifierComponent>();
	FProjectRSkillRow Base;
	Base.Damage = Base.Cooldown = Base.Range = Base.Angle = Base.SizeScale = 10.f;
	FProjectRSkillModifier Modifier;
	for (uint8 Index = 0; Index < 5; ++Index)
	{
		Modifier.Changes.Append(MakeModifier(static_cast<EProjectRSkillStat>(Index), 2.f, 0.2f).Changes);
		Modifier.Changes.Append(MakeModifier(static_cast<EProjectRSkillStat>(Index), 0.f, 0.3f).Changes);
	}
	Component->AddModifier(Modifier);
	const FProjectRSkillRow Values = Component->GetFinalValues(TEXT("Test"), Base);
	TestEqual(TEXT("Damage formula, ratios sum"), Values.Damage, 18.f);
	TestEqual(TEXT("Cooldown formula"), Values.Cooldown, 18.f);
	TestEqual(TEXT("Range formula"), Values.Range, 18.f);
	TestEqual(TEXT("Angle formula"), Values.Angle, 18.f);
	TestEqual(TEXT("Size scale formula"), Values.SizeScale, 18.f);
	Component->RemoveAllModifiers();
	for (uint8 Index = 0; Index < 5; ++Index)
	{
		Component->AddModifier(MakeModifier(static_cast<EProjectRSkillStat>(Index), -20.f));
	}
	const FProjectRSkillRow Zero = Component->GetFinalValues(TEXT("Test"), Base);
	TestEqual(TEXT("Damage lower clamp"), Zero.Damage, 0.f);
	TestEqual(TEXT("Cooldown lower clamp"), Zero.Cooldown, 0.f);
	TestEqual(TEXT("Range lower clamp"), Zero.Range, 0.f);
	TestEqual(TEXT("Angle lower clamp"), Zero.Angle, 0.f);
	TestEqual(TEXT("Size scale lower clamp"), Zero.SizeScale, 0.f);
	Component->RemoveAllModifiers();
	Component->AddModifier(MakeModifier(EProjectRSkillStat::Angle, 400.f));
	TestEqual(TEXT("Angle upper clamp"), Component->GetFinalValues(TEXT("Test"), Base).Angle, 360.f);
	Component->AddModifier(MakeModifier(EProjectRSkillStat::Damage, 0.f, -2.f));
	TestEqual(TEXT("Negative ratio lower clamp"), Component->GetFinalValues(TEXT("Test"), Base).Damage, 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRModifierTargetTest, "ProjectR.Combat.SkillModifier.Target", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectRModifierTargetTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillModifierTests;
	auto* Component = NewObject<UProjectRSkillModifierComponent>();
	FProjectRSkillRow Base;
	Base.Damage = 10.f;
	Base.Angle = 400.f;
	TestEqual(TEXT("No modifiers return base unchanged"), Component->GetFinalValues(TEXT("Test"), Base).Angle, 400.f);
	Component->AddModifier(MakeModifier(EProjectRSkillStat::Damage, 5.f, 0.f, TEXT("Other")));
	TestEqual(TEXT("Other skill has no effect"), Component->GetFinalValues(TEXT("Test"), Base).Damage, 10.f);
	TestEqual(TEXT("No match does not clamp base"), Component->GetFinalValues(TEXT("Test"), Base).Angle, 400.f);
	TestEqual(TEXT("Specific skill matches"), Component->GetFinalValues(TEXT("Other"), Base).Damage, 15.f);
	Component->AddModifier(MakeModifier(EProjectRSkillStat::Damage, 2.f));
	TestEqual(TEXT("Global affects first skill"), Component->GetFinalValues(TEXT("Test"), Base).Damage, 12.f);
	TestEqual(TEXT("Global affects other skill"), Component->GetFinalValues(TEXT("Other"), Base).Damage, 17.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRModifierHandlesTest, "ProjectR.Combat.SkillModifier.Handles", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectRModifierHandlesTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillModifierTests;
	auto* Component = NewObject<UProjectRSkillModifierComponent>();
	FProjectRSkillRow Base;
	Base.Damage = 10.f;
	FProjectRSkillModifier Modifier = MakeModifier(EProjectRSkillStat::Damage, 5.f);
	const auto First = Component->AddModifier(Modifier);
	const auto Second = Component->AddModifier(Modifier);
	TestTrue(TEXT("Valid first handle"), First.IsValid());
	TestTrue(TEXT("Valid second handle"), Second.IsValid());
	TestTrue(TEXT("Handle equals itself"), First == First);
	TestFalse(TEXT("Duplicate additions have different handles"), First == Second);
	Modifier.Changes[0].Add = 100.f;
	TestEqual(TEXT("Stores copies and counts duplicates"), Component->GetFinalValues(TEXT("Test"), Base).Damage, 20.f);
	TestTrue(TEXT("Remove first"), Component->RemoveModifier(First));
	TestEqual(TEXT("Second remains"), Component->GetFinalValues(TEXT("Test"), Base).Damage, 15.f);
	TestFalse(TEXT("Cannot remove twice"), Component->RemoveModifier(First));
	TestFalse(TEXT("Invalid removal"), Component->RemoveModifier({}));
	auto* Other = NewObject<UProjectRSkillModifierComponent>();
	Other->AddModifier(MakeModifier(EProjectRSkillStat::Damage, 1.f));
	TestFalse(TEXT("Foreign component handle rejected"), Other->RemoveModifier(Second));
	Component->RemoveAllModifiers();
	TestFalse(TEXT("Clear invalidates previous handle"), Component->RemoveModifier(Second));
	TestEqual(TEXT("Clear removes every modifier"), Component->GetFinalValues(TEXT("Test"), Base).Damage, 10.f);
	const auto Third = Component->AddModifier(MakeModifier(EProjectRSkillStat::Damage, 1.f));
	TestFalse(TEXT("Clear does not reuse IDs"), Third == First || Third == Second);
	AddExpectedError(TEXT("Skill modifier rejected: non-finite"), EAutomationExpectedErrorFlags::Contains, 4);
	const float Invalids[] = {std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()};
	for (float Invalid : Invalids)
	{
		TestFalse(TEXT("Non-finite add rejected"), Component->AddModifier(MakeModifier(EProjectRSkillStat::Damage, Invalid)).IsValid());
		TestFalse(TEXT("Non-finite ratio rejected"), Component->AddModifier(MakeModifier(EProjectRSkillStat::Damage, 0.f, Invalid)).IsValid());
	}
	TestEqual(TEXT("Rejected additions change nothing"), Component->GetFinalValues(TEXT("Test"), Base).Damage, 11.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRModifierAbilityTest, "ProjectR.Combat.SkillModifier.Ability", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectRModifierAbilityTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillModifierTests;
	FFixture F;
	auto& Modifiers = AttachModifiers(F);
	AProjectREnemy& Far = F.SpawnEnemy(FVector(400.f, 0.f, 0.f));
	if (!TestTrue(TEXT("Original cast"), F.Activate())) { return false; }
	F.BeginWindow();
	TestEqual(TEXT("Original cone misses"), FFixture::Health(Far), 100.f);
	F.ASC.CancelAllAbilities();
	const auto Size = Modifiers.AddModifier(MakeModifier(EProjectRSkillStat::SizeScale, 1.f));
	const auto Damage = Modifiers.AddModifier(MakeModifier(EProjectRSkillStat::Damage, 5.f));
	if (!TestTrue(TEXT("Modified cast"), F.Activate())) { return false; }
	F.BeginWindow();
	TestEqual(TEXT("Scale reaches target with modified damage"), FFixture::Health(Far), 75.f);
	F.ASC.CancelAllAbilities();
	Modifiers.RemoveModifier(Size);
	Modifiers.RemoveModifier(Damage);
	if (!TestTrue(TEXT("Cast after removal"), F.Activate())) { return false; }
	F.BeginWindow();
	TestEqual(TEXT("Removal restores miss"), FFixture::Health(Far), 75.f);
	TestEqual(TEXT("Table damage unchanged"), F.Row().Damage, 20.f);
	TestEqual(TEXT("Table scale unchanged"), F.Row().SizeScale, 1.f);
	F.ASC.CancelAllAbilities();
	F.Row().Cooldown = 2.f;
	Modifiers.AddModifier(MakeModifier(EProjectRSkillStat::Cooldown, 1.f, 0.5f));
	if (!TestTrue(TEXT("Cooldown cast"), F.Activate())) { return false; }
	TestEqual(TEXT("Cooldown uses modifier formula"), CooldownLength(F), 4.5f);
	TestEqual(TEXT("Table cooldown unchanged"), F.Row().Cooldown, 2.f);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRModifierTimingTest, "ProjectR.Combat.SkillModifier.Timing", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRModifierTimingTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("AddedAfterConfirm"), TEXT("RemovedAfterConfirm")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRModifierTimingTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillModifierTests;
	FFixture F;
	auto& Modifiers = AttachModifiers(F);
	F.Row().Cooldown = 2.f;
	AProjectREnemy& Near = F.SpawnEnemy(FVector(150.f, 0.f, 0.f));
	AProjectREnemy& Far = F.SpawnEnemy(FVector(400.f, 0.f, 0.f));
	AProjectREnemy& Beyond = F.SpawnEnemy(FVector(650.f, 0.f, 0.f));
	if (!TestTrue(TEXT("Aim before adding"), F.Aim())) { return false; }
	FProjectRSkillModifier Modifier = MakeModifier(EProjectRSkillStat::Damage, 5.f);
	Modifier.Changes.Append(MakeModifier(EProjectRSkillStat::SizeScale, 1.f).Changes);
	Modifier.Changes.Append(MakeModifier(EProjectRSkillStat::Cooldown, 1.f).Changes);
	const auto Handle = Modifiers.AddModifier(Modifier);
	F.Confirm();
	TestEqual(TEXT("Added while aiming affects cooldown"), CooldownLength(F), 3.f);
	if (Parameters == TEXT("RemovedAfterConfirm")) { Modifiers.RemoveModifier(Handle); }
	else { Modifiers.AddModifier(Modifier); }
	F.BeginWindow();
	TestEqual(TEXT("Post-confirm changes keep captured damage"), FFixture::Health(Near), 75.f);
	TestEqual(TEXT("Post-confirm changes keep captured area"), FFixture::Health(Far), 75.f);
	TestEqual(TEXT("Post-confirm addition cannot expand area"), FFixture::Health(Beyond), 100.f);
	TestEqual(TEXT("Post-confirm changes keep cooldown length"), CooldownLength(F), 3.f);
	F.ASC.CancelAllAbilities();
	F.TestWorld.Advance(2.1f);
	TestTrue(TEXT("Running cooldown remains after base duration"), F.ASC.HasMatchingGameplayTag(Cooldown_Skill_E));
	F.TestWorld.Advance(1.f);
	TestFalse(TEXT("Running cooldown expires at captured duration"), F.ASC.HasMatchingGameplayTag(Cooldown_Skill_E));
	if (!TestTrue(TEXT("Next cast"), F.Activate())) { return false; }
	TestEqual(TEXT("Next cooldown uses current modifiers"), CooldownLength(F), Parameters == TEXT("RemovedAfterConfirm") ? 2.f : 4.f);
	F.BeginWindow();
	TestEqual(TEXT("Next damage uses current modifiers"), FFixture::Health(Near), Parameters == TEXT("RemovedAfterConfirm") ? 55.f : 45.f);
	TestEqual(TEXT("Next area uses current modifiers"), FFixture::Health(Far), Parameters == TEXT("RemovedAfterConfirm") ? 75.f : 45.f);
	TestEqual(TEXT("Next cast uses expanded area after addition"), FFixture::Health(Beyond), Parameters == TEXT("RemovedAfterConfirm") ? 100.f : 70.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRModifierFallbackTest, "ProjectR.Combat.SkillModifier.CharacterAndFallback", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectRModifierFallbackTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillModifierTests;
	TestNotNull(TEXT("Player character has modifier default subobject"), GetDefault<AProjectRCharacter>()->GetSkillModifierComponent());
	FFixture F;
	TestNull(TEXT("Base test character has no modifier component"), F.Attacker.FindComponentByClass<UProjectRSkillModifierComponent>());
	F.Row().Cooldown = 2.f;
	AProjectREnemy& Near = F.SpawnEnemy(FVector(150.f, 0.f, 0.f));
	AProjectREnemy& Far = F.SpawnEnemy(FVector(400.f, 0.f, 0.f));
	if (!TestTrue(TEXT("Plain row cast"), F.Activate())) { return false; }
	F.BeginWindow();
	TestEqual(TEXT("Plain row damage"), FFixture::Health(Near), 80.f);
	TestEqual(TEXT("Plain row area"), FFixture::Health(Far), 100.f);
	TestEqual(TEXT("Plain row cooldown"), CooldownLength(F), 2.f);
	TestEqual(TEXT("Table damage remains unchanged"), F.Row().Damage, 20.f);
	TestEqual(TEXT("Table range remains unchanged"), F.Row().Range, 250.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectROnHitValidationTest, "ProjectR.Combat.SkillModifier.OnHitValidationAndOrder", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectROnHitValidationTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillModifierTests;
	auto* Component = NewObject<UProjectRSkillModifierComponent>();
	FProjectRSkillModifier Modifier = MakeModifier(EProjectRSkillStat::Damage, 10.f);
	Modifier.OnHitEffects.AddDefaulted();
	AddExpectedError(TEXT("Skill modifier rejected: invalid on-hit"), EAutomationExpectedErrorFlags::Contains, 3);
	TestFalse(TEXT("Missing effect rejects whole modifier"), Component->AddModifier(Modifier).IsValid());
	Modifier.OnHitEffects[0].Effect = UProjectRGameplayEffect_Damage::StaticClass();
	for (float Invalid : {std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
	{
		Modifier.OnHitEffects[0].Magnitude = Invalid;
		TestFalse(TEXT("Non-finite magnitude rejects whole modifier"), Component->AddModifier(Modifier).IsValid());
	}
	AddExpectedError(TEXT("Skill modifier rejected: null modifier asset"), EAutomationExpectedErrorFlags::Contains, 1);
	TestFalse(TEXT("Null asset rejected"), Component->AddModifierAsset(nullptr).IsValid());
	FProjectRSkillRow Base;
	Base.Damage = 20.f;
	TestEqual(TEXT("Rejected modifier numbers are absent"), Component->GetFinalValues(TEXT("Test"), Base).Damage, 20.f);
	TestTrue(TEXT("Rejected effects are absent"), Component->GetOnHitEffects(TEXT("Test")).IsEmpty());
	TArray<FProjectRSkillModifierHandle> Handles;
	for (int32 Index = 1; Index <= 6; ++Index)
	{
		Modifier.OnHitEffects[0].Magnitude = static_cast<float>(Index);
		Modifier.TargetSkillID = Index == 3 ? FName(TEXT("Other")) : Index % 2 == 0 ? FName(TEXT("Test")) : NAME_None;
		Handles.Add(Component->AddModifier(Modifier));
	}
	Component->RemoveModifier(Handles[1]);
	const auto Effects = Component->GetOnHitEffects(TEXT("Test"));
	if (!TestEqual(TEXT("Only matching live entries"), Effects.Num(), 4)) { return false; }
	const float Expected[] = {1.f, 4.f, 5.f, 6.f};
	for (int32 Index = 0; Index < Effects.Num(); ++Index)
	{
		TestEqual(TEXT("Handle insertion order after removal"), Effects[Index].Magnitude, Expected[Index]);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectROnHitTargetsTest, "ProjectR.Combat.SkillModifier.OnHitTargets", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectROnHitTargetsTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillModifierTests;
	FFixture F;
	auto& Modifiers = AttachModifiers(F);
	F.Row().Range = 1000.f;
	F.Row().Angle = 360.f;
	FProjectRSkillModifier Modifier;
	FProjectRSkillOnHitEffect Effect;
	// Bypasses dodge/invincibility itself: only the successful-damage list should filter it.
	Effect.Effect = UProjectRGameplayEffect_TestSkillOnHitHealth::StaticClass();
	Effect.Magnitude = -7.f;
	Modifier.OnHitEffects.Add(Effect);
	Modifiers.AddModifier(Modifier);
	auto& Hit = F.SpawnEnemy(FVector(150.f, 0.f, 0.f));
	auto& Dodge = F.SpawnEnemy(FVector(300.f, 0.f, 0.f));
	auto& Invincible = F.SpawnEnemy(FVector(450.f, 0.f, 0.f));
	auto& Lethal = F.SpawnEnemy(FVector(600.f, 0.f, 0.f));
	Dodge.GetAbilitySystemComponent()->AddLooseGameplayTag(State_Dodge);
	Invincible.GetAbilitySystemComponent()->AddLooseGameplayTag(Status_Invincible);
	Lethal.GetAbilitySystemComponent()->SetNumericAttributeBase(UProjectRAttributeSet::GetHealthAttribute(), 10.f);
	auto* Friend = F.World.SpawnActor<AProjectRTestCharacter>(FVector(-200.f, 0.f, 0.f), FRotator::ZeroRotator);
	Friend->SetTestTeamId(FGenericTeamId(0));
	const float FriendHealth = FFixture::Health(*Friend);
	if (!TestTrue(TEXT("Cast"), F.Activate())) { return false; }
	F.BeginWindow();
	TestEqual(TEXT("Damaged target gets exactly one extra effect"), FFixture::Health(Hit), 73.f);
	TestEqual(TEXT("Dodging target receives neither effect"), FFixture::Health(Dodge), 100.f);
	TestEqual(TEXT("Invincible target receives neither effect"), FFixture::Health(Invincible), 100.f);
	TestEqual(TEXT("Non-hostile target receives neither effect"), FFixture::Health(*Friend), FriendHealth);
	TestEqual(TEXT("Lethal base damage leaves dead target at zero"), FFixture::Health(Lethal), 0.f);
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectROnHitExtraDamageTest, "ProjectR.Combat.SkillModifier.OnHitExtraDamage", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectROnHitExtraDamageTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillModifierTests;
	FFixture F;
	auto& Modifiers = AttachModifiers(F);
	auto& Enemy = F.SpawnEnemy(FVector(150.f, 0.f, 0.f));
	auto* ASC = Enemy.GetAbilitySystemComponent();
	// The native ability's asset tag selects the enemy's shared hit-react path.
	ASC->GiveAbility(FGameplayAbilitySpec(UProjectRAbility_HitReact::StaticClass(), 1));
	FProjectRSkillModifier Modifier;
	for (float Magnitude : {7.f, 8.f})
	{
		FProjectRSkillOnHitEffect Effect;
		Effect.Effect = UProjectRGameplayEffect_Damage::StaticClass();
		Effect.Magnitude = Magnitude;
		Modifier.OnHitEffects.Add(Effect);
	}
	Modifiers.AddModifier(Modifier);
	if (!TestTrue(TEXT("Cast with two on-hit entries"), F.Activate())) { return false; }
	int32 ReactEvents = 0;
	const auto ReactHandle = ASC->GenericGameplayEventCallbacks.FindOrAdd(Event_Hit_React).AddLambda(
		[&](const FGameplayEventData*) { ++ReactEvents; });
	// Extra damage alone must still reveal the health bar.
	Enemy.GetHealthBarComponent()->SetVisibility(false);
	auto ExtraSpec = ASC->MakeOutgoingSpec(UProjectRGameplayEffect_Damage::StaticClass(), 1.f, ASC->MakeEffectContext());
	ExtraSpec.Data->SetSetByCallerMagnitude(SetByCaller_Damage, 1.f);
	ExtraSpec.Data->AddDynamicAssetTag(Damage_Extra);
	ASC->ApplyGameplayEffectSpecToSelf(*ExtraSpec.Data.Get());
	TestEqual(TEXT("Standalone extra lowers enemy health"), FFixture::Health(Enemy), 99.f);
	TestTrue(TEXT("Standalone extra reveals enemy health bar"), Enemy.GetHealthBarComponent()->IsVisible());
	TestEqual(TEXT("Standalone extra sends no enemy hit react"), ReactEvents, 0);
	auto* Attributes = const_cast<UProjectRAttributeSet*>(ASC->GetSetChecked<UProjectRAttributeSet>());
	TArray<float> Amounts;
	TArray<bool> ExtraFlags;
	TArray<bool> DamagedFlags;
	const auto AppliedHandle = Attributes->OnDamageApplied.AddLambda([&](float Damage, bool bExtraDamage)
	{
		Amounts.Add(Damage);
		ExtraFlags.Add(bExtraDamage);
	});
	const auto DamagedHandle = Attributes->OnDamaged.AddLambda([&](float, bool bExtraDamage) { DamagedFlags.Add(bExtraDamage); });
	F.BeginWindow();
	TestEqual(TEXT("Base plus both extras reduce health"), FFixture::Health(Enemy), 64.f);
	TestEqual(TEXT("Only base damage sends enemy hit react"), ReactEvents, 1);
	if (TestEqual(TEXT("All three hits broadcast applied"), Amounts.Num(), 3)
		&& TestEqual(TEXT("All three surviving hits broadcast damaged"), DamagedFlags.Num(), 3))
	{
		TestEqual(TEXT("Base amount is first"), Amounts[0], 20.f);
		TestEqual(TEXT("First extra retains magnitude"), Amounts[1], 7.f);
		TestEqual(TEXT("Second extra retains magnitude"), Amounts[2], 8.f);
		for (int32 Index = 0; Index < 3; ++Index)
		{
			TestEqual(TEXT("Applied flags distinguish base from on-hit effects"), ExtraFlags[Index], Index > 0);
			TestEqual(TEXT("Damaged flags distinguish base from on-hit effects"), DamagedFlags[Index], Index > 0);
		}
	}
	Attributes->OnDamageApplied.Remove(AppliedHandle);
	Attributes->OnDamaged.Remove(DamagedHandle);
	ASC->GenericGameplayEventCallbacks.FindChecked(Event_Hit_React).Remove(ReactHandle);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectROnHitSnapshotAssetTest, "ProjectR.Combat.SkillModifier.OnHitSnapshotAndAsset", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectROnHitSnapshotAssetTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillModifierTests;
	FFixture F;
	auto& Modifiers = AttachModifiers(F);
	auto& Enemy = F.SpawnEnemy(FVector(150.f, 0.f, 0.f));
	auto* Asset = NewObject<UProjectRSkillModifierAsset>();
	Asset->Modifier = MakeModifier(EProjectRSkillStat::Damage, 5.f, 0.f, TEXT("Test"));
	FProjectRSkillOnHitEffect Effect;
	Effect.Effect = UProjectRGameplayEffect_Damage::StaticClass();
	Effect.Magnitude = 7.f;
	Asset->Modifier.OnHitEffects.Add(Effect);
	if (!TestTrue(TEXT("Aim"), F.Aim())) { return false; }
	const auto Handle = Modifiers.AddModifierAsset(Asset);
	TestTrue(TEXT("Transient asset equipped"), Handle.IsValid());
	F.Confirm();
	TestTrue(TEXT("Remove after confirm"), Modifiers.RemoveModifier(Handle));
	F.BeginWindow();
	TestEqual(TEXT("Asset added while aiming snapshots numbers and effects"), FFixture::Health(Enemy), 68.f);
	F.ASC.CancelAllAbilities();
	Asset->Modifier.TargetSkillID = TEXT("Other");
	Modifiers.AddModifierAsset(Asset);
	if (!TestTrue(TEXT("Next cast"), F.Activate())) { return false; }
	F.BeginWindow();
	TestEqual(TEXT("Removed handle and other skill effects absent next cast"), FFixture::Health(Enemy), 48.f);
	F.ASC.CancelAllAbilities();
	Modifiers.RemoveAllModifiers();
	Asset->Modifier.TargetSkillID = NAME_None;
	Modifiers.AddModifierAsset(Asset);
	Asset->Modifier.OnHitEffects[0].Magnitude = 99.f;
	Asset->Modifier.Changes[0].Add = 99.f;
	if (!TestTrue(TEXT("Asset copy cast"), F.Activate())) { return false; }
	F.BeginWindow();
	TestEqual(TEXT("Equipped asset retains copied numbers and effects"), FFixture::Health(Enemy), 16.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectROnHitLateAdditionTest, "ProjectR.Combat.SkillModifier.OnHitAddedAfterConfirm", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectROnHitLateAdditionTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillModifierTests;
	FFixture F;
	auto& Modifiers = AttachModifiers(F);
	auto& Enemy = F.SpawnEnemy(FVector(150.f, 0.f, 0.f));
	if (!TestTrue(TEXT("Original cast"), F.Activate())) { return false; }
	FProjectRSkillModifier Modifier;
	FProjectRSkillOnHitEffect Effect;
	Effect.Effect = UProjectRGameplayEffect_Damage::StaticClass();
	Effect.Magnitude = 7.f;
	Modifier.OnHitEffects.Add(Effect);
	Modifiers.AddModifier(Modifier);
	F.BeginWindow();
	TestEqual(TEXT("Late addition does not affect running cast"), FFixture::Health(Enemy), 80.f);
	F.ASC.CancelAllAbilities();
	if (!TestTrue(TEXT("Next cast"), F.Activate())) { return false; }
	F.BeginWindow();
	TestEqual(TEXT("Late addition affects next cast"), FFixture::Health(Enemy), 53.f);
	F.ASC.CancelAllAbilities();
	Modifiers.RemoveAllModifiers();
	if (!TestTrue(TEXT("Cleared cast"), F.Activate())) { return false; }
	F.BeginWindow();
	TestEqual(TEXT("Clear removes on-hit effects"), FFixture::Health(Enemy), 33.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRTrailScaleTest, "ProjectR.Combat.SkillModifier.TrailScaleAndCleanup", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectRTrailScaleTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillModifierTests;
	FFixture F(false, UProjectRAbility_SkillCone_Test::StaticClass());
	auto* Skill = CastChecked<UProjectRAbility_SkillCone_Test>(F.Ability);
	auto* TrailProperty = FindFProperty<FObjectPropertyBase>(UProjectRAbility_Skill::StaticClass(), TEXT("ActiveTrail"));
	if (!TestNotNull(TEXT("ActiveTrail property"), TrailProperty)) { return false; }
	if (!TestTrue(TEXT("No component cast"), F.Activate())) { return false; }
	TestEqual(TEXT("No modifier component scale"), Skill->TestTrailScale(), 1.f);
	F.BeginWindow();
	TestNull(TEXT("Null VFX creates no trail"), TrailProperty->GetObjectPropertyValue_InContainer(Skill));
	F.ASC.CancelAllAbilities();
	auto& Modifiers = AttachModifiers(F);
	if (!TestTrue(TEXT("Unmodified cast"), F.Activate())) { return false; }
	TestEqual(TEXT("No modifiers scale"), Skill->TestTrailScale(), 1.f);
	F.ASC.CancelAllAbilities();
	Modifiers.AddModifier(MakeModifier(EProjectRSkillStat::SizeScale, 0.f, 0.5f));
	if (!TestTrue(TEXT("Size cast"), F.Activate())) { return false; }
	TestEqual(TEXT("Size ratio scale"), Skill->TestTrailScale(), 1.5f);
	Modifiers.AddModifier(MakeModifier(EProjectRSkillStat::Range, 250.f));
	F.Row().Range = 500.f;
	TestEqual(TEXT("Changes after confirm do not change scale"), Skill->TestTrailScale(), 1.5f);
	F.ASC.CancelAllAbilities();
	F.Row().Range = 250.f;
	if (!TestTrue(TEXT("Range and size cast"), F.Activate())) { return false; }
	TestEqual(TEXT("Range and size multiply scale"), Skill->TestTrailScale(), 3.f);
	// Empty Niagara systems can complete immediately; inject a component to test end-path ownership.
	auto* Trail = NewObject<UNiagaraComponent>(&F.Attacker);
	F.Attacker.AddInstanceComponent(Trail);
	Trail->RegisterComponent();
	TrailProperty->SetObjectPropertyValue_InContainer(Skill, Trail);
	F.ASC.CancelAllAbilities();
	TestNull(TEXT("Cancel clears trail pointer"), TrailProperty->GetObjectPropertyValue_InContainer(Skill));
	TestFalse(TEXT("Cancel leaves no active trail"), Trail->IsActive());
	F.Row().Range = 0.f;
	if (!TestTrue(TEXT("Zero base reach cast"), F.Activate())) { return false; }
	TestEqual(TEXT("Nonpositive base reach scale"), Skill->TestTrailScale(), 1.f);
	F.ASC.CancelAllAbilities();
	F.SetRow(nullptr, NAME_None);
	if (!TestTrue(TEXT("No row cast"), F.Activate())) { return false; }
	TestEqual(TEXT("No row scale"), Skill->TestTrailScale(), 1.f);
	return true;
}
#endif
