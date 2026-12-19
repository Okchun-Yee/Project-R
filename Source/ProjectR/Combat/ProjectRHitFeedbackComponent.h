#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/TimerHandle.h"
#include "ProjectRHitFeedbackComponent.generated.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;

UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class PROJECTR_API UProjectRHitFeedbackComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UProjectRHitFeedbackComponent();
	void PlayFlash(const FLinearColor& Color, float Duration);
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

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> FlashInstance;

	double FlashStartTime = 0.0;
	float FlashDuration = 0.f;
	bool bMissingMaterialWarningLogged = false;
	bool bHitStopped = false;
	FTimerHandle HitStopTimer;
};
