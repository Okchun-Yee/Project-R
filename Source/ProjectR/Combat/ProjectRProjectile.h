#pragma once

#include "CoreMinimal.h"
#include "Combat/ProjectRDamagePayload.h"
#include "GameFramework/Actor.h"
#include "ProjectRProjectile.generated.h"

class UNiagaraSystem;
class USoundBase;

USTRUCT()
struct PROJECTR_API FProjectRProjectileParams
{
	GENERATED_BODY()

	UPROPERTY()
	FProjectRDamagePayload Payload;

	FVector Direction = FVector::ZeroVector;
	float Speed = 0.f;
	float MaxRange = 0.f;
	float Radius = 0.f;
	float ExplosionRadius = 0.f;
};

UCLASS(Blueprintable)
class PROJECTR_API AProjectRProjectile : public AActor
{
	GENERATED_BODY()
public:
	AProjectRProjectile();
	static AProjectRProjectile* Launch(UWorld& World, TSubclassOf<AProjectRProjectile> ProjectileClass,
		const FVector& Start, const FProjectRProjectileParams& Params);
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void Explode(const FVector& Location);

	UFUNCTION(BlueprintImplementableEvent)
	void OnImpact(FVector Location, bool bHitTarget);

	UPROPERTY(EditDefaultsOnly, Category="Impact")
	TObjectPtr<UNiagaraSystem> ImpactVfx;

	UPROPERTY(EditDefaultsOnly, Category="Impact")
	TObjectPtr<USoundBase> ImpactSound;

	UPROPERTY(Transient)
	FProjectRProjectileParams Params;

private:
	void Finish(const FVector& Location, const FHitResult* TargetHit);
	void DamageTargets(TConstArrayView<FHitResult> Hits);

	double RemainingRange = 0.0;
	bool bFinished = false;
};
