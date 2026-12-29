#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include <atomic>
#include <limits>
#include "AIController.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "AbilitySystem/Abilities/ProjectRAbility_SkillCone.h"
#include "Animation/AnimMontage.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "AbilitySystem/ProjectRAbilitySet.h"
#include "Combat/ProjectRHitFeedback.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Animation/ProjectRAnimNotifyState_HitWindow.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Enemy/ProjectREnemy.h"
#include "Enemy/ProjectREnemyData.h"
#include "Engine/HitResult.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Misc/OutputDevice.h"
#include "Misc/OutputDeviceRedirector.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestCharacter.h"
#include "Tests/Support/ProjectRTestWorld.h"
#include "UObject/UnrealType.h"

namespace ProjectRSkillTests
{
using namespace ProjectRGameplayTags;

// Expose the protected member pointer for calls on the fixture's ability. Never instantiate this type.
struct FAreaQueryAccess : UProjectRAbility_Skill
{
	using UProjectRAbility_Skill::FindTargetsInArea;
};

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

	explicit FFixture(bool bPhysics = true)
		: TestWorld(bPhysics), World(TestWorld.Get()),
		Attacker(*World.SpawnActor<AProjectRTestCharacter>()), ASC(*Attacker.GetAbilitySystemComponent())
	{
		Attacker.SetTestTeamId(FGenericTeamId(0));
		World.SpawnActor<AAIController>()->Possess(&Attacker);
		UProjectRAbilitySet* Set = NewObject<UProjectRAbilitySet>();
		Set->Abilities = {{UProjectRAbility_SkillCone::StaticClass(), Event_Input_Skill_E}};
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

	void CancelAim()
	{
		FGameplayEventData Data;
		Data.EventTag = Event_Input_Cancel;
		ASC.HandleGameplayEvent(Data.EventTag, &Data);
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

struct FSkillWarningCounter : FOutputDevice
{
	std::atomic<int32> Count{0};
	FSkillWarningCounter() { GLog->Flush(); GLog->AddOutputDevice(this); }
	~FSkillWarningCounter() { GLog->Flush(); GLog->RemoveOutputDevice(this); }
	int32 GetCount() const { GLog->Flush(); return Count.load(std::memory_order_relaxed); }
	virtual void Serialize(const TCHAR* Message, ELogVerbosity::Type Verbosity, const FName& Category) override
	{
		// AddExpectedError lowers a matched warning to Verbose, so count the message at any verbosity.
		if (Category == FName(TEXT("LogProjectRAbility")) && FCString::Strstr(Message, TEXT("Skill row on")))
		{
			Count.fetch_add(1, std::memory_order_relaxed);
		}
	}
};
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRSkillAreaQueryTest, "ProjectR.Combat.Skill.AreaQuery", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRSkillAreaQueryTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Boundary"), TEXT("FullCircle"), TEXT("SamePosition"), TEXT("HitData"), TEXT("InvalidInput"), TEXT("NoPhysicsScene")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRSkillAreaQueryTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillTests;
	const FVector Origin(500.f, 100.f, 20.f);
	const FVector Forward = FVector::ForwardVector;
	const auto FindTargets = &FAreaQueryAccess::FindTargetsInArea;
	if (Parameters == TEXT("NoPhysicsScene"))
	{
		FFixture F(false);
		return TestTrue(TEXT("No physics scene yields no hits"), (F.Ability->*FindTargets)(Origin, Forward, 250.f, 120.f).IsEmpty());
	}

	FFixture F;
	const auto Query = [&](float Radius, float Angle)
	{
		return (F.Ability->*FindTargets)(Origin, Forward, Radius, Angle);
	};
	const FVector Offset = Forward * 180.f;
	if (Parameters == TEXT("Boundary"))
	{
		AActor& Edge = F.SpawnEnemy(Origin + Offset.RotateAngleAxis(60.f, FVector::UpVector));
		AActor& Outside = F.SpawnEnemy(Origin + Offset.RotateAngleAxis(-60.1f, FVector::UpVector));
		const TArray<FHitResult> Hits = Query(250.f, 120.f);
		TestTrue(TEXT("Includes 60 degrees"), Hits.ContainsByPredicate([&](const FHitResult& Hit) { return Hit.GetActor() == &Edge; }));
		TestFalse(TEXT("Excludes 60.1 degrees"), Hits.ContainsByPredicate([&](const FHitResult& Hit) { return Hit.GetActor() == &Outside; }));
	}
	else if (Parameters == TEXT("FullCircle"))
	{
		AActor& Behind = F.SpawnEnemy(Origin - Offset);
		const TArray<FHitResult> Hits = Query(250.f, 360.f);
		TestTrue(TEXT("Includes target behind"), Hits.ContainsByPredicate([&](const FHitResult& Hit) { return Hit.GetActor() == &Behind; }));
	}
	else if (Parameters == TEXT("InvalidInput"))
	{
		F.SpawnEnemy(Origin + Offset);
		const float NaN = std::numeric_limits<float>::quiet_NaN();
		TestFalse(TEXT("Target in reach"), Query(250.f, 120.f).IsEmpty());
		TestTrue(TEXT("Zero radius"), Query(0.f, 120.f).IsEmpty());
		TestTrue(TEXT("Negative radius"), Query(-1.f, 120.f).IsEmpty());
		TestTrue(TEXT("NaN radius"), Query(NaN, 120.f).IsEmpty());
		TestTrue(TEXT("Zero angle"), Query(250.f, 0.f).IsEmpty());
		TestTrue(TEXT("Negative angle"), Query(250.f, -1.f).IsEmpty());
		TestTrue(TEXT("NaN angle"), Query(250.f, NaN).IsEmpty());
	}
	else
	{
		const bool bSamePosition = Parameters == TEXT("SamePosition");
		const FVector Location = bSamePosition ? Origin : Origin + FVector(120.f, 90.f, 30.f);
		AActor& Target = F.SpawnEnemy(Location);
		const TArray<FHitResult> Hits = Query(250.f, bSamePosition ? 1.f : 120.f);
		if (!TestFalse(TEXT("Found target"), Hits.IsEmpty())) { return false; }
		const FHitResult& Hit = Hits[0];
		TestTrue(TEXT("Actor"), Hit.GetActor() == &Target);
		TestTrue(TEXT("Location"), Hit.Location.Equals(Location));
		TestTrue(TEXT("Normal"), Hit.Normal.Equals(bSamePosition ? -Forward : FVector(-0.8, -0.6, 0.0)));
		TestTrue(TEXT("Trace start"), Hit.TraceStart.Equals(Origin));
		TestTrue(TEXT("Trace end"), Hit.TraceEnd.Equals(Location));
	}
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRSkillGeometryTest, "ProjectR.Combat.Skill.Geometry", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRSkillGeometryTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Front"), TEXT("Behind"), TEXT("InsideHalfAngle"), TEXT("Boundary"), TEXT("OutsideHalfAngle"), TEXT("BeyondReach"), TEXT("SamePosition"), TEXT("FullCircle"), TEXT("ActorForward")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRSkillGeometryTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillTests;
	FFixture F;
	FVector Location(180.f, 0.f, 0.f);
	bool bHit = true;
	if (Parameters == TEXT("Behind")) { Location.X = -180.f; bHit = false; }
	if (Parameters == TEXT("InsideHalfAngle")) { Location = Location.RotateAngleAxis(59.9f, FVector::UpVector); }
	if (Parameters == TEXT("Boundary")) { Location = Location.RotateAngleAxis(60.f, FVector::UpVector); }
	if (Parameters == TEXT("OutsideHalfAngle")) { Location = Location.RotateAngleAxis(60.1f, FVector::UpVector); bHit = false; }
	if (Parameters == TEXT("BeyondReach")) { Location.X = 400.f; bHit = false; }
	if (Parameters == TEXT("SamePosition")) { Location = FVector::ZeroVector; }
	if (Parameters == TEXT("FullCircle")) { F.Row().Angle = 360.f; Location.X = -180.f; }
	if (Parameters == TEXT("ActorForward"))
	{
		F.Attacker.SetActorRotation(FRotator(30.f, 90.f, 0.f));
		Location = FVector(0.f, 180.f, 0.f);
	}
	AProjectREnemy& Target = F.SpawnEnemy(Location);
	if (!TestTrue(TEXT("Activated"), F.Activate())) { return false; }
	F.BeginWindow();
	F.EndWindow();
	TestEqual(TEXT("Cone selects expected target"), FFixture::Health(Target), bHit ? 80.f : 100.f);
	TestEqual(TEXT("Avatar ignored"), FFixture::Health(F.Attacker), 100.f);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRSkillTuningTest, "ProjectR.Combat.Skill.TableTuning", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRSkillTuningTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Range"), TEXT("Angle"), TEXT("SizeScale")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRSkillTuningTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillTests;
	FFixture F;
	const FVector Location = Parameters == TEXT("Angle") ? FVector(0.f, 180.f, 0.f) : FVector(400.f, 0.f, 0.f);
	AProjectREnemy& Target = F.SpawnEnemy(Location);
	if (!TestTrue(TEXT("First activation"), F.Activate())) { return false; }
	F.BeginWindow();
	TestEqual(TEXT("Original area excludes target"), FFixture::Health(Target), 100.f);
	F.ASC.CancelAllAbilities();
	if (Parameters == TEXT("Range")) { F.Row().Range = 500.f; }
	if (Parameters == TEXT("Angle")) { F.Row().Angle = 200.f; }
	if (Parameters == TEXT("SizeScale")) { F.Row().SizeScale = 2.f; }
	if (!TestTrue(TEXT("Second activation"), F.Activate())) { return false; }
	F.BeginWindow();
	TestEqual(TEXT("Changing only this field includes target"), FFixture::Health(Target), 80.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRSkillTargetsTest, "ProjectR.Combat.Skill.MultipleTargetsAndFilters", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectRSkillTargetsTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillTests;
	FFixture F;
	F.Row().Damage = 17.f;
	AProjectREnemy& First = F.SpawnEnemy(FVector(150.f, -60.f, 0.f));
	AProjectREnemy& Second = F.SpawnEnemy(FVector(150.f, 60.f, 0.f));
	AProjectREnemy& Ally = F.SpawnEnemy(FVector(220.f, 0.f, 0.f));
	AProjectREnemy& Dead = F.SpawnEnemy(FVector(100.f, 0.f, 0.f));
	FFixture::SetEnemyTeam(Ally, FGenericTeamId(0));
	Dead.GetAbilitySystemComponent()->AddLooseGameplayTag(State_Dead);
	USphereComponent* Extra = NewObject<USphereComponent>(&First);
	First.AddInstanceComponent(Extra);
	Extra->SetupAttachment(First.GetRootComponent());
	Extra->SetSphereRadius(20.f);
	Extra->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Extra->SetCollisionObjectType(ECC_Pawn);
	Extra->SetCollisionResponseToAllChannels(ECR_Overlap);
	Extra->RegisterComponent();
	TArray<FOverlapResult> Overlaps;
	F.World.OverlapMultiByObjectType(Overlaps, FVector::ZeroVector, FQuat::Identity,
		FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(250.f),
		FCollisionQueryParams(SCENE_QUERY_STAT(ProjectRSkillTest), false, &F.Attacker));
	int32 Count = 0;
	for (const FOverlapResult& Overlap : Overlaps) { if (Overlap.GetActor() == &First) { ++Count; } }
	TestTrue(TEXT("Fixture overlaps multiple components"), Count >= 2);
	if (!TestTrue(TEXT("Activated"), F.Activate())) { return false; }
	F.BeginWindow();
	F.EndWindow();
	TestEqual(TEXT("First damaged once with row damage"), FFixture::Health(First), 83.f);
	TestEqual(TEXT("Second damaged once with row damage"), FFixture::Health(Second), 83.f);
	TestEqual(TEXT("Ally ignored"), FFixture::Health(Ally), 100.f);
	TestEqual(TEXT("Dead ignored"), FFixture::Health(Dead), 100.f);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRSkillFacingTest, "ProjectR.Combat.Skill.ConfirmFacing", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRSkillFacingTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("ConfirmLocation"), TEXT("NoLocation")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRSkillFacingTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillTests;
	FFixture F;
	F.Attacker.SetActorRotation(FRotator(0.f, 30.f, 0.f));
	if (!TestTrue(TEXT("Aim with different activation location"), F.Aim(FVector(-500.f, 0.f, 0.f)))) { return false; }
	TestTrue(TEXT("Aiming keeps rotation"), FMath::IsNearlyEqual(F.Attacker.GetActorRotation().Yaw, 30.f));
	const bool bLocation = Parameters == TEXT("ConfirmLocation");
	F.Confirm(bLocation ? TOptional<FVector>(FVector(0.f, 500.f, 0.f)) : TOptional<FVector>());
	TestTrue(TEXT("Confirm uses its own location or keeps facing"), FMath::IsNearlyEqual(F.Attacker.GetActorRotation().Yaw, bLocation ? 90.f : 30.f));
	TestTrue(TEXT("Casting after confirmation"), F.ASC.HasMatchingGameplayTag(State_Casting));
	TestFalse(TEXT("Aiming removed after confirmation"), F.ASC.HasMatchingGameplayTag(State_Aiming));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRSkillCooldownTest, "ProjectR.Combat.Skill.Cooldown", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectRSkillCooldownTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillTests;
	FFixture F;
	F.Row().Cooldown = 2.f;
	if (!TestTrue(TEXT("Aim"), F.Aim())) { return false; }
	F.TestWorld.Advance(0.8f);
	TestFalse(TEXT("No cooldown while aiming"), F.ASC.HasMatchingGameplayTag(Cooldown_Skill_E));
	F.CancelAim();
	TestFalse(TEXT("Cancel ends aiming"), F.Ability->IsActive());
	TestFalse(TEXT("Cancel starts no cooldown"), F.ASC.HasMatchingGameplayTag(Cooldown_Skill_E));
	if (!TestTrue(TEXT("Can aim again"), F.Aim())) { return false; }
	F.Confirm();
	TestTrue(TEXT("Confirm starts row cooldown"), F.ASC.HasMatchingGameplayTag(Cooldown_Skill_E));
	F.TestWorld.Advance(1.f);
	TestFalse(TEXT("Action finished"), F.Ability->IsActive());
	TestFalse(TEXT("Reactivation blocked"), F.ASC.TryActivateAbility(F.AbilityHandle));
	F.TestWorld.Advance(1.1f);
	TestFalse(TEXT("Row duration expired from confirmation"), F.ASC.HasMatchingGameplayTag(Cooldown_Skill_E));
	TestTrue(TEXT("Reactivation allowed"), F.Aim());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRSkillSnapshotTest, "ProjectR.Combat.Skill.ActivationSnapshot", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectRSkillSnapshotTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillTests;
	FFixture F;
	AProjectREnemy& Near = F.SpawnEnemy(FVector(150.f, 0.f, 0.f));
	AProjectREnemy& Far = F.SpawnEnemy(FVector(0.f, 400.f, 0.f));
	if (!TestTrue(TEXT("Start aiming"), F.Aim())) { return false; }
	F.Row().Damage = 7.f;
	F.Row().Cooldown = 2.f;
	F.Row().Range = 300.f;
	F.Row().SizeScale = 2.f;
	F.Row().Angle = 200.f;
	F.Confirm();
	F.Row().Damage = 1.f;
	F.Row().Cooldown = 0.f;
	F.Row().Range = 10.f;
	F.Row().SizeScale = 1.f;
	F.Row().Angle = 1.f;
	F.BeginWindow();
	TestEqual(TEXT("Damage uses row at confirmation"), FFixture::Health(Near), 93.f);
	TestEqual(TEXT("Area uses row at confirmation"), FFixture::Health(Far), 93.f);
	TestTrue(TEXT("Confirmed cooldown survives row edit"), F.ASC.HasMatchingGameplayTag(Cooldown_Skill_E));
	F.ASC.CancelAllAbilities();
	// A zero current duration must win over the inactive instance's old snapshot.
	TestTrue(TEXT("Inactive cooldown query reads current row"), F.Ability->GetCooldownTags()->IsEmpty());
	TestTrue(TEXT("Pre-activation check reads current row"), F.Aim());
	F.Confirm();
	F.BeginWindow();
	TestEqual(TEXT("Next cast reads current area"), FFixture::Health(Near), 93.f);
	TestEqual(TEXT("Next cast excludes far target"), FFixture::Health(Far), 93.f);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRSkillConfigurationTest, "ProjectR.Combat.Skill.Configuration", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRSkillConfigurationTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Empty"), TEXT("MissingRow"), TEXT("MissingTable"), TEXT("WrongStruct"), TEXT("ZeroRange"), TEXT("ZeroAngle"), TEXT("ZeroScale"), TEXT("ZeroDamage"), TEXT("NoPhysics")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRSkillConfigurationTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillTests;
	FFixture F(Parameters != TEXT("NoPhysics"));
	if (Parameters == TEXT("Empty")) { F.SetRow(nullptr, NAME_None); }
	if (Parameters == TEXT("MissingRow")) { F.SetRow(F.Table, TEXT("Missing")); }
	if (Parameters == TEXT("MissingTable")) { F.SetRow(nullptr, TEXT("Test")); }
	if (Parameters == TEXT("WrongStruct"))
	{
		UDataTable* Wrong = NewObject<UDataTable>(F.Ability);
		Wrong->RowStruct = FProjectRHitFeedbackRow::StaticStruct();
		F.SetRow(Wrong, TEXT("Test"));
	}
	if (Parameters == TEXT("ZeroRange")) { F.Row().Range = 0.f; }
	if (Parameters == TEXT("ZeroAngle")) { F.Row().Angle = 0.f; }
	if (Parameters == TEXT("ZeroScale")) { F.Row().SizeScale = 0.f; }
	if (Parameters == TEXT("ZeroDamage")) { F.Row().Damage = 0.f; }
	const bool bInvalid = Parameters == TEXT("MissingRow") || Parameters == TEXT("MissingTable") || Parameters == TEXT("WrongStruct");
	if (bInvalid) { AddExpectedError(TEXT("Skill row on"), EAutomationExpectedErrorFlags::Contains, 1); }
	FSkillWarningCounter Logs;
	AProjectREnemy& Target = F.SpawnEnemy(FVector(150.f, 0.f, 0.f));
	for (int32 Activation = 0; Activation < 2; ++Activation)
	{
		if (!TestTrue(TEXT("Activation succeeds without valid hit area"), F.Activate())) { return false; }
		F.BeginWindow();
		F.EndWindow();
		F.ASC.CancelAllAbilities();
	}
	TestEqual(TEXT("No damage"), FFixture::Health(Target), 100.f);
	TestEqual(TEXT("Only invalid handles warn, once per instance"), Logs.GetCount(), bInvalid ? 1 : 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRSkillCsvTest, "ProjectR.Combat.Skill.CsvImport", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectRSkillCsvTest::RunTest(const FString& Parameters)
{
	FString Csv;
	if (!TestTrue(TEXT("Read CSV"), FFileHelper::LoadFileToString(Csv, *FPaths::Combine(FPaths::ProjectDir(), TEXT("Data/Skill.csv"))))) { return false; }
	UDataTable* Table = NewObject<UDataTable>();
	Table->RowStruct = FProjectRSkillRow::StaticStruct();
	const TArray<FString> Problems = Table->CreateTableFromCSVString(Csv);
	for (const FString& Problem : Problems) { AddError(Problem); }
	TestEqual(TEXT("Import without problems"), Problems.Num(), 0);
	TestTrue(TEXT("Knight E row exists"), Table->GetRowNames().Contains(FName(TEXT("Knight_E"))));
	TestTrue(TEXT("Knight W row exists"), Table->GetRowNames().Contains(FName(TEXT("Knight_W"))));
	TestTrue(TEXT("Knight Q row exists"), Table->GetRowNames().Contains(FName(TEXT("Knight_Q"))));
	TestTrue(TEXT("Knight R row exists"), Table->GetRowNames().Contains(FName(TEXT("Knight_R"))));
	TestTrue(TEXT("Barbarian Q row exists"), Table->GetRowNames().Contains(FName(TEXT("Barbarian_Q"))));
	TestTrue(TEXT("Barbarian W row exists"), Table->GetRowNames().Contains(FName(TEXT("Barbarian_W"))));
	TestTrue(TEXT("Barbarian E row exists"), Table->GetRowNames().Contains(FName(TEXT("Barbarian_E"))));
	TestTrue(TEXT("Barbarian R row exists"), Table->GetRowNames().Contains(FName(TEXT("Barbarian_R"))));
	const FProjectRSkillRow* Row = Table->FindRow<FProjectRSkillRow>(TEXT("Knight_E"), TEXT("Test"), false);
	if (!TestNotNull(TEXT("Knight E imported"), Row)) { return false; }
	// Check validity, not exact numbers: tuning the CSV must not break this test.
	TestTrue(TEXT("Damage"), Row->Damage > 0.f);
	TestTrue(TEXT("Cooldown"), Row->Cooldown > 0.f);
	TestTrue(TEXT("Range"), Row->Range > 0.f);
	TestTrue(TEXT("Angle"), Row->Angle > 0.f && Row->Angle <= 360.f);
	TestTrue(TEXT("Size scale"), Row->SizeScale > 0.f);
	return true;
}

#endif
