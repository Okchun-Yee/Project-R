#include "Tests/Support/ProjectRTestSkills.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "ProjectRGameplayTags.h"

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
