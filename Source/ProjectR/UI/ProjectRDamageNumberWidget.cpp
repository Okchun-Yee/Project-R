#include "UI/ProjectRDamageNumberWidget.h"
#include "Animation/WidgetAnimation.h"
#include "Components/TextBlock.h"

void UProjectRDamageNumberWidget::Start(const FVector& InWorldLocation, float Damage, bool bPlayerDamaged)
{
	WorldLocation = InWorldLocation;
	ElapsedTime = 0.f;
	ActiveDuration = FloatAnimation ? FloatAnimation->GetEndTime() : Lifetime;
	if (DamageText)
	{
		DamageText->SetText(FText::AsNumber(FMath::RoundToInt(Damage)));
		DamageText->SetColorAndOpacity(FSlateColor(bPlayerDamaged ? PlayerDamageColor : EnemyDamageColor));
	}
	if (FloatAnimation)
	{
		StopAnimation(FloatAnimation);
		PlayAnimation(FloatAnimation, 0.f);
	}
}

bool UProjectRDamageNumberWidget::Advance(float DeltaSeconds)
{
	ElapsedTime += DeltaSeconds;
	return ElapsedTime < ActiveDuration;
}
