#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "UI/ProjectRHealthBarWidget.h"
#include "UI/ProjectRHUDWidget.h"
#include "UI/ProjectRDamageNumberWidget.h"
#include "UI/ProjectRPassiveIconWidget.h"
#include "UI/ProjectRTimedIconWidget.h"
#include "ProjectRTestWidgets.generated.h"

class UProjectRTestTimedIconWidget;

// Definition-owned asset tag coverage, independent of dynamic spec tags.
UCLASS(NotBlueprintable, Transient)
class UProjectRTestExtraDamageEffect : public UProjectRGameplayEffect_Damage
{
	GENERATED_BODY()

public:
	UProjectRTestExtraDamageEffect();
};

UCLASS(NotBlueprintable, Transient)
class UProjectRTestHealthBarWidget : public UProjectRHealthBarWidget
{
	GENERATED_BODY()

public:
#if WITH_DEV_AUTOMATION_TESTS
	int32 RefreshCount = 0;
	UProjectRTestTimedIconWidget* AddWeakenIcon();
	void TickBar() { NativeTick(FGeometry(), 0.f); }
	void CreateTestControls();
	float GetDisplayedPercent() const;
	FString GetDisplayedText() const;
	void SimulateScreenRemoval();

protected:
	virtual void RefreshHealth() override;
#endif
};

UCLASS(NotBlueprintable, Transient)
class UProjectRTestTimedIconWidget : public UProjectRTimedIconWidget
{
	GENERATED_BODY()

public:
#if WITH_DEV_AUTOMATION_TESTS
	void Configure(FGameplayTag Tag, bool bHide);
	FString ConstructWithLabel(const FText& InLabel);
	float GetDisplayedPercent() const;
	FString GetDisplayedText() const;
#endif
};

UCLASS(NotBlueprintable, Transient)
class UProjectRTestPassiveIconWidget : public UProjectRPassiveIconWidget
{
	GENERATED_BODY()
};

UCLASS(NotBlueprintable, Transient)
class UProjectRTestHUDWidget : public UProjectRHUDWidget
{
	GENERATED_BODY()

public:
#if WITH_DEV_AUTOMATION_TESTS
	void SetTestHealthBar(UProjectRHealthBarWidget* InHealthBar);
	UProjectRTestTimedIconWidget* AddTimedIcon(FGameplayTag Tag, bool bHide);
	UProjectRTestPassiveIconWidget* AddPassiveIcon();
	void TickHUD() { NativeTick(FGeometry(), 0.f); }
	void ConfigureDamageNumbers(bool bWithLayer, bool bWithClass);
	int32 GetDamageNumberCount() const;
	UProjectRDamageNumberWidget* GetDamageNumber(int32 Index) const;
	void AdvanceDamageNumbers(float DeltaSeconds);
	void SetTestStackOffset(const FVector2D& Offset) { StackOffset = Offset; }
	void SetExtraStackOverlap(float Overlap) { ExtraStackOverlap = Overlap; }
#endif
};

UCLASS(NotBlueprintable, Transient)
class UProjectRTestDamageNumberWidget : public UProjectRDamageNumberWidget
{
	GENERATED_BODY()

public:
#if WITH_DEV_AUTOMATION_TESTS
	void CreateTestControls();
	FString GetDisplayedText() const;
	FLinearColor GetDisplayedColor() const;
	void SetTestFont(const FSlateFontInfo& Font);
	FSlateFontInfo GetDisplayedFont() const;
	void SetExtraDamageFontScale(float Scale) { ExtraDamageFontScale = Scale; }
	void SetExtraDamageJitterX(float Jitter) { ExtraDamageJitterX = Jitter; }
	void UseDamageTextLayout();
	void SetTestLayoutHeight(float Height);
	virtual bool Initialize() override;
#endif
};
