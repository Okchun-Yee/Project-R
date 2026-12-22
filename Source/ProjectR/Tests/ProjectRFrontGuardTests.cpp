#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AIController.h"
#include "AbilitySystem/Abilities/ProjectRAbility_BasicAttack.h"
#include "AbilitySystem/Abilities/ProjectRAbility_HitReact.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Steadfast.h"
#include "AbilitySystem/ProjectRAbilitySet.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameplayEffectComponents/AssetTagsGameplayEffectComponent.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestCharacter.h"
#include "Tests/Support/ProjectRTestWidgets.h"
#include "Tests/Support/ProjectRTestWorld.h"
#include "UI/ProjectRHUD.h"
#include "UObject/UnrealType.h"

namespace ProjectRFrontGuardTests
{
using namespace ProjectRGameplayTags;

void SetObjectProperty(UObject& Object, const TCHAR* Name, UObject* Value)
{
	FindFProperty<FObjectProperty>(Object.GetClass(), Name)->SetObjectPropertyValue_InContainer(&Object, Value);
}

struct FFixture
{
	FProjectRTestWorld TestWorld;
	AProjectRTestCharacter* Defender = nullptr;
	AProjectRTestCharacter* Attacker = nullptr;
	UProjectRAbilitySystemComponent* ASC = nullptr;
	UProjectRAttributeSet* Attributes = nullptr;

	explicit FFixture(bool bSteadfast = true, bool bAbilities = false, bool bNullEffect = false)
	{
		Defender = TestWorld.Get().SpawnActorDeferred<AProjectRTestCharacter>(
			AProjectRTestCharacter::StaticClass(), FTransform::Identity, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		check(Defender);
		Defender->AutoPossessAI = EAutoPossessAI::Disabled;
		FindFProperty<FFloatProperty>(Defender->GetClass(), TEXT("DefaultMaxHealth"))->SetPropertyValue_InContainer(Defender, 100.f);
		auto* Set = NewObject<UProjectRAbilitySet>(Defender);
		if (bAbilities)
		{
			Set->Abilities = {
				{UProjectRAbility_BasicAttack::StaticClass(), Event_Input_BasicAttack},
				{UProjectRAbility_HitReact::StaticClass(), Event_Hit_React}};
		}
		if (bNullEffect) { Set->Effects.Add(nullptr); }
		if (bSteadfast) { Set->Effects.Add(UProjectRGameplayEffect_Steadfast::StaticClass()); }
		SetObjectProperty(*Defender, TEXT("StartupAbilitySet"), Set);
		Defender->FinishSpawning(FTransform::Identity);
		auto* Controller = TestWorld.Get().SpawnActor<AAIController>();
		check(Controller);
		Controller->Possess(Defender);
		ASC = CastChecked<UProjectRAbilitySystemComponent>(Defender->GetAbilitySystemComponent());
		Attributes = const_cast<UProjectRAttributeSet*>(ASC->GetSetChecked<UProjectRAttributeSet>());
		Attacker = TestWorld.Get().SpawnActor<AProjectRTestCharacter>();
		check(Attacker);
		Attacker->SetActorLocation(FVector(200.f, 0.f, 0.f));
	}

	~FFixture() { ASC->CancelAllAbilities(); }

	FGameplayEffectContextHandle Context() const
	{
		FGameplayEffectContextHandle Result(new FGameplayEffectContext());
		Result.AddInstigator(Attacker, Attacker);
		return Result;
	}

	void Damage(const FGameplayEffectContextHandle& Context, float Amount = 10.f, FGameplayTag Tag = FGameplayTag(), bool bDefinitionTag = false)
	{
		// A transient definition exercises all asset tags without changing any CDO or asset.
		auto* Definition = NewObject<UProjectRGameplayEffect_Damage>();
		if (bDefinitionTag)
		{
			FInheritedTagContainer Tags;
			Tags.AddTag(Tag);
			Definition->FindOrAddComponent<UAssetTagsGameplayEffectComponent>().SetAndApplyAssetTagChanges(Tags);
		}
		FGameplayEffectSpec Spec(Definition, Context, 1.f);
		if (Tag.IsValid() && !bDefinitionTag) { Spec.AddDynamicAssetTag(Tag); }
		Spec.SetSetByCallerMagnitude(SetByCaller_Damage, Amount);
		ASC->ApplyGameplayEffectSpecToSelf(Spec);
	}
};
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRFrontGuardArcTest, "ProjectR.Combat.FrontGuard.Arc", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRFrontGuardArcTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Front"), TEXT("59"), TEXT("60"), TEXT("61"), TEXT("Side"), TEXT("Behind"),
		TEXT("Negative59"), TEXT("Negative61"), TEXT("Overlap"), TEXT("Self"), TEXT("VerticalOverlap"), TEXT("Rotated"), TEXT("NoPassive")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRFrontGuardArcTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRFrontGuardTests;
	FFixture F(Parameters != TEXT("NoPassive"));
	double Angle = 0.0;
	if (Parameters == TEXT("59")) { Angle = 59.0; }
	if (Parameters == TEXT("60")) { Angle = 60.0; }
	if (Parameters == TEXT("61")) { Angle = 61.0; }
	if (Parameters == TEXT("Negative59")) { Angle = -59.0; }
	if (Parameters == TEXT("Negative61")) { Angle = -61.0; }
	if (Parameters == TEXT("Side")) { Angle = 90.0; }
	if (Parameters == TEXT("Behind")) { Angle = 180.0; }
	if (Parameters == TEXT("Rotated"))
	{
		F.Defender->SetActorLocation(FVector(400.f, -300.f, 50.f));
		F.Defender->SetActorRotation(FRotator(20.f, 130.f, 0.f));
		Angle = 130.0 + 59.0;
	}
	F.Attacker->SetActorLocation(F.Defender->GetActorLocation() + FRotator(0.f, Angle, 0.f).Vector() * 200.f);
	if (Parameters == TEXT("Overlap")) { F.Attacker->SetActorLocation(F.Defender->GetActorLocation()); }
	if (Parameters == TEXT("VerticalOverlap")) { F.Attacker->SetActorLocation(F.Defender->GetActorLocation() + FVector(0.f, 0.f, 1000.f)); }
	auto Context = F.Context();
	if (Parameters == TEXT("Self")) { Context = F.ASC->MakeEffectContext(); }
	F.Damage(Context);
	const bool bReduced = Parameters != TEXT("61") && Parameters != TEXT("Negative61") && Parameters != TEXT("Side")
		&& Parameters != TEXT("Behind") && Parameters != TEXT("NoPassive");
	TestEqual(TEXT("Only the horizontal front arc reduces damage"), F.Attributes->GetHealth(), bReduced ? 92.f : 90.f);
	TestEqual(TEXT("Incoming damage consumed"), F.Attributes->GetIncomingDamage(), 0.f);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRFrontGuardContextTest, "ProjectR.Combat.FrontGuard.Context", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRFrontGuardContextTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("OriginFront"), TEXT("OriginBehind"), TEXT("OriginOnly"), TEXT("CauserBeforeInstigator"), TEXT("InstigatorOnly"), TEXT("NoAttacker")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRFrontGuardContextTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRFrontGuardTests;
	FFixture F;
	FGameplayEffectContextHandle Context(new FGameplayEffectContext());
	if (Parameters == TEXT("OriginFront") || Parameters == TEXT("OriginBehind"))
	{
		const bool bOriginFront = Parameters == TEXT("OriginFront");
		F.Attacker->SetActorLocation(FVector(bOriginFront ? -200.f : 200.f, 0.f, 0.f));
		Context.AddInstigator(F.Attacker, F.Attacker);
		Context.AddOrigin(FVector(bOriginFront ? 200.f : -200.f, 0.f, 0.f));
	}
	if (Parameters == TEXT("OriginOnly")) { Context.AddOrigin(FVector(200.f, 0.f, 0.f)); }
	if (Parameters == TEXT("InstigatorOnly")) { Context.AddInstigator(F.Attacker, nullptr); }
	if (Parameters == TEXT("CauserBeforeInstigator"))
	{
		auto* Instigator = F.TestWorld.Get().SpawnActor<AProjectRTestCharacter>();
		if (!TestNotNull(TEXT("Separate instigator"), Instigator)) { return false; }
		Instigator->SetActorLocation(FVector(-200.f, 0.f, 0.f));
		Context.AddInstigator(Instigator, F.Attacker);
	}
	F.Damage(Context);
	const bool bReduced = Parameters != TEXT("OriginBehind") && Parameters != TEXT("NoAttacker");
	TestEqual(TEXT("Origin, causer, instigator precedence; absent information skips guard"), F.Attributes->GetHealth(), bReduced ? 92.f : 90.f);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRFrontGuardTagsTest, "ProjectR.Combat.FrontGuard.AssetTags", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRFrontGuardTagsTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("DynamicArea"), TEXT("DynamicPeriodic"), TEXT("DefinitionArea"), TEXT("DefinitionPeriodic")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRFrontGuardTagsTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRFrontGuardTests;
	FFixture F;
	const FGameplayTag Tag = Parameters.EndsWith(TEXT("Area")) ? FGameplayTag(Damage_Area) : FGameplayTag(Damage_Periodic);
	F.Damage(F.Context(), 10.f, Tag, Parameters.StartsWith(TEXT("Definition")));
	TestEqual(TEXT("Dynamic and definition-owned area/periodic tags bypass guard"), F.Attributes->GetHealth(), 90.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRFrontGuardCompoundTest, "ProjectR.Combat.FrontGuard.CompoundAndRemoval", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRFrontGuardCompoundTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRFrontGuardTests;
	FFixture F;
	TestEqual(TEXT("Steadfast alone"), F.Attributes->GetFrontDamageTaken(), 0.8f);
	auto* Shield = NewObject<UGameplayEffect>();
	Shield->DurationPolicy = EGameplayEffectDurationType::HasDuration;
	Shield->DurationMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(1.5f));
	FGameplayModifierInfo& Modifier = Shield->Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UProjectRAttributeSet::GetFrontDamageTakenAttribute();
	Modifier.ModifierOp = EGameplayModOp::MultiplyCompound;
	Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(0.3f));
	const FActiveGameplayEffectHandle Handle = F.ASC->ApplyGameplayEffectToSelf(Shield, 1.f, F.ASC->MakeEffectContext());
	TestTrue(TEXT("Second compound effect is active"), Handle.IsValid());
	TestTrue(TEXT("Compound multiplication gives 0.24"), FMath::IsNearlyEqual(F.Attributes->GetFrontDamageTaken(), 0.24f, KINDA_SMALL_NUMBER));
	F.Damage(F.Context());
	TestTrue(TEXT("Front damage is 2.4 of 10"), FMath::IsNearlyEqual(F.Attributes->GetHealth(), 97.6f));
	TestTrue(TEXT("Second effect removed"), F.ASC->RemoveActiveGameplayEffect(Handle));
	TestEqual(TEXT("Removal restores Steadfast"), F.Attributes->GetFrontDamageTaken(), 0.8f);
	F.Damage(F.Context());
	TestTrue(TEXT("Damage returns to eight"), FMath::IsNearlyEqual(F.Attributes->GetHealth(), 89.6f));
	F.TestWorld.Advance(2.f);
	TestEqual(TEXT("Steadfast remains indefinitely"), F.Attributes->GetFrontDamageTaken(), 0.8f);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRFrontGuardFeedbackTest, "ProjectR.Combat.FrontGuard.Feedback", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRFrontGuardFeedbackTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("NonLethal"), TEXT("Lethal"), TEXT("Extra"), TEXT("Zero"), TEXT("SuperArmor"), TEXT("Dodge"), TEXT("Invincible"), TEXT("Dead")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRFrontGuardFeedbackTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRFrontGuardTests;
	FFixture F;
	const bool bExtra = Parameters == TEXT("Extra");
	const bool bZero = Parameters == TEXT("Zero");
	const bool bLethal = Parameters == TEXT("Lethal");
	const bool bBlocked = Parameters == TEXT("Dodge") || Parameters == TEXT("Invincible") || Parameters == TEXT("Dead");
	if (bZero) { F.ASC->SetNumericAttributeBase(UProjectRAttributeSet::GetFrontDamageTakenAttribute(), 0.f); }
	if (bLethal) { F.ASC->SetNumericAttributeBase(UProjectRAttributeSet::GetHealthAttribute(), 5.f); }
	if (Parameters == TEXT("SuperArmor")) { F.ASC->AddLooseGameplayTag(Status_SuperArmor); }
	if (Parameters == TEXT("Dodge")) { F.ASC->AddLooseGameplayTag(State_Dodge); }
	if (Parameters == TEXT("Invincible")) { F.ASC->AddLooseGameplayTag(Status_Invincible); }
	if (Parameters == TEXT("Dead")) { F.ASC->AddLooseGameplayTag(State_Dead); }
	auto* PC = F.TestWorld.Get().SpawnActor<APlayerController>();
	auto* HUD = F.TestWorld.Get().SpawnActor<AProjectRHUD>();
	if (!TestNotNull(TEXT("Player controller"), PC) || !TestNotNull(TEXT("HUD"), HUD)) { return false; }
	auto* Widget = NewObject<UProjectRTestHUDWidget>(&F.TestWorld.Get());
	Widget->ConfigureDamageNumbers(true, true);
	SetObjectProperty(*HUD, TEXT("HUDWidget"), Widget);
	SetObjectProperty(*PC, TEXT("MyHUD"), HUD);
	int32 Applied = 0;
	int32 Damaged = 0;
	int32 Reacts = 0;
	int32 Deaths = 0;
	const auto AppliedHandle = F.Attributes->OnDamageApplied.AddLambda([&](float Amount, bool bIsExtra)
	{
		++Applied;
		TestEqual(TEXT("Applied signal reports reduced damage"), Amount, 8.f);
		TestEqual(TEXT("Applied signal preserves extra flag"), bIsExtra, bExtra);
	});
	const auto DamagedHandle = F.Attributes->OnDamaged.AddLambda([&](float Amount, bool bIsExtra)
	{
		++Damaged;
		TestEqual(TEXT("Damaged signal reports reduced damage"), Amount, 8.f);
		TestEqual(TEXT("Damaged signal preserves extra flag"), bIsExtra, bExtra);
	});
	const auto ReactHandle = F.ASC->GenericGameplayEventCallbacks.FindOrAdd(Event_Hit_React).AddLambda([&](const FGameplayEventData* Event)
	{
		++Reacts;
		TestEqual(TEXT("Hit react event reports reduced damage"), Event->EventMagnitude, 8.f);
	});
	const auto DeathHandle = F.Attributes->OnOutOfHealth.AddLambda([&]() { ++Deaths; });
	F.Damage(F.Context(), 10.f, bExtra ? FGameplayTag(Damage_Extra) : FGameplayTag());
	const bool bApplied = !bZero && !bBlocked;
	TestEqual(TEXT("Health uses reduced damage"), F.Attributes->GetHealth(), bLethal ? 0.f : bApplied ? 92.f : 100.f);
	TestEqual(TEXT("Applied once for positive accepted damage"), Applied, bApplied ? 1 : 0);
	TestEqual(TEXT("Nonlethal damage signal"), Damaged, bApplied && !bLethal ? 1 : 0);
	TestEqual(TEXT("Hit react event retains its existing rules"), Reacts, bApplied && !bLethal && !bExtra ? 1 : 0);
	TestEqual(TEXT("Death only for lethal damage"), Deaths, bLethal ? 1 : 0);
	TestEqual(TEXT("One number for accepted positive damage"), Widget->GetDamageNumberCount(), bApplied ? 1 : 0);
	if (bApplied)
	{
		auto* Number = Cast<UProjectRTestDamageNumberWidget>(Widget->GetDamageNumber(0));
		if (TestNotNull(TEXT("Damage number"), Number))
		{
			TestEqual(TEXT("Damage number displays reduced value"), Number->GetDisplayedText(), FString(TEXT("8")));
			TestEqual(TEXT("Damage number preserves extra flag"), Number->IsExtraDamage(), bExtra);
		}
	}
	TestEqual(TEXT("Meta attribute remains consumed"), F.Attributes->GetIncomingDamage(), 0.f);
	F.Attributes->OnDamageApplied.Remove(AppliedHandle);
	F.Attributes->OnDamaged.Remove(DamagedHandle);
	F.Attributes->OnOutOfHealth.Remove(DeathHandle);
	F.ASC->GenericGameplayEventCallbacks.FindChecked(Event_Hit_React).Remove(ReactHandle);
	if (bZero)
	{
		F.ASC->SetNumericAttributeBase(UProjectRAttributeSet::GetFrontDamageTakenAttribute(), 1.f);
		F.Damage(F.Context());
		// Steadfast is still active, so the restored base of 1 evaluates to 0.8.
		TestEqual(TEXT("Damage resumes normally after a fully guarded hit"), F.Attributes->GetHealth(), 92.f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRFrontGuardAbilitySetTest, "ProjectR.Combat.FrontGuard.AbilitySet", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRFrontGuardAbilitySetTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRFrontGuardTests;
	AddExpectedMessage(TEXT("Ability set effect entry missing class"), EAutomationExpectedMessageFlags::Contains, 2);
	FFixture F(false);
	auto* Set = NewObject<UProjectRAbilitySet>();
	Set->Abilities = {{UProjectRAbility_BasicAttack::StaticClass(), Event_Input_BasicAttack},
		{UProjectRAbility_HitReact::StaticClass(), Event_Hit_React}};
	Set->Effects = {nullptr, UProjectRGameplayEffect_Steadfast::StaticClass()};
	TArray<FGameplayAbilitySpecHandle> Handles;
	TestEqual(TEXT("Return value counts only abilities"), Set->GiveToAbilitySystem(*F.ASC, &Handles), 2);
	TestEqual(TEXT("Ability handles retained"), Handles.Num(), 2);
	TestTrue(TEXT("Basic attack trigger retained"), F.ASC->HasAbilityForTriggerEvent(Event_Input_BasicAttack));
	TestTrue(TEXT("Hit react trigger retained"), F.ASC->HasAbilityForTriggerEvent(Event_Hit_React));
	TestEqual(TEXT("Null skipped and valid effect applied"), F.Attributes->GetFrontDamageTaken(), 0.8f);
	const TArray<FActiveGameplayEffectHandle> ActiveEffects = F.ASC->GetActiveEffects(FGameplayEffectQuery());
	TestEqual(TEXT("Only one active effect"), ActiveEffects.Num(), 1);
	if (ActiveEffects.Num() == 1)
	{
		const FActiveGameplayEffect* Effect = F.ASC->GetActiveGameplayEffect(ActiveEffects[0]);
		if (TestNotNull(TEXT("Active Steadfast"), Effect))
		{
			TestEqual(TEXT("Effect level"), Effect->Spec.GetLevel(), 1.f);
			TestEqual(TEXT("Self context instigator"), Effect->Spec.GetContext().GetInstigator(), static_cast<AActor*>(F.Defender));
		}
	}
	FFixture Startup(true, true, true);
	TestEqual(TEXT("Startup grants both abilities"), Startup.ASC->GetActivatableAbilities().Num(), 2);
	Startup.Defender->GetController()->UnPossess();
	auto* Replacement = Startup.TestWorld.Get().SpawnActor<AAIController>();
	if (!TestNotNull(TEXT("Replacement controller"), Replacement)) { return false; }
	Replacement->Possess(Startup.Defender);
	TestEqual(TEXT("Repossession does not apply Steadfast twice"), Startup.Attributes->GetFrontDamageTaken(), 0.8f);
	TestEqual(TEXT("Repossession does not grant abilities twice"), Startup.ASC->GetActivatableAbilities().Num(), 2);
	TestEqual(TEXT("Exactly one startup effect"), Startup.ASC->GetActiveEffects(FGameplayEffectQuery()).Num(), 1);
	F.Damage(F.Context());
	TestTrue(TEXT("Granted hit react activates on reduced damage"), F.ASC->FindAbilitySpecFromClass(UProjectRAbility_HitReact::StaticClass())->IsActive());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRFrontGuardAttributeTest, "ProjectR.Combat.FrontGuard.Attribute", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRFrontGuardAttributeTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRFrontGuardTests;
	const auto* Fresh = NewObject<UProjectRAttributeSet>();
	TestEqual(TEXT("Fresh attribute current value is one"), Fresh->GetFrontDamageTaken(), 1.f);
	TestEqual(TEXT("Fresh attribute base value is one"), Fresh->FrontDamageTaken.GetBaseValue(), 1.f);
	FFixture F(false);
	F.ASC->SetNumericAttributeBase(UProjectRAttributeSet::GetFrontDamageTakenAttribute(), -1.f);
	TestEqual(TEXT("Negative multiplier clamps to zero"), F.Attributes->GetFrontDamageTaken(), 0.f);
	F.ASC->SetNumericAttributeBase(UProjectRAttributeSet::GetFrontDamageTakenAttribute(), 1.5f);
	TestEqual(TEXT("Multiplier has no upper clamp"), F.Attributes->GetFrontDamageTaken(), 1.5f);
	F.Damage(F.Context());
	TestEqual(TEXT("Multiplier greater than one amplifies front damage"), F.Attributes->GetHealth(), 85.f);
	return true;
}
#endif
