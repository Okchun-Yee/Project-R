#include "AbilitySystem/ProjectRGameplayAbility.h"
#include "GenericTeamAgentInterface.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "AbilitySystemGlobals.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Cooldown.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "Animation/AnimMontage.h"
#include "ProjectRGameplayTags.h"
#include "Combat/ProjectRHitFeedback.h"
#include "Combat/ProjectRHitFeedbackComponent.h"
#include "Engine/HitResult.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "ProjectRCharacterBase.h"

using namespace ProjectRGameplayTags;

bool UProjectRGameplayAbility::IsHostile(const AActor* Target) const
{
	if (!IsValid(Target)) { return false; }
	const IGenericTeamAgentInterface* SourceTeam = Cast<IGenericTeamAgentInterface>(GetAvatarActorFromActorInfo());
	const IGenericTeamAgentInterface* TargetTeam = Cast<IGenericTeamAgentInterface>(Target);
	return SourceTeam && TargetTeam && SourceTeam->GetGenericTeamId() != FGenericTeamId::NoTeam
		&& TargetTeam->GetGenericTeamId() != FGenericTeamId::NoTeam
		&& SourceTeam->GetGenericTeamId() != TargetTeam->GetGenericTeamId();
}

bool UProjectRGameplayAbility::IsDead(AActor* Target) const
{
	const UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
	return TargetASC && TargetASC->HasMatchingGameplayTag(State_Dead);
}

void UProjectRGameplayAbility::FacePoint(const FVector& Point)
{
	if (AActor* Avatar = GetAvatarActorFromActorInfo())
	{
		FVector Offset = Point - Avatar->GetActorLocation();
		Offset.Z = 0.f;
		if (!Offset.IsNearlyZero())
		{
			FRotator Facing = Avatar->GetActorRotation();
			Facing.Yaw = Offset.Rotation().Yaw;
			Avatar->SetActorRotation(Facing);
		}
	}
}

bool UProjectRGameplayAbility::GetEventLocation(const FGameplayEventData& Payload, FVector& OutLocation)
{
	for (int32 Index = 0; Index < Payload.TargetData.Num(); ++Index)
	{
		const FGameplayAbilityTargetData* Data = Payload.TargetData.Get(Index);
		if (Data && Data->GetScriptStruct()->IsChildOf(FGameplayAbilityTargetData_LocationInfo::StaticStruct()))
		{
			const auto* Location = static_cast<const FGameplayAbilityTargetData_LocationInfo*>(Data);
			OutLocation = Location->TargetLocation.GetTargetingTransform().GetLocation();
			return true;
		}
	}
	return false;
}

TArray<AActor*> UProjectRGameplayAbility::ApplyDamageToHits(TConstArrayView<FHitResult> Hits, float DamageAmount, bool bPlayHitStop)
{
	AActor* Avatar = GetAvatarActorFromActorInfo();
	// A multi sweep reports components, so two colliders on one actor can yield two hits.
	TSet<AActor*> HitActors;
	TArray<FHitResult> DamagedHits;
	TArray<AActor*> DamagedActors;
	FGameplayEffectSpecHandle DamageSpec;
	for (const FHitResult& Hit : Hits)
	{
		AActor* Target = Hit.GetActor();
		if (!IsValid(Target) || HitActors.Contains(Target))
		{
			continue;
		}
		HitActors.Add(Target);
		if (!IsHostile(Target) || IsDead(Target))
		{
			continue;
		}
		UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
		if (!TargetASC)
		{
			continue;
		}
		// Reuse one source-context spec across targets; target requirements stay in the GE.
		if (!DamageSpec.IsValid())
		{
			DamageSpec = MakeOutgoingGameplayEffectSpec(UProjectRGameplayEffect_Damage::StaticClass(), GetAbilityLevel());
			if (!DamageSpec.IsValid())
			{
				break;
			}
			DamageSpec.Data->SetSetByCallerMagnitude(SetByCaller_Damage, DamageAmount);
		}
		// An instant effect blocked by the GE's target tag requirements returns a handle that was not applied.
		const FActiveGameplayEffectHandle Applied = GetAbilitySystemComponentFromActorInfo()->ApplyGameplayEffectSpecToTarget(*DamageSpec.Data.Get(), TargetASC);
		if (Applied.WasSuccessfullyApplied())
		{
			DamagedActors.Add(Target);
			if (Cast<AProjectRCharacterBase>(Target))
			{
				DamagedHits.Add(Hit);
			}
		}
		const FString Result = Applied.WasSuccessfullyApplied() ? FString(TEXT("applied"))
			: FString::Printf(TEXT("ignored (%s)"), TargetASC->HasMatchingGameplayTag(State_Dodge) ? TEXT("Dodge")
				: TargetASC->HasMatchingGameplayTag(Status_Invincible) ? TEXT("Invincible") : TEXT("other"));
		UE_LOG(LogProjectRAbility, Log, TEXT("%s hit %s: damage %g %s"), *Avatar->GetName(), *Target->GetName(), DamageAmount, *Result);
	}
	PlayHitFeedback(DamagedHits, bPlayHitStop);
	return DamagedActors;
}

const FProjectRHitFeedbackRow* UProjectRGameplayAbility::FindHitFeedback(FName& OutRowName)
{
	OutRowName = NAME_None;
	const UDataTable* Table = HitFeedback.DataTable;
	if (!Table || !Table->GetRowStruct() || !Table->GetRowStruct()->IsChildOf(FProjectRHitFeedbackRow::StaticStruct()))
	{
		if (!bHitFeedbackWarningLogged)
		{
			UE_LOG(LogProjectRFeedback, Warning, TEXT("Hit feedback on %s: missing table or incompatible row struct"), *GetName());
			bHitFeedbackWarningLogged = true;
		}
		return nullptr;
	}
	OutRowName = HitFeedback.RowName;
	const FProjectRHitFeedbackRow* Row = OutRowName.IsNone() ? nullptr : Table->FindRow<FProjectRHitFeedbackRow>(OutRowName, TEXT("HitFeedback"), false);
	if (!Row)
	{
		const APawn* AvatarPawn = Cast<APawn>(GetAvatarActorFromActorInfo());
		const AController* AvatarController = AvatarPawn ? AvatarPawn->GetController() : nullptr;
		OutRowName = AvatarController && AvatarController->IsPlayerController() ? ProjectRHitFeedback::Light : ProjectRHitFeedback::EnemyLight;
		if (!bHitFeedbackWarningLogged)
		{
			UE_LOG(LogProjectRFeedback, Warning, TEXT("Hit feedback on %s: row '%s' missing; using '%s'"), *GetName(), *HitFeedback.RowName.ToString(), *OutRowName.ToString());
			bHitFeedbackWarningLogged = true;
		}
		Row = Table->FindRow<FProjectRHitFeedbackRow>(OutRowName, TEXT("HitFeedback"), false);
	}
	return Row;
}

void UProjectRGameplayAbility::PlayHitFeedback(TConstArrayView<FHitResult> DamagedHits, bool bPlayHitStop)
{
	if (DamagedHits.IsEmpty()) { return; }
	FName Grade;
	const FProjectRHitFeedbackRow* Row = FindHitFeedback(Grade);
	if (!Row) { return; }
	FProjectRHitFeedbackRow LocalFeedback;
	if (!bPlayHitStop)
	{
		LocalFeedback = *Row;
		LocalFeedback.HitStopTime = 0.f;
		Row = &LocalFeedback;
	}
	const AActor* Avatar = GetAvatarActorFromActorInfo();
	int32 TargetCount = 0;
	FVector SoundLocation = FVector::ZeroVector;
	for (const FHitResult& Hit : DamagedHits)
	{
		AProjectRCharacterBase* Target = Cast<AProjectRCharacterBase>(Hit.GetActor());
		if (IsValid(Target))
		{
			if (TargetCount == 0)
			{
				SoundLocation = Target->GetActorLocation();
			}
			Target->ReceiveHitFeedback(*Row, Avatar, Hit);
			++TargetCount;
		}
	}
	if (IsActive() && Row->HitStopTime > 0.f)
	{
		if (const AProjectRCharacterBase* AvatarCharacter = Cast<AProjectRCharacterBase>(Avatar))
		{
			AvatarCharacter->GetHitFeedbackComponent()->StartHitStop(Row->HitStopTime);
			bStartedAttackerHitStop = true;
		}
	}
	if (TargetCount > 0 && Row->HitSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, Row->HitSound.Get(), SoundLocation);
		UE_LOG(LogProjectRFeedback, Verbose, TEXT("Hit sound on %s: sound %s, location %s"),
			*GetNameSafe(Avatar), *GetNameSafe(Row->HitSound.Get()), *SoundLocation.ToString());
	}
	UE_LOG(LogProjectRFeedback, Log, TEXT("%s hit feedback: grade %s, targets %d"), *GetNameSafe(Avatar), *Grade.ToString(), TargetCount);
}

UProjectRGameplayAbility::UProjectRGameplayAbility()
{
	ActivationBlockedTags.AddTag(ProjectRGameplayTags::State_Dead);
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	// CooldownGameplayEffectClass stays empty: the engine validator requires static granted tags,
	// but cooldown tags are added per spec in ApplyCooldown.
}

float UProjectRGameplayAbility::GetCooldownDuration() const
{
	return CooldownDuration;
}

const FGameplayTagContainer* UProjectRGameplayAbility::GetCooldownTags() const
{
	CooldownTags.Reset();
	if (GetCooldownDuration() > 0.f && CooldownTag.IsValid())
	{
		CooldownTags.AddTag(CooldownTag);
	}
	return &CooldownTags;
}

bool UProjectRGameplayAbility::CheckCooldown(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags) const
{
	return GetCooldownDuration() <= 0.f || !CooldownTag.IsValid() || Super::CheckCooldown(Handle, ActorInfo, OptionalRelevantTags);
}

void UProjectRGameplayAbility::ApplyCooldown(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) const
{
	if (GetCooldownDuration() <= 0.f || !CooldownTag.IsValid())
	{
		return;
	}
	FGameplayEffectSpecHandle Spec = MakeOutgoingGameplayEffectSpec(Handle, ActorInfo, ActivationInfo, UProjectRGameplayEffect_Cooldown::StaticClass(), GetAbilityLevel(Handle, ActorInfo));
	if (Spec.IsValid())
	{
		// SetByCaller lets one effect use each ability's configured duration.
		Spec.Data->SetSetByCallerMagnitude(ProjectRGameplayTags::SetByCaller_Cooldown, GetCooldownDuration());
		// Grant the ability-specific blocking tag for this spec's lifetime only.
		Spec.Data->DynamicGrantedTags.AddTag(CooldownTag);
		ApplyGameplayEffectSpecToOwner(Handle, ActorInfo, ActivationInfo, Spec);
	}
}

void UProjectRGameplayAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	ResetRuntimeState();
	if (TriggerEventData)
	{
		ActivationEventData = *TriggerEventData;
	}
	UE_LOG(LogProjectRAbility, Log, TEXT("Activate %s"), *GetClass()->GetName());
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
}

void UProjectRGameplayAbility::AddDirectTag(FGameplayTag Tag)
{
	if (!DirectTags.HasTagExact(Tag))
	{
		GetAbilitySystemComponentFromActorInfo()->AddLooseGameplayTag(Tag);
		DirectTags.AddTag(Tag);
	}
}

void UProjectRGameplayAbility::RemoveDirectTag(FGameplayTag Tag)
{
	if (DirectTags.HasTagExact(Tag))
	{
		GetAbilitySystemComponentFromActorInfo()->RemoveLooseGameplayTag(Tag);
		DirectTags.RemoveTag(Tag);
	}
}

void UProjectRGameplayAbility::EndAbilityWithReason(EProjectRAbilityEndReason Reason, const TCHAR* Detail)
{
	RequestedEndReason = Reason;
	EndDetail = Detail;
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, Reason != EProjectRAbilityEndReason::Finished);
}

void UProjectRGameplayAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	// Super defers ends under a scope lock; clean up and log only the call that really ends.
	if (IsEndAbilityValid(Handle, ActorInfo) && ScopeLockCount == 0)
	{
		bActionPhaseRunning = false;
		ActionPhaseMontage = nullptr;
		const EProjectRAbilityEndReason Reason = RequestedEndReason.Get(bWasCancelled ? EProjectRAbilityEndReason::Canceled : EProjectRAbilityEndReason::Finished);
		const TCHAR* ReasonText = Reason == EProjectRAbilityEndReason::Failed ? TEXT("Failed") : Reason == EProjectRAbilityEndReason::Canceled ? TEXT("Canceled") : TEXT("Finished");
		UE_LOG(LogProjectRAbility, Log, TEXT("End %s (%s): %s"), *GetClass()->GetName(), ReasonText, EndDetail.IsEmpty() ? TEXT("External end") : *EndDetail);
		if (Reason == EProjectRAbilityEndReason::Failed)
		{
			UE_LOG(LogProjectRAbility, Warning, TEXT("Ability failed %s: %s"), *GetClass()->GetName(), *EndDetail);
		}
		if (bStartedAttackerHitStop)
		{
			if (const AProjectRCharacterBase* AvatarCharacter = Cast<AProjectRCharacterBase>(GetAvatarActorFromActorInfo()))
			{
				AvatarCharacter->GetHitFeedbackComponent()->StopHitStop();
			}
			bStartedAttackerHitStop = false;
		}
		// Loose tags are not engine-owned. Remove them before Super broadcasts OnAbilityEnded.
		const FGameplayTagContainer TagsToRemove = DirectTags;
		for (const FGameplayTag Tag : TagsToRemove)
		{
			RemoveDirectTag(Tag);
		}
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UProjectRGameplayAbility::ResetRuntimeState()
{
	bStartedAttackerHitStop = false;
	bActionPhaseRunning = false;
	ActionPhaseMontage = nullptr;
	ActivationEventData = FGameplayEventData();
	RequestedEndReason.Reset();
	EndDetail.Reset();
}

void UProjectRGameplayAbility::CancelAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateCancelAbility)
{
	// GAS broadcasts cancellation before marking the ability inactive. Suppress task callbacks
	// here so stopping its montage cannot recursively end an externally canceled ability.
	if (CanBeCanceled() && ScopeLockCount == 0)
	{
		bActionPhaseRunning = false;
		ActionPhaseMontage = nullptr;
	}
	Super::CancelAbility(Handle, ActorInfo, ActivationInfo, bReplicateCancelAbility);
}

void UProjectRGameplayAbility::StartActionPhase(UAnimMontage* Montage, float PlayRate, float FallbackDuration)
{
	const bool bPlayMontage = Montage && GetActorInfo().GetAnimInstance();
	ActionPhaseMontage = bPlayMontage ? Montage : nullptr;
	bActionPhaseRunning = true;
	for (const FGameplayTag Tag : {FGameplayTag(ProjectRGameplayTags::Event_Montage_HitWindowBegin), FGameplayTag(ProjectRGameplayTags::Event_Montage_HitWindowEnd)})
	{
		UAbilityTask_WaitGameplayEvent* Event = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, Tag, nullptr, false, true);
		Event->EventReceived.AddDynamic(this, &UProjectRGameplayAbility::OnHitWindowEvent);
		Event->ReadyForActivation();
	}

	const float Rate = FMath::Max(PlayRate, 0.01f);
	const float Duration = bPlayMontage ? Montage->GetPlayLength() / Rate : FallbackDuration;
	if (Montage && !bPlayMontage)
	{
		UE_LOG(LogProjectRAbility, Log, TEXT("%s has no anim instance; using fallback timer"), *GetClass()->GetName());
	}
	UAbilityTask_WaitDelay* Safety = UAbilityTask_WaitDelay::WaitDelay(this, Duration + 1.0f);
	Safety->OnFinish.AddDynamic(this, &UProjectRGameplayAbility::OnActionSafetyNet);
	Safety->ReadyForActivation();

	if (bPlayMontage)
	{
		UAbilityTask_PlayMontageAndWait* Phase = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this, NAME_None, Montage, Rate, NAME_None, true);
		// Release the action on blend-out so the next input can start during the visual blend.
		Phase->OnBlendOut.AddDynamic(this, &UProjectRGameplayAbility::HandleActionPhaseFinished);
		Phase->OnCompleted.AddDynamic(this, &UProjectRGameplayAbility::HandleActionPhaseFinished);
		Phase->OnInterrupted.AddDynamic(this, &UProjectRGameplayAbility::OnActionMontageInterrupted);
		Phase->OnCancelled.AddDynamic(this, &UProjectRGameplayAbility::OnActionMontageCancelled);
		Phase->ReadyForActivation();
	}
	else
	{
		UAbilityTask_WaitDelay* Phase = UAbilityTask_WaitDelay::WaitDelay(this, FallbackDuration);
		Phase->OnFinish.AddDynamic(this, &UProjectRGameplayAbility::HandleActionPhaseFinished);
		Phase->ReadyForActivation();
	}
}

void UProjectRGameplayAbility::HandleActionPhaseFinished()
{
	if (IsActive() && bActionPhaseRunning)
	{
		bActionPhaseRunning = false;
		ActionPhaseMontage = nullptr;
		OnActionPhaseFinished();
	}
}

void UProjectRGameplayAbility::OnActionPhaseFinished()
{
	EndAbilityWithReason(EProjectRAbilityEndReason::Finished, TEXT("Phase finished"));
}

void UProjectRGameplayAbility::OnActionMontageInterrupted()
{
	// Task callbacks can also arrive while cancellation or EndAbility is stopping the montage.
	if (IsActive() && bActionPhaseRunning)
	{
		bActionPhaseRunning = false;
		ActionPhaseMontage = nullptr;
		EndAbilityWithReason(EProjectRAbilityEndReason::Canceled, TEXT("Montage interrupted"));
	}
}

void UProjectRGameplayAbility::OnActionMontageCancelled()
{
	// External ability cancellation is filtered before the task broadcasts. A remaining
	// OnCancelled means the montage task could not start playback.
	if (IsActive() && bActionPhaseRunning)
	{
		bActionPhaseRunning = false;
		ActionPhaseMontage = nullptr;
		EndAbilityWithReason(EProjectRAbilityEndReason::Failed, TEXT("Montage could not play"));
	}
}

void UProjectRGameplayAbility::OnActionSafetyNet()
{
	if (IsActive() && bActionPhaseRunning)
	{
		bActionPhaseRunning = false;
		ActionPhaseMontage = nullptr;
		EndAbilityWithReason(EProjectRAbilityEndReason::Failed, TEXT("Phase safety net expired"));
	}
}

void UProjectRGameplayAbility::OnHitWindowEvent(FGameplayEventData Payload)
{
	// Interrupted montages can emit NotifyEnd after the next ability has started.
	// Accept only this phase's montage; timer fallback phases have no hit windows.
	if (IsActive() && bActionPhaseRunning && ActionPhaseMontage && Payload.OptionalObject == ActionPhaseMontage)
	{
		UE_LOG(LogProjectRAbility, Log, TEXT("%s received %s"), *GetClass()->GetName(), *Payload.EventTag.ToString());
		if (Payload.EventTag == ProjectRGameplayTags::Event_Montage_HitWindowBegin)
		{
			OnHitWindowBegin();
		}
		else if (Payload.EventTag == ProjectRGameplayTags::Event_Montage_HitWindowEnd)
		{
			OnHitWindowEnd();
		}
	}
}

void UProjectRGameplayAbility::OnHitWindowBegin()
{
}

void UProjectRGameplayAbility::OnHitWindowEnd()
{
}
