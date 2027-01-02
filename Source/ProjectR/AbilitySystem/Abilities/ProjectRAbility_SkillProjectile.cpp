#include "AbilitySystem/Abilities/ProjectRAbility_SkillProjectile.h"
#include "Combat/ProjectRProjectile.h"

UProjectRAbility_SkillProjectile::UProjectRAbility_SkillProjectile()
{
	ProjectileClass = AProjectRProjectile::StaticClass();
	StageTimes = {0.4f, 0.8f};
	StageDamageRates = {0.375f, 0.625f, 1.f};
	StageExplosionRadii = {150.f, 200.f, 250.f};
}

FProjectRAimShape UProjectRAbility_SkillProjectile::GetAimShape() const
{
	const auto Values = GetCurrentFinalValues();
	if (!Values.IsSet()) { return {}; }
	return {EProjectRAimShape::Line, Values->Range, 0.f, ProjectileRadius};
}

void UProjectRAbility_SkillProjectile::OnCastConfirmed()
{
	Super::OnCastConfirmed();
	bLaunchPending = true;
}

void UProjectRAbility_SkillProjectile::OnHitWindowBegin()
{
	Super::OnHitWindowBegin();
	const FProjectRSkillRow* Values = GetActiveValues();
	const AActor* Avatar = GetAvatarActorFromActorInfo();
	if (!IsActive() || !bLaunchPending || !Values || !IsValid(Avatar)) { return; }
	bLaunchPending = false;

	FProjectRProjectileParams Params;
	Params.Direction = Avatar->GetActorForwardVector();
	Params.MaxRange = Values->Range;
	Params.Speed = ProjectileSpeed;
	Params.Radius = ProjectileRadius;
	Params.ExplosionRadius = StageValue(StageExplosionRadii, 0.f) * Values->SizeScale;
	Params.Payload = MakeDamagePayload(Values->Damage * StageValue(StageDamageRates, 1.f));
	AProjectRProjectile::Launch(*GetWorld(), ProjectileClass, Avatar->GetActorLocation(), Params);
}
