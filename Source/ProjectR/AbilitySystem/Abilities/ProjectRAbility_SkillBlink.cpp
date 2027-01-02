#include "AbilitySystem/Abilities/ProjectRAbility_SkillBlink.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "ProjectRGameplayTags.h"

UProjectRAbility_SkillBlink::UProjectRAbility_SkillBlink()
{
	bCastOnActivate = true;
	CooldownTag = ProjectRGameplayTags::Cooldown_Skill_E;
	CastDuration = 0.4f;
}

FVector UProjectRAbility_SkillBlink::ResolveDestination(ACharacter& Character, float Range) const
{
	const FVector Start = Character.GetActorLocation();
	FVector Offset = GetConfirmedLocation().Get(Start) - Start;
	Offset.Z = 0.f;
	// ConfirmCast already faced the cursor. Without a horizontal offset keep the original yaw.
	if (Offset.IsNearlyZero()) { Offset = Character.GetActorForwardVector().GetSafeNormal2D() * Range; }
	Offset = Offset.GetClampedToMaxSize(Range);
	if (Offset.IsNearlyZero()) { return Start; }

	const UCapsuleComponent* Capsule = Character.GetCapsuleComponent();
	const UCharacterMovementComponent* Movement = Character.GetCharacterMovement();
	FCollisionObjectQueryParams Solids(FCollisionObjectQueryParams::AllObjects);
	Solids.RemoveObjectTypesToQuery(ECC_Pawn);
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(ProjectRBlink), false, &Character);
	const FVector Raised = Start + FVector::UpVector * (Movement->MaxStepHeight + 2.f);
	const auto ClearDistance = [&](const FVector& Travel)
	{
		constexpr double Gap = 3.0;
		const FVector Direction = Travel.GetSafeNormal();
		double Distance = Travel.Size();
		TArray<FHitResult> Hits;
		Character.GetWorld()->SweepMultiByObjectType(Hits, Raised, Raised + Travel, Capsule->GetComponentQuat(),
			Solids, Capsule->GetCollisionShape(), Query);
		for (const FHitResult& Hit : Hits)
		{
			const UPrimitiveComponent* Other = Hit.GetComponent();
			if (!Other || Capsule->GetCollisionResponseToChannel(Other->GetCollisionObjectType()) != ECR_Block
				|| Other->GetCollisionResponseToChannel(Capsule->GetCollisionObjectType()) != ECR_Block
				|| Movement->IsWalkable(Hit) || FVector::DotProduct(Hit.ImpactNormal, Direction) >= 0.0) { continue; }
			Distance = FMath::Min(Distance, FMath::Max(0.0, Hit.Distance - Gap));
		}
		return Distance;
	};

	const double Limit = ClearDistance(Offset);
	if (Limit <= UE_SMALL_NUMBER) { return Start; }
	const FVector Clamped = Start + Offset.GetSafeNormal() * Limit;
	bool bProjected;
	FVector Ground = ProjectGroundPoint(Clamped, 300.f, bProjected);
	if (!bProjected) { return Clamped; }
	// Navigation may select a polygon across a wall or around its corner.
	FVector Travel = Ground - Start;
	Travel.Z = 0.f;
	if (Travel.Size() > Limit + UE_KINDA_SMALL_NUMBER || FVector::DotProduct(Travel, Offset) <= 0.0
		|| ClearDistance(Travel) + UE_KINDA_SMALL_NUMBER < Travel.Size()) { return Clamped; }
	Ground.Z += Capsule->GetScaledCapsuleHalfHeight();
	return Ground;
}

void UProjectRAbility_SkillBlink::OnCastConfirmed()
{
	Super::OnCastConfirmed();
	ACharacter* Character = Cast<ACharacter>(GetAvatarActorFromActorInfo());
	const FProjectRSkillRow* Values = GetActiveValues();
	UWorld* World = GetWorld();
	if (!IsValid(Character) || !World || !Values || !Character->GetCharacterMovement()) { return; }

	const FVector Start = Character->GetActorLocation();
	const FVector FeetOffset = FVector::UpVector * Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float Radius = DepartureRadius * Values->SizeScale;
	const FProjectRDamagePayload Payload = MakeDamagePayload(Values->Damage);
	const FVector Destination = ResolveDestination(*Character, FMath::Max(0.f, Values->Range));
	if (AController* Controller = Character->GetController()) { Controller->StopMovement(); }
	Character->GetCharacterMovement()->StopMovementImmediately();
	const FRotator Facing = Character->GetActorRotation();
	if (!Destination.Equals(Start) && !Character->TeleportTo(Destination, Facing))
	{
		UE_LOG(LogProjectRAbility, Log, TEXT("Blink failed for %s at %s"), *GetNameSafe(Character), *Destination.ToCompactString());
	}
	const FVector Arrival = Character->GetActorLocation();
	Payload.ApplyToRadius(*World, Start, Radius, true);
	if (DepartureVfx)
	{
		UNiagaraComponent* Effect = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, DepartureVfx,
			Start - FeetOffset, Facing, FVector::OneVector, true, false);
		if (IsValid(Effect))
		{
			Effect->SetVariableFloat(AreaRangeParameter, Radius);
			Effect->Activate();
		}
	}
	if (ArrivalVfx)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, ArrivalVfx, Arrival - FeetOffset, Facing);
	}
}
