#include "AbilitySystem/ProjectRSkillModifierComponent.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRSkillModifierAsset.h"
#include "GameplayEffect.h"

UProjectRSkillModifierComponent::UProjectRSkillModifierComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	OwnerID = FGuid::NewGuid();
}

FProjectRSkillModifierHandle UProjectRSkillModifierComponent::AddModifier(const FProjectRSkillModifier& Modifier)
{
	for (const FProjectRSkillStatChange& Change : Modifier.Changes)
	{
		if (!FMath::IsFinite(Change.Add) || !FMath::IsFinite(Change.Ratio))
		{
			UE_LOG(LogProjectRAbility, Warning, TEXT("Skill modifier rejected: non-finite Add or Ratio"));
			return {};
		}
	}
	for (const FProjectRSkillOnHitEffect& Entry : Modifier.OnHitEffects)
	{
		if (!Entry.Effect || !FMath::IsFinite(Entry.Magnitude))
		{
			UE_LOG(LogProjectRAbility, Warning, TEXT("Skill modifier rejected: invalid on-hit effect or non-finite magnitude"));
			return {};
		}
	}
	// Zero marks exhaustion as well as invalid handles; clearing never recycles IDs.
	if (NextID == 0) { return {}; }
	FProjectRSkillModifierHandle Handle;
	Handle.ID = NextID++;
	Handle.OwnerID = OwnerID;
	Modifiers.Add(Handle.ID, Modifier);
	UE_LOG(LogProjectRAbility, Log, TEXT("Skill modifier added: %llu, skill %s"), Handle.ID, *Modifier.TargetSkillID.ToString());
	return Handle;
}

bool UProjectRSkillModifierComponent::RemoveModifier(FProjectRSkillModifierHandle Handle)
{
	if (!Handle.IsValid() || Handle.OwnerID != OwnerID || Modifiers.Remove(Handle.ID) == 0) { return false; }
	UE_LOG(LogProjectRAbility, Log, TEXT("Skill modifier removed: %llu"), Handle.ID);
	return true;
}

FProjectRSkillModifierHandle UProjectRSkillModifierComponent::AddModifierAsset(const UProjectRSkillModifierAsset* Asset)
{
	if (!Asset)
	{
		UE_LOG(LogProjectRAbility, Warning, TEXT("Skill modifier rejected: null modifier asset"));
		return {};
	}
	return AddModifier(Asset->Modifier);
}

TArray<FProjectRSkillOnHitEffect> UProjectRSkillModifierComponent::GetOnHitEffects(FName SkillID) const
{
	TArray<uint64> IDs;
	Modifiers.GetKeys(IDs);
	IDs.Sort();
	TArray<FProjectRSkillOnHitEffect> Result;
	for (uint64 ID : IDs)
	{
		const FProjectRSkillModifier& Modifier = Modifiers.FindChecked(ID);
		if (Modifier.TargetSkillID.IsNone() || Modifier.TargetSkillID == SkillID)
		{
			Result.Append(Modifier.OnHitEffects);
		}
	}
	return Result;
}

void UProjectRSkillModifierComponent::RemoveAllModifiers()
{
	for (const auto& Entry : Modifiers)
	{
		UE_LOG(LogProjectRAbility, Log, TEXT("Skill modifier removed: %llu"), Entry.Key);
	}
	Modifiers.Reset();
}

FProjectRSkillRow UProjectRSkillModifierComponent::GetFinalValues(FName SkillID, const FProjectRSkillRow& Base) const
{
	// Accumulate in double precision before converting the final values to floats.
	double Adds[5] = {};
	double Ratios[5] = {};
	bool bMatched = false;
	for (const auto& Entry : Modifiers)
	{
		const FProjectRSkillModifier& Modifier = Entry.Value;
		if (!Modifier.TargetSkillID.IsNone() && Modifier.TargetSkillID != SkillID) { continue; }
		bMatched = true;
		for (const FProjectRSkillStatChange& Change : Modifier.Changes)
		{
			const uint8 Index = static_cast<uint8>(Change.Stat);
			if (Index >= UE_ARRAY_COUNT(Adds)) { continue; }
			Adds[Index] += Change.Add;
			Ratios[Index] += Change.Ratio;
		}
	}
	if (!bMatched) { return Base; }
	FProjectRSkillRow Result = Base;
	float* Stats[] = {&Result.Damage, &Result.Cooldown, &Result.Range, &Result.Angle, &Result.SizeScale};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Stats); ++Index)
	{
		const double Value = (static_cast<double>(*Stats[Index]) + Adds[Index]) * (1.0 + Ratios[Index]);
		const double Clamped = Index == static_cast<int32>(EProjectRSkillStat::Angle) ? FMath::Clamp(Value, 0.0, 360.0) : FMath::Max(Value, 0.0);
		*Stats[Index] = static_cast<float>(Clamped);
	}
	return Result;
}
