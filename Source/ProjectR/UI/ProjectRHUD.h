#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "ProjectRHUD.generated.h"

class UProjectRHUDWidget;

UCLASS()
class PROJECTR_API AProjectRHUD : public AHUD
{
	GENERATED_BODY()

public:
	void ShowDamageNumber(const AActor* DamagedActor, const FVector& WorldLocation, float Damage, bool bPlayerDamaged, bool bExtraDamage);

protected:
	UPROPERTY(EditDefaultsOnly, Category="UI")
	TSubclassOf<UProjectRHUDWidget> HUDWidgetClass;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UProjectRHUDWidget> HUDWidget;

	TWeakObjectPtr<APlayerController> BoundPlayerController;

	UFUNCTION()
	void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);
};
