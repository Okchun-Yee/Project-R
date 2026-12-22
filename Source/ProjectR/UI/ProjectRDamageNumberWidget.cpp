#include "UI/ProjectRDamageNumberWidget.h"
#include "Animation/WidgetAnimation.h"
#include "Components/TextBlock.h"

void UProjectRDamageNumberWidget::Start(const AActor* InDamagedActor, const FVector& InWorldLocation, float Damage, bool bPlayerDamaged, bool bInExtraDamage, const FVector2D& StackOffset)
{
	DamagedActor = InDamagedActor;
	bExtraDamage = bInExtraDamage;
	const FVector2D Jitter = bExtraDamage
		? FVector2D(FMath::FRandRange(-ExtraDamageJitterX, ExtraDamageJitterX), 0.f) : FVector2D::ZeroVector;
	ScreenOffset = (bExtraDamage ? ExtraDamageOffset : FVector2D::ZeroVector) + StackOffset + Jitter;
	WorldLocation = InWorldLocation;
	ElapsedTime = 0.f;
	ActiveDuration = FloatAnimation ? FloatAnimation->GetEndTime() : Lifetime;
	if (DamageText)
	{
		FSlateFontInfo Font = DamageText->GetFont();
		if (!bHasBaseFontSize)
		{
			// Capture the asset size once, before extra damage or pool reuse changes it.
			BaseFontSize = Font.Size;
			bHasBaseFontSize = true;
		}
		Font.Size = bExtraDamage ? BaseFontSize * ExtraDamageFontScale : BaseFontSize;
		DamageText->SetFont(Font);
		DamageText->SetText(FText::AsNumber(FMath::RoundToInt(Damage)));
		DamageText->SetColorAndOpacity(FSlateColor(bExtraDamage ? ExtraDamageColor : (bPlayerDamaged ? PlayerDamageColor : EnemyDamageColor)));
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
