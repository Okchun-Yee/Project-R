#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AIController.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "AbilitySystem/ProjectRSkillModifierComponent.h"
#include "Combat/ProjectRDamagePayload.h"
#include "Combat/ProjectRHitFeedbackComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestCharacter.h"
#include "Tests/Support/ProjectRTestSkills.h"
#include "Tests/Support/ProjectRTestWorld.h"

namespace ProjectRDamagePayloadTests
{
struct FFixture
{
	FProjectRTestWorld TestWorld{true};
	UWorld& World = TestWorld.Get();
	AProjectRTestCharacter& Source = *World.SpawnActor<AProjectRTestCharacter>();
	AProjectRTestCharacter& Target = *World.SpawnActor<AProjectRTestCharacter>(FVector(300.f, 0.f, 0.f), FRotator::ZeroRotator);
	UAbilitySystemComponent& ASC = *Source.GetAbilitySystemComponent();
	UProjectRSkillModifierComponent* Modifiers = NewObject<UProjectRSkillModifierComponent>(&Source);
	FGameplayAbilitySpecHandle Handle;
	UProjectRAbility_Skill_TestA* Skill = nullptr;
	UDataTable* Skills = NewObject<UDataTable>();
	UDataTable* Feedback = NewObject<UDataTable>();

	FFixture()
	{
		Source.SetTestTeamId(FGenericTeamId(0));
		Target.SetTestTeamId(FGenericTeamId(1));
		World.SpawnActor<AAIController>()->Possess(&Source);
		World.SpawnActor<AAIController>()->Possess(&Target);
		Source.AddInstanceComponent(Modifiers);
		Modifiers->RegisterComponent();
		Handle = ASC.GiveAbility(FGameplayAbilitySpec(UProjectRAbility_Skill_TestA::StaticClass(), 1));
		Skill = CastChecked<UProjectRAbility_Skill_TestA>(ASC.FindAbilitySpecFromHandle(Handle)->GetPrimaryInstance());
		Skills->RowStruct = FProjectRSkillRow::StaticStruct();
		Feedback->RowStruct = FProjectRHitFeedbackRow::StaticStruct();
		Skill->ConfigurePayloadTest(Skills, Feedback);
	}

	bool CastSkill(float Damage, float Extra, float Stop)
	{
		FProjectRSkillRow Row;
		Row.Damage = Damage;
		Skills->AddRow(TEXT("Test"), Row);
		FProjectRHitFeedbackRow Grade;
		Grade.HitStopTime = Stop;
		Feedback->AddRow(TEXT("Test"), Grade);
		Modifiers->RemoveAllModifiers();
		FProjectRSkillModifier Modifier;
		FProjectRSkillOnHitEffect& Effect = Modifier.OnHitEffects.AddDefaulted_GetRef();
		Effect.Effect = UProjectRGameplayEffect_Damage::StaticClass();
		Effect.Magnitude = Extra;
		Modifiers->AddModifier(Modifier);
		return ASC.TryActivateAbility(Handle) && Skill->IsActive() && Skill->WasCommittedThisActivation();
	}

	float Health() const
	{
		return Target.GetAbilitySystemComponent()->GetSetChecked<UProjectRAttributeSet>()->GetHealth();
	}
};
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRDamagePayloadTest, "ProjectR.Combat.DamagePayload", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRDamagePayloadTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	const TArray<FString> Cases = {TEXT("AfterEnd"), TEXT("Reactivation"), TEXT("DestroyedSource"), TEXT("DeadSource"), TEXT("TargetOnlyHitStop")};
	OutBeautifiedNames.Append(Cases);
	OutTestCommands.Append(Cases);
}

bool FProjectRDamagePayloadTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRGameplayTags;
	ProjectRDamagePayloadTests::FFixture F;
	if (!TestTrue(TEXT("First cast committed"), F.CastSkill(20.f, 7.f, 0.1f))) { return false; }
	const FProjectRDamagePayload Payload = F.Skill->CaptureTestPayload();
	F.ASC.CancelAllAbilities();
	if (!TestFalse(TEXT("First cast ended"), F.Skill->IsActive())) { return false; }

	const FHitResult Hit(&F.Target, F.Target.GetCapsuleComponent(), F.Target.GetActorLocation(), FVector::UpVector);
	const TArray<FHitResult> Hits = {Hit, Hit};
	TArray<FHitResult> FeedbackHits;
	if (Parameters == TEXT("DestroyedSource"))
	{
		TestTrue(TEXT("Source destroyed"), F.Source.Destroy());
		FeedbackHits.Add(Hit);
		TestTrue(TEXT("No damaged actors"), Payload.ApplyDamage(Hits, FeedbackHits).IsEmpty());
		TestTrue(TEXT("No feedback hits"), FeedbackHits.IsEmpty());
		const TArray<AActor*> Targets = {&F.Target};
		Payload.ApplyOnHitEffects(Targets);
		Payload.PlayTargetFeedback(Hits, true);
		TestEqual(TEXT("No damage or extra effect"), F.Health(), 100.f);
		TestFalse(TEXT("No feedback"), F.Target.GetHitFeedbackComponent()->IsHitStopped());
		return true;
	}
	if (Parameters == TEXT("DeadSource"))
	{
		FGameplayEffectSpecHandle Lethal = F.ASC.MakeOutgoingSpec(UProjectRGameplayEffect_Damage::StaticClass(), 1.f, F.ASC.MakeEffectContext());
		if (!TestTrue(TEXT("Lethal spec created"), Lethal.IsValid())) { return false; }
		Lethal.Data->SetSetByCallerMagnitude(SetByCaller_Damage, 100.f);
		F.ASC.ApplyGameplayEffectSpecToSelf(*Lethal.Data.Get());
		TestTrue(TEXT("Source dead but present"), IsValid(&F.Source) && F.ASC.HasMatchingGameplayTag(State_Dead));
	}
	if (Parameters == TEXT("Reactivation"))
	{
		if (!TestTrue(TEXT("Second cast committed"), F.CastSkill(35.f, 11.f, 0.f))) { return false; }
		TestTrue(TEXT("Same instance"), F.ASC.FindAbilitySpecFromHandle(F.Handle)->GetPrimaryInstance() == F.Skill);
		const FProjectRDamagePayload Next = F.Skill->CaptureTestPayload();
		if (!TestTrue(TEXT("New damage spec created"), Next.DamageSpec.IsValid())) { return false; }
		TestEqual(TEXT("New damage"), Next.DamageSpec.Data->GetSetByCallerMagnitude(SetByCaller_Damage), 35.f);
		if (!TestEqual(TEXT("New extra count"), Next.OnHitSpecs.Num(), 1)) { return false; }
		if (!TestTrue(TEXT("New extra spec created"), Next.OnHitSpecs[0].IsValid())) { return false; }
		TestEqual(TEXT("New extra"), Next.OnHitSpecs[0].Data->GetSetByCallerMagnitude(SetByCaller_Damage), 11.f);
		TestEqual(TEXT("New hit stop"), Next.Feedback.HitStopTime, 0.f);
	}

	const TArray<AActor*> Damaged = Payload.ApplyDamage(Hits, FeedbackHits);
	TestEqual(TEXT("One damaged actor"), Damaged.Num(), 1);
	TestEqual(TEXT("One feedback hit"), FeedbackHits.Num(), 1);
	TestEqual(TEXT("Original damage once"), F.Health(), 80.f);
	if (Parameters == TEXT("TargetOnlyHitStop"))
	{
		Payload.PlayTargetFeedback(FeedbackHits, false);
		TestFalse(TEXT("Suppressed hit stop leaves target moving"), F.Target.GetHitFeedbackComponent()->IsHitStopped());
		TestFalse(TEXT("Suppressed hit stop leaves attacker moving"), F.Source.GetHitFeedbackComponent()->IsHitStopped());
	}
	Payload.PlayTargetFeedback(FeedbackHits, true);
	TestTrue(TEXT("Original hit stop on target"), F.Target.GetHitFeedbackComponent()->IsHitStopped());
	TestFalse(TEXT("No late hit stop on attacker"), F.Source.GetHitFeedbackComponent()->IsHitStopped());
	Payload.ApplyOnHitEffects(Damaged);
	TestEqual(TEXT("Original extra once"), F.Health(), 73.f);
	F.ASC.CancelAllAbilities();
	return true;
}
#endif
