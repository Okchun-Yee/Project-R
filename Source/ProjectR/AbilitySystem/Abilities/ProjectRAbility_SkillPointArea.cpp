#include "AbilitySystem/Abilities/ProjectRAbility_SkillPointArea.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "Combat/ProjectRCrystal.h"
#include "Combat/ProjectRDamageArea.h"

UProjectRAbility_SkillPointArea::UProjectRAbility_SkillPointArea()
{
	AreaClass = AProjectRDamageArea::StaticClass();
}

FProjectRAimShape UProjectRAbility_SkillPointArea::GetAimShape() const
{
	const TOptional<FProjectRSkillRow> Values = GetCurrentFinalValues();
	if (!Values.IsSet()) { return {}; }
	return {EProjectRAimShape::Circle, Values->Range, 0.f, 0.f, AreaRadius * Values->SizeScale};
}

void UProjectRAbility_SkillPointArea::ResetRuntimeState()
{
	FixedPoint.Reset();
	ResonancePayload = FProjectRDamagePayload();
	Super::ResetRuntimeState();
}

void UProjectRAbility_SkillPointArea::OnCastConfirmed()
{
	Super::OnCastConfirmed();
	const FProjectRSkillRow* Values = GetActiveValues();
	const AActor* Avatar = GetAvatarActorFromActorInfo();
	if (!Values || !IsValid(Avatar) || !IsActive()) { return; }
	bool bInPlace, bProjected;
	FixedPoint = ResolveGroundPoint(Avatar->GetActorLocation(), Values->Range, NavSearchExtent, bInPlace, bProjected);
	// An unprojected point keeps the capsule center height, which would leave the crystal floating.
	if (!bProjected) { FixedPoint->Z -= Avatar->GetSimpleCollisionHalfHeight(); }
	if (CrystalClass)
	{
		// Bypass the skill override: only the initial hit carries rune effects.
		const float Rate = UProjectRAttributeSet::ReadBaseDamageRate(GetAbilitySystemComponentFromActorInfo());
		ResonancePayload = UProjectRGameplayAbility::MakeDamagePayload(CrystalClass.GetDefaultObject()->GetResonanceDamage() * Rate);
		ResonancePayload.SkillHitState.Reset();
	}
	if (bSpawnOnConfirm) { SpawnArea(); }
}

void UProjectRAbility_SkillPointArea::OnHitWindowBegin()
{
	Super::OnHitWindowBegin();
	if (!bSpawnOnConfirm) { SpawnArea(); }
}

void UProjectRAbility_SkillPointArea::FillAreaParams(FProjectRDamageAreaParams& Params, const FProjectRSkillRow& Values)
{
	Params.Payload = MakeDamagePayload(Values.Damage);
	Params.Radius = AreaRadius * Values.SizeScale;
	Params.FirstDelay = FirstDelay;
	Params.Interval = HitInterval;
	Params.HitCount = StageValue(StageHitCounts, HitCount);
	Params.bResonateCrystalOnFirstHit = bResonateCrystalOnFirstHit;
	if (!StageFinisherRates.IsEmpty())
	{
		Params.bFinisher = true;
		Params.FinisherDelay = FinisherDelay;
		Params.FinisherPayload = MakeDamagePayload(Values.Damage * StageValue(StageFinisherRates, 1.f));
		Params.bHitStopOnHits = false;
	}
}

void UProjectRAbility_SkillPointArea::SpawnArea()
{
	const FProjectRSkillRow* Values = GetActiveValues();
	UWorld* World = GetWorld();
	if (!IsActive() || !Values || !World || !FixedPoint.IsSet()) { return; }

	// Consume the point before callbacks can open a second window or end the ability.
	const FVector Center = FixedPoint.GetValue();
	FixedPoint.Reset();
	const FProjectRDamagePayload CapturedResonance = ResonancePayload;
	FProjectRDamageAreaParams Params;
	FillAreaParams(Params, *Values);
	bool bStarted = false;
	AProjectRDamageArea::Spawn(*World, AreaClass, Center, Params, &bStarted);
	if (!bStarted) { return; }
	if (CrystalClass) { AProjectRCrystal::Place(*World, CrystalClass, Center, CapturedResonance); }
	OnAreaSpawned(*World, Center, Params);
}

void UProjectRAbility_SkillPointArea::OnAreaSpawned(UWorld& World, const FVector& Center, const FProjectRDamageAreaParams& Params)
{
}
