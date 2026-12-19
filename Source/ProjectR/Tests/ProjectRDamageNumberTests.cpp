#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AIController.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestCharacter.h"
#include "Tests/Support/ProjectRTestWidgets.h"
#include "Tests/Support/ProjectRTestWorld.h"
#include "UI/ProjectRHUD.h"
#include "UObject/UnrealType.h"

namespace ProjectRDamageNumberTests
{
void ApplyDamage(UAbilitySystemComponent& AbilitySystem, float Amount)
{
	FGameplayEffectSpecHandle Spec = AbilitySystem.MakeOutgoingSpec(UProjectRGameplayEffect_Damage::StaticClass(), 1.f, AbilitySystem.MakeEffectContext());
	check(Spec.IsValid());
	Spec.Data->SetSetByCallerMagnitude(ProjectRGameplayTags::SetByCaller_Damage, Amount);
	AbilitySystem.ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
}

AProjectRTestCharacter* SpawnCharacter(UWorld& TestWorld)
{
	AProjectRTestCharacter* Target = TestWorld.SpawnActor<AProjectRTestCharacter>();
	check(Target);
	AAIController* TargetController = TestWorld.SpawnActor<AAIController>();
	check(TargetController);
	TargetController->Possess(Target);
	return Target;
}

void SetObjectProperty(UObject& Object, const TCHAR* PropertyName, UObject* Value)
{
	FObjectProperty* Property = FindFProperty<FObjectProperty>(Object.GetClass(), PropertyName);
	check(Property);
	Property->SetObjectPropertyValue_InContainer(&Object, Value);
}
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRDamageNumberSignalTest, "ProjectR.UI.DamageNumber.Signal", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRDamageNumberSignalTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("NonLethal"), TEXT("Lethal"), TEXT("Overkill"), TEXT("Zero"), TEXT("Negative"),
		TEXT("Dodge"), TEXT("DeadTag"), TEXT("Invincible"), TEXT("AlreadyDead"), TEXT("ZeroHealth")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRDamageNumberSignalTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRDamageNumberTests;
	FProjectRTestWorld TestWorld;
	AProjectRTestCharacter* Target = SpawnCharacter(TestWorld.Get());
	UAbilitySystemComponent* AbilitySystem = Target->GetAbilitySystemComponent();
	UProjectRAttributeSet* Attributes = const_cast<UProjectRAttributeSet*>(AbilitySystem->GetSetChecked<UProjectRAttributeSet>());
	float Damage = 10.f;
	if (Parameters == TEXT("Lethal")) { Damage = 100.f; }
	if (Parameters == TEXT("Overkill"))
	{
		AbilitySystem->SetNumericAttributeBase(UProjectRAttributeSet::GetHealthAttribute(), 3.f);
	}
	if (Parameters == TEXT("Zero")) { Damage = 0.f; }
	if (Parameters == TEXT("Negative")) { Damage = -10.f; }
	if (Parameters == TEXT("Dodge")) { AbilitySystem->AddLooseGameplayTag(ProjectRGameplayTags::State_Dodge); }
	if (Parameters == TEXT("DeadTag")) { AbilitySystem->AddLooseGameplayTag(ProjectRGameplayTags::State_Dead); }
	if (Parameters == TEXT("Invincible")) { AbilitySystem->AddLooseGameplayTag(ProjectRGameplayTags::Status_Invincible); }
	if (Parameters == TEXT("AlreadyDead")) { ApplyDamage(*AbilitySystem, 100.f); }
	if (Parameters == TEXT("ZeroHealth"))
	{
		AbilitySystem->SetNumericAttributeBase(UProjectRAttributeSet::GetHealthAttribute(), 0.f);
	}
	const bool bApplied = Parameters == TEXT("NonLethal") || Parameters == TEXT("Lethal") || Parameters == TEXT("Overkill");
	const float HealthBefore = Attributes->GetHealth();
	int32 AppliedCount = 0;
	int32 DamagedCount = 0;
	int32 DeathCount = 0;
	float ReportedDamage = 0.f;
	FString Order;
	const FDelegateHandle AppliedHandle = Attributes->OnDamageApplied.AddLambda([&](float Amount)
	{
		++AppliedCount;
		ReportedDamage = Amount;
		Order += TEXT("Applied;");
		TestEqual(TEXT("Signal follows the health update"), Attributes->GetHealth(), FMath::Max(0.f, HealthBefore - Damage));
		TestFalse(TEXT("Signal precedes the dead state"), Target->IsDead());
		TestNotNull(TEXT("Signal retains possession on a lethal hit"), Target->GetController());
	});
	const FDelegateHandle DamagedHandle = Attributes->OnDamaged.AddLambda([&](float Amount)
	{
		++DamagedCount;
		Order += TEXT("Damaged;");
		TestEqual(TEXT("Non-lethal event retains its damage"), Amount, Damage);
	});
	const FDelegateHandle DeathHandle = Attributes->OnOutOfHealth.AddLambda([&]()
	{
		++DeathCount;
		Order += TEXT("Death;");
	});
	ApplyDamage(*AbilitySystem, Damage);
	TestEqual(TEXT("One signal only for applied positive damage on a living target"), AppliedCount, bApplied ? 1 : 0);
	TestEqual(TEXT("Full damage is reported, including overkill"), ReportedDamage, bApplied ? Damage : 0.f);
	const bool bLethal = Parameters == TEXT("Lethal") || Parameters == TEXT("Overkill");
	TestEqual(TEXT("Non-lethal notification unchanged"), DamagedCount, Parameters == TEXT("NonLethal") ? 1 : 0);
	TestEqual(TEXT("Death notification unchanged"), DeathCount, bLethal ? 1 : 0);
	TestEqual(TEXT("Applied notification precedes reaction or death"), Order,
		!bApplied ? FString() : bLethal ? FString(TEXT("Applied;Death;")) : FString(TEXT("Applied;Damaged;")));
	if (bLethal)
	{
		ApplyDamage(*AbilitySystem, 10.f);
		TestEqual(TEXT("Dead target cannot notify damage again"), AppliedCount, 1);
		TestEqual(TEXT("Death remains once only"), DeathCount, 1);
	}
	Attributes->OnDamageApplied.Remove(AppliedHandle);
	Attributes->OnDamaged.Remove(DamagedHandle);
	Attributes->OnOutOfHealth.Remove(DeathHandle);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRDamageNumberDisplayTest, "ProjectR.UI.DamageNumber.DisplayAndLifetime", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRDamageNumberDisplayTest::RunTest(const FString& Parameters)
{
	FProjectRTestWorld TestWorld;
	UProjectRTestDamageNumberWidget* NumberWidget = NewObject<UProjectRTestDamageNumberWidget>(&TestWorld.Get());
	const FVector HitLocation(100.f, 200.f, 300.f);
	NumberWidget->Start(HitLocation, 0.1f, false);
	TestTrue(TEXT("Missing controls are safe"), NumberWidget->Advance(0.1f));
	NumberWidget->CreateTestControls();
	NumberWidget->Start(HitLocation, 10.4f, false);
	TestEqual(TEXT("Damage below half rounds down"), NumberWidget->GetDisplayedText(), FString(TEXT("10")));
	NumberWidget->Start(HitLocation, 10.5f, false);
	TestEqual(TEXT("Damage from half rounds up"), NumberWidget->GetDisplayedText(), FString(TEXT("11")));
	TestEqual(TEXT("Enemy damage is white"), NumberWidget->GetDisplayedColor(), FLinearColor::White);
	TestEqual(TEXT("World location is retained"), NumberWidget->GetWorldLocation(), HitLocation);
	TestTrue(TEXT("Active before lifetime"), NumberWidget->Advance(0.4f));
	NumberWidget->Start(FVector::ZeroVector, 10.f, true);
	TestEqual(TEXT("Whole damage stays whole"), NumberWidget->GetDisplayedText(), FString(TEXT("10")));
	TestEqual(TEXT("Player damage is red"), NumberWidget->GetDisplayedColor(), FLinearColor::Red);
	TestEqual(TEXT("Restart replaces location"), NumberWidget->GetWorldLocation(), FVector::ZeroVector);
	TestTrue(TEXT("Restart resets elapsed time"), NumberWidget->Advance(0.4f));
	TestFalse(TEXT("Lifetime expires at the boundary"), NumberWidget->Advance(0.4f));
	TestFalse(TEXT("Expired number stays expired"), NumberWidget->Advance(0.1f));
	NumberWidget->Start(HitLocation, 1.f, false);
	TestTrue(TEXT("Expired instance restarts"), NumberWidget->Advance(0.1f));
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRDamageNumberMissingSetupTest, "ProjectR.UI.DamageNumber.MissingSetup", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRDamageNumberMissingSetupTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Layer"), TEXT("Class"), TEXT("Both")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRDamageNumberMissingSetupTest::RunTest(const FString& Parameters)
{
	FProjectRTestWorld TestWorld;
	UProjectRTestHUDWidget* HUDWidget = NewObject<UProjectRTestHUDWidget>(&TestWorld.Get());
	HUDWidget->ConfigureDamageNumbers(Parameters == TEXT("Class"), Parameters == TEXT("Layer"));
	AddExpectedError(TEXT("Damage number layer or class missing"), EAutomationExpectedErrorFlags::Contains, 1);
	HUDWidget->ShowDamageNumber(FVector::ZeroVector, 10.f, false);
	HUDWidget->ShowDamageNumber(FVector::ZeroVector, 10.f, true);
	HUDWidget->AdvanceDamageNumbers(1.f);
	TestEqual(TEXT("Incomplete setup creates no numbers"), HUDWidget->GetDamageNumberCount(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRDamageNumberPoolTest, "ProjectR.UI.DamageNumber.Pool", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRDamageNumberPoolTest::RunTest(const FString& Parameters)
{
	FProjectRTestWorld TestWorld;
	UProjectRTestHUDWidget* HUDWidget = NewObject<UProjectRTestHUDWidget>(&TestWorld.Get());
	HUDWidget->ConfigureDamageNumbers(true, true);
	HUDWidget->ShowDamageNumber(FVector(10.f, 20.f, 30.f), 1.f, false);
	UProjectRDamageNumberWidget* FirstNumber = HUDWidget->GetDamageNumber(0);
	if (!TestNotNull(TEXT("First number"), FirstNumber)) { return false; }
	TestEqual(TEXT("Failed initial projection is hidden immediately"), FirstNumber->GetVisibility(), ESlateVisibility::Collapsed);
	UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(FirstNumber->Slot);
	if (!TestNotNull(TEXT("Canvas slot"), CanvasSlot)) { return false; }
	TestTrue(TEXT("Number auto sizes"), CanvasSlot->GetAutoSize());
	TestEqual(TEXT("Number aligns at bottom center"), CanvasSlot->GetAlignment(), FVector2D(0.5f, 1.f));
	HUDWidget->AdvanceDamageNumbers(0.4f);
	HUDWidget->ShowDamageNumber(FVector::ZeroVector, 2.f, true);
	UProjectRDamageNumberWidget* SecondNumber = HUDWidget->GetDamageNumber(1);
	TestEqual(TEXT("Several numbers coexist"), HUDWidget->GetDamageNumberCount(), 2);
	TestTrue(TEXT("Concurrent numbers have distinct instances"), FirstNumber != SecondNumber);
	HUDWidget->AdvanceDamageNumbers(0.4f);
	TestEqual(TEXT("Only finished number leaves the layer"), HUDWidget->GetDamageNumberCount(), 1);
	TestNull(TEXT("Finished number has no parent"), FirstNumber->GetParent());
	TestEqual(TEXT("Second number stays active"), HUDWidget->GetDamageNumber(0), SecondNumber);
	HUDWidget->ShowDamageNumber(FVector(30.f, 40.f, 50.f), 3.f, false);
	TestEqual(TEXT("Next number reuses released instance"), HUDWidget->GetDamageNumber(1), FirstNumber);
	TestEqual(TEXT("Reused number has new location"), FirstNumber->GetWorldLocation(), FVector(30.f, 40.f, 50.f));
	HUDWidget->AdvanceDamageNumbers(1.f);
	TestEqual(TEXT("Collapsed numbers still expire, including multiple in one tick"), HUDWidget->GetDamageNumberCount(), 0);
	HUDWidget->ReleaseSlateResources(true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRDamageNumberRepossessTest, "ProjectR.UI.DamageNumber.RepossessionAndForwarding", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRDamageNumberRepossessTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRDamageNumberTests;
	// IsPlayerControlled needs a PlayerState, which controllers only get from a game mode.
	FProjectRTestWorld TestWorld(false, AGameModeBase::StaticClass());
	AProjectRTestCharacter* Target = SpawnCharacter(TestWorld.Get());
	APlayerController* PlayerController = TestWorld.Get().SpawnActor<APlayerController>();
	AProjectRHUD* PlayerHUD = TestWorld.Get().SpawnActor<AProjectRHUD>();
	UProjectRTestHUDWidget* HUDWidget = NewObject<UProjectRTestHUDWidget>(&TestWorld.Get());
	HUDWidget->ConfigureDamageNumbers(true, true);
	SetObjectProperty(*PlayerHUD, TEXT("HUDWidget"), HUDWidget);
	SetObjectProperty(*PlayerController, TEXT("MyHUD"), PlayerHUD);
	UAbilitySystemComponent* AbilitySystem = Target->GetAbilitySystemComponent();
	ApplyDamage(*AbilitySystem, 10.f);
	TestEqual(TEXT("Enemy damage reaches the first player's HUD"), HUDWidget->GetDamageNumberCount(), 1);
	UProjectRTestDamageNumberWidget* EnemyNumber = Cast<UProjectRTestDamageNumberWidget>(HUDWidget->GetDamageNumber(0));
	if (!TestNotNull(TEXT("Enemy number"), EnemyNumber)) { return false; }
	TestEqual(TEXT("Enemy uses enemy color"), EnemyNumber->GetDisplayedColor(), FLinearColor::White);
	TestEqual(TEXT("Character supplies capsule top"), EnemyNumber->GetWorldLocation(),
		Target->GetCapsuleComponent()->GetComponentLocation() + FVector::UpVector * Target->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	Target->GetController()->UnPossess();
	PlayerController->Possess(Target);
	PlayerController->UnPossess();
	PlayerController->Possess(Target);
	ApplyDamage(*AbilitySystem, 10.f);
	TestEqual(TEXT("Repeated possession still forwards exactly once"), HUDWidget->GetDamageNumberCount(), 2);
	UProjectRTestDamageNumberWidget* PlayerNumber = Cast<UProjectRTestDamageNumberWidget>(HUDWidget->GetDamageNumber(1));
	if (!TestNotNull(TEXT("Player number"), PlayerNumber)) { return false; }
	TestEqual(TEXT("Player uses player color"), PlayerNumber->GetDisplayedColor(), FLinearColor::Red);
	HUDWidget->AdvanceDamageNumbers(1.f);
	ApplyDamage(*AbilitySystem, 100.f);
	TestTrue(TEXT("Lethal hit kills character"), Target->IsDead());
	TestEqual(TEXT("Lethal hit forwards before death"), HUDWidget->GetDamageNumberCount(), 1);
	PlayerNumber = Cast<UProjectRTestDamageNumberWidget>(HUDWidget->GetDamageNumber(0));
	if (!TestNotNull(TEXT("Lethal number"), PlayerNumber)) { return false; }
	TestEqual(TEXT("Lethal hit retains player classification"), PlayerNumber->GetDisplayedColor(), FLinearColor::Red);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRDamageNumberNoHUDTest, "ProjectR.UI.DamageNumber.NoHUD", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRDamageNumberNoHUDTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("NoPlayerController"), TEXT("NoHUD"), TEXT("OtherHUD"), TEXT("NoHUDWidget")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRDamageNumberNoHUDTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRDamageNumberTests;
	FProjectRTestWorld TestWorld;
	AProjectRTestCharacter* Target = SpawnCharacter(TestWorld.Get());
	if (Parameters != TEXT("NoPlayerController"))
	{
		APlayerController* PlayerController = TestWorld.Get().SpawnActor<APlayerController>();
		AHUD* PlayerHUD = nullptr;
		if (Parameters == TEXT("OtherHUD")) { PlayerHUD = TestWorld.Get().SpawnActor<AHUD>(); }
		if (Parameters == TEXT("NoHUDWidget")) { PlayerHUD = TestWorld.Get().SpawnActor<AProjectRHUD>(); }
		SetObjectProperty(*PlayerController, TEXT("MyHUD"), PlayerHUD);
	}
	UAbilitySystemComponent* AbilitySystem = Target->GetAbilitySystemComponent();
	ApplyDamage(*AbilitySystem, 10.f);
	TestEqual(TEXT("Damage still applies without a usable HUD"), AbilitySystem->GetNumericAttribute(UProjectRAttributeSet::GetHealthAttribute()), 90.f);
	ApplyDamage(*AbilitySystem, 100.f);
	TestTrue(TEXT("Death still works without a usable HUD"), Target->IsDead());
	return true;
}
#endif
