#include "AbilitySystem/Abilities/ProjectRAbility_SkillCone.h"
#include "ProjectRCharacterBase.h"
#include "DrawDebugHelpers.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"

FProjectRAimShape UProjectRAbility_SkillCone::GetAimShape() const
{
	const TOptional<FProjectRSkillRow> Values = GetCurrentFinalValues();
	if (!Values.IsSet()) { return {}; }
	return {EProjectRAimShape::Cone, Values->Range * Values->SizeScale, Values->Angle};
}

void UProjectRAbility_SkillCone::OnHitWindowBegin()
{
	Super::OnHitWindowBegin();
	const FProjectRSkillRow* Values = GetActiveValues();
	if (!Values) { return; }
	const float Reach = Values->Range * Values->SizeScale;
	if (!(Reach > 0.f) || !(Values->Angle > 0.f) || !(Values->Damage > 0.f)) { return; }
	AActor* Avatar = GetAvatarActorFromActorInfo();
	UWorld* World = Avatar ? Avatar->GetWorld() : nullptr;
	if (!World) { return; }

	const FVector Start = Avatar->GetActorLocation();
	const FVector Forward = Avatar->GetActorForwardVector().GetSafeNormal2D();
	PlayAreaVfx(Reach, Values->Angle);
	const TArray<FHitResult> Hits = FindTargetsInArea(Start, Forward, Reach, Values->Angle);

#if ENABLE_DRAW_DEBUG
	if (bDrawHitArea)
	{
		// A planar sector also represents angles above 180 correctly, unlike a 3D cone helper.
		const float HalfAngle = FMath::Min(Values->Angle, 360.f) * 0.5f;
		constexpr int32 Segments = 64;
		FVector Previous = Start + Forward.RotateAngleAxis(-HalfAngle, FVector::UpVector) * Reach;
		DrawDebugLine(World, Start, Previous, FColor::Red, false, 1.f);
		for (int32 Index = 1; Index <= Segments; ++Index)
		{
			const FVector Next = Start + Forward.RotateAngleAxis(-HalfAngle + 2.f * HalfAngle * Index / Segments, FVector::UpVector) * Reach;
			DrawDebugLine(World, Previous, Next, FColor::Red, false, 1.f);
			Previous = Next;
		}
		DrawDebugLine(World, Start, Previous, FColor::Red, false, 1.f);
	}
#endif

	const TArray<AActor*> DamagedActors = ApplyDamageToHits(Hits, Values->Damage);
	ApplyOnHitEffects(DamagedActors);
	if (!IsActive() || !(KnockbackDistance > 0.f)) { return; }
	for (AActor* Actor : DamagedActors)
	{
		AProjectRCharacterBase* Target = Cast<AProjectRCharacterBase>(Actor);
		if (!IsValid(Target) || Target->IsDead()) { continue; }
		const FVector Direction = (Target->GetActorLocation() - Start).GetSafeNormal2D();
		Target->ReceiveKnockback(Direction.IsNearlyZero() ? Forward : Direction, KnockbackDistance, KnockbackDuration);
		if (!IsActive()) { return; }
	}
}
