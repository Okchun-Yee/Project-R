#include "AbilitySystem/Abilities/ProjectRAbility_Dodge.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "ProjectR.h"
#include "ProjectRGameplayTags.h"

using namespace ProjectRGameplayTags;

UProjectRAbility_Dodge::UProjectRAbility_Dodge()
{
	SetAssetTags(FGameplayTagContainer(Ability_Dodge));
	ActivationBlockedTags.AddTag(State_Dodge);
	ActivationBlockedTags.AddTag(Status_HitStun);
	CancelAbilitiesWithTag.AddTag(Ability_BasicAttack);
	CancelAbilitiesWithTag.AddTag(Ability_Skill);
	ActivationOwnedTags.AddTag(State_Dodge);
	ActivationOwnedTags.AddTag(Block_Move);
	CooldownDuration = 5.f;
	CooldownTag = Cooldown_Dodge;
}

void UProjectRAbility_Dodge::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	// Commit at activation so cooldown time includes the action phase, even if canceled.
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbilityWithReason(EProjectRAbilityEndReason::Failed, TEXT("Dodge commit failed"));
		return;
	}

	AActor* Avatar = GetAvatarActorFromActorInfo();
	if (Avatar)
	{
		FVector Direction = Avatar->GetActorForwardVector();
		const FGameplayAbilityTargetDataHandle& Targets = GetActivationEventData().TargetData;
		for (int32 Index = 0; Index < Targets.Num(); ++Index)
		{
			const FGameplayAbilityTargetData* Target = Targets.Get(Index);
			if (Target && Target->GetScriptStruct()->IsChildOf(FGameplayAbilityTargetData_LocationInfo::StaticStruct()))
			{
				const auto* LocationInfo = static_cast<const FGameplayAbilityTargetData_LocationInfo*>(Target);
				FVector Offset = LocationInfo->TargetLocation.GetTargetingTransform().GetLocation() - Avatar->GetActorLocation();
				Offset.Z = 0.f;
				if (Offset.Normalize()) { Direction = Offset; }
				break;
			}
		}
		FRotator Facing = Avatar->GetActorRotation();
		Facing.Yaw = Direction.Rotation().Yaw;
		Avatar->SetActorRotation(Facing);

		if (Cast<UCharacterMovementComponent>(ActorInfo->MovementComponent.Get()))
		{
			const float MoveDuration = FMath::Max(DodgeMoveDuration, 0.01f);
			MovementTask = UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(
				this, NAME_None, Direction, DodgeDistance / MoveDuration, MoveDuration, false, nullptr,
				ERootMotionFinishVelocityMode::SetVelocity, FVector::ZeroVector, 0.f, false);
			if (MovementTask)
			{
				MovementTask->OnFinish.AddDynamic(this, &UProjectRAbility_Dodge::OnMovementFinished);
				MovementTask->ReadyForActivation();
			}
		}
		else
		{
			UE_LOG(LogProjectR, Verbose, TEXT("Dodge has no CharacterMovementComponent; skipping movement"));
		}
	}
	StartActionPhase(Montage, MontagePlayRate, DodgeDuration);
}

void UProjectRAbility_Dodge::OnActionPhaseFinished()
{
	// Blend-out can precede root motion completion; ending now would remove its source.
	bActionPhaseFinished = true;
	if (!MovementTask)
	{
		Super::OnActionPhaseFinished();
	}
}

void UProjectRAbility_Dodge::OnMovementFinished()
{
	MovementTask = nullptr;
	if (IsActive() && bActionPhaseFinished)
	{
		Super::OnActionPhaseFinished();
	}
}

void UProjectRAbility_Dodge::ResetRuntimeState()
{
	Super::ResetRuntimeState();
	MovementTask = nullptr;
	bActionPhaseFinished = false;
}
