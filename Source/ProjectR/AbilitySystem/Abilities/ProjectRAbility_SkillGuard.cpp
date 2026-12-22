#include "AbilitySystem/Abilities/ProjectRAbility_SkillGuard.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_ShieldRaise.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Animation/AnimMontage.h"
#include "Engine/World.h"
#include "TimerManager.h"

UProjectRAbility_SkillGuard::UProjectRAbility_SkillGuard()
{
	bCastOnActivate = true;
	GuardEffect = UProjectRGameplayEffect_ShieldRaise::StaticClass();
}

void UProjectRAbility_SkillGuard::OnCastConfirmed()
{
	if (GuardEffect)
	{
		const FGameplayEffectSpecHandle Spec = MakeOutgoingGameplayEffectSpec(GuardEffect, GetAbilityLevel());
		if (Spec.IsValid())
		{
			ActiveGuardEffect = ApplyGameplayEffectSpecToOwner(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, Spec);
		}
	}
	// This timer is the only normal finish condition, independent of montage length or CastDuration.
	GetWorld()->GetTimerManager().SetTimer(GuardTimer, this, &UProjectRAbility_SkillGuard::OnGuardDurationElapsed,
		FMath::Max(GuardDuration, 0.01f), false);
	UE_LOG(LogProjectRAbility, Log, TEXT("Shield Raise start: duration %g"), GuardDuration);
}

void UProjectRAbility_SkillGuard::StartCastActionPhase()
{
	if (Montage && GetActorInfo().GetAnimInstance())
	{
		ActiveGuardMontage = Montage;
		GuardMontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
			this, NAME_None, Montage, FMath::Max(MontagePlayRate, 0.01f), NAME_None, true);
		// No completion, blend-out or interruption callback may shorten the guard duration.
		GuardMontageTask->ReadyForActivation();
	}
}

void UProjectRAbility_SkillGuard::OnGuardDurationElapsed()
{
	if (IsActive())
	{
		EndAbilityWithReason(EProjectRAbilityEndReason::Finished, TEXT("Shield Raise duration elapsed"));
	}
}

void UProjectRAbility_SkillGuard::ClearGuardRuntime()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(GuardTimer);
	}
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		if (ActiveGuardEffect.IsValid())
		{
			ASC->RemoveActiveGameplayEffect(ActiveGuardEffect);
		}
		// Stop only our own playback; a replacement ability may already own the ASC montage.
		if (ActiveGuardMontage && ASC->GetAnimatingAbility() == this && ASC->GetCurrentMontage() == ActiveGuardMontage)
		{
			ASC->CurrentMontageStop(ActiveGuardMontage->BlendOut.GetBlendTime());
		}
	}
	ActiveGuardEffect.Invalidate();
	ActiveGuardMontage = nullptr;
	if (GuardMontageTask)
	{
		GuardMontageTask->EndTask();
		GuardMontageTask = nullptr;
	}
}

void UProjectRAbility_SkillGuard::ResetRuntimeState()
{
	ClearGuardRuntime();
	Super::ResetRuntimeState();
}

void UProjectRAbility_SkillGuard::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (IsEndAbilityValid(Handle, ActorInfo) && ScopeLockCount == 0)
	{
		ClearGuardRuntime();
	}
	// The shared end path logs the class, end reason and duration/cancellation detail.
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
