#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AIController.h"
#include "AbilitySystem/Abilities/ProjectRAbility_HitReact.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Weaken.h"
#include "AbilitySystem/ProjectRAbilitySet.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Components/WidgetComponent.h"
#include "Enemy/ProjectREnemyData.h"
#include "Engine/World.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestEnemy.h"
#include "Tests/Support/ProjectRTestWidgets.h"
#include "Tests/Support/ProjectRTestWorld.h"
#include "UObject/UnrealType.h"

namespace ProjectRHealthBarTests
{
AProjectRTestEnemy* CreateDeferredEnemy(FProjectRTestWorld& TestWorld, const FString& Parameters)
{
	AProjectRTestEnemy* Enemy = TestWorld.Get().SpawnActorDeferred<AProjectRTestEnemy>(AProjectRTestEnemy::StaticClass(), FTransform::Identity,
		nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Enemy) { return nullptr; }
	Enemy->AutoPossessAI = EAutoPossessAI::Disabled;
	if (Parameters != TEXT("NoData"))
	{
		UProjectREnemyData* EnemyData = NewObject<UProjectREnemyData>(Enemy);
		EnemyData->HitReactMontage = NewObject<UAnimMontage>(EnemyData);
		EnemyData->DeathMontage = NewObject<UAnimMontage>(EnemyData);
		EnemyData->CorpseLifeSpan = 0.f;
		Enemy->SetTestEnemyData(EnemyData);
	}
	UProjectRAbilitySet* AbilitySet = NewObject<UProjectRAbilitySet>(Enemy);
	if (Parameters == TEXT("Ability"))
	{
		AbilitySet->Abilities = {{UProjectRAbility_HitReact::StaticClass(), ProjectRGameplayTags::Event_Hit_React}};
	}
	FindFProperty<FObjectProperty>(AProjectRCharacterBase::StaticClass(), TEXT("StartupAbilitySet"))
		->SetObjectPropertyValue_InContainer(Enemy, AbilitySet);
	return Enemy;
}

void ApplyWeaken(UAbilitySystemComponent& AbilitySystem)
{
	FGameplayEffectSpecHandle Spec = AbilitySystem.MakeOutgoingSpec(UProjectRGameplayEffect_Weaken::StaticClass(), 1.f, AbilitySystem.MakeEffectContext());
	check(Spec.IsValid());
	Spec.Data->SetSetByCallerMagnitude(ProjectRGameplayTags::SetByCaller_Duration, 3.f);
	Spec.Data->SetSetByCallerMagnitude(ProjectRGameplayTags::SetByCaller_BaseDamageRate, 0.8f);
	AbilitySystem.ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
}

void ApplyDamage(UAbilitySystemComponent& AbilitySystem, float Amount)
{
	FGameplayEffectSpecHandle Spec = AbilitySystem.MakeOutgoingSpec(UProjectRGameplayEffect_Damage::StaticClass(), 1.f, AbilitySystem.MakeEffectContext());
	check(Spec.IsValid());
	Spec.Data->SetSetByCallerMagnitude(ProjectRGameplayTags::SetByCaller_Damage, Amount);
	AbilitySystem.ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
}

UAbilitySystemComponent* CreateAbilitySystem(UWorld& TestWorld)
{
	AActor* OwnerActor = TestWorld.SpawnActor<AActor>();
	check(OwnerActor);
	UAbilitySystemComponent* AbilitySystem = NewObject<UAbilitySystemComponent>(OwnerActor);
	OwnerActor->AddInstanceComponent(AbilitySystem);
	AbilitySystem->RegisterComponent();
	AbilitySystem->InitAbilityActorInfo(OwnerActor, OwnerActor);
	AbilitySystem->AddAttributeSetSubobject(NewObject<UProjectRAttributeSet>(OwnerActor));
	return AbilitySystem;
}

void InitializeHealth(UAbilitySystemComponent& AbilitySystem, float Maximum = 100.f, float Current = 100.f)
{
	AbilitySystem.SetNumericAttributeBase(UProjectRAttributeSet::GetMaxHealthAttribute(), Maximum);
	AbilitySystem.SetNumericAttributeBase(UProjectRAttributeSet::GetHealthAttribute(), Current);
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRHealthBarValuesTest, "ProjectR.UI.HealthBar.Values", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRHealthBarValuesTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHealthBarTests;
	FProjectRTestWorld TestWorld;
	UAbilitySystemComponent* AbilitySystem = CreateAbilitySystem(TestWorld.Get());
	InitializeHealth(*AbilitySystem);
	UProjectRTestHealthBarWidget* BarWidget = NewObject<UProjectRTestHealthBarWidget>(&TestWorld.Get());
	BarWidget->SetAbilitySystem(AbilitySystem);
	TestEqual(TEXT("Binding reads initialized health without a widget tree"), BarWidget->GetHealthPercent(), 1.f);
	ApplyDamage(*AbilitySystem, 25.f);
	TestEqual(TEXT("Non-lethal damage updates percent"), BarWidget->GetHealthPercent(), 0.75f);
	AbilitySystem->SetNumericAttributeBase(UProjectRAttributeSet::GetMaxHealthAttribute(), 200.f);
	TestEqual(TEXT("Max health change updates percent"), BarWidget->GetHealthPercent(), 0.375f);
	AbilitySystem->SetNumericAttributeBase(UProjectRAttributeSet::GetMaxHealthAttribute(), 50.f);
	TestEqual(TEXT("Percent is clamped to one"), BarWidget->GetHealthPercent(), 1.f);
	ApplyDamage(*AbilitySystem, 100.f);
	TestEqual(TEXT("Lethal damage empties the bar"), BarWidget->GetHealthPercent(), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRHealthBarInitializationTest, "ProjectR.UI.HealthBar.LateInitialization", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRHealthBarInitializationTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHealthBarTests;
	FProjectRTestWorld TestWorld;
	UAbilitySystemComponent* AbilitySystem = CreateAbilitySystem(TestWorld.Get());
	UProjectRTestHealthBarWidget* BarWidget = NewObject<UProjectRTestHealthBarWidget>(&TestWorld.Get());
	TestEqual(TEXT("No ability system is empty"), BarWidget->GetHealthPercent(), 0.f);
	BarWidget->SetAbilitySystem(AbilitySystem);
	TestEqual(TEXT("Zero max health is empty"), BarWidget->GetHealthPercent(), 0.f);
	InitializeHealth(*AbilitySystem, 80.f, 40.f);
	TestEqual(TEXT("Initialization after binding updates percent"), BarWidget->GetHealthPercent(), 0.5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRHealthBarRebindingTest, "ProjectR.UI.HealthBar.Rebinding", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRHealthBarRebindingTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHealthBarTests;
	FProjectRTestWorld TestWorld;
	UAbilitySystemComponent* FirstAbilitySystem = CreateAbilitySystem(TestWorld.Get());
	UAbilitySystemComponent* SecondAbilitySystem = CreateAbilitySystem(TestWorld.Get());
	InitializeHealth(*FirstAbilitySystem);
	InitializeHealth(*SecondAbilitySystem, 200.f, 100.f);
	UProjectRTestHealthBarWidget* BarWidget = NewObject<UProjectRTestHealthBarWidget>(&TestWorld.Get());
	BarWidget->SetAbilitySystem(FirstAbilitySystem);
	BarWidget->SetAbilitySystem(SecondAbilitySystem);
	TestEqual(TEXT("Rebinding immediately reads new values"), BarWidget->GetHealthPercent(), 0.5f);
	int32 PreviousRefreshes = BarWidget->RefreshCount;
	ApplyDamage(*FirstAbilitySystem, 10.f);
	FirstAbilitySystem->SetNumericAttributeBase(UProjectRAttributeSet::GetMaxHealthAttribute(), 120.f);
	TestEqual(TEXT("Neither old attribute refreshes the widget"), BarWidget->RefreshCount, PreviousRefreshes);
	TestEqual(TEXT("Old ability system cannot overwrite percent"), BarWidget->GetHealthPercent(), 0.5f);
	BarWidget->SetAbilitySystem(SecondAbilitySystem);
	BarWidget->SetAbilitySystem(SecondAbilitySystem);
	PreviousRefreshes = BarWidget->RefreshCount;
	ApplyDamage(*SecondAbilitySystem, 20.f);
	TestEqual(TEXT("Same ability system has exactly one health callback"), BarWidget->RefreshCount, PreviousRefreshes + 1);
	TestEqual(TEXT("New health is displayed"), BarWidget->GetHealthPercent(), 0.4f);
	PreviousRefreshes = BarWidget->RefreshCount;
	SecondAbilitySystem->SetNumericAttributeBase(UProjectRAttributeSet::GetMaxHealthAttribute(), 160.f);
	TestEqual(TEXT("Same ability system has exactly one max health callback"), BarWidget->RefreshCount, PreviousRefreshes + 1);
	BarWidget->SetAbilitySystem(nullptr);
	TestEqual(TEXT("Null immediately empties percent"), BarWidget->GetHealthPercent(), 0.f);
	PreviousRefreshes = BarWidget->RefreshCount;
	ApplyDamage(*SecondAbilitySystem, 10.f);
	SecondAbilitySystem->SetNumericAttributeBase(UProjectRAttributeSet::GetMaxHealthAttribute(), 180.f);
	TestEqual(TEXT("Null removes both callbacks"), BarWidget->RefreshCount, PreviousRefreshes);
	TestEqual(TEXT("Null stays empty"), BarWidget->GetHealthPercent(), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRHealthBarDisplayTest, "ProjectR.UI.HealthBar.DisplayAndScreenRemoval", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRHealthBarDisplayTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHealthBarTests;
	FProjectRTestWorld TestWorld;
	UAbilitySystemComponent* AbilitySystem = CreateAbilitySystem(TestWorld.Get());
	InitializeHealth(*AbilitySystem, 100.25f, 0.25f);
	UProjectRTestHealthBarWidget* BarWidget = NewObject<UProjectRTestHealthBarWidget>(&TestWorld.Get());
	BarWidget->CreateTestControls();
	BarWidget->SetAbilitySystem(AbilitySystem);
	TestEqual(TEXT("Living fractional health rounds up"), BarWidget->GetDisplayedText(), FString(TEXT("1 / 101")));
	TestEqual(TEXT("Progress control gets the current percent"), BarWidget->GetDisplayedPercent(), BarWidget->GetHealthPercent());
	BarWidget->SimulateScreenRemoval();
	InitializeHealth(*AbilitySystem, 100.f, 50.f);
	TestEqual(TEXT("Screen removal keeps subscriptions"), BarWidget->GetDisplayedPercent(), 0.5f);
	TestEqual(TEXT("Hidden text keeps updating"), BarWidget->GetDisplayedText(), FString(TEXT("50 / 100")));
	BarWidget->SetAbilitySystem(nullptr);
	TestEqual(TEXT("Unbinding clears progress control"), BarWidget->GetDisplayedPercent(), 0.f);
	TestEqual(TEXT("Unbinding clears text"), BarWidget->GetDisplayedText(), FString(TEXT("0 / 0")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRHealthBarHUDForwardingTest, "ProjectR.UI.HealthBar.HUDForwarding", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRHealthBarHUDForwardingTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHealthBarTests;
	FProjectRTestWorld TestWorld;
	UAbilitySystemComponent* AbilitySystem = CreateAbilitySystem(TestWorld.Get());
	InitializeHealth(*AbilitySystem, 100.f, 50.f);
	UProjectRTestHUDWidget* HUDWidget = NewObject<UProjectRTestHUDWidget>(&TestWorld.Get());
	HUDWidget->SetPlayerAbilitySystem(AbilitySystem);
	HUDWidget->SetPlayerAbilitySystem(nullptr);
	UProjectRTestHealthBarWidget* BarWidget = NewObject<UProjectRTestHealthBarWidget>(HUDWidget);
	HUDWidget->SetTestHealthBar(BarWidget);
	HUDWidget->SetPlayerAbilitySystem(AbilitySystem);
	TestEqual(TEXT("HUD forwards ability system"), BarWidget->GetHealthPercent(), 0.5f);
	HUDWidget->SetPlayerAbilitySystem(nullptr);
	TestEqual(TEXT("HUD forwards unbinding"), BarWidget->GetHealthPercent(), 0.f);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRHealthBarEnemyVisibilityTest, "ProjectR.UI.HealthBar.EnemyVisibility", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRHealthBarEnemyVisibilityTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Fallback"), TEXT("Ability"), TEXT("NoData"), TEXT("LethalFirstHit"), TEXT("Dodge")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRHealthBarEnemyVisibilityTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHealthBarTests;
	FProjectRTestWorld TestWorld;
	AProjectRTestEnemy* Enemy = CreateDeferredEnemy(TestWorld, Parameters);
	if (!TestNotNull(TEXT("Native enemy"), Enemy)) { return false; }
	UWidgetComponent* BarComponent = Enemy->GetHealthBarComponent();
	UProjectRTestHealthBarWidget* BarWidget = NewObject<UProjectRTestHealthBarWidget>(Enemy);
	BarComponent->SetWidget(BarWidget);
	Enemy->FinishSpawning(FTransform::Identity);
	TestFalse(TEXT("Bar starts hidden"), BarComponent->IsVisible());
	TestEqual(TEXT("Screen space"), BarComponent->GetWidgetSpace(), EWidgetSpace::Screen);
	TestEqual(TEXT("No collision"), BarComponent->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
	TestFalse(TEXT("No overlaps"), BarComponent->GetGenerateOverlapEvents());
	TestEqual(TEXT("Default height"), BarComponent->GetRelativeLocation().Z, 120.0);
	TestEqual(TEXT("Default draw size"), BarComponent->GetDrawSize(), FVector2D(120.f, 12.f));
	AAIController* EnemyController = TestWorld.Get().SpawnActor<AAIController>();
	EnemyController->Possess(Enemy);
	if (!Enemy->HasActorBegunPlay()) { Enemy->DispatchBeginPlay(); }
	UAbilitySystemComponent* AbilitySystem = Enemy->GetAbilitySystemComponent();
	TestEqual(TEXT("BeginPlay binds the enemy widget"), BarWidget->GetHealthPercent(), 1.f);
	TestFalse(TEXT("Binding does not show the bar"), BarComponent->IsVisible());
	if (Parameters == TEXT("Dodge"))
	{
		AbilitySystem->AddLooseGameplayTag(ProjectRGameplayTags::State_Dodge);
		ApplyDamage(*AbilitySystem, 10.f);
		TestFalse(TEXT("Dodged damage never shows the bar"), BarComponent->IsVisible());
		TestEqual(TEXT("Dodge keeps health"), BarWidget->GetHealthPercent(), 1.f);
		AbilitySystem->RemoveLooseGameplayTag(ProjectRGameplayTags::State_Dodge);
	}
	if (Parameters != TEXT("LethalFirstHit"))
	{
		ApplyDamage(*AbilitySystem, 10.f);
		TestTrue(TEXT("Non-lethal damage shows bar on either reaction path"), BarComponent->IsVisible());
		TestEqual(TEXT("Enemy widget follows damage"), BarWidget->GetHealthPercent(), 0.9f);
		ApplyDamage(*AbilitySystem, 10.f);
		TestTrue(TEXT("Further non-lethal damage keeps bar visible"), BarComponent->IsVisible());
	}
	ApplyDamage(*AbilitySystem, 100.f);
	TestTrue(TEXT("Enemy died"), Enemy->IsDead());
	TestFalse(TEXT("Death hides bar, including a lethal first hit"), BarComponent->IsVisible());
	TestEqual(TEXT("Death empties bound widget"), BarWidget->GetHealthPercent(), 0.f);
	ApplyDamage(*AbilitySystem, 10.f);
	TestFalse(TEXT("Further hits cannot show a dead enemy bar"), BarComponent->IsVisible());
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRHealthBarWeakenTest, "ProjectR.UI.HealthBar.Weaken", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRHealthBarWeakenTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Countdown"), TEXT("Death"), TEXT("NoWidget")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRHealthBarWeakenTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHealthBarTests;
	FProjectRTestWorld TestWorld;
	AProjectRTestEnemy* Enemy = CreateDeferredEnemy(TestWorld, Parameters);
	if (!TestNotNull(TEXT("Native enemy"), Enemy)) { return false; }
	UWidgetComponent* BarComponent = Enemy->GetHealthBarComponent();
	auto* Bar = NewObject<UProjectRTestHealthBarWidget>(Enemy);
	auto* Icon = Bar->AddWeakenIcon();
	if (Parameters != TEXT("NoWidget")) { BarComponent->SetWidget(Bar); }
	Enemy->FinishSpawning(FTransform::Identity);
	TestWorld.Get().SpawnActor<AAIController>()->Possess(Enemy);
	if (!Enemy->HasActorBegunPlay()) { Enemy->DispatchBeginPlay(); }
	UAbilitySystemComponent* AbilitySystem = Enemy->GetAbilitySystemComponent();
	TestFalse(TEXT("Undamaged bar starts hidden"), BarComponent->IsVisible());
	if (Parameters == TEXT("NoWidget"))
	{
		ApplyWeaken(*AbilitySystem);
		TestTrue(TEXT("Weaken shows the component without a widget"), BarComponent->IsVisible());
		return true;
	}

	TestEqual(TEXT("Inactive icon starts collapsed"), Icon->GetVisibility(), ESlateVisibility::Collapsed);
	ApplyWeaken(*AbilitySystem);
	TestTrue(TEXT("Weaken shows the bar"), BarComponent->IsVisible());
	TestEqual(TEXT("Enemy still has full health"), Bar->GetHealthPercent(), 1.f);
	Bar->TickBar();
	TestEqual(TEXT("Active icon is visible"), Icon->GetVisibility(), ESlateVisibility::HitTestInvisible);
	TestEqual(TEXT("Initial seconds"), Icon->GetDisplayedText(), FString(TEXT("3")));
	if (Parameters == TEXT("Death"))
	{
		ApplyDamage(*AbilitySystem, 100.f);
		TestTrue(TEXT("Weakened enemy died"), Enemy->IsDead());
		TestFalse(TEXT("Death removes Weaken"), AbilitySystem->HasMatchingGameplayTag(ProjectRGameplayTags::Status_Weaken));
		TestFalse(TEXT("Death hides bar"), BarComponent->IsVisible());
		Bar->TickBar();
		TestEqual(TEXT("Death collapses icon"), Icon->GetVisibility(), ESlateVisibility::Collapsed);
		ApplyWeaken(*AbilitySystem);
		TestFalse(TEXT("Dead enemy rejects Weaken"), AbilitySystem->HasMatchingGameplayTag(ProjectRGameplayTags::Status_Weaken));
		TestFalse(TEXT("Reapplication cannot show a dead enemy bar"), BarComponent->IsVisible());
		return true;
	}

	TestWorld.Advance(1.25f);
	Bar->TickBar();
	TestEqual(TEXT("Seconds count down"), Icon->GetDisplayedText(), FString(TEXT("2")));
	ApplyWeaken(*AbilitySystem);
	Bar->TickBar();
	TestEqual(TEXT("Refresh restarts countdown"), Icon->GetDisplayedText(), FString(TEXT("3")));
	TestWorld.Advance(2.25f);
	Bar->TickBar();
	TestEqual(TEXT("Refreshed effect outlasts original expiry"), Icon->GetDisplayedText(), FString(TEXT("1")));
	TestWorld.Advance(1.f);
	Bar->TickBar();
	TestFalse(TEXT("Weaken expires"), AbilitySystem->HasMatchingGameplayTag(ProjectRGameplayTags::Status_Weaken));
	TestEqual(TEXT("Expiry collapses icon"), Icon->GetVisibility(), ESlateVisibility::Collapsed);
	TestTrue(TEXT("Expiry leaves bar visible"), BarComponent->IsVisible());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRHealthBarWeakenRebindingTest, "ProjectR.UI.HealthBar.WeakenRebinding", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRHealthBarWeakenRebindingTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRHealthBarTests;
	FProjectRTestWorld TestWorld;
	UAbilitySystemComponent* First = CreateAbilitySystem(TestWorld.Get());
	UAbilitySystemComponent* Second = CreateAbilitySystem(TestWorld.Get());
	InitializeHealth(*First);
	ApplyWeaken(*First);
	auto* Bar = NewObject<UProjectRTestHealthBarWidget>(&TestWorld.Get());
	Bar->SetAbilitySystem(First);
	Bar->TickBar();
	TestEqual(TEXT("Bar works without an icon"), Bar->GetHealthPercent(), 1.f);
	Bar->SetAbilitySystem(nullptr);
	auto* Icon = Bar->AddWeakenIcon();
	Bar->SetAbilitySystem(First);
	TestEqual(TEXT("Binding reads active effect"), Icon->GetDisplayedText(), FString(TEXT("3")));
	Bar->SetAbilitySystem(Second);
	TestEqual(TEXT("Rebinding collapses icon"), Icon->GetVisibility(), ESlateVisibility::Collapsed);
	TestTrue(TEXT("Rebinding clears seconds"), Icon->GetDisplayedText().IsEmpty());
	Bar->SetAbilitySystem(First);
	TestEqual(TEXT("Original effect still active"), Icon->GetDisplayedText(), FString(TEXT("3")));
	Bar->SetAbilitySystem(nullptr);
	TestEqual(TEXT("Null collapses icon"), Icon->GetVisibility(), ESlateVisibility::Collapsed);
	TestTrue(TEXT("Null clears seconds"), Icon->GetDisplayedText().IsEmpty());
	return true;
}
#endif
