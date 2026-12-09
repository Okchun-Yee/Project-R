#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include <atomic>
#include "AbilitySystem/ProjectRAbilitySet.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/Abilities/ProjectRAbility_BasicAttack.h"
#include "AbilitySystem/Abilities/ProjectRAbility_Dodge.h"
#include "AbilitySystem/Abilities/ProjectRAbility_SkillTest.h"
#include "Animation/AnimMontage.h"
#include "Animation/ProjectRAnimNotifyState_HitWindow.h"
#include "Components/SkeletalMeshComponent.h"
#include "CoreGlobals.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/OutputDevice.h"
#include "Misc/OutputDeviceRedirector.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestPawn.h"
#include "UObject/UnrealType.h"

namespace ProjectRMontageTests
{
using namespace ProjectRGameplayTags;

struct FFixture
{
	UWorld& World;
	AProjectRTestPawn& Pawn;
	UProjectRAbilitySystemComponent& ASC;
	TArray<bool> CanceledEnds;
	FDelegateHandle EndHandle;

	static UWorld& CreateWorld()
	{
		const UWorld::InitializationValues Values = UWorld::InitializationValues()
			.AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false)
			.CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false);
		UWorld* Result = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(Result);
		Result->InitializeActorsForPlay(FURL());
		Result->BeginPlay();
		return *Result;
	}

	FFixture() : World(CreateWorld()), Pawn(*World.SpawnActor<AProjectRTestPawn>()), ASC(*Pawn.GetProjectRAbilitySystemComponent())
	{
		if (!Pawn.HasActorBegunPlay()) { Pawn.DispatchBeginPlay(); }
		ASC.InitAbilityActorInfo(&Pawn, &Pawn);
		UProjectRAbilitySet* Set = NewObject<UProjectRAbilitySet>();
		Set->Abilities = {
			{UProjectRAbility_BasicAttack::StaticClass(), Event_Input_BasicAttack},
			{UProjectRAbility_Dodge::StaticClass(), Event_Input_Dodge},
			{UProjectRAbility_Skill_TestA::StaticClass(), Event_Input_Skill_Q}};
		Set->GiveToAbilitySystem(ASC);
		EndHandle = ASC.OnAbilityEnded.AddLambda([this](const FAbilityEndedData& Data)
		{
			CanceledEnds.Add(Data.bWasCancelled);
		});
	}

	~FFixture()
	{
		ASC.OnAbilityEnded.Remove(EndHandle);
		ASC.CancelAllAbilities();
		GEngine->DestroyWorldContext(&World);
		World.DestroyWorld(false);
	}

	int32 Send(FGameplayTag Tag)
	{
		FGameplayEventData Data;
		Data.EventTag = Tag;
		return ASC.HandleGameplayEvent(Tag, &Data);
	}

	void Advance(float Seconds)
	{
		for (int32 Step = 0; Step < FMath::CeilToInt(Seconds / 0.01f); ++Step)
		{
			// TimerManager ticks once per engine frame; never restore the global counter.
			++GFrameCounter;
			World.Tick(LEVELTICK_All, 0.01f);
		}
	}

	USkeletalMeshComponent* AddMesh(AActor& Owner)
	{
		USkeletalMeshComponent* Mesh = NewObject<USkeletalMeshComponent>(&Owner);
		Owner.AddInstanceComponent(Mesh);
		Mesh->RegisterComponent();
		return Mesh;
	}
};

// Count handler output without depending on the wording of its log message.
struct FAbilityLogCounter : FOutputDevice
{
	std::atomic<int32> Count{0};
	FAbilityLogCounter()
	{
		// Drain earlier activation/end logs before starting this observation window.
		GLog->Flush();
		GLog->AddOutputDevice(this);
	}
	~FAbilityLogCounter()
	{
		GLog->Flush();
		GLog->RemoveOutputDevice(this);
	}
	int32 GetCount() const
	{
		// Headless editors may deliver logs on a log thread; wait for queued messages.
		GLog->Flush();
		return Count.load(std::memory_order_relaxed);
	}
	virtual void Serialize(const TCHAR* Message, ELogVerbosity::Type Verbosity, const FName& Category) override
	{
		if (Category == FName(TEXT("LogProjectRAbility")) && Verbosity == ELogVerbosity::Log) { Count.fetch_add(1, std::memory_order_relaxed); }
	}
};
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRMontageFallbackTest, "ProjectR.Animation.MontageFallback", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRMontageFallbackTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	const TArray<FString> Cases = {TEXT("BasicAttack"), TEXT("Dodge"), TEXT("Skill")};
	OutBeautifiedNames.Append(Cases);
	OutTestCommands.Append(Cases);
}

bool FProjectRMontageFallbackTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRMontageTests;
	FFixture F;
	const bool bDodge = Parameters == TEXT("Dodge");
	const bool bSkill = Parameters == TEXT("Skill");
	UClass* Class = bDodge ? UProjectRAbility_Dodge::StaticClass() : bSkill ? UProjectRAbility_Skill_TestA::StaticClass() : UProjectRAbility_BasicAttack::StaticClass();
	FGameplayAbilitySpec* Spec = F.ASC.FindAbilitySpecFromClass(Class);
	if (!TestNotNull(TEXT("Granted spec"), Spec)) { return false; }
	UGameplayAbility* Ability = Spec->GetPrimaryInstance();
	if (!TestNotNull(TEXT("Instanced ability"), Ability)) { return false; }
	// Set the protected defaults on this fixture's instance without changing the global CDO.
	FObjectPropertyBase* MontageProperty = FindFProperty<FObjectPropertyBase>(Class, TEXT("Montage"));
	if (!TestNotNull(TEXT("Montage property"), MontageProperty)) { return false; }
	MontageProperty->SetObjectPropertyValue_InContainer(Ability, NewObject<UAnimMontage>(Ability));
	TestNull(TEXT("Pawn has no anim instance"), F.ASC.AbilityActorInfo->GetAnimInstance());
	TestEqual(TEXT("Ability activated"), F.Send(bDodge ? FGameplayTag(Event_Input_Dodge) : bSkill ? FGameplayTag(Event_Input_Skill_Q) : FGameplayTag(Event_Input_BasicAttack)), 1);
	if (bSkill)
	{
		F.Advance(0.7f);
		TestTrue(TEXT("Aiming has no phase timer"), Spec->IsActive());
		TestTrue(TEXT("Aiming has not ended"), F.CanceledEnds.IsEmpty());
		F.Send(Event_Input_Confirm);
	}
	const float Duration = bDodge ? 0.3f : 0.5f;
	F.Advance(Duration - 0.1f);
	TestTrue(TEXT("Active before fallback duration"), Spec->IsActive());
	TestTrue(TEXT("No early end"), F.CanceledEnds.IsEmpty());
	F.Advance(0.15f);
	TestFalse(TEXT("Ended after fallback duration"), Spec->IsActive());
	if (TestEqual(TEXT("One end"), F.CanceledEnds.Num(), 1))
	{
		TestFalse(TEXT("Finished rather than canceled or failed"), F.CanceledEnds[0]);
	}
	F.Advance(1.2f);
	TestEqual(TEXT("Safety net caused no second end"), F.CanceledEnds.Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRHitWindowNotifyTest, "ProjectR.Animation.HitWindow.Notify", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectRHitWindowNotifyTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRMontageTests;
	FFixture F;
	USkeletalMeshComponent* Mesh = F.AddMesh(F.Pawn);
	UProjectRAnimNotifyState_HitWindow* Notify = NewObject<UProjectRAnimNotifyState_HitWindow>();
	TArray<FGameplayTag> Events;
	bool bInstigatorCorrect = true;
	bool bAnimationCorrect = true;
	UAnimMontage* Montage = NewObject<UAnimMontage>();
	const FGameplayTag BeginTag = Event_Montage_HitWindowBegin;
	const FGameplayTag EndTag = Event_Montage_HitWindowEnd;
	for (FGameplayTag Tag : {BeginTag, EndTag})
	{
		F.ASC.GenericGameplayEventCallbacks.FindOrAdd(Tag).AddLambda([&](const FGameplayEventData* Data)
		{
			Events.Add(Data->EventTag);
			bInstigatorCorrect &= Data->Instigator == &F.Pawn;
			bAnimationCorrect &= Data->OptionalObject == Montage;
		});
	}
	const FAnimNotifyEventReference Reference;
	Notify->NotifyBegin(Mesh, Montage, 0.1f, Reference);
	Notify->NotifyEnd(Mesh, Montage, Reference);
	if (TestEqual(TEXT("Two events delivered"), Events.Num(), 2))
	{
		TestTrue(TEXT("Begin delivered first"), Events[0] == BeginTag);
		TestTrue(TEXT("End delivered second"), Events[1] == EndTag);
	}
	TestTrue(TEXT("Instigator is mesh owner"), bInstigatorCorrect);
	TestTrue(TEXT("Begin and end identify their animation"), bAnimationCorrect);
	TestEqual(TEXT("Timeline name"), Notify->GetNotifyName(), FString(TEXT("HitWindow")));

	AActor* PreviewOwner = F.World.SpawnActor<AActor>();
	USkeletalMeshComponent* PreviewMesh = F.AddMesh(*PreviewOwner);
	// The automation framework also fails this test if the preview path logs an error.
	Notify->NotifyBegin(PreviewMesh, nullptr, 0.1f, Reference);
	Notify->NotifyEnd(PreviewMesh, nullptr, Reference);
	Notify->NotifyBegin(nullptr, nullptr, 0.1f, Reference);
	Notify->NotifyEnd(nullptr, nullptr, Reference);
	TestEqual(TEXT("Preview and null mesh deliver no events"), Events.Num(), 2);
	F.ASC.GenericGameplayEventCallbacks.Remove(BeginTag);
	F.ASC.GenericGameplayEventCallbacks.Remove(EndTag);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRHitWindowAbilityTest, "ProjectR.Animation.HitWindow.ActiveAbility", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRHitWindowAbilityTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	const TArray<FString> Cases = {TEXT("BasicAttack"), TEXT("Dodge"), TEXT("Skill")};
	OutBeautifiedNames.Append(Cases);
	OutTestCommands.Append(Cases);
}

bool FProjectRHitWindowAbilityTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRMontageTests;
	FFixture F;
	const bool bSkill = Parameters == TEXT("Skill");
	const bool bDodge = Parameters == TEXT("Dodge");
	UClass* Class = bDodge ? UProjectRAbility_Dodge::StaticClass() : bSkill ? UProjectRAbility_Skill_TestA::StaticClass() : UProjectRAbility_BasicAttack::StaticClass();
	TestEqual(TEXT("Ability activated"), F.Send(bDodge ? FGameplayTag(Event_Input_Dodge) : bSkill ? FGameplayTag(Event_Input_Skill_Q) : FGameplayTag(Event_Input_BasicAttack)), 1);
	FGameplayAbilitySpec* Spec = F.ASC.FindAbilitySpecFromClass(Class);
	if (!TestNotNull(TEXT("Granted spec"), Spec)) { return false; }
	UGameplayAbility* Ability = Spec->GetPrimaryInstance();
	if (!TestNotNull(TEXT("Instanced ability"), Ability)) { return false; }
	FObjectPropertyBase* PhaseMontage = FindFProperty<FObjectPropertyBase>(Class, TEXT("ActionPhaseMontage"));
	if (!TestNotNull(TEXT("Phase montage property"), PhaseMontage)) { return false; }
	USkeletalMeshComponent* Mesh = F.AddMesh(F.Pawn);
	UProjectRAnimNotifyState_HitWindow* Notify = NewObject<UProjectRAnimNotifyState_HitWindow>();
	UAnimMontage* Montage = NewObject<UAnimMontage>(Ability);
	const FAnimNotifyEventReference Reference;
	auto SendWindow = [&]()
	{
		Notify->NotifyBegin(Mesh, Montage, 0.1f, Reference);
		Notify->NotifyEnd(Mesh, Montage, Reference);
	};
	if (bSkill)
	{
		{
			FAbilityLogCounter Logs;
			SendWindow();
			TestEqual(TEXT("Aiming has no hit window listener"), Logs.GetCount(), 0);
		}
		F.Send(Event_Input_Confirm);
	}
	TestNull(TEXT("Fallback phase has no montage"), PhaseMontage->GetObjectPropertyValue_InContainer(Ability));
	{
		FAbilityLogCounter Logs;
		SendWindow();
		TestEqual(TEXT("Fallback phase ignores hit windows even with an animation source"), Logs.GetCount(), 0);
	}
	// This world has no skeleton/anim instance. Inject only the remembered montage identity
	// to exercise the real event listener and matching logic without faking asset playback.
	PhaseMontage->SetObjectPropertyValue_InContainer(Ability, Montage);
	{
		FAbilityLogCounter Logs;
		SendWindow();
		SendWindow();
		TestEqual(TEXT("Active ability handles both matching windows, not just the first"), Logs.GetCount(), 4);
	}
	TestTrue(TEXT("Hit windows do not end the phase"), F.CanceledEnds.IsEmpty());
	F.Advance(0.7f);
	TestNull(TEXT("Ending phase clears montage identity"), PhaseMontage->GetObjectPropertyValue_InContainer(Ability));
	{
		FAbilityLogCounter Logs;
		SendWindow();
		TestEqual(TEXT("Listeners removed after phase end"), Logs.GetCount(), 0);
	}
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRHitWindowSourceIsolationTest, "ProjectR.Animation.HitWindow.SourceIsolation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRHitWindowSourceIsolationTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	const TArray<FString> Cases = {TEXT("BasicAttackToDodge"), TEXT("SkillToDodge")};
	OutBeautifiedNames.Append(Cases);
	OutTestCommands.Append(Cases);
}

bool FProjectRHitWindowSourceIsolationTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRMontageTests;
	FFixture F;
	const bool bSkill = Parameters == TEXT("SkillToDodge");
	UClass* PreviousClass = bSkill ? UProjectRAbility_Skill_TestA::StaticClass() : UProjectRAbility_BasicAttack::StaticClass();
	TestEqual(TEXT("Previous ability activated"), F.Send(bSkill ? FGameplayTag(Event_Input_Skill_Q) : FGameplayTag(Event_Input_BasicAttack)), 1);
	if (bSkill) { F.Send(Event_Input_Confirm); }
	FGameplayAbilitySpec* PreviousSpec = F.ASC.FindAbilitySpecFromClass(PreviousClass);
	FGameplayAbilitySpec* DodgeSpec = F.ASC.FindAbilitySpecFromClass(UProjectRAbility_Dodge::StaticClass());
	if (!TestNotNull(TEXT("Previous spec"), PreviousSpec) || !TestNotNull(TEXT("Dodge spec"), DodgeSpec)) { return false; }
	UGameplayAbility* Previous = PreviousSpec->GetPrimaryInstance();
	UGameplayAbility* Dodge = DodgeSpec->GetPrimaryInstance();
	if (!TestNotNull(TEXT("Previous instance"), Previous) || !TestNotNull(TEXT("Dodge instance"), Dodge)) { return false; }
	FObjectPropertyBase* PhaseMontage = FindFProperty<FObjectPropertyBase>(UProjectRGameplayAbility::StaticClass(), TEXT("ActionPhaseMontage"));
	if (!TestNotNull(TEXT("Phase montage property"), PhaseMontage)) { return false; }
	// As above, inject phase identities only; real interrupted montage playback stays in PIE.
	UAnimMontage* PreviousMontage = NewObject<UAnimMontage>(Previous);
	UAnimMontage* DodgeMontage = NewObject<UAnimMontage>(Dodge);
	PhaseMontage->SetObjectPropertyValue_InContainer(Previous, PreviousMontage);
	USkeletalMeshComponent* Mesh = F.AddMesh(F.Pawn);
	UProjectRAnimNotifyState_HitWindow* Notify = NewObject<UProjectRAnimNotifyState_HitWindow>();
	const FAnimNotifyEventReference Reference;
	{
		FAbilityLogCounter Logs;
		Notify->NotifyBegin(Mesh, PreviousMontage, 0.1f, Reference);
		TestEqual(TEXT("Previous ability receives its begin"), Logs.GetCount(), 1);
	}
	TestEqual(TEXT("Dodge activated"), F.Send(Event_Input_Dodge), 1);
	TestFalse(TEXT("Previous ability canceled"), PreviousSpec->IsActive());
	TestNull(TEXT("Cancellation clears previous montage identity"), PhaseMontage->GetObjectPropertyValue_InContainer(Previous));
	PhaseMontage->SetObjectPropertyValue_InContainer(Dodge, DodgeMontage);
	{
		FAbilityLogCounter Logs;
		Notify->NotifyEnd(Mesh, PreviousMontage, Reference);
		Notify->NotifyBegin(Mesh, PreviousMontage, 0.1f, Reference);
		Notify->NotifyBegin(Mesh, nullptr, 0.1f, Reference);
		Notify->NotifyEnd(Mesh, nullptr, Reference);
		TestEqual(TEXT("Dodge ignores foreign and null montage sources"), Logs.GetCount(), 0);
		Notify->NotifyBegin(Mesh, DodgeMontage, 0.1f, Reference);
		Notify->NotifyEnd(Mesh, DodgeMontage, Reference);
		TestEqual(TEXT("Dodge still handles its matching source"), Logs.GetCount(), 2);
	}
	TestTrue(TEXT("Dodge remains active after hit window events"), DodgeSpec->IsActive());
	F.Advance(0.7f);
	TestNull(TEXT("Dodge phase end clears montage identity"), PhaseMontage->GetObjectPropertyValue_InContainer(Dodge));
	return true;
}
#endif
