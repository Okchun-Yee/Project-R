#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include <atomic>
#include "Misc/OutputDevice.h"
#include "Misc/OutputDeviceRedirector.h"
#include "AIController.h"
#include "AbilitySystem/Abilities/ProjectRAbility_BasicAttack.h"
#include "AbilitySystem/Abilities/ProjectRAbility_Dodge.h"
#include "AbilitySystem/Abilities/ProjectRAbility_HitReact.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "AbilitySystem/ProjectRAbilitySet.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "Animation/AnimMontage.h"
#include "Animation/ProjectRAnimInstance.h"
#include "Animation/ProjectRAnimNotifyState_HitWindow.h"
#include "Combat/ProjectRHitFeedback.h"
#include "Combat/ProjectRHitFeedbackComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Enemy/ProjectREnemyData.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "UObject/UObjectIterator.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestCharacter.h"
#include "Tests/Support/ProjectRTestEnemy.h"
#include "Tests/Support/ProjectRTestPlayerCharacter.h"
#include "Tests/Support/ProjectRTestWorld.h"
#include "UObject/UnrealType.h"

namespace ProjectRHitFeedbackEffectTests
{
using namespace ProjectRGameplayTags;

void SetObject(UObject* Object, const TCHAR* Name, UObject* Value)
{
	FindFProperty<FObjectPropertyBase>(Object->GetClass(), Name)->SetObjectPropertyValue_InContainer(Object, Value);
}

void Prepare(AProjectRCharacterBase& Character)
{
	SetObject(Character.GetHitFeedbackComponent(), TEXT("FlashMaterial"), UMaterial::GetDefaultMaterial(MD_Surface));
	Character.GetCharacterMovement()->GravityScale = 0.f;
	if (!Character.HasActorBegunPlay()) { Character.DispatchBeginPlay(); }
}

UMaterialInstanceDynamic* Flash(AProjectRCharacterBase& Character)
{
	return Cast<UMaterialInstanceDynamic>(Character.GetMesh()->GetOverlayMaterial());
}

float Opacity(const UMaterialInstanceDynamic* Instance)
{
	if (Instance)
	{
		for (const FScalarParameterValue& Value : Instance->ScalarParameterValues)
		{
			if (Value.ParameterInfo.Name == TEXT("FlashOpacity")) { return Value.ParameterValue; }
		}
	}
	return -1.f;
}

FLinearColor Color(const UMaterialInstanceDynamic* Instance)
{
	if (Instance)
	{
		for (const FVectorParameterValue& Value : Instance->VectorParameterValues)
		{
			if (Value.ParameterInfo.Name == TEXT("FlashColor")) { return Value.ParameterValue; }
		}
	}
	return FLinearColor::Transparent;
}

struct FFixture
{
	FProjectRTestWorld TestWorld{true};
	UWorld& World = TestWorld.Get();
	AProjectRTestCharacter& Attacker = *World.SpawnActor<AProjectRTestCharacter>();
	UAbilitySystemComponent& ASC = *Attacker.GetAbilitySystemComponent();
	FGameplayAbilitySpecHandle AttackHandle;
	UProjectRGameplayAbility* Attack = nullptr;
	UDataTable* Table = nullptr;
	UAnimMontage* FakeMontage = nullptr;
	UProjectRAnimNotifyState_HitWindow* Notify = nullptr;

	FFixture()
	{
		Attacker.SetTestTeamId(FGenericTeamId(0));
		World.SpawnActor<AAIController>()->Possess(&Attacker);
		Prepare(Attacker);
		AttackHandle = ASC.GiveAbility(FGameplayAbilitySpec(UProjectRAbility_BasicAttack::StaticClass(), 1));
		Attack = CastChecked<UProjectRGameplayAbility>(ASC.FindAbilitySpecFromHandle(AttackHandle)->GetPrimaryInstance());
		Table = NewObject<UDataTable>(Attack);
		Table->RowStruct = FProjectRHitFeedbackRow::StaticStruct();
		SetRow(0.2f);
		FDataTableRowHandle* Row = FindFProperty<FStructProperty>(Attack->GetClass(), TEXT("HitFeedback"))->ContainerPtrToValuePtr<FDataTableRowHandle>(Attack);
		Row->DataTable = Table;
		Row->RowName = TEXT("Light");
	}

	~FFixture() { ASC.CancelAllAbilities(); }

	void SetRow(float Stop)
	{
		FProjectRHitFeedbackRow Row;
		Row.HitStopTime = Stop;
		Row.FlashTime = 0.3f;
		Row.FlashColor = FLinearColor::Red;
		Table->AddRow(TEXT("Light"), Row);
	}

	AProjectRTestEnemy& Enemy(FVector Location = FVector(120.f, 0.f, 0.f))
	{
		const FTransform Transform(Location);
		AProjectRTestEnemy* Target = World.SpawnActorDeferred<AProjectRTestEnemy>(AProjectRTestEnemy::StaticClass(), Transform,
			nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		UProjectREnemyData* Data = NewObject<UProjectREnemyData>(Target);
		Data->MaxHealth = 100.f;
		Target->SetTestEnemyData(Data);
		Target->FinishSpawning(Transform);
		Prepare(*Target);
		return *Target;
	}

	bool Activate(bool bFakeWindow = true)
	{
		if (!ASC.TryActivateAbility(AttackHandle)) { return false; }
		if (bFakeWindow)
		{
			FakeMontage = NewObject<UAnimMontage>(Attack);
			SetObject(Attack, TEXT("ActionPhaseMontage"), FakeMontage);
			Notify = NewObject<UProjectRAnimNotifyState_HitWindow>(Attack);
		}
		return true;
	}

	void Window()
	{
		Notify->NotifyBegin(Attacker.GetMesh(), FakeMontage, 0.1f, FAnimNotifyEventReference());
		Notify->NotifyEnd(Attacker.GetMesh(), FakeMontage, FAnimNotifyEventReference());
	}

	void DamageAttacker(float Amount)
	{
		FGameplayEffectSpecHandle Spec = ASC.MakeOutgoingSpec(UProjectRGameplayEffect_Damage::StaticClass(), 1.f, ASC.MakeEffectContext());
		Spec.Data->SetSetByCallerMagnitude(SetByCaller_Damage, Amount);
		ASC.ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	}

	static float Health(const AProjectRCharacterBase& Character)
	{
		return Character.GetAbilitySystemComponent()->GetSetChecked<UProjectRAttributeSet>()->GetHealth();
	}
};
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRFlashEffectTest, "ProjectR.Combat.HitFeedbackEffect.Flash", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRFlashEffectTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Fade"), TEXT("Restart"), TEXT("HitStopped"), TEXT("Death"), TEXT("MissingMaterial"), TEXT("ZeroDuration")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRFlashEffectTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHitFeedbackEffectTests;
	FFixture F;
	UProjectRHitFeedbackComponent& Component = *F.Attacker.GetHitFeedbackComponent();
	TestFalse(TEXT("Tick initially off"), Component.IsComponentTickEnabled());
	if (Parameters == TEXT("MissingMaterial"))
	{
		SetObject(&Component, TEXT("FlashMaterial"), nullptr);
		AddExpectedError(TEXT("Missing flash material on"), EAutomationExpectedErrorFlags::Contains, 1);
		Component.PlayFlash(FLinearColor::Red, 0.2f);
		Component.PlayFlash(FLinearColor::White, 0.2f);
		TestNull(TEXT("No overlay without material"), Flash(F.Attacker));
		TestFalse(TEXT("Missing material leaves tick off"), Component.IsComponentTickEnabled());
		return true;
	}
	if (Parameters == TEXT("ZeroDuration"))
	{
		Component.PlayFlash(FLinearColor::Red, 0.f);
		Component.PlayFlash(FLinearColor::Red, -1.f);
		TestNull(TEXT("Nonpositive duration leaves no overlay"), Flash(F.Attacker));
		TestFalse(TEXT("No tick for nonpositive duration"), Component.IsComponentTickEnabled());
		return true;
	}
	USkeletalMeshComponent* Weapon = NewObject<USkeletalMeshComponent>(&F.Attacker);
	F.Attacker.AddInstanceComponent(Weapon);
	Weapon->SetupAttachment(F.Attacker.GetMesh());
	Weapon->RegisterComponent();
	UMaterialInterface* OriginalMaterial = F.Attacker.GetMesh()->GetMaterial(0);
	Component.PlayFlash(FLinearColor::Red, 0.4f);
	UMaterialInstanceDynamic* Instance = Flash(F.Attacker);
	if (!TestNotNull(TEXT("Dynamic overlay installed immediately"), Instance)) { return false; }
	TestEqual(TEXT("Initial full opacity"), Opacity(Instance), 0.7f);
	TestNull(TEXT("Attached weapon receives no overlay"), Weapon->GetOverlayMaterial());
	TestEqual(TEXT("Initial color"), Color(Instance), FLinearColor::Red);
	if (Parameters == TEXT("HitStopped")) { Component.StartHitStop(0.8f); }
	if (Parameters == TEXT("Death")) { F.DamageAttacker(100.f); TestTrue(TEXT("Character died"), F.Attacker.IsDead()); }
	F.TestWorld.Advance(0.2f);
	TestTrue(TEXT("Half opacity at half world time"), FMath::IsNearlyEqual(Opacity(Instance), 0.35f, 0.03f));
	if (Parameters == TEXT("Restart"))
	{
		Component.PlayFlash(FLinearColor::Green, 0.4f);
		TestTrue(TEXT("Reuses dynamic instance"), Flash(F.Attacker) == Instance);
		TestEqual(TEXT("Restart full opacity"), Opacity(Instance), 0.7f);
		TestEqual(TEXT("Restart color"), Color(Instance), FLinearColor::Green);
		Component.PlayFlash(FLinearColor::Blue, 0.f);
		TestEqual(TEXT("Zero call does not disturb active flash"), Color(Instance), FLinearColor::Green);
		F.TestWorld.Advance(0.2f);
		TestTrue(TEXT("Restart gets its own duration"), FMath::IsNearlyEqual(Opacity(Instance), 0.35f, 0.03f));
	}
	F.TestWorld.Advance(0.22f);
	TestNull(TEXT("Overlay removed at end"), F.Attacker.GetMesh()->GetOverlayMaterial());
	TestFalse(TEXT("Tick disabled at end"), Component.IsComponentTickEnabled());
	TestEqual(TEXT("Underlying material preserved"), F.Attacker.GetMesh()->GetMaterial(0), OriginalMaterial);
	TestNull(TEXT("Attached weapon remains untouched"), Weapon->GetOverlayMaterial());
	if (Parameters == TEXT("HitStopped")) { TestTrue(TEXT("Flash finished during hit stop"), Component.IsHitStopped()); }
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRHitStopEffectTest, "ProjectR.Combat.HitFeedbackEffect.HitStop", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRHitStopEffectTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Timer"), TEXT("ShorterOverlap"), TEXT("LongerOverlap"), TEXT("ZeroDuration"), TEXT("ExplicitStop"), TEXT("EndPlay")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRHitStopEffectTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHitFeedbackEffectTests;
	FFixture F;
	UProjectRHitFeedbackComponent& Component = *F.Attacker.GetHitFeedbackComponent();
	Component.StartHitStop(0.f);
	Component.StartHitStop(-1.f);
	TestFalse(TEXT("Nonpositive call does not stop"), Component.IsHitStopped());
	Component.StopHitStop();
	TestEqual(TEXT("Inactive stop leaves normal dilation"), F.Attacker.CustomTimeDilation, 1.f);
	Component.StartHitStop(0.4f);
	TestEqual(TEXT("Dilation becomes zero immediately"), F.Attacker.CustomTimeDilation, 0.f);
	F.TestWorld.Advance(0.1f);
	if (Parameters == TEXT("ShorterOverlap")) { Component.StartHitStop(0.05f); }
	if (Parameters == TEXT("LongerOverlap")) { Component.StartHitStop(0.6f); }
	if (Parameters == TEXT("ZeroDuration")) { Component.StartHitStop(0.f); Component.StartHitStop(-1.f); }
	if (Parameters == TEXT("ExplicitStop") || Parameters == TEXT("EndPlay"))
	{
		if (Parameters == TEXT("EndPlay")) { Component.DestroyComponent(); }
		else { Component.StopHitStop(); }
		TestEqual(TEXT("Immediate restoration"), F.Attacker.CustomTimeDilation, 1.f);
		TestFalse(TEXT("Stop state released"), Component.IsHitStopped());
		return true;
	}
	F.TestWorld.Advance(0.12f);
	TestTrue(TEXT("Short or zero overlaps never release early"), Component.IsHitStopped());
	F.TestWorld.Advance(0.21f);
	const bool bExtended = Parameters == TEXT("LongerOverlap");
	TestEqual(TEXT("Only longer overlap extends original deadline"), Component.IsHitStopped(), bExtended);
	TestEqual(TEXT("Dilation follows stop state"), F.Attacker.CustomTimeDilation, bExtended ? 0.f : 1.f);
	F.TestWorld.Advance(0.3f);
	TestFalse(TEXT("Timer eventually releases"), Component.IsHitStopped());
	TestEqual(TEXT("Timer restores normal dilation"), F.Attacker.CustomTimeDilation, 1.f);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRHitFeedbackWindowEffectTest, "ProjectR.Combat.HitFeedbackEffect.AttackWindow", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRHitFeedbackWindowEffectTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Hit"), TEXT("SuperArmor"), TEXT("Lethal"), TEXT("Miss"), TEXT("EnemyLight"), TEXT("MultipleTargets")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRHitFeedbackWindowEffectTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHitFeedbackEffectTests;
	FFixture F;
	AProjectRTestEnemy& Target = F.Enemy(Parameters == TEXT("Miss") ? FVector(400.f, 0.f, 0.f) : FVector(120.f, 0.f, 0.f));
	if (Parameters == TEXT("SuperArmor")) { Target.GetAbilitySystemComponent()->AddLooseGameplayTag(Status_SuperArmor); }
	if (Parameters == TEXT("Lethal")) { Target.GetAbilitySystemComponent()->SetNumericAttributeBase(UProjectRAttributeSet::GetHealthAttribute(), 10.f); }
	if (Parameters == TEXT("EnemyLight"))
	{
		FProjectRHitFeedbackRow Row;
		Row.FlashTime = 0.1f;
		Row.FlashColor = FLinearColor::Red;
		F.Table->AddRow(TEXT("EnemyLight"), Row);
		FindFProperty<FStructProperty>(F.Attack->GetClass(), TEXT("HitFeedback"))->ContainerPtrToValuePtr<FDataTableRowHandle>(F.Attack)->RowName = TEXT("EnemyLight");
	}
	AProjectRTestEnemy* Other = Parameters == TEXT("MultipleTargets") ? &F.Enemy(FVector(120.f, 50.f, 0.f)) : nullptr;
	if (!TestTrue(TEXT("Attack activated"), F.Activate())) { return false; }
	F.Window();
	const bool bHit = Parameters != TEXT("Miss");
	const bool bStop = bHit && Parameters != TEXT("EnemyLight");
	TestEqual(TEXT("Attacker stops only with positive stop and a hit"), F.Attacker.GetHitFeedbackComponent()->IsHitStopped(), bStop);
	TestEqual(TEXT("Target stop respects super armor"), Target.GetHitFeedbackComponent()->IsHitStopped(), bStop && Parameters != TEXT("SuperArmor"));
	TestEqual(TEXT("Flash follows damage including super armor and death"), Flash(Target) != nullptr, bHit);
	TestEqual(TEXT("Expected damage"), FFixture::Health(Target), Parameters == TEXT("Lethal") ? 0.f : bHit ? 90.f : 100.f);
	if (Other)
	{
		TestTrue(TEXT("Other target stops"), Other->GetHitFeedbackComponent()->IsHitStopped());
		TestNotNull(TEXT("Other target flashes"), Flash(*Other));
	}
	if (Parameters == TEXT("Lethal"))
	{
		TestTrue(TEXT("Killed target is dead"), Target.IsDead());
		F.TestWorld.Advance(0.32f);
		TestNull(TEXT("Killed target finishes flash"), Flash(Target));
		TestFalse(TEXT("Killed target releases stop"), Target.GetHitFeedbackComponent()->IsHitStopped());
	}
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRHitFeedbackReleaseEffectTest, "ProjectR.Combat.HitFeedbackEffect.EarlyRelease", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRHitFeedbackReleaseEffectTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Dodge"), TEXT("HitReact"), TEXT("Death"), TEXT("UnownedStop")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRHitFeedbackReleaseEffectTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHitFeedbackEffectTests;
	FFixture F;
	AProjectRTestEnemy& Target = F.Enemy();
	F.SetRow(0.8f);
	if (!TestTrue(TEXT("Attack activated"), F.Activate())) { return false; }
	if (Parameters == TEXT("UnownedStop"))
	{
		F.Attacker.GetHitFeedbackComponent()->StartHitStop(0.8f);
		F.ASC.CancelAllAbilities();
		TestTrue(TEXT("Ability cannot release a stop it did not start"), F.Attacker.GetHitFeedbackComponent()->IsHitStopped());
		return true;
	}
	F.Window();
	TestTrue(TEXT("Attack started stop"), F.Attacker.GetHitFeedbackComponent()->IsHitStopped());
	if (Parameters == TEXT("Dodge"))
	{
		// Move sideways away from the target; collision must not hide the dodge movement.
		F.Attacker.SetActorRotation(FRotator(0.f, 90.f, 0.f));
		const FGameplayAbilitySpecHandle Dodge = F.ASC.GiveAbility(FGameplayAbilitySpec(UProjectRAbility_Dodge::StaticClass(), 1));
		TestTrue(TEXT("Dodge activates during attacker stop"), F.ASC.TryActivateAbility(Dodge));
	}
	else if (Parameters == TEXT("HitReact"))
	{
		UProjectRAbilitySet* Set = NewObject<UProjectRAbilitySet>(F.Attack);
		Set->Abilities = {{UProjectRAbility_HitReact::StaticClass(), Event_Hit_React}};
		Set->GiveToAbilitySystem(*CastChecked<UProjectRAbilitySystemComponent>(&F.ASC));
		F.DamageAttacker(10.f);
		TestTrue(TEXT("Damage activates hit react"), F.ASC.HasMatchingGameplayTag(Status_HitStun));
	}
	else { F.DamageAttacker(100.f); TestTrue(TEXT("Attacker dies"), F.Attacker.IsDead()); }
	TestFalse(TEXT("Attack canceled"), F.ASC.FindAbilitySpecFromHandle(F.AttackHandle)->IsActive());
	TestFalse(TEXT("Cancellation releases attacker immediately"), F.Attacker.GetHitFeedbackComponent()->IsHitStopped());
	TestEqual(TEXT("Normal dilation before replacement action moves"), F.Attacker.CustomTimeDilation, 1.f);
	TestTrue(TEXT("Target stop is independent"), Target.GetHitFeedbackComponent()->IsHitStopped());
	if (Parameters == TEXT("Dodge"))
	{
		const FVector Before = F.Attacker.GetActorLocation();
		F.TestWorld.Advance(0.1f);
		TestTrue(TEXT("Dodge moves during former stop interval"), FVector::Dist2D(Before, F.Attacker.GetActorLocation()) > 1.f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRHitFeedbackMontageEffectTest, "ProjectR.Combat.HitFeedbackEffect.RealMontage", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRHitFeedbackMontageEffectTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHitFeedbackEffectTests;
	FFixture F;
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/KayKit/Adventurers/SK_Knight.SK_Knight"));
	UAnimMontage* Montage = LoadObject<UAnimMontage>(nullptr, TEXT("/Game/ProjectR/Characters/Player/AM_BasicAttack.AM_BasicAttack"));
	if (!TestNotNull(TEXT("Required SK_Knight asset failed to load"), Mesh)
		|| !TestNotNull(TEXT("Required AM_BasicAttack asset failed to load"), Montage)) { return false; }
	F.Attacker.GetMesh()->SetSkeletalMesh(Mesh);
	F.Attacker.GetMesh()->SetAnimInstanceClass(UProjectRAnimInstance::StaticClass());
	F.Attacker.GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	UAnimInstance* Anim = F.Attacker.GetMesh()->GetAnimInstance();
	if (!TestNotNull(TEXT("Real animation instance created"), Anim)) { return false; }
	SetObject(F.Attack, TEXT("Montage"), Montage);
	AProjectRTestEnemy& Target = F.Enemy();
	int32 Begins = 0;
	bool bEnded = false;
	bool bCanceled = true;
	const FDelegateHandle BeginHandle = F.ASC.GenericGameplayEventCallbacks.FindOrAdd(Event_Montage_HitWindowBegin).AddLambda(
		[&](const FGameplayEventData* Payload) { ++Begins; });
	const FDelegateHandle EndHandle = F.ASC.OnAbilityEnded.AddLambda([&](const FAbilityEndedData& Data)
	{
		if (Data.AbilityThatEnded == F.Attack) { bEnded = true; bCanceled = Data.bWasCancelled; }
	});
	const bool bActivated = F.Activate(false);
	TestTrue(TEXT("Real montage attack activated"), bActivated);
	for (int32 Frame = 0; bActivated && Frame < 200 && !F.Attacker.GetHitFeedbackComponent()->IsHitStopped() && !bEnded; ++Frame)
	{
		F.TestWorld.Advance(0.01f);
	}
	const bool bStopped = F.Attacker.GetHitFeedbackComponent()->IsHitStopped();
	TestTrue(TEXT("Real notify starts hit stop"), bStopped);
	TestEqual(TEXT("Hit window begins once"), Begins, 1);
	TestEqual(TEXT("Real hit deals ten damage"), FFixture::Health(Target), 90.f);
	if (bStopped)
	{
		const float Position = Anim->Montage_GetPosition(Montage);
		F.TestWorld.Advance(0.08f);
		TestTrue(TEXT("Several stopped frames do not advance montage"), FMath::IsNearlyEqual(Anim->Montage_GetPosition(Montage), Position, 0.001f));
		TestEqual(TEXT("Stopped window does not repeat begin"), Begins, 1);
		TestEqual(TEXT("Stopped window does not repeat damage"), FFixture::Health(Target), 90.f);
	}
	F.TestWorld.Advance(2.f);
	TestTrue(TEXT("Montage ability finishes"), bEnded);
	TestFalse(TEXT("Montage ability finishes normally"), bCanceled);
	TestFalse(TEXT("Attack no longer active"), F.ASC.FindAbilitySpecFromHandle(F.AttackHandle)->IsActive());
	TestEqual(TEXT("One hit window over whole montage"), Begins, 1);
	TestEqual(TEXT("One damage application over whole montage"), FFixture::Health(Target), 90.f);
	F.ASC.GenericGameplayEventCallbacks.FindChecked(Event_Montage_HitWindowBegin).Remove(BeginHandle);
	F.ASC.OnAbilityEnded.Remove(EndHandle);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRHitFeedbackZoomEffectTest, "ProjectR.Combat.HitFeedbackEffect.Zoom", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRHitFeedbackZoomEffectTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHitFeedbackEffectTests;
	FProjectRTestWorld World;
	AProjectRTestPlayerCharacter* Player = World.Get().SpawnActor<AProjectRTestPlayerCharacter>();
	Prepare(*Player);
	USpringArmComponent* Boom = Player->FindComponentByClass<USpringArmComponent>();
	if (!TestNotNull(TEXT("Camera boom exists"), Boom)) { return false; }
	const float Before = Boom->TargetArmLength;
	Player->AddZoomInput(1.f);
	Player->GetHitFeedbackComponent()->StartHitStop(0.5f);
	World.Advance(0.1f);
	TestEqual(TEXT("Player still hit stopped"), Player->CustomTimeDilation, 0.f);
	TestTrue(TEXT("Zoom interpolates during stop"), Boom->TargetArmLength < Before);
	const float During = Boom->TargetArmLength;
	World.Advance(0.1f);
	TestTrue(TEXT("Zoom keeps interpolating"), Boom->TargetArmLength < During);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRSparkPointTest, "ProjectR.Combat.HitFeedbackEffect.SparkPoint", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRSparkPointTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Center"), TEXT("Halfway"), TEXT("Surface"), TEXT("BelowZeroRatio"),
		TEXT("AboveOneRatio"), TEXT("TraceAbove"), TEXT("TraceBelow"), TEXT("TraceAxis"), TEXT("Transformed"), TEXT("IgnoresImpact")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRSparkPointTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHitFeedbackEffectTests;
	FFixture F;
	AProjectRTestEnemy& Target = F.Enemy();
	UCapsuleComponent* Capsule = Target.GetCapsuleComponent();
	Capsule->SetCapsuleSize(30.f, 80.f);
	float Ratio = 0.5f;
	float ExpectedRatio = 0.5f;
	if (Parameters == TEXT("Center")) { Ratio = ExpectedRatio = 0.f; }
	if (Parameters == TEXT("Surface")) { Ratio = ExpectedRatio = 1.f; }
	if (Parameters == TEXT("BelowZeroRatio")) { Ratio = -0.5f; ExpectedRatio = 0.f; }
	if (Parameters == TEXT("AboveOneRatio")) { Ratio = 1.5f; ExpectedRatio = 1.f; }
	FVector ExpectedNormal = -FVector::XAxisVector;
	if (Parameters == TEXT("Transformed"))
	{
		Target.SetActorLocation(FVector(420.f, -230.f, 175.f));
		Target.SetActorRotation(FRotator(0.f, 125.f, 0.f));
		Target.SetActorScale3D(FVector(1.5f));
		// A side direction distinct from forward verifies TraceStart drives placement.
		ExpectedNormal = Target.GetActorRightVector().GetSafeNormal2D();
	}
	const FVector Center = Capsule->GetComponentLocation();
	FHitResult Hit;
	Hit.TraceStart = Center + ExpectedNormal * 200.f;
	Hit.ImpactPoint = FVector(14.f, 25.f, 36.f);
	Hit.ImpactNormal = FVector::YAxisVector;
	if (Parameters == TEXT("TraceAbove")) { Hit.TraceStart.Z = Center.Z + 500.f; }
	if (Parameters == TEXT("TraceBelow")) { Hit.TraceStart.Z = Center.Z - 500.f; }
	if (Parameters == TEXT("TraceAxis"))
	{
		Target.SetActorRotation(FRotator(0.f, 65.f, 0.f));
		Hit.TraceStart = Center + FVector(0.f, 0.f, 500.f);
		ExpectedNormal = Target.GetActorForwardVector().GetSafeNormal2D();
	}
	const FVector ExpectedLocation = Center + ExpectedNormal * Capsule->GetScaledCapsuleRadius() * ExpectedRatio;
	FVector Location, Normal;
	UProjectRHitFeedbackComponent::ResolveSparkPoint(Target, Hit, Ratio, Location, Normal);
	TestTrue(TEXT("Resolved spark location"), Location.Equals(ExpectedLocation, 0.001f));
	TestTrue(TEXT("Spark stays at capsule center height"), FMath::IsNearlyEqual(Location.Z, Center.Z, 0.001));
	TestTrue(TEXT("Resolved outward normal"), Normal.Equals(ExpectedNormal, 0.001f));
	if (Parameters == TEXT("IgnoresImpact"))
	{
		const FVector OriginalLocation = Location;
		const FVector OriginalNormal = Normal;
		Hit.bStartPenetrating = true;
		UProjectRHitFeedbackComponent::ResolveSparkPoint(Target, Hit, Ratio, Location, Normal);
		TestTrue(TEXT("Initial overlap does not change location"), Location.Equals(OriginalLocation));
		TestTrue(TEXT("Initial overlap does not change normal"), Normal.Equals(OriginalNormal));
		Hit.ImpactPoint = FVector(-900.f, 800.f, -700.f);
		Hit.ImpactNormal = FVector::ZeroVector;
		UProjectRHitFeedbackComponent::ResolveSparkPoint(Target, Hit, Ratio, Location, Normal);
		TestTrue(TEXT("Impact data does not change location"), Location.Equals(OriginalLocation));
		TestTrue(TEXT("Impact data does not change normal"), Normal.Equals(OriginalNormal));
	}
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRSparkSweepTest, "ProjectR.Combat.HitFeedbackEffect.SparkSweep", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRSparkSweepTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Normal"), TEXT("StartedOverlapped"), TEXT("EnemyHitsPlayerTeam")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRSparkSweepTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHitFeedbackEffectTests;
	FFixture F;
	const bool bOverlap = Parameters == TEXT("StartedOverlapped");
	const bool bEnemyAttack = Parameters == TEXT("EnemyHitsPlayerTeam");
	AProjectRCharacterBase* Attacker = &F.Attacker;
	AProjectRTestEnemy& Target = F.Enemy(FVector(bEnemyAttack ? 620.f : bOverlap ? 80.f : 120.f, 0.f, 0.f));
	if (bEnemyAttack)
	{
		// Keep the recording fixture, but give the target the player's team.
		*FindFProperty<FStructProperty>(Target.GetClass(), TEXT("TeamId"))->ContainerPtrToValuePtr<FGenericTeamId>(&Target) = FGenericTeamId(0);
		Attacker = &F.Enemy(FVector(500.f, 0.f, 0.f));
		UAbilitySystemComponent* EnemyASC = Attacker->GetAbilitySystemComponent();
		const FGameplayAbilitySpecHandle Handle = EnemyASC->GiveAbility(FGameplayAbilitySpec(UProjectRAbility_BasicAttack::StaticClass(), 1));
		UProjectRGameplayAbility* Ability = CastChecked<UProjectRGameplayAbility>(EnemyASC->FindAbilitySpecFromHandle(Handle)->GetPrimaryInstance());
		FDataTableRowHandle* Row = FindFProperty<FStructProperty>(Ability->GetClass(), TEXT("HitFeedback"))->ContainerPtrToValuePtr<FDataTableRowHandle>(Ability);
		Row->DataTable = F.Table;
		Row->RowName = TEXT("Light");
		if (!TestTrue(TEXT("Enemy attack activated"), EnemyASC->TryActivateAbility(Handle))) { return false; }
		UAnimMontage* Montage = NewObject<UAnimMontage>(Ability);
		SetObject(Ability, TEXT("ActionPhaseMontage"), Montage);
		UProjectRAnimNotifyState_HitWindow* Notify = NewObject<UProjectRAnimNotifyState_HitWindow>(Ability);
		Notify->NotifyBegin(Attacker->GetMesh(), Montage, 0.1f, FAnimNotifyEventReference());
		Notify->NotifyEnd(Attacker->GetMesh(), Montage, FAnimNotifyEventReference());
		TestEqual(TEXT("Enemy attacker team"), Attacker->GetGenericTeamId().GetId(), FGenericTeamId(1).GetId());
		TestEqual(TEXT("Player target team"), Target.GetGenericTeamId().GetId(), FGenericTeamId(0).GetId());
		EnemyASC->CancelAllAbilities();
	}
	else
	{
		if (!TestTrue(TEXT("Attack activated"), F.Activate())) { return false; }
		F.Window();
	}
	TestEqual(TEXT("Sweep damaged target once"), Target.HitFeedbackCount, 1);
	TestEqual(TEXT("Sweep damage applied"), FFixture::Health(Target), 90.f);
	const FHitResult& Hit = Target.LastHit;
	TestTrue(TEXT("Sweep hit reaches feedback"), Hit.GetActor() == &Target);
	TestTrue(TEXT("Feedback retains actual attacker"), Target.LastHitFeedbackAttacker.Get() == Attacker);
	TestEqual(TEXT("Initial overlap flag preserved"), bool(Hit.bStartPenetrating), bOverlap);
	const float Ratio = FindFProperty<FFloatProperty>(Target.GetHitFeedbackComponent()->GetClass(), TEXT("SparkSurfaceRatio"))->GetPropertyValue_InContainer(Target.GetHitFeedbackComponent());
	TestEqual(TEXT("Default spark surface ratio"), Ratio, 0.5f);
	FVector Location, Normal;
	UProjectRHitFeedbackComponent::ResolveSparkPoint(Target, Hit, Ratio, Location, Normal);
	const UCapsuleComponent* Capsule = Target.GetCapsuleComponent();
	const FVector Center = Capsule->GetComponentLocation();
	const FVector TowardAttacker = (Attacker->GetActorLocation() - Center).GetSafeNormal2D();
	const FVector ExpectedLocation = Center + TowardAttacker * Capsule->GetScaledCapsuleRadius() * Ratio;
	TestTrue(TEXT("Spark halfway toward capsule surface on attacker side"), Location.Equals(ExpectedLocation, 0.1f));
	TestTrue(TEXT("Normal faces attacker"), Normal.Equals(TowardAttacker, 0.001f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRSparkDisabledTest, "ProjectR.Combat.HitFeedbackEffect.SparkDisabled", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRSparkDisabledTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHitFeedbackEffectTests;
	FFixture F;
	auto CountSystems = [&F]()
	{
		int32 Count = 0;
		for (TObjectIterator<UNiagaraComponent> It; It; ++It)
		{
			if (It->GetWorld() == &F.World) { ++Count; }
		}
		return Count;
	};
	const int32 Before = CountSystems();
	UProjectRHitFeedbackComponent* Component = F.Attacker.GetHitFeedbackComponent();
	const FHitResult Hit;
	struct FWarningLogs : FOutputDevice
	{
		std::atomic<int32> Count{0};
		FWarningLogs() { GLog->Flush(); GLog->AddOutputDevice(this); }
		~FWarningLogs() { GLog->Flush(); GLog->RemoveOutputDevice(this); }
		virtual void Serialize(const TCHAR* Message, ELogVerbosity::Type Verbosity, const FName& Category) override
		{
			if (Verbosity == ELogVerbosity::Warning) { ++Count; }
		}
	} Logs;
	Component->PlaySpark(nullptr, 1.f, Hit);
	UNiagaraSystem* System = NewObject<UNiagaraSystem>();
	Component->PlaySpark(System, 0.f, Hit);
	Component->PlaySpark(System, -1.f, Hit);
	GLog->Flush();
	TestEqual(TEXT("Disabled sparks emit no warnings"), Logs.Count.load(), 0);
	TestEqual(TEXT("Disabled sparks create no Niagara components"), CountSystems(), Before);
	TestFalse(TEXT("Disabled sparks do not enable ticking"), Component->IsComponentTickEnabled());
	TestFalse(TEXT("Disabled sparks do not start hit stop"), Component->IsHitStopped());
	return true;
}
#endif
