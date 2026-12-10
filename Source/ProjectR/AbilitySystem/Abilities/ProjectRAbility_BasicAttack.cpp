#include "AbilitySystem/Abilities/ProjectRAbility_BasicAttack.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GenericTeamAgentInterface.h"
#include "ProjectRGameplayTags.h"

using namespace ProjectRGameplayTags;

UProjectRAbility_BasicAttack::UProjectRAbility_BasicAttack()
{
	SetAssetTags(FGameplayTagContainer(Ability_BasicAttack));
	ActivationBlockedTags.AddTag(State_Casting);
	ActivationBlockedTags.AddTag(State_Dodge);
	ActivationBlockedTags.AddTag(State_Aiming);
	ActivationOwnedTags.AddTag(State_BasicAttack);
}

void UProjectRAbility_BasicAttack::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	AddDirectTag(Phase_BasicAttack_Swing);
	AddDirectTag(Block_Move);
	UAbilityTask_WaitGameplayEvent* Move = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, Event_Input_MoveRequested, nullptr, false, true);
	Move->EventReceived.AddDynamic(this, &UProjectRAbility_BasicAttack::OnMoveRequested);
	Move->ReadyForActivation();
	UAbilityTask_WaitGameplayEvent* Released = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, Event_Input_AttackReleased, nullptr, false, true);
	Released->EventReceived.AddDynamic(this, &UProjectRAbility_BasicAttack::OnAttackReleased);
	Released->ReadyForActivation();
	StartActionPhase(Montage, MontagePlayRate, SwingDuration);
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
	const IGenericTeamAgentInterface* SourceTeam = Cast<IGenericTeamAgentInterface>(Avatar);
	if (!SourceTeam || SourceTeam->GetGenericTeamId() == FGenericTeamId::NoTeam)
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
	FGameplayEffectSpecHandle DamageSpec;
	for (const FHitResult& Hit : Hits)
	{
		AActor* Target = Hit.GetActor();
		if (!IsValid(Target) || HitActors.Contains(Target))
		{
			continue;
		}
		HitActors.Add(Target);
		const IGenericTeamAgentInterface* TargetTeam = Cast<IGenericTeamAgentInterface>(Target);
		if (!TargetTeam || TargetTeam->GetGenericTeamId() == FGenericTeamId::NoTeam
			|| TargetTeam->GetGenericTeamId() == SourceTeam->GetGenericTeamId())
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
				return;
			}
			DamageSpec.Data->SetSetByCallerMagnitude(SetByCaller_Damage, Damage);
		}
		GetAbilitySystemComponentFromActorInfo()->ApplyGameplayEffectSpecToTarget(*DamageSpec.Data.Get(), TargetASC);
		UE_LOG(LogProjectRAbility, Log, TEXT("%s hit %s: damage %g"), *Avatar->GetName(), *Target->GetName(), Damage);
	}
}

void UProjectRAbility_BasicAttack::ResetRuntimeState()
{
	Super::ResetRuntimeState();
	bEndAfterSwing = false;
}

void UProjectRAbility_BasicAttack::OnMoveRequested(FGameplayEventData Payload)
{
	UE_LOG(LogProjectRAbility, Log, TEXT("Move requested during swing"));
	bEndAfterSwing = true;
}

void UProjectRAbility_BasicAttack::OnAttackReleased(FGameplayEventData Payload)
{
	UE_LOG(LogProjectRAbility, Log, TEXT("Attack released during swing"));
}
