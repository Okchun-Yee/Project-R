#include "Combat/ProjectRDamageArea.h"
#include "AbilitySystemComponent.h"
#include "Combat/ProjectRCrystal.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "ProjectR.h"
#include "Sound/SoundBase.h"

AProjectRDamageArea::AProjectRDamageArea()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	SetActorEnableCollision(false);
}

AProjectRDamageArea* AProjectRDamageArea::Spawn(UWorld& World, TSubclassOf<AProjectRDamageArea> AreaClass,
	const FVector& Center, const FProjectRDamageAreaParams& InParams, bool* OutStarted)
{
	if (OutStarted) { *OutStarted = false; }
	if (!AreaClass || Center.ContainsNaN() || !FMath::IsFinite(InParams.Radius) || InParams.Radius <= 0.f
		|| !FMath::IsFinite(InParams.FirstDelay) || InParams.FirstDelay < 0.f
		|| !FMath::IsFinite(InParams.Interval) || InParams.Interval < 0.f || InParams.HitCount < 0
		|| !FMath::IsFinite(InParams.FinisherDelay) || InParams.FinisherDelay < 0.f)
	{
		UE_LOG(LogProjectR, Warning, TEXT("Invalid damage area class, dimensions or timing"));
		return nullptr;
	}
	const UAbilitySystemComponent* Source = InParams.HitCount > 0
		? InParams.Payload.SourceASC.Get() : InParams.FinisherPayload.SourceASC.Get();
	AActor* Avatar = Source ? Source->GetAvatarActor() : nullptr;
	if (!IsValid(Avatar) || (InParams.HitCount == 0 && !InParams.bFinisher)
		|| (InParams.bFinisher && InParams.FinisherPayload.SourceASC.Get() != Source)) { return nullptr; }

	const FTransform Transform(Center);
	auto* Area = World.SpawnActorDeferred<AProjectRDamageArea>(AreaClass, Transform, Avatar, Cast<APawn>(Avatar),
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Area) { return nullptr; }
	Area->Params = InParams;
	Area->NextHit = InParams.HitCount > 0 ? InParams.FirstDelay : InParams.FinisherDelay;
	Area->bProcessing = true;
	Area->FinishSpawning(Transform);
	if (!IsValid(Area)) { return nullptr; }
	if (OutStarted) { *OutStarted = true; }
	Area->OnAreaStarted(InParams.Radius, InParams.HitCount, InParams.FirstDelay, InParams.Interval);
	if (!IsValid(Area)) { return nullptr; }
	Area->bProcessing = false;
	Area->ProcessHits();
	return IsValid(Area) ? Area : nullptr;
}

void AProjectRDamageArea::Tick(float DeltaSeconds)
{
	if (bProcessing) { return; }
	Super::Tick(DeltaSeconds);
	if (!IsValid(this)) { return; }
	Elapsed += DeltaSeconds;
	ProcessHits();
}

void AProjectRDamageArea::ProcessHits()
{
	TGuardValue<bool> Guard(bProcessing, true);
	while (IsValid(this))
	{
		const bool bFinisher = HitsDone == Params.HitCount;
		const FProjectRDamagePayload& Payload = bFinisher ? Params.FinisherPayload : Params.Payload;
		const UAbilitySystemComponent* Source = Payload.SourceASC.Get();
		if (!Source || !IsValid(GetOwner()) || Source->GetAvatarActor() != GetOwner())
		{
			Destroy();
			return;
		}
		if (Elapsed + UE_SMALL_NUMBER < NextHit) { return; }
		Payload.ApplyToRadius(*GetWorld(), GetActorLocation(), Params.Radius,
			bFinisher ? Params.bHitStopOnFinisher : Params.bHitStopOnHits);
		if (!IsValid(this)) { return; }
		if (HitsDone == 0 && Params.bResonateCrystalOnFirstHit)
		{
			AProjectRCrystal::ResonateInRadius(*GetWorld(), Source, GetActorLocation(), Params.Radius);
			if (!IsValid(this)) { return; }
		}
		PlayImpact(bFinisher);
		OnAreaHit(HitsDone, bFinisher);
		if (!IsValid(this)) { return; }
		if (!bFinisher) { ++HitsDone; }
		if (bFinisher || (HitsDone == Params.HitCount && !Params.bFinisher))
		{
			Destroy();
			return;
		}
		NextHit += HitsDone == Params.HitCount ? Params.FinisherDelay : Params.Interval;
	}
}

void AProjectRDamageArea::PlayImpact(bool bFinisher)
{
	if (UNiagaraSystem* System = bFinisher ? FinisherVfx.Get() : HitVfx.Get())
	{
		auto* Effect = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), System, GetActorLocation(),
			GetActorRotation(), FVector::OneVector, true, false);
		if (IsValid(Effect))
		{
			Effect->SetVariableFloat(TEXT("SkillRange"), Params.Radius);
			Effect->Activate();
		}
	}
	if (USoundBase* Sound = bFinisher ? FinisherSound.Get() : HitSound.Get())
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, GetActorLocation());
	}
}
