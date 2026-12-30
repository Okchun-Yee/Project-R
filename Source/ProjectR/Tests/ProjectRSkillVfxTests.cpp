#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include <atomic>
#include "AIController.h"
#include "Animation/AnimMontage.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "AbilitySystem/Abilities/ProjectRAbility_Dodge.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "AbilitySystem/ProjectRAbilitySet.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "Combat/ProjectRHitFeedback.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/OutputDevice.h"
#include "Misc/OutputDeviceRedirector.h"
#include "NiagaraComponent.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestCharacter.h"
#include "Tests/Support/ProjectRTestSkills.h"
#include "Tests/Support/ProjectRTestWorld.h"
#include "UObject/UnrealType.h"

namespace ProjectRSkillVfxTests
{
using namespace ProjectRGameplayTags;

void SetFloat(UObject* Object, const TCHAR* Name, float Value)
{
	FindFProperty<FFloatProperty>(Object->GetClass(), Name)->SetPropertyValue_InContainer(Object, Value);
}

FObjectPropertyBase* CastComponentProperty()
{
	return FindFProperty<FObjectPropertyBase>(UProjectRAbility_Skill::StaticClass(), TEXT("ActiveCastVfx"));
}

template <typename TSkill = UProjectRAbility_Vfx_Test>
struct TFixture
{
	FProjectRTestWorld TestWorld{true};
	AProjectRTestCharacter* Character;
	UProjectRAbilitySystemComponent* ASC;
	TSkill* Skill;
	UDataTable* Table;
	FGameplayAbilitySpecHandle Handle;

	TFixture()
	{
		Character = Spawn(FVector::ZeroVector, 0);
		ASC = CastChecked<UProjectRAbilitySystemComponent>(Character->GetAbilitySystemComponent());
		auto* Set = NewObject<UProjectRAbilitySet>(Character);
		Set->Abilities = {{TSkill::StaticClass(), Event_Input_Skill_E},
			{UProjectRAbility_Dodge::StaticClass(), Event_Input_Dodge}};
		Set->GiveToAbilitySystem(*ASC);
		auto* Spec = ASC->FindAbilitySpecFromClass(TSkill::StaticClass());
		Handle = Spec->Handle;
		Skill = CastChecked<TSkill>(Spec->GetPrimaryInstance());
		Table = NewObject<UDataTable>(Skill);
		Table->RowStruct = FProjectRSkillRow::StaticStruct();
		FProjectRSkillRow Values;
		Values.Damage = 15.f;
		Values.Cooldown = 0.f;
		Values.Range = 600.f;
		Values.SizeScale = 1.f;
		Table->AddRow(TEXT("Test"), Values);
		auto* Row = FindFProperty<FStructProperty>(Skill->GetClass(), TEXT("SkillRow"))->ContainerPtrToValuePtr<FDataTableRowHandle>(Skill);
		Row->DataTable = Table;
		Row->RowName = TEXT("Test");
		*FindFProperty<FStructProperty>(Skill->GetClass(), TEXT("CooldownTag"))->ContainerPtrToValuePtr<FGameplayTag>(Skill) = Cooldown_Skill_E;
		// Keep hit feedback valid and inert; these tests observe VFX ordering, not hit stop.
		auto* Feedback = NewObject<UDataTable>(Skill);
		Feedback->RowStruct = FProjectRHitFeedbackRow::StaticStruct();
		Feedback->AddRow(TEXT("Test"), FProjectRHitFeedbackRow());
		auto* FeedbackRow = FindFProperty<FStructProperty>(Skill->GetClass(), TEXT("HitFeedback"))->ContainerPtrToValuePtr<FDataTableRowHandle>(Skill);
		FeedbackRow->DataTable = Feedback;
		FeedbackRow->RowName = TEXT("Test");
		SetFloat(Skill, TEXT("CastDuration"), 2.f);
		TestWorld.Advance(0.01f);
	}

	~TFixture() { ASC->CancelAllAbilities(); }

	AProjectRTestCharacter* Spawn(FVector Location, uint8 Team = 1)
	{
		const FTransform Transform(Location);
		auto* Result = TestWorld.Get().SpawnActorDeferred<AProjectRTestCharacter>(
			AProjectRTestCharacter::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		Result->AutoPossessAI = EAutoPossessAI::Disabled;
		FindFProperty<FObjectPropertyBase>(Result->GetClass(), TEXT("StartupAbilitySet"))->SetObjectPropertyValue_InContainer(
			Result, NewObject<UProjectRAbilitySet>(Result));
		Result->FinishSpawning(Transform);
		Result->SetTestTeamId(FGenericTeamId(Team));
		TestWorld.Get().SpawnActor<AAIController>()->Possess(Result);
		// Mapless worlds do not dispatch BeginPlay; components need it to tick.
		if (!Result->HasActorBegunPlay()) { Result->DispatchBeginPlay(); }
		Result->GetCharacterMovement()->GravityScale = 0.f;
		Result->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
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

	void BeginHitWindow()
	{
		// Give the fallback phase a matching montage identity for the gameplay event.
		auto* Montage = NewObject<UAnimMontage>(Skill);
		FindFProperty<FObjectPropertyBase>(Skill->GetClass(), TEXT("ActionPhaseMontage"))->SetObjectPropertyValue_InContainer(Skill, Montage);
		FGameplayEventData Payload;
		Payload.EventTag = Event_Montage_HitWindowBegin;
		Payload.OptionalObject = Montage;
		ASC->HandleGameplayEvent(Payload.EventTag, &Payload);
	}

	void Start(FVector Offset = FVector(600.f, 0.f, 0.f))
	{
		Send(Event_Input_Skill_E);
		Send(Event_Input_Confirm, Character->GetActorLocation() + Offset);
	}

	FProjectRSkillRow& Row() { return *Table->FindRow<FProjectRSkillRow>(TEXT("Test"), TEXT("Test")); }

	void Modifier(EProjectRSkillStat Stat, float Percent = 1.f)
	{
		auto* Component = Character->FindComponentByClass<UProjectRSkillModifierComponent>();
		if (!Component)
		{
			Component = NewObject<UProjectRSkillModifierComponent>(Character);
			Character->AddInstanceComponent(Component);
			Component->RegisterComponent();
		}
		FProjectRSkillModifier Modifier;
		Modifier.TargetSkillID = TEXT("Test");
		Modifier.Changes.Add({Stat, 0.f, Percent});
		Component->AddModifier(Modifier);
	}

	UNiagaraComponent* InjectCast()
	{
		auto* Component = NewObject<UNiagaraComponent>(Character);
		Character->AddInstanceComponent(Component);
		Component->RegisterComponent();
		CastComponentProperty()->SetObjectPropertyValue_InContainer(Skill, Component);
		return Component;
	}

	void Damage(float Amount)
	{
		FGameplayEffectSpec Spec(GetDefault<UProjectRGameplayEffect_Damage>(), ASC->MakeEffectContext(), 1.f);
		Spec.SetSetByCallerMagnitude(SetByCaller_Damage, Amount);
		ASC->ApplyGameplayEffectSpecToSelf(Spec);
	}

	void AddFloor()
	{
		auto* Actor = TestWorld.Get().SpawnActor<AActor>();
		auto* Box = NewObject<UBoxComponent>(Actor);
		Actor->SetRootComponent(Box);
		Actor->AddInstanceComponent(Box);
		Box->SetBoxExtent(FVector(3000.f, 3000.f, 10.f));
		Box->SetCollisionObjectType(ECC_WorldStatic);
		Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Box->SetCollisionResponseToAllChannels(ECR_Block);
		Box->RegisterComponent();
		Actor->SetActorLocation(FVector(500.f, 0.f, -Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 12.f));
		Character->GetCharacterMovement()->GravityScale = 1.f;
		Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		TestWorld.Advance(0.05f);
	}

	static float Health(AProjectRTestCharacter* Target)
	{
		return Target->GetAbilitySystemComponent()->GetSetChecked<UProjectRAttributeSet>()->GetHealth();
	}
};

struct FWarningCounter : FOutputDevice
{
	std::atomic<int32> Count{0};
	FWarningCounter() { GLog->Flush(); GLog->AddOutputDevice(this); }
	~FWarningCounter() { GLog->Flush(); GLog->RemoveOutputDevice(this); }
	int32 GetCount() const { GLog->Flush(); return Count.load(std::memory_order_relaxed); }
	virtual void Serialize(const TCHAR*, ELogVerbosity::Type Verbosity, const FName&) override
	{
		if (Verbosity == ELogVerbosity::Warning || Verbosity == ELogVerbosity::Error)
		{
			Count.fetch_add(1, std::memory_order_relaxed);
		}
	}
};
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRSkillVfxConfirmTest, "ProjectR.Combat.SkillVfx.Confirm", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRSkillVfxConfirmTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Confirmed"), TEXT("AimCanceled"), TEXT("CommitFailed"), TEXT("SelfCast")};
	Names.Append(Cases); Commands.Append(Cases);
}
bool FProjectRSkillVfxConfirmTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillVfxTests;
	TFixture<> F;
	if (Parameters == TEXT("SelfCast"))
	{
		FindFProperty<FBoolProperty>(F.Skill->GetClass(), TEXT("bCastOnActivate"))->SetPropertyValue_InContainer(F.Skill, true);
		F.Send(Event_Input_Skill_E);
	}
	else
	{
		F.Send(Event_Input_Skill_E);
		TestTrue(TEXT("Aiming is active"), F.Skill->IsActive());
		TestEqual(TEXT("No cast while aiming"), F.Skill->Vfx.CastScales.Num(), 0);
		if (Parameters == TEXT("AimCanceled")) { F.Send(Event_Input_Cancel); }
		else
		{
			if (Parameters == TEXT("CommitFailed"))
			{
				F.Row().Cooldown = 5.f;
				F.ASC->AddLooseGameplayTag(Cooldown_Skill_E);
				AddExpectedError(TEXT("Ability failed ProjectRAbility_Vfx_Test: Commit failed"), EAutomationExpectedErrorFlags::Contains, 1);
			}
			F.Send(Event_Input_Confirm);
		}
	}
	const bool bCast = Parameters == TEXT("Confirmed") || Parameters == TEXT("SelfCast");
	TestEqual(TEXT("Only successful confirmation plays cast effect"), F.Skill->Vfx.CastScales.Num(), bCast ? 1 : 0);
	TestEqual(TEXT("Ability remains active only for committed casts"), F.Skill->IsActive(), bCast);
	if (bCast)
	{
		const auto& Calls = F.Skill->Vfx.Calls;
		TestTrue(TEXT("Confirm hook precedes cast, cast precedes action"), Calls.IndexOfByKey(FName(TEXT("Confirmed"))) < Calls.IndexOfByKey(FName(TEXT("Cast")))
			&& Calls.IndexOfByKey(FName(TEXT("Cast"))) < Calls.IndexOfByKey(FName(TEXT("Action"))));
		F.Send(Event_Input_Confirm);
		TestEqual(TEXT("Repeated confirm cannot replay effect"), F.Skill->Vfx.CastScales.Num(), 1);
	}
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRSkillVfxCleanupTest, "ProjectR.Combat.SkillVfx.Cleanup", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRSkillVfxCleanupTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Finish"), TEXT("Dodge"), TEXT("Death"), TEXT("Remove"), TEXT("DestroyedComponent"), TEXT("Reset")};
	Names.Append(Cases); Commands.Append(Cases);
}
bool FProjectRSkillVfxCleanupTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillVfxTests;
	TFixture<> F;
	if (!TestNotNull(TEXT("Cast component property"), CastComponentProperty())) { return false; }
	if (Parameters == TEXT("Reset")) { F.Modifier(EProjectRSkillStat::SizeScale); }
	F.Start();
	UNiagaraComponent* Component = F.InjectCast();
	const int32 Stops = F.Skill->Vfx.StopScales.Num();
	if (Parameters == TEXT("Dodge")) { F.Send(Event_Input_Dodge); }
	else if (Parameters == TEXT("Death")) { F.Damage(1000.f); }
	else if (Parameters == TEXT("Remove")) { F.ASC->ClearAbility(F.Handle); }
	else if (Parameters == TEXT("DestroyedComponent"))
	{
		Component->DestroyComponent();
		F.ASC->CancelAbilityHandle(F.Handle);
	}
	else if (Parameters == TEXT("Reset"))
	{
		TestEqual(TEXT("Confirmed scale before reset"), F.Skill->TestEffectScale(), 2.f);
		F.ASC->CancelAbilityHandle(F.Handle);
		// Inject after the end to exercise the next activation's reset independently.
		Component = F.InjectCast();
		F.Send(Event_Input_Skill_E);
		TestEqual(TEXT("Reset restores effect scale"), F.Skill->TestEffectScale(), 1.f);
	}
	else { F.TestWorld.Advance(2.1f); }
	TestTrue(TEXT("End/reset calls stop"), F.Skill->Vfx.StopScales.Num() > Stops);
	TestNull(TEXT("Stored cast component cleared"), CastComponentProperty()->GetObjectPropertyValue_InContainer(F.Skill));
	TestFalse(TEXT("Component inactive after cleanup"), Component->IsActive());
	if (Parameters != TEXT("Reset")) { TestFalse(TEXT("Ability ended"), F.Skill->IsActive()); }
	F.Skill->TestStopCastVfx();
	F.Skill->TestStopCastVfx();
	TestNull(TEXT("Repeated stop is safe"), CastComponentProperty()->GetObjectPropertyValue_InContainer(F.Skill));
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRSkillVfxChargeTest, "ProjectR.Combat.SkillVfx.Charge", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRSkillVfxChargeTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Contact"), TEXT("ImmediateContact")};
	Names.Append(Cases); Commands.Append(Cases);
}
bool FProjectRSkillVfxChargeTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillVfxTests;
	TFixture<UProjectRAbility_ChargeVfx_Test> F;
	const bool bImmediate = Parameters == TEXT("ImmediateContact");
	auto* Target = F.Spawn(FVector(bImmediate ? 70.f : 300.f, 0.f, 0.f));
	F.Start();
	if (!bImmediate)
	{
		TestEqual(TEXT("No contact at start"), F.Health(Target), 100.f);
		auto* Component = F.InjectCast();
		F.TestWorld.Advance(0.3f);
		TestNull(TEXT("Contact clears cast reference"), CastComponentProperty()->GetObjectPropertyValue_InContainer(F.Skill));
		TestFalse(TEXT("Contact deactivates component"), Component->IsActive());
	}
	TestEqual(TEXT("Contact actually happened"), F.Health(Target), 85.f);
	TestTrue(TEXT("Contact leaves action phase active"), F.Skill->IsActive());
	TestEqual(TEXT("Cast played once before contact"), F.Skill->Vfx.CastScales.Num(), 1);
	const auto& Calls = F.Skill->Vfx.Calls;
	TestTrue(TEXT("Contact stops effect after action starts, including initial contact"), Calls.Last() == FName(TEXT("Stop"))
		&& Calls.IndexOfByKey(FName(TEXT("Cast"))) < Calls.IndexOfByKey(FName(TEXT("Action"))));
	TestEqual(TEXT("Charge has no impact effect"), F.Skill->Vfx.ImpactLocations.Num(), 0);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRSkillVfxLeapTest, "ProjectR.Combat.SkillVfx.Leap", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRSkillVfxLeapTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("WithTarget"), TEXT("WithoutTarget"), TEXT("Dodge"), TEXT("Timeout")};
	Names.Append(Cases); Commands.Append(Cases);
}
bool FProjectRSkillVfxLeapTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillVfxTests;
	TFixture<UProjectRAbility_LeapVfx_Test> F;
	const bool bTimeout = Parameters == TEXT("Timeout");
	const bool bCancel = Parameters == TEXT("Dodge");
	F.Character->SetActorScale3D(FVector(1.25f));
	if (!bTimeout) { F.AddFloor(); }
	if (bTimeout) { AddExpectedError(TEXT("Ability failed ProjectRAbility_LeapVfx_Test: Leap landing timeout"), EAutomationExpectedErrorFlags::Contains, 1); }
	const FVector Start = F.Character->GetActorLocation();
	auto* Target = Parameters == TEXT("WithoutTarget") ? nullptr : F.Spawn(Start + FVector(150.f, 600.f, 0.f));
	F.Modifier(EProjectRSkillStat::SizeScale);
	int32 ImpactChecks = 0;
	F.Skill->Vfx.OnImpact = [&]
	{
		++ImpactChecks;
		const auto& Vfx = F.Skill->Vfx;
		TestTrue(TEXT("Cast stopped before impact"), Vfx.Calls.Num() >= 2 && Vfx.Calls[Vfx.Calls.Num() - 2] == FName(TEXT("Stop")));
		TestNull(TEXT("Landing cleared cast reference before impact"), CastComponentProperty()->GetObjectPropertyValue_InContainer(F.Skill));
		const FVector Feet = F.Character->GetActorLocation() - FVector::UpVector * F.Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		TestTrue(TEXT("Impact uses current scaled capsule feet"), Vfx.ImpactLocations.Last().Equals(Feet, 0.01));
		TestTrue(TEXT("Impact rotation is actor yaw only"), Vfx.ImpactRotations.Last().Equals(FRotator(0.f, F.Character->GetActorRotation().Yaw, 0.f), 0.01));
		TestEqual(TEXT("Impact uses confirm snapshot scale"), Vfx.ImpactScales.Last(), 2.f);
		if (Target) { TestEqual(TEXT("Impact precedes damage"), F.Health(Target), 100.f); }
	};
	F.Start(FVector(0.f, 600.f, 0.f));
	auto* Component = F.InjectCast();
	F.TestWorld.Advance(0.15f);
	TestTrue(TEXT("Leap started and is airborne"), F.Character->GetActorLocation().Z > Start.Z + 100.f);
	TestEqual(TEXT("No impact in air"), F.Skill->Vfx.ImpactLocations.Num(), 0);
	if (bCancel) { F.Send(Event_Input_Dodge); }
	F.TestWorld.Advance(bTimeout ? 1.6f : 0.85f);
	TestNull(TEXT("Landing/cancel/timeout clears cast reference"), CastComponentProperty()->GetObjectPropertyValue_InContainer(F.Skill));
	TestFalse(TEXT("Cast component deactivated"), Component->IsActive());
	const int32 Expected = bTimeout || bCancel ? 0 : 1;
	TestEqual(TEXT("Exactly one impact only on landing"), F.Skill->Vfx.ImpactLocations.Num(), Expected);
	TestEqual(TEXT("Impact callback ran"), ImpactChecks, Expected);
	if (Target) { TestEqual(TEXT("Damage only on landing"), F.Health(Target), Expected ? 85.f : 100.f); }
	F.TestWorld.Advance(1.5f);
	TestEqual(TEXT("Impact never repeats at ability end"), F.Skill->Vfx.ImpactLocations.Num(), Expected);
	// The callback captures locals; clear it before fixture teardown cancels abilities.
	F.Skill->Vfx.OnImpact = nullptr;
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRLeapTrailScaleTest, "ProjectR.Combat.SkillVfx.LeapTrailScale", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRLeapTrailScaleTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Range"), TEXT("Size"), TEXT("Both")};
	Names.Append(Cases); Commands.Append(Cases);
}
bool FProjectRLeapTrailScaleTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillVfxTests;
	TFixture<UProjectRAbility_LeapVfx_Test> F;
	F.AddFloor();
	const bool bSize = Parameters != TEXT("Range");
	if (Parameters != TEXT("Size")) { F.Modifier(EProjectRSkillStat::Range); }
	if (bSize) { F.Modifier(EProjectRSkillStat::SizeScale, 0.5f); }
	F.Start();
	TestEqual(TEXT("Leap cast confirmed"), F.Skill->Vfx.CastScales.Num(), 1);
	TestEqual(TEXT("Only size scales the leap trail"), F.Skill->TestTrailScale(), bSize ? 1.5f : 1.f);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRSkillVfxScaleTest, "ProjectR.Combat.SkillVfx.Scale", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRSkillVfxScaleTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Size"), TEXT("Range"), TEXT("Both"), TEXT("AddedAfterConfirm"), TEXT("ZeroBase"), TEXT("NoModifierComponent"), TEXT("NoRow")};
	Names.Append(Cases); Commands.Append(Cases);
}
bool FProjectRSkillVfxScaleTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillVfxTests;
	TFixture<> F;
	const bool bSize = Parameters == TEXT("Size") || Parameters == TEXT("Both");
	if (bSize || Parameters == TEXT("ZeroBase")) { F.Modifier(EProjectRSkillStat::SizeScale); }
	if (Parameters == TEXT("Range") || Parameters == TEXT("Both")) { F.Modifier(EProjectRSkillStat::Range); }
	if (Parameters == TEXT("ZeroBase")) { F.Row().SizeScale = 0.f; }
	if (Parameters == TEXT("NoRow"))
	{
		auto* Row = FindFProperty<FStructProperty>(F.Skill->GetClass(), TEXT("SkillRow"))->ContainerPtrToValuePtr<FDataTableRowHandle>(F.Skill);
		Row->DataTable = nullptr;
		Row->RowName = NAME_None;
		F.Modifier(EProjectRSkillStat::SizeScale);
	}
	F.Start();
	if (!TestEqual(TEXT("Successful cast recorded"), F.Skill->Vfx.CastScales.Num(), 1)) { return false; }
	const float Expected = bSize ? 2.f : 1.f;
	TestEqual(TEXT("Only size ratio changes cast scale"), F.Skill->Vfx.CastScales[0], Expected);
	F.Modifier(EProjectRSkillStat::SizeScale);
	F.Modifier(EProjectRSkillStat::Range);
	TestEqual(TEXT("Late modifiers cannot change snapshot"), F.Skill->TestEffectScale(), Expected);
	F.ASC->CancelAbilityHandle(F.Handle);
	TestEqual(TEXT("Cleanup still sees the confirmed scale"), F.Skill->Vfx.StopScales.Last(), Expected);
	F.Send(Event_Input_Skill_E);
	TestEqual(TEXT("Next activation resets scale while aiming"), F.Skill->TestEffectScale(), 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRSkillVfxEmptyTest, "ProjectR.Combat.SkillVfx.EmptySlots", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRSkillVfxEmptyTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillVfxTests;
	TFixture<UProjectRAbility_LeapVfx_Test> F;
	F.AddFloor();
	// Missing sockets must not warn when no system is assigned.
	*FindFProperty<FNameProperty>(F.Skill->GetClass(), TEXT("CastVfxSocket"))->ContainerPtrToValuePtr<FName>(F.Skill) = TEXT("MissingVfxSocket");
	FWarningCounter Warnings;
	F.Start();
	TestNull(TEXT("Empty cast slot creates no component"), CastComponentProperty()->GetObjectPropertyValue_InContainer(F.Skill));
	F.TestWorld.Advance(2.2f);
	TestEqual(TEXT("Empty impact slot still follows landing hook"), F.Skill->Vfx.ImpactLocations.Num(), 1);
	TestFalse(TEXT("Empty slots do not alter ability lifetime"), F.Skill->IsActive());
	TestEqual(TEXT("Empty slots produce no warnings"), Warnings.GetCount(), 0);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRSkillAreaConeTest, "ProjectR.Combat.SkillVfx.Area.Cone", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRSkillAreaConeTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("WithTarget"), TEXT("WithoutTarget"), TEXT("RangeModifier"), TEXT("CanceledBeforeWindow"), TEXT("EmptySlot")};
	Names.Append(Cases); Commands.Append(Cases);
}
bool FProjectRSkillAreaConeTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillVfxTests;
	TFixture<UProjectRAbility_ConeVfx_Test> F;
	F.Row().SizeScale = 1.5f;
	F.Row().Angle = 110.f;
	const bool bModified = Parameters == TEXT("RangeModifier");
	if (bModified) { F.Modifier(EProjectRSkillStat::Range, 0.5f); }
	auto* Target = Parameters == TEXT("WithTarget") ? F.Spawn(FVector(300.f, 0.f, 0.f)) : nullptr;
	auto& Vfx = F.Skill->Vfx;
	F.Start();
	TestTrue(TEXT("Aimed cone committed"), F.Skill->WasCommittedThisActivation());
	TestEqual(TEXT("No area on confirmation"), Vfx.AreaRadii.Num(), 0);
	if (Parameters == TEXT("CanceledBeforeWindow"))
	{
		F.ASC->CancelAbilityHandle(F.Handle);
		TestFalse(TEXT("Cone canceled"), F.Skill->IsActive());
		F.BeginHitWindow();
		F.TestWorld.Advance(2.1f);
		TestEqual(TEXT("Late window cannot play an area"), Vfx.AreaRadii.Num(), 0);
		return true;
	}

	float HealthAtArea = 0.f;
	if (Target) { Vfx.OnArea = [&] { HealthAtArea = F.Health(Target); }; }
	if (Parameters == TEXT("EmptySlot"))
	{
		FWarningCounter Warnings;
		F.BeginHitWindow();
		TestEqual(TEXT("Empty area slot is silent"), Warnings.GetCount(), 0);
	}
	else { F.BeginHitWindow(); }
	Vfx.OnArea = nullptr;
	if (!TestEqual(TEXT("One area per cone window"), Vfx.AreaRadii.Num(), 1)) { return false; }
	TestEqual(TEXT("Final range times size"), Vfx.AreaRadii[0], bModified ? 1350.f : 900.f);
	TestEqual(TEXT("Full row angle"), Vfx.AreaAngles[0], 110.f);
	if (Target)
	{
		TestEqual(TEXT("Area precedes damage"), HealthAtArea, 100.f);
		TestEqual(TEXT("Cone dealt damage"), F.Health(Target), 85.f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRSkillAreaMultiHitTest, "ProjectR.Combat.SkillVfx.Area.MultiHit", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRSkillAreaMultiHitTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillVfxTests;
	TFixture<UProjectRAbility_MultiHitVfx_Test> F;
	F.Row().Angle = 120.f;
	F.Row().SizeScale = 1.5f;
	F.Send(Event_Input_Skill_E);
	const auto& Vfx = F.Skill->Vfx;
	F.TestWorld.Advance(0.03f);
	TestEqual(TEXT("No area before first interval"), Vfx.AreaRadii.Num(), 0);
	for (int32 Hit = 1; Hit <= 5; ++Hit)
	{
		F.TestWorld.Advance(0.4f);
		if (!TestEqual(TEXT("One area per interval"), Vfx.AreaRadii.Num(), Hit)) { return false; }
		TestEqual(TEXT("Hit reach"), Vfx.AreaRadii.Last(), 900.f);
		TestEqual(TEXT("Hit angle"), Vfx.AreaAngles.Last(), 120.f);
	}
	F.TestWorld.Advance(0.5f);
	TestEqual(TEXT("No area after final hit"), Vfx.AreaRadii.Num(), 5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRSkillAreaShoutTest, "ProjectR.Combat.SkillVfx.Area.Shout", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRSkillAreaShoutTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillVfxTests;
	TFixture<UProjectRAbility_ShoutVfx_Test> F;
	F.Row().Angle = 90.f;
	F.Row().SizeScale = 1.5f;
	F.Send(Event_Input_Skill_E);
	const auto& Vfx = F.Skill->Vfx;
	TestEqual(TEXT("No area before shout window"), Vfx.AreaRadii.Num(), 0);
	F.BeginHitWindow();
	F.BeginHitWindow();
	if (!TestEqual(TEXT("Repeated window cannot repeat the shout"), Vfx.AreaRadii.Num(), 1)) { return false; }
	TestEqual(TEXT("Shout radius"), Vfx.AreaRadii[0], 900.f);
	TestEqual(TEXT("Shout always covers a full circle"), Vfx.AreaAngles[0], 360.f);
	return true;
}
#endif
