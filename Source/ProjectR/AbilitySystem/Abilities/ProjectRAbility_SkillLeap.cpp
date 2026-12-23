#include "AbilitySystem/Abilities/ProjectRAbility_SkillLeap.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionJumpForce.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/HitResult.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "NavigationSystem.h"
#include "ProjectRGameplayTags.h"
#include "TimerManager.h"

using namespace ProjectRGameplayTags;

void UProjectRAbility_SkillLeap::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	if (!IsActive() || WasCommittedThisActivation()) { return; }
	// UE multicast delegates broadcast in reverse registration order. Register last
	// so the location is captured before the base's exact-event confirm listener.
	UAbilityTask_WaitGameplayEvent* Confirm = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, Event_Input_Confirm, nullptr, true, true);
	Confirm->EventReceived.AddDynamic(this, &UProjectRAbility_SkillLeap::CaptureConfirm);
	Confirm->ReadyForActivation();
}

void UProjectRAbility_SkillLeap::CaptureConfirm(FGameplayEventData Payload)
{
	FVector Point;
	if (GetEventLocation(Payload, Point)) { ConfirmPoint = Point; }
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
	FVector Offset = ConfirmPoint.IsSet() ? ConfirmPoint.GetValue() - Start : FVector::ZeroVector;
	Offset.Z = 0.f;
	const bool bInPlace = Offset.IsNearlyZero();
	FVector Landing = Start + Offset.GetClampedToMaxSize(FMath::Max(0.f, Values->Range));
	// An absent/overlapping click must remain an in-place jump even near a nav edge.
	if (!bInPlace)
	{
		UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
		FNavLocation Projected;
		if (Navigation && Navigation->ProjectPointToNavigation(Landing, Projected, FVector(FMath::Max(0.f, NavSearchExtent))))
		{
			Landing = Projected.Location;
		}
		else { UE_LOG(LogProjectRAbility, Log, TEXT("Leap navigation projection unavailable; using clamped point %s"), *Landing.ToCompactString()); }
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
	const float Radius = FMath::Max(0.f, ImpactRadius * Values->SizeScale);
	TArray<FOverlapResult> Overlaps;
	FCollisionObjectQueryParams Pawns;
	Pawns.AddObjectTypesToQuery(ECC_Pawn);
	if (Radius > 0.f)
	{
		GetWorld()->OverlapMultiByObjectType(Overlaps, Start, FQuat::Identity, Pawns,
			FCollisionShape::MakeSphere(Radius), FCollisionQueryParams(SCENE_QUERY_STAT(ProjectRLeapStrike), false, LeapingCharacter));
	}
	TArray<FHitResult> Hits;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Target = Overlap.GetActor();
		if (!IsValid(Target)) { continue; }
		const FVector Location = Target->GetActorLocation();
		const FVector Direction = (Location - Start).GetSafeNormal2D();
		const FVector Normal = Direction.IsNearlyZero() ? -LeapingCharacter->GetActorForwardVector() : -Direction;
		FHitResult& Hit = Hits.Emplace_GetRef(Target, Overlap.GetComponent(), Location, Normal);
		Hit.TraceStart = Start;
		Hit.TraceEnd = Location;
	}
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
	ConfirmPoint.Reset();
	bActionFinished = false;
}

void UProjectRAbility_SkillLeap::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (IsEndAbilityValid(Handle, ActorInfo) && ScopeLockCount == 0) { StopLeap(); }
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
