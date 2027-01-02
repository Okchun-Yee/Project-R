#include "Combat/ProjectRProjectile.h"
#include "AbilitySystemComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/HitResult.h"
#include "Combat/ProjectRCrystal.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "ProjectR.h"
#include "Sound/SoundBase.h"

namespace ProjectRProjectile
{
bool BelongsToPawn(const AActor* Actor)
{
	for (const AActor* Parent = Actor; Parent; Parent = Parent->GetAttachParentActor())
	{
		for (const AActor* Owner = Parent; Owner; Owner = Owner->GetOwner())
		{
			if (Owner->IsA<APawn>()) { return true; }
		}
	}
	return false;
}

bool TraceWall(UWorld& World, const FVector& Start, const FVector& End, FCollisionQueryParams Query, FHitResult& OutHit)
{
	FCollisionResponseParams Response;
	Response.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	// A channel trace stops at the first blocker, even if it belongs to a weapon.
	while (World.LineTraceSingleByChannel(OutHit, Start, End, ECC_WorldDynamic, Query, Response))
	{
		if (!BelongsToPawn(OutHit.GetActor())) { return true; }
		Query.AddIgnoredActor(OutHit.GetActor());
	}
	return false;
}
}

AProjectRProjectile::AProjectRProjectile()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

AProjectRProjectile* AProjectRProjectile::Launch(UWorld& World, TSubclassOf<AProjectRProjectile> ProjectileClass,
	const FVector& Start, const FProjectRProjectileParams& InParams)
{
	if (!ProjectileClass || !FMath::IsFinite(InParams.Speed) || InParams.Speed <= 0.f
		|| !FMath::IsFinite(InParams.MaxRange) || InParams.MaxRange <= 0.f
		|| !FMath::IsFinite(InParams.Radius) || InParams.Radius <= 0.f
		|| !FMath::IsFinite(InParams.ExplosionRadius) || InParams.ExplosionRadius < 0.f
		|| InParams.Direction.ContainsNaN() || InParams.Direction.GetSafeNormal2D().IsZero())
	{
		UE_LOG(LogProjectR, Warning, TEXT("Invalid projectile class, direction or dimensions"));
		return nullptr;
	}
	const FVector Direction = InParams.Direction.GetSafeNormal2D();
	const UAbilitySystemComponent* Source = InParams.Payload.SourceASC.Get();
	AActor* Avatar = Source ? Source->GetAvatarActor() : nullptr;
	const FTransform Transform(Direction.Rotation(), Start);
	AProjectRProjectile* Shot = World.SpawnActorDeferred<AProjectRProjectile>(ProjectileClass, Transform,
		Avatar, Cast<APawn>(Avatar), ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Shot) { return nullptr; }
	Shot->Params = InParams;
	Shot->Params.Direction = Direction;
	Shot->RemainingRange = InParams.MaxRange;
	Shot->FinishSpawning(Transform);
	return IsValid(Shot) ? Shot : nullptr;
}

void AProjectRProjectile::Tick(float DeltaSeconds)
{
	if (bFinished) { return; }
	Super::Tick(DeltaSeconds);
	if (bFinished || !IsValid(this) || DeltaSeconds <= 0.f) { return; }

	const FVector Start = GetActorLocation();
	const double Step = FMath::Min(RemainingRange, double(Params.Speed) * DeltaSeconds);
	const FVector End = Start + Params.Direction * Step;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(ProjectRProjectile), false, this);
	Query.AddIgnoredActor(GetOwner());
	FHitResult Wall;
	const bool bPhysics = GetWorld()->GetPhysicsScene() != nullptr;
	const bool bWall = bPhysics && ProjectRProjectile::TraceWall(*GetWorld(), Start, End, Query, Wall);

	const FHitResult* Target = nullptr;
	TArray<FHitResult> Hits;
	if (bPhysics && IsValid(GetOwner()) && Params.Payload.SourceASC.IsValid())
	{
		Query.bFindInitialOverlaps = true;
		GetWorld()->SweepMultiByObjectType(Hits, Start, End, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
			FCollisionShape::MakeSphere(Params.Radius), Query);
		for (const FHitResult& Hit : Hits)
		{
			if ((bWall && Hit.Time > Wall.Time) || (Target && Hit.Time >= Target->Time)) { continue; }
			if (ProjectRDamage::IsHostile(GetOwner(), Hit.GetActor()) && !ProjectRDamage::IsDead(Hit.GetActor()))
			{
				Target = &Hit;
			}
		}
	}
	if (Params.ExplosionRadius > 0.f && IsValid(GetOwner()))
	{
		const AProjectRCrystal* Crystal = AProjectRCrystal::FindForSource(*GetWorld(), Params.Payload.SourceASC.Get());
		if (Crystal && Crystal->GetOwner() == GetOwner())
		{
			const FVector Point = Crystal->GetActorLocation();
			const double Along = FMath::Clamp(FVector::DotProduct(Point - Start, Params.Direction), 0.0, Step);
			const FVector Closest = Start + Params.Direction * Along;
			if ((!Target || Along < Target->Time * Step) && (!bWall || Along < Wall.Time * Step)
				&& FVector::DistSquared2D(Point, Closest) <= FMath::Square(double(Params.Radius) + Crystal->GetTouchRadius()))
			{
				Finish(Closest, nullptr);
				return;
			}
		}
	}
	RemainingRange -= Step;
	if (Target) { Finish(Target->Location, Target); }
	else if (bWall) { Finish(Wall.Location, nullptr); }
	else if (RemainingRange <= 0.0) { Finish(End, nullptr); }
	else { SetActorLocation(End); }
}

void AProjectRProjectile::DamageTargets(TConstArrayView<FHitResult> Hits)
{
	const UAbilitySystemComponent* Source = Params.Payload.SourceASC.Get();
	if (!Source || !IsValid(GetOwner()) || Source->GetAvatarActor() != GetOwner()) { return; }
	TArray<FHitResult> DamagedHits;
	const TArray<AActor*> Damaged = Params.Payload.ApplyDamage(Hits, DamagedHits);
	Params.Payload.ApplyOnHitEffects(Damaged);
	Params.Payload.PlayTargetFeedback(DamagedHits, true);
}

void AProjectRProjectile::Explode(const FVector& Location)
{
	const UAbilitySystemComponent* Source = Params.Payload.SourceASC.Get();
	if (!Source || !IsValid(GetOwner()) || Source->GetAvatarActor() != GetOwner()) { return; }
	UWorld& World = *GetWorld();
	Params.Payload.ApplyToRadius(World, Location, Params.ExplosionRadius, true);
	AProjectRCrystal::ResonateInRadius(World, Params.Payload.SourceASC.Get(), Location, Params.ExplosionRadius);
}

void AProjectRProjectile::Finish(const FVector& Location, const FHitResult* TargetHit)
{
	// Claim the impact before movement, damage or Blueprint callbacks can re-enter Tick.
	bFinished = true;
	SetActorTickEnabled(false);
	SetActorLocation(Location);
	if (!IsValid(this)) { return; }
	if (Params.ExplosionRadius > 0.f) { Explode(Location); }
	else if (TargetHit) { DamageTargets(MakeArrayView(TargetHit, 1)); }
	if (!IsValid(this)) { return; }

	if (ImpactVfx)
	{
		UNiagaraComponent* Effect = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), ImpactVfx,
			Location, GetActorRotation(), FVector::OneVector, true, false);
		if (IsValid(Effect))
		{
			Effect->SetVariableFloat(TEXT("SkillRange"), Params.ExplosionRadius);
			Effect->Activate();
		}
	}
	if (ImpactSound) { UGameplayStatics::PlaySoundAtLocation(this, ImpactSound, Location); }
	OnImpact(Location, TargetHit != nullptr);
	if (IsValid(this)) { Destroy(); }
}
