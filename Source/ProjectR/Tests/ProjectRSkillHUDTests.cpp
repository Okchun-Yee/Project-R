#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AbilitySystem/Effects/ProjectRGameplayEffect_BattleShout.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Cooldown.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_FightingSpirit.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestWidgets.h"
#include "Tests/Support/ProjectRTestSkills.h"
#include "Tests/Support/ProjectRTestWorld.h"

namespace ProjectRSkillHUDTests
{
using namespace ProjectRGameplayTags;
using FAttributes = UProjectRAttributeSet;

struct FFixture
{
	FProjectRTestWorld World;
	UAbilitySystemComponent* ASC;
	UProjectRTestHUDWidget* HUD;

	FFixture()
	{
		ASC = CreateAbilitySystem();
		HUD = NewObject<UProjectRTestHUDWidget>(&World.Get());
	}

	UAbilitySystemComponent* CreateAbilitySystem()
	{
		AActor* Owner = World.Get().SpawnActor<AActor>();
		auto* Result = NewObject<UAbilitySystemComponent>(Owner);
		Owner->AddInstanceComponent(Result);
		Result->RegisterComponent();
		Result->InitAbilityActorInfo(Owner, Owner);
		Result->AddAttributeSetSubobject(NewObject<FAttributes>(Owner));
		Result->SetNumericAttributeBase(FAttributes::GetMaxHealthAttribute(), 120.f);
		Result->SetNumericAttributeBase(FAttributes::GetHealthAttribute(), 120.f);
		return Result;
	}

	// Same spec setup as UProjectRGameplayAbility::ApplyCooldown.
	FActiveGameplayEffectHandle ApplyCooldown(FGameplayTag Tag, float Duration)
	{
		FGameplayEffectSpec Spec(GetDefault<UProjectRGameplayEffect_Cooldown>(), ASC->MakeEffectContext(), 1.f);
		Spec.SetSetByCallerMagnitude(SetByCaller_Cooldown, Duration);
		Spec.DynamicGrantedTags.AddTag(Tag);
		return ASC->ApplyGameplayEffectSpecToSelf(Spec);
	}

	void ApplyShout(float Duration)
	{
		FGameplayEffectSpec Spec(GetDefault<UProjectRGameplayEffect_BattleShout>(), ASC->MakeEffectContext(), 1.f);
		Spec.SetSetByCallerMagnitude(SetByCaller_Duration, Duration);
		Spec.SetSetByCallerMagnitude(SetByCaller_BaseDamageRate, 0.15f);
		Spec.SetSetByCallerMagnitude(SetByCaller_AttackSpeedRate, 0.15f);
		ASC->ApplyGameplayEffectSpecToSelf(Spec);
	}

	void Advance(float Seconds)
	{
		World.Advance(Seconds);
		HUD->TickHUD();
	}
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRSkillHUDSlotTest, "ProjectR.UI.SkillHUD.Slot", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRSkillHUDSlotTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillHUDTests;
	FFixture F;
	auto* Slot = F.HUD->AddTimedIcon(Cooldown_Skill_Q, false);
	F.HUD->SetPlayerAbilitySystem(F.ASC);
	TestEqual(TEXT("Ready slot is visible"), Slot->GetVisibility(), ESlateVisibility::HitTestInvisible);
	TestEqual(TEXT("Ready slot has no time"), Slot->GetDisplayedText(), FString());
	F.ApplyCooldown(Cooldown_Skill_Q, 2.f);
	F.HUD->TickHUD();
	TestEqual(TEXT("Full cooldown"), Slot->GetDisplayedText(), FString(TEXT("2")));
	TestEqual(TEXT("Full bar"), Slot->GetDisplayedPercent(), 1.f, 0.001f);
	F.Advance(0.5f);
	TestEqual(TEXT("Seconds round up"), Slot->GetDisplayedText(), FString(TEXT("2")));
	TestEqual(TEXT("Remaining share"), Slot->GetDisplayedPercent(), 0.75f, 0.02f);
	F.Advance(1.f);
	TestEqual(TEXT("Last second"), Slot->GetDisplayedText(), FString(TEXT("1")));
	F.Advance(0.6f);
	TestEqual(TEXT("Expired text"), Slot->GetDisplayedText(), FString());
	TestEqual(TEXT("Expired bar"), Slot->GetDisplayedPercent(), 0.f);
	TestEqual(TEXT("Slot stays visible"), Slot->GetVisibility(), ESlateVisibility::HitTestInvisible);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRSkillHUDDodgeTest, "ProjectR.UI.SkillHUD.HiddenUntilUsed", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRSkillHUDDodgeTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillHUDTests;
	FFixture F;
	auto* Dodge = F.HUD->AddTimedIcon(Cooldown_Dodge, true);
	F.HUD->SetPlayerAbilitySystem(F.ASC);
	TestEqual(TEXT("Hidden while the dodge is ready"), Dodge->GetVisibility(), ESlateVisibility::Collapsed);
	for (int32 Use = 0; Use < 2; ++Use)
	{
		F.ApplyCooldown(Cooldown_Dodge, 0.5f);
		F.HUD->TickHUD();
		TestEqual(TEXT("Shown during the cooldown"), Dodge->GetVisibility(), ESlateVisibility::HitTestInvisible);
		TestEqual(TEXT("Shows the time"), Dodge->GetDisplayedText(), FString(TEXT("1")));
		F.Advance(0.6f);
		TestEqual(TEXT("Hidden when ready again"), Dodge->GetVisibility(), ESlateVisibility::Collapsed);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRSkillHUDTagsTest, "ProjectR.UI.SkillHUD.SeparateTags", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRSkillHUDTagsTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillHUDTests;
	FFixture F;
	auto* SlotQ = F.HUD->AddTimedIcon(Cooldown_Skill_Q, false);
	auto* SlotW = F.HUD->AddTimedIcon(Cooldown_Skill_W, false);
	auto* Untagged = F.HUD->AddTimedIcon(FGameplayTag(), true);
	F.HUD->SetPlayerAbilitySystem(F.ASC);
	F.ApplyCooldown(Cooldown_Skill_W, 3.f);
	F.HUD->TickHUD();
	TestEqual(TEXT("Label Q"), SlotQ->ConstructWithLabel(INVTEXT("Q")), FString(TEXT("Q")));
	TestEqual(TEXT("Label W"), SlotW->ConstructWithLabel(INVTEXT("W")), FString(TEXT("W")));
	TestEqual(TEXT("Q unaffected"), SlotQ->GetDisplayedText(), FString());
	TestEqual(TEXT("W on cooldown"), SlotW->GetDisplayedText(), FString(TEXT("3")));
	TestEqual(TEXT("Icon without a tag stays inactive"), Untagged->GetVisibility(), ESlateVisibility::Collapsed);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRSkillHUDShoutTest, "ProjectR.UI.SkillHUD.Shout", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRSkillHUDShoutTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillHUDTests;
	FFixture F;
	auto* Shout = F.HUD->AddTimedIcon(Status_BattleShout, true);
	F.HUD->SetPlayerAbilitySystem(F.ASC);
	F.ApplyShout(3.f);
	TestTrue(TEXT("Effect grants the tag"), F.ASC->HasMatchingGameplayTag(Status_BattleShout));
	F.Advance(1.5f);
	TestEqual(TEXT("Remaining time"), Shout->GetDisplayedText(), FString(TEXT("2")));
	F.ApplyShout(3.f);
	F.HUD->TickHUD();
	TestEqual(TEXT("Second shout restarts the time"), Shout->GetDisplayedText(), FString(TEXT("3")));
	TestEqual(TEXT("Second shout refills the bar"), Shout->GetDisplayedPercent(), 1.f, 0.001f);
	F.ASC->AddLooseGameplayTag(State_Dead);
	F.HUD->TickHUD();
	TestFalse(TEXT("Death removes the tag"), F.ASC->HasMatchingGameplayTag(Status_BattleShout));
	TestEqual(TEXT("Death hides the icon"), Shout->GetVisibility(), ESlateVisibility::Collapsed);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRSkillHUDPassiveTest, "ProjectR.UI.SkillHUD.Passive", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRSkillHUDPassiveTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillHUDTests;
	FFixture F;
	auto* Passive = F.HUD->AddPassiveIcon();
	F.HUD->SetPlayerAbilitySystem(F.ASC);
	TestEqual(TEXT("No condition is always lit"), Passive->GetRenderOpacity(), 1.f);
	F.ASC->ApplyGameplayEffectToSelf(GetDefault<UProjectRGameplayEffect_FightingSpirit>(), 1.f, F.ASC->MakeEffectContext());
	const auto CheckHealth = [&](const TCHAR* What, float Health, bool bLit)
	{
		F.ASC->SetNumericAttributeBase(FAttributes::GetHealthAttribute(), Health);
		F.HUD->TickHUD();
		TestEqual(What, Passive->GetRenderOpacity(), bLit ? 1.f : 0.35f);
	};
	CheckHealth(TEXT("Full health is dim"), 120.f, false);
	CheckHealth(TEXT("Just above half is dim"), 61.f, false);
	CheckHealth(TEXT("Exactly half is lit"), 60.f, true);
	CheckHealth(TEXT("Low health is lit"), 1.f, true);
	CheckHealth(TEXT("Healing dims it again"), 100.f, false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRSkillHUDRebindTest, "ProjectR.UI.SkillHUD.Rebinding", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRSkillHUDRebindTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillHUDTests;
	FFixture F;
	auto* Slot = F.HUD->AddTimedIcon(Cooldown_Skill_Q, false);
	auto* Dodge = F.HUD->AddTimedIcon(Cooldown_Dodge, true);
	auto* Passive = F.HUD->AddPassiveIcon();
	F.HUD->SetPlayerAbilitySystem(F.ASC);
	F.ApplyCooldown(Cooldown_Skill_Q, 5.f);
	F.ApplyCooldown(Cooldown_Dodge, 5.f);
	F.HUD->TickHUD();
	TestEqual(TEXT("Bound slot"), Slot->GetDisplayedText(), FString(TEXT("5")));
	F.HUD->SetPlayerAbilitySystem(F.CreateAbilitySystem());
	TestEqual(TEXT("New owner has no cooldown"), Slot->GetDisplayedText(), FString());
	TestEqual(TEXT("New owner hides dodge"), Dodge->GetVisibility(), ESlateVisibility::Collapsed);
	F.HUD->SetPlayerAbilitySystem(F.ASC);
	TestEqual(TEXT("Rebinding reads at once"), Slot->GetDisplayedText(), FString(TEXT("5")));
	F.HUD->SetPlayerAbilitySystem(nullptr);
	F.HUD->TickHUD();
	TestEqual(TEXT("Unbound slot"), Slot->GetDisplayedText(), FString());
	TestEqual(TEXT("Unbound dodge"), Dodge->GetVisibility(), ESlateVisibility::Collapsed);
	TestEqual(TEXT("Unbound passive is dim"), Passive->GetRenderOpacity(), 0.35f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRSkillHUDReductionTest, "ProjectR.UI.SkillHUD.TimeReduced", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRSkillHUDReductionTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillHUDTests;
	FFixture F;
	auto* Icon = NewObject<UProjectRTestReductionIcon>(&F.World.Get());
	Icon->Watch(Cooldown_Skill_Q);
	Icon->SetAbilitySystem(F.ASC);
	const auto First = F.ApplyCooldown(Cooldown_Skill_Q, 5.f);
	Icon->Refresh();
	F.World.Advance(0.6f);
	Icon->Refresh();
	TestEqual(TEXT("Normal passage of game time"), Icon->Reductions, 0);
	F.ASC->ModifyActiveEffectStartTime(First, -1.f);
	Icon->Refresh();
	Icon->Refresh();
	TestEqual(TEXT("One event for one reduction"), Icon->Reductions, 1);
	F.ASC->RemoveActiveGameplayEffect(First);
	F.ApplyCooldown(Cooldown_Skill_Q, 0.5f);
	Icon->Refresh();
	F.World.Advance(0.6f);
	Icon->Refresh();
	TestEqual(TEXT("Replacement and natural expiry"), Icon->Reductions, 1);
	const auto Last = F.ApplyCooldown(Cooldown_Skill_Q, 0.5f);
	Icon->Refresh();
	F.ASC->RemoveActiveGameplayEffect(Last);
	Icon->Refresh();
	TestEqual(TEXT("Reduced to ready"), Icon->Reductions, 2);
	return true;
}
#endif
