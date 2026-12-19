#pragma once

#include "CoreMinimal.h"
#include "UI/ProjectRHealthBarWidget.h"
#include "UI/ProjectRHUDWidget.h"
#include "UI/ProjectRDamageNumberWidget.h"
#include "ProjectRTestWidgets.generated.h"

UCLASS(NotBlueprintable, Transient)
class UProjectRTestHealthBarWidget : public UProjectRHealthBarWidget
{
	GENERATED_BODY()

public:
#if WITH_DEV_AUTOMATION_TESTS
	int32 RefreshCount = 0;
	void CreateTestControls();
	float GetDisplayedPercent() const;
	FString GetDisplayedText() const;
	void SimulateScreenRemoval();

protected:
	virtual void RefreshHealth() override;
#endif
};

UCLASS(NotBlueprintable, Transient)
class UProjectRTestHUDWidget : public UProjectRHUDWidget
{
	GENERATED_BODY()

public:
#if WITH_DEV_AUTOMATION_TESTS
	void SetTestHealthBar(UProjectRHealthBarWidget* InHealthBar);
	void ConfigureDamageNumbers(bool bWithLayer, bool bWithClass);
	int32 GetDamageNumberCount() const;
	UProjectRDamageNumberWidget* GetDamageNumber(int32 Index) const;
	void AdvanceDamageNumbers(float DeltaSeconds);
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
	virtual bool Initialize() override;
#endif
};
