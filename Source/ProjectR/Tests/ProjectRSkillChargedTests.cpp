#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "AbilitySystem/Abilities/ProjectRAbility_Dodge.h"
#include "AbilitySystem/Abilities/ProjectRAbility_HitReact.h"
#include "AbilitySystem/ProjectRAbilitySet.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "Combat/ProjectRCrystal.h"
#include "Combat/ProjectRDamageArea.h"
#include "Combat/ProjectRHitFeedbackComponent.h"
#include "Components/ProgressBar.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestCharacter.h"
#include "Tests/Support/ProjectRTestSkills.h"

namespace ProjectRSkillChargedTests
{
using namespace ProjectRGameplayTags;

struct FFixture : FProjectRPointAreaFixture
{
	const FVector Center = Target->GetActorLocation();

	FFixture()
	{
		Source->GetCharacterMovement()->GravityScale = 0.f;
		Target->GetCharacterMovement()->GravityScale = 0.f;
	}

	~FFixture() { ASC->CancelAllAbilities(); }

	template<typename T>
	T* Grant()
	{
		const auto Handle = ASC->GiveAbility(FGameplayAbilitySpec(T::StaticClass(), 1));
		return CastChecked<T>(ASC->FindAbilitySpecFromHandle(Handle)->GetPrimaryInstance());
	}

	bool Activate(TSubclassOf<UGameplayAbility> Ability)
	{
		return ASC->TryActivateAbility(ASC->FindAbilitySpecFromClass(Ability)->Handle);
	}

	void Send(FGameplayTag Tag, FVector Point)
	{
		FGameplayEventData Event;
		Event.EventTag = Tag;
		auto* Data = new FGameplayAbilityTargetData_LocationInfo();
		Data->TargetLocation.LocationType = EGameplayAbilityTargetingLocationType::LiteralTransform;
		Data->TargetLocation.LiteralTransform.SetLocation(Point);
		Event.TargetData.Add(Data);
		ASC->HandleGameplayEvent(Tag, &Event);
	}

	void Hold(float Seconds)
	{
		// Power-of-two subdivision preserves the exact float threshold.
		if (Seconds > 0.f) { TestWorld.Advance(Seconds, Seconds / 16.f); }
	}

	void KillSource()
	{
		const auto Lethal = Payload(100.f);
		ASC->ApplyGameplayEffectSpecToSelf(*Lethal.DamageSpec.Data.Get());
	}
};
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRSkillChargedTest, "ProjectR.Combat.SkillCharged",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRSkillChargedTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {
		TEXT("Q.BeforeSecond"), TEXT("Q.Second"), TEXT("Q.BeforeThird"), TEXT("Q.Third"), TEXT("Q.Scaled"),
		TEXT("Q.Crystal"), TEXT("Q.Dodge"), TEXT("Q.HitStun"), TEXT("Q.Replace"), TEXT("Q.Auto"), TEXT("Q.Fallback"),
		TEXT("Q.Aim"), TEXT("Q.Hitch"), TEXT("Q.Gauge"), TEXT("Empty"),
		TEXT("R.BeforeSecond"), TEXT("R.Second"), TEXT("R.BeforeThird"), TEXT("R.Third"),
		TEXT("R.Cancel"), TEXT("R.Death"), TEXT("R.Failed"), TEXT("R.AfterDodge"), TEXT("R.AfterDeath"),
		TEXT("R.Crystal"), TEXT("R.Armor")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRSkillChargedTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRSkillChargedTests;
	FFixture F;
	if (Parameters == TEXT("Empty"))
	{
		TestTrue(TEXT("W commits immediately"), F.CastAt(F.Center, true));
		TestFalse(TEXT("No charging"), F.Skill->IsCharging());
		F.Send(Event_Input_AttackReleased, F.Center);
		TestEqual(TEXT("Only one normal hit"), F.Health(), 80.f);
		return true;
	}

	const bool bUltimate = Parameters.StartsWith(TEXT("R."));
	const float Threshold = bUltimate ? 0.6f : 0.4f;
	const float HoldTime = Parameters.EndsWith(TEXT("BeforeSecond")) ? Threshold - 0.001f
		: Parameters.EndsWith(TEXT("BeforeThird")) ? Threshold * 2.f - 0.001f
		: Parameters.EndsWith(TEXT(".Second")) ? Threshold
		: Parameters.EndsWith(TEXT(".Third")) ? Threshold * 2.f : 0.f;
	const int32 Stage = Parameters.EndsWith(TEXT(".Third")) ? 2
		: Parameters.EndsWith(TEXT(".Second")) || Parameters.EndsWith(TEXT("BeforeThird")) ? 1 : 0;
	const bool bCrystal = Parameters.EndsWith(TEXT(".Crystal"));
	if (bCrystal)
	{
		TestNotNull(TEXT("Crystal placed"), AProjectRCrystal::Place(F.World, AProjectRCrystal::StaticClass(), F.Center, F.Payload(3.f)));
	}
	if (bUltimate)
	{
		auto* R = F.Grant<UProjectRAbility_PointArea_Test>();
		R->ConfigureUltimate();
		if (!TestTrue(TEXT("Aim R"), F.Activate(R->GetClass()))) { return false; }
		const bool bFailed = Parameters == TEXT("R.Failed");
		if (bFailed)
		{
			F.ASC->AddLooseGameplayTag(Cooldown_Skill_R);
			AddExpectedMessagePlain(TEXT("Commit failed"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
		}
		F.Send(Event_Input_Confirm, F.Center);
		if (bFailed || Parameters == TEXT("R.Cancel") || Parameters == TEXT("R.Death"))
		{
			if (Parameters == TEXT("R.Cancel")) { F.Send(Event_Input_Cancel, F.Center); }
			if (Parameters == TEXT("R.Death")) { F.KillSource(); }
			TestFalse(TEXT("Ended before release"), R->IsActive());
			TestFalse(TEXT("No charge"), R->IsCharging());
			TestFalse(TEXT("No armor"), F.ASC->HasMatchingGameplayTag(Status_SuperArmor));
			TestEqual(TEXT("Only death retains its own move block"), F.ASC->GetTagCount(Block_Move),
				Parameters == TEXT("R.Death") ? 1 : 0);
			TestEqual(TEXT("Commit result"), R->WasCommittedThisActivation(), !bFailed);
			TestTrue(TEXT("Cooldown kept"), F.ASC->HasMatchingGameplayTag(Cooldown_Skill_R));
			F.Send(Event_Input_AttackReleased, F.Center);
			TestFalse(TEXT("No area"), !!TActorIterator<AProjectRDamageArea>(&F.World));
			return true;
		}

		TestTrue(TEXT("Early cooldown"), F.ASC->HasMatchingGameplayTag(Cooldown_Skill_R));
		TestTrue(TEXT("Armored while charging"), F.ASC->HasMatchingGameplayTag(Status_SuperArmor));
		F.Grant<UProjectRAbility_HitReact>();
		TestFalse(TEXT("Hit react blocked"), F.Activate(UProjectRAbility_HitReact::StaticClass()));
		R->ChangeDamage(1.f);
		F.Hold(HoldTime);
		int32 ArmorChanges = 0;
		auto& ArmorEvent = F.ASC->RegisterGameplayTagEvent(Status_SuperArmor, EGameplayTagEventType::NewOrRemoved);
		const auto ArmorHandle = ArmorEvent.AddLambda([&ArmorChanges](FGameplayTag, int32) { ++ArmorChanges; });
		F.Send(Event_Input_AttackReleased, F.Center);
		F.ASC->RegisterGameplayTagEvent(Status_SuperArmor, EGameplayTagEventType::NewOrRemoved).Remove(ArmorHandle);
		TestEqual(TEXT("No armor gap on release"), ArmorChanges, 0);
		TestEqual(TEXT("R stage"), R->GetChargeStage(), Stage);
		TestEqual(TEXT("Single cooldown"), F.ASC->GetTagCount(Cooldown_Skill_R), 1);
		TestTrue(TEXT("Armored cast"), F.ASC->HasMatchingGameplayTag(Status_SuperArmor));
		TestFalse(TEXT("Hit react still blocked"), F.Activate(UProjectRAbility_HitReact::StaticClass()));
		if (Parameters == TEXT("R.Armor"))
		{
			F.Hold(0.75f);
			TestFalse(TEXT("Normal cast ended"), R->IsActive());
			TestFalse(TEXT("Armor expired"), F.ASC->HasMatchingGameplayTag(Status_SuperArmor));
			return true;
		}
		if (Parameters == TEXT("R.AfterDodge"))
		{
			F.Grant<UProjectRAbility_Dodge>();
			TestTrue(TEXT("Dodge"), F.Activate(UProjectRAbility_Dodge::StaticClass()));
		}
		else if (Parameters == TEXT("R.AfterDeath"))
		{
			F.KillSource();
			TestTrue(TEXT("Dead caster"), F.ASC->HasMatchingGameplayTag(State_Dead));
		}
		else { F.ASC->CancelAllAbilities(); }
		TestFalse(TEXT("Cast ended"), R->IsActive());
		TestFalse(TEXT("Armor cleared"), F.ASC->HasMatchingGameplayTag(Status_SuperArmor));
		TActorIterator<AProjectRDamageArea> Area(&F.World);
		if (!TestTrue(TEXT("Persistent area"), !!Area)) { return false; }
		auto* TargetASC = CastChecked<UProjectRAbilitySystemComponent>(F.Target->GetAbilitySystemComponent());
		auto* Set = NewObject<UProjectRAbilitySet>(F.Target);
		Set->Abilities = {{UProjectRAbility_HitReact::StaticClass(), Event_Hit_React}};
		Set->GiveToAbilitySystem(*TargetASC);
		const float Extra = bCrystal ? 3.f : 0.f;
		// Subtract an exact binary fraction so the two ticks sum to the configured float delay.
		constexpr float LastStep = 1.f / 256.f;
		for (int32 Hit = 0; Hit < Stage + 2; ++Hit)
		{
			if (!TestTrue(TEXT("Pending regular hit"), !!Area && IsValid(*Area))) { return false; }
			Area->Tick((Hit == 0 ? 0.4f : 0.2f) - LastStep);
			TestEqual(TEXT("No early hit"), F.Health(), 100.f - 12.f * Hit - (Hit ? Extra : 0.f));
			Area->Tick(LastStep);
			TestTrue(TEXT("Regular hit stuns"), TargetASC->HasMatchingGameplayTag(Status_HitStun));
			TargetASC->CancelAllAbilities();
			TestFalse(TEXT("No regular hit stop"), F.Target->GetHitFeedbackComponent()->IsHitStopped());
			TestEqual(TEXT("Snapshot hit and one resonance"), F.Health(), 100.f - 12.f * (Hit + 1) - Extra);
		}
		if (!TestTrue(TEXT("Pending finisher"), !!Area && IsValid(*Area))) { return false; }
		Area->Tick(0.3f - LastStep);
		TestEqual(TEXT("No early finisher"), F.Health(), 100.f - 12.f * (Stage + 2) - Extra);
		Area->Tick(LastStep);
		TestTrue(TEXT("Finisher stuns"), TargetASC->HasMatchingGameplayTag(Status_HitStun));
		TargetASC->CancelAllAbilities();
		TestTrue(TEXT("Finisher hit stop"), F.Target->GetHitFeedbackComponent()->IsHitStopped());
		const float Totals[] = {48.f, 69.f, 90.f};
		TestEqual(TEXT("Total damage"), 100.f - F.Health(), Totals[Stage] + Extra);
		TestFalse(TEXT("Finished"), !!TActorIterator<AProjectRDamageArea>(&F.World));
		return true;
	}

	UProjectRAimIndicatorComponent* Aim = nullptr;
	if (Parameters == TEXT("Q.Aim") || Parameters == TEXT("Q.Auto") || Parameters == TEXT("Q.Fallback"))
	{
		Aim = NewObject<UProjectRAimIndicatorComponent>(F.Source);
		Aim->RegisterComponent();
		AddExpectedMessagePlain(TEXT("Missing AimMaterial"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	}
	auto* Q = F.Grant<UProjectRTestChargedProjectile>();
	const float Scale = Parameters == TEXT("Q.Scaled") ? 2.f : 1.f;
	Q->Configure(Scale);
	if (!TestTrue(TEXT("Aim Q"), F.Activate(Q->GetClass()))) { return false; }
	TestTrue(TEXT("Line aim"), Q->Aim().Shape == EProjectRAimShape::Line);
	TestEqual(TEXT("Half width"), Q->Aim().HalfWidth, 20.f);
	TestEqual(TEXT("Range"), Q->Aim().Range, 800.f);
	auto* Gauge = NewObject<UProjectRTestChargeGauge>(&F.World);
	auto* Bar = Gauge->CreateBar();
	Gauge->SetAbilitySystem(F.ASC);
	TestTrue(TEXT("Hidden while aiming"), Gauge->GetVisibility() == ESlateVisibility::Collapsed);
	F.Send(Event_Input_Confirm, F.Center);
	TestTrue(TEXT("Charging"), Q->IsCharging());
	TestTrue(TEXT("Still aiming"), F.ASC->HasMatchingGameplayTag(State_Aiming));
	TestTrue(TEXT("Blocked movement"), F.ASC->HasMatchingGameplayTag(Block_Move));
	TestFalse(TEXT("Free until release"), F.ASC->HasMatchingGameplayTag(Cooldown_Skill_Q));
	TestEqual(TEXT("Stage count"), Q->GetStageCount(), 3);

	if (Parameters == TEXT("Q.Dodge") || Parameters == TEXT("Q.Replace") || Parameters == TEXT("Q.HitStun"))
	{
		if (Parameters == TEXT("Q.Dodge")) { F.Grant<UProjectRAbility_Dodge>(); F.Activate(UProjectRAbility_Dodge::StaticClass()); }
		else if (Parameters == TEXT("Q.Replace")) { F.Grant<UProjectRAbility_Skill_TestB>(); F.Activate(UProjectRAbility_Skill_TestB::StaticClass()); }
		else { F.Grant<UProjectRAbility_HitReact>(); F.Activate(UProjectRAbility_HitReact::StaticClass()); }
		F.Send(Event_Input_AttackReleased, F.Center);
		F.Hold(2.25f);
		TestFalse(TEXT("Charge canceled"), Q->IsActive());
		TestFalse(TEXT("No cooldown"), F.ASC->HasMatchingGameplayTag(Cooldown_Skill_Q));
		TestFalse(TEXT("Never committed"), Q->WasCommittedThisActivation());
		return true;
	}

	if (Aim)
	{
		const FVector Cursor(0.f, 400.f, 0.f);
		Aim->SetAimLocation(Cursor);
		F.Hold(0.25f);
		TestTrue(TEXT("Turns to live cursor"), F.Source->GetActorForwardVector().Equals(FVector::RightVector, 0.001));
		if (Parameters != TEXT("Q.Aim"))
		{
			const bool bFallback = Parameters == TEXT("Q.Fallback");
			if (bFallback) { Aim->EndAim(Q); }
			else { Aim->SetAimLocation(-Cursor); }
			const FVector Expected = bFallback ? Cursor : -Cursor;
			F.Hold(1.625f);
			TestTrue(TEXT("Holding before timeout"), Q->IsCharging());
			F.Hold(0.125f);
			TestTrue(TEXT("Fired at two seconds"), Q->WasCommittedThisActivation());
			TestEqual(TEXT("Auto uses latest available aim"), Q->Point().Get(FVector::ZeroVector), Expected);
			TestEqual(TEXT("Fully charged"), Q->GetChargeStage(), 2);
			F.Send(Event_Input_AttackReleased, F.Center);
			TestEqual(TEXT("Late release ignored"), Q->Point().Get(FVector::ZeroVector), Expected);
			return true;
		}
	}
	if (Parameters == TEXT("Q.Hitch"))
	{
		// Release can arrive after world time advances but before the charge timer runs.
		F.World.TimeSeconds += 0.875;
		F.Send(Event_Input_AttackReleased, F.Center);
		TestEqual(TEXT("Both thresholds crossed"), Q->GetChargeStage(), 2);
		return true;
	}
	if (Parameters == TEXT("Q.Gauge"))
	{
		F.Hold(0.4f);
		Gauge->Refresh();
		TestTrue(TEXT("Visible without mouse input"), Gauge->GetVisibility() == ESlateVisibility::HitTestInvisible);
		TestEqual(TEXT("Half charge"), Bar->GetPercent(), 0.5f);
		F.Send(Event_Input_Confirm, F.Center);
		F.Hold(0.5f);
		Gauge->Refresh();
		TestEqual(TEXT("Repeat confirm did not restart charge"), Bar->GetPercent(), 1.f);
		F.Send(Event_Input_AttackReleased, F.Center);
		Gauge->Refresh();
		TestTrue(TEXT("Hidden after release"), Gauge->GetVisibility() == ESlateVisibility::Collapsed);
		return true;
	}
	F.Hold(HoldTime);
	F.Send(Event_Input_AttackReleased, F.Center);
	F.Send(Event_Input_AttackReleased, -F.Center);
	TestTrue(TEXT("Release cooldown"), F.ASC->HasMatchingGameplayTag(Cooldown_Skill_Q));
	TestEqual(TEXT("Locked release point"), Q->Point().Get(FVector::ZeroVector), F.Center);
	TestEqual(TEXT("Q stage"), Q->GetChargeStage(), Stage);
	TestFalse(TEXT("Waits for hit window"), !!TActorIterator<AProjectRTestChargedShot>(&F.World));
	Q->OpenWindow();
	Q->OpenWindow();
	TActorIterator<AProjectRTestChargedShot> Shot(&F.World);
	if (!TestTrue(TEXT("Launched"), !!Shot)) { return false; }
	const float Radii[] = {150.f, 200.f, 250.f};
	const float Damage[] = {12.f, 20.f, 32.f};
	TestEqual(TEXT("Scaled explosion"), Shot->GetShot().ExplosionRadius, Radii[Stage] * Scale);
	TestEqual(TEXT("Travel range"), Shot->GetShot().MaxRange, 800.f);
	TestEqual(TEXT("Projectile speed"), Shot->GetShot().Speed, 1600.f);
	TestEqual(TEXT("Projectile radius"), Shot->GetShot().Radius, 20.f);
	Shot->Tick(1.f);
	TestEqual(TEXT("Impact damage"), 100.f - F.Health(), Damage[Stage] + (bCrystal ? 3.f : 0.f));
	TestFalse(TEXT("No second projectile"), !!TActorIterator<AProjectRTestChargedShot>(&F.World));
	return true;
}
#endif
