#include "UI/ProjectRHUDWidget.h"
#include "UI/ProjectRHealthBarWidget.h"
#include "UI/ProjectRDamageNumberWidget.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "ProjectR.h"

UProjectRHUDWidget::UProjectRHUDWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer), DamageNumberPool(*this)
{
}

void UProjectRHUDWidget::SetPlayerAbilitySystem(UAbilitySystemComponent* InAbilitySystem)
{
	if (PlayerHealthBar) { PlayerHealthBar->SetAbilitySystem(InAbilitySystem); }
}

void UProjectRHUDWidget::ShowDamageNumber(const AActor* DamagedActor, const FVector& WorldLocation, float Damage, bool bPlayerDamaged, bool bExtraDamage)
{
	if (!DamageNumberLayer || !DamageNumberClass)
	{
		if (!bWarnedMissingDamageNumberSetup)
		{
			UE_LOG(LogProjectR, Warning, TEXT("Damage number layer or class missing on %s"), *GetName());
			bWarnedMissingDamageNumberSetup = true;
		}
		return;
	}
	int32 StackCount = 0;
	FVector2D ExtraStackOffset = FVector2D::ZeroVector;
	if (DamagedActor)
	{
		for (UUserWidget* ActiveWidget : DamageNumberPool.GetActiveWidgets())
		{
			auto* ActiveNumber = CastChecked<UProjectRDamageNumberWidget>(ActiveWidget);
			if (ActiveNumber->GetDamagedActor() == DamagedActor
				&& ActiveNumber->IsExtraDamage() == bExtraDamage && ActiveNumber->GetAge() < StackWindow)
			{
				if (bExtraDamage)
				{
					// Same-frame numbers may not have had a layout pass since Start changed the font.
					ActiveNumber->ForceLayoutPrepass();
					const float DesiredHeight = ActiveNumber->GetDesiredSize().Y;
					const float Height = DesiredHeight > 0.f ? DesiredHeight : -StackOffset.Y;
					ExtraStackOffset.Y -= FMath::Max(0.f, Height - ExtraStackOverlap);
				}
				else
				{
					++StackCount;
				}
			}
		}
	}
	UProjectRDamageNumberWidget* NumberWidget = DamageNumberPool.GetOrCreateInstance(DamageNumberClass);
	if (!NumberWidget) { return; }
	UCanvasPanelSlot* CanvasSlot = DamageNumberLayer->AddChildToCanvas(NumberWidget);
	CanvasSlot->SetAutoSize(true);
	CanvasSlot->SetAlignment(FVector2D(0.5f, 1.f));
	NumberWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
	NumberWidget->Start(DamagedActor, WorldLocation, Damage, bPlayerDamaged, bExtraDamage,
		bExtraDamage ? ExtraStackOffset : StackOffset * StackCount);
	PositionDamageNumber(*NumberWidget);
}

void UProjectRHUDWidget::PositionDamageNumber(UProjectRDamageNumberWidget& NumberWidget)
{
	FVector2D WidgetPosition;
	if (GetOwningPlayer() && UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(
		GetOwningPlayer(), NumberWidget.GetWorldLocation(), WidgetPosition, true))
	{
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(NumberWidget.Slot))
		{
			CanvasSlot->SetPosition(WidgetPosition + NumberWidget.GetScreenOffset());
		}
		NumberWidget.SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	else
	{
		NumberWidget.SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UProjectRHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	TArray<UUserWidget*> FinishedWidgets;
	for (UUserWidget* ActiveWidget : DamageNumberPool.GetActiveWidgets())
	{
		UProjectRDamageNumberWidget* NumberWidget = CastChecked<UProjectRDamageNumberWidget>(ActiveWidget);
		if (NumberWidget->Advance(InDeltaTime))
		{
			PositionDamageNumber(*NumberWidget);
		}
		else
		{
			NumberWidget->StopAllAnimations();
			NumberWidget->RemoveFromParent();
			FinishedWidgets.Add(NumberWidget);
		}
	}
	// Release after iteration because the pool removes entries from its active array.
	DamageNumberPool.Release(FinishedWidgets);
}

void UProjectRHUDWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	DamageNumberPool.ReleaseAllSlateResources();
}
