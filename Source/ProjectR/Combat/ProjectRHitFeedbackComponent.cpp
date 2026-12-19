#include "Combat/ProjectRHitFeedbackComponent.h"
#include "Combat/ProjectRHitFeedback.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/HitResult.h"
#include "Math/RotationMatrix.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"

UProjectRHitFeedbackComponent::UProjectRHitFeedbackComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UProjectRHitFeedbackComponent::PlayFlash(const FLinearColor& Color, float Duration)
{
	if (Duration <= 0.f) { return; }
	if (!FlashMaterial)
	{
		if (!bMissingMaterialWarningLogged)
		{
			UE_LOG(LogProjectRFeedback, Warning, TEXT("Missing flash material on %s; skipping flash"), *GetNameSafe(GetOwner()));
			bMissingMaterialWarningLogged = true;
		}
		return;
	}
	ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	if (!OwnerCharacter || !OwnerCharacter->GetMesh() || !GetWorld()) { return; }
	if (!FlashInstance) { FlashInstance = UMaterialInstanceDynamic::Create(FlashMaterial, this); }
	FlashInstance->SetVectorParameterValue(TEXT("FlashColor"), Color);
	FlashInstance->SetScalarParameterValue(TEXT("FlashOpacity"), FlashMaxOpacity);
	OwnerCharacter->GetMesh()->SetOverlayMaterial(FlashInstance);
	FlashStartTime = GetWorld()->GetTimeSeconds();
	FlashDuration = Duration;
	SetComponentTickEnabled(true);
	UE_LOG(LogProjectRFeedback, Verbose, TEXT("Flash started on %s for %g"), *OwnerCharacter->GetName(), Duration);
}

void UProjectRHitFeedbackComponent::ResolveSparkPoint(const ACharacter& Target, const FHitResult& Hit, float SurfaceRatio, FVector& OutLocation, FVector& OutNormal)
{
	const UCapsuleComponent* Capsule = Target.GetCapsuleComponent();
	const FVector Center = Capsule->GetComponentLocation();
	FVector Direction = (Hit.TraceStart - Center).GetSafeNormal2D();
	if (Direction.IsNearlyZero()) { Direction = Target.GetActorForwardVector().GetSafeNormal2D(); }
	OutLocation = Center + Direction * Capsule->GetScaledCapsuleRadius() * FMath::Clamp(SurfaceRatio, 0.f, 1.f);
	OutNormal = Direction;
}

void UProjectRHitFeedbackComponent::PlaySpark(UNiagaraSystem* System, float Scale, const FHitResult& Hit)
{
	if (!System || Scale <= 0.f) { return; }
	const ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	if (!OwnerCharacter) { return; }
	FVector Location, Normal;
	ResolveSparkPoint(*OwnerCharacter, Hit, SparkSurfaceRatio, Location, Normal);
	// World-space sparks keep moving during the target's CustomTimeDilation hit stop.
	UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetOwner(), System, Location,
		FRotationMatrix::MakeFromX(Normal).Rotator(), FVector(Scale), true, true, ENCPoolMethod::AutoRelease);
	UE_LOG(LogProjectRFeedback, Verbose, TEXT("Spark on %s: system %s, location %s"),
		*OwnerCharacter->GetName(), *GetNameSafe(System), *Location.ToString());
}

void UProjectRHitFeedbackComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	// Actor dilation can make DeltaTime zero. The flash follows world time instead.
	const float Progress = FMath::Clamp(static_cast<float>(GetWorld()->GetTimeSeconds() - FlashStartTime) / FlashDuration, 0.f, 1.f);
	FlashInstance->SetScalarParameterValue(TEXT("FlashOpacity"), FlashMaxOpacity * (1.f - Progress));
	if (Progress >= 1.f)
	{
		if (ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner()))
		{
			OwnerCharacter->GetMesh()->SetOverlayMaterial(nullptr);
		}
		SetComponentTickEnabled(false);
		UE_LOG(LogProjectRFeedback, Verbose, TEXT("Flash stopped on %s"), *GetNameSafe(GetOwner()));
	}
}

void UProjectRHitFeedbackComponent::StartHitStop(float Duration)
{
	if (Duration <= 0.f || !GetOwner() || !GetWorld()) { return; }
	FTimerManager& Timers = GetWorld()->GetTimerManager();
	if (bHitStopped && Timers.GetTimerRemaining(HitStopTimer) >= Duration) { return; }
	GetOwner()->CustomTimeDilation = 0.f;
	bHitStopped = true;
	Timers.SetTimer(HitStopTimer, this, &UProjectRHitFeedbackComponent::StopHitStop, Duration, false);
	UE_LOG(LogProjectRFeedback, Verbose, TEXT("Hit stop started on %s for %g"), *GetNameSafe(GetOwner()), Duration);
}

void UProjectRHitFeedbackComponent::StopHitStop()
{
	if (!bHitStopped) { return; }
	if (GetWorld()) { GetWorld()->GetTimerManager().ClearTimer(HitStopTimer); }
	if (GetOwner()) { GetOwner()->CustomTimeDilation = 1.f; }
	bHitStopped = false;
	UE_LOG(LogProjectRFeedback, Verbose, TEXT("Hit stop ended on %s"), *GetNameSafe(GetOwner()));
}

void UProjectRHitFeedbackComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopHitStop();
	Super::EndPlay(EndPlayReason);
}
