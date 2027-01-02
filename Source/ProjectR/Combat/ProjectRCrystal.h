#pragma once

#include "CoreMinimal.h"
#include "Combat/ProjectRDamagePayload.h"
#include "GameFramework/Actor.h"
#include "ProjectRCrystal.generated.h"

class UNiagaraSystem;
class USoundBase;

UCLASS(Blueprintable)
class PROJECTR_API AProjectRCrystal : public AActor
{
	GENERATED_BODY()
public:
	AProjectRCrystal();
	static AProjectRCrystal* Place(UWorld& World, TSubclassOf<AProjectRCrystal> CrystalClass,
		const FVector& Location, const FProjectRDamagePayload& ResonancePayload);
	static AProjectRCrystal* FindForSource(UWorld& World, const UAbilitySystemComponent* Source);
	static void ResonateInRadius(UWorld& World, const UAbilitySystemComponent* Source, const FVector& Center, float Radius);
	void Resonate();
	float GetTouchRadius() const { return TouchRadius; }
	float GetResonanceDamage() const { return ResonanceDamage; }
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(BlueprintImplementableEvent)
	void OnResonated(int32 Remaining);

	UPROPERTY(EditDefaultsOnly, Category="Crystal", meta=(ClampMin="0"))
	float ResonanceDamage = 10.f;
	UPROPERTY(EditDefaultsOnly, Category="Crystal", meta=(ClampMin="0.01"))
	float ResonanceRadius = 300.f;
	UPROPERTY(EditDefaultsOnly, Category="Crystal", meta=(ClampMin="1"))
	int32 MaxResonances = 3;
	UPROPERTY(EditDefaultsOnly, Category="Crystal", meta=(ClampMin="0.01"))
	float Lifetime = 8.f;
	UPROPERTY(EditDefaultsOnly, Category="Crystal", meta=(ClampMin="0"))
	float TouchRadius = 50.f;
	UPROPERTY(EditDefaultsOnly, Category="Crystal")
	TObjectPtr<UNiagaraSystem> ResonanceVfx;
	UPROPERTY(EditDefaultsOnly, Category="Crystal")
	TObjectPtr<USoundBase> ResonanceSound;
	UPROPERTY(EditDefaultsOnly, Category="Crystal")
	TObjectPtr<UNiagaraSystem> RiseVfx;

private:
	UFUNCTION()
	void OnSourceDestroyed(AActor* DestroyedActor);
	void OnDeadChanged(FGameplayTag Tag, int32 Count);
	bool HasLiveSource() const;

	UPROPERTY(Transient)
	FProjectRDamagePayload Payload;
	FDelegateHandle DeadHandle;
	int32 RemainingResonances = 0;
	bool bResonating = false;
};
