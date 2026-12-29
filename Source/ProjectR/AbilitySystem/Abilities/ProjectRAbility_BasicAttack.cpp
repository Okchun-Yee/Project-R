#include "AbilitySystem/Abilities/ProjectRAbility_BasicAttack.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "Blueprint/AIBlueprintHelperLibrary.h"
#include "DrawDebugHelpers.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "TimerManager.h"
#include "ProjectRGameplayTags.h"

using namespace ProjectRGameplayTags;

UProjectRAbility_BasicAttack::UProjectRAbility_BasicAttack()
{
	SetAssetTags(FGameplayTagContainer(Ability_BasicAttack));
	ActivationBlockedTags.AddTag(State_Casting);
	ActivationBlockedTags.AddTag(State_Dodge);
	ActivationBlockedTags.AddTag(Status_HitStun);
	ActivationBlockedTags.AddTag(State_Aiming);
	ActivationOwnedTags.AddTag(State_BasicAttack);
}

void UProjectRAbility_BasicAttack::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	UAbilityTask_WaitGameplayEvent* Move = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, Event_Input_MoveRequested, nullptr, false, true);
	Move->EventReceived.AddDynamic(this, &UProjectRAbility_BasicAttack::OnMoveRequested);
	Move->ReadyForActivation();
	UAbilityTask_WaitGameplayEvent* Released = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, Event_Input_AttackReleased, nullptr, false, true);
	Released->EventReceived.AddDynamic(this, &UProjectRAbility_BasicAttack::OnAttackReleased);
	Released->ReadyForActivation();

	const FGameplayEventData& Payload = GetActivationEventData();
	AActor* Target = const_cast<AActor*>(Payload.Target.Get());
	AActor* Avatar = GetAvatarActorFromActorInfo();
	if (Avatar && IsHostile(Target) && !IsDead(Target))
	{
		const float Distance = FVector::Dist2D(Avatar->GetActorLocation(), Target->GetActorLocation());
		if (Distance > AttackRange)
		{
			bApproaching = true;
			ApproachTarget = Target;
			ApproachStartedAt = GetWorld()->GetTimeSeconds();
			AddDirectTag(Phase_BasicAttack_Approach);
			UE_LOG(LogProjectRAbility, Log, TEXT("Basic attack approach start: target %s, distance %g"), *Target->GetName(), Distance);
			if (APawn* Pawn = Cast<APawn>(Avatar))
			{
				AController* Controller = Pawn->GetController();
				// Mapless test worlds have no navigation system; the timeout still applies.
				if (Controller && GetWorld()->GetNavigationSystem())
				{
					UAIBlueprintHelperLibrary::SimpleMoveToActor(Controller, Target);
				}
			}
			// A short timer needs no ticking task and is cleared on every end/cancel path.
			GetWorld()->GetTimerManager().SetTimer(ApproachTimer, this, &ThisClass::CheckApproach, 0.05f, true);
			CheckApproach();
			return;
		}
		FacePoint(Target->GetActorLocation());
	}
	else
	{
		FVector Location;
		if (GetEventLocation(Payload, Location))
		{
			FacePoint(Location);
		}
	}
	StartSwing();
}

void UProjectRAbility_BasicAttack::StartSwing()
{
	// Block.Move stops path following, so it must only be added after the approach.
	AddDirectTag(Phase_BasicAttack_Swing);
	AddDirectTag(Block_Move);
	// Lock speed for this swing but sample damage at contact.
	const float Speed = UProjectRAttributeSet::ReadAttackSpeedRate(GetAbilitySystemComponentFromActorInfo());
	StartActionPhase(Montage, MontagePlayRate * Speed, SwingDuration / Speed);
}

void UProjectRAbility_BasicAttack::CheckApproach()
{
	if (!IsActive() || !bApproaching) { return; }
	AActor* Target = ApproachTarget.Get();
	const AActor* Avatar = GetAvatarActorFromActorInfo();
	const TCHAR* EndReason = nullptr;
	if (!Target || !Avatar) { EndReason = TEXT("Target or avatar lost"); }
	else if (IsDead(Target)) { EndReason = TEXT("Target dead"); }
	else if (GetWorld()->GetTimeSeconds() - ApproachStartedAt >= ApproachTimeout) { EndReason = TEXT("Approach timeout"); }
	if (EndReason)
	{
		StopApproach(EndReason);
		EndAbilityWithReason(EProjectRAbilityEndReason::Finished, EndReason);
		return;
	}
	if (FVector::Dist2D(Avatar->GetActorLocation(), Target->GetActorLocation()) <= AttackRange)
	{
		StopApproach(TEXT("Within attack range"));
		FacePoint(Target->GetActorLocation());
		StartSwing();
	}
}

void UProjectRAbility_BasicAttack::StopApproach(const TCHAR* Reason)
{
	if (GetWorld()) { GetWorld()->GetTimerManager().ClearTimer(ApproachTimer); }
	if (!bApproaching) { return; }
	bApproaching = false;
	ApproachTarget.Reset();
	if (APawn* Pawn = Cast<APawn>(GetAvatarActorFromActorInfo()))
	{
		if (AController* Controller = Pawn->GetController()) { Controller->StopMovement(); }
	}
	RemoveDirectTag(Phase_BasicAttack_Approach);
	UE_LOG(LogProjectRAbility, Log, TEXT("Basic attack approach end: %s"), Reason);
}

void UProjectRAbility_BasicAttack::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (IsEndAbilityValid(Handle, ActorInfo) && ScopeLockCount == 0)
	{
		StopApproach(bWasCancelled ? TEXT("Ability canceled") : TEXT("Ability ended"));
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UProjectRAbility_BasicAttack::OnActionPhaseFinished()
{
	EndAbilityWithReason(EProjectRAbilityEndReason::Finished, bEndAfterSwing ? TEXT("Swing finished after move request") : TEXT("Swing finished"));
}

void UProjectRAbility_BasicAttack::OnHitWindowBegin()
{
	AActor* Avatar = GetAvatarActorFromActorInfo();
	UWorld* World = Avatar ? Avatar->GetWorld() : nullptr;
	if (!World || !World->GetPhysicsScene())
	{
		return;
	}

	const FVector Start = Avatar->GetActorLocation();
	const FVector Forward = Avatar->GetActorForwardVector().GetSafeNormal2D();
	const FVector End = Start + Forward * HitRange;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ProjectRBasicAttackHit), false, Avatar);
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_Pawn);
	TArray<FHitResult> Hits;
	World->SweepMultiByObjectType(Hits, Start, End, FQuat::Identity, ObjectParams,
		FCollisionShape::MakeSphere(HitRadius), QueryParams);

#if ENABLE_DRAW_DEBUG
	if (bDrawHitSweep)
	{
		const FVector Center = (Start + End) * 0.5f;
		const FQuat Rotation = FQuat::FindBetweenNormals(FVector::UpVector, Forward);
		DrawDebugCapsule(World, Center, HitRange * 0.5f + HitRadius, HitRadius,
			Rotation, FColor::Red, false, 1.f);
	}
#endif

	ApplyDamageToHits(Hits, Damage * UProjectRAttributeSet::ReadBaseDamageRate(GetAbilitySystemComponentFromActorInfo()));
}

void UProjectRAbility_BasicAttack::ResetRuntimeState()
{
	Super::ResetRuntimeState();
	bEndAfterSwing = false;
	bApproaching = false;
	ApproachTarget.Reset();
	ApproachStartedAt = 0.0;
}

void UProjectRAbility_BasicAttack::OnMoveRequested(FGameplayEventData Payload)
{
	if (bApproaching)
	{
		StopApproach(TEXT("Move requested during approach"));
		EndAbilityWithReason(EProjectRAbilityEndReason::Finished, TEXT("Move requested during approach"));
		return;
	}
	UE_LOG(LogProjectRAbility, Log, TEXT("Move requested during swing"));
	bEndAfterSwing = true;
}

void UProjectRAbility_BasicAttack::OnAttackReleased(FGameplayEventData Payload)
{
	UE_LOG(LogProjectRAbility, Log, TEXT("Attack released during %s"), bApproaching ? TEXT("approach") : TEXT("swing"));
}
