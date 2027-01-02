#include "Combat/ProjectRDamagePayload.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Engine/HitResult.h"
#include "GameplayEffect.h"
#include "GenericTeamAgentInterface.h"
#include "Kismet/GameplayStatics.h"
#include "ProjectRCharacterBase.h"
#include "ProjectRGameplayTags.h"
#include "Sound/SoundBase.h"

using namespace ProjectRGameplayTags;

void FProjectRSkillHitState::OnDamage(UAbilitySystemComponent& Source)
{
	if (bConsumed || Source.HasMatchingGameplayTag(State_Dead)) { return; }
	bConsumed = true;
	const auto* Attributes = Source.GetSet<UProjectRAttributeSet>();
	const float Seconds = Attributes ? Attributes->GetSkillHitCooldownReduction() : 0.f;
	if (!(Seconds > 0.f)) { return; }

	FGameplayTagContainer Others;
	Others.AddTag(Cooldown_Skill_Q);
	Others.AddTag(Cooldown_Skill_W);
	Others.AddTag(Cooldown_Skill_E);
	Others.RemoveTag(CooldownTag);
	const auto Query = FGameplayEffectQuery::MakeQuery_MatchAnyOwningTags(Others);
	const float Now = Source.GetWorld()->GetTimeSeconds();
	for (const auto Handle : Source.GetActiveEffects(Query))
	{
		const FActiveGameplayEffect* Effect = Source.GetActiveGameplayEffect(Handle);
		if (!Effect || Effect->GetDuration() <= 0.f || !Effect->Spec.DynamicGrantedTags.HasAnyExact(Others)) { continue; }
		// ModifyActiveEffectStartTime still broadcasts through the effect after CheckDuration.
		if (Effect->GetTimeRemaining(Now) <= Seconds + UE_KINDA_SMALL_NUMBER)
		{
			Source.RemoveActiveGameplayEffect(Handle);
		}
		else
		{
			Source.ModifyActiveEffectStartTime(Handle, -Seconds);
		}
	}
}

bool ProjectRDamage::IsHostile(const AActor* Source, const AActor* Target)
{
	if (!IsValid(Target)) { return false; }
	const IGenericTeamAgentInterface* SourceTeam = Cast<IGenericTeamAgentInterface>(Source);
	const IGenericTeamAgentInterface* TargetTeam = Cast<IGenericTeamAgentInterface>(Target);
	return SourceTeam && TargetTeam && SourceTeam->GetGenericTeamId() != FGenericTeamId::NoTeam
		&& TargetTeam->GetGenericTeamId() != FGenericTeamId::NoTeam
		&& SourceTeam->GetGenericTeamId() != TargetTeam->GetGenericTeamId();
}

bool ProjectRDamage::IsDead(AActor* Target)
{
	const UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
	return TargetASC && TargetASC->HasMatchingGameplayTag(State_Dead);
}

TArray<AActor*> FProjectRDamagePayload::ApplyToRadius(UWorld& World, const FVector& Center, float Radius, bool bPlayHitStop) const
{
	if (!World.GetPhysicsScene() || !FMath::IsFinite(Radius) || Radius <= 0.f) { return {}; }
	TArray<FOverlapResult> Overlaps;
	World.OverlapMultiByObjectType(Overlaps, Center, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeSphere(Radius), FCollisionQueryParams(SCENE_QUERY_STAT(ProjectRDamageRadius), false));
	// The payload deduplicates actors and filters dead and friendly targets.
	TArray<FHitResult> Hits;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		if (AActor* Actor = Overlap.GetActor())
		{
			FHitResult& Hit = Hits.Emplace_GetRef(Actor, Overlap.GetComponent(), Actor->GetActorLocation(),
				(Center - Actor->GetActorLocation()).GetSafeNormal());
			Hit.TraceStart = Center;
			Hit.TraceEnd = Actor->GetActorLocation();
		}
	}
	TArray<FHitResult> FeedbackHits;
	TArray<AActor*> Damaged = ApplyDamage(Hits, FeedbackHits);
	ApplyOnHitEffects(Damaged);
	PlayTargetFeedback(FeedbackHits, bPlayHitStop);
	return Damaged;
}

TArray<AActor*> FProjectRDamagePayload::ApplyDamage(TConstArrayView<FHitResult> Hits, TArray<FHitResult>& OutFeedbackHits) const
{
	return ApplyDamageWithSpec(Hits, OutFeedbackHits, [this] { return DamageSpec; });
}

TArray<AActor*> FProjectRDamagePayload::ApplyDamageWithSpec(TConstArrayView<FHitResult> Hits, TArray<FHitResult>& OutFeedbackHits,
	TFunctionRef<FGameplayEffectSpecHandle()> GetSpec) const
{
	OutFeedbackHits.Reset();
	UAbilitySystemComponent* Source = SourceASC.Get();
	AActor* Avatar = Source ? Source->GetAvatarActor() : nullptr;
	if (!IsValid(Avatar)) { return {}; }
	// A multi sweep reports components, so two colliders on one actor can yield two hits.
	TSet<AActor*> HitActors;
	TArray<AActor*> DamagedActors;
	FGameplayEffectSpecHandle Spec;
	float DamageAmount = 0.f;
	bool bTrackHit = SkillHitState && !SkillHitState->bConsumed;
	for (const FHitResult& Hit : Hits)
	{
		if (!SourceASC.IsValid() || !IsValid(Avatar)) { break; }
		AActor* Target = Hit.GetActor();
		if (!IsValid(Target) || HitActors.Contains(Target))
		{
			continue;
		}
		HitActors.Add(Target);
		if (!ProjectRDamage::IsHostile(Avatar, Target) || ProjectRDamage::IsDead(Target))
		{
			continue;
		}
		UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
		if (!TargetASC)
		{
			continue;
		}
		// Reuse one source-context spec across targets; target requirements stay in the GE.
		if (!Spec.IsValid())
		{
			Spec = GetSpec();
			if (!Spec.IsValid())
			{
				break;
			}
			DamageAmount = Spec.Data->GetSetByCallerMagnitude(SetByCaller_Damage);
			if (bTrackHit)
			{
				FGameplayTagContainer AssetTags;
				Spec.Data->GetAllAssetTags(AssetTags);
				bTrackHit = !AssetTags.HasTag(Damage_Extra);
			}
		}
		// An instant effect blocked by the GE's target tag requirements returns a handle that was not applied.
		// A successful instant effect can still deal zero damage (for example full guard).
		const auto* Attributes = bTrackHit ? TargetASC->GetSet<UProjectRAttributeSet>() : nullptr;
		const float PreviousHealth = Attributes ? Attributes->GetHealth() : 0.f;
		const FActiveGameplayEffectHandle Applied = Source->ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), TargetASC);
		if (Applied.WasSuccessfullyApplied())
		{
			if (IsValid(Attributes) && Attributes->GetHealth() < PreviousHealth && SourceASC.IsValid() && IsValid(Avatar))
			{
				SkillHitState->OnDamage(*Source);
				bTrackHit = false;
			}
			DamagedActors.Add(Target);
			if (Cast<AProjectRCharacterBase>(Target))
			{
				OutFeedbackHits.Add(Hit);
			}
		}
		const FString Result = Applied.WasSuccessfullyApplied() ? FString(TEXT("applied"))
			: FString::Printf(TEXT("ignored (%s)"), TargetASC->HasMatchingGameplayTag(State_Dodge) ? TEXT("Dodge")
				: TargetASC->HasMatchingGameplayTag(Status_Invincible) ? TEXT("Invincible") : TEXT("other"));
		UE_LOG(LogProjectRAbility, Log, TEXT("%s hit %s: damage %g %s"), *Avatar->GetName(), *Target->GetName(), DamageAmount, *Result);
	}
	return DamagedActors;
}

void FProjectRDamagePayload::ApplyOnHitEffects(TConstArrayView<AActor*> Targets) const
{
	UAbilitySystemComponent* Source = SourceASC.Get();
	const AActor* Avatar = Source ? Source->GetAvatarActor() : nullptr;
	if (!IsValid(Avatar)) { return; }
	for (AActor* Target : Targets)
	{
		if (!IsValid(Target)) { continue; }
		UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
		if (!TargetASC) { continue; }
		for (const FGameplayEffectSpecHandle& Spec : OnHitSpecs)
		{
			if (!SourceASC.IsValid() || !IsValid(Avatar)) { return; }
			if (!Spec.IsValid()) { continue; }
			// An earlier on-hit effect may have killed this target.
			const bool bApplied = !ProjectRDamage::IsDead(Target)
				&& Source->ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), TargetASC).WasSuccessfullyApplied();
			UE_LOG(LogProjectRAbility, Log, TEXT("Skill on-hit %s: effect %s, magnitude %g %s"),
				*GetNameSafe(Target), *GetNameSafe(Spec.Data->Def->GetClass()), Spec.Data->GetSetByCallerMagnitude(SetByCaller_Damage),
				bApplied ? TEXT("applied") : TEXT("ignored"));
		}
	}
}

void FProjectRDamagePayload::PlayTargetFeedback(TConstArrayView<FHitResult> Hits, bool bPlayHitStop) const
{
	PlayFeedback(Hits, bPlayHitStop, [](float) {});
}

void FProjectRDamagePayload::PlayFeedback(TConstArrayView<FHitResult> Hits, bool bPlayHitStop, TFunctionRef<void(float)> OnTargetsPlayed) const
{
	if (!bHasFeedback || Hits.IsEmpty()) { return; }
	const UAbilitySystemComponent* Source = SourceASC.Get();
	const AActor* Avatar = Source ? Source->GetAvatarActor() : nullptr;
	if (!IsValid(Avatar)) { return; }
	const FProjectRHitFeedbackRow* Row = &Feedback;
	FProjectRHitFeedbackRow LocalFeedback;
	if (!bPlayHitStop)
	{
		LocalFeedback = *Row;
		LocalFeedback.HitStopTime = 0.f;
		Row = &LocalFeedback;
	}
	int32 TargetCount = 0;
	FVector SoundLocation = FVector::ZeroVector;
	for (const FHitResult& Hit : Hits)
	{
		AProjectRCharacterBase* Target = Cast<AProjectRCharacterBase>(Hit.GetActor());
		if (IsValid(Target) && Target != Avatar)
		{
			if (TargetCount == 0)
			{
				SoundLocation = Target->GetActorLocation();
			}
			Target->ReceiveHitFeedback(*Row, Avatar, Hit);
			++TargetCount;
		}
	}
	OnTargetsPlayed(Row->HitStopTime);
	if (TargetCount > 0 && Row->HitSound)
	{
		UGameplayStatics::PlaySoundAtLocation(Avatar, Row->HitSound.Get(), SoundLocation);
		UE_LOG(LogProjectRFeedback, Verbose, TEXT("Hit sound on %s: sound %s, location %s"),
			*GetNameSafe(Avatar), *GetNameSafe(Row->HitSound.Get()), *SoundLocation.ToString());
	}
	UE_LOG(LogProjectRFeedback, Log, TEXT("%s hit feedback: grade %s, targets %d"), *GetNameSafe(Avatar), *FeedbackGrade.ToString(), TargetCount);
}
