#include "Combat/ProjectRCrystal.h"
#include "AbilitySystemComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "ProjectRGameplayTags.h"
#include "Sound/SoundBase.h"

using namespace ProjectRGameplayTags;

AProjectRCrystal::AProjectRCrystal()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	SetActorEnableCollision(false);
}

AProjectRCrystal* AProjectRCrystal::FindForSource(UWorld& World, const UAbilitySystemComponent* Source)
{
	if (!IsValid(Source)) { return nullptr; }
	for (TActorIterator<AProjectRCrystal> It(&World); It; ++It)
	{
		if (It->Payload.SourceASC.Get() == Source && !It->IsActorBeingDestroyed()) { return *It; }
	}
	return nullptr;
}

AProjectRCrystal* AProjectRCrystal::Place(UWorld& World, TSubclassOf<AProjectRCrystal> CrystalClass,
	const FVector& Location, const FProjectRDamagePayload& ResonancePayload)
{
	UAbilitySystemComponent* Source = ResonancePayload.SourceASC.Get();
	AActor* Avatar = Source ? Source->GetAvatarActor() : nullptr;
	if (!CrystalClass || Location.ContainsNaN() || !IsValid(Avatar) || Source->HasMatchingGameplayTag(State_Dead))
	{
		return nullptr;
	}
	if (AProjectRCrystal* Previous = FindForSource(World, Source)) { Previous->Destroy(); }
	const FTransform Transform(Location);
	auto* Crystal = World.SpawnActorDeferred<AProjectRCrystal>(CrystalClass, Transform, Avatar, Cast<APawn>(Avatar),
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Crystal) { return nullptr; }
	Crystal->Payload = ResonancePayload;
	Crystal->RemainingResonances = Crystal->MaxResonances;
	Crystal->FinishSpawning(Transform);
	if (!IsValid(Crystal)) { return nullptr; }
	if (!Crystal->HasLiveSource())
	{
		Crystal->Destroy();
		return nullptr;
	}
	Crystal->DeadHandle = Source->RegisterGameplayTagEvent(State_Dead, EGameplayTagEventType::NewOrRemoved)
		.AddUObject(Crystal, &AProjectRCrystal::OnDeadChanged);
	Avatar->OnDestroyed.AddDynamic(Crystal, &AProjectRCrystal::OnSourceDestroyed);
	Crystal->SetLifeSpan(Crystal->Lifetime);
	if (Crystal->RiseVfx) { UNiagaraFunctionLibrary::SpawnSystemAtLocation(&World, Crystal->RiseVfx, Location); }
	return Crystal;
}

bool AProjectRCrystal::HasLiveSource() const
{
	const UAbilitySystemComponent* Source = Payload.SourceASC.Get();
	return Source && IsValid(GetOwner()) && Source->GetAvatarActor() == GetOwner() && !Source->HasMatchingGameplayTag(State_Dead);
}

void AProjectRCrystal::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// The ASC may be removed or assigned another avatar without destroying the owner.
	if (IsValid(this) && !HasLiveSource()) { Destroy(); }
}

void AProjectRCrystal::OnDeadChanged(FGameplayTag Tag, int32 Count)
{
	if (Count > 0) { Destroy(); }
}

void AProjectRCrystal::OnSourceDestroyed(AActor* DestroyedActor)
{
	Destroy();
}

void AProjectRCrystal::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UAbilitySystemComponent* Source = Payload.SourceASC.Get())
	{
		Source->RegisterGameplayTagEvent(State_Dead, EGameplayTagEventType::NewOrRemoved).Remove(DeadHandle);
	}
	if (AActor* Avatar = GetOwner()) { Avatar->OnDestroyed.RemoveDynamic(this, &AProjectRCrystal::OnSourceDestroyed); }
	Super::EndPlay(EndPlayReason);
}

void AProjectRCrystal::ResonateInRadius(UWorld& World, const UAbilitySystemComponent* Source, const FVector& Center, float Radius)
{
	AProjectRCrystal* Crystal = FindForSource(World, Source);
	if (Crystal && FVector::Dist2D(Center, Crystal->GetActorLocation()) <= Radius) { Crystal->Resonate(); }
}

void AProjectRCrystal::Resonate()
{
	if (bResonating || RemainingResonances <= 0 || !IsValid(this) || !HasLiveSource()) { return; }
	TGuardValue<bool> Guard(bResonating, true);
	--RemainingResonances;
	const FVector Center = GetActorLocation();
	Payload.ApplyToRadius(*GetWorld(), Center, ResonanceRadius, true);
	if (!IsValid(this)) { return; }
	if (ResonanceVfx)
	{
		auto* Effect = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), ResonanceVfx, Center,
			GetActorRotation(), FVector::OneVector, true, false);
		if (IsValid(Effect))
		{
			Effect->SetVariableFloat(TEXT("SkillRange"), ResonanceRadius);
			Effect->Activate();
		}
	}
	if (ResonanceSound) { UGameplayStatics::PlaySoundAtLocation(this, ResonanceSound, Center); }
	OnResonated(RemainingResonances);
	if (IsValid(this) && RemainingResonances == 0) { Destroy(); }
}
