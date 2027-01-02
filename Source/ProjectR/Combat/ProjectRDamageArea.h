#pragma once

#include "CoreMinimal.h"
#include "Combat/ProjectRDamagePayload.h"
#include "GameFramework/Actor.h"
#include "ProjectRDamageArea.generated.h"

class UNiagaraSystem;
class USoundBase;

USTRUCT()
struct PROJECTR_API FProjectRDamageAreaParams
{
	GENERATED_BODY()

	UPROPERTY()
	FProjectRDamagePayload Payload;

	UPROPERTY()
	FProjectRDamagePayload FinisherPayload;

	float Radius = 0.f;
	float FirstDelay = 0.f;
	float Interval = 0.2f;
	int32 HitCount = 1;
	bool bFinisher = false;
	bool bResonateCrystalOnFirstHit = false;
	float FinisherDelay = 0.f;
	bool bHitStopOnHits = true;
	bool bHitStopOnFinisher = true;
};

UCLASS(Blueprintable)
class PROJECTR_API AProjectRDamageArea : public AActor
{
	GENERATED_BODY()
public:
	AProjectRDamageArea();
	// An instant area can complete and destroy itself before Spawn returns.
	static AProjectRDamageArea* Spawn(UWorld& World, TSubclassOf<AProjectRDamageArea> AreaClass,
		const FVector& Center, const FProjectRDamageAreaParams& Params, bool* OutStarted = nullptr);
	virtual void Tick(float DeltaSeconds) override;

protected:
	UFUNCTION(BlueprintImplementableEvent)
	void OnAreaStarted(float Radius, int32 HitCount, float FirstDelay, float Interval);
	UFUNCTION(BlueprintImplementableEvent)
	void OnAreaHit(int32 HitIndex, bool bFinisher);

	UPROPERTY(EditDefaultsOnly, Category="Impact")
	TObjectPtr<UNiagaraSystem> HitVfx;
	UPROPERTY(EditDefaultsOnly, Category="Impact")
	TObjectPtr<UNiagaraSystem> FinisherVfx;
	UPROPERTY(EditDefaultsOnly, Category="Impact")
	TObjectPtr<USoundBase> HitSound;
	UPROPERTY(EditDefaultsOnly, Category="Impact")
	TObjectPtr<USoundBase> FinisherSound;

private:
	void ProcessHits();
	void PlayImpact(bool bFinisher);

	UPROPERTY(Transient)
	FProjectRDamageAreaParams Params;
	double Elapsed = 0.0;
	double NextHit = 0.0;
	int32 HitsDone = 0;
	bool bProcessing = false;
};
