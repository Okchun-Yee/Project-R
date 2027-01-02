#include "AI/ProjectREnemyAIController.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "GameplayEffect.h"
#include "Components/StateTreeAIComponent.h"
#include "Enemy/ProjectREnemy.h"
#include "Enemy/ProjectREnemyData.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GenericTeamAgentInterface.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "ProjectRGameplayTags.h"
#include "StateTree.h"
#include "StateTreeReference.h"

DEFINE_LOG_CATEGORY(LogProjectRAI);

using namespace ProjectRGameplayTags;

AProjectREnemyAIController::AProjectREnemyAIController()
{
	StateTreeComponent = CreateDefaultSubobject<UStateTreeAIComponent>(TEXT("StateTreeComponent"));
	StateTreeComponent->SetStartLogicAutomatically(false);
	BrainComponent = StateTreeComponent;
	bStartAILogicOnPossess = false;
	bStopAILogicOnUnposses = false;
}

const UProjectREnemyData* AProjectREnemyAIController::GetEnemyData() const
{
	const AProjectREnemy* Enemy = Cast<AProjectREnemy>(GetPawn());
	return Enemy ? Enemy->GetEnemyData() : nullptr;
}

void AProjectREnemyAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	if (!InPawn || GetPawn() != InPawn) { return; }
	ResetHitChase();
	const ACharacter* EnemyCharacter = Cast<ACharacter>(InPawn);
	const UCharacterMovementComponent* Movement = EnemyCharacter ? EnemyCharacter->GetCharacterMovement() : nullptr;
	DefaultMoveSpeed = Movement ? Movement->MaxWalkSpeed : 0.f;
	bStoppedForDeath = false;
	bPausedForHitStun = false;
	PausedMoveRequest = FAIRequestID::InvalidRequest;
	// StopLogic keeps StateTree's paused bit. Clear it only for a new possession.
	if (StateTreeComponent->IsPaused()) { StateTreeComponent->ResumeLogic(TEXT("New possession")); }
	HomeLocation = InPawn->GetActorLocation();
	StateTreeComponent->RemoveLinkedStateTreeOverrides(AI_State_Combat);
	RegisteredASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(InPawn);
	if (UAbilitySystemComponent* ASC = RegisteredASC.Get())
	{
		DeadTagHandle = ASC->RegisterGameplayTagEvent(State_Dead, EGameplayTagEventType::NewOrRemoved)
			.AddUObject(this, &ThisClass::OnDeadTagChanged);
		HitStunTagHandle = ASC->RegisterGameplayTagEvent(Status_HitStun, EGameplayTagEventType::NewOrRemoved)
			.AddUObject(this, &ThisClass::OnHitStunTagChanged);
		EffectAppliedHandle = ASC->OnGameplayEffectAppliedDelegateToSelf.AddUObject(this, &ThisClass::OnEffectApplied);
		OnDeadTagChanged(State_Dead, ASC->GetTagCount(State_Dead));
	}
	const UProjectREnemyData* Data = GetEnemyData();
	if (!Data || !Data->StateTree)
	{
		if (RegisteredASC.IsValid()) { OnHitStunTagChanged(Status_HitStun, RegisteredASC->GetTagCount(Status_HitStun)); }
		UE_LOG(LogProjectRAI, Warning, TEXT("No enemy StateTree on %s; AI logic disabled"), *GetNameSafe(InPawn));
		return;
	}
	StateTreeComponent->SetStateTree(Data->StateTree);
	if (Data->CombatStateTree)
	{
		// Linked states resolve this tag to the enemy-specific combat tree.
		FStateTreeReference CombatReference;
		CombatReference.SetStateTree(Data->CombatStateTree);
		StateTreeComponent->AddLinkedStateTreeOverrides(AI_State_Combat, CombatReference);
	}
	if (!bStoppedForDeath)
	{
		StateTreeComponent->StartLogic();
		UE_LOG(LogProjectRAI, Log, TEXT("Enemy logic start: %s"), *GetNameSafe(InPawn));
	}
	if (RegisteredASC.IsValid()) { OnHitStunTagChanged(Status_HitStun, RegisteredASC->GetTagCount(Status_HitStun)); }
}

void AProjectREnemyAIController::ApplyMoveSpeed(float RequestedSpeed)
{
	ACharacter* EnemyCharacter = Cast<ACharacter>(GetPawn());
	UCharacterMovementComponent* Movement = EnemyCharacter ? EnemyCharacter->GetCharacterMovement() : nullptr;
	if (!Movement)
	{
		UE_LOG(LogProjectRAI, Verbose, TEXT("Enemy move speed skipped: no character movement on %s"), *GetNameSafe(GetPawn()));
		return;
	}
	const float PreviousSpeed = Movement->MaxWalkSpeed;
	Movement->MaxWalkSpeed = RequestedSpeed > 0.f ? RequestedSpeed : DefaultMoveSpeed;
	UE_LOG(LogProjectRAI, Verbose, TEXT("Enemy move speed: %s %.1f -> %.1f (requested %.1f)"),
		*GetNameSafe(GetPawn()), PreviousSpeed, Movement->MaxWalkSpeed, RequestedSpeed);
}

void AProjectREnemyAIController::UnregisterPawnTags()
{
	if (UAbilitySystemComponent* ASC = RegisteredASC.Get())
	{
		ASC->RegisterGameplayTagEvent(State_Dead, EGameplayTagEventType::NewOrRemoved).Remove(DeadTagHandle);
		ASC->RegisterGameplayTagEvent(Status_HitStun, EGameplayTagEventType::NewOrRemoved).Remove(HitStunTagHandle);
		ASC->OnGameplayEffectAppliedDelegateToSelf.Remove(EffectAppliedHandle);
	}
	EffectAppliedHandle.Reset();
	ResetHitChase();
	DeadTagHandle.Reset();
	HitStunTagHandle.Reset();
	RegisteredASC.Reset();
}

void AProjectREnemyAIController::OnUnPossess()
{
	UnregisterPawnTags();
	StopEnemyLogic(TEXT("Unpossessed"));
	Super::OnUnPossess();
}

void AProjectREnemyAIController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnregisterPawnTags();
	Super::EndPlay(EndPlayReason);
}

void AProjectREnemyAIController::OnDeadTagChanged(FGameplayTag Tag, int32 NewCount)
{
	if (NewCount > 0 && !bStoppedForDeath)
	{
		bStoppedForDeath = true;
		StopEnemyLogic(TEXT("Dead"));
	}
}

void AProjectREnemyAIController::OnHitStunTagChanged(FGameplayTag Tag, int32 NewCount)
{
	if (bStoppedForDeath || !GetPawn() || !RegisteredASC.IsValid()) { return; }
	const bool bShouldPause = NewCount > 0;
	if (bShouldPause == bPausedForHitStun) { return; }
	bPausedForHitStun = bShouldPause;
	UPathFollowingComponent* PathFollowing = GetPathFollowingComponent();
	if (bShouldPause)
	{
		StateTreeComponent->PauseLogic(TEXT("Hit stun"));
		if (PathFollowing && (PathFollowing->GetStatus() == EPathFollowingStatus::Moving
			|| PathFollowing->GetStatus() == EPathFollowingStatus::Waiting))
		{
			PausedMoveRequest = PathFollowing->GetCurrentRequestId();
			PathFollowing->PauseMove(PausedMoveRequest);
		}
		UE_LOG(LogProjectRAI, Log, TEXT("Enemy hit stun pause: %s"), *GetNameSafe(GetPawn()));
	}
	else
	{
		// Resume only the request we paused, never a replacement move.
		const FAIRequestID RequestToResume = PausedMoveRequest;
		PausedMoveRequest = FAIRequestID::InvalidRequest;
		if (PathFollowing && RequestToResume.IsValid()
			&& PathFollowing->GetCurrentRequestId() == RequestToResume
			&& PathFollowing->GetStatus() == EPathFollowingStatus::Paused)
		{
			PathFollowing->ResumeMove(RequestToResume);
		}
		// A failed resume can finish the path and invoke gameplay callbacks.
		if (bStoppedForDeath || !GetPawn() || !RegisteredASC.IsValid() || bPausedForHitStun) { return; }
		StateTreeComponent->ResumeLogic(TEXT("Hit stun ended"));
		UE_LOG(LogProjectRAI, Log, TEXT("Enemy hit stun resume: %s"), *GetNameSafe(GetPawn()));
	}
}

void AProjectREnemyAIController::StopEnemyLogic(const FString& Reason)
{
	// Clear ownership before stopping; callbacks during stop must not resume us.
	bPausedForHitStun = false;
	PausedMoveRequest = FAIRequestID::InvalidRequest;
	StateTreeComponent->StopLogic(Reason);
	StopMovement();
	ResetHitChase();
	Target.Reset();
	TargetDistance = 0.f;
	bInAttackRange = false;
	UE_LOG(LogProjectRAI, Log, TEXT("Enemy logic stop: %s (%s)"), *GetNameSafe(GetPawn()), *Reason);
}

bool AProjectREnemyAIController::IsUsableTarget(AActor* Candidate) const
{
	if (!IsValid(Candidate) || !GetPawn()) { return false; }
	const auto* SourceTeam = Cast<IGenericTeamAgentInterface>(GetPawn());
	const auto* CandidateTeam = Cast<IGenericTeamAgentInterface>(Candidate);
	if (!SourceTeam || !CandidateTeam || SourceTeam->GetGenericTeamId() == FGenericTeamId::NoTeam
		|| CandidateTeam->GetGenericTeamId() == FGenericTeamId::NoTeam
		|| SourceTeam->GetGenericTeamId() == CandidateTeam->GetGenericTeamId()) { return false; }
	const UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Candidate);
	return !ASC || !ASC->HasMatchingGameplayTag(State_Dead);
}

void AProjectREnemyAIController::ResetHitChase()
{
	HitAttacker.Reset();
	ChaseEndTime = 0.0;
}

void AProjectREnemyAIController::OnEffectApplied(UAbilitySystemComponent* Source, const FGameplayEffectSpec& Spec,
	FActiveGameplayEffectHandle Handle)
{
	const UProjectREnemyData* Data = GetEnemyData();
	if (bStoppedForDeath || !Data || Data->DetectionRadius <= 0.f || Data->HitChaseDuration <= 0.f) { return; }
	// Instant effects have already executed and the attribute set has consumed IncomingDamage.
	const auto* Damage = Spec.GetModifiedAttribute(UProjectRAttributeSet::GetIncomingDamageAttribute());
	if (!Damage || Damage->TotalMagnitude <= 0.f) { return; }
	AActor* Attacker = IsValid(Source) ? Source->GetAvatarActor() : nullptr;
	if (!IsUsableTarget(Attacker)) { return; }
	HitAttacker = Attacker;
	ChaseEndTime = GetWorld()->GetTimeSeconds() + Data->HitChaseDuration;
}

void AProjectREnemyAIController::UpdateTarget()
{
	AActor* Previous = Target.Get();
	AActor* Candidate = nullptr;
	const UProjectREnemyData* Data = GetEnemyData();
	const bool bDetect = Data && Data->DetectionRadius > 0.f && !bStoppedForDeath;
	if (bDetect && Data->HitChaseDuration > 0.f && GetWorld()->GetTimeSeconds() < ChaseEndTime
		&& IsUsableTarget(HitAttacker.Get()))
	{
		Candidate = HitAttacker.Get();
	}
	else
	{
		ResetHitChase();
	}
	if (bDetect && !Candidate)
	{
		for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			if (APlayerController* PC = It->Get(); PC && PC->IsLocalController())
			{
				Candidate = PC->GetPawn();
				break;
			}
		}
		if (IsUsableTarget(Candidate))
		{
			const float Distance = FVector::Dist2D(GetPawn()->GetActorLocation(), Candidate->GetActorLocation());
			// A retained target uses the outer radius to avoid boundary oscillation.
			const float Radius = Candidate == Previous ? FMath::Max(Data->DetectionRadius, Data->LoseRadius) : Data->DetectionRadius;
			if (Distance > Radius) { Candidate = nullptr; }
		}
		else { Candidate = nullptr; }
	}
	Target = Candidate;
	TargetDistance = Candidate ? FVector::Dist2D(GetPawn()->GetActorLocation(), Candidate->GetActorLocation()) : 0.f;
	bInAttackRange = Candidate && Data && Data->AttackRange > 0.f && TargetDistance <= Data->AttackRange;
	if (Previous != Candidate)
	{
		if (Previous) { UE_LOG(LogProjectRAI, Log, TEXT("Target lost: %s"), *GetNameSafe(Previous)); }
		if (Candidate) { UE_LOG(LogProjectRAI, Log, TEXT("Target acquired: %s"), *GetNameSafe(Candidate)); }
	}
}

bool ProjectREnemyRoam::SelectPoint(const FVector& CurrentLocation, float MinDistance,
	TFunctionRef<bool(FVector&)> SampleCandidate, FVector& Out)
{
	const int32 AttemptLimit = MinDistance <= 0.f ? 1 : MaxSampleAttempts;
	bool bFoundCandidate = false;
	FVector FarthestCandidate = FVector::ZeroVector;
	double FarthestDistance = 0.0;
	for (int32 Attempt = 0; Attempt < AttemptLimit; ++Attempt)
	{
		FVector Candidate;
		if (!SampleCandidate(Candidate)) { continue; }
		const double Distance = FVector::Dist2D(CurrentLocation, Candidate);
		if (MinDistance <= 0.f || Distance >= MinDistance)
		{
			Out = Candidate;
			return true;
		}
		if (!bFoundCandidate || Distance > FarthestDistance)
		{
			FarthestCandidate = Candidate;
			FarthestDistance = Distance;
		}
		bFoundCandidate = true;
	}
	if (bFoundCandidate) { Out = FarthestCandidate; }
	return bFoundCandidate;
}

bool AProjectREnemyAIController::FindRoamPoint(FVector& Out) const
{
	const UProjectREnemyData* Data = GetEnemyData();
	if (!Data || Data->RoamRadius <= 0.f || bStoppedForDeath) { return false; }
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Navigation) { return false; }
	const FVector CurrentLocation = GetPawn()->GetActorLocation();
	const bool bFoundPoint = ProjectREnemyRoam::SelectPoint(CurrentLocation, Data->MinRoamDistance,
		[Navigation, Data, this](FVector& Candidate)
		{
			FNavLocation Location;
			if (!Navigation->GetRandomReachablePointInRadius(HomeLocation, Data->RoamRadius, Location)) { return false; }
			Candidate = Location.Location;
			return true;
		}, Out);
	if (!bFoundPoint) { return false; }
	if (Data->MinRoamDistance > 0.f && FVector::Dist2D(CurrentLocation, Out) < Data->MinRoamDistance)
	{
		UE_LOG(LogProjectRAI, Verbose, TEXT("Enemy roam fallback: %s using farthest candidate below minimum %.1f"),
			*GetNameSafe(GetPawn()), Data->MinRoamDistance);
	}
	return true;
}

bool AProjectREnemyAIController::TryActivateAttack()
{
	UpdateTarget();
	UAbilitySystemComponent* ASC = RegisteredASC.Get();
	if (!ASC || !HasTarget() || !bInAttackRange)
	{
		UE_LOG(LogProjectRAI, Verbose, TEXT("Enemy attack failed: no eligible target on %s"), *GetNameSafe(GetPawn()));
		return false;
	}
	FGameplayEventData Payload;
	Payload.EventTag = Event_AI_Attack;
	Payload.Instigator = GetPawn();
	Payload.Target = Target.Get();
	const bool bActivated = ASC->HandleGameplayEvent(Event_AI_Attack, &Payload) > 0;
	UE_LOG(LogProjectRAI, Log, TEXT("Enemy attack %s: %s -> %s"), bActivated ? TEXT("sent") : TEXT("failed"),
		*GetNameSafe(GetPawn()), *GetNameSafe(Target.Get()));
	return bActivated;
}
