#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Cooldown.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_SkillHitCooldownReduction.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "Combat/ProjectRCrystal.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestCharacter.h"
#include "Tests/Support/ProjectRTestProjectiles.h"
#include "Tests/Support/ProjectRTestSkills.h"

namespace ProjectRSkillHitCooldownTests
{
using namespace ProjectRGameplayTags;

struct FFixture : FProjectRPointAreaFixture
{
	void GrantPassive()
	{
		ASC->ApplyGameplayEffectToSelf(GetDefault<UProjectRGameplayEffect_SkillHitCooldownReduction>(), 1.f, ASC->MakeEffectContext());
	}

	void StartCooldown(FGameplayTag Tag, float Duration = 5.f)
	{
		FGameplayEffectSpec Spec(GetDefault<UProjectRGameplayEffect_Cooldown>(), ASC->MakeEffectContext(), 1.f);
		Spec.SetSetByCallerMagnitude(SetByCaller_Cooldown, Duration);
		Spec.DynamicGrantedTags.AddTag(Tag);
		ASC->ApplyGameplayEffectSpecToSelf(Spec);
	}

	float Remaining(FGameplayTag Tag) const
	{
		const auto Times = ASC->GetActiveEffectsTimeRemaining(FGameplayEffectQuery::MakeQuery_MatchAnyOwningTags(FGameplayTagContainer(Tag)));
		return Times.IsEmpty() ? 0.f : Times[0];
	}

	UProjectRAbility_Skill_TestA* GiveSkill(FGameplayTag Tag, FGameplayAbilitySpecHandle& Handle)
	{
		Handle = ASC->GiveAbility(FGameplayAbilitySpec(UProjectRAbility_Skill_TestA::StaticClass(), 1));
		auto* Ability = CastChecked<UProjectRAbility_Skill_TestA>(ASC->FindAbilitySpecFromHandle(Handle)->GetPrimaryInstance());
		Ability->ConfigureCooldown(Tag);
		return Ability;
	}
};
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRSkillHitCooldownTest, "ProjectR.Combat.SkillHitCooldown", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRSkillHitCooldownTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Immediate"), TEXT("MultipleTargetsAndHits"), TEXT("LateCast"), TEXT("Ready"), TEXT("ShortenedTimer"),
		TEXT("W"), TEXT("E"), TEXT("Ultimate"), TEXT("Basic"), TEXT("Resonance"), TEXT("Dodge"), TEXT("Invincible"), TEXT("Extra"),
		TEXT("Disabled"), TEXT("Dead"), TEXT("HitTime")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRSkillHitCooldownTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillHitCooldownTests;
	FFixture F;
	const FVector Center = F.Target->GetActorLocation();
	if (Parameters != TEXT("Disabled") && Parameters != TEXT("HitTime")) { F.GrantPassive(); }
	F.StartCooldown(Cooldown_Skill_E);
	if (Parameters == TEXT("Basic"))
	{
		AddExpectedMessagePlain(TEXT("missing table or incompatible row struct"), ELogVerbosity::Warning);
		const auto AttackHandle = F.ASC->GiveAbility(FGameplayAbilitySpec(UProjectRTestProjectileAttack::StaticClass(), 1));
		if (!TestTrue(TEXT("Basic attack"), F.ASC->TryActivateAbility(AttackHandle))) { return false; }
		CastChecked<UProjectRTestProjectileAttack>(F.ASC->FindAbilitySpecFromHandle(AttackHandle)->GetPrimaryInstance())->Release();
		for (TActorIterator<AProjectRProjectile> It(&F.World); It; ++It) { It->Tick(0.5f); }
		TestTrue(TEXT("Attack hit"), F.Health() < 100.f);
		TestEqual(TEXT("No basic reduction"), F.Remaining(Cooldown_Skill_E), 5.f);
		return true;
	}
	if (Parameters == TEXT("Resonance"))
	{
		// W misses so its first hit cannot mask an incorrect trigger from its crystal.
		if (!TestTrue(TEXT("Placed crystal"), F.CastAt(FVector::ZeroVector, true, true))) { return false; }
		TestEqual(TEXT("W missed"), F.Health(), 100.f);
		F.Target->SetActorLocation(FVector(150.f, 0.f, 0.f));
		AProjectRCrystal::ResonateInRadius(F.World, F.ASC, FVector::ZeroVector, 300.f);
		TestTrue(TEXT("Resonance hit"), F.Health() < 100.f);
		TestEqual(TEXT("Resonance excluded"), F.Remaining(Cooldown_Skill_E), 5.f);
		return true;
	}

	if (Parameters == TEXT("W") || Parameters == TEXT("E"))
	{
		const bool bW = Parameters == TEXT("W");
		F.StartCooldown(Cooldown_Skill_Q);
		if (bW)
		{
			if (!TestTrue(TEXT("W cast"), F.CastAt(Center, true, true))) { return false; }
			TestEqual(TEXT("W reduces E"), F.Remaining(Cooldown_Skill_E), 4.f);
		}
		else
		{
			F.ASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(Cooldown_Skill_E));
			F.StartCooldown(Cooldown_Skill_W);
			F.Target->SetActorLocation(FVector(150.f, 0.f, 0.f));
			const auto BlinkHandle = F.ASC->GiveAbility(FGameplayAbilitySpec(UProjectRTestBlink::StaticClass(), 1));
			CastChecked<UProjectRTestBlink>(F.ASC->FindAbilitySpecFromHandle(BlinkHandle)->GetPrimaryInstance())->Configure(1.f);
			if (!TestTrue(TEXT("Blink cast"), F.ASC->TryActivateAbility(BlinkHandle))) { return false; }
			TestEqual(TEXT("E reduces W"), F.Remaining(Cooldown_Skill_W), 4.f);
			TestEqual(TEXT("E unchanged"), F.Remaining(Cooldown_Skill_E), 5.f);
		}
		TestEqual(TEXT("Q shortened"), F.Remaining(Cooldown_Skill_Q), 4.f);
		return true;
	}

	const bool bUltimate = Parameters == TEXT("Ultimate");
	FGameplayAbilitySpecHandle Handle;
	auto* Ability = F.GiveSkill(bUltimate ? Cooldown_Skill_R : Cooldown_Skill_Q, Handle);
	if (!TestTrue(TEXT("Activated"), F.ASC->TryActivateAbility(Handle))) { return false; }
	const auto First = Ability->CaptureTestPayload();
	if (Parameters == TEXT("LateCast"))
	{
		F.ASC->CancelAbilityHandle(Handle);
		F.ASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(Cooldown_Skill_Q));
		if (!TestTrue(TEXT("Same instance cast again"), F.ASC->TryActivateAbility(Handle))) { return false; }
		Ability->CaptureTestPayload().ApplyToRadius(F.World, Center, 100.f, false);
		TestEqual(TEXT("New cast"), F.Remaining(Cooldown_Skill_E), 4.f);
		First.ApplyToRadius(F.World, Center, 100.f, false);
		First.ApplyToRadius(F.World, Center, 100.f, false);
		TestEqual(TEXT("Earlier cast still counts once"), F.Remaining(Cooldown_Skill_E), 3.f);
		return true;
	}
	if (Parameters == TEXT("ShortenedTimer"))
	{
		FGameplayAbilitySpecHandle WHandle;
		auto* W = F.GiveSkill(Cooldown_Skill_W, WHandle);
		F.StartCooldown(Cooldown_Skill_W, 1.5f);
		First.ApplyToRadius(F.World, Center, 100.f, false);
		const auto* Info = F.ASC->AbilityActorInfo.Get();
		TestEqual(TEXT("Shortened timer"), W->GetCooldownTimeRemaining(Info), 0.5f, 0.001f);
		TestFalse(TEXT("Still waiting"), W->CheckCooldown(WHandle, Info));
		F.TestWorld.Advance(0.6f);
		TestTrue(TEXT("Ready at shortened deadline"), W->CheckCooldown(WHandle, Info));
		return true;
	}
	if (Parameters == TEXT("Ready"))
	{
		F.ASC->CancelAbilityHandle(Handle);
		FGameplayAbilitySpecHandle WHandle;
		auto* W = F.GiveSkill(Cooldown_Skill_W, WHandle);
		F.StartCooldown(Cooldown_Skill_W, 0.5f);
		const auto* Info = F.ASC->AbilityActorInfo.Get();
		TestFalse(TEXT("Initially blocked"), W->CheckCooldown(WHandle, Info));
		First.ApplyToRadius(F.World, Center, 100.f, false);
		TestEqual(TEXT("No time remaining"), W->GetCooldownTimeRemaining(Info), 0.f);
		TestTrue(TEXT("Ready immediately"), W->CheckCooldown(WHandle, Info));
		TestTrue(TEXT("Activated W"), F.ASC->TryActivateAbility(WHandle));
		TestEqual(TEXT("No carryover"), W->GetCooldownTimeRemaining(Info), 5.f);
		return true;
	}
	if (Parameters == TEXT("Extra"))
	{
		auto Extra = First;
		Extra.OnHitSpecs.Add(F.Payload(3.f).DamageSpec);
		Extra.OnHitSpecs.Last().Data->AddDynamicAssetTag(Damage_Extra);
		TArray<AActor*> Targets = {F.Target};
		Extra.ApplyOnHitEffects(Targets);
		TestEqual(TEXT("Extra damage applied"), F.Health(), 97.f);
		TestEqual(TEXT("Extra alone excluded"), F.Remaining(Cooldown_Skill_E), 5.f);
		return true;
	}
	if (Parameters == TEXT("Dodge") || Parameters == TEXT("Invincible"))
	{
		const FGameplayTag Block = Parameters == TEXT("Dodge") ? State_Dodge : Status_Invincible;
		auto* TargetASC = F.Target->GetAbilitySystemComponent();
		TargetASC->AddLooseGameplayTag(Block);
		First.ApplyToRadius(F.World, Center, 100.f, false);
		TestEqual(TEXT("Ignored"), F.Health(), 100.f);
		TestEqual(TEXT("No reduction"), F.Remaining(Cooldown_Skill_E), 5.f);
		TargetASC->RemoveLooseGameplayTag(Block);
	}
	if (Parameters == TEXT("Dead")) { F.ASC->AddLooseGameplayTag(State_Dead); }
	if (Parameters == TEXT("HitTime")) { F.GrantPassive(); }
	if (Parameters == TEXT("Disabled"))
	{
		TestEqual(TEXT("Default off"), F.ASC->GetSetChecked<UProjectRAttributeSet>()->GetSkillHitCooldownReduction(), 0.f);
		F.ASC->SetNumericAttributeBase(UProjectRAttributeSet::GetSkillHitCooldownReductionAttribute(), -1.f);
		TestEqual(TEXT("Clamped"), F.ASC->GetSetChecked<UProjectRAttributeSet>()->GetSkillHitCooldownReduction(), 0.f);
	}
	F.StartCooldown(Cooldown_Skill_W);
	if (!bUltimate) { F.StartCooldown(Cooldown_Skill_R); }
	if (Parameters == TEXT("Immediate"))
	{
		Ability->HitNow(F.Target);
		TestEqual(TEXT("Immediate hit reduces E"), F.Remaining(Cooldown_Skill_E), 4.f);
	}
	if (Parameters == TEXT("MultipleTargetsAndHits"))
	{
		F.Spawn(Center + FVector(0.f, 130.f, 0.f), 1);
		TestEqual(TEXT("Two targets"), First.ApplyToRadius(F.World, Center, 200.f, false).Num(), 2);
		Ability->CaptureTestPayload().ApplyToRadius(F.World, Center, 100.f, false);
	}
	First.ApplyToRadius(F.World, Center, 100.f, false);
	const float Expected = bUltimate || Parameters == TEXT("Disabled") || Parameters == TEXT("Dead") ? 5.f : 4.f;
	TestEqual(TEXT("W remaining"), F.Remaining(Cooldown_Skill_W), Expected);
	TestEqual(TEXT("E remaining"), F.Remaining(Cooldown_Skill_E), Expected);
	TestEqual(TEXT("R unchanged"), F.Remaining(Cooldown_Skill_R), 5.f);
	if (!bUltimate) { TestEqual(TEXT("Own cooldown unchanged"), Ability->GetCooldownTimeRemaining(), 5.f); }
	return true;
}
#endif
