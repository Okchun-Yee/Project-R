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

void CheckExtraOffset(FAutomationTestBase& Test, const TCHAR* Context, const UProjectRDamageNumberWidget& Number, float ExpectedY)
{
	const FVector2D Offset = Number.GetScreenOffset();
	Test.TestTrue(FString::Printf(TEXT("%s: X includes at most 5 px jitter"), Context), Offset.X >= 35.f && Offset.X <= 45.f);
	Test.TestEqual(FString::Printf(TEXT("%s: vertical offset"), Context), Offset.Y, static_cast<double>(ExpectedY));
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
	const FDelegateHandle AppliedHandle = Attributes->OnDamageApplied.AddLambda([&](float Amount, bool)
	{
		++AppliedCount;
		ReportedDamage = Amount;
		Order += TEXT("Applied;");
		TestEqual(TEXT("Signal follows the health update"), Attributes->GetHealth(), FMath::Max(0.f, HealthBefore - Damage));
		TestFalse(TEXT("Signal precedes the dead state"), Target->IsDead());
		TestNotNull(TEXT("Signal retains possession on a lethal hit"), Target->GetController());
	});
	const FDelegateHandle DamagedHandle = Attributes->OnDamaged.AddLambda([&](float Amount, bool)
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
	NumberWidget->Start(nullptr, HitLocation, 0.1f, false, false, FVector2D::ZeroVector);
	TestTrue(TEXT("Missing controls are safe"), NumberWidget->Advance(0.1f));
	NumberWidget->CreateTestControls();
	NumberWidget->Start(nullptr, HitLocation, 10.4f, false, false, FVector2D::ZeroVector);
	TestEqual(TEXT("Damage below half rounds down"), NumberWidget->GetDisplayedText(), FString(TEXT("10")));
	NumberWidget->Start(nullptr, HitLocation, 10.5f, false, false, FVector2D::ZeroVector);
	TestEqual(TEXT("Damage from half rounds up"), NumberWidget->GetDisplayedText(), FString(TEXT("11")));
	TestEqual(TEXT("Enemy damage is white"), NumberWidget->GetDisplayedColor(), FLinearColor::White);
	TestEqual(TEXT("World location is retained"), NumberWidget->GetWorldLocation(), HitLocation);
	TestTrue(TEXT("Active before lifetime"), NumberWidget->Advance(0.4f));
	NumberWidget->Start(nullptr, FVector::ZeroVector, 10.f, true, false, FVector2D::ZeroVector);
	TestEqual(TEXT("Whole damage stays whole"), NumberWidget->GetDisplayedText(), FString(TEXT("10")));
	TestEqual(TEXT("Player damage is red"), NumberWidget->GetDisplayedColor(), FLinearColor::Red);
	TestEqual(TEXT("Restart replaces location"), NumberWidget->GetWorldLocation(), FVector::ZeroVector);
	TestTrue(TEXT("Restart resets elapsed time"), NumberWidget->Advance(0.4f));
	TestFalse(TEXT("Lifetime expires at the boundary"), NumberWidget->Advance(0.4f));
	TestFalse(TEXT("Expired number stays expired"), NumberWidget->Advance(0.1f));
	NumberWidget->Start(nullptr, HitLocation, 1.f, false, false, FVector2D::ZeroVector);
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
	HUDWidget->ShowDamageNumber(nullptr, FVector::ZeroVector, 10.f, false, false);
	HUDWidget->ShowDamageNumber(nullptr, FVector::ZeroVector, 10.f, true, false);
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
	HUDWidget->ShowDamageNumber(nullptr, FVector(10.f, 20.f, 30.f), 1.f, false, false);
	UProjectRDamageNumberWidget* FirstNumber = HUDWidget->GetDamageNumber(0);
	if (!TestNotNull(TEXT("First number"), FirstNumber)) { return false; }
	TestEqual(TEXT("Failed initial projection is hidden immediately"), FirstNumber->GetVisibility(), ESlateVisibility::Collapsed);
	UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(FirstNumber->Slot);
	if (!TestNotNull(TEXT("Canvas slot"), CanvasSlot)) { return false; }
	TestTrue(TEXT("Number auto sizes"), CanvasSlot->GetAutoSize());
	TestEqual(TEXT("Number aligns at bottom center"), CanvasSlot->GetAlignment(), FVector2D(0.5f, 1.f));
	HUDWidget->AdvanceDamageNumbers(0.4f);
	HUDWidget->ShowDamageNumber(nullptr, FVector::ZeroVector, 2.f, true, false);
	UProjectRDamageNumberWidget* SecondNumber = HUDWidget->GetDamageNumber(1);
	TestEqual(TEXT("Several numbers coexist"), HUDWidget->GetDamageNumberCount(), 2);
	TestTrue(TEXT("Concurrent numbers have distinct instances"), FirstNumber != SecondNumber);
	HUDWidget->AdvanceDamageNumbers(0.4f);
	TestEqual(TEXT("Only finished number leaves the layer"), HUDWidget->GetDamageNumberCount(), 1);
	TestNull(TEXT("Finished number has no parent"), FirstNumber->GetParent());
	TestEqual(TEXT("Second number stays active"), HUDWidget->GetDamageNumber(0), SecondNumber);
	HUDWidget->ShowDamageNumber(nullptr, FVector(30.f, 40.f, 50.f), 3.f, false, false);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRDamageNumberExtraDisplayTest, "ProjectR.UI.DamageNumber.ExtraDisplayAndReset", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRDamageNumberExtraDisplayTest::RunTest(const FString& Parameters)
{
	FProjectRTestWorld TestWorld;
	AActor* Target = TestWorld.Get().SpawnActor<AActor>();
	auto* Number = NewObject<UProjectRTestDamageNumberWidget>(&TestWorld.Get());
	Number->CreateTestControls();
	for (bool bPlayerDamaged : {false, true})
	{
		Number->Start(Target, FVector::ZeroVector, 7.f, bPlayerDamaged, true, FVector2D(0.f, -24.f));
		TestEqual(TEXT("Extra color overrides either team color"), Number->GetDisplayedColor(), FLinearColor(1.f, 0.85f, 0.1f));
		ProjectRDamageNumberTests::CheckExtraOffset(*this, TEXT("Extra and stack offsets add"), *Number, -40.f);
		TestEqual(TEXT("Target retained weakly"), Number->GetDamagedActor(), static_cast<const AActor*>(Target));
		TestTrue(TEXT("Extra flag retained"), Number->IsExtraDamage());
	}
	Number->Advance(0.2f);
	TestEqual(TEXT("Age follows elapsed widget time"), Number->GetAge(), 0.2f);
	Number->Start(nullptr, FVector::ZeroVector, 10.f, false, false, FVector2D::ZeroVector);
	TestNull(TEXT("Restart clears previous target"), Number->GetDamagedActor());
	TestFalse(TEXT("Restart clears extra flag"), Number->IsExtraDamage());
	TestEqual(TEXT("Base restart clears both offsets"), Number->GetScreenOffset(), FVector2D::ZeroVector);
	TestEqual(TEXT("Base restart restores enemy color"), Number->GetDisplayedColor(), FLinearColor::White);
	TestEqual(TEXT("Restart resets age"), Number->GetAge(), 0.f);
	auto* HUD = NewObject<UProjectRTestHUDWidget>(&TestWorld.Get());
	HUD->ConfigureDamageNumbers(true, true);
	HUD->ShowDamageNumber(Target, FVector::ZeroVector, 7.f, true, true);
	auto* PooledNumber = HUD->GetDamageNumber(0);
	HUD->AdvanceDamageNumbers(1.f);
	HUD->ShowDamageNumber(nullptr, FVector::ZeroVector, 10.f, false, false);
	TestEqual(TEXT("Base reuses released extra widget"), HUD->GetDamageNumber(0), PooledNumber);
	TestNull(TEXT("Pool reuse clears extra target"), PooledNumber->GetDamagedActor());
	TestFalse(TEXT("Pool reuse clears extra classification"), PooledNumber->IsExtraDamage());
	TestEqual(TEXT("Pool reuse clears extra offset and jitter"), PooledNumber->GetScreenOffset(), FVector2D::ZeroVector);
	TestEqual(TEXT("Pool reuse restores base color"), CastChecked<UProjectRTestDamageNumberWidget>(PooledNumber)->GetDisplayedColor(), FLinearColor::White);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRDamageNumberFontScaleTest, "ProjectR.UI.DamageNumber.FontScale", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRDamageNumberFontScaleTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("BaseFirst"), TEXT("ExtraFirst")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRDamageNumberFontScaleTest::RunTest(const FString& Parameters)
{
	FProjectRTestWorld TestWorld;
	auto* Number = NewObject<UProjectRTestDamageNumberWidget>(&TestWorld.Get());
	for (bool bExtra : {false, true})
	{
		Number->Start(nullptr, FVector::ZeroVector, 10.f, false, bExtra, FVector2D::ZeroVector);
		TestTrue(TEXT("Missing text is safe for base and extra damage"), Number->Advance(0.1f));
	}
	Number->CreateTestControls();
	FSlateFontInfo BaseFont = Number->GetDisplayedFont();
	BaseFont.Size = 35;
	BaseFont.TypefaceFontName = TEXT("Bold");
	BaseFont.OutlineSettings.OutlineSize = 2;
	BaseFont.OutlineSettings.OutlineColor = FLinearColor::Blue;
	Number->SetTestFont(BaseFont);
	FWidgetTransform Transform;
	Transform.Scale = FVector2D(1.2f, 0.8f);
	Transform.Translation = FVector2D(12.f, -6.f);
	Number->SetRenderTransform(Transform);
	if (Parameters == TEXT("BaseFirst"))
	{
		Number->Start(nullptr, FVector::ZeroVector, 10.f, false, false, FVector2D::ZeroVector);
		TestTrue(TEXT("First base retains the asset font exactly"), Number->GetDisplayedFont() == BaseFont);
	}
	for (int32 Index = 0; Index < 2; ++Index)
	{
		Number->Start(nullptr, FVector::ZeroVector, 7.f, false, true, FVector2D::ZeroVector);
		FSlateFontInfo ExpectedFont = BaseFont;
		ExpectedFont.Size = 21;
		TestTrue(TEXT("Default extra scale is 0.6 and retains other font settings"), Number->GetDisplayedFont() == ExpectedFont);
		Number->Start(nullptr, FVector::ZeroVector, 7.f, false, true, FVector2D::ZeroVector);
		TestTrue(TEXT("Consecutive extras do not compound the scale"), Number->GetDisplayedFont() == ExpectedFont);
		Number->Start(nullptr, FVector::ZeroVector, 10.f, true, false, FVector2D::ZeroVector);
		TestTrue(TEXT("Base restores the original font after extra damage"), Number->GetDisplayedFont() == BaseFont);
	}
	Number->SetExtraDamageFontScale(0.8f);
	Number->Start(nullptr, FVector::ZeroVector, 7.f, false, true, FVector2D::ZeroVector);
	FSlateFontInfo ExpectedFont = BaseFont;
	ExpectedFont.Size = 28;
	TestTrue(TEXT("Custom scale uses the original asset size"), Number->GetDisplayedFont() == ExpectedFont);
	TestTrue(TEXT("Font scaling preserves the render transform"), Number->GetRenderTransform() == Transform);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRDamageNumberFontPoolTest, "ProjectR.UI.DamageNumber.FontScalePoolReuse", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRDamageNumberFontPoolTest::RunTest(const FString& Parameters)
{
	FProjectRTestWorld TestWorld;
	auto* HUD = NewObject<UProjectRTestHUDWidget>(&TestWorld.Get());
	HUD->ConfigureDamageNumbers(true, true);
	HUD->ShowDamageNumber(nullptr, FVector::ZeroVector, 10.f, false, false);
	auto* Number = Cast<UProjectRTestDamageNumberWidget>(HUD->GetDamageNumber(0));
	if (!TestNotNull(TEXT("Pooled damage number"), Number)) { return false; }
	const FSlateFontInfo BaseFont = Number->GetDisplayedFont();
	for (bool bExtra : {true, false, true})
	{
		HUD->AdvanceDamageNumbers(1.f);
		HUD->ShowDamageNumber(nullptr, FVector::ZeroVector, 7.f, false, bExtra);
		TestEqual(TEXT("Same widget is reused for each damage kind"), HUD->GetDamageNumber(0), static_cast<UProjectRDamageNumberWidget*>(Number));
		FSlateFontInfo ExpectedFont = BaseFont;
		if (bExtra) { ExpectedFont.Size = BaseFont.Size * 0.6f; }
		TestTrue(TEXT("Pool reuse scales or restores the original font without compounding"), Number->GetDisplayedFont() == ExpectedFont);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRDamageNumberStackTest, "ProjectR.UI.DamageNumber.Stacking", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRDamageNumberStackTest::RunTest(const FString& Parameters)
{
	FProjectRTestWorld TestWorld;
	auto* HUD = NewObject<UProjectRTestHUDWidget>(&TestWorld.Get());
	HUD->ConfigureDamageNumbers(true, true);
	AActor* Target = TestWorld.Get().SpawnActor<AActor>();
	AActor* Other = TestWorld.Get().SpawnActor<AActor>();
	const FVector Location(10.f, 20.f, 30.f);
	HUD->ShowDamageNumber(Target, Location, 10.f, false, false);
	HUD->AdvanceDamageNumbers(0.05f);
	HUD->ShowDamageNumber(Target, Location, 10.f, false, false);
	HUD->ShowDamageNumber(Target, Location, 10.f, true, false);
	TestEqual(TEXT("First base has no offset"), HUD->GetDamageNumber(0)->GetScreenOffset(), FVector2D::ZeroVector);
	TestEqual(TEXT("Second base stacks once"), HUD->GetDamageNumber(1)->GetScreenOffset(), FVector2D(0.f, -24.f));
	TestEqual(TEXT("Third base stacks twice regardless of player flag"), HUD->GetDamageNumber(2)->GetScreenOffset(), FVector2D(0.f, -48.f));
	HUD->ShowDamageNumber(Other, Location, 10.f, false, false);
	TestEqual(TEXT("Different actor never joins target stack"), HUD->GetDamageNumber(3)->GetScreenOffset(), FVector2D::ZeroVector);
	for (int32 Index = 4; Index <= 5; ++Index)
	{
		HUD->ShowDamageNumber(nullptr, Location, 10.f, false, false);
		TestEqual(TEXT("Null actors never stack"), HUD->GetDamageNumber(Index)->GetScreenOffset(), FVector2D::ZeroVector);
	}
	HUD->ShowDamageNumber(Target, Location, 7.f, false, true);
	HUD->ShowDamageNumber(Target, Location, 8.f, false, true);
	ProjectRDamageNumberTests::CheckExtraOffset(*this, TEXT("Extra ignores existing base numbers"), *HUD->GetDamageNumber(6), -16.f);
	ProjectRDamageNumberTests::CheckExtraOffset(*this, TEXT("Second extra uses fallback height minus overlap"), *HUD->GetDamageNumber(7), -38.f);
	HUD->ShowDamageNumber(Target, Location, 10.f, false, false);
	TestEqual(TEXT("Base ignores existing extras"), HUD->GetDamageNumber(8)->GetScreenOffset(), FVector2D(0.f, -72.f));
	// All numbers stay alive, but even the newest ones have passed the stack window.
	HUD->AdvanceDamageNumbers(0.16f);
	HUD->ShowDamageNumber(Target, Location, 10.f, false, false);
	HUD->ShowDamageNumber(Target, Location, 7.f, false, true);
	TestEqual(TEXT("Old base numbers do not stack"), HUD->GetDamageNumber(9)->GetScreenOffset(), FVector2D::ZeroVector);
	ProjectRDamageNumberTests::CheckExtraOffset(*this, TEXT("Old extra numbers do not stack"), *HUD->GetDamageNumber(10), -16.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRDamageNumberJitterTest, "ProjectR.UI.DamageNumber.ExtraJitter", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRDamageNumberJitterTest::RunTest(const FString& Parameters)
{
	FProjectRTestWorld TestWorld;
	auto* Number = NewObject<UProjectRTestDamageNumberWidget>(&TestWorld.Get());
	const FVector2D Stack(3.f, -12.f);
	for (float Range : {5.f, 11.f, 0.f})
	{
		Number->SetExtraDamageJitterX(Range);
		for (int32 Index = 0; Index < 64; ++Index)
		{
			Number->Start(nullptr, FVector::ZeroVector, 7.f, false, true, Stack);
			const FVector2D Offset = Number->GetScreenOffset();
			TestTrue(TEXT("Extra jitter stays within the configured range after extra and stack offsets"),
				Offset.X >= 43.f - Range && Offset.X <= 43.f + Range);
			TestEqual(TEXT("Jitter has no vertical component"), Offset.Y, -28.0);
			Number->Advance(0.1f);
			TestEqual(TEXT("Jitter stays fixed throughout the lifetime"), Number->GetScreenOffset(), Offset);
			if (Range == 0.f)
			{
				TestEqual(TEXT("Zero jitter gives a fixed position"), Offset, FVector2D(43.f, -28.f));
			}
			Number->Start(nullptr, FVector::ZeroVector, 10.f, false, false, Stack);
			TestEqual(TEXT("Base restart clears jitter and preserves its stack offset"), Number->GetScreenOffset(), Stack);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRDamageNumberMeasuredStackTest, "ProjectR.UI.DamageNumber.ExtraMeasuredStack", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRDamageNumberMeasuredStackTest::RunTest(const FString& Parameters)
{
	FProjectRTestWorld TestWorld;
	auto* HUD = NewObject<UProjectRTestHUDWidget>(&TestWorld.Get());
	HUD->ConfigureDamageNumbers(true, true);
	// Keep the Slate HUD alive so its live canvas builds each added number's SizeBox root.
	const TSharedRef<SWidget> SlateHUD = HUD->TakeWidget();
	HUD->SetTestStackOffset(FVector2D(13.f, -80.f));
	AActor* Target = TestWorld.Get().SpawnActor<AActor>();
	HUD->ShowDamageNumber(Target, FVector::ZeroVector, 7.f, false, true);
	auto* First = CastChecked<UProjectRTestDamageNumberWidget>(HUD->GetDamageNumber(0));
	TestTrue(TEXT("Live canvas constructs the first number's Slate widget"), First->GetCachedWidget().IsValid());
	First->UseDamageTextLayout();
	// Mapless projection collapses numbers; expose their layout for real text measurement.
	First->SetVisibility(ESlateVisibility::HitTestInvisible);
	HUD->ShowDamageNumber(Target, FVector::ZeroVector, 8.f, false, true);
	const float FirstHeight = First->GetDesiredSize().Y;
	TestTrue(TEXT("Spawn prepass measures the real extra text height"), FirstHeight > 2.f);
	ProjectRDamageNumberTests::CheckExtraOffset(*this, TEXT("Second uses first measured height and default overlap"),
		*HUD->GetDamageNumber(1), -16.f - FMath::Max(0.f, FirstHeight - 2.f));
	auto* Second = CastChecked<UProjectRTestDamageNumberWidget>(HUD->GetDamageNumber(1));
	TestTrue(TEXT("Live canvas constructs the second number's Slate widget"), Second->GetCachedWidget().IsValid());
	Second->UseDamageTextLayout();
	FSlateFontInfo Font = Second->GetDisplayedFont();
	Font.Size = 55;
	Second->SetTestFont(Font);
	Second->SetVisibility(ESlateVisibility::HitTestInvisible);
	HUD->ShowDamageNumber(Target, FVector::ZeroVector, 9.f, false, true);
	const float SecondHeight = Second->GetDesiredSize().Y;
	TestTrue(TEXT("Second number has a different measured height"), SecondHeight > FirstHeight);
	ProjectRDamageNumberTests::CheckExtraOffset(*this, TEXT("Third sums both earlier heights minus overlap"),
		*HUD->GetDamageNumber(2), -16.f - FMath::Max(0.f, FirstHeight - 2.f) - FMath::Max(0.f, SecondHeight - 2.f));
	HUD->ShowDamageNumber(TestWorld.Get().SpawnActor<AActor>(), FVector::ZeroVector, 7.f, false, true);
	ProjectRDamageNumberTests::CheckExtraOffset(*this, TEXT("Other actor extras do not join measured stack"), *HUD->GetDamageNumber(3), -16.f);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRDamageNumberStackFallbackTest, "ProjectR.UI.DamageNumber.ExtraStackFallback", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRDamageNumberStackFallbackTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("ZeroHeight"), TEXT("OverlapExceedsHeight"), TEXT("DownwardFallback")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRDamageNumberStackFallbackTest::RunTest(const FString& Parameters)
{
	FProjectRTestWorld TestWorld;
	auto* HUD = NewObject<UProjectRTestHUDWidget>(&TestWorld.Get());
	HUD->ConfigureDamageNumbers(true, true);
	// Retain the Slate tree while the production prepass measures the configured SizeBoxes.
	const TSharedRef<SWidget> SlateHUD = HUD->TakeWidget();
	HUD->SetExtraStackOverlap(3.f);
	HUD->SetTestStackOffset(FVector2D(17.f, Parameters == TEXT("DownwardFallback") ? 24.f : -24.f));
	AActor* Target = TestWorld.Get().SpawnActor<AActor>();
	HUD->ShowDamageNumber(Target, FVector::ZeroVector, 7.f, false, true);
	auto* First = CastChecked<UProjectRTestDamageNumberWidget>(HUD->GetDamageNumber(0));
	TestTrue(TEXT("Live canvas constructs the first number's Slate widget"), First->GetCachedWidget().IsValid());
	First->SetTestLayoutHeight(Parameters == TEXT("OverlapExceedsHeight") ? 1.f : 0.f);
	First->SetVisibility(ESlateVisibility::HitTestInvisible);
	HUD->ShowDamageNumber(Target, FVector::ZeroVector, 8.f, false, true);
	TestEqual(TEXT("Layout supplies the requested height"), First->GetDesiredSize().Y,
		Parameters == TEXT("OverlapExceedsHeight") ? 1.0 : 0.0);
	const float FirstStep = Parameters == TEXT("ZeroHeight") ? 21.f : 0.f;
	ProjectRDamageNumberTests::CheckExtraOffset(*this, TEXT("Fallback or overlap never moves down"), *HUD->GetDamageNumber(1), -16.f - FirstStep);
	auto* Second = CastChecked<UProjectRTestDamageNumberWidget>(HUD->GetDamageNumber(1));
	TestTrue(TEXT("Live canvas constructs the second number's Slate widget"), Second->GetCachedWidget().IsValid());
	Second->SetTestLayoutHeight(13.f);
	Second->SetVisibility(ESlateVisibility::HitTestInvisible);
	HUD->ShowDamageNumber(Target, FVector::ZeroVector, 9.f, false, true);
	ProjectRDamageNumberTests::CheckExtraOffset(*this, TEXT("Each step independently uses its measured or fallback height"),
		*HUD->GetDamageNumber(2), -16.f - FirstStep - 10.f);
	HUD->ShowDamageNumber(Target, FVector::ZeroVector, 10.f, false, false);
	HUD->ShowDamageNumber(Target, FVector::ZeroVector, 10.f, false, false);
	TestEqual(TEXT("Base retains both configured stack components and ignores extras"), HUD->GetDamageNumber(4)->GetScreenOffset(),
		FVector2D(17.f, Parameters == TEXT("DownwardFallback") ? 24.f : -24.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRDamageNumberStackBoundaryTest, "ProjectR.UI.DamageNumber.StackWindowBoundary", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRDamageNumberStackBoundaryTest::RunTest(const FString& Parameters)
{
	FProjectRTestWorld TestWorld;
	auto* HUD = NewObject<UProjectRTestHUDWidget>(&TestWorld.Get());
	HUD->ConfigureDamageNumbers(true, true);
	AActor* Target = TestWorld.Get().SpawnActor<AActor>();
	HUD->ShowDamageNumber(Target, FVector::ZeroVector, 10.f, false, false);
	HUD->AdvanceDamageNumbers(0.15f);
	HUD->ShowDamageNumber(Target, FVector::ZeroVector, 10.f, false, false);
	TestEqual(TEXT("Exact boundary is outside window"), HUD->GetDamageNumber(1)->GetScreenOffset(), FVector2D::ZeroVector);
	HUD->ShowDamageNumber(Target, FVector::ZeroVector, 7.f, false, true);
	HUD->AdvanceDamageNumbers(0.15f);
	HUD->ShowDamageNumber(Target, FVector::ZeroVector, 8.f, false, true);
	ProjectRDamageNumberTests::CheckExtraOffset(*this, TEXT("Exact boundary also excludes extras"), *HUD->GetDamageNumber(3), -16.f);
	*FindFProperty<FFloatProperty>(UProjectRHUDWidget::StaticClass(), TEXT("StackWindow"))->ContainerPtrToValuePtr<float>(HUD) = 0.f;
	HUD->ShowDamageNumber(Target, FVector::ZeroVector, 10.f, false, false);
	TestEqual(TEXT("Zero window disables stacking even in same frame"), HUD->GetDamageNumber(4)->GetScreenOffset(), FVector2D::ZeroVector);
	HUD->ShowDamageNumber(Target, FVector::ZeroVector, 9.f, false, true);
	ProjectRDamageNumberTests::CheckExtraOffset(*this, TEXT("Zero window also disables extra stacking"), *HUD->GetDamageNumber(5), -16.f);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRExtraDamageSignalTest, "ProjectR.UI.DamageNumber.ExtraDamageSignal", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRExtraDamageSignalTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("DynamicTag"), TEXT("DefinitionTag")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRExtraDamageSignalTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRDamageNumberTests;
	using namespace ProjectRGameplayTags;
	FProjectRTestWorld TestWorld;
	AProjectRTestCharacter* Target = SpawnCharacter(TestWorld.Get());
	auto* ASC = Target->GetAbilitySystemComponent();
	auto* Attributes = const_cast<UProjectRAttributeSet*>(ASC->GetSetChecked<UProjectRAttributeSet>());
	auto* HUD = TestWorld.Get().SpawnActor<AProjectRHUD>();
	auto* Player = TestWorld.Get().SpawnActor<APlayerController>();
	auto* Widget = NewObject<UProjectRTestHUDWidget>(&TestWorld.Get());
	Widget->ConfigureDamageNumbers(true, true);
	SetObjectProperty(*HUD, TEXT("HUDWidget"), Widget);
	SetObjectProperty(*Player, TEXT("MyHUD"), HUD);
	int32 ReactEvents = 0;
	int32 AppliedEvents = 0;
	int32 DamagedEvents = 0;
	const auto ReactHandle = ASC->GenericGameplayEventCallbacks.FindOrAdd(Event_Hit_React).AddLambda(
		[&](const FGameplayEventData*) { ++ReactEvents; });
	const auto AppliedHandle = Attributes->OnDamageApplied.AddLambda([&](float Damage, bool bExtraDamage)
	{
		++AppliedEvents;
		TestEqual(TEXT("Applied delegate carries amount"), Damage, 10.f);
		TestEqual(TEXT("Applied flag matches tagged then base hit"), bExtraDamage, AppliedEvents == 1);
	});
	const auto DamagedHandle = Attributes->OnDamaged.AddLambda([&](float Damage, bool bExtraDamage)
	{
		++DamagedEvents;
		TestEqual(TEXT("Damaged delegate carries amount"), Damage, 10.f);
		TestEqual(TEXT("Damaged flag matches tagged then base hit"), bExtraDamage, DamagedEvents == 1);
	});
	const TSubclassOf<UGameplayEffect> EffectClass = Parameters == TEXT("DefinitionTag")
		? UProjectRTestExtraDamageEffect::StaticClass() : UProjectRGameplayEffect_Damage::StaticClass();
	auto Spec = ASC->MakeOutgoingSpec(EffectClass, 1.f, ASC->MakeEffectContext());
	Spec.Data->SetSetByCallerMagnitude(SetByCaller_Damage, 10.f);
	if (Parameters == TEXT("DynamicTag")) { Spec.Data->AddDynamicAssetTag(Damage_Extra); }
	ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	TestEqual(TEXT("Extra damage lowers health"), Attributes->GetHealth(), 90.f);
	TestEqual(TEXT("Extra damage sends no react event"), ReactEvents, 0);
	TestEqual(TEXT("Extra forwards to HUD once"), Widget->GetDamageNumberCount(), 1);
	if (auto* Number = Widget->GetDamageNumber(0))
	{
		TestTrue(TEXT("HUD retains extra classification"), Number->IsExtraDamage());
		TestEqual(TEXT("HUD retains damaged actor"), Number->GetDamagedActor(), static_cast<const AActor*>(Target));
		CheckExtraOffset(*this, TEXT("HUD applies extra offset"), *Number, -16.f);
	}
	ApplyDamage(*ASC, 10.f);
	TestEqual(TEXT("Base damage lowers health too"), Attributes->GetHealth(), 80.f);
	TestEqual(TEXT("Base damage sends react event"), ReactEvents, 1);
	TestEqual(TEXT("Both hits broadcast applied"), AppliedEvents, 2);
	TestEqual(TEXT("Both surviving hits broadcast damaged"), DamagedEvents, 2);
	ASC->GenericGameplayEventCallbacks.FindChecked(Event_Hit_React).Remove(ReactHandle);
	Attributes->OnDamageApplied.Remove(AppliedHandle);
	Attributes->OnDamaged.Remove(DamagedHandle);
	return true;
}
#endif
