#include "AbilitySystem/Abilities/ProjectRAbility_SkillCharge.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "ProjectRCharacterBase.h"

FProjectRAimShape UProjectRAbility_SkillCharge::GetAimShape() const
{
	const TOptional<FProjectRSkillRow> Values = GetCurrentFinalValues();
	if (!Values.IsSet()) { return {}; }
	return {EProjectRAimShape::Line, Values->Range, 0.f, GetScaledHitRadius(*Values)};
}

void UProjectRAbility_SkillCharge::StartCastActionPhase()
{
	ChargingCharacter = Cast<ACharacter>(GetAvatarActorFromActorInfo());
	const FProjectRSkillRow* Values = GetActiveValues();
	if (ChargingCharacter && IsValid(ChargingCharacter->GetCharacterMovement()) && Values && Values->Range > 0.f && ChargeSpeed > 0.f)
	{
		ChargeDirection = ChargingCharacter->GetActorForwardVector().GetSafeNormal2D();
		ChargeStart = PreviousLocation = ChargingCharacter->GetActorLocation();
		ChargeDistance = Values->Range;
		ActiveHitRadius = GetScaledHitRadius(*Values);
		MovementTask = UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(
			this, TEXT("ShieldCharge"), ChargeDirection, ChargeSpeed, ChargeDistance / ChargeSpeed,
			false, nullptr, ERootMotionFinishVelocityMode::SetVelocity, FVector::ZeroVector, 0.f, false);
		if (MovementTask)
		{
			bCharging = true;
			ChargingCharacter->OnCharacterMovementUpdated.AddDynamic(this, &UProjectRAbility_SkillCharge::OnMovementUpdated);
			MovementTask->OnFinish.AddDynamic(this, &UProjectRAbility_SkillCharge::OnMovementFinished);
			MovementTask->ReadyForActivation();
		}
	}
	Super::StartCastActionPhase();
	if (IsActive() && bCharging) { CheckContact(); }
}

void UProjectRAbility_SkillCharge::OnMovementUpdated(float DeltaSeconds, FVector OldLocation, FVector OldVelocity)
{
	if (IsActive() && bCharging) { CheckContact(); }
}

void UProjectRAbility_SkillCharge::CheckContact()
{
	UWorld* World = GetWorld();
	if (!World || !ChargingCharacter || !bCharging) { return; }
	UCharacterMovementComponent* Movement = ChargingCharacter->GetCharacterMovement();
	UCapsuleComponent* Capsule = ChargingCharacter->GetCapsuleComponent();
	if (!IsValid(Movement) || !IsValid(Capsule))
	{
		EndAbilityWithReason(EProjectRAbilityEndReason::Finished, TEXT("Charge movement unavailable"));
		return;
	}
	const FVector Current = ChargingCharacter->GetActorLocation();
	// Clamp the final sweep as well: a large last frame must not hit beyond the range.
	const float Travel = FVector::DotProduct(Current - ChargeStart, ChargeDirection);
	const FVector End = Current - ChargeDirection * FMath::Max(0.f, Travel - ChargeDistance);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ProjectRShieldCharge), false, ChargingCharacter);
	TArray<FHitResult> Hits;
	FCollisionObjectQueryParams Pawns;
	Pawns.AddObjectTypesToQuery(ECC_Pawn);
	World->SweepMultiByObjectType(Hits, PreviousLocation, End, FQuat::Identity, Pawns,
		FCollisionShape::MakeSphere(ActiveHitRadius), Params);
	TOptional<FHitResult> TargetHit;
	float TargetDistance = TNumericLimits<float>::Max();
	double TargetCenterDistance = TNumericLimits<double>::Max();
	for (const FHitResult& Hit : Hits)
	{
		AActor* Target = Hit.GetActor();
		if (!IsValid(Target) || !IsHostile(Target) || IsDead(Target)
			|| FVector::DotProduct(Target->GetActorLocation() - PreviousLocation, ChargeDirection) < -KINDA_SMALL_NUMBER) { continue; }
		const float Distance = Hit.Time * FVector::Distance(PreviousLocation, End);
		const double CenterDistance = FVector::DistSquared(PreviousLocation, Target->GetActorLocation());
		// Initial overlaps all have Time == 0; physics query order is not proximity order.
		if (Distance < TargetDistance || (FMath::IsNearlyEqual(Distance, TargetDistance) && CenterDistance < TargetCenterDistance))
		{
			TargetDistance = Distance;
			TargetCenterDistance = CenterDistance;
			TargetHit = Hit;
		}
	}

	constexpr float WallLead = 5.f;
	const FVector WallEnd = End + ChargeDirection * WallLead;
	FCollisionObjectQueryParams Solids(FCollisionObjectQueryParams::AllObjects);
	Solids.RemoveObjectTypesToQuery(ECC_Pawn);
	Hits.Reset();
	// Object queries retain every surface, so filtering a floor cannot hide a wall behind it.
	World->SweepMultiByObjectType(Hits, PreviousLocation, WallEnd, Capsule->GetComponentQuat(), Solids,
		Capsule->GetCollisionShape(), Params);
	float WallDistance = TNumericLimits<float>::Max();
	FCollisionResponseParams Responses(Capsule->GetCollisionResponseToChannels());
	Responses.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	for (const FHitResult& Hit : Hits)
	{
		const UPrimitiveComponent* Component = Hit.GetComponent();
		if (!Component || Capsule->GetCollisionResponseToChannel(Component->GetCollisionObjectType()) != ECR_Block
			|| Component->GetCollisionResponseToChannel(Capsule->GetCollisionObjectType()) != ECR_Block
			|| FVector::DotProduct(Hit.ImpactNormal, ChargeDirection) >= -0.01f || Movement->IsWalkable(Hit)) { continue; }
		const float Bottom = PreviousLocation.Z - Capsule->GetScaledCapsuleHalfHeight();
		if (Movement->CanStepUp(Hit) && Movement->MaxStepHeight > 0.f)
		{
			// A stair mesh can have tall overall bounds. Probe its local top and headroom
			// instead of treating the entire component's height as the step height.
			FVector Probe = Hit.ImpactPoint + ChargeDirection * WallLead;
			Probe.Z = Bottom + Movement->MaxStepHeight + 2.f;
			FHitResult Top;
			const FVector Raised = Hit.Location + FVector::UpVector * (Movement->MaxStepHeight + 2.f);
			if (World->LineTraceSingleByChannel(Top, Probe, FVector(Probe.X, Probe.Y, Bottom - 2.f),
				Capsule->GetCollisionObjectType(), Params, Responses) && Movement->IsWalkable(Top)
				&& !World->SweepTestByChannel(Hit.Location + FVector::UpVector * 2.f, Raised,
					Capsule->GetComponentQuat(), Capsule->GetCollisionObjectType(), Capsule->GetCollisionShape(), Params, Responses)
				&& !World->SweepTestByChannel(Raised, Raised + ChargeDirection * (WallLead + 2.f),
					Capsule->GetComponentQuat(), Capsule->GetCollisionObjectType(), Capsule->GetCollisionShape(), Params, Responses)) { continue; }
		}
		WallDistance = FMath::Min(WallDistance, Hit.Time * FVector::Distance(PreviousLocation, WallEnd));
	}
#if ENABLE_DRAW_DEBUG
	if (bDrawHitArea)
	{
		DrawDebugSphere(World, End, ActiveHitRadius, 16, FColor::Red, false, 0.2f);
		DrawDebugLine(World, PreviousLocation, End, FColor::Red, false, 0.2f);
	}
#endif
	if (WallDistance <= TargetDistance && WallDistance < TNumericLimits<float>::Max())
	{
		EndAbilityWithReason(EProjectRAbilityEndReason::Finished, TEXT("Charge blocked by wall"));
		return;
	}
	if (TargetHit.IsSet())
	{
		// Movement has already occurred; rewind to first contact when a long frame crossed it.
		ChargingCharacter->SetActorLocation(FMath::Lerp(PreviousLocation, End, TargetHit->Time), false);
		ContactTarget(TargetHit.GetValue());
		return;
	}
	PreviousLocation = End;
	if (Travel >= ChargeDistance - KINDA_SMALL_NUMBER)
	{
		ChargingCharacter->SetActorLocation(End, false);
		EndAbilityWithReason(EProjectRAbilityEndReason::Finished, TEXT("Charge range reached"));
	}
}

void UProjectRAbility_SkillCharge::ContactTarget(const FHitResult& Hit)
{
	StopCharge();
	if (!IsActive()) { return; }
	const FProjectRSkillRow* Values = GetActiveValues();
	const TArray<AActor*> Damaged = ApplyDamageToHits(MakeArrayView(&Hit, 1), Values ? Values->Damage : 0.f);
	if (!IsActive()) { return; }
	ApplyOnHitEffects(Damaged);
	if (!IsActive()) { return; }
	for (AActor* Actor : Damaged)
	{
		AProjectRCharacterBase* Target = Cast<AProjectRCharacterBase>(Actor);
		if (IsValid(Target) && !Target->IsDead()) { Target->ReceiveKnockback(ChargeDirection, KnockbackDistance, KnockbackDuration); }
		if (!IsActive()) { return; }
	}
	UAnimInstance* Anim = ChargingCharacter && ChargingCharacter->GetMesh() ? ChargingCharacter->GetMesh()->GetAnimInstance() : nullptr;
	if (Anim && Montage && Anim->Montage_IsPlaying(Montage))
	{
		if (Montage->GetSectionIndex(HitSectionName) == INDEX_NONE)
		{
			EndAbilityWithReason(EProjectRAbilityEndReason::Finished, TEXT("Charge montage has no hit section"));
			return;
		}
		Anim->Montage_JumpToSection(HitSectionName, Montage);
	}
	if (bActionFinished) { Super::OnActionPhaseFinished(); }
}

void UProjectRAbility_SkillCharge::StopCharge()
{
	StopCastVfx();
	const bool bWasCharging = bCharging;
	bCharging = false;
	if (ChargingCharacter)
	{
		ChargingCharacter->OnCharacterMovementUpdated.RemoveDynamic(this, &UProjectRAbility_SkillCharge::OnMovementUpdated);
	}
	if (MovementTask)
	{
		MovementTask->OnFinish.RemoveDynamic(this, &UProjectRAbility_SkillCharge::OnMovementFinished);
		MovementTask->EndTask();
		MovementTask = nullptr;
	}
	if (bWasCharging && ChargingCharacter && ChargingCharacter->GetCharacterMovement())
	{
		ChargingCharacter->GetCharacterMovement()->StopMovementImmediately();
	}
}

void UProjectRAbility_SkillCharge::OnMovementFinished()
{
	if (!IsActive() || !bCharging) { return; }
	CheckContact();
	if (IsActive() && bCharging) { EndAbilityWithReason(EProjectRAbilityEndReason::Finished, TEXT("Charge movement finished")); }
}

void UProjectRAbility_SkillCharge::OnActionPhaseFinished()
{
	bActionFinished = true;
	if (!bCharging) { Super::OnActionPhaseFinished(); }
}

void UProjectRAbility_SkillCharge::ResetRuntimeState()
{
	StopCharge();
	Super::ResetRuntimeState();
	ChargingCharacter = nullptr;
	bActionFinished = false;
}

void UProjectRAbility_SkillCharge::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (IsEndAbilityValid(Handle, ActorInfo) && ScopeLockCount == 0) { StopCharge(); }
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
