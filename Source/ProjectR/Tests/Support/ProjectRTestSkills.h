#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/ProjectRAbility_Skill.h"
#include "AbilitySystem/Abilities/ProjectRAbility_SkillCone.h"
#include "GameplayEffect.h"
#include "AbilitySystem/Abilities/ProjectRAbility_SkillCharge.h"
#include "AbilitySystem/Abilities/ProjectRAbility_SkillLeap.h"
#include "AbilitySystem/Abilities/ProjectRAbility_SkillGuard.h"
#include "AbilitySystem/Abilities/ProjectRAbility_SkillMultiHit.h"
#include "AbilitySystem/Abilities/ProjectRAbility_SkillShout.h"
#include "ProjectRTestSkills.generated.h"

// Exist for automation tests only because the skill base class is abstract.
UCLASS(NotBlueprintable, Transient)
class UProjectRAbility_Skill_TestA : public UProjectRAbility_Skill
{
	GENERATED_BODY()
};

UCLASS(NotBlueprintable, Transient)
class UProjectRAbility_Skill_TestB : public UProjectRAbility_Skill
{
	GENERATED_BODY()
};

UCLASS(NotBlueprintable, Transient)
class UProjectRAbility_SkillCone_Test : public UProjectRAbility_SkillCone
{
	GENERATED_BODY()
public:
	float TestTrailScale() const { return GetTrailScale(); }
};

// Intentionally has no damage tag requirements, so tests detect incorrectly forwarded targets.
UCLASS(NotBlueprintable, Transient)
class UProjectRGameplayEffect_TestSkillOnHitHealth : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UProjectRGameplayEffect_TestSkillOnHitHealth();
};

// Plain value recorder: it owns no UObject references and also works without a render scene.
struct FProjectRSkillVfxRecord
{
	TArray<FName> Calls;
	TArray<float> CastScales;
	TArray<float> StopScales;
	TArray<float> ImpactScales;
	TArray<FVector> ImpactLocations;
	TArray<FRotator> ImpactRotations;
	TFunction<void()> OnImpact;
	TArray<float> AreaRadii;
	TArray<float> AreaAngles;
	TFunction<void()> OnArea;
	void RecordArea(float Radius, float AngleDegrees);
};

UCLASS(NotBlueprintable, Transient)
class UProjectRAbility_ConeVfx_Test : public UProjectRAbility_SkillCone
{
	GENERATED_BODY()
public:
	FProjectRSkillVfxRecord Vfx;
protected:
	virtual void PlayAreaVfx(float Radius, float AngleDegrees) override;
};

UCLASS(NotBlueprintable, Transient)
class UProjectRAbility_MultiHitVfx_Test : public UProjectRAbility_SkillMultiHit
{
	GENERATED_BODY()
public:
	FProjectRSkillVfxRecord Vfx;
protected:
	virtual void PlayAreaVfx(float Radius, float AngleDegrees) override;
};

UCLASS(NotBlueprintable, Transient)
class UProjectRAbility_ShoutVfx_Test : public UProjectRAbility_SkillShout
{
	GENERATED_BODY()
public:
	FProjectRSkillVfxRecord Vfx;
protected:
	virtual void PlayAreaVfx(float Radius, float AngleDegrees) override;
};

UCLASS(NotBlueprintable, Transient)
class UProjectRAbility_Vfx_Test : public UProjectRAbility_Skill
{
	GENERATED_BODY()
public:
	FProjectRSkillVfxRecord Vfx;
	float TestEffectScale() const { return GetEffectScale(); }
	void TestStopCastVfx() { StopCastVfx(); }
protected:
	virtual void OnCastConfirmed() override;
	virtual void StartCastActionPhase() override;
	virtual void PlayCastVfx() override;
	virtual void StopCastVfx() override;
	virtual void PlayImpactVfx(const FVector& Location, const FRotator& Rotation) override;
};

UCLASS(NotBlueprintable, Transient)
class UProjectRAbility_ChargeVfx_Test : public UProjectRAbility_SkillCharge
{
	GENERATED_BODY()
public:
	FProjectRSkillVfxRecord Vfx;
	float TestEffectScale() const { return GetEffectScale(); }
	void TestStopCastVfx() { StopCastVfx(); }
protected:
	virtual void OnCastConfirmed() override;
	virtual void StartCastActionPhase() override;
	virtual void PlayCastVfx() override;
	virtual void StopCastVfx() override;
	virtual void PlayImpactVfx(const FVector& Location, const FRotator& Rotation) override;
};

UCLASS(NotBlueprintable, Transient)
class UProjectRAbility_LeapVfx_Test : public UProjectRAbility_SkillLeap
{
	GENERATED_BODY()
public:
	FProjectRSkillVfxRecord Vfx;
	float TestTrailScale() const { return GetTrailScale(); }
	float TestEffectScale() const { return GetEffectScale(); }
	void TestStopCastVfx() { StopCastVfx(); }
protected:
	virtual void OnCastConfirmed() override;
	virtual void StartCastActionPhase() override;
	virtual void PlayCastVfx() override;
	virtual void StopCastVfx() override;
	virtual void PlayImpactVfx(const FVector& Location, const FRotator& Rotation) override;
};

UCLASS(NotBlueprintable, Transient)
class UProjectRAbility_CastSound_Test : public UProjectRAbility_Skill
{
	GENERATED_BODY()
public:
	int32 PlayCalls = 0;
	int32 StopCalls = 0;
	void TestStopCastSound() { StopCastSound(); }
protected:
	virtual void PlayCastSound() override;
	virtual void StopCastSound() override;
};

UCLASS(NotBlueprintable, Transient)
class UProjectRAbility_GuardCastSound_Test : public UProjectRAbility_SkillGuard
{
	GENERATED_BODY()
public:
	int32 PlayCalls = 0;
	int32 StopCalls = 0;
protected:
	virtual void PlayCastSound() override;
	virtual void StopCastSound() override;
};
