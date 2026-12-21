#include "AbilitySystem/Abilities/ProjectRAbility_Skill.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "ProjectRGameplayTags.h"

using namespace ProjectRGameplayTags;

UProjectRAbility_Skill::UProjectRAbility_Skill()
{
	SetAssetTags(FGameplayTagContainer(Ability_Skill));
	ActivationBlockedTags.AddTag(State_Casting);
	ActivationBlockedTags.AddTag(State_Dodge);
	ActivationBlockedTags.AddTag(Status_HitStun);
	CancelAbilitiesWithTag.AddTag(Ability_BasicAttack);
	CancelAbilitiesWithTag.AddTag(Ability_Skill);
}

void UProjectRAbility_Skill::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	if (const FProjectRSkillRow* Row = FindSkillRow())
	{
		ActiveValues = *Row;
	}
	bAiming = true;
	AddDirectTag(State_Aiming);
	UAbilityTask_WaitGameplayEvent* Confirm = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, Event_Input_Confirm, nullptr, false, true);
	Confirm->EventReceived.AddDynamic(this, &UProjectRAbility_Skill::OnConfirm);
	Confirm->ReadyForActivation();
	UAbilityTask_WaitGameplayEvent* Cancel = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, Event_Input_Cancel, nullptr, false, true);
	Cancel->EventReceived.AddDynamic(this, &UProjectRAbility_Skill::OnCancel);
	Cancel->ReadyForActivation();
}

void UProjectRAbility_Skill::ResetRuntimeState()
{
	Super::ResetRuntimeState();
	ActiveValues.Reset();
	bAiming = false;
	bCommitted = false;
}

void UProjectRAbility_Skill::OnConfirm(FGameplayEventData Payload)
{
	if (!bAiming)
	{
		UE_LOG(LogProjectRAbility, Log, TEXT("Confirm ignored while casting %s"), *GetClass()->GetName());
		return;
	}
	if (!CommitAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo))
	{
		EndAbilityWithReason(EProjectRAbilityEndReason::Failed, TEXT("Commit failed"));
		return;
	}
	bCommitted = true;
	bAiming = false;
	// Add the next state first so observers never see an idle gap during this transition.
	AddDirectTag(State_Casting);
	RemoveDirectTag(State_Aiming);
	AddDirectTag(Block_Move);
	FVector Location;
	if (GetEventLocation(Payload, Location))
	{
		FacePoint(Location);
	}
	StartActionPhase(Montage, MontagePlayRate, CastDuration);
}

void UProjectRAbility_Skill::OnCancel(FGameplayEventData Payload)
{
	if (bAiming)
	{
		EndAbilityWithReason(EProjectRAbilityEndReason::Finished, TEXT("Aiming canceled by input"));
	}
	else
	{
		UE_LOG(LogProjectRAbility, Log, TEXT("Cancel ignored while casting %s"), *GetClass()->GetName());
	}
}

const FProjectRSkillRow* UProjectRAbility_Skill::FindSkillRow() const
{
	const UDataTable* Table = SkillRow.DataTable;
	if (!Table && SkillRow.RowName.IsNone()) { return nullptr; }
	const FProjectRSkillRow* Row = nullptr;
	if (Table && Table->GetRowStruct() && Table->GetRowStruct()->IsChildOf(FProjectRSkillRow::StaticStruct()))
	{
		Row = Table->FindRow<FProjectRSkillRow>(SkillRow.RowName, TEXT("Skill"), false);
	}
	if (!Row && !bSkillRowWarningLogged)
	{
		UE_LOG(LogProjectRAbility, Warning, TEXT("Skill row on %s: missing table, incompatible row struct or missing row '%s'"), *GetName(), *SkillRow.RowName.ToString());
		bSkillRowWarningLogged = true;
	}
	return Row;
}

float UProjectRAbility_Skill::GetCooldownDuration() const
{
	// Ended instances retain their snapshot until reset; pre-activation checks need today's table.
	if (IsActive())
	{
		const FProjectRSkillRow* Values = GetActiveValues();
		return Values ? Values->Cooldown : Super::GetCooldownDuration();
	}
	const FProjectRSkillRow* Row = FindSkillRow();
	return Row ? Row->Cooldown : Super::GetCooldownDuration();
}
