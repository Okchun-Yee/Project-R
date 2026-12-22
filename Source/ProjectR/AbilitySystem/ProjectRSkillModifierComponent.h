#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AbilitySystem/ProjectRSkillData.h"
#include "ProjectRSkillModifierComponent.generated.h"

class UGameplayEffect;
class UProjectRSkillModifierAsset;

USTRUCT(BlueprintType)
struct PROJECTR_API FProjectRSkillOnHitEffect
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TSubclassOf<UGameplayEffect> Effect;
	// SetByCaller_Damage magnitude read by UProjectRGameplayEffect_Damage; other effects may ignore it.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float Magnitude = 0.f;
};

UENUM(BlueprintType)
enum class EProjectRSkillStat : uint8 { Damage, Cooldown, Range, Angle, SizeScale };

USTRUCT(BlueprintType)
struct PROJECTR_API FProjectRSkillStatChange
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	EProjectRSkillStat Stat = EProjectRSkillStat::Damage;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float Add = 0.f;
	// 0.2 means +20%; ratios of all matching modifiers are summed before multiplying.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float Ratio = 0.f;
};

USTRUCT(BlueprintType)
struct PROJECTR_API FProjectRSkillModifier
{
	GENERATED_BODY()

	// Skill row name, for example Knight_E; None targets every skill.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName TargetSkillID = NAME_None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FProjectRSkillStatChange> Changes;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FProjectRSkillOnHitEffect> OnHitEffects;
};

struct PROJECTR_API FProjectRSkillModifierHandle
{
	bool IsValid() const { return ID != 0; }
	bool operator==(const FProjectRSkillModifierHandle& Other) const { return ID == Other.ID && OwnerID == Other.OwnerID; }

private:
	friend class UProjectRSkillModifierComponent;
	uint64 ID = 0;
	FGuid OwnerID;
};

UCLASS(ClassGroup=(Abilities), meta=(BlueprintSpawnableComponent))
class PROJECTR_API UProjectRSkillModifierComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UProjectRSkillModifierComponent();
	FProjectRSkillModifierHandle AddModifier(const FProjectRSkillModifier& Modifier);
	FProjectRSkillModifierHandle AddModifierAsset(const UProjectRSkillModifierAsset* Asset);
	TArray<FProjectRSkillOnHitEffect> GetOnHitEffects(FName SkillID) const;
	bool RemoveModifier(FProjectRSkillModifierHandle Handle);
	void RemoveAllModifiers();
	FProjectRSkillRow GetFinalValues(FName SkillID, const FProjectRSkillRow& Base) const;

private:
	UPROPERTY(Transient)
	TMap<uint64, FProjectRSkillModifier> Modifiers;
	uint64 NextID = 1;
	FGuid OwnerID;
};
