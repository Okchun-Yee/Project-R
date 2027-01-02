#include "Input/ProjectRInputRouterComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "AbilitySystem/Abilities/ProjectRAbility_BasicAttack.h"
#include "AbilitySystem/ProjectRActionStateViewComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "Movement/ProjectRMoveCommandComponent.h"
#include "ProjectR.h"
#include "ProjectRGameplayTags.h"
#include "TimerManager.h"

namespace
{
const TCHAR* IntentName(EProjectRInputIntent Intent)
{
	switch (Intent)
	{
	case EProjectRInputIntent::Move: return TEXT("Move");
	case EProjectRInputIntent::Attack: return TEXT("Attack");
	case EProjectRInputIntent::AttackReleased: return TEXT("AttackReleased");
	case EProjectRInputIntent::Skill_Q: return TEXT("Skill_Q");
	case EProjectRInputIntent::Skill_W: return TEXT("Skill_W");
	case EProjectRInputIntent::Skill_E: return TEXT("Skill_E");
	case EProjectRInputIntent::Skill_R: return TEXT("Skill_R");
	case EProjectRInputIntent::Dodge: return TEXT("Dodge");
	}
	return TEXT("Unknown");
}
}

UProjectRInputRouterComponent::UProjectRInputRouterComponent()
{
#if !UE_BUILD_SHIPPING
	PrimaryComponentTick.bCanEverTick = true;
#endif
}

void UProjectRInputRouterComponent::BeginPlay()
{
	Super::BeginPlay();
	if (AController* Controller = Cast<AController>(GetOwner()))
	{
		Controller->OnPossessedPawnChanged.AddDynamic(this, &ThisClass::OnPawnChanged);
		if (Controller->GetPawn()) { ResolvePawn(); }
	}
}

void UProjectRInputRouterComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (AController* Controller = Cast<AController>(GetOwner()))
	{
		Controller->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::OnPawnChanged);
	}
	ResetPawn();
	Super::EndPlay(EndPlayReason);
}

void UProjectRInputRouterComponent::ResetPawn()
{
	if (ASC) { ASC->OnAbilityEnded.Remove(AbilityEndedHandle); }
	if (StateView) { RemoveTickPrerequisiteComponent(StateView); }
	AbilityEndedHandle.Reset();
	if (GetWorld()) { GetWorld()->GetTimerManager().ClearTimer(FlushTimer); }
	Slot.Reset();
	bAttackHeld = false;
	bRepeatAfterNormalAttack = false;
	LastAttackLocation = FVector::ZeroVector;
	LastAttackTarget.Reset();
	ASC = nullptr;
	StateView = nullptr;
	MoveCommand = nullptr;
	BoundPawn = nullptr;
	bLoggedMissingPieces = false;
#if !UE_BUILD_SHIPPING
	if (GEngine) { GEngine->RemoveOnScreenDebugMessage((static_cast<uint64>(GetUniqueID()) << 1) + 1); }
#endif
}

void UProjectRInputRouterComponent::OnPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	ResetPawn();
	// The notifier can run before possession initializes the pawn's actor info.
	// Discovery is also retried on input if its components are not ready yet.
	if (NewPawn) { ResolvePawn(); }
}

bool UProjectRInputRouterComponent::ResolvePawn()
{
	const AController* Controller = Cast<AController>(GetOwner());
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (BoundPawn != Pawn) { ResetPawn(); BoundPawn = Pawn; }
	if (!ASC && Pawn)
	{
		ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn);
		if (ASC) { AbilityEndedHandle = ASC->OnAbilityEnded.AddUObject(this, &ThisClass::OnAbilityEnded); }
	}
	if (!StateView && Pawn)
	{
		StateView = Pawn->FindComponentByClass<UProjectRActionStateViewComponent>();
		if (StateView) { AddTickPrerequisiteComponent(StateView); }
	}
	if (!MoveCommand && Pawn) { MoveCommand = Pawn->FindComponentByClass<UProjectRMoveCommandComponent>(); }
	const bool bReady = ASC && StateView && MoveCommand;
	if (!bReady && !bLoggedMissingPieces)
	{
		UE_LOG(LogProjectR, Warning, TEXT("Router on %s missing pawn/ASC/action state/move command; input dropped"), *GetNameSafe(GetOwner()));
		bLoggedMissingPieces = true;
	}
	return bReady;
}

void UProjectRInputRouterComponent::ExpireSlot() const
{
	if (Slot.IsSet() && Slot->Intent != EProjectRInputIntent::Move && GetWorld() && GetWorld()->GetTimeSeconds() >= Slot->ExpiresAt)
	{
		UE_LOG(LogProjectR, Log, TEXT("Router expiry discard: %s"), IntentName(Slot->Intent));
		Slot.Reset();
	}
}

TOptional<EProjectRInputIntent> UProjectRInputRouterComponent::GetBufferedIntent() const
{
	ExpireSlot();
	return Slot.IsSet() && Slot->Intent != EProjectRInputIntent::Move ? TOptional<EProjectRInputIntent>(Slot->Intent) : TOptional<EProjectRInputIntent>();
}

float UProjectRInputRouterComponent::GetBufferedTimeRemaining() const
{
	return GetBufferedIntent().IsSet() && GetWorld() ? FMath::Max(0.f, static_cast<float>(Slot->ExpiresAt - GetWorld()->GetTimeSeconds())) : 0.f;
}

bool UProjectRInputRouterComponent::HasPendingMove() const
{
	ExpireSlot();
	return Slot.IsSet() && Slot->Intent == EProjectRInputIntent::Move;
}

bool UProjectRInputRouterComponent::CanStartMove()
{
	if (!ResolvePawn()) { return false; }
	const EProjectRActionState State = StateView->GetActionState();
	return State == EProjectRActionState::None || State == EProjectRActionState::Aiming
		|| (State == EProjectRActionState::Casting && !MoveCommand->IsMoveBlocked());
}

void UProjectRInputRouterComponent::Store(EProjectRInputIntent Intent, const FVector& Location, AActor* Target)
{
	ExpireSlot();
	if (Slot.IsSet()) { UE_LOG(LogProjectR, Log, TEXT("Router buffer replacement: %s -> %s"), IntentName(Slot->Intent), IntentName(Intent)); }
	Slot = FSlot{Intent, Location, GetWorld()->GetTimeSeconds() + FMath::Max(0.f, BufferWindow), Target, false};
}

void UProjectRInputRouterComponent::SendEvent(FGameplayTag Tag, const FVector& Location, AActor* Target)
{
	FGameplayEventData Payload;
	Payload.EventTag = Tag;
	Payload.Target = IsValid(Target) ? Target : nullptr;
	FGameplayAbilityTargetData_LocationInfo* LocationData = new FGameplayAbilityTargetData_LocationInfo();
	LocationData->TargetLocation.LocationType = EGameplayAbilityTargetingLocationType::LiteralTransform;
	LocationData->TargetLocation.LiteralTransform.SetLocation(Location);
	Payload.TargetData.Add(LocationData);
	ASC->HandleGameplayEvent(Tag, &Payload);
}

void UProjectRInputRouterComponent::UpdateHeldAttack(const FVector& Location, AActor* Target)
{
	if (!bAttackHeld) { return; }
	LastAttackLocation = Location;
	LastAttackTarget = Target;
}

bool UProjectRInputRouterComponent::HandleIntent(EProjectRInputIntent Intent, const FVector& Location, AActor* Target)
{
	if (Intent == EProjectRInputIntent::AttackReleased) { bAttackHeld = false; }
	if (!ResolvePawn()) { return false; }
	ExpireSlot();
	return Route(Intent, Location, false, Target);
}

bool UProjectRInputRouterComponent::Route(EProjectRInputIntent Intent, const FVector& Location, bool bFromSlot, AActor* Target)
{
	using namespace ProjectRGameplayTags;
	const EProjectRActionState State = StateView->GetActionState();
	const auto IsSkill = [](EProjectRInputIntent Input)
	{
		return Input >= EProjectRInputIntent::Skill_Q && Input <= EProjectRInputIntent::Skill_R;
	};
	const bool bBuffer = (Intent == EProjectRInputIntent::Attack && (State == EProjectRActionState::BasicAttack || State == EProjectRActionState::Dodge))
		|| (IsSkill(Intent) && (State == EProjectRActionState::Casting || State == EProjectRActionState::Dodge));
	const bool bCastMove = Intent == EProjectRInputIntent::Move && State == EProjectRActionState::Casting;
	const bool bIgnore = (bCastMove && (bFromSlot || MoveCommand->IsMoveBlocked()))
		|| (Intent == EProjectRInputIntent::Move && State == EProjectRActionState::Dodge)
		|| (Intent == EProjectRInputIntent::Attack && State == EProjectRActionState::Casting)
		|| (Intent == EProjectRInputIntent::Dodge && State == EProjectRActionState::Dodge)
		|| (Intent == EProjectRInputIntent::AttackReleased && State != EProjectRActionState::BasicAttack && State != EProjectRActionState::Aiming);
	const TCHAR* Decision = bBuffer ? TEXT("buffer") : bIgnore ? TEXT("ignore")
		: Intent == EProjectRInputIntent::Move && State == EProjectRActionState::BasicAttack ? TEXT("pending")
		: Intent == EProjectRInputIntent::Move && State == EProjectRActionState::Aiming ? TEXT("cancel/pass")
		: Intent == EProjectRInputIntent::Attack && State == EProjectRActionState::Aiming ? TEXT("confirm") : TEXT("pass");
	UE_LOG(LogProjectR, Log, TEXT("Router %s state=%s decision=%s"), IntentName(Intent), *UEnum::GetValueAsString(State), Decision);
	if (Intent == EProjectRInputIntent::AttackReleased)
	{
		if (!bIgnore) { SendEvent(Event_Input_AttackReleased, Location, Target); }
		return false;
	}
	// Flush never refreshes a timestamp or turns a released buffered attack into a held input.
	if (bFromSlot && (bBuffer || bIgnore || (Intent == EProjectRInputIntent::Move && State == EProjectRActionState::BasicAttack))) { return false; }
	if (bIgnore) { return false; }
	if (Intent == EProjectRInputIntent::Attack && State != EProjectRActionState::Aiming && !bFromSlot)
	{
		bAttackHeld = true;
		LastAttackLocation = Location;
		LastAttackTarget = Target;
	}
	if (bBuffer) { Store(Intent, Location, Target); return false; }
	if (Intent == EProjectRInputIntent::Move && State == EProjectRActionState::BasicAttack)
	{
		Store(Intent, Location, Target);
		SendEvent(Event_Input_MoveRequested, Location);
		return false;
	}
	// Discard before dispatch, including a move made ready by a normal attack end.
	// A queued flush must not replay any input superseded by this immediate intent.
	const bool bKeepSkill = bCastMove && Slot.IsSet() && IsSkill(Slot->Intent);
	if (!bFromSlot && Slot.IsSet() && !bKeepSkill)
	{
		UE_LOG(LogProjectR, Log, TEXT("Router buffer discard: %s superseded by %s"), IntentName(Slot->Intent), IntentName(Intent));
		Slot.Reset();
	}
	if (bFromSlot) { Slot.Reset(); }
	if (Intent == EProjectRInputIntent::Move)
	{
		if (State == EProjectRActionState::Aiming) { SendEvent(Event_Input_Cancel, Location); }
		return MoveCommand->RequestMoveTo(Location) == EProjectRMoveRequestResult::Accepted;
	}
	FGameplayTag Tag;
	switch (Intent)
	{
	case EProjectRInputIntent::Attack: Tag = State == EProjectRActionState::Aiming ? Event_Input_Confirm : Event_Input_BasicAttack; break;
	case EProjectRInputIntent::Skill_Q: Tag = Event_Input_Skill_Q; break;
	case EProjectRInputIntent::Skill_W: Tag = Event_Input_Skill_W; break;
	case EProjectRInputIntent::Skill_E: Tag = Event_Input_Skill_E; break;
	case EProjectRInputIntent::Skill_R: Tag = Event_Input_Skill_R; break;
	case EProjectRInputIntent::Dodge: Tag = Event_Input_Dodge; break;
	default: return false;
	}
	SendEvent(Tag, Location, Target);
	return false;
}

void UProjectRInputRouterComponent::OnAbilityEnded(const FAbilityEndedData& Data)
{
	if (Data.AbilityThatEnded && Data.AbilityThatEnded->IsA<UProjectRAbility_BasicAttack>())
	{
		bRepeatAfterNormalAttack |= !Data.bWasCancelled;
		if (HasPendingMove())
		{
			if (Data.bWasCancelled)
			{
				Slot.Reset();
				UE_LOG(LogProjectR, Log, TEXT("Router pending move discard: basic attack cancelled"));
			}
			else { Slot->bMoveReady = true; }
		}
	}
	// Coalesce synchronous ends; never activate under GAS's ability-list/end locks.
	if (!GetWorld()->GetTimerManager().TimerExists(FlushTimer))
	{
		FlushTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(this, &ThisClass::Flush);
	}
}

void UProjectRInputRouterComponent::Flush()
{
	FlushTimer.Invalidate();
	if (!ResolvePawn()) { return; }
	ExpireSlot();
	const bool bRepeat = bRepeatAfterNormalAttack;
	bRepeatAfterNormalAttack = false;
	if (Slot.IsSet())
	{
		const FSlot Entry = Slot.GetValue();
		if (Entry.Intent != EProjectRInputIntent::Move || Entry.bMoveReady)
		{
			const bool bMoveAccepted = Route(Entry.Intent, Entry.Location, true, Entry.Target.Get());
			UE_LOG(LogProjectR, Log, TEXT("Router flush %s: %s"), IntentName(Entry.Intent), Slot.IsSet() ? TEXT("kept") : TEXT("dispatched"));
			if (Entry.Intent == EProjectRInputIntent::Move && !Slot.IsSet())
			{
				UE_LOG(LogProjectR, Log, TEXT("Router pending move %s"), bMoveAccepted ? TEXT("run") : TEXT("discard: move rejected"));
			}
		}
		else { UE_LOG(LogProjectR, Log, TEXT("Router flush Move: kept waiting for normal attack end")); }
		return;
	}
	if (bRepeat && bAttackHeld)
	{
		Route(EProjectRInputIntent::Attack, LastAttackLocation, false, LastAttackTarget.Get());
		UE_LOG(LogProjectR, Log, TEXT("Router flush: held attack routed"));
	}
	else { UE_LOG(LogProjectR, Log, TEXT("Router flush: empty")); }
}

void UProjectRInputRouterComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
#if !UE_BUILD_SHIPPING
	if (GEngine)
	{
		const uint64 Key = (static_cast<uint64>(GetUniqueID()) << 1) + 1;
		if (bShowDebug && StateView)
		{
			const TOptional<EProjectRInputIntent> Buffered = GetBufferedIntent();
			GEngine->AddOnScreenDebugMessage(Key, -1.f, FColor::Cyan, FString::Printf(TEXT("Router: Buffer=%s (%.2fs) PendingMove=%s AttackHeld=%s"),
				Buffered.IsSet() ? IntentName(Buffered.GetValue()) : TEXT("None"), GetBufferedTimeRemaining(), HasPendingMove() ? TEXT("yes") : TEXT("no"), bAttackHeld ? TEXT("yes") : TEXT("no")));
		}
		else { GEngine->RemoveOnScreenDebugMessage(Key); }
	}
#endif
}
