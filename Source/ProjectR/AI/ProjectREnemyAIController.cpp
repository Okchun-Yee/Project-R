#include "AI/ProjectREnemyAIController.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Components/StateTreeAIComponent.h"
#include "Enemy/ProjectREnemy.h"
#include "Enemy/ProjectREnemyData.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GenericTeamAgentInterface.h"
#include "NavigationSystem.h"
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
	const ACharacter* EnemyCharacter = Cast<ACharacter>(InPawn);
	const UCharacterMovementComponent* Movement = EnemyCharacter ? EnemyCharacter->GetCharacterMovement() : nullptr;
	DefaultMoveSpeed = Movement ? Movement->MaxWalkSpeed : 0.f;
	bStoppedForDeath = false;
	HomeLocation = InPawn->GetActorLocation();
	StateTreeComponent->RemoveLinkedStateTreeOverrides(AI_State_Combat);
	RegisteredASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(InPawn);
	if (UAbilitySystemComponent* ASC = RegisteredASC.Get())
	{
		DeadTagHandle = ASC->RegisterGameplayTagEvent(State_Dead, EGameplayTagEventType::NewOrRemoved)
			.AddUObject(this, &ThisClass::OnDeadTagChanged);
		OnDeadTagChanged(State_Dead, ASC->GetTagCount(State_Dead));
	}
	const UProjectREnemyData* Data = GetEnemyData();
	if (!Data || !Data->StateTree)
	{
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

void AProjectREnemyAIController::UnregisterDeadTag()
{
	if (UAbilitySystemComponent* ASC = RegisteredASC.Get())
	{
		ASC->RegisterGameplayTagEvent(State_Dead, EGameplayTagEventType::NewOrRemoved).Remove(DeadTagHandle);
	}
	DeadTagHandle.Reset();
	RegisteredASC.Reset();
}

void AProjectREnemyAIController::OnUnPossess()
{
	StopEnemyLogic(TEXT("Unpossessed"));
	UnregisterDeadTag();
	Super::OnUnPossess();
}

void AProjectREnemyAIController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnregisterDeadTag();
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

void AProjectREnemyAIController::StopEnemyLogic(const FString& Reason)
{
	StateTreeComponent->StopLogic(Reason);
	StopMovement();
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

void AProjectREnemyAIController::UpdateTarget()
{
	AActor* Previous = Target.Get();
	AActor* Candidate = nullptr;
	const UProjectREnemyData* Data = GetEnemyData();
	if (Data && Data->DetectionRadius > 0.f && !bStoppedForDeath)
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

bool AProjectREnemyAIController::FindRoamPoint(FVector& Out) const
{
	const UProjectREnemyData* Data = GetEnemyData();
	if (!Data || Data->RoamRadius <= 0.f || bStoppedForDeath) { return false; }
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	FNavLocation Location;
	if (!Navigation || !Navigation->GetRandomReachablePointInRadius(HomeLocation, Data->RoamRadius, Location)) { return false; }
	Out = Location.Location;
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
