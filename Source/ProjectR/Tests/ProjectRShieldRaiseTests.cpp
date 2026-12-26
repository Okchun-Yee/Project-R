#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AIController.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "AbilitySystem/Abilities/ProjectRAbility_Dodge.h"
#include "AbilitySystem/Abilities/ProjectRAbility_HitReact.h"
#include "AbilitySystem/Abilities/ProjectRAbility_SkillGuard.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_ShieldRaise.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Steadfast.h"
#include "AbilitySystem/ProjectRAbilitySet.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "Animation/AnimMontage.h"
#include "Animation/ProjectRAnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestCharacter.h"
#include "Tests/Support/ProjectRTestWorld.h"
#include "UObject/UnrealType.h"

namespace ProjectRShieldRaiseTests
{
using namespace ProjectRGameplayTags;

void SetObject(UObject* Object, const TCHAR* Name, UObject* Value)
{
	FindFProperty<FObjectPropertyBase>(Object->GetClass(), Name)->SetObjectPropertyValue_InContainer(Object, Value);
}

void SetFloat(UObject* Object, const TCHAR* Name, float Value)
{
	FindFProperty<FFloatProperty>(Object->GetClass(), Name)->SetPropertyValue_InContainer(Object, Value);
}

struct FFixture
{
	FProjectRTestWorld TestWorld{true};
	AProjectRTestCharacter* Character = nullptr;
	UProjectRAbilitySystemComponent* ASC = nullptr;
	const UProjectRAttributeSet* Attributes = nullptr;
	UProjectRAbility_SkillGuard* Guard = nullptr;
	FGameplayAbilitySpecHandle GuardHandle;
	UDataTable* Table = nullptr;
	TArray<bool> CanceledEnds;
	TArray<float> EndTimes;
	FDelegateHandle EndDelegate;

	explicit FFixture(bool bSteadfast = false)
	{
		Character = TestWorld.Get().SpawnActorDeferred<AProjectRTestCharacter>(
			AProjectRTestCharacter::StaticClass(), FTransform::Identity, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		Character->AutoPossessAI = EAutoPossessAI::Disabled;
		auto* Set = NewObject<UProjectRAbilitySet>(Character);
		Set->Abilities = {
			{UProjectRAbility_SkillGuard::StaticClass(), Event_Input_Skill_W},
			{UProjectRAbility_Dodge::StaticClass(), Event_Input_Dodge},
			{UProjectRAbility_HitReact::StaticClass(), Event_Hit_React}};
		if (bSteadfast) { Set->Effects.Add(UProjectRGameplayEffect_Steadfast::StaticClass()); }
		SetObject(Character, TEXT("StartupAbilitySet"), Set);
		Character->FinishSpawning(FTransform::Identity);
		Character->GetCharacterMovement()->GravityScale = 0.f;
		TestWorld.Get().SpawnActor<AAIController>()->Possess(Character);
		// A mapless world never dispatches BeginPlay, and without it no component ticks.
		if (!Character->HasActorBegunPlay()) { Character->DispatchBeginPlay(); }
		ASC = CastChecked<UProjectRAbilitySystemComponent>(Character->GetAbilitySystemComponent());
		Attributes = ASC->GetSetChecked<UProjectRAttributeSet>();
		auto* Spec = ASC->FindAbilitySpecFromClass(UProjectRAbility_SkillGuard::StaticClass());
		GuardHandle = Spec->Handle;
		Guard = CastChecked<UProjectRAbility_SkillGuard>(Spec->GetPrimaryInstance());
		Table = NewObject<UDataTable>(Guard);
		Table->RowStruct = FProjectRSkillRow::StaticStruct();
		FString Csv;
		FFileHelper::LoadFileToString(Csv, *FPaths::Combine(FPaths::ProjectDir(), TEXT("Data/Skill.csv")));
		Table->CreateTableFromCSVString(Csv);
		auto* Row = FindFProperty<FStructProperty>(Guard->GetClass(), TEXT("SkillRow"))->ContainerPtrToValuePtr<FDataTableRowHandle>(Guard);
		Row->DataTable = Table;
		Row->RowName = TEXT("Knight_W");
		*FindFProperty<FStructProperty>(Guard->GetClass(), TEXT("CooldownTag"))->ContainerPtrToValuePtr<FGameplayTag>(Guard) = Cooldown_Skill_W;
		EndDelegate = ASC->OnAbilityEnded.AddLambda([this](const FAbilityEndedData& Data)
		{
			if (Data.AbilityThatEnded == Guard)
			{
				CanceledEnds.Add(Data.bWasCancelled);
				EndTimes.Add(TestWorld.Get().GetTimeSeconds());
			}
		});
		// Prime TimerManager so activation occurs after its first frame, like normal input.
		TestWorld.Advance(0.01f);
	}

	~FFixture()
	{
		ASC->OnAbilityEnded.Remove(EndDelegate);
		ASC->CancelAllAbilities();
	}

	int32 Send(FGameplayTag Tag)
	{
		FGameplayEventData Payload;
		Payload.EventTag = Tag;
		return ASC->HandleGameplayEvent(Tag, &Payload);
	}

	void Damage(bool bFront = true, float Amount = 10.f)
	{
		auto Context = ASC->MakeEffectContext();
		Context.AddOrigin(Character->GetActorLocation() + FVector(bFront ? 200.f : -200.f, 0.f, 0.f));
		FGameplayEffectSpec Spec(GetDefault<UProjectRGameplayEffect_Damage>(), Context, 1.f);
		Spec.SetSetByCallerMagnitude(SetByCaller_Damage, Amount);
		ASC->ApplyGameplayEffectSpecToSelf(Spec);
	}

	int32 ShieldEffectCount() const
	{
		int32 Count = 0;
		for (const auto Handle : ASC->GetActiveEffects(FGameplayEffectQuery()))
		{
			if (ASC->GetActiveGameplayEffect(Handle)->Spec.Def->IsA<UProjectRGameplayEffect_ShieldRaise>()) { ++Count; }
		}
		return Count;
	}
};
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRShieldRaiseLifetimeTest, "ProjectR.Combat.ShieldRaise.Lifetime", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRShieldRaiseLifetimeTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Alone"), TEXT("Steadfast"), TEXT("CustomDuration"), TEXT("MontageWithoutAnimInstance"), TEXT("NoLocation")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRShieldRaiseLifetimeTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRShieldRaiseTests;
	const bool bPassive = Parameters == TEXT("Steadfast");
	FFixture F(bPassive);
	const float Duration = Parameters == TEXT("CustomDuration") ? 0.75f : 1.5f;
	SetFloat(F.Guard, TEXT("GuardDuration"), Duration);
	// Make a fallback to CastDuration observably wrong in every case.
	SetFloat(F.Guard, TEXT("CastDuration"), 0.05f);
	if (Parameters == TEXT("MontageWithoutAnimInstance"))
	{
		SetObject(F.Guard, TEXT("Montage"), NewObject<UAnimMontage>(F.Guard));
		TestNull(TEXT("No animation instance"), F.ASC->AbilityActorInfo->GetAnimInstance());
	}
	bool bEverAiming = false;
	const auto AimDelegate = F.ASC->RegisterGameplayTagEvent(State_Aiming, EGameplayTagEventType::NewOrRemoved).AddLambda(
		[&](FGameplayTag Tag, int32 Count) { bEverAiming |= Count > 0; });
	F.Character->SetActorRotation(FRotator(0.f, 37.f, 0.f));
	FGameplayEventData Payload;
	Payload.EventTag = Event_Input_Skill_W;
	const bool bHasLocation = Parameters != TEXT("NoLocation");
	if (bHasLocation)
	{
		auto* Location = new FGameplayAbilityTargetData_LocationInfo();
		Location->TargetLocation.LocationType = EGameplayAbilityTargetingLocationType::LiteralTransform;
		Location->TargetLocation.LiteralTransform.SetLocation(F.Character->GetActorLocation() + FVector(0.f, 500.f, 100.f));
		Payload.TargetData.Add(Location);
	}
	const float StartTime = F.TestWorld.Get().GetTimeSeconds();
	TestEqual(TEXT("W activates"), F.ASC->HandleGameplayEvent(Payload.EventTag, &Payload), 1);
	TestTrue(TEXT("Confirms immediately"), F.Guard->WasCommittedThisActivation());
	TestFalse(TEXT("Never adds aiming, even transiently"), bEverAiming);
	F.ASC->RegisterGameplayTagEvent(State_Aiming, EGameplayTagEventType::NewOrRemoved).Remove(AimDelegate);
	TestTrue(TEXT("Guard active on W press"), F.Guard->IsActive());
	TestTrue(bHasLocation ? TEXT("Faces cursor on W press") : TEXT("Keeps facing without a location"),
		F.Character->GetActorRotation().Equals(FRotator(0.f, bHasLocation ? 90.f : 37.f, 0.f)));
	TestTrue(TEXT("Casting"), F.ASC->HasMatchingGameplayTag(State_Casting));
	TestTrue(TEXT("Movement blocked"), F.ASC->HasMatchingGameplayTag(Block_Move));
	TestTrue(TEXT("Cooldown starts at activation"), F.ASC->HasMatchingGameplayTag(Cooldown_Skill_W));
	TestTrue(TEXT("Super armor granted"), F.ASC->HasMatchingGameplayTag(Status_SuperArmor));
	TestEqual(TEXT("One guard effect"), F.ShieldEffectCount(), 1);
	TestTrue(TEXT("Compound front multiplier"), FMath::IsNearlyEqual(F.Attributes->GetFrontDamageTaken(), bPassive ? 0.24f : 0.3f, KINDA_SMALL_NUMBER));
	F.Send(Event_Input_Cancel);
	F.Send(Event_Input_Confirm);
	F.TestWorld.Advance(Duration - 0.02f);
	TestTrue(TEXT("Cannot end early; still active just before duration"), F.Guard->IsActive());
	TestTrue(TEXT("Armor lasts through duration"), F.ASC->HasMatchingGameplayTag(Status_SuperArmor));
	F.TestWorld.Advance(0.04f);
	TestFalse(TEXT("Ends at duration"), F.Guard->IsActive());
	TestEqual(TEXT("Effect removed"), F.ShieldEffectCount(), 0);
	TestFalse(TEXT("Armor removed"), F.ASC->HasMatchingGameplayTag(Status_SuperArmor));
	TestFalse(TEXT("Casting removed"), F.ASC->HasMatchingGameplayTag(State_Casting));
	TestFalse(TEXT("Movement released"), F.ASC->HasMatchingGameplayTag(Block_Move));
	TestTrue(TEXT("Passive restored"), FMath::IsNearlyEqual(F.Attributes->GetFrontDamageTaken(), bPassive ? 0.8f : 1.f));
	if (TestEqual(TEXT("Ends once"), F.EndTimes.Num(), 1))
	{
		TestTrue(TEXT("Ends within one timer tick of GuardDuration"), FMath::IsNearlyEqual(F.EndTimes[0] - StartTime, Duration, 0.011f));
		TestFalse(TEXT("Normal finish"), F.CanceledEnds[0]);
	}
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRShieldRaiseDamageTest, "ProjectR.Combat.ShieldRaise.DamageAndHitReact", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRShieldRaiseDamageTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("AloneFront"), TEXT("SteadfastFront"), TEXT("AloneBack"), TEXT("SteadfastBack")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRShieldRaiseDamageTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRShieldRaiseTests;
	const bool bPassive = Parameters.StartsWith(TEXT("Steadfast"));
	const bool bFront = Parameters.EndsWith(TEXT("Front"));
	FFixture F(bPassive);
	TestEqual(TEXT("Guard activates"), F.Send(Event_Input_Skill_W), 1);
	F.Damage(bFront);
	TestTrue(TEXT("Ten damage reduced only in front"), FMath::IsNearlyEqual(F.Attributes->GetHealth(), bFront ? (bPassive ? 97.6f : 97.f) : 90.f, KINDA_SMALL_NUMBER));
	TestFalse(TEXT("Damage event cannot activate hit react"), F.ASC->FindAbilitySpecFromClass(UProjectRAbility_HitReact::StaticClass())->IsActive());
	TestEqual(TEXT("Explicit hit react blocked"), F.Send(Event_Hit_React), 0);
	TestFalse(TEXT("No hit stun"), F.ASC->HasMatchingGameplayTag(Status_HitStun));
	TestTrue(TEXT("Guard survives the hit"), F.Guard->IsActive());
	F.TestWorld.Advance(1.52f);
	TestEqual(TEXT("Hit react works after armor expires"), F.Send(Event_Hit_React), 1);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRShieldRaiseCancelTest, "ProjectR.Combat.ShieldRaise.CancelCleanup", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRShieldRaiseCancelTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Dodge"), TEXT("Death"), TEXT("CancelAll"), TEXT("RemoveAbility")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRShieldRaiseCancelTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRShieldRaiseTests;
	FFixture F(true);
	TestEqual(TEXT("Guard activates"), F.Send(Event_Input_Skill_W), 1);
	F.TestWorld.Advance(0.2f);
	if (Parameters == TEXT("Dodge")) { TestEqual(TEXT("Dodge activates while guarding"), F.Send(Event_Input_Dodge), 1); }
	else if (Parameters == TEXT("Death")) { F.Damage(false, 1000.f); TestTrue(TEXT("Character died"), F.Character->IsDead()); }
	else if (Parameters == TEXT("RemoveAbility")) { F.ASC->ClearAbility(F.GuardHandle); }
	else { F.ASC->CancelAllAbilities(); }
	TestFalse(TEXT("Guard ends immediately"), F.Guard->IsActive());
	TestEqual(TEXT("No guard effect"), F.ShieldEffectCount(), 0);
	TestFalse(TEXT("No super armor"), F.ASC->HasMatchingGameplayTag(Status_SuperArmor));
	TestFalse(TEXT("No casting state"), F.ASC->HasMatchingGameplayTag(State_Casting));
	TestTrue(TEXT("Steadfast survives cancellation"), FMath::IsNearlyEqual(F.Attributes->GetFrontDamageTaken(), 0.8f));
	TestTrue(TEXT("Cooldown remains"), F.ASC->HasMatchingGameplayTag(Cooldown_Skill_W));
	F.TestWorld.Advance(2.f);
	TestEqual(TEXT("Cleared timer causes no second end"), F.CanceledEnds.Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRShieldRaiseCooldownTest, "ProjectR.Combat.ShieldRaise.RepeatedInputAndCooldown", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRShieldRaiseCooldownTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRShieldRaiseTests;
	FFixture F;
	const auto* Row = F.Table->FindRow<FProjectRSkillRow>(TEXT("Knight_W"), TEXT("Test"), false);
	if (!TestNotNull(TEXT("Knight W imported from CSV"), Row)) { return false; }
	TestEqual(TEXT("Table cooldown is ten seconds"), Row->Cooldown, 10.f);
	TestEqual(TEXT("W activates"), F.Send(Event_Input_Skill_W), 1);
	F.TestWorld.Advance(0.8f);
	TestEqual(TEXT("W again is blocked"), F.Send(Event_Input_Skill_W), 0);
	TestFalse(TEXT("Direct activation also blocked"), F.ASC->TryActivateAbility(F.GuardHandle));
	TestTrue(TEXT("Repeated W does not end guard"), F.Guard->IsActive());
	TestEqual(TEXT("No duplicate effect"), F.ShieldEffectCount(), 1);
	F.TestWorld.Advance(0.72f);
	TestFalse(TEXT("Repeated W did not restart duration"), F.Guard->IsActive());
	TestEqual(TEXT("Cooldown blocks after guard"), F.Send(Event_Input_Skill_W), 0);
	F.TestWorld.Advance(8.4f);
	TestEqual(TEXT("Blocked just before ten seconds"), F.Send(Event_Input_Skill_W), 0);
	F.TestWorld.Advance(0.12f);
	TestEqual(TEXT("Usable after table cooldown"), F.Send(Event_Input_Skill_W), 1);
	TestEqual(TEXT("Reused instance applies one fresh effect"), F.ShieldEffectCount(), 1);
	F.TestWorld.Advance(1.52f);
	TestFalse(TEXT("Reused instance has a fresh duration"), F.Guard->IsActive());
	TestEqual(TEXT("Both casts ended once"), F.CanceledEnds.Num(), 2);
	TestEqual(TEXT("Second effect removed"), F.ShieldEffectCount(), 0);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRShieldRaiseBlockedTest, "ProjectR.Combat.ShieldRaise.ActivationBlocked", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRShieldRaiseBlockedTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Casting"), TEXT("Dodge"), TEXT("HitStun"), TEXT("Dead")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRShieldRaiseBlockedTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRShieldRaiseTests;
	FFixture F;
	const FGameplayTag Tag = Parameters == TEXT("Casting") ? FGameplayTag(State_Casting)
		: Parameters == TEXT("Dodge") ? FGameplayTag(State_Dodge)
		: Parameters == TEXT("HitStun") ? FGameplayTag(Status_HitStun) : FGameplayTag(State_Dead);
	F.ASC->AddLooseGameplayTag(Tag);
	TestEqual(TEXT("Guard activation blocked"), F.Send(Event_Input_Skill_W), 0);
	TestEqual(TEXT("No effect on failed activation"), F.ShieldEffectCount(), 0);
	TestFalse(TEXT("No cooldown on failed activation"), F.ASC->HasMatchingGameplayTag(Cooldown_Skill_W));
	F.ASC->RemoveLooseGameplayTag(Tag);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRShieldRaiseMontageTest, "ProjectR.Combat.ShieldRaise.RealMontage", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRShieldRaiseMontageTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Short"), TEXT("Long"), TEXT("Canceled")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRShieldRaiseMontageTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRShieldRaiseTests;
	FFixture F;
	// Reuse the same real assets as HitFeedbackEffect.RealMontage, without editing either asset.
	auto* Mesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/KayKit/Adventurers/SK_Knight.SK_Knight"));
	auto* Montage = LoadObject<UAnimMontage>(nullptr, TEXT("/Game/ProjectR/Characters/Player/AM_BasicAttack.AM_BasicAttack"));
	if (!TestNotNull(TEXT("Knight mesh"), Mesh) || !TestNotNull(TEXT("Existing montage"), Montage)) { return false; }
	F.Character->GetMesh()->SetSkeletalMesh(Mesh);
	F.Character->GetMesh()->SetAnimInstanceClass(UProjectRAnimInstance::StaticClass());
	F.Character->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	auto* Anim = F.Character->GetMesh()->GetAnimInstance();
	if (!TestNotNull(TEXT("Animation instance created"), Anim)) { return false; }
	// Follow HitFeedbackEffect.RealMontage: keep mesh and movement ticks enabled and
	// advance one world frame per call so normal animation ticking dispatches completion.
	auto AdvanceFrames = [&](float Seconds)
	{
		constexpr float Step = 0.01f;
		for (int32 Frame = 0; Frame < FMath::CeilToInt(Seconds / Step); ++Frame)
		{
			F.TestWorld.Advance(0.01f);
		}
	};
	const bool bShort = Parameters == TEXT("Short");
	const float MontageLength = Montage->GetPlayLength();
	const float PlayRate = bShort ? 1.f : MontageLength / 4.f;
	// Short means shorter than the guard; play at the natural rate with ample completion margin.
	const float GuardDuration = bShort ? MontageLength + Montage->BlendOut.GetBlendTime() + 0.5f : 0.75f;
	AddInfo(FString::Printf(TEXT("Montage play length: %g s; play rate: %g; guard duration: %g s"),
		MontageLength, PlayRate, GuardDuration));
	SetObject(F.Guard, TEXT("Montage"), Montage);
	SetFloat(F.Guard, TEXT("MontagePlayRate"), PlayRate);
	SetFloat(F.Guard, TEXT("GuardDuration"), GuardDuration);
	TestEqual(TEXT("Guard activates"), F.Send(Event_Input_Skill_W), 1);
	TestTrue(TEXT("Real montage plays"), Anim->Montage_IsPlaying(Montage));
	if (bShort)
	{
		int32 NormalCompletions = 0;
		bool bGuardActiveAtCompletion = false;
		bool bArmorAtCompletion = false;
		float CompletionTime = 0.f;
		const float StartTime = F.TestWorld.Get().GetTimeSeconds();
		auto* TaskEndDelegate = Anim->Montage_GetEndedDelegate(Montage);
		if (!TestNotNull(TEXT("Montage has an end delegate"), TaskEndDelegate)) { return false; }
		FOnMontageEnded OriginalEndDelegate = *TaskEndDelegate;
		// Observe the native end delegate while preserving the ability task's completion callback.
		FOnMontageEnded ObservedEndDelegate = FOnMontageEnded::CreateLambda([&, OriginalEndDelegate](UAnimMontage* EndedMontage, bool bInterrupted)
		{
			OriginalEndDelegate.ExecuteIfBound(EndedMontage, bInterrupted);
			if (EndedMontage == Montage && !bInterrupted)
			{
				++NormalCompletions;
				CompletionTime = F.TestWorld.Get().GetTimeSeconds() - StartTime;
				bGuardActiveAtCompletion = F.Guard->IsActive();
				bArmorAtCompletion = F.ASC->HasMatchingGameplayTag(Status_SuperArmor);
			}
		});
		Anim->Montage_SetEndDelegate(ObservedEndDelegate, Montage);
		const float InitialPosition = Anim->Montage_GetPosition(Montage);
		AdvanceFrames(0.04f);
		const float AdvancedPosition = Anim->Montage_GetPosition(Montage);
		AddInfo(FString::Printf(TEXT("Montage position after first advance (0.04 s): %g; initial position: %g"),
			AdvancedPosition, InitialPosition));
		TestTrue(TEXT("Short montage animation time advances"), AdvancedPosition > InitialPosition);
		// Wait for natural completion, with a deadline before the guard's timer can end playback.
		while (NormalCompletions == 0 && F.TestWorld.Get().GetTimeSeconds() - StartTime < GuardDuration - 0.25f)
		{
			F.TestWorld.Advance(0.01f);
		}
		TestEqual(TEXT("Short montage completes normally once"), NormalCompletions, 1);
		TestTrue(TEXT("Normal completion occurs before GuardDuration"), CompletionTime > 0.f && CompletionTime < GuardDuration);
		TestFalse(TEXT("Short montage already finished"), Anim->Montage_IsActive(Montage));
		TestTrue(TEXT("Guard active when completion delegate ran"), bGuardActiveAtCompletion);
		TestTrue(TEXT("Armor present when completion delegate ran"), bArmorAtCompletion);
		AdvanceFrames(0.1f);
		TestEqual(TEXT("No duplicate montage completion afterwards"), NormalCompletions, 1);
		TestTrue(TEXT("Guard remains active after montage completion"), F.Guard->IsActive());
		TestTrue(TEXT("Armor remains active after montage completion"), F.ASC->HasMatchingGameplayTag(Status_SuperArmor));
		TestEqual(TEXT("Guard has not ended early"), F.EndTimes.Num(), 0);
		// Also restore on failure, before captured stack variables can go out of scope.
		Anim->Montage_SetEndDelegate(OriginalEndDelegate, Montage);
		AdvanceFrames(FMath::Max(0.f, GuardDuration - (F.TestWorld.Get().GetTimeSeconds() - StartTime) - 0.02f));
		TestTrue(TEXT("Guard active just before GuardDuration"), F.Guard->IsActive());
		AdvanceFrames(0.04f);
		if (TestEqual(TEXT("Guard ends once after the short montage"), F.EndTimes.Num(), 1))
		{
			TestTrue(TEXT("Guard ends at GuardDuration despite early montage completion"),
				FMath::IsNearlyEqual(F.EndTimes[0] - StartTime, GuardDuration, 0.011f));
			TestFalse(TEXT("Guard finishes normally"), F.CanceledEnds[0]);
		}
	}
	else
	{
		AdvanceFrames(0.2f);
		TestTrue(TEXT("Long montage still plays before end"), Anim->Montage_IsPlaying(Montage));
		if (Parameters == TEXT("Canceled")) { F.ASC->CancelAbilityHandle(F.GuardHandle); }
		else { AdvanceFrames(0.57f); }
		TestFalse(TEXT("Ability ends despite long montage"), F.Guard->IsActive());
		AdvanceFrames(Montage->BlendOut.GetBlendTime() + 0.1f);
		// Montage_IsActive turns false as soon as a stop is requested; the instance is removed only after the blend-out.
		TestNull(TEXT("Remaining montage finished its blend-out"), Anim->GetInstanceForMontage(Montage));
	}
	TestFalse(TEXT("Guard ended"), F.Guard->IsActive());
	TestFalse(TEXT("Armor removed"), F.ASC->HasMatchingGameplayTag(Status_SuperArmor));
	TestEqual(TEXT("Effect removed"), F.ShieldEffectCount(), 0);
	return true;
}
#endif
