#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AIController.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "AbilitySystem/Abilities/ProjectRAbility_Dodge.h"
#include "AbilitySystem/Abilities/ProjectRAbility_HitReact.h"
#include "AbilitySystem/Abilities/ProjectRAbility_SkillLeap.h"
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
#include "GameFramework/RootMotionSource.h"
#include "NiagaraComponent.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestCharacter.h"
#include "Tests/Support/ProjectRTestSkills.h"
#include "Tests/Support/ProjectRTestWorld.h"
#include "UObject/UnrealType.h"

namespace ProjectRLeapStrikeTests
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
	UProjectRAbility_SkillLeap* Leap;
	UDataTable* Table;
	FGameplayAbilitySpecHandle Handle;
	TArray<bool> CanceledEnds;
	FDelegateHandle EndDelegate;
	UBoxComponent* Floor;

	FFixture()
	{
		Character = Spawn(FVector::ZeroVector, 0);
		ASC = CastChecked<UProjectRAbilitySystemComponent>(Character->GetAbilitySystemComponent());
		auto* Set = NewObject<UProjectRAbilitySet>(Character);
		Set->Abilities = {{UProjectRAbility_SkillLeap::StaticClass(), Event_Input_Skill_R},
			{UProjectRAbility_Dodge::StaticClass(), Event_Input_Dodge},
			{UProjectRAbility_HitReact::StaticClass(), Event_Hit_React}};
		Set->GiveToAbilitySystem(*ASC);
		auto* Spec = ASC->FindAbilitySpecFromClass(UProjectRAbility_SkillLeap::StaticClass());
		Handle = Spec->Handle;
		Leap = CastChecked<UProjectRAbility_SkillLeap>(Spec->GetPrimaryInstance());
		Table = NewObject<UDataTable>(Leap);
		Table->RowStruct = FProjectRSkillRow::StaticStruct();
		FProjectRSkillRow Values;
		Values.Damage = 15.f;
		Values.Cooldown = 8.f;
		Values.Range = 600.f;
		Values.SizeScale = 1.f;
		Table->AddRow(TEXT("Knight_R"), Values);
		auto* Row = FindFProperty<FStructProperty>(Leap->GetClass(), TEXT("SkillRow"))->ContainerPtrToValuePtr<FDataTableRowHandle>(Leap);
		Row->DataTable = Table;
		Row->RowName = TEXT("Knight_R");
		*FindFProperty<FStructProperty>(Leap->GetClass(), TEXT("CooldownTag"))->ContainerPtrToValuePtr<FGameplayTag>(Leap) = Cooldown_Skill_R;
		SetFloat(Leap, TEXT("CooldownDuration"), 8.f);
		EndDelegate = ASC->OnAbilityEnded.AddLambda([this](const FAbilityEndedData& Data)
		{
			if (Data.AbilityThatEnded == Leap) { CanceledEnds.Add(Data.bWasCancelled); }
		});
		Floor = Wall(FVector(500.f, 0.f, -Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 12.f), FVector(3000.f, 3000.f, 10.f));
		Character->GetCharacterMovement()->GravityScale = 1.f;
		Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		TestWorld.Advance(0.05f);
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

	void Start(TOptional<FVector> Point = FVector(600.f, 0.f, 0.f))
	{
		Send(Event_Input_Skill_R);
		// Confirmation must supply the landing location before the base handles it.
		Send(Event_Input_Confirm, Point);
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
		Modifier.TargetSkillID = TEXT("Knight_R");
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

void AdvanceToLanding(FFixture& F)
{
	for (int32 Index = 0; Index < 150 && F.ASC->HasMatchingGameplayTag(Status_SuperArmor); ++Index)
	{
		F.TestWorld.Advance(0.01f);
	}
}

void ExpectEnd(FAutomationTestBase& Test, FFixture& F, bool bCanceled = false)
{
	F.TestWorld.Advance(0.2f);
	Test.TestFalse(TEXT("Ability ended"), F.Leap->IsActive());
	Test.TestEqual(TEXT("Ability ends exactly once"), F.CanceledEnds.Num(), 1);
	if (F.CanceledEnds.Num()) { Test.TestEqual(TEXT("End cancellation flag"), F.CanceledEnds[0], bCanceled); }
	Test.TestTrue(TEXT("Cooldown retained"), F.ASC->HasMatchingGameplayTag(Cooldown_Skill_R));
	const TSharedPtr<FRootMotionSource> Source = F.Character->GetCharacterMovement()->GetRootMotionSource(TEXT("LeapStrike"));
	// Removal is deferred by movement; a montage blend-out may still own other root motion.
	Test.TestTrue(TEXT("Leap source removed or queued for removal"), !Source.IsValid() || Source->Status.HasFlag(ERootMotionSourceStatusFlags::MarkedForRemoval));
}
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRLeapDistanceTest, "ProjectR.Combat.LeapStrike.Distance", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRLeapDistanceTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("NearClick"), TEXT("ExactRange"), TEXT("Clamped"), TEXT("RangeModifier"), TEXT("SizeModifier"), TEXT("NoLocation"), TEXT("OverlappingPoint"), TEXT("NoNavigationFallback"), TEXT("Snapshot"), TEXT("RepeatConfirmIgnored")};
	Names.Append(Cases); Commands.Append(Cases);
}
bool FProjectRLeapDistanceTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRLeapStrikeTests;
	FFixture F;
	const bool bInPlace = Parameters == TEXT("NoLocation") || Parameters == TEXT("OverlappingPoint");
	const bool bRange = Parameters == TEXT("RangeModifier");
	if (bRange) { F.Modifier(EProjectRSkillStat::Range); }
	if (Parameters == TEXT("SizeModifier")) { F.Modifier(EProjectRSkillStat::SizeScale); }
	const FVector Start = F.Character->GetActorLocation();
	F.Character->SetActorRotation(FRotator(0.f, 67.f, 0.f));
	const FVector ExpectedOffset = bInPlace ? FVector::ZeroVector : Parameters == TEXT("NearClick") ? FVector(0.f, 120.f, 0.f) : FVector(bRange ? 1200.f : 600.f, 0.f, 0.f);
	TOptional<FVector> Point = Start + ExpectedOffset;
	if (Parameters == TEXT("Clamped") || bRange) { Point = Start + FVector(1500.f, 0.f, 500.f); }
	if (Parameters == TEXT("NoLocation")) { Point.Reset(); }
	TestNull(TEXT("Fixture exercises navigation fallback"), F.TestWorld.Get().GetNavigationSystem());
	F.Start(Point);
	TestTrue(TEXT("Confirmation commits"), F.Leap->WasCommittedThisActivation());
	if (Parameters == TEXT("RepeatConfirmIgnored")) { F.Send(Event_Input_Confirm, Start + FVector(0.f, -120.f, 0.f)); }
	if (Parameters == TEXT("Snapshot")) { F.Table->FindRow<FProjectRSkillRow>(TEXT("Knight_R"), TEXT("Test"))->Range = 20.f; }
	TestTrue(TEXT("Facing uses landing direction or stays unchanged in place"), FMath::IsNearlyEqual(F.Character->GetActorRotation().Yaw,
		bInPlace ? 67.f : Parameters == TEXT("NearClick") ? 90.f : 0.f, 0.1f));
	F.TestWorld.Advance(0.3f);
	TestTrue(TEXT("Reached airborne height"), F.Character->GetActorLocation().Z > Start.Z + 200.f);
	TestTrue(TEXT("Still active in the air"), F.Leap->IsActive());
	F.TestWorld.Advance(0.65f);
	// The jump force keeps moving until the landing is detected, which adds up to one 10 ms step of travel.
	const double OneStep = ExpectedOffset.Size2D() / 0.6 * 0.01;
	TestTrue(TEXT("Lands at horizontal clicked/clamped distance"), FVector::Dist2D(F.Character->GetActorLocation(), Start + ExpectedOffset) < OneStep + 5.0);
	TestTrue(TEXT("Lands on floor"), F.Character->GetCharacterMovement()->IsMovingOnGround());
	TestEqual(TEXT("Original overlap response restored"), F.Character->GetCapsuleComponent()->GetCollisionResponseToChannel(ECC_Pawn), ECR_Overlap);
	TestFalse(TEXT("Leap armor removed"), F.ASC->HasMatchingGameplayTag(Status_SuperArmor));
	ExpectEnd(*this, F);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRLeapImpactTest, "ProjectR.Combat.LeapStrike.Impact", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRLeapImpactTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("AllTargets"), TEXT("SizeRadius"), TEXT("Ally"), TEXT("Dead"), TEXT("Dodge"), TEXT("Invincible"), TEXT("InPlace"), TEXT("EnemyInPath")};
	Names.Append(Cases); Commands.Append(Cases);
}
bool FProjectRLeapImpactTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRLeapStrikeTests;
	FFixture F;
	const bool bInPlace = Parameters == TEXT("InPlace");
	const bool bSize = Parameters == TEXT("SizeRadius");
	const bool bImmune = Parameters == TEXT("Ally") || Parameters == TEXT("Dead") || Parameters == TEXT("Dodge") || Parameters == TEXT("Invincible");
	if (bSize) { F.Modifier(EProjectRSkillStat::SizeScale); }
	const FVector Landing(bInPlace ? 0.f : 600.f, 0.f, 0.f);
	auto* Target = F.Spawn(Landing + FVector(0.f, 180.f, 0.f), Parameters == TEXT("Ally") ? 0 : 1);
	auto* Second = F.Spawn(Landing + FVector(0.f, -180.f, 0.f));
	auto* Edge = F.Spawn(Landing + FVector(0.f, 400.f, 0.f));
	auto* Outside = F.Spawn(Landing + FVector(0.f, 650.f, 0.f));
	auto* TakeoffTarget = bInPlace ? nullptr : F.Spawn(FVector(0.f, 150.f, 0.f));
	if (Parameters == TEXT("Dead")) { Target->GetAbilitySystemComponent()->AddLooseGameplayTag(State_Dead); }
	if (Parameters == TEXT("Dodge")) { Target->GetAbilitySystemComponent()->AddLooseGameplayTag(State_Dodge); }
	if (Parameters == TEXT("Invincible")) { Target->GetAbilitySystemComponent()->AddLooseGameplayTag(Status_Invincible); }
	AProjectRTestCharacter* PathTarget = nullptr;
	if (Parameters == TEXT("EnemyInPath"))
	{
		PathTarget = F.Spawn(FVector(250.f, 0.f, 0.f));
		PathTarget->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		F.Character->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	}
	F.Start(bInPlace ? TOptional<FVector>() : TOptional<FVector>(Landing));
	if (TakeoffTarget) { TestEqual(TEXT("No damage to eligible hostile at takeoff"), FFixture::Health(TakeoffTarget), 100.f); }
	TestEqual(TEXT("Pawns ignored while leaping"), F.Character->GetCapsuleComponent()->GetCollisionResponseToChannel(ECC_Pawn), ECR_Ignore);
	F.TestWorld.Advance(0.3f);
	TestTrue(TEXT("Actually airborne before checking no early damage"), F.Character->GetActorLocation().Z > 200.f);
	TestEqual(TEXT("No damage before landing"), FFixture::Health(Target), 100.f);
	TestEqual(TEXT("No early area damage"), FFixture::Health(Second), 100.f);
	if (TakeoffTarget) { TestEqual(TEXT("Traversal never damages takeoff hostile"), FFixture::Health(TakeoffTarget), 100.f); }
	F.TestWorld.Advance(0.6f);
	TestEqual(TEXT("Hostile target damage only when eligible"), FFixture::Health(Target), bImmune ? 100.f : 85.f);
	TestEqual(TEXT("Every hostile in circle hit"), FFixture::Health(Second), 85.f);
	TestEqual(TEXT("Size changes radius"), FFixture::Health(Edge), bSize ? 85.f : 100.f);
	TestEqual(TEXT("Outside enlarged circle untouched"), FFixture::Health(Outside), 100.f);
	TestTrue(TEXT("Size and enemy in path do not change travel distance"), FVector::Dist2D(F.Character->GetActorLocation(), Landing) < 15.f);
	if (PathTarget) { TestEqual(TEXT("Path enemy neither blocks nor receives traversal damage"), FFixture::Health(PathTarget), 100.f); }
	TestEqual(TEXT("Exact previous pawn response restored"), F.Character->GetCapsuleComponent()->GetCollisionResponseToChannel(ECC_Pawn), PathTarget ? ECR_Block : ECR_Overlap);
	F.TestWorld.Advance(0.6f);
	TestEqual(TEXT("Impact damage happens once"), FFixture::Health(Second), 85.f);
	ExpectEnd(*this, F);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRLeapArmorTest, "ProjectR.Combat.LeapStrike.SuperArmor", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRLeapArmorTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("OwnArmor"), TEXT("OtherSourceBefore"), TEXT("OtherSourceDuring")};
	Names.Append(Cases); Commands.Append(Cases);
}
bool FProjectRLeapArmorTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRLeapStrikeTests;
	FFixture F;
	SetFloat(F.Leap, TEXT("CastDuration"), 2.f);
	const bool bOther = Parameters != TEXT("OwnArmor");
	if (Parameters == TEXT("OtherSourceBefore")) { F.ASC->AddLooseGameplayTag(Status_SuperArmor); }
	F.Start();
	F.TestWorld.Advance(0.15f);
	if (Parameters == TEXT("OtherSourceDuring")) { F.ASC->AddLooseGameplayTag(Status_SuperArmor); }
	TestEqual(TEXT("Leap owns one additional armor count"), F.ASC->GetTagCount(Status_SuperArmor), bOther ? 2 : 1);
	F.Damage(10.f);
	TestEqual(TEXT("Armor still allows incoming damage"), FFixture::Health(F.Character), 90.f);
	TestTrue(TEXT("Hit react cannot cancel leap"), F.Leap->IsActive());
	TestFalse(TEXT("No hit stun during leap"), F.ASC->HasMatchingGameplayTag(Status_HitStun));
	// Another source keeps the tag present, so wait on movement rather than tag presence.
	F.TestWorld.Advance(0.8f);
	TestTrue(TEXT("Has landed"), F.Character->GetCharacterMovement()->IsMovingOnGround());
	TestEqual(TEXT("Only leap's armor removed at landing"), F.ASC->GetTagCount(Status_SuperArmor), bOther ? 1 : 0);
	TestTrue(TEXT("Action phase is still running"), F.Leap->IsActive());
	if (bOther) { F.ASC->RemoveLooseGameplayTag(Status_SuperArmor); }
	F.Damage(10.f);
	TestEqual(TEXT("Post-landing hit deals damage too"), FFixture::Health(F.Character), 80.f);
	TestFalse(TEXT("Post-landing hit react cancels remaining action"), F.Leap->IsActive());
	ExpectEnd(*this, F, true);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRLeapCancelTest, "ProjectR.Combat.LeapStrike.CancelCleanup", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRLeapCancelTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Dodge"), TEXT("Death"), TEXT("Remove"), TEXT("Cancel"), TEXT("IgnoredPawnResponse")};
	Names.Append(Cases); Commands.Append(Cases);
}
bool FProjectRLeapCancelTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRLeapStrikeTests;
	FFixture F;
	const ECollisionResponse OriginalResponse = Parameters == TEXT("IgnoredPawnResponse") ? ECR_Ignore : ECR_Block;
	F.Character->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, OriginalResponse);
	auto* LandingTarget = F.Spawn(FVector(600.f, 150.f, 0.f));
	auto* NearbyTarget = F.Spawn(FVector(100.f, 150.f, 0.f));
	F.Start();
	F.TestWorld.Advance(0.15f);
	TestTrue(TEXT("Moving upward before cancel"), F.Character->GetActorLocation().Z > 100.f && F.Character->GetActorLocation().X > 100.f);
	TestTrue(TEXT("Ability active before cancel"), F.Leap->IsActive());
	if (Parameters == TEXT("Dodge"))
	{
		TestEqual(TEXT("Dodge can cancel mid-leap"), F.Send(Event_Input_Dodge), 1);
		// Cancel dodge's replacement source so remaining leap movement cannot hide behind it.
		F.ASC->CancelAbilityHandle(F.ASC->FindAbilitySpecFromClass(UProjectRAbility_Dodge::StaticClass())->Handle);
	}
	else if (Parameters == TEXT("Death")) { F.Damage(1000.f); }
	else if (Parameters == TEXT("Remove")) { F.ASC->ClearAbility(F.Handle); }
	else { F.ASC->CancelAbilityHandle(F.Handle); }
	TestFalse(TEXT("Leap ended immediately"), F.Leap->IsActive());
	TestEqual(TEXT("Pawn response restored on interruption"), F.Character->GetCapsuleComponent()->GetCollisionResponseToChannel(ECC_Pawn), OriginalResponse);
	TestFalse(TEXT("Armor removed on interruption"), F.ASC->HasMatchingGameplayTag(Status_SuperArmor));
	TestTrue(TEXT("Leap velocity cleared immediately"), F.Character->GetVelocity().IsNearlyZero());
	const FVector Stopped = F.Character->GetActorLocation();
	F.TestWorld.Advance(0.2f);
	if (Parameters != TEXT("Death"))
	{
		TestTrue(TEXT("Canceled leap falls under gravity"), F.Character->GetActorLocation().Z < Stopped.Z - 5.f);
	}
	TestTrue(TEXT("No horizontal leap movement after cancel"), FVector::Dist2D(Stopped, F.Character->GetActorLocation()) < 1.f);
	F.TestWorld.Advance(1.7f);
	TestEqual(TEXT("No delayed damage at original landing"), FFixture::Health(LandingTarget), 100.f);
	TestEqual(TEXT("No impact when canceled character falls nearby"), FFixture::Health(NearbyTarget), 100.f);
	// ClearAbility reports not canceled in the engine, unlike explicit interruptions.
	ExpectEnd(*this, F, Parameters != TEXT("Remove"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRLeapLowerGroundTest, "ProjectR.Combat.LeapStrike.LowerGround", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRLeapLowerGroundTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRLeapStrikeTests;
	FFixture F;
	const float StartZ = F.Character->GetActorLocation().Z;
	// Small takeoff platform above a lower floor. The duration must not end the force.
	F.Floor->SetBoxExtent(FVector(100.f, 1000.f, 10.f));
	F.Floor->GetOwner()->SetActorLocation(FVector(-80.f, 0.f, -F.Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 12.f));
	F.Wall(FVector(700.f, 0.f, -F.Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 312.f), FVector(2000.f, 2000.f, 10.f));
	auto* Target = F.Spawn(FVector(760.f, 150.f, -300.f));
	F.Start();
	F.TestWorld.Advance(0.62f);
	TestTrue(TEXT("Still airborne after configured duration"), F.Character->GetCharacterMovement()->IsFalling());
	TestTrue(TEXT("Ability waits for actual lower landing"), F.Leap->IsActive());
	TestEqual(TEXT("No impact at duration boundary"), FFixture::Health(Target), 100.f);
	F.TestWorld.Advance(0.65f);
	TestTrue(TEXT("Landed on lower floor"), F.Character->GetCharacterMovement()->IsMovingOnGround() && F.Character->GetActorLocation().Z < StartZ - 280.f);
	TestEqual(TEXT("Damage at lower landing"), FFixture::Health(Target), 85.f);
	TestEqual(TEXT("Pawn response restored below"), F.Character->GetCapsuleComponent()->GetCollisionResponseToChannel(ECC_Pawn), ECR_Overlap);
	ExpectEnd(*this, F);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRLeapPrerequisiteTest, "ProjectR.Combat.LeapStrike.Prerequisites", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRLeapPrerequisiteTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("NoMovement"), TEXT("NoValues"), TEXT("NeverLands"), TEXT("NeverLandsLongAction")};
	Names.Append(Cases); Commands.Append(Cases);
}
bool FProjectRLeapPrerequisiteTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRLeapStrikeTests;
	FFixture F;
	const bool bTimeout = Parameters.StartsWith(TEXT("NeverLands"));
	const bool bMissingMovement = Parameters == TEXT("NoMovement");
	UCharacterMovementComponent* SavedMovement = F.Character->GetCharacterMovement();
	if (Parameters == TEXT("NoValues"))
	{
		auto* Row = FindFProperty<FStructProperty>(F.Leap->GetClass(), TEXT("SkillRow"))->ContainerPtrToValuePtr<FDataTableRowHandle>(F.Leap);
		Row->DataTable = nullptr;
		Row->RowName = NAME_None;
	}
	if (bMissingMovement)
	{
		SavedMovement->SetComponentTickEnabled(false);
		FindFProperty<FObjectPropertyBase>(F.Character->GetClass(), TEXT("CharacterMovement"))->SetObjectPropertyValue_InContainer(F.Character, nullptr);
	}
	if (bTimeout)
	{
		F.Floor->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (Parameters == TEXT("NeverLandsLongAction")) { SetFloat(F.Leap, TEXT("CastDuration"), 5.f); }
		AddExpectedError(TEXT("Ability failed ProjectRAbility_SkillLeap: Leap landing timeout"), EAutomationExpectedErrorFlags::Contains, 1);
	}
	auto* Nearby = F.Spawn(FVector(0.f, 160.f, 0.f));
	auto* Landing = F.Spawn(FVector(600.f, 160.f, 0.f));
	const FVector Start = F.Character->GetActorLocation();
	F.Start();
	F.TestWorld.Advance(0.3f);
	TestTrue(TEXT("Normal action runs even without prerequisites"), F.Leap->IsActive());
	TestEqual(TEXT("No premature damage near owner"), FFixture::Health(Nearby), 100.f);
	if (!bTimeout)
	{
		TestTrue(TEXT("Missing prerequisite causes no leap"), Start.Equals(F.Character->GetActorLocation(), 1.f));
		TestFalse(TEXT("Missing prerequisite grants no armor"), F.ASC->HasMatchingGameplayTag(Status_SuperArmor));
		TestFalse(TEXT("Missing prerequisite adds no root motion"), SavedMovement->HasRootMotionSources());
	}
	else
	{
		TestTrue(TEXT("Timeout scenario actually started leap"), F.Character->GetActorLocation().Z > Start.Z + 200.f);
		F.TestWorld.Advance(1.2f);
		TestTrue(TEXT("Not timed out before duration plus one second"), F.Leap->IsActive());
	}
	F.TestWorld.Advance(0.4f);
	TestEqual(TEXT("No impact damage without prerequisites or landing"), FFixture::Health(Landing), 100.f);
	if (bMissingMovement)
	{
		FindFProperty<FObjectPropertyBase>(F.Character->GetClass(), TEXT("CharacterMovement"))->SetObjectPropertyValue_InContainer(F.Character, SavedMovement);
		SavedMovement->SetComponentTickEnabled(true);
	}
	TestFalse(TEXT("No armor after end"), F.ASC->HasMatchingGameplayTag(Status_SuperArmor));
	TestEqual(TEXT("Response restored after timeout/rejection"), F.Character->GetCapsuleComponent()->GetCollisionResponseToChannel(ECC_Pawn), ECR_Overlap);
	ExpectEnd(*this, F, bTimeout);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRLeapActionTest, "ProjectR.Combat.LeapStrike.ActionPhase", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRLeapActionTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("LandSection"), TEXT("MissingSection"), TEXT("ActionFinishedBeforeLanding"), TEXT("HitWindowsDoNotDamage"), TEXT("HitWindowTrail")};
	Names.Append(Cases); Commands.Append(Cases);
}
bool FProjectRLeapActionTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRLeapStrikeTests;
	FFixture F;
	const bool bMontage = Parameters == TEXT("LandSection") || Parameters == TEXT("MissingSection");
	const bool bShort = Parameters == TEXT("ActionFinishedBeforeLanding");
	SetFloat(F.Leap, TEXT("CastDuration"), bShort ? 0.02f : 2.f);
	UAnimMontage* Montage = nullptr;
	UAnimInstance* Anim = nullptr;
	if (bMontage)
	{
		auto* Mesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/KayKit/Adventurers/SK_Knight.SK_Knight"));
		auto* Original = LoadObject<UAnimMontage>(nullptr, TEXT("/Game/ProjectR/Characters/Player/AM_BasicAttack.AM_BasicAttack"));
		if (!TestNotNull(TEXT("Knight mesh"), Mesh) || !TestNotNull(TEXT("Existing montage"), Original)) { return false; }
		Montage = DuplicateObject<UAnimMontage>(Original, F.Leap);
		Montage->CompositeSections.Reset();
		Montage->AddAnimCompositeSection(TEXT("Leap"), 0.f);
		if (Parameters == TEXT("LandSection")) { Montage->AddAnimCompositeSection(TEXT("Slam"), Montage->GetPlayLength() * 0.5f); }
		F.Character->GetMesh()->SetSkeletalMesh(Mesh);
		F.Character->GetMesh()->SetAnimInstanceClass(UProjectRAnimInstance::StaticClass());
		Anim = F.Character->GetMesh()->GetAnimInstance();
		if (!TestNotNull(TEXT("Animation instance"), Anim)) { return false; }
		FindFProperty<FObjectPropertyBase>(F.Leap->GetClass(), TEXT("Montage"))->SetObjectPropertyValue_InContainer(F.Leap, Montage);
	}
	auto* Target = F.Spawn(FVector(600.f, 150.f, 0.f));
	F.Start();
	if (bMontage)
	{
		TestTrue(TEXT("Real montage is playing"), Anim->Montage_IsPlaying(Montage));
		Anim->Montage_SetNextSection(TEXT("Leap"), TEXT("Leap"), Montage);
	}
	F.TestWorld.Advance(0.3f);
	TestTrue(TEXT("Action finishing does not end airborne ability"), F.Leap->IsActive());
	TestTrue(TEXT("Actually airborne"), F.Character->GetActorLocation().Z > 200.f);
	TestEqual(TEXT("No damage at action phase completion"), FFixture::Health(Target), 100.f);
	const bool bTrail = Parameters == TEXT("HitWindowTrail");
	if (Parameters == TEXT("HitWindowsDoNotDamage") || bTrail)
	{
		// A target at the current position makes the negative notify check sensitive.
		auto* AirTarget = F.Spawn(F.Character->GetActorLocation() + FVector(0.f, 100.f, 0.f));
		Montage = NewObject<UAnimMontage>(F.Leap);
		FindFProperty<FObjectPropertyBase>(F.Leap->GetClass(), TEXT("ActionPhaseMontage"))->SetObjectPropertyValue_InContainer(F.Leap, Montage);
		auto* Notify = NewObject<UProjectRAnimNotifyState_HitWindow>(F.Leap);
		auto* TrailProperty = FindFProperty<FObjectPropertyBase>(F.Leap->GetClass(), TEXT("ActiveTrail"));
		if (bTrail && !TestNotNull(TEXT("ActiveTrail property"), TrailProperty)) { return false; }
		auto InjectTrail = [&]()
		{
			auto* Trail = NewObject<UNiagaraComponent>(F.Character);
			F.Character->AddInstanceComponent(Trail);
			Trail->RegisterComponent();
			TrailProperty->SetObjectPropertyValue_InContainer(F.Leap, Trail);
		};
		if (bTrail) { InjectTrail(); }
		Notify->NotifyBegin(F.Character->GetMesh(), Montage, 0.1f, FAnimNotifyEventReference());
		TestEqual(TEXT("Montage window cannot damage a nearby airborne target"), FFixture::Health(AirTarget), 100.f);
		if (bTrail)
		{
			TestNull(TEXT("NotifyBegin clears previous trail"), TrailProperty->GetObjectPropertyValue_InContainer(F.Leap));
			InjectTrail();
		}
		Notify->NotifyEnd(F.Character->GetMesh(), Montage, FAnimNotifyEventReference());
		if (bTrail)
		{
			TestNull(TEXT("NotifyEnd clears current trail"), TrailProperty->GetObjectPropertyValue_InContainer(F.Leap));
			TestEqual(TEXT("Window end does not damage nearby target"), FFixture::Health(AirTarget), 100.f);
		}
	}
	AdvanceToLanding(F);
	TestEqual(TEXT("Landing damages once"), FFixture::Health(Target), 85.f);
	TestTrue(TEXT("Landed physically"), F.Character->GetCharacterMovement()->IsMovingOnGround());
	TestFalse(TEXT("Armor gone before action finishes"), F.ASC->HasMatchingGameplayTag(Status_SuperArmor));
	if (bShort || Parameters == TEXT("MissingSection"))
	{
		TestFalse(TEXT("No remaining action or section ends ability"), F.Leap->IsActive());
	}
	else
	{
		TestTrue(TEXT("Landing waits for remaining action"), F.Leap->IsActive());
		if (bMontage) { TestEqual(TEXT("Montage jumped to Slam"), Anim->Montage_GetCurrentSection(Montage), FName(TEXT("Slam"))); }
		// Isolate the same completion path from mapless-world montage advancement.
		F.Leap->ProcessEvent(F.Leap->FindFunctionChecked(TEXT("HandleActionPhaseFinished")), nullptr);
	}
	F.TestWorld.Advance(0.7f);
	TestEqual(TEXT("No repeat impact after action"), FFixture::Health(Target), 85.f);
	ExpectEnd(*this, F);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRLeapEffectsTest, "ProjectR.Combat.LeapStrike.OnHitEffects", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRLeapEffectsTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Applied"), TEXT("Invincible"), TEXT("LethalOnHit"), TEXT("CancelFromDamage"), TEXT("CancelFromEffect")};
	Names.Append(Cases); Commands.Append(Cases);
}
bool FProjectRLeapEffectsTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRLeapStrikeTests;
	FFixture F;
	auto* Target = F.Spawn(FVector(600.f, 160.f, 0.f));
	auto* Component = NewObject<UProjectRSkillModifierComponent>(F.Character);
	F.Character->AddInstanceComponent(Component);
	Component->RegisterComponent();
	FProjectRSkillModifier Modifier;
	Modifier.TargetSkillID = TEXT("Knight_R");
	const bool bLethal = Parameters == TEXT("LethalOnHit");
	Modifier.OnHitEffects.Add({bLethal ? UProjectRGameplayEffect_Damage::StaticClass() : UProjectRGameplayEffect_TestSkillOnHitHealth::StaticClass(), bLethal ? 200.f : -7.f});
	const FProjectRSkillModifierHandle ModifierHandle = Component->AddModifier(Modifier);
	auto* TargetASC = Target->GetAbilitySystemComponent();
	const bool bImmune = Parameters == TEXT("Invincible");
	if (bImmune) { TargetASC->AddLooseGameplayTag(Status_Invincible); }
	const bool bCancelDamage = Parameters == TEXT("CancelFromDamage");
	const bool bCancelEffect = Parameters == TEXT("CancelFromEffect");
	bool bRestoredBeforeDamage = false;
	const auto Delegate = TargetASC->GetGameplayAttributeValueChangeDelegate(UProjectRAttributeSet::GetHealthAttribute()).AddLambda(
		[&](const FOnAttributeChangeData& Change)
		{
			bRestoredBeforeDamage = !F.ASC->HasMatchingGameplayTag(Status_SuperArmor)
				&& F.Character->GetCapsuleComponent()->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Overlap;
			if ((bCancelDamage && Change.NewValue <= 85.f) || (bCancelEffect && Change.NewValue <= 78.f)) { F.ASC->CancelAbilityHandle(F.Handle); }
		});
	F.Start();
	// Confirm snapshots the effect too; removing the live modifier must not erase it.
	Component->RemoveModifier(ModifierHandle);
	F.TestWorld.Advance(0.3f);
	TestEqual(TEXT("On-hit effects wait for landing"), FFixture::Health(Target), 100.f);
	F.TestWorld.Advance(0.7f);
	TargetASC->GetGameplayAttributeValueChangeDelegate(UProjectRAttributeSet::GetHealthAttribute()).Remove(Delegate);
	TestEqual(TEXT("Effects follow successful impact only while active"), FFixture::Health(Target), bImmune ? 100.f : bLethal ? 0.f : bCancelDamage ? 85.f : 78.f);
	if (!bImmune) { TestTrue(TEXT("Collision and armor restored before damage callbacks"), bRestoredBeforeDamage); }
	TestTrue(TEXT("Landing movement completed even under reentrant cancel"), FVector::Dist2D(F.Character->GetActorLocation(), FVector(600.f, 0.f, 0.f)) < 15.f);
	ExpectEnd(*this, F, bCancelDamage || bCancelEffect);
	return true;
}
#endif

