#include "AbilitySystem/Abilities/ProjectRAbility_SkillCone.h"
#include "DrawDebugHelpers.h"
#include "Engine/HitResult.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"

void UProjectRAbility_SkillCone::OnHitWindowBegin()
{
	Super::OnHitWindowBegin();
	const FProjectRSkillRow* Values = GetActiveValues();
	if (!Values) { return; }
	const float Reach = Values->Range * Values->SizeScale;
	if (!(Reach > 0.f) || !(Values->Angle > 0.f) || !(Values->Damage > 0.f)) { return; }
	AActor* Avatar = GetAvatarActorFromActorInfo();
	UWorld* World = Avatar ? Avatar->GetWorld() : nullptr;
	if (!World || !World->GetPhysicsScene()) { return; }

	const FVector Start = Avatar->GetActorLocation();
	const FVector Forward = Avatar->GetActorForwardVector().GetSafeNormal2D();
	const float HalfAngle = FMath::Min(Values->Angle, 360.f) * 0.5f;
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_Pawn);
	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(Overlaps, Start, FQuat::Identity, ObjectParams,
		FCollisionShape::MakeSphere(Reach), FCollisionQueryParams(SCENE_QUERY_STAT(ProjectRSkillCone), false, Avatar));
	TArray<FHitResult> Hits;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Target = Overlap.GetActor();
		if (!IsValid(Target)) { continue; }
		const FVector Location = Target->GetActorLocation();
		const FVector Direction = (Location - Start).GetSafeNormal2D();
		const float Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Forward, Direction), -1.0, 1.0)));
		if (!Direction.IsNearlyZero() && Values->Angle < 360.f && Angle > HalfAngle + 0.01f) { continue; }
		const FVector Normal = Direction.IsNearlyZero() ? -Forward : -Direction;
		FHitResult& Hit = Hits.Emplace_GetRef(Target, Overlap.GetComponent(), Location, Normal);
		Hit.TraceStart = Start;
		Hit.TraceEnd = Location;
	}

#if ENABLE_DRAW_DEBUG
	if (bDrawHitArea)
	{
		// A planar sector also represents angles above 180 correctly, unlike a 3D cone helper.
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
}
