#include "AbilitySystem/Abilities/ProjectRAbility_BasicAttackProjectile.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "Combat/ProjectRProjectile.h"

UProjectRAbility_BasicAttackProjectile::UProjectRAbility_BasicAttackProjectile()
{
	Damage = 8.f;
	AttackRange = 800.f;
	ProjectileClass = AProjectRProjectile::StaticClass();
}

void UProjectRAbility_BasicAttackProjectile::ResetRuntimeState()
{
	Super::ResetRuntimeState();
	bFired = false;
}

void UProjectRAbility_BasicAttackProjectile::OnHitWindowBegin()
{
	AActor* Avatar = GetAvatarActorFromActorInfo();
	if (bFired || !IsValid(Avatar) || !GetWorld()) { return; }
	bFired = true;
	FProjectRProjectileParams Params;
	Params.Payload = MakeDamagePayload(Damage * UProjectRAttributeSet::ReadBaseDamageRate(GetAbilitySystemComponentFromActorInfo()));
	Params.Direction = Avatar->GetActorForwardVector();
	Params.Speed = ProjectileSpeed;
	Params.MaxRange = ProjectileRange;
	Params.Radius = ProjectileRadius;
	AProjectRProjectile::Launch(*GetWorld(), ProjectileClass, Avatar->GetActorLocation(), Params);
}
