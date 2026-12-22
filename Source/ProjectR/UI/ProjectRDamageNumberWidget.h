#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameFramework/Actor.h"
#include "ProjectRDamageNumberWidget.generated.h"

class UTextBlock;
class UWidgetAnimation;

UCLASS(Abstract)
class PROJECTR_API UProjectRDamageNumberWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Start(const AActor* InDamagedActor, const FVector& InWorldLocation, float Damage, bool bPlayerDamaged, bool bInExtraDamage, const FVector2D& StackOffset);
	bool Advance(float DeltaSeconds);
	const FVector& GetWorldLocation() const { return WorldLocation; }
	const FVector2D& GetScreenOffset() const { return ScreenOffset; }
	const AActor* GetDamagedActor() const { return DamagedActor.Get(); }
	bool IsExtraDamage() const { return bExtraDamage; }
	float GetAge() const { return ElapsedTime; }

protected:
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> DamageText;

	UPROPERTY(Transient, meta=(BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> FloatAnimation;

	UPROPERTY(EditDefaultsOnly, Category="UI")
	FLinearColor EnemyDamageColor = FLinearColor::White;

	UPROPERTY(EditDefaultsOnly, Category="UI")
	FLinearColor PlayerDamageColor = FLinearColor::Red;

	UPROPERTY(EditDefaultsOnly, Category="UI")
	FLinearColor ExtraDamageColor = FLinearColor(1.f, 0.85f, 0.1f);

	UPROPERTY(EditDefaultsOnly, Category="UI")
	FVector2D ExtraDamageOffset = FVector2D(40.f, -16.f);

	UPROPERTY(EditDefaultsOnly, Category="UI", meta=(ClampMin="0"))
	float ExtraDamageJitterX = 5.f;

	UPROPERTY(EditDefaultsOnly, Category="UI", meta=(ClampMin="0.1"))
	float ExtraDamageFontScale = 0.6f;

	UPROPERTY(EditDefaultsOnly, Category="UI", meta=(ClampMin="0.05"))
	float Lifetime = 0.8f;

private:
	UPROPERTY(Transient)
	TWeakObjectPtr<const AActor> DamagedActor;

	bool bExtraDamage = false;
	bool bHasBaseFontSize = false;
	float BaseFontSize = 0.f;
	FVector2D ScreenOffset = FVector2D::ZeroVector;
	FVector WorldLocation = FVector::ZeroVector;
	float ElapsedTime = 0.f;
	float ActiveDuration = 0.f;
};
