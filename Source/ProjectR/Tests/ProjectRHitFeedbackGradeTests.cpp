#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include <atomic>
#include "AIController.h"
#include "AbilitySystem/Abilities/ProjectRAbility_BasicAttack.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "Animation/AnimMontage.h"
#include "Animation/ProjectRAnimNotifyState_HitWindow.h"
#include "Combat/ProjectRHitFeedback.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Enemy/ProjectREnemyData.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/FileHelper.h"
#include "Misc/OutputDevice.h"
#include "Misc/OutputDeviceRedirector.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "NiagaraSystem.h"
#include "ProjectRGameplayTags.h"
#include "Sound/SoundCue.h"
#include "Tests/Support/ProjectRTestCharacter.h"
#include "Tests/Support/ProjectRTestEnemy.h"
#include "Tests/Support/ProjectRTestWorld.h"
#include "UObject/UnrealType.h"

namespace ProjectRHitFeedbackGradeTests
{
using namespace ProjectRGameplayTags;

constexpr const TCHAR* SparkPath = TEXT("/Game/ProjectR/Vfx/NS_HitSpark.NS_HitSpark");
constexpr const TCHAR* ImpactPath = TEXT("/Game/ProjectR/Vfx/NS_HitImpact_Basic.NS_HitImpact_Basic");

FProjectRHitFeedbackRow MakeRow(float Stop, float Flash, const FLinearColor& Color, float Scale)
{
	FProjectRHitFeedbackRow Row;
	Row.HitStopTime = Stop;
	Row.FlashTime = Flash;
	Row.FlashColor = Color;
	Row.SparkScale = Scale;
	return Row;
}

struct FFeedbackLogs : FOutputDevice
{
	std::atomic<int32> Warnings{0};
	std::atomic<int32> Plays{0};
	std::atomic<int32> SparkLines{0};
	std::atomic<int32> Sparks{0};
	std::atomic<int32> Impacts{0};
	FFeedbackLogs() { GLog->Flush(); GLog->AddOutputDevice(this); }
	~FFeedbackLogs() { GLog->Flush(); GLog->RemoveOutputDevice(this); }
	int32 WarningCount() const { GLog->Flush(); return Warnings.load(); }
	int32 PlayCount() const { GLog->Flush(); return Plays.load(); }
	virtual void Serialize(const TCHAR* Message, ELogVerbosity::Type Verbosity, const FName& Category) override
	{
		if (Category == FName(TEXT("LogProjectRFeedback")))
		{
			// The automation framework lowers expected warnings to Verbose, so match the text instead.
			if (FCString::Strstr(Message, TEXT("Hit feedback on"))) { ++Warnings; }
			if (Verbosity == ELogVerbosity::Log) { ++Plays; }
			if (Verbosity == ELogVerbosity::Verbose && FCString::Strncmp(Message, TEXT("Spark on "), 9) == 0)
			{
				++SparkLines;
				if (FCString::Strstr(Message, TEXT(": system NS_HitSpark,"))) { ++Sparks; }
				if (FCString::Strstr(Message, TEXT(": system NS_HitImpact_Basic,"))) { ++Impacts; }
			}
		}
	}
};

struct FFixture
{
	FProjectRTestWorld TestWorld{true};
	UWorld& World = TestWorld.Get();
	AProjectRTestCharacter& Attacker;
	UAbilitySystemComponent& ASC;
	FGameplayAbilitySpecHandle AbilityHandle;
	UProjectRGameplayAbility* Ability = nullptr;
	UDataTable* Table = nullptr;
	UAnimMontage* Montage = nullptr;
	UProjectRAnimNotifyState_HitWindow* Notify = nullptr;

	explicit FFixture(bool bPlayer = false)
		: Attacker(*World.SpawnActor<AProjectRTestCharacter>()), ASC(*Attacker.GetAbilitySystemComponent())
	{
		Attacker.SetTestTeamId(FGenericTeamId(0));
		if (bPlayer)
		{
			APlayerController* PlayerController = World.SpawnActor<APlayerController>();
			// Without a local player, GAS refuses to activate locally predicted abilities.
			PlayerController->SetAsLocalPlayerController();
			PlayerController->Possess(&Attacker);
		}
		else { World.SpawnActor<AAIController>()->Possess(&Attacker); }
		AbilityHandle = ASC.GiveAbility(FGameplayAbilitySpec(UProjectRAbility_BasicAttack::StaticClass(), 1));
		Ability = CastChecked<UProjectRGameplayAbility>(ASC.FindAbilitySpecFromHandle(AbilityHandle)->GetPrimaryInstance());
		Table = NewObject<UDataTable>(Ability);
		Table->RowStruct = FProjectRHitFeedbackRow::StaticStruct();
		Table->AddRow(TEXT("Heavy"), MakeRow(0.08f, 0.10f, FLinearColor::White, 1.5f));
		Table->AddRow(TEXT("Light"), MakeRow(0.05f, 0.08f, FLinearColor::White, 1.f));
		Table->AddRow(TEXT("EnemyLight"), MakeRow(0.f, 0.10f, FLinearColor::Red, 1.f));
		SetFeedback(Table, TEXT("Heavy"));
	}

	~FFixture() { ASC.CancelAllAbilities(); }

	void SetFeedback(UDataTable* InTable, FName RowName)
	{
		FStructProperty* Property = FindFProperty<FStructProperty>(UProjectRGameplayAbility::StaticClass(), TEXT("HitFeedback"));
		check(Property);
		FDataTableRowHandle* Handle = Property->ContainerPtrToValuePtr<FDataTableRowHandle>(Ability);
		Handle->DataTable = InTable;
		Handle->RowName = RowName;
	}

	AProjectRTestEnemy& SpawnEnemy(FVector Location = FVector(120.f, 0.f, 0.f))
	{
		const FTransform Transform(Location);
		AProjectRTestEnemy* Enemy = World.SpawnActorDeferred<AProjectRTestEnemy>(AProjectRTestEnemy::StaticClass(),
			Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		check(Enemy);
		UProjectREnemyData* Data = NewObject<UProjectREnemyData>(Enemy);
		Data->MaxHealth = 100.f;
		Enemy->SetTestEnemyData(Data);
		Enemy->FinishSpawning(Transform);
		check(Enemy->GetController());
		return *Enemy;
	}

	bool Activate()
	{
		if (!ASC.TryActivateAbility(AbilityHandle)) { return false; }
		FObjectPropertyBase* Phase = FindFProperty<FObjectPropertyBase>(UProjectRGameplayAbility::StaticClass(), TEXT("ActionPhaseMontage"));
		check(Phase);
		Montage = NewObject<UAnimMontage>(Ability);
		Phase->SetObjectPropertyValue_InContainer(Ability, Montage);
		Notify = NewObject<UProjectRAnimNotifyState_HitWindow>(Ability);
		return true;
	}

	void Window()
	{
		Notify->NotifyBegin(Attacker.GetMesh(), Montage, 0.1f, FAnimNotifyEventReference());
		Notify->NotifyEnd(Attacker.GetMesh(), Montage, FAnimNotifyEventReference());
	}

	static float Health(const AProjectRCharacterBase& Target)
	{
		return Target.GetAbilitySystemComponent()->GetSetChecked<UProjectRAttributeSet>()->GetHealth();
	}
};

void CheckRow(FAutomationTestBase& Test, const FProjectRHitFeedbackRow& Actual, const FProjectRHitFeedbackRow& Expected)
{
	Test.TestEqual(TEXT("Hit stop"), Actual.HitStopTime, Expected.HitStopTime);
	Test.TestEqual(TEXT("Flash time"), Actual.FlashTime, Expected.FlashTime);
	Test.TestEqual(TEXT("Flash color"), Actual.FlashColor, Expected.FlashColor);
	Test.TestEqual(TEXT("Spark scale"), Actual.SparkScale, Expected.SparkScale);
	Test.TestTrue(TEXT("Hit sound matches row"), Actual.HitSound == Expected.HitSound);
	Test.TestTrue(TEXT("Spark system matches row"), Actual.SparkVfx == Expected.SparkVfx);
	Test.TestTrue(TEXT("Impact system matches row"), Actual.ImpactVfx == Expected.ImpactVfx);
	Test.TestEqual(TEXT("Impact scale"), Actual.ImpactScale, Expected.ImpactScale);
}
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRHitFeedbackTargetsTest, "ProjectR.Combat.HitFeedbackGrade.Targets", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRHitFeedbackTargetsTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("One"), TEXT("Three"), TEXT("TwoColliders")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRHitFeedbackTargetsTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHitFeedbackGradeTests;
	FFixture F;
	TArray<AProjectRTestEnemy*> Targets;
	Targets.Add(&F.SpawnEnemy(FVector(120.f, -40.f, 0.f)));
	if (Parameters == TEXT("Three"))
	{
		Targets.Add(&F.SpawnEnemy(FVector(120.f, 0.f, 0.f)));
		Targets.Add(&F.SpawnEnemy(FVector(120.f, 40.f, 0.f)));
	}
	if (Parameters == TEXT("TwoColliders"))
	{
		USphereComponent* Extra = NewObject<USphereComponent>(Targets[0]);
		Targets[0]->AddInstanceComponent(Extra);
		Extra->SetupAttachment(Targets[0]->GetRootComponent());
		Extra->SetSphereRadius(20.f);
		Extra->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Extra->SetCollisionObjectType(ECC_Pawn);
		Extra->SetCollisionResponseToAllChannels(ECR_Overlap);
		Extra->RegisterComponent();
		TArray<FHitResult> Hits;
		FCollisionObjectQueryParams Objects;
		Objects.AddObjectTypesToQuery(ECC_Pawn);
		F.World.SweepMultiByObjectType(Hits, FVector::ZeroVector, FVector(150.f, 0.f, 0.f), FQuat::Identity,
			Objects, FCollisionShape::MakeSphere(60.f), FCollisionQueryParams(SCENE_QUERY_STAT(ProjectRFeedbackTest), false, &F.Attacker));
		int32 ColliderHits = 0;
		for (const FHitResult& Hit : Hits) { if (Hit.GetActor() == Targets[0]) { ++ColliderHits; } }
		TestTrue(TEXT("Fixture hits both colliders"), ColliderHits >= 2);
	}
	TArray<FDelegateHandle> Handles;
	for (AProjectRTestEnemy* Target : Targets)
	{
		const UProjectRAttributeSet* Attributes = Target->GetAbilitySystemComponent()->GetSetChecked<UProjectRAttributeSet>();
		Handles.Add(const_cast<UProjectRAttributeSet*>(Attributes)->OnDamageApplied.AddLambda([&](float Damage, bool)
		{
			for (const AProjectRTestEnemy* Other : Targets)
			{
				TestEqual(TEXT("All damage precedes feedback"), Other->HitFeedbackCount, 0);
			}
		}));
	}
	if (!TestTrue(TEXT("Activated"), F.Activate())) { return false; }
	FFeedbackLogs Logs;
	F.Window();
	for (int32 Index = 0; Index < Targets.Num(); ++Index)
	{
		AProjectRTestEnemy* Target = Targets[Index];
		const UProjectRAttributeSet* Attributes = Target->GetAbilitySystemComponent()->GetSetChecked<UProjectRAttributeSet>();
		const_cast<UProjectRAttributeSet*>(Attributes)->OnDamageApplied.Remove(Handles[Index]);
		TestEqual(TEXT("One feedback per target"), Target->HitFeedbackCount, 1);
		TestEqual(TEXT("Damage preserved"), FFixture::Health(*Target), 90.f);
		TestTrue(TEXT("Attacker retained"), Target->LastHitFeedbackAttacker.Get() == &F.Attacker);
		TestTrue(TEXT("Each target retains its own hit"), Target->LastHit.GetActor() == Target);
		CheckRow(*this, Target->LastHitFeedback, MakeRow(0.08f, 0.10f, FLinearColor::White, 1.5f));
	}
	TestEqual(TEXT("One per-attack log for whole window"), Logs.PlayCount(), 1);
	F.Window();
	for (const AProjectRTestEnemy* Target : Targets)
	{
		TestEqual(TEXT("Second window gives one more call"), Target->HitFeedbackCount, 2);
	}
	TestEqual(TEXT("Two windows give two attack logs"), Logs.PlayCount(), 2);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRHitFeedbackFilterTest, "ProjectR.Combat.HitFeedbackGrade.Filter", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRHitFeedbackFilterTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Miss"), TEXT("Dodge"), TEXT("Invincible"), TEXT("SameTeam"),
		TEXT("SuperArmor"), TEXT("Lethal"), TEXT("Mixed")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRHitFeedbackFilterTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHitFeedbackGradeTests;
	FFixture F;
	AProjectRTestEnemy& Target = F.SpawnEnemy(Parameters == TEXT("Miss") ? FVector(400.f, 0.f, 0.f) : FVector(120.f, -40.f, 0.f));
	UAbilitySystemComponent* TargetASC = Target.GetAbilitySystemComponent();
	if (Parameters == TEXT("Dodge") || Parameters == TEXT("Mixed")) { TargetASC->AddLooseGameplayTag(State_Dodge); }
	if (Parameters == TEXT("Invincible")) { TargetASC->AddLooseGameplayTag(Status_Invincible); }
	if (Parameters == TEXT("SuperArmor")) { TargetASC->AddLooseGameplayTag(Status_SuperArmor); }
	if (Parameters == TEXT("SameTeam"))
	{
		FStructProperty* Team = FindFProperty<FStructProperty>(AProjectRCharacterBase::StaticClass(), TEXT("TeamId"));
		check(Team);
		*Team->ContainerPtrToValuePtr<FGenericTeamId>(&Target) = FGenericTeamId(0);
	}
	if (Parameters == TEXT("Lethal")) { TargetASC->SetNumericAttributeBase(UProjectRAttributeSet::GetHealthAttribute(), 10.f); }
	AProjectRTestEnemy* Other = Parameters == TEXT("Mixed") ? &F.SpawnEnemy(FVector(120.f, 40.f, 0.f)) : nullptr;
	const bool bFeedback = Parameters == TEXT("SuperArmor") || Parameters == TEXT("Lethal");
	if (!bFeedback && !Other) { F.SetFeedback(nullptr, NAME_None); }
	if (!TestTrue(TEXT("Activated"), F.Activate())) { return false; }
	FFeedbackLogs Logs;
	F.Window();
	TestEqual(TEXT("Only successfully damaged valid targets receive feedback"), Target.HitFeedbackCount, bFeedback ? 1 : 0);
	if (bFeedback)
	{
		CheckRow(*this, Target.LastHitFeedback, MakeRow(0.08f, 0.10f, FLinearColor::White, 1.5f));
		TestTrue(TEXT("Attacker retained"), Target.LastHitFeedbackAttacker.Get() == &F.Attacker);
	}
	if (Parameters == TEXT("Lethal"))
	{
		TestTrue(TEXT("Target died before feedback"), Target.IsDead());
		TestEqual(TEXT("Health reaches zero"), FFixture::Health(Target), 0.f);
	}
	else
	{
		TestEqual(TEXT("Damage filter preserved"), FFixture::Health(Target), bFeedback ? 90.f : 100.f);
	}
	if (Other)
	{
		TestEqual(TEXT("Mixed window damages other target"), FFixture::Health(*Other), 90.f);
		TestEqual(TEXT("Only other target gets feedback"), Other->HitFeedbackCount, 1);
		TestTrue(TEXT("Mixed window retains attacker"), Other->LastHitFeedbackAttacker.Get() == &F.Attacker);
	}
	TestEqual(TEXT("Empty damaged list never looks up missing table"), Logs.WarningCount(), 0);
	TestEqual(TEXT("Only nonempty valid hit windows log feedback"), Logs.PlayCount(), bFeedback || Other ? 1 : 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRHitFeedbackDestroyedTest, "ProjectR.Combat.HitFeedbackGrade.DestroyedDuringDamage", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRHitFeedbackDestroyedTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHitFeedbackGradeTests;
	FFixture F;
	AProjectRTestEnemy* Targets[] = {&F.SpawnEnemy(FVector(120.f, -40.f, 0.f)), &F.SpawnEnemy(FVector(120.f, 40.f, 0.f))};
	AProjectRTestEnemy* FirstDamaged = nullptr;
	FDelegateHandle Handles[2];
	for (int32 Index = 0; Index < 2; ++Index)
	{
		AProjectRTestEnemy* Target = Targets[Index];
		UProjectRAttributeSet* Attributes = const_cast<UProjectRAttributeSet*>(Target->GetAbilitySystemComponent()->GetSetChecked<UProjectRAttributeSet>());
		Handles[Index] = Attributes->OnDamageApplied.AddLambda([&, Target](float Damage, bool)
		{
			// Whichever target is processed second destroys the one already in the feedback list.
			if (FirstDamaged) { FirstDamaged->Destroy(); }
			else { FirstDamaged = Target; }
		});
	}
	if (!TestTrue(TEXT("Activated"), F.Activate())) { return false; }
	F.Window();
	if (!TestNotNull(TEXT("Damage callback ran"), FirstDamaged)) { return false; }
	TestFalse(TEXT("Earlier damaged target was destroyed"), IsValid(FirstDamaged));
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const UProjectRAttributeSet* Attributes = Targets[Index]->GetAbilitySystemComponent()->GetSetChecked<UProjectRAttributeSet>();
		const_cast<UProjectRAttributeSet*>(Attributes)->OnDamageApplied.Remove(Handles[Index]);
		TestEqual(TEXT("Destroyed target skipped; surviving target called once"), Targets[Index]->HitFeedbackCount, Targets[Index] == FirstDamaged ? 0 : 1);
	}
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRHitFeedbackLookupTest, "ProjectR.Combat.HitFeedbackGrade.Lookup", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRHitFeedbackLookupTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("AIEmpty"), TEXT("AIUnknown"), TEXT("PlayerEmpty"), TEXT("PlayerUnknown"),
		TEXT("NoTable"), TEXT("WrongStruct"), TEXT("MissingFallback")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRHitFeedbackLookupTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHitFeedbackGradeTests;
	const bool bPlayer = Parameters.StartsWith(TEXT("Player"));
	FFixture F(bPlayer);
	AProjectRTestEnemy& Target = F.SpawnEnemy();
	const bool bNoFeedback = Parameters == TEXT("NoTable") || Parameters == TEXT("WrongStruct") || Parameters == TEXT("MissingFallback");
	if (Parameters == TEXT("NoTable")) { F.SetFeedback(nullptr, TEXT("Heavy")); }
	else if (Parameters == TEXT("WrongStruct"))
	{
		UDataTable* Wrong = NewObject<UDataTable>(F.Ability);
		Wrong->RowStruct = FTableRowBase::StaticStruct();
		F.SetFeedback(Wrong, TEXT("Heavy"));
	}
	else
	{
		if (Parameters == TEXT("MissingFallback")) { F.Table->RemoveRow(TEXT("EnemyLight")); }
		F.SetFeedback(F.Table, Parameters.EndsWith(TEXT("Empty")) ? NAME_None : FName(TEXT("Unknown")));
	}
	AddExpectedError(TEXT("Hit feedback on"), EAutomationExpectedErrorFlags::Contains, 1);
	if (!TestTrue(TEXT("Activated"), F.Activate())) { return false; }
	FFeedbackLogs Logs;
	F.Window();
	TestEqual(TEXT("Damage applied despite configuration"), FFixture::Health(Target), 90.f);
	TestEqual(TEXT("First window calls valid fallback only"), Target.HitFeedbackCount, bNoFeedback ? 0 : 1);
	if (!bNoFeedback)
	{
		CheckRow(*this, Target.LastHitFeedback, bPlayer ? MakeRow(0.05f, 0.08f, FLinearColor::White, 1.f)
			: MakeRow(0.f, 0.10f, FLinearColor::Red, 1.f));
		TestTrue(TEXT("Fallback retains attacker"), Target.LastHitFeedbackAttacker.Get() == &F.Attacker);
	}
	F.Window();
	TestEqual(TEXT("Second window still applies damage"), FFixture::Health(Target), 80.f);
	TestEqual(TEXT("One call per successful window"), Target.HitFeedbackCount, bNoFeedback ? 0 : 2);
	TestEqual(TEXT("Warning once across two windows"), Logs.WarningCount(), 1);
	// Also exercise ResetRuntimeState: configuration warnings belong to the instance.
	F.ASC.CancelAllAbilities();
	if (!TestTrue(TEXT("Reactivated same instance"), F.Activate())) { return false; }
	F.Window();
	TestEqual(TEXT("Warning persists across activation reset"), Logs.WarningCount(), 1);
	TestEqual(TEXT("Reactivation preserves feedback behavior"), Target.HitFeedbackCount, bNoFeedback ? 0 : 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRHitFeedbackDirectDamageTest, "ProjectR.Combat.HitFeedbackGrade.DirectDamage", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRHitFeedbackDirectDamageTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHitFeedbackGradeTests;
	FFixture F;
	F.ASC.ClearAbility(F.AbilityHandle);
	TestEqual(TEXT("No attack ability granted"), F.ASC.GetActivatableAbilities().Num(), 0);
	AProjectRTestEnemy& Target = F.SpawnEnemy();
	FGameplayEffectSpecHandle Spec = F.ASC.MakeOutgoingSpec(UProjectRGameplayEffect_Damage::StaticClass(), 1.f, F.ASC.MakeEffectContext());
	if (!TestTrue(TEXT("Damage spec created"), Spec.IsValid())) { return false; }
	Spec.Data->SetSetByCallerMagnitude(SetByCaller_Damage, 10.f);
	FFeedbackLogs Logs;
	const FActiveGameplayEffectHandle Applied = F.ASC.ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), Target.GetAbilitySystemComponent());
	TestTrue(TEXT("Direct damage applied"), Applied.WasSuccessfullyApplied());
	TestEqual(TEXT("Direct health change"), FFixture::Health(Target), 90.f);
	TestEqual(TEXT("Direct damage has no feedback"), Target.HitFeedbackCount, 0);
	TestEqual(TEXT("No lookup warning"), Logs.WarningCount(), 0);
	TestEqual(TEXT("No feedback log"), Logs.PlayCount(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRHitFeedbackImpactTest, "ProjectR.Combat.HitFeedbackGrade.Impact", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRHitFeedbackImpactTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHitFeedbackGradeTests;
	FFixture F;
	AProjectRTestEnemy& Target = F.SpawnEnemy();
	FProjectRHitFeedbackRow Row;
	Row.SparkVfx = LoadObject<UNiagaraSystem>(nullptr, SparkPath);
	UNiagaraSystem* Impact = LoadObject<UNiagaraSystem>(nullptr, ImpactPath);
	if (!TestNotNull(TEXT("Spark loads"), Row.SparkVfx.Get()) || !TestNotNull(TEXT("Impact loads"), Impact)) { return false; }

	const auto PreviousVerbosity = LogProjectRFeedback.GetVerbosity();
	ON_SCOPE_EXIT { LogProjectRFeedback.SetVerbosity(PreviousVerbosity); };
	LogProjectRFeedback.SetVerbosity(ELogVerbosity::Verbose);
	auto CheckHit = [&](const TCHAR* Case, int32 ExpectedImpacts)
	{
		FFeedbackLogs Logs;
		Target.ReceiveHitFeedback(Row, &F.Attacker, FHitResult());
		GLog->Flush();
		TestEqual(FString::Printf(TEXT("%s: total effects"), Case), Logs.SparkLines.load(), 1 + ExpectedImpacts);
		TestEqual(FString::Printf(TEXT("%s: spark count"), Case), Logs.Sparks.load(), 1);
		TestEqual(FString::Printf(TEXT("%s: impact count"), Case), Logs.Impacts.load(), ExpectedImpacts);
	};

	CheckHit(TEXT("Spark only"), 0);
	Row.ImpactVfx = Impact;
	CheckHit(TEXT("Spark and impact"), 1);
	Target.GetAbilitySystemComponent()->AddLooseGameplayTag(Status_SuperArmor);
	TestTrue(TEXT("Target has super armor"), Target.GetAbilitySystemComponent()->HasMatchingGameplayTag(Status_SuperArmor));
	CheckHit(TEXT("Super armor"), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRHitFeedbackCsvTest, "ProjectR.Combat.HitFeedbackGrade.CsvImport", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRHitFeedbackCsvTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHitFeedbackGradeTests;
	FString Csv;
	if (!TestTrue(TEXT("Read project CSV"), FFileHelper::LoadFileToString(Csv, *FPaths::Combine(FPaths::ProjectDir(), TEXT("Data/HitFeedback.csv"))))) { return false; }
	UDataTable* Table = NewObject<UDataTable>();
	Table->RowStruct = FProjectRHitFeedbackRow::StaticStruct();
	const TArray<FString> Problems = Table->CreateTableFromCSVString(Csv);
	for (const FString& Problem : Problems) { AddError(Problem); }
	TestEqual(TEXT("Imports without problems"), Problems.Num(), 0);
	TestEqual(TEXT("Exactly five grades"), Table->GetRowNames().Num(), 5);
	const FName Names[] = {TEXT("Light"), TEXT("Heavy"), TEXT("Ultimate"), TEXT("EnemyLight"), TEXT("EnemyHeavy")};
	const FProjectRHitFeedbackRow Rows[] = {
		MakeRow(0.05f, 0.21f, FLinearColor(3.f, 3.f, 3.f), 2.f), MakeRow(0.08f, 0.10f, FLinearColor::White, 1.5f),
		MakeRow(0.12f, 0.12f, FLinearColor::White, 2.f), MakeRow(0.f, 0.21f, FLinearColor::Red, 1.5f),
		MakeRow(0.f, 0.15f, FLinearColor::Red, 1.5f)};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Names); ++Index)
	{
		const FProjectRHitFeedbackRow* Row = Table->FindRow<FProjectRHitFeedbackRow>(Names[Index], TEXT("Test"), false);
		if (TestNotNull(*Names[Index].ToString(), Row))
		{
			FProjectRHitFeedbackRow Expected = Rows[Index];
			if (Names[Index] == ProjectRHitFeedback::Light)
			{
				Expected.HitSound = LoadObject<USoundCue>(nullptr, TEXT("/Game/ProjectR/Sounds/Combat/Cues/SC_Hit_Light.SC_Hit_Light"));
				TestNotNull(TEXT("Required light hit cue loads"), Expected.HitSound.Get());
			}
			else if (Names[Index] == TEXT("Heavy"))
			{
				Expected.HitSound = LoadObject<USoundCue>(nullptr, TEXT("/Game/ProjectR/Sounds/Combat/Cues/SC_Hit_Heavy.SC_Hit_Heavy"));
				TestNotNull(TEXT("Required heavy hit cue loads"), Expected.HitSound.Get());
			}
			else if (Names[Index] == TEXT("Ultimate"))
			{
				Expected.HitSound = LoadObject<USoundCue>(nullptr, TEXT("/Game/ProjectR/Sounds/Combat/Cues/SC_Hit_Ultimate.SC_Hit_Ultimate"));
				TestNotNull(TEXT("Required ultimate hit cue loads"), Expected.HitSound.Get());
			}
			else if (Names[Index] == ProjectRHitFeedback::EnemyLight)
			{
				Expected.HitSound = LoadObject<USoundCue>(nullptr, TEXT("/Game/ProjectR/Sounds/Combat/Cues/SC_PlayerHit_Light.SC_PlayerHit_Light"));
				TestNotNull(TEXT("Required player hit cue loads"), Expected.HitSound.Get());
			}
			Expected.SparkVfx = LoadObject<UNiagaraSystem>(nullptr, SparkPath);
			TestNotNull(TEXT("Required spark asset loads"), Expected.SparkVfx.Get());
			if (Names[Index] == TEXT("Heavy") || Names[Index] == TEXT("Ultimate"))
			{
				Expected.ImpactVfx = LoadObject<UNiagaraSystem>(nullptr, ImpactPath);
				Expected.ImpactScale = Names[Index] == TEXT("Ultimate") ? 1.5f : 1.f;
				TestNotNull(TEXT("Required impact asset loads"), Expected.ImpactVfx.Get());
				TestEqual(TEXT("CSV impact asset path"), GetPathNameSafe(Row->ImpactVfx.Get()), FString(ImpactPath));
			}
			else
			{
				TestNull(TEXT("Grade has no impact system"), Row->ImpactVfx.Get());
			}
			CheckRow(*this, *Row, Expected);
			TestEqual(TEXT("CSV spark asset path"), GetPathNameSafe(Row->SparkVfx.Get()), FString(SparkPath));
		}
	}
	return true;
}
#endif
