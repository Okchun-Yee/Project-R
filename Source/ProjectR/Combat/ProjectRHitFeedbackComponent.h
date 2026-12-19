#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/TimerHandle.h"
#include "ProjectRHitFeedbackComponent.generated.h"

class ACharacter;
class UNiagaraSystem;
struct FHitResult;
class UMaterialInterface;
class UMaterialInstanceDynamic;

UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class PROJECTR_API UProjectRHitFeedbackComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UProjectRHitFeedbackComponent();
	void PlayFlash(const FLinearColor& Color, float Duration);
	void PlaySpark(UNiagaraSystem* System, float Scale, const FHitResult& Hit);
	static void ResolveSparkPoint(const ACharacter& Target, const FHitResult& Hit, float SurfaceRatio, FVector& OutLocation, FVector& OutNormal);
	void StartHitStop(float Duration);
	void StopHitStop();
	bool IsHitStopped() const { return bHitStopped; }

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(EditDefaultsOnly, Category="Feedback")
	TObjectPtr<UMaterialInterface> FlashMaterial;

	UPROPERTY(EditDefaultsOnly, Category="Feedback", meta=(ClampMin="0", ClampMax="1"))
	float FlashMaxOpacity = 0.7f;

	// 0 = capsule center, 1 = capsule surface.
	UPROPERTY(EditDefaultsOnly, Category="Feedback", meta=(ClampMin="0", ClampMax="1"))
	float SparkSurfaceRatio = 0.5f;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> FlashInstance;

	double FlashStartTime = 0.0;
	float FlashDuration = 0.f;
	bool bMissingMaterialWarningLogged = false;
	bool bHitStopped = false;
	FTimerHandle HitStopTimer;
};
