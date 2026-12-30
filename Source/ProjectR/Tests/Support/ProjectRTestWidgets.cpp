#include "Tests/Support/ProjectRTestWidgets.h"

#include "GameplayEffectComponents/AssetTagsGameplayEffectComponent.h"
#include "ProjectRGameplayTags.h"

UProjectRTestExtraDamageEffect::UProjectRTestExtraDamageEffect()
{
	auto* AssetTags = CreateDefaultSubobject<UAssetTagsGameplayEffectComponent>(TEXT("ExtraDamageAssetTags"));
	GEComponents.Add(AssetTags);
	FInheritedTagContainer Tags;
	Tags.AddTag(ProjectRGameplayTags::Damage_Extra);
	AssetTags->SetAndApplyAssetTagChanges(Tags);
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/SizeBox.h"

UProjectRTestTimedIconWidget* UProjectRTestHealthBarWidget::AddWeakenIcon()
{
	auto* Icon = NewObject<UProjectRTestTimedIconWidget>(this);
	Icon->Configure(ProjectRGameplayTags::Status_Weaken, true);
	WeakenIcon = Icon;
	return Icon;
}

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

void UProjectRTestTimedIconWidget::Configure(FGameplayTag Tag, bool bHide)
{
	EffectTag = Tag;
	bHideWhenInactive = bHide;
	TimeText = NewObject<UTextBlock>(this);
	TimeBar = NewObject<UProgressBar>(this);
}

FString UProjectRTestTimedIconWidget::ConstructWithLabel(const FText& InLabel)
{
	LabelText = NewObject<UTextBlock>(this);
	Label = InLabel;
	NativePreConstruct();
	return LabelText->GetText().ToString();
}

float UProjectRTestTimedIconWidget::GetDisplayedPercent() const
{
	return TimeBar->GetPercent();
}

FString UProjectRTestTimedIconWidget::GetDisplayedText() const
{
	return TimeText->GetText().ToString();
}

UProjectRTestTimedIconWidget* UProjectRTestHUDWidget::AddTimedIcon(FGameplayTag Tag, bool bHide)
{
	Initialize();
	if (!WidgetTree->RootWidget) { WidgetTree->RootWidget = WidgetTree->ConstructWidget<UCanvasPanel>(); }
	auto* Icon = NewObject<UProjectRTestTimedIconWidget>(WidgetTree);
	Icon->Configure(Tag, bHide);
	CastChecked<UCanvasPanel>(WidgetTree->RootWidget)->AddChildToCanvas(Icon);
	return Icon;
}

UProjectRTestPassiveIconWidget* UProjectRTestHUDWidget::AddPassiveIcon()
{
	auto* Icon = NewObject<UProjectRTestPassiveIconWidget>(this);
	PassiveIcon = Icon;
	return Icon;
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

void UProjectRTestDamageNumberWidget::UseDamageTextLayout()
{
	CastChecked<USizeBox>(WidgetTree->RootWidget)->SetContent(DamageText);
}

void UProjectRTestDamageNumberWidget::SetTestLayoutHeight(float Height)
{
	CastChecked<USizeBox>(WidgetTree->RootWidget)->SetHeightOverride(Height);
}

bool UProjectRTestDamageNumberWidget::Initialize()
{
	// Mapless tests have no player context, so NativeOnInitialized is skipped.
	const bool bNewlyInitialized = Super::Initialize();
	if (bNewlyInitialized)
	{
		CreateTestControls();
		WidgetTree->RootWidget = WidgetTree->ConstructWidget<USizeBox>();
	}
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

void UProjectRTestDamageNumberWidget::SetTestFont(const FSlateFontInfo& Font)
{
	DamageText->SetFont(Font);
}

FSlateFontInfo UProjectRTestDamageNumberWidget::GetDisplayedFont() const
{
	return DamageText->GetFont();
}
#endif
