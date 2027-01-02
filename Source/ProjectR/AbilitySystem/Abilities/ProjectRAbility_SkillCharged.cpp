#include "AbilitySystem/Abilities/ProjectRAbility_SkillCharged.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "ProjectRGameplayTags.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

using namespace ProjectRGameplayTags;

void UProjectRAbility_SkillCharged::ResetRuntimeState()
{
	Super::ResetRuntimeState();
	LastAim.Reset();
	StageIndex = 0;
	bReleased = false;
}

float UProjectRAbility_SkillCharged::HeldSeconds() const
{
	return FMath::Clamp(static_cast<float>(GetWorld()->GetTimeSeconds() - ChargeStart), 0.f, MaxHoldTime);
}

float UProjectRAbility_SkillCharged::GetChargeRatio() const
{
	if (!bCharging || StageTimes.IsEmpty()) { return 0.f; }
	return StageTimes.Last() > 0.f ? FMath::Min(1.f, HeldSeconds() / StageTimes.Last()) : 1.f;
}

void UProjectRAbility_SkillCharged::HandleConfirm(const FGameplayEventData& Payload)
{
	if (StageTimes.IsEmpty()) { Super::HandleConfirm(Payload); return; }
	if (bCharging || bReleased) { return; }
	bCharging = true;
	ChargeStart = GetWorld()->GetTimeSeconds();
	FVector Location;
	if (GetEventLocation(Payload, Location)) { LastAim = Location; }
	if (bSuperArmorWhileCharging) { AddDirectTag(Status_SuperArmor); }
	AddDirectTag(Block_Move);
	if (bCommitOnChargeStart && !CommitSkill()) { return; }

	auto* Release = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, Event_Input_AttackReleased, nullptr, true, true);
	Release->EventReceived.AddDynamic(this, &UProjectRAbility_SkillCharged::OnRelease);
	Release->ReadyForActivation();
	if (ChargeMontage && GetActorInfo().GetAnimInstance())
	{
		GetActorInfo().GetAnimInstance()->Montage_Play(ChargeMontage);
	}
	NotifyStage();
	UpdateCharge();
}

void UProjectRAbility_SkillCharged::NotifyStage()
{
	const ACharacter* Character = Cast<ACharacter>(GetAvatarActorFromActorInfo());
	if (StageVfx && Character && Character->GetMesh())
	{
		UNiagaraFunctionLibrary::SpawnSystemAttached(StageVfx, Character->GetMesh(), StageVfxSocket,
			FVector::ZeroVector, FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, true);
	}
	if (StageSound && Character)
	{
		UGameplayStatics::PlaySoundAtLocation(this, StageSound, Character->GetActorLocation(), 1.f, 1.f + StagePitchStep * StageIndex);
	}
	OnChargeStageReached(StageIndex);
}

void UProjectRAbility_SkillCharged::AdvanceStages(float Elapsed)
{
	// A hitch can cross multiple thresholds before the next timer or release.
	while (bCharging && StageTimes.IsValidIndex(StageIndex) && Elapsed >= StageTimes[StageIndex])
	{
		++StageIndex;
		NotifyStage();
	}
}

void UProjectRAbility_SkillCharged::UpdateCharge()
{
	if (!bCharging) { return; }
	const TOptional<FVector> Live = GetLiveAimLocation();
	if (Live.IsSet()) { LastAim = Live; }
	if (LastAim.IsSet()) { FacePoint(*LastAim); }
	const float Elapsed = HeldSeconds();
	if (Elapsed >= MaxHoldTime) { OnRelease(FGameplayEventData()); return; }
	AdvanceStages(Elapsed);
	if (bCharging)
	{
		ChargeTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(this, &UProjectRAbility_SkillCharged::UpdateCharge);
	}
}

void UProjectRAbility_SkillCharged::OnRelease(FGameplayEventData Payload)
{
	if (!bCharging || bReleased) { return; }
	bReleased = true;
	AdvanceStages(HeldSeconds());
	if (!bCharging) { return; }
	StopCharging();
	// Direct tags are idempotent. Keep armor and the default movement block across the transition.
	if (CastMoveSpeedRate > 0.f) { RemoveDirectTag(Block_Move); }
	if (IsActive()) { ConfirmCast(&Payload, LastAim); }
}

void UProjectRAbility_SkillCharged::StopCharging()
{
	if (!bCharging) { return; }
	bCharging = false;
	if (UWorld* World = GetWorld()) { World->GetTimerManager().ClearTimer(ChargeTimer); }
	if (ChargeMontage && GetActorInfo().GetAnimInstance())
	{
		GetActorInfo().GetAnimInstance()->Montage_Stop(0.1f, ChargeMontage);
	}
}

void UProjectRAbility_SkillCharged::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (IsEndAbilityValid(Handle, ActorInfo) && ScopeLockCount == 0) { StopCharging(); }
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
