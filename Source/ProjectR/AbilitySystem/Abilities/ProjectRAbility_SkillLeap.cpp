#include "AbilitySystem/Abilities/ProjectRAbility_SkillLeap.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionJumpForce.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "ProjectRGameplayTags.h"
#include "TimerManager.h"

using namespace ProjectRGameplayTags;

FProjectRAimShape UProjectRAbility_SkillLeap::GetAimShape() const
{
	const TOptional<FProjectRSkillRow> Values = GetCurrentFinalValues();
	if (!Values.IsSet()) { return {}; }
	return {EProjectRAimShape::Circle, Values->Range, 0.f, 0.f, GetScaledImpactRadius(*Values)};
}

void UProjectRAbility_SkillLeap::StartCastActionPhase()
{
	LeapingCharacter = Cast<ACharacter>(GetAvatarActorFromActorInfo());
	UCharacterMovementComponent* Movement = LeapingCharacter ? LeapingCharacter->GetCharacterMovement() : nullptr;
	const FProjectRSkillRow* Values = GetActiveValues();
	UWorld* World = GetWorld();
	if (!IsValid(Movement) || !Values || !World || !(LeapDuration > 0.f))
	{
		UE_LOG(LogProjectRAbility, Log, TEXT("Leap rejected: movement, values, world or duration unavailable"));
		Super::StartCastActionPhase();
		return;
	}
	const FVector Start = LeapingCharacter->GetActorLocation();
	bool bInPlace = true, bProjected = false;
	// Auto-cast leaps previously skipped the input listener and always jumped in place.
	const FVector Landing = bCastOnActivate ? Start : ResolveGroundPoint(Start, Values->Range, NavSearchExtent, bInPlace, bProjected);
	if (!bInPlace)
	{
		if (!bProjected) { UE_LOG(LogProjectRAbility, Log, TEXT("Leap navigation projection unavailable; using clamped point %s"), *Landing.ToCompactString()); }
		FacePoint(Landing);
	}
	else { UE_LOG(LogProjectRAbility, Log, TEXT("Leap has no horizontal target; jumping in place")); }
	const float Distance = FVector::Dist2D(Start, Landing);
	LeapCapsule = LeapingCharacter->GetCapsuleComponent();
	SavedPawnResponse = LeapCapsule->GetCollisionResponseToChannel(ECC_Pawn);
	LeapCapsule->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	bLeaping = true;
	AddDirectTag(Status_SuperArmor);
	if (!IsActive()) { return; }
	Movement->SetMovementMode(MOVE_Falling);
	if (!IsActive()) { return; }
	// Minimum time is a fraction of Duration, not seconds. Ignore initial ground contact.
	MovementTask = UAbilityTask_ApplyRootMotionJumpForce::ApplyRootMotionJumpForce(this, TEXT("LeapStrike"),
		LeapingCharacter->GetActorRotation(), Distance, FMath::Max(0.f, LeapHeight), LeapDuration, 0.05f,
		true, ERootMotionFinishVelocityMode::SetVelocity, FVector::ZeroVector, 0.f, nullptr, nullptr);
	MovementTask->OnFinish.AddDynamic(this, &UProjectRAbility_SkillLeap::OnLeapFinished);
	MovementTask->ReadyForActivation();
	World->GetTimerManager().SetTimer(LeapTimeout, this, &UProjectRAbility_SkillLeap::OnLeapTimeout, LeapDuration + 1.f, false);
	UE_LOG(LogProjectRAbility, Log, TEXT("Leap start: landing %s, distance %g"), *Landing.ToCompactString(), Distance);
	Super::StartCastActionPhase();
}

void UProjectRAbility_SkillLeap::StopLeap()
{
	StopCastVfx();
	const bool bWasLeaping = bLeaping;
	bLeaping = false;
	if (UWorld* World = GetWorld()) { World->GetTimerManager().ClearTimer(LeapTimeout); }
	if (MovementTask)
	{
		MovementTask->OnFinish.RemoveDynamic(this, &UProjectRAbility_SkillLeap::OnLeapFinished);
		MovementTask->EndTask();
		MovementTask = nullptr;
	}
	if (bWasLeaping)
	{
		if (IsValid(LeapCapsule)) { LeapCapsule->SetCollisionResponseToChannel(ECC_Pawn, SavedPawnResponse); }
		if (LeapingCharacter && LeapingCharacter->GetCharacterMovement())
		{
			// Removing the source alone leaves the last root-motion velocity until the next tick.
			LeapingCharacter->GetCharacterMovement()->StopMovementImmediately();
		}
		RemoveDirectTag(Status_SuperArmor);
	}
}

void UProjectRAbility_SkillLeap::OnLeapFinished()
{
	if (!IsActive() || !bLeaping) { return; }
	StopLeap();
	if (!IsActive()) { return; }
	const FProjectRSkillRow* Values = GetActiveValues();
	const FVector Start = LeapingCharacter->GetActorLocation();
	const FVector Feet = Start - FVector::UpVector * LeapingCharacter->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	PlayImpactVfx(Feet, FRotator(0.f, LeapingCharacter->GetActorRotation().Yaw, 0.f));
	const float Radius = GetScaledImpactRadius(*Values);
	const TArray<FHitResult> Hits = FindTargetsInArea(Start, LeapingCharacter->GetActorForwardVector(), Radius, 360.f);
#if ENABLE_DRAW_DEBUG
	if (bDrawHitArea) { DrawDebugSphere(GetWorld(), Start, Radius, 32, FColor::Red, false, 1.f); }
#endif
	const TArray<AActor*> Damaged = ApplyDamageToHits(Hits, Values->Damage);
	if (!IsActive()) { return; }
	UE_LOG(LogProjectRAbility, Log, TEXT("Leap landing: radius %g, target count %d"), Radius, Damaged.Num());
	ApplyOnHitEffects(Damaged);
	if (!IsActive()) { return; }
	UAnimInstance* Anim = LeapingCharacter->GetMesh() ? LeapingCharacter->GetMesh()->GetAnimInstance() : nullptr;
	if (Anim && Montage && Anim->Montage_IsPlaying(Montage))
	{
		if (Montage->GetSectionIndex(LandSectionName) == INDEX_NONE)
		{
			EndAbilityWithReason(EProjectRAbilityEndReason::Finished, TEXT("Leap montage has no landing section"));
			return;
		}
		Anim->Montage_JumpToSection(LandSectionName, Montage);
	}
	if (bActionFinished) { Super::OnActionPhaseFinished(); }
}

void UProjectRAbility_SkillLeap::OnLeapTimeout()
{
	if (IsActive() && bLeaping)
	{
		UE_LOG(LogProjectRAbility, Log, TEXT("Leap rejected: landing timeout"));
		EndAbilityWithReason(EProjectRAbilityEndReason::Failed, TEXT("Leap landing timeout"));
	}
}

void UProjectRAbility_SkillLeap::OnActionPhaseFinished()
{
	bActionFinished = true;
	if (!bLeaping) { Super::OnActionPhaseFinished(); }
}

void UProjectRAbility_SkillLeap::ResetRuntimeState()
{
	StopLeap();
	Super::ResetRuntimeState();
	LeapingCharacter = nullptr;
	LeapCapsule = nullptr;
	bActionFinished = false;
}

void UProjectRAbility_SkillLeap::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (IsEndAbilityValid(Handle, ActorInfo) && ScopeLockCount == 0) { StopLeap(); }
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
