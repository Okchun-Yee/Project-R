#include "Tests/Support/ProjectRTestSkills.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "ProjectRGameplayTags.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "AIController.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "Combat/ProjectRCrystal.h"
#include "Components/ProgressBar.h"
#include "Engine/World.h"
#include "Engine/HitResult.h"
#include "Tests/Support/ProjectRTestCharacter.h"
#endif

UProjectRGameplayEffect_TestSkillOnHitHealth::UProjectRGameplayEffect_TestSkillOnHitHealth()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;
	FSetByCallerFloat Magnitude;
	Magnitude.DataTag = ProjectRGameplayTags::SetByCaller_Damage;
	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UProjectRAttributeSet::GetHealthAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(Magnitude);
}

void FProjectRSkillVfxRecord::RecordArea(float Radius, float AngleDegrees)
{
	Calls.Add(TEXT("Area"));
	AreaRadii.Add(Radius);
	AreaAngles.Add(AngleDegrees);
	if (OnArea) { OnArea(); }
}

void UProjectRAbility_ConeVfx_Test::PlayAreaVfx(float Radius, float AngleDegrees)
{
	Vfx.RecordArea(Radius, AngleDegrees);
	Super::PlayAreaVfx(Radius, AngleDegrees);
}

void UProjectRAbility_MultiHitVfx_Test::PlayAreaVfx(float Radius, float AngleDegrees)
{
	Vfx.RecordArea(Radius, AngleDegrees);
	Super::PlayAreaVfx(Radius, AngleDegrees);
}

void UProjectRAbility_ShoutVfx_Test::PlayAreaVfx(float Radius, float AngleDegrees)
{
	Vfx.RecordArea(Radius, AngleDegrees);
	Super::PlayAreaVfx(Radius, AngleDegrees);
}

void UProjectRAbility_Vfx_Test::OnCastConfirmed()
{
	Super::OnCastConfirmed();
	Vfx.Calls.Add(TEXT("Confirmed"));
}

void UProjectRAbility_Vfx_Test::StartCastActionPhase()
{
	Vfx.Calls.Add(TEXT("Action"));
	Super::StartCastActionPhase();
}

void UProjectRAbility_Vfx_Test::PlayCastVfx()
{
	Super::PlayCastVfx();
	Vfx.Calls.Add(TEXT("Cast"));
	Vfx.CastScales.Add(GetEffectScale());
}

void UProjectRAbility_Vfx_Test::StopCastVfx()
{
	Vfx.Calls.Add(TEXT("Stop"));
	Vfx.StopScales.Add(GetEffectScale());
	Super::StopCastVfx();
}

void UProjectRAbility_Vfx_Test::PlayImpactVfx(const FVector& Location, const FRotator& Rotation)
{
	Vfx.Calls.Add(TEXT("Impact"));
	Vfx.ImpactLocations.Add(Location);
	Vfx.ImpactRotations.Add(Rotation);
	Vfx.ImpactScales.Add(GetEffectScale());
	if (Vfx.OnImpact) { Vfx.OnImpact(); }
	Super::PlayImpactVfx(Location, Rotation);
}

void UProjectRAbility_ChargeVfx_Test::OnCastConfirmed()
{
	Super::OnCastConfirmed();
	Vfx.Calls.Add(TEXT("Confirmed"));
}

void UProjectRAbility_ChargeVfx_Test::StartCastActionPhase()
{
	Vfx.Calls.Add(TEXT("Action"));
	Super::StartCastActionPhase();
}

void UProjectRAbility_ChargeVfx_Test::PlayCastVfx()
{
	Super::PlayCastVfx();
	Vfx.Calls.Add(TEXT("Cast"));
	Vfx.CastScales.Add(GetEffectScale());
}

void UProjectRAbility_ChargeVfx_Test::StopCastVfx()
{
	Vfx.Calls.Add(TEXT("Stop"));
	Vfx.StopScales.Add(GetEffectScale());
	Super::StopCastVfx();
}

void UProjectRAbility_ChargeVfx_Test::PlayImpactVfx(const FVector& Location, const FRotator& Rotation)
{
	Vfx.Calls.Add(TEXT("Impact"));
	Vfx.ImpactLocations.Add(Location);
	Vfx.ImpactRotations.Add(Rotation);
	Vfx.ImpactScales.Add(GetEffectScale());
	if (Vfx.OnImpact) { Vfx.OnImpact(); }
	Super::PlayImpactVfx(Location, Rotation);
}

void UProjectRAbility_LeapVfx_Test::OnCastConfirmed()
{
	Super::OnCastConfirmed();
	Vfx.Calls.Add(TEXT("Confirmed"));
}

void UProjectRAbility_LeapVfx_Test::StartCastActionPhase()
{
	Vfx.Calls.Add(TEXT("Action"));
	Super::StartCastActionPhase();
}

void UProjectRAbility_LeapVfx_Test::PlayCastVfx()
{
	Super::PlayCastVfx();
	Vfx.Calls.Add(TEXT("Cast"));
	Vfx.CastScales.Add(GetEffectScale());
}

void UProjectRAbility_LeapVfx_Test::StopCastVfx()
{
	Vfx.Calls.Add(TEXT("Stop"));
	Vfx.StopScales.Add(GetEffectScale());
	Super::StopCastVfx();
}

void UProjectRAbility_LeapVfx_Test::PlayImpactVfx(const FVector& Location, const FRotator& Rotation)
{
	Vfx.Calls.Add(TEXT("Impact"));
	Vfx.ImpactLocations.Add(Location);
	Vfx.ImpactRotations.Add(Rotation);
	Vfx.ImpactScales.Add(GetEffectScale());
	if (Vfx.OnImpact) { Vfx.OnImpact(); }
	Super::PlayImpactVfx(Location, Rotation);
}

void UProjectRAbility_CastSound_Test::PlayCastSound()
{
	++PlayCalls;
	Super::PlayCastSound();
}

void UProjectRAbility_CastSound_Test::StopCastSound()
{
	++StopCalls;
	Super::StopCastSound();
}

void UProjectRAbility_GuardCastSound_Test::PlayCastSound()
{
	++PlayCalls;
	Super::PlayCastSound();
}

void UProjectRAbility_GuardCastSound_Test::StopCastSound()
{
	++StopCalls;
	Super::StopCastSound();
}

#if WITH_DEV_AUTOMATION_TESTS
namespace
{
void ConfigureTestCast(UObject* Outer, FDataTableRowHandle& Skill, FDataTableRowHandle& Feedback, float Scale)
{
	auto* Table = NewObject<UDataTable>(Outer);
	Table->RowStruct = FProjectRSkillRow::StaticStruct();
	FProjectRSkillRow Row;
	Row.Damage = 10.f;
	Row.Range = 800.f;
	Row.Cooldown = 5.f;
	Row.SizeScale = Scale;
	Table->AddRow(TEXT("Test"), Row);
	Skill.DataTable = Table;
	Skill.RowName = TEXT("Test");
	auto* Grades = NewObject<UDataTable>(Outer);
	Grades->RowStruct = FProjectRHitFeedbackRow::StaticStruct();
	Grades->AddRow(TEXT("Test"), FProjectRHitFeedbackRow());
	Feedback.DataTable = Grades;
	Feedback.RowName = TEXT("Test");
}
}

void UProjectRTestBlink::Configure(float Scale)
{
	ConfigureTestCast(this, SkillRow, HitFeedback, Scale);
}

void UProjectRAbility_Skill_TestA::ConfigureCooldown(FGameplayTag Tag)
{
	bCastOnActivate = true;
	CooldownTag = Tag;
	ConfigureTestCast(this, SkillRow, HitFeedback, 1.f);
}

void UProjectRAbility_Skill_TestA::HitNow(AActor* Target)
{
	const FHitResult Hit(Target, nullptr, Target->GetActorLocation(), FVector::UpVector);
	ApplyDamageToHits(MakeArrayView(&Hit, 1), 10.f, false);
}

void UProjectRTestReductionIcon::ProcessEvent(UFunction* Function, void* Params)
{
	if (Function->GetFName() == GET_FUNCTION_NAME_CHECKED(UProjectRTestReductionIcon, OnTimeReduced)) { ++Reductions; }
	Super::ProcessEvent(Function, Params);
}

UProgressBar* UProjectRTestChargeGauge::CreateBar()
{
	ChargeBar = NewObject<UProgressBar>(this);
	return ChargeBar;
}

void UProjectRTestChargedProjectile::Configure(float Scale)
{
	ProjectileClass = AProjectRTestChargedShot::StaticClass();
	CooldownTag = ProjectRGameplayTags::Cooldown_Skill_Q;
	auto* Skills = NewObject<UDataTable>(this);
	Skills->RowStruct = FProjectRSkillRow::StaticStruct();
	FProjectRSkillRow Row;
	Row.Damage = 32.f;
	Row.Range = 800.f;
	Row.Cooldown = 5.f;
	Row.SizeScale = Scale;
	Skills->AddRow(TEXT("Mage_Q"), Row);
	SkillRow.DataTable = Skills;
	SkillRow.RowName = TEXT("Mage_Q");
	auto* Feedback = NewObject<UDataTable>(this);
	Feedback->RowStruct = FProjectRHitFeedbackRow::StaticStruct();
	Feedback->AddRow(TEXT("Test"), FProjectRHitFeedbackRow());
	HitFeedback.DataTable = Feedback;
	HitFeedback.RowName = TEXT("Test");
}

void UProjectRAbility_PointArea_Test::ConfigureUltimate()
{
	bSpawnOnConfirm = true;
	FirstDelay = 0.4f;
	auto* Feedback = NewObject<UDataTable>(this);
	Feedback->RowStruct = FProjectRHitFeedbackRow::StaticStruct();
	FProjectRHitFeedbackRow Row;
	Row.HitStopTime = 0.1f;
	Feedback->AddRow(TEXT("Test"), Row);
	HitFeedback.DataTable = Feedback;
	HitFeedback.RowName = TEXT("Test");
	HitInterval = 0.2f;
	StageTimes = {0.6f, 1.2f};
	StageHitCounts = {2, 3, 4};
	StageFinisherRates = {2.f, 2.75f, 3.5f};
	bCommitOnChargeStart = true;
	bSuperArmorWhileCharging = true;
	bSuperArmorWhileCasting = true;
	bResonateCrystalOnFirstHit = true;
	CooldownTag = ProjectRGameplayTags::Cooldown_Skill_R;
	ChangeDamage(12.f);
}

void UProjectRAbility_PointArea_Test::ChangeDamage(float Damage)
{
	auto* Skills = NewObject<UDataTable>(this);
	Skills->RowStruct = FProjectRSkillRow::StaticStruct();
	FProjectRSkillRow Row;
	Row.Damage = Damage;
	Row.Range = 400.f;
	Row.Cooldown = 10.f;
	Skills->AddRow(TEXT("Mage_R"), Row);
	SkillRow.DataTable = Skills;
	SkillRow.RowName = TEXT("Mage_R");
}

void UProjectRAbility_PointArea_Test::Configure(bool bAtConfirm, bool bCrystal, float Delay, float Scale)
{
	bSpawnOnConfirm = bAtConfirm;
	FirstDelay = Delay;
	if (bCrystal)
	{
		CooldownTag = ProjectRGameplayTags::Cooldown_Skill_W;
		CrystalClass = AProjectRCrystal::StaticClass();
	}
	auto* Skills = NewObject<UDataTable>(this);
	Skills->RowStruct = FProjectRSkillRow::StaticStruct();
	FProjectRSkillRow Row;
	Row.Damage = 20.f;
	Row.Range = 400.f;
	Row.SizeScale = Scale;
	Skills->AddRow(TEXT("Mage_W"), Row);
	SkillRow.DataTable = Skills;
	SkillRow.RowName = TEXT("Mage_W");
	auto* Feedback = NewObject<UDataTable>(this);
	Feedback->RowStruct = FProjectRHitFeedbackRow::StaticStruct();
	Feedback->AddRow(TEXT("Test"), FProjectRHitFeedbackRow());
	HitFeedback.DataTable = Feedback;
	HitFeedback.RowName = TEXT("Test");
}

AProjectRTestCharacter* FProjectRPointAreaFixture::Spawn(const FVector& Point, uint8 Team)
{
	auto* Character = World.SpawnActor<AProjectRTestCharacter>(Point, FRotator::ZeroRotator);
	Character->SetTestTeamId(FGenericTeamId(Team));
	World.SpawnActor<AAIController>()->Possess(Character);
	return Character;
}

FProjectRPointAreaFixture::FProjectRPointAreaFixture() : ASC(Source->GetAbilitySystemComponent())
{
}

FProjectRDamagePayload FProjectRPointAreaFixture::Payload(float Damage, UAbilitySystemComponent* Caster) const
{
	FProjectRDamagePayload Result;
	if (!Caster) { Caster = ASC; }
	Result.SourceASC = Caster;
	Result.DamageSpec = Caster->MakeOutgoingSpec(UProjectRGameplayEffect_Damage::StaticClass(), 1.f, Caster->MakeEffectContext());
	Result.DamageSpec.Data->SetSetByCallerMagnitude(ProjectRGameplayTags::SetByCaller_Damage, Damage);
	return Result;
}

float FProjectRPointAreaFixture::Health() const
{
	return Target->GetAbilitySystemComponent()->GetSetChecked<UProjectRAttributeSet>()->GetHealth();
}

bool FProjectRPointAreaFixture::CastAt(const FVector& Point, bool bAtConfirm, bool bCrystal, float Delay, float Scale)
{
	const auto Handle = ASC->GiveAbility(FGameplayAbilitySpec(UProjectRAbility_PointArea_Test::StaticClass(), 1));
	Skill = CastChecked<UProjectRAbility_PointArea_Test>(ASC->FindAbilitySpecFromHandle(Handle)->GetPrimaryInstance());
	Skill->Configure(bAtConfirm, bCrystal, Delay, Scale);
	if (!ASC->TryActivateAbility(Handle)) { return false; }
	FGameplayEventData Event;
	Event.EventTag = ProjectRGameplayTags::Event_Input_Confirm;
	auto* Location = new FGameplayAbilityTargetData_LocationInfo();
	Location->TargetLocation.LocationType = EGameplayAbilityTargetingLocationType::LiteralTransform;
	Location->TargetLocation.LiteralTransform.SetLocation(Point);
	Event.TargetData.Add(Location);
	ASC->HandleGameplayEvent(Event.EventTag, &Event);
	return Skill->WasCommittedThisActivation();
}
#endif
