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

void UProjectRHUDWidget::ShowDamageNumber(const FVector& WorldLocation, float Damage, bool bPlayerDamaged)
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
	UProjectRDamageNumberWidget* NumberWidget = DamageNumberPool.GetOrCreateInstance(DamageNumberClass);
	if (!NumberWidget) { return; }
	UCanvasPanelSlot* CanvasSlot = DamageNumberLayer->AddChildToCanvas(NumberWidget);
	CanvasSlot->SetAutoSize(true);
	CanvasSlot->SetAlignment(FVector2D(0.5f, 1.f));
	NumberWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
	NumberWidget->Start(WorldLocation, Damage, bPlayerDamaged);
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
			CanvasSlot->SetPosition(WidgetPosition);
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
