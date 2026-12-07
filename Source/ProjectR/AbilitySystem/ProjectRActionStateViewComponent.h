#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ProjectRActionStateViewComponent.generated.h"

class UAbilitySystemComponent;

UENUM(BlueprintType)
enum class EProjectRActionState : uint8 { None, BasicAttack, Aiming, Casting, Dodge };

UCLASS(ClassGroup=(Abilities), meta=(BlueprintSpawnableComponent))
class PROJECTR_API UProjectRActionStateViewComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UProjectRActionStateViewComponent();

	UFUNCTION(BlueprintPure, Category="Abilities")
	EProjectRActionState GetActionState() const;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(EditAnywhere, Category="Debug")
	bool bShowDebug = true;

private:
	UAbilitySystemComponent* GetOwnerASC() const;
	bool bHadOverlap = false;
};
