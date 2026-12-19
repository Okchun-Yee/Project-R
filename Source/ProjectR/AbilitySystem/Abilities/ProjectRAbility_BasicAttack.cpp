#include "AbilitySystem/Abilities/ProjectRAbility_BasicAttack.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "Blueprint/AIBlueprintHelperLibrary.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GenericTeamAgentInterface.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "TimerManager.h"
#include "ProjectRGameplayTags.h"
#include "ProjectRCharacterBase.h"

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
		for (int32 Index = 0; Index < Payload.TargetData.Num(); ++Index)
		{
			const FGameplayAbilityTargetData* Data = Payload.TargetData.Get(Index);
			if (Data && Data->GetScriptStruct()->IsChildOf(FGameplayAbilityTargetData_LocationInfo::StaticStruct()))
			{
				const auto* Location = static_cast<const FGameplayAbilityTargetData_LocationInfo*>(Data);
				FacePoint(Location->TargetLocation.GetTargetingTransform().GetLocation());
				break;
			}
		}
	}
	StartSwing();
}

bool UProjectRAbility_BasicAttack::IsHostile(const AActor* Target) const
{
	if (!IsValid(Target)) { return false; }
	const IGenericTeamAgentInterface* SourceTeam = Cast<IGenericTeamAgentInterface>(GetAvatarActorFromActorInfo());
	const IGenericTeamAgentInterface* TargetTeam = Cast<IGenericTeamAgentInterface>(Target);
	return SourceTeam && TargetTeam && SourceTeam->GetGenericTeamId() != FGenericTeamId::NoTeam
		&& TargetTeam->GetGenericTeamId() != FGenericTeamId::NoTeam
		&& SourceTeam->GetGenericTeamId() != TargetTeam->GetGenericTeamId();
}

bool UProjectRAbility_BasicAttack::IsDead(AActor* Target) const
{
	const UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
	return TargetASC && TargetASC->HasMatchingGameplayTag(State_Dead);
}

void UProjectRAbility_BasicAttack::FacePoint(const FVector& Point)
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

void UProjectRAbility_BasicAttack::StartSwing()
{
	// Block.Move stops path following, so it must only be added after the approach.
	AddDirectTag(Phase_BasicAttack_Swing);
	AddDirectTag(Block_Move);
	StartActionPhase(Montage, MontagePlayRate, SwingDuration);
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

	// A multi sweep reports components, so two colliders on one actor can yield two hits.
	TSet<AActor*> HitActors;
	TArray<TWeakObjectPtr<AProjectRCharacterBase>> DamagedTargets;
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
			DamageSpec.Data->SetSetByCallerMagnitude(SetByCaller_Damage, Damage);
		}
		// An instant effect blocked by the GE's target tag requirements returns a handle that was not applied.
		const FActiveGameplayEffectHandle Applied = GetAbilitySystemComponentFromActorInfo()->ApplyGameplayEffectSpecToTarget(*DamageSpec.Data.Get(), TargetASC);
		if (Applied.WasSuccessfullyApplied())
		{
			if (AProjectRCharacterBase* DamagedTarget = Cast<AProjectRCharacterBase>(Target))
			{
				DamagedTargets.Add(DamagedTarget);
			}
		}
		const FString Result = Applied.WasSuccessfullyApplied() ? FString(TEXT("applied"))
			: FString::Printf(TEXT("ignored (%s)"), TargetASC->HasMatchingGameplayTag(State_Dodge) ? TEXT("Dodge")
				: TargetASC->HasMatchingGameplayTag(Status_Invincible) ? TEXT("Invincible") : TEXT("other"));
		UE_LOG(LogProjectRAbility, Log, TEXT("%s hit %s: damage %g %s"), *Avatar->GetName(), *Target->GetName(), Damage, *Result);
	}
	TArray<AProjectRCharacterBase*> ValidTargets;
	for (const TWeakObjectPtr<AProjectRCharacterBase>& Target : DamagedTargets)
	{
		if (Target.IsValid()) { ValidTargets.Add(Target.Get()); }
	}
	PlayHitFeedback(ValidTargets);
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
