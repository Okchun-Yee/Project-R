#include "Tests/Support/ProjectRTestWidgets.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"

void UProjectRTestHealthBarWidget::CreateTestControls()
{
	HealthBar = NewObject<UProgressBar>(this);
	HealthText = NewObject<UTextBlock>(this);
}

float UProjectRTestHealthBarWidget::GetDisplayedPercent() const
{
	return HealthBar->GetPercent();
}

FString UProjectRTestHealthBarWidget::GetDisplayedText() const
{
	return HealthText->GetText().ToString();
}

void UProjectRTestHealthBarWidget::SimulateScreenRemoval()
{
	NativeDestruct();
}

void UProjectRTestHealthBarWidget::RefreshHealth()
{
	++RefreshCount;
	Super::RefreshHealth();
}

void UProjectRTestHUDWidget::SetTestHealthBar(UProjectRHealthBarWidget* InHealthBar)
{
	PlayerHealthBar = InHealthBar;
}

void UProjectRTestHUDWidget::ConfigureDamageNumbers(bool bWithLayer, bool bWithClass)
{
	Initialize();
	DamageNumberLayer = bWithLayer ? WidgetTree->ConstructWidget<UCanvasPanel>() : nullptr;
	WidgetTree->RootWidget = DamageNumberLayer;
	DamageNumberClass = bWithClass ? UProjectRTestDamageNumberWidget::StaticClass() : nullptr;
}

int32 UProjectRTestHUDWidget::GetDamageNumberCount() const
{
	return DamageNumberLayer ? DamageNumberLayer->GetChildrenCount() : 0;
}

UProjectRDamageNumberWidget* UProjectRTestHUDWidget::GetDamageNumber(int32 Index) const
{
	return DamageNumberLayer ? Cast<UProjectRDamageNumberWidget>(DamageNumberLayer->GetChildAt(Index)) : nullptr;
}

void UProjectRTestHUDWidget::AdvanceDamageNumbers(float DeltaSeconds)
{
	NativeTick(FGeometry(), DeltaSeconds);
}

void UProjectRTestDamageNumberWidget::CreateTestControls()
{
	DamageText = NewObject<UTextBlock>(this);
}

bool UProjectRTestDamageNumberWidget::Initialize()
{
	// Mapless tests have no player context, so NativeOnInitialized is skipped.
	const bool bNewlyInitialized = Super::Initialize();
	if (bNewlyInitialized) { CreateTestControls(); }
	return bNewlyInitialized;
}

FString UProjectRTestDamageNumberWidget::GetDisplayedText() const
{
	return DamageText->GetText().ToString();
}

FLinearColor UProjectRTestDamageNumberWidget::GetDisplayedColor() const
{
	return DamageText->GetColorAndOpacity().GetSpecifiedColor();
}
#endif
