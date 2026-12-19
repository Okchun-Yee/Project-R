#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ProjectRDamageNumberWidget.generated.h"

class UTextBlock;
class UWidgetAnimation;

UCLASS(Abstract)
class PROJECTR_API UProjectRDamageNumberWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Start(const FVector& InWorldLocation, float Damage, bool bPlayerDamaged);
	bool Advance(float DeltaSeconds);
	const FVector& GetWorldLocation() const { return WorldLocation; }

protected:
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> DamageText;

	UPROPERTY(Transient, meta=(BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> FloatAnimation;

	UPROPERTY(EditDefaultsOnly, Category="UI")
	FLinearColor EnemyDamageColor = FLinearColor::White;

	UPROPERTY(EditDefaultsOnly, Category="UI")
	FLinearColor PlayerDamageColor = FLinearColor::Red;

	UPROPERTY(EditDefaultsOnly, Category="UI", meta=(ClampMin="0.05"))
	float Lifetime = 0.8f;

private:
	FVector WorldLocation = FVector::ZeroVector;
	float ElapsedTime = 0.f;
	float ActiveDuration = 0.f;
};
