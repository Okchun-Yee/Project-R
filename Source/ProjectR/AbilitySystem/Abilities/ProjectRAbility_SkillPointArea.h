#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/ProjectRAbility_SkillCharged.h"
#include "ProjectRAbility_SkillPointArea.generated.h"

class AProjectRCrystal;
class AProjectRDamageArea;
struct FProjectRDamageAreaParams;

UCLASS()
class PROJECTR_API UProjectRAbility_SkillPointArea : public UProjectRAbility_SkillCharged
{
	GENERATED_BODY()
public:
	UProjectRAbility_SkillPointArea();

protected:
	virtual FProjectRAimShape GetAimShape() const override;
	virtual bool DoesRangeScaleTrail() const override { return false; }
	virtual void OnCastConfirmed() override;
	virtual void OnHitWindowBegin() override;
	virtual void ResetRuntimeState() override;
	virtual void FillAreaParams(FProjectRDamageAreaParams& Params, const FProjectRSkillRow& Values);
	virtual void OnAreaSpawned(UWorld& World, const FVector& Center, const FProjectRDamageAreaParams& Params);

	UPROPERTY(EditDefaultsOnly, Category="Area")
	TSubclassOf<AProjectRDamageArea> AreaClass;
	UPROPERTY(EditDefaultsOnly, Category="Area", meta=(ClampMin="0.01"))
	float AreaRadius = 200.f;
	UPROPERTY(EditDefaultsOnly, Category="Area", meta=(ClampMin="0"))
	float FirstDelay = 0.f;
	UPROPERTY(EditDefaultsOnly, Category="Area", meta=(ClampMin="0"))
	float HitInterval = 0.2f;
	UPROPERTY(EditDefaultsOnly, Category="Area", meta=(ClampMin="0"))
	int32 HitCount = 1;
	UPROPERTY(EditDefaultsOnly, Category="Area")
	bool bSpawnOnConfirm = false;
	UPROPERTY(EditDefaultsOnly, Category="Area")
	TArray<int32> StageHitCounts;
	UPROPERTY(EditDefaultsOnly, Category="Area")
	TArray<float> StageFinisherRates;
	UPROPERTY(EditDefaultsOnly, Category="Area", meta=(ClampMin="0"))
	float FinisherDelay = 0.3f;
	UPROPERTY(EditDefaultsOnly, Category="Area")
	bool bResonateCrystalOnFirstHit = false;
	UPROPERTY(EditDefaultsOnly, Category="Area")
	TSubclassOf<AProjectRCrystal> CrystalClass;
	UPROPERTY(EditDefaultsOnly, Category="Area", meta=(ClampMin="0"))
	float NavSearchExtent = 300.f;

private:
	void SpawnArea();
	TOptional<FVector> FixedPoint;
	UPROPERTY(Transient)
	FProjectRDamagePayload ResonancePayload;
};
