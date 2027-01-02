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
#include "AbilitySystem/Abilities/ProjectRAbility_SkillPointArea.h"
#include "Tests/Support/ProjectRTestWorld.h"
#include "AbilitySystem/Abilities/ProjectRAbility_SkillProjectile.h"
#include "Combat/ProjectRProjectile.h"
#include "UI/ProjectRChargeGaugeWidget.h"
#include "AbilitySystem/Abilities/ProjectRAbility_SkillBlink.h"
#include "UI/ProjectRTimedIconWidget.h"
#include "ProjectRTestSkills.generated.h"

UCLASS(NotBlueprintable, Transient)
class UProjectRTestBlink : public UProjectRAbility_SkillBlink
{
	GENERATED_BODY()
public:
#if WITH_DEV_AUTOMATION_TESTS
	void Configure(float Scale);
	void OpenWindow() { OnHitWindowBegin(); }
#endif
};

UCLASS(NotBlueprintable, Transient)
class UProjectRTestReductionIcon : public UProjectRTimedIconWidget
{
	GENERATED_BODY()
public:
#if WITH_DEV_AUTOMATION_TESTS
	int32 Reductions = 0;
	void Watch(FGameplayTag Tag) { EffectTag = Tag; }
	virtual void ProcessEvent(UFunction* Function, void* Params) override;
#endif
};

// Exist for automation tests only because the skill base class is abstract.
UCLASS(NotBlueprintable, Transient)
class UProjectRAbility_Skill_TestA : public UProjectRAbility_Skill
{
	GENERATED_BODY()
public:
#if WITH_DEV_AUTOMATION_TESTS
	void ConfigureCooldown(FGameplayTag Tag);
	void HitNow(AActor* Target);
	TOptional<FVector> TestLiveAimLocation() const { return GetLiveAimLocation(); }
	void ConfigurePayloadTest(UDataTable* Skills, UDataTable* Feedback)
	{
		bCastOnActivate = true;
		SkillRow.DataTable = Skills;
		SkillRow.RowName = TEXT("Test");
		HitFeedback.DataTable = Feedback;
		HitFeedback.RowName = TEXT("Test");
	}

	FProjectRDamagePayload CaptureTestPayload()
	{
		return MakeDamagePayload(GetActiveValues()->Damage);
	}
#endif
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

UCLASS(NotBlueprintable, Transient)
class UProjectRTestChargeGauge : public UProjectRChargeGaugeWidget
{
	GENERATED_BODY()
public:
#if WITH_DEV_AUTOMATION_TESTS
	UProgressBar* CreateBar();
#endif
};

UCLASS(NotBlueprintable, Transient)
class AProjectRTestChargedShot : public AProjectRProjectile
{
	GENERATED_BODY()
public:
	const FProjectRProjectileParams& GetShot() const { return Params; }
};

UCLASS(NotBlueprintable, Transient)
class UProjectRTestChargedProjectile : public UProjectRAbility_SkillProjectile
{
	GENERATED_BODY()
public:
#if WITH_DEV_AUTOMATION_TESTS
	void Configure(float Scale = 1.f);
	void OpenWindow() { OnHitWindowBegin(); }
	TOptional<FVector> Point() const { return GetConfirmedLocation(); }
	FProjectRAimShape Aim() const { return GetAimShape(); }
#endif
};

UCLASS(NotBlueprintable, Transient)
class UProjectRAbility_PointArea_Test : public UProjectRAbility_SkillPointArea
{
	GENERATED_BODY()
public:
#if WITH_DEV_AUTOMATION_TESTS
	void Configure(bool bAtConfirm, bool bCrystal, float Delay, float Scale);
	void ConfigureUltimate();
	void ChangeDamage(float Damage);
	void OpenWindow() { OnHitWindowBegin(); }
	FProjectRAimShape Aim() const { return GetAimShape(); }
#endif
};

#if WITH_DEV_AUTOMATION_TESTS
class AProjectRTestCharacter;

struct FProjectRPointAreaFixture
{
	FProjectRTestWorld TestWorld{true};
	UWorld& World = TestWorld.Get();
	AProjectRTestCharacter* Spawn(const FVector& Point, uint8 Team);
	AProjectRTestCharacter* Source = Spawn(FVector::ZeroVector, 0);
	AProjectRTestCharacter* Target = Spawn(FVector(400.f, 0.f, 0.f), 1);
	UAbilitySystemComponent* ASC;
	UProjectRAbility_PointArea_Test* Skill = nullptr;

	FProjectRPointAreaFixture();
	FProjectRDamagePayload Payload(float Damage, UAbilitySystemComponent* Caster = nullptr) const;
	float Health() const;
	bool CastAt(const FVector& Point, bool bAtConfirm, bool bCrystal = false, float Delay = 0.f, float Scale = 1.f);
};
#endif
