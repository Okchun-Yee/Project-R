#include "AbilitySystem/Abilities/ProjectRAbility_SkillShout.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_BattleShout.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Weaken.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "DrawDebugHelpers.h"
#include "Engine/HitResult.h"
#include "GameFramework/Actor.h"
#include "ProjectRGameplayTags.h"

using namespace ProjectRGameplayTags;

UProjectRAbility_SkillShout::UProjectRAbility_SkillShout()
{
	bCastOnActivate = true;
}

void UProjectRAbility_SkillShout::OnAvatarSet(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec)
{
	StopTracking();
	Super::OnAvatarSet(ActorInfo, Spec);
}

void UProjectRAbility_SkillShout::OnRemoveAbility(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec)
{
	StopTracking();
	Super::OnRemoveAbility(ActorInfo, Spec);
}

void UProjectRAbility_SkillShout::OnCastConfirmed()
{
	Super::OnCastConfirmed();
	bApplied = false;
}

void UProjectRAbility_SkillShout::OnHitWindowBegin()
{
	if (bApplied) { return; }
	bApplied = true;
	Super::OnHitWindowBegin();

	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	if (!ASC || ASC->HasMatchingGameplayTag(State_Dead)) { return; }

	const FProjectRSkillRow* Values = GetActiveValues();
	const float Radius = Values ? Values->Range * Values->SizeScale : 0.f;
	const AActor* Avatar = GetAvatarActorFromActorInfo();
	if (Avatar && Radius > 0.f)
	{
		PlayAreaVfx(Radius, 360.f);
	}

	FGameplayEffectContextHandle Context = ASC->MakeEffectContext();
	Context.AddSourceObject(this);
	FGameplayEffectSpec Buff(GetDefault<UProjectRGameplayEffect_BattleShout>(), Context, GetAbilityLevel());
	Buff.SetSetByCallerMagnitude(SetByCaller_Duration, EffectDuration);
	Buff.SetSetByCallerMagnitude(SetByCaller_BaseDamageRate, BaseDamageBonus);
	Buff.SetSetByCallerMagnitude(SetByCaller_AttackSpeedRate, AttackSpeedBonus);
	ASC->ApplyGameplayEffectSpecToSelf(Buff);

	// A previous shout can still affect enemies outside the new circle.
	for (auto It = WeakenHandles.CreateIterator(); It; ++It)
	{
		if (!OwnsWeaken(*It)) { It.RemoveCurrent(); }
	}

	int32 TargetCount = 0;
	if (Avatar && Radius > 0.f)
	{
		const FVector Origin = Avatar->GetActorLocation();
#if ENABLE_DRAW_DEBUG
		if (bDrawShoutArea)
		{
			DrawDebugSphere(GetWorld(), Origin, Radius, 32, FColor::Yellow, false, 1.f);
		}
#endif
		FGameplayEffectSpec Weaken(GetDefault<UProjectRGameplayEffect_Weaken>(), Context, GetAbilityLevel());
		Weaken.SetSetByCallerMagnitude(SetByCaller_Duration, EffectDuration);
		Weaken.SetSetByCallerMagnitude(SetByCaller_BaseDamageRate, 1.f - EnemyDamageReduction);
		TSet<AActor*> Seen;
		for (const FHitResult& Hit : FindTargetsInArea(Origin, Avatar->GetActorForwardVector(), Radius, 360.f))
		{
			AActor* Target = Hit.GetActor();
			if (!IsValid(Target) || Seen.Contains(Target)) { continue; }
			Seen.Add(Target);
			if (!IsHostile(Target) || IsDead(Target)) { continue; }
			auto* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
			if (!TargetASC) { continue; }
			const FActiveGameplayEffectHandle Applied = ASC->ApplyGameplayEffectSpecToTarget(Weaken, TargetASC);
			if (Applied.IsValid())
			{
				WeakenHandles.Add(Applied);
				++TargetCount;
			}
		}
	}
	if (!WeakenHandles.IsEmpty() && !DeathListener.IsValid())
	{
		ObservedASC = ASC;
		DeathListener = ASC->RegisterGameplayTagEvent(State_Dead, EGameplayTagEventType::NewOrRemoved)
			.AddUObject(this, &ThisClass::OnDeathChanged);
	}
	UE_LOG(LogProjectRAbility, Log, TEXT("Battle Shout weakened %d targets for %g seconds"), TargetCount, EffectDuration);
}

bool UProjectRAbility_SkillShout::OwnsWeaken(FActiveGameplayEffectHandle Handle) const
{
	// A different caster can replace the spec without changing the target's handle.
	const auto* TargetASC = Handle.GetOwningAbilitySystemComponent();
	const auto* Effect = TargetASC ? TargetASC->GetActiveGameplayEffect(Handle) : nullptr;
	return Effect && Effect->Spec.GetContext().GetSourceObject() == this;
}

void UProjectRAbility_SkillShout::OnDeathChanged(FGameplayTag Tag, int32 Count)
{
	if (Count > 0) { StopTracking(); }
}

void UProjectRAbility_SkillShout::StopTracking()
{
	if (UAbilitySystemComponent* ASC = ObservedASC.Get())
	{
		ASC->UnregisterGameplayTagEvent(DeathListener, State_Dead, EGameplayTagEventType::NewOrRemoved);
	}
	DeathListener.Reset();
	ObservedASC.Reset();
	for (FActiveGameplayEffectHandle Handle : WeakenHandles)
	{
		if (OwnsWeaken(Handle))
		{
			Handle.GetOwningAbilitySystemComponent()->RemoveActiveGameplayEffect(Handle);
		}
	}
	WeakenHandles.Reset();
}
