#include "UI/ProjectRHUD.h"
#include "AbilitySystemGlobals.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "ProjectR.h"
#include "UI/ProjectRHUDWidget.h"

void AProjectRHUD::ShowDamageNumber(const AActor* DamagedActor, const FVector& WorldLocation, float Damage, bool bPlayerDamaged, bool bExtraDamage)
{
	if (HUDWidget) { HUDWidget->ShowDamageNumber(DamagedActor, WorldLocation, Damage, bPlayerDamaged, bExtraDamage); }
}

void AProjectRHUD::BeginPlay()
{
	Super::BeginPlay();
	if (!HUDWidgetClass)
	{
		UE_LOG(LogProjectR, Warning, TEXT("No HUD widget class on %s"), *GetName());
		return;
	}
	APlayerController* OwningPlayerController = GetOwningPlayerController();
	if (!OwningPlayerController) { return; }
	HUDWidget = CreateWidget<UProjectRHUDWidget>(OwningPlayerController, HUDWidgetClass);
	if (!HUDWidget) { return; }
	HUDWidget->AddToViewport();
	BoundPlayerController = OwningPlayerController;
	OwningPlayerController->OnPossessedPawnChanged.AddDynamic(this, &AProjectRHUD::HandlePossessedPawnChanged);
	HandlePossessedPawnChanged(nullptr, OwningPlayerController->GetPawn());
}

void AProjectRHUD::HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	if (HUDWidget)
	{
		HUDWidget->SetPlayerAbilitySystem(NewPawn ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(NewPawn) : nullptr);
	}
}

void AProjectRHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (APlayerController* PreviousPlayerController = BoundPlayerController.Get())
	{
		PreviousPlayerController->OnPossessedPawnChanged.RemoveDynamic(this, &AProjectRHUD::HandlePossessedPawnChanged);
	}
	BoundPlayerController.Reset();
	if (HUDWidget)
	{
		HUDWidget->SetPlayerAbilitySystem(nullptr);
		HUDWidget->RemoveFromParent();
		HUDWidget = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}
