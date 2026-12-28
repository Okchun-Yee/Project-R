#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "ProjectRCharacterData.generated.h"

class UAnimInstance;
class UAnimMontage;
class UProjectRAbilitySet;
class USkeletalMesh;
class UStaticMesh;

USTRUCT()
struct PROJECTR_API FProjectRCharacterWeapon
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly)
	TObjectPtr<UStaticMesh> Mesh;

	UPROPERTY(EditDefaultsOnly)
	FName Socket = TEXT("WeaponSocket_R");

	UPROPERTY(EditDefaultsOnly)
	FTransform RelativeTransform = FTransform::Identity;
};

UCLASS()
class PROJECTR_API UProjectRCharacterData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, Category="Character")
	FName CharacterID;

	UPROPERTY(EditDefaultsOnly, Category="Character")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, Category="Attributes", meta=(ClampMin="1"))
	float MaxHealth = 100.f;

	UPROPERTY(EditDefaultsOnly, Category="Movement", meta=(ClampMin="0.01"))
	float MoveSpeedRate = 1.f;

	UPROPERTY(EditDefaultsOnly, Category="Appearance")
	TObjectPtr<USkeletalMesh> Mesh;

	UPROPERTY(EditDefaultsOnly, Category="Appearance")
	TSubclassOf<UAnimInstance> AnimClass;

	UPROPERTY(EditDefaultsOnly, Category="Appearance")
	TArray<FProjectRCharacterWeapon> Weapons;

	UPROPERTY(EditDefaultsOnly, Category="Abilities")
	TObjectPtr<UProjectRAbilitySet> AbilitySet;

	UPROPERTY(EditDefaultsOnly, Category="Feedback")
	TObjectPtr<UAnimMontage> DeathMontage;
};
