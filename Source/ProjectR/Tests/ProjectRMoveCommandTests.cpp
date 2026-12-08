#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AbilitySystemComponent.h"
#include "AIController.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Movement/ProjectRMoveCommandComponent.h"
#include "ProjectRGameplayTags.h"

namespace ProjectRMoveCommandTests
{
struct FFixture
{
	UWorld* World;
	APawn* Pawn;
	AAIController* Controller;
	UAbilitySystemComponent* ASC;
	UProjectRMoveCommandComponent* Move;

	FFixture()
	{
		const UWorld::InitializationValues Values = UWorld::InitializationValues()
			.AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false)
			.CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false);
		World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
		World->InitializeActorsForPlay(FURL());
		World->BeginPlay();
		Pawn = World->SpawnActor<APawn>();
		Controller = World->SpawnActor<AAIController>();
		Controller->Possess(Pawn);
		ASC = NewObject<UAbilitySystemComponent>(Pawn);
		Pawn->AddInstanceComponent(ASC);
		ASC->RegisterComponent();
		ASC->InitAbilityActorInfo(Pawn, Pawn);
		Move = NewObject<UProjectRMoveCommandComponent>(Pawn);
		Pawn->AddInstanceComponent(Move);
		Move->RegisterComponent();
		// A mapless game world has no game mode to dispatch actor BeginPlay.
		if (!Pawn->HasActorBegunPlay()) { Pawn->DispatchBeginPlay(); }
	}

	~FFixture()
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	}

	EProjectRMoveRequestResult RequestPath(FAutomationTestBase& Test)
	{
		// SimpleMove warns without a navigation system; acceptance does not promise a path.
		Test.AddExpectedError(TEXT("UNavigationSystemV1::SimpleMoveToActor called for NavSys:None"), EAutomationExpectedErrorFlags::Contains, 1);
		return Move->RequestMoveTo(FVector(100.f, 0.f, 0.f));
	}
};
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRMoveCommandTest, "ProjectR.Movement.MoveCommand", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRMoveCommandTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	const TArray<FString> Cases = { TEXT("Accepted"), TEXT("BlockWhileMoving"), TEXT("BlockedRequests"),
		TEXT("Unblock"), TEXT("EndFollow"), TEXT("NoController"), TEXT("PathFinished"), TEXT("ControllerChanged") };
	OutBeautifiedNames.Append(Cases);
	OutTestCommands.Append(Cases);
}

bool FProjectRMoveCommandTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRMoveCommandTests;
	FFixture F;
	const FVector Destination(100.f, 0.f, 0.f);
	const FGameplayTag BlockMove = ProjectRGameplayTags::Block_Move;
	if (Parameters == TEXT("Accepted"))
	{
		TestEqual(TEXT("Path request accepted"), F.RequestPath(*this), EProjectRMoveRequestResult::Accepted);
		TestEqual(TEXT("State is Move"), F.Move->GetMoveState(), EProjectRMoveState::Move);
	}
	else if (Parameters == TEXT("BlockWhileMoving"))
	{
		TestEqual(TEXT("Path accepted before block"), F.RequestPath(*this), EProjectRMoveRequestResult::Accepted);
		TestEqual(TEXT("Initially moving"), F.Move->GetMoveState(), EProjectRMoveState::Move);
		F.ASC->AddLooseGameplayTag(BlockMove);
		TestEqual(TEXT("Tag stops movement immediately"), F.Move->GetMoveState(), EProjectRMoveState::Idle);
		TestTrue(TEXT("Block is visible"), F.Move->IsMoveBlocked());
	}
	else if (Parameters == TEXT("BlockedRequests"))
	{
		F.ASC->AddLooseGameplayTag(BlockMove);
		TestEqual(TEXT("Path blocked"), F.Move->RequestMoveTo(Destination), EProjectRMoveRequestResult::Blocked);
		for (int32 Frame = 0; Frame < 3; ++Frame)
		{
			TestEqual(TEXT("Follow blocked"), F.Move->UpdateFollow(Destination), EProjectRMoveRequestResult::Blocked);
		}
		TestEqual(TEXT("State remains Idle"), F.Move->GetMoveState(), EProjectRMoveState::Idle);
		TestTrue(TEXT("No movement input queued"), F.Pawn->GetPendingMovementInputVector().IsZero());
	}
	else if (Parameters == TEXT("Unblock"))
	{
		F.ASC->AddLooseGameplayTag(BlockMove);
		TestEqual(TEXT("Initially blocked"), F.Move->RequestMoveTo(Destination), EProjectRMoveRequestResult::Blocked);
		F.ASC->RemoveLooseGameplayTag(BlockMove);
		TestFalse(TEXT("Block removed"), F.Move->IsMoveBlocked());
		TestEqual(TEXT("Path accepted again"), F.RequestPath(*this), EProjectRMoveRequestResult::Accepted);
		TestEqual(TEXT("Moving again"), F.Move->GetMoveState(), EProjectRMoveState::Move);
	}
	else if (Parameters == TEXT("EndFollow"))
	{
		TestEqual(TEXT("Follow accepted"), F.Move->UpdateFollow(Destination), EProjectRMoveRequestResult::Accepted);
		TestEqual(TEXT("Follow sets Move"), F.Move->GetMoveState(), EProjectRMoveState::Move);
		F.Move->EndFollow();
		TestEqual(TEXT("Release sets Idle"), F.Move->GetMoveState(), EProjectRMoveState::Idle);
	}
	else if (Parameters == TEXT("NoController"))
	{
		F.Controller->UnPossess();
		AddExpectedError(TEXT("no possessing controller"), EAutomationExpectedErrorFlags::Contains, 2);
		TestEqual(TEXT("Unpossessed path rejected"), F.Move->RequestMoveTo(Destination), EProjectRMoveRequestResult::NoController);
		TestEqual(TEXT("Unpossessed follow rejected"), F.Move->UpdateFollow(Destination), EProjectRMoveRequestResult::NoController);
		TestEqual(TEXT("State remains Idle"), F.Move->GetMoveState(), EProjectRMoveState::Idle);
	}
	else if (Parameters == TEXT("PathFinished"))
	{
		F.RequestPath(*this);
		UPathFollowingComponent* Path = F.Controller->FindComponentByClass<UPathFollowingComponent>();
		if (!TestNotNull(TEXT("Controller path following component"), Path)) { return false; }
		Path->OnRequestFinished.Broadcast(FAIRequestID::CurrentRequest, FPathFollowingResult(EPathFollowingResult::Aborted, FPathFollowingResultFlags::NewRequest));
		TestEqual(TEXT("Replacement abort preserves new move"), F.Move->GetMoveState(), EProjectRMoveState::Move);
		Path->OnRequestFinished.Broadcast(FAIRequestID::CurrentRequest, FPathFollowingResult(EPathFollowingResult::Success, 0));
		TestEqual(TEXT("Finished path sets Idle"), F.Move->GetMoveState(), EProjectRMoveState::Idle);
	}
	else if (Parameters == TEXT("ControllerChanged"))
	{
		F.RequestPath(*this);
		AAIController* NewController = F.World->SpawnActor<AAIController>();
		NewController->Possess(F.Pawn);
		TestEqual(TEXT("Controller change clears state"), F.Move->GetMoveState(), EProjectRMoveState::Idle);
		F.RequestPath(*this);
		F.Controller->FindComponentByClass<UPathFollowingComponent>()->OnRequestFinished.Broadcast(FAIRequestID::CurrentRequest, FPathFollowingResult(EPathFollowingResult::Success, 0));
		TestEqual(TEXT("Old controller unbound"), F.Move->GetMoveState(), EProjectRMoveState::Move);
		NewController->FindComponentByClass<UPathFollowingComponent>()->OnRequestFinished.Broadcast(FAIRequestID::CurrentRequest, FPathFollowingResult(EPathFollowingResult::Success, 0));
		TestEqual(TEXT("New controller bound"), F.Move->GetMoveState(), EProjectRMoveState::Idle);
	}
	else { AddError(TEXT("Unknown move command test case")); }
	return true;
}
#endif
