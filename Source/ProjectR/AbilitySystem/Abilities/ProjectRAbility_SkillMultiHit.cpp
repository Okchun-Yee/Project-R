#include "AbilitySystem/Abilities/ProjectRAbility_SkillMultiHit.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Animation/AnimMontage.h"
#include "DrawDebugHelpers.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"

UProjectRAbility_SkillMultiHit::UProjectRAbility_SkillMultiHit()
{
	bCastOnActivate = true;
}

void UProjectRAbility_SkillMultiHit::OnCastConfirmed()
{
	const float Interval = FMath::Max(HitInterval, 0.01f);
	GetWorld()->GetTimerManager().SetTimer(HitTimer, this, &UProjectRAbility_SkillMultiHit::OnHitInterval, Interval, true);
	UE_LOG(LogProjectRAbility, Log, TEXT("MultiHit start: count %d, interval %g"), HitCount, Interval);
}

void UProjectRAbility_SkillMultiHit::StartCastActionPhase()
{
	if (Montage && GetActorInfo().GetAnimInstance())
	{
		ActiveMultiHitMontage = Montage;
		MultiHitMontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
			this, NAME_None, Montage, FMath::Max(MontagePlayRate, 0.01f), NAME_None, true);
		// Only the hit timer determines when the cast finishes.
		MultiHitMontageTask->ReadyForActivation();
	}
}

void UProjectRAbility_SkillMultiHit::OnHitInterval()
{
	if (!IsActive()) { return; }
	++HitIndex;
	const FProjectRSkillRow* Values = GetActiveValues();
	const float Reach = Values ? Values->Range * Values->SizeScale : 0.f;
	const AActor* Avatar = GetAvatarActorFromActorInfo();
	TArray<AActor*> DamagedActors;
	if (IsValid(Avatar) && Values && Reach > 0.f && Values->Angle > 0.f && Values->Damage > 0.f)
	{
		const FVector Origin = Avatar->GetActorLocation();
		const FVector Forward = Avatar->GetActorForwardVector().GetSafeNormal2D();
		PlayAreaVfx(Reach, Values->Angle);
		const TArray<FHitResult> Hits = FindTargetsInArea(Origin, Forward, Reach, Values->Angle);
#if ENABLE_DRAW_DEBUG
		if (bDrawHitArea)
		{
			const float HalfAngle = FMath::Min(Values->Angle, 360.f) * 0.5f;
			constexpr int32 Segments = 64;
			FVector Previous = Origin;
			for (int32 Index = 0; Index <= Segments; ++Index)
			{
				const FVector Next = Origin + Forward.RotateAngleAxis(-HalfAngle + 2.f * HalfAngle * Index / Segments, FVector::UpVector) * Reach;
				DrawDebugLine(GetWorld(), Previous, Next, FColor::Red, false, HitInterval);
				Previous = Next;
			}
			DrawDebugLine(GetWorld(), Previous, Origin, FColor::Red, false, HitInterval);
		}
#endif
		DamagedActors = ApplyDamageToHits(Hits, Values->Damage, !bHasLandedHit);
		if (!IsActive()) { return; }
		// Misses consume an interval but leave hit stop available.
		bHasLandedHit |= !DamagedActors.IsEmpty();
		ApplyOnHitEffects(DamagedActors);
		if (!IsActive()) { return; }
	}
	UE_LOG(LogProjectRAbility, Log, TEXT("MultiHit hit %d: targets %d"), HitIndex, DamagedActors.Num());
	if (HitIndex >= HitCount)
	{
		EndAbilityWithReason(EProjectRAbilityEndReason::Finished, TEXT("Last hit"));
	}
}

void UProjectRAbility_SkillMultiHit::ClearMultiHitRuntime()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(HitTimer);
	}
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		// A replacement action may already own the montage.
		if (ActiveMultiHitMontage && ASC->GetAnimatingAbility() == this && ASC->GetCurrentMontage() == ActiveMultiHitMontage)
		{
			ASC->CurrentMontageStop(ActiveMultiHitMontage->BlendOut.GetBlendTime());
		}
	}
	ActiveMultiHitMontage = nullptr;
	if (MultiHitMontageTask)
	{
		MultiHitMontageTask->EndTask();
		MultiHitMontageTask = nullptr;
	}
	HitIndex = 0;
	bHasLandedHit = false;
}

void UProjectRAbility_SkillMultiHit::ResetRuntimeState()
{
	ClearMultiHitRuntime();
	Super::ResetRuntimeState();
}

void UProjectRAbility_SkillMultiHit::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (IsEndAbilityValid(Handle, ActorInfo) && ScopeLockCount == 0)
	{
		ClearMultiHitRuntime();
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
