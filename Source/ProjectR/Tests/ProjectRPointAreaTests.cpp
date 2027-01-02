#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "Combat/ProjectRDamageArea.h"
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestCharacter.h"
#include "Tests/Support/ProjectRTestSkills.h"

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRPointAreaTest, "ProjectR.Combat.PointArea", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRPointAreaTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("InstantOverlap"), TEXT("FinisherOnly"), TEXT("Repeated"), TEXT("Finisher"), TEXT("LongFrame"),
		TEXT("DestroyedSource"), TEXT("AfterEndAndDeath"), TEXT("Confirm"), TEXT("HitWindow"), TEXT("Canceled"), TEXT("SizeScale")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRPointAreaTest::RunTest(const FString& Parameters)
{
	FProjectRPointAreaFixture F;
	const FVector Center = F.Target->GetActorLocation();
	if (Parameters == TEXT("Confirm") || Parameters == TEXT("HitWindow") || Parameters == TEXT("Canceled")
		|| Parameters == TEXT("SizeScale") || Parameters == TEXT("AfterEndAndDeath"))
	{
		const bool bConfirm = Parameters == TEXT("Confirm");
		const bool bDelayed = Parameters == TEXT("AfterEndAndDeath");
		const bool bScaled = Parameters == TEXT("SizeScale");
		if (bScaled) { F.Target->SetActorLocation(Center + FVector(0.f, 350.f, 0.f)); }
		if (!TestTrue(TEXT("Confirmed"), F.CastAt(Center * 3.0, bConfirm, false, bDelayed ? 0.5f : 0.f, bScaled ? 2.f : 1.f))) { return false; }
		const FProjectRAimShape Aim = F.Skill->Aim();
		TestTrue(TEXT("Circle"), Aim.Shape == EProjectRAimShape::Circle);
		TestEqual(TEXT("Unscaled range"), Aim.Range, 400.f);
		TestEqual(TEXT("Aim radius"), Aim.Radius, bScaled ? 400.f : 200.f);
		TestEqual(TEXT("Confirmation timing"), F.Health(), bConfirm ? 80.f : 100.f);
		F.Source->SetActorLocation(FVector(0.f, -600.f, 0.f));
		if (Parameters == TEXT("Canceled"))
		{
			F.ASC->CancelAllAbilities();
			F.Skill->OpenWindow();
			TestEqual(TEXT("Late window ignored"), F.Health(), 100.f);
			TestFalse(TEXT("No area"), !!TActorIterator<AProjectRDamageArea>(&F.World));
			return true;
		}
		F.Skill->OpenWindow();
		F.Skill->OpenWindow();
		if (bDelayed)
		{
			TestEqual(TEXT("No early hit"), F.Health(), 100.f);
			F.ASC->CancelAllAbilities();
			TestFalse(TEXT("Cast ended"), F.Skill->IsActive());
			const auto Lethal = F.Payload(100.f);
			F.ASC->ApplyGameplayEffectSpecToSelf(*Lethal.DamageSpec.Data.Get());
			TestTrue(TEXT("Source died"), F.ASC->HasMatchingGameplayTag(ProjectRGameplayTags::State_Dead));
			TActorIterator<AProjectRDamageArea> It(&F.World);
			if (!TestTrue(TEXT("Area survives"), !!It)) { return false; }
			TestTrue(TEXT("Point fixed on the ground at clamped range"), It->GetActorLocation().Equals(Center - FVector::UpVector * F.Source->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
			It->Tick(0.5f);
		}
		TestEqual(TEXT("One hit at the confirmed point"), F.Health(), 80.f);
		TestFalse(TEXT("No remaining areas"), !!TActorIterator<AProjectRDamageArea>(&F.World));
		return true;
	}

	FProjectRDamageAreaParams Params;
	Params.Payload = F.Payload(5.f);
	Params.Radius = 100.f;
	if (Parameters == TEXT("InstantOverlap"))
	{
		AProjectRDamageArea::Spawn(F.World, AProjectRDamageArea::StaticClass(), Center + FVector(110.f, 0.f, 0.f), Params);
		TestEqual(TEXT("Partial capsule overlap on spawn"), F.Health(), 95.f);
		TestFalse(TEXT("Instant area completed"), !!TActorIterator<AProjectRDamageArea>(&F.World));
		return true;
	}

	if (Parameters == TEXT("FinisherOnly"))
	{
		Params.HitCount = 0;
		Params.bFinisher = true;
		Params.FinisherPayload = F.Payload(17.f);
		Params.FinisherDelay = 0.25f;
		auto* Finisher = AProjectRDamageArea::Spawn(F.World, AProjectRDamageArea::StaticClass(), Center, Params);
		if (!TestNotNull(TEXT("Pending finisher"), Finisher)) { return false; }
		TestEqual(TEXT("No regular hit"), F.Health(), 100.f);
		Finisher->Tick(0.25f);
		TestEqual(TEXT("Finisher only"), F.Health(), 83.f);
		TestFalse(TEXT("Completed"), IsValid(Finisher));
		return true;
	}
	Params.FirstDelay = 0.25f;
	Params.Interval = 0.25f;
	Params.HitCount = 3;
	Params.bFinisher = Parameters == TEXT("Finisher") || Parameters == TEXT("LongFrame");
	Params.FinisherPayload = F.Payload(17.f);
	Params.FinisherDelay = 0.5f;
	auto* Area = AProjectRDamageArea::Spawn(F.World, AProjectRDamageArea::StaticClass(), Center, Params);
	if (!TestNotNull(TEXT("Delayed area"), Area)) { return false; }
	TestTrue(TEXT("Owner and instigator"), Area->GetOwner() == F.Source && Area->GetInstigator() == F.Source);
	TestEqual(TEXT("Delayed first hit"), F.Health(), 100.f);
	if (Parameters == TEXT("DestroyedSource"))
	{
		F.Source->Destroy();
		Area->Tick(2.f);
		TestEqual(TEXT("No hits without avatar"), F.Health(), 100.f);
	}
	else if (Parameters == TEXT("LongFrame"))
	{
		TArray<float> Order;
		auto& Applied = F.Target->GetAbilitySystemComponent()->OnGameplayEffectAppliedDelegateToSelf;
		const auto Handle = Applied.AddLambda([&Order](UAbilitySystemComponent*, const FGameplayEffectSpec& Spec, FActiveGameplayEffectHandle)
		{
			Order.Add(Spec.GetSetByCallerMagnitude(ProjectRGameplayTags::SetByCaller_Damage));
		});
		Area->Tick(2.f);
		Applied.Remove(Handle);
		TestTrue(TEXT("All regular hits before finisher"), Order == TArray<float>{5.f, 5.f, 5.f, 17.f});
		TestEqual(TEXT("All damage"), F.Health(), 68.f);
	}
	else
	{
		Area->Tick(0.25f);
		TestEqual(TEXT("First hit"), F.Health(), 95.f);
		if (!Params.bFinisher) { F.Target->SetActorLocation(Center * 2.0); }
		Area->Tick(0.25f);
		TestEqual(TEXT("New overlap each hit"), F.Health(), Params.bFinisher ? 90.f : 95.f);
		F.Target->SetActorLocation(Center);
		Area->Tick(0.25f);
		TestEqual(TEXT("Last regular hit"), F.Health(), Params.bFinisher ? 85.f : 90.f);
		if (Params.bFinisher)
		{
			Area->Tick(0.25f);
			TestEqual(TEXT("Finisher still pending"), F.Health(), 85.f);
			Area->Tick(0.25f);
			TestEqual(TEXT("Distinct finisher damage"), F.Health(), 68.f);
		}
	}
	TestFalse(TEXT("Area removed"), IsValid(Area));
	return true;
}
#endif
