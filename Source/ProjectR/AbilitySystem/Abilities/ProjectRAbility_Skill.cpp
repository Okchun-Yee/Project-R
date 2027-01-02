#include "AbilitySystem/Abilities/ProjectRAbility_Skill.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "ProjectRGameplayTags.h"
#include "AbilitySystem/ProjectRSkillModifierComponent.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavigationSystem.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

using namespace ProjectRGameplayTags;

UProjectRAbility_Skill::UProjectRAbility_Skill()
{
	SetAssetTags(FGameplayTagContainer(Ability_Skill));
	ActivationBlockedTags.AddTag(State_Casting);
	ActivationBlockedTags.AddTag(State_Dodge);
	ActivationBlockedTags.AddTag(Status_HitStun);
	CancelAbilitiesWithTag.AddTag(Ability_BasicAttack);
	CancelAbilitiesWithTag.AddTag(Ability_Skill);
}

void UProjectRAbility_Skill::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	if (bCastOnActivate)
	{
		ConfirmCast(TriggerEventData);
		return;
	}
	bAiming = true;
	if (AActor* Avatar = GetAvatarActorFromActorInfo())
	{
		AimIndicator = Avatar->FindComponentByClass<UProjectRAimIndicatorComponent>();
		if (AimIndicator.IsValid()) { AimIndicator->BeginAim(this, GetAimShape()); }
	}
	AddDirectTag(State_Aiming);
	UAbilityTask_WaitGameplayEvent* Confirm = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, Event_Input_Confirm, nullptr, false, true);
	Confirm->EventReceived.AddDynamic(this, &UProjectRAbility_Skill::OnConfirm);
	Confirm->ReadyForActivation();
	UAbilityTask_WaitGameplayEvent* Cancel = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, Event_Input_Cancel, nullptr, false, true);
	Cancel->EventReceived.AddDynamic(this, &UProjectRAbility_Skill::OnCancel);
	Cancel->ReadyForActivation();
}

TOptional<FVector> UProjectRAbility_Skill::GetLiveAimLocation() const
{
	const UProjectRAimIndicatorComponent* Indicator = AimIndicator.Get();
	return Indicator && Indicator->IsAimingFor(this) ? Indicator->GetAimLocation() : TOptional<FVector>();
}

FVector UProjectRAbility_Skill::ResolveGroundPoint(const FVector& Start, float Range, float SearchExtent, bool& bInPlace, bool& bProjected) const
{
	FVector Offset = GetConfirmedLocation().Get(Start) - Start;
	Offset.Z = 0.f;
	bInPlace = Offset.IsNearlyZero();
	const FVector Point = Start + Offset.GetClampedToMaxSize(FMath::Max(0.f, Range));
	// Never move an in-place cast to a nearby nav edge.
	bProjected = false;
	if (bInPlace) { return Point; }
	return ProjectGroundPoint(Point, SearchExtent, bProjected);
}

FVector UProjectRAbility_Skill::ProjectGroundPoint(const FVector& Point, float SearchExtent, bool& bProjected) const
{
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	FNavLocation Projected;
	bProjected = Navigation && Navigation->ProjectPointToNavigation(Point, Projected, FVector(FMath::Max(0.f, SearchExtent)));
	return bProjected ? Projected.Location : Point;
}

void UProjectRAbility_Skill::EndAim()
{
	if (AimIndicator.IsValid()) { AimIndicator->EndAim(this); }
	AimIndicator.Reset();
	bAiming = false;
}

void UProjectRAbility_Skill::RestoreCastMoveSpeed()
{
	// Restore the original component even if the avatar has changed.
	if (IsValid(CastMovement)) { CastMovement->MaxWalkSpeed = PreviousMaxWalkSpeed; }
	CastMovement = nullptr;
}

void UProjectRAbility_Skill::ResetRuntimeState()
{
	RestoreCastMoveSpeed();
	StopTrail();
	StopCastVfx();
	StopCastSound();
	Super::ResetRuntimeState();
	SkillHitState.Reset();
	ActiveValues.Reset();
	ConfirmedLocation.Reset();
	ActiveOnHitEffects.Reset();
	ActiveTrailScale = 1.f;
	ActiveEffectScale = 1.f;
	EndAim();
	bCommitted = false;
}

void UProjectRAbility_Skill::OnConfirm(FGameplayEventData Payload)
{
	if (!bAiming)
	{
		UE_LOG(LogProjectRAbility, Log, TEXT("Confirm ignored while casting %s"), *GetClass()->GetName());
		return;
	}
	HandleConfirm(Payload);
}

bool UProjectRAbility_Skill::CommitSkill()
{
	// Commit and hit windows share one snapshot, even when charging commits early.
	if (bCommitted) { return true; }
	ActiveValues = GetCurrentFinalValues();
	ActiveOnHitEffects.Reset();
	ActiveTrailScale = 1.f;
	ActiveEffectScale = 1.f;
	const AActor* Avatar = GetAvatarActorFromActorInfo();
	const UProjectRSkillModifierComponent* Modifiers = Avatar ? Avatar->FindComponentByClass<UProjectRSkillModifierComponent>() : nullptr;
	const FProjectRSkillRow* Base = FindSkillRow();
	if (Base && Modifiers && ActiveValues.IsSet())
	{
		ActiveOnHitEffects = Modifiers->GetOnHitEffects(SkillRow.RowName);
		if (Base->SizeScale > 0.f)
		{
			ActiveEffectScale = ActiveValues->SizeScale / Base->SizeScale;
		}
		const double BaseReach = static_cast<double>(Base->Range) * Base->SizeScale;
		if (!DoesRangeScaleTrail())
		{
			ActiveTrailScale = ActiveEffectScale;
		}
		else if (BaseReach > 0.0)
		{
			ActiveTrailScale = static_cast<float>((static_cast<double>(ActiveValues->Range) * ActiveValues->SizeScale) / BaseReach);
		}
	}
	if (!CommitAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo))
	{
		EndAbilityWithReason(EProjectRAbilityEndReason::Failed, TEXT("Commit failed"));
		return false;
	}
	if (CooldownTag == Cooldown_Skill_Q || CooldownTag == Cooldown_Skill_W || CooldownTag == Cooldown_Skill_E)
	{
		SkillHitState = MakeShared<FProjectRSkillHitState>();
		SkillHitState->CooldownTag = CooldownTag;
	}
	bCommitted = true;
	return IsActive();
}

void UProjectRAbility_Skill::ConfirmCast(const FGameplayEventData* Payload, TOptional<FVector> FallbackLocation)
{
	if (!CommitSkill()) { return; }
	const AActor* Avatar = GetAvatarActorFromActorInfo();
	EndAim();
	// Add the next state first so observers never see an idle gap during this transition.
	AddDirectTag(State_Casting);
	RemoveDirectTag(State_Aiming);
	if (!(CastMoveSpeedRate > 0.f))
	{
		AddDirectTag(Block_Move);
	}
	else if (IsValid(Avatar))
	{
		// Adding Block.Move would abort an existing path or held move.
		CastMovement = Avatar->FindComponentByClass<UCharacterMovementComponent>();
		if (IsValid(CastMovement))
		{
			PreviousMaxWalkSpeed = CastMovement->MaxWalkSpeed;
			CastMovement->MaxWalkSpeed *= CastMoveSpeedRate;
		}
	}
	// Health changes after confirmation must not change protection mid-cast.
	if (ShouldGrantCastSuperArmor()) { AddDirectTag(Status_SuperArmor); }
	FVector Location;
	if (Payload && GetEventLocation(*Payload, Location))
	{
		FallbackLocation = Location;
	}
	ConfirmedLocation = FallbackLocation;
	if (ConfirmedLocation.IsSet()) { FacePoint(*ConfirmedLocation); }
	OnCastConfirmed();
	if (IsActive())
	{
		PlayCastVfx();
		if (IsActive()) { PlayCastSound(); }
		if (IsActive()) { StartCastActionPhase(); }
	}
}

bool UProjectRAbility_Skill::ShouldGrantCastSuperArmor() const
{
	if (bSuperArmorWhileCasting) { return true; }
	const UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	const UProjectRAttributeSet* Attributes = ASC ? ASC->GetSet<UProjectRAttributeSet>() : nullptr;
	return Attributes && Attributes->IsCastSuperArmorHealthMet();
}

void UProjectRAbility_Skill::StartCastActionPhase()
{
	StartActionPhase(Montage, MontagePlayRate, CastDuration);
}

void UProjectRAbility_Skill::OnCancel(FGameplayEventData Payload)
{
	if (bAiming)
	{
		EndAbilityWithReason(EProjectRAbilityEndReason::Finished, TEXT("Aiming canceled by input"));
	}
	else
	{
		UE_LOG(LogProjectRAbility, Log, TEXT("Cancel ignored while casting %s"), *GetClass()->GetName());
	}
}

const FProjectRSkillRow* UProjectRAbility_Skill::FindSkillRow() const
{
	const UDataTable* Table = SkillRow.DataTable;
	if (!Table && SkillRow.RowName.IsNone()) { return nullptr; }
	const FProjectRSkillRow* Row = nullptr;
	if (Table && Table->GetRowStruct() && Table->GetRowStruct()->IsChildOf(FProjectRSkillRow::StaticStruct()))
	{
		Row = Table->FindRow<FProjectRSkillRow>(SkillRow.RowName, TEXT("Skill"), false);
	}
	if (!Row && !bSkillRowWarningLogged)
	{
		UE_LOG(LogProjectRAbility, Warning, TEXT("Skill row on %s: missing table, incompatible row struct or missing row '%s'"), *GetName(), *SkillRow.RowName.ToString());
		bSkillRowWarningLogged = true;
	}
	return Row;
}

TOptional<FProjectRSkillRow> UProjectRAbility_Skill::GetCurrentFinalValues() const
{
	const FProjectRSkillRow* Row = FindSkillRow();
	if (!Row) { return {}; }
	const AActor* Avatar = GetAvatarActorFromActorInfo();
	const UProjectRSkillModifierComponent* Modifiers = Avatar ? Avatar->FindComponentByClass<UProjectRSkillModifierComponent>() : nullptr;
	// Flat rune and item bonuses must stay outside the base multiplier.
	FProjectRSkillRow Base = *Row;
	Base.Damage *= UProjectRAttributeSet::ReadBaseDamageRate(GetAbilitySystemComponentFromActorInfo());
	return Modifiers ? Modifiers->GetFinalValues(SkillRow.RowName, Base) : Base;
}

float UProjectRAbility_Skill::GetCooldownDuration() const
{
	// The snapshot is set before CommitAbility, which queries the cooldown too.
	if (IsActive() && ActiveValues.IsSet()) { return ActiveValues->Cooldown; }
	const TOptional<FProjectRSkillRow> Values = GetCurrentFinalValues();
	return Values.IsSet() ? Values->Cooldown : Super::GetCooldownDuration();
}

TArray<FHitResult> UProjectRAbility_Skill::FindTargetsInArea(const FVector& Origin, const FVector& Forward, float Radius, float AngleDegrees) const
{
	if (!(Radius > 0.f) || !(AngleDegrees > 0.f)) { return {}; }
	AActor* Avatar = GetAvatarActorFromActorInfo();
	UWorld* World = Avatar ? Avatar->GetWorld() : nullptr;
	if (!World || !World->GetPhysicsScene()) { return {}; }

	const float HalfAngle = FMath::Min(AngleDegrees, 360.f) * 0.5f;
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_Pawn);
	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(Overlaps, Origin, FQuat::Identity, ObjectParams,
		FCollisionShape::MakeSphere(Radius), FCollisionQueryParams(SCENE_QUERY_STAT(ProjectRSkillArea), false, Avatar));
	TArray<FHitResult> Hits;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Target = Overlap.GetActor();
		if (!IsValid(Target)) { continue; }
		const FVector Location = Target->GetActorLocation();
		const FVector Direction = (Location - Origin).GetSafeNormal2D();
		if (!Direction.IsNearlyZero() && AngleDegrees < 360.f)
		{
			const float Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Forward, Direction), -1.0, 1.0)));
			if (Angle > HalfAngle + 0.01f) { continue; }
		}
		const FVector Normal = Direction.IsNearlyZero() ? -Forward : -Direction;
		FHitResult& Hit = Hits.Emplace_GetRef(Target, Overlap.GetComponent(), Location, Normal);
		Hit.TraceStart = Origin;
		Hit.TraceEnd = Location;
	}
	return Hits;
}

void UProjectRAbility_Skill::AddOnHitSpecs(FProjectRDamagePayload& Payload)
{
	for (const FProjectRSkillOnHitEffect& Entry : ActiveOnHitEffects)
	{
		FGameplayEffectSpecHandle Spec = MakeOutgoingGameplayEffectSpec(Entry.Effect, GetAbilityLevel());
		if (Spec.IsValid())
		{
			Spec.Data->SetSetByCallerMagnitude(SetByCaller_Damage, Entry.Magnitude);
			Spec.Data->AddDynamicAssetTag(Damage_Extra);
			Payload.OnHitSpecs.Add(Spec);
		}
	}
}

FProjectRDamagePayload UProjectRAbility_Skill::MakeDamagePayload(float DamageAmount)
{
	FProjectRDamagePayload Payload = Super::MakeDamagePayload(DamageAmount);
	AddOnHitSpecs(Payload);
	return Payload;
}

void UProjectRAbility_Skill::ApplyOnHitEffects(TConstArrayView<AActor*> DamagedActors)
{
	if (DamagedActors.IsEmpty() || ActiveOnHitEffects.IsEmpty()) { return; }
	FProjectRDamagePayload Payload;
	Payload.SourceASC = GetAbilitySystemComponentFromActorInfo();
	if (!Payload.SourceASC.IsValid()) { return; }
	AddOnHitSpecs(Payload);
	Payload.ApplyOnHitEffects(DamagedActors);
}

void UProjectRAbility_Skill::OnHitWindowBegin()
{
	Super::OnHitWindowBegin();
	StopTrail();
	AActor* Avatar = GetAvatarActorFromActorInfo();
	// Prefer the character body mesh; another skeletal mesh (for example a weapon) may be found first otherwise.
	const ACharacter* Character = Cast<ACharacter>(Avatar);
	USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : Avatar ? Avatar->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
	if (!TrailVfx || !Mesh) { return; }
	FName Socket = TrailSocket;
	if (!Socket.IsNone() && !Mesh->DoesSocketExist(Socket))
	{
		if (!bTrailSocketWarningLogged)
		{
			UE_LOG(LogProjectRAbility, Warning, TEXT("Skill trail on %s: missing socket '%s'; attaching to mesh root"), *GetName(), *Socket.ToString());
			bTrailSocketWarningLogged = true;
		}
		Socket = NAME_None;
	}
	ActiveTrail = UNiagaraFunctionLibrary::SpawnSystemAttached(TrailVfx, Mesh, Socket, TrailLocationOffset,
		TrailRotationOffset, EAttachLocation::KeepRelativeOffset, false, false);
	if (ActiveTrail)
	{
		ActiveTrail->SetVariableFloat(TrailScaleParameter, ActiveTrailScale);
		ActiveTrail->Activate();
	}
}

void UProjectRAbility_Skill::OnHitWindowEnd()
{
	StopTrail();
	Super::OnHitWindowEnd();
}

void UProjectRAbility_Skill::StopTrail()
{
	if (IsValid(ActiveTrail))
	{
		// Existing particles fade out; the component destroys itself afterwards.
		ActiveTrail->SetAutoDestroy(true);
		ActiveTrail->Deactivate();
	}
	ActiveTrail = nullptr;
}

void UProjectRAbility_Skill::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (IsEndAbilityValid(Handle, ActorInfo) && ScopeLockCount == 0)
	{
		EndAim();
		RestoreCastMoveSpeed();
		StopTrail();
		StopCastVfx();
		StopCastSound();
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UProjectRAbility_Skill::PlayCastVfx()
{
	StopCastVfx();
	if (!CastVfx) { return; }
	AActor* Avatar = GetAvatarActorFromActorInfo();
	const ACharacter* Character = Cast<ACharacter>(Avatar);
	USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : Avatar ? Avatar->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
	if (!Mesh) { return; }
	FName Socket = CastVfxSocket;
	if (!Socket.IsNone() && !Mesh->DoesSocketExist(Socket))
	{
		if (!bCastSocketWarningLogged)
		{
			UE_LOG(LogProjectRAbility, Warning, TEXT("Skill cast effect on %s: missing socket '%s'; attaching to mesh root"), *GetName(), *Socket.ToString());
			bCastSocketWarningLogged = true;
		}
		Socket = NAME_None;
	}
	ActiveCastVfx = UNiagaraFunctionLibrary::SpawnSystemAttached(CastVfx, Mesh, Socket, CastVfxLocationOffset,
		CastVfxRotationOffset, EAttachLocation::KeepRelativeOffset, true, false);
	if (IsValid(ActiveCastVfx))
	{
		ActiveCastVfx->SetVariableFloat(TrailScaleParameter, ActiveEffectScale);
		ActiveCastVfx->Activate();
	}
}

void UProjectRAbility_Skill::StopCastVfx()
{
	if (IsValid(ActiveCastVfx))
	{
		ActiveCastVfx->SetAutoDestroy(true);
		ActiveCastVfx->Deactivate();
	}
	ActiveCastVfx = nullptr;
}

void UProjectRAbility_Skill::PlayCastSound()
{
	StopCastSound();
	if (!CastSound) { return; }

	AActor* Avatar = GetAvatarActorFromActorInfo();
	USceneComponent* Root = Avatar ? Avatar->GetRootComponent() : nullptr;
	if (!Root) { return; }

	ActiveCastSound = UGameplayStatics::SpawnSoundAttached(CastSound, Root, NAME_None, FVector::ZeroVector,
		FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, /*bStopWhenAttachedToDestroyed=*/true);
}

void UProjectRAbility_Skill::StopCastSound()
{
	if (IsValid(ActiveCastSound))
	{
		if (CastSoundFadeOut > 0.f)
		{
			ActiveCastSound->FadeOut(CastSoundFadeOut, 0.f);
		}
		else
		{
			ActiveCastSound->Stop();
		}
	}
	ActiveCastSound = nullptr;
}

void UProjectRAbility_Skill::PlayAreaVfx(float Radius, float AngleDegrees)
{
	if (!AreaVfx || !(Radius > 0.f) || !(AngleDegrees > 0.f)) { return; }
	const AActor* Avatar = GetAvatarActorFromActorInfo();
	if (!IsValid(Avatar)) { return; }
	UWorld* World = Avatar->GetWorld();
	if (!IsValid(World)) { return; }

	FVector Feet = Avatar->GetActorLocation();
	if (const ACharacter* Character = Cast<ACharacter>(Avatar))
	{
		Feet.Z -= Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	}
	const FRotator Rotation(0.f, Avatar->GetActorRotation().Yaw, 0.f);
	UNiagaraComponent* Effect = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, AreaVfx,
		Feet + Rotation.RotateVector(AreaVfxLocationOffset), Rotation, FVector::OneVector, true, false);
	if (IsValid(Effect))
	{
		Effect->SetVariableFloat(AreaRangeParameter, Radius);
		Effect->SetVariableFloat(AreaAngleParameter, FMath::Min(AngleDegrees, 360.f));
		Effect->Activate();
	}
}

void UProjectRAbility_Skill::PlayImpactVfx(const FVector& Location, const FRotator& Rotation)
{
	if (!ImpactVfx) { return; }
	UNiagaraComponent* Effect = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), ImpactVfx,
		Location + Rotation.RotateVector(ImpactVfxLocationOffset),
		(Rotation.Quaternion() * ImpactVfxRotationOffset.Quaternion()).Rotator(), FVector::OneVector, true, false);
	if (IsValid(Effect))
	{
		Effect->SetVariableFloat(TrailScaleParameter, ActiveEffectScale);
		Effect->Activate();
	}
}
