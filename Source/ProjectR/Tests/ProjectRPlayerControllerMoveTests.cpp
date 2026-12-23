#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AbilitySystemComponent.h"
#include "AbilitySystem/ProjectRActionStateViewComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Input/ProjectRInputRouterComponent.h"
#include "Movement/ProjectRMoveCommandComponent.h"
#include "NavigationData.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestPlayerController.h"
#include "Tests/Support/ProjectRTestWorld.h"

namespace ProjectRPlayerControllerMoveTests
{
struct FFixture
{
	FProjectRTestWorld TestWorld;
	ACharacter* Pawn;
	AProjectRTestPlayerController* Controller;
	UAbilitySystemComponent* ASC;
	UProjectRMoveCommandComponent* Move;
	const FVector Destination = FVector(1000.f, 0.f, 0.f);
	static constexpr float FrameTime = 0.125f;

	FFixture()
	{
		UWorld& World = TestWorld.Get();
		Pawn = World.SpawnActor<ACharacter>();
		ASC = NewObject<UAbilitySystemComponent>(Pawn);
		Pawn->AddInstanceComponent(ASC);
		ASC->RegisterComponent();
		ASC->InitAbilityActorInfo(Pawn, Pawn);
		UProjectRActionStateViewComponent* View = NewObject<UProjectRActionStateViewComponent>(Pawn);
		Pawn->AddInstanceComponent(View);
		View->bShowDebug = false;
		View->RegisterComponent();
		Move = NewObject<UProjectRMoveCommandComponent>(Pawn);
		Pawn->AddInstanceComponent(Move);
		Move->RegisterComponent();
		Controller = World.SpawnActor<AProjectRTestPlayerController>();
		Controller->GetInputRouterComponent()->bShowDebug = false;
		Controller->Possess(Pawn);
		if (!Pawn->HasActorBegunPlay()) { Pawn->DispatchBeginPlay(); }
		// There is no floor here, and a falling character never has its velocity reset by a path abort.
		Pawn->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
		if (!Controller->HasActorBegunPlay()) { Controller->DispatchBeginPlay(); }
		World.DeltaTimeSeconds = FrameTime;
		Controller->SetTestMoveInput(0.f, Destination);
	}

	void ExpectPathWarning(FAutomationTestBase& Test)
	{
		Test.AddExpectedError(TEXT("UNavigationSystemV1::SimpleMoveToActor called for NavSys:None"), EAutomationExpectedErrorFlags::Contains, 1);
	}

	FAIRequestID StartPath(FAutomationTestBase& Test)
	{
		FNavPathSharedPtr Path = MakeShared<FNavigationPath, ESPMode::ThreadSafe>(TArray<FVector>{Pawn->GetActorLocation(), Destination});
		FAIMoveRequest Request(Destination);
		Request.SetAcceptanceRadius(10.f);
		const FAIRequestID RequestID = Controller->GetTestPathFollowingComponent()->RequestMove(Request, Path);
		ExpectPathWarning(Test);
		Move->RequestMoveTo(Destination);
		return RequestID;
	}
};
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRPlayerControllerMoveTest, "ProjectR.Movement.PlayerController", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectRPlayerControllerMoveTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	const TArray<FString> Cases = {TEXT("PressKeepsPath"), TEXT("PressKeepsIdle"), TEXT("HoldBelowThreshold"),
		TEXT("HoldAtThreshold"), TEXT("HoldAboveThreshold"), TEXT("ShortRelease"), TEXT("ReleaseAtThreshold"),
		TEXT("LongRelease"), TEXT("HeldBlockAndUnblock")};
	OutBeautifiedNames.Append(Cases);
	OutTestCommands.Append(Cases);
}

bool FProjectRPlayerControllerMoveTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRPlayerControllerMoveTests;
	FFixture F;
	UPathFollowingComponent* Path = F.Controller->GetTestPathFollowingComponent();
	const float Threshold = F.Controller->GetTestShortPressThreshold();
	TestEqual(TEXT("Default threshold is unchanged"), Threshold, 0.5f);
	if (Parameters == TEXT("PressKeepsPath") || Parameters == TEXT("PressKeepsIdle"))
	{
		FAIRequestID RequestID = FAIRequestID::InvalidRequest;
		const bool bPath = Parameters == TEXT("PressKeepsPath");
		if (bPath)
		{
			RequestID = F.StartPath(*this);
			if (!TestTrue(TEXT("Scripted request is valid"), RequestID.IsValid())) { return false; }
			TestEqual(TEXT("Path is active before press"), Path->GetStatus(), EPathFollowingStatus::Moving);
		}
		const FVector Velocity(240.f, 30.f, 0.f);
		F.Pawn->GetCharacterMovement()->Velocity = Velocity;
		F.Controller->OnInputStarted();
		TestEqual(TEXT("Press preserves velocity"), F.Pawn->GetCharacterMovement()->Velocity, Velocity);
		TestEqual(TEXT("Press preserves move state"), F.Move->GetMoveState(), bPath ? EProjectRMoveState::Move : EProjectRMoveState::Idle);
		TestTrue(TEXT("Press adds no input"), F.Pawn->GetPendingMovementInputVector().IsZero());
		if (bPath)
		{
			TestEqual(TEXT("Press preserves active path"), Path->GetStatus(), EPathFollowingStatus::Moving);
			TestTrue(TEXT("Press preserves request id"), Path->GetCurrentRequestId() == RequestID);
		}
	}
	else if (Parameters == TEXT("HoldBelowThreshold") || Parameters == TEXT("HoldAtThreshold") || Parameters == TEXT("HoldAboveThreshold"))
	{
		const bool bAbove = Parameters == TEXT("HoldAboveThreshold");
		const float HeldTime = Parameters == TEXT("HoldBelowThreshold") ? Threshold - F.FrameTime
			: bAbove ? Threshold + F.FrameTime : Threshold;
		F.Controller->SetTestMoveInput(HeldTime - F.FrameTime, F.Destination);
		F.Controller->OnSetDestinationTriggered();
		TestEqual(TEXT("Trigger accumulates frame time"), F.Controller->GetTestFollowTime(), HeldTime);
		TestEqual(TEXT("Follow begins strictly above threshold"), F.Move->GetMoveState(), bAbove ? EProjectRMoveState::Move : EProjectRMoveState::Idle);
		TestEqual(TEXT("Only follow queues movement input"), !F.Pawn->GetPendingMovementInputVector().IsZero(), bAbove);
		TestEqual(TEXT("Hold requests no path"), Path->GetStatus(), EPathFollowingStatus::Idle);
	}
	else if (Parameters == TEXT("ShortRelease") || Parameters == TEXT("ReleaseAtThreshold"))
	{
		F.Controller->SetTestMoveInput(Parameters == TEXT("ShortRelease") ? Threshold * 0.5f : Threshold, F.Destination);
		F.ExpectPathWarning(*this);
		F.Controller->OnSetDestinationReleased();
		TestEqual(TEXT("Short release routes a path request"), F.Move->GetMoveState(), EProjectRMoveState::Move);
		TestTrue(TEXT("Path request adds no follow input"), F.Pawn->GetPendingMovementInputVector().IsZero());
		TestEqual(TEXT("Release resets held time"), F.Controller->GetTestFollowTime(), 0.f);
	}
	else if (Parameters == TEXT("LongRelease"))
	{
		F.Controller->SetTestMoveInput(Threshold, F.Destination);
		F.Controller->OnSetDestinationTriggered();
		TestEqual(TEXT("Long hold follows before release"), F.Move->GetMoveState(), EProjectRMoveState::Move);
		F.Pawn->ConsumeMovementInputVector();
		F.Controller->OnSetDestinationReleased();
		TestEqual(TEXT("Long release ends follow"), F.Move->GetMoveState(), EProjectRMoveState::Idle);
		TestEqual(TEXT("Long release requests no path"), Path->GetStatus(), EPathFollowingStatus::Idle);
		TestTrue(TEXT("Long release adds no input"), F.Pawn->GetPendingMovementInputVector().IsZero());
		TestEqual(TEXT("Long release resets held time"), F.Controller->GetTestFollowTime(), 0.f);
	}
	else if (Parameters == TEXT("HeldBlockAndUnblock"))
	{
		F.Controller->SetTestMoveInput(Threshold, F.Destination);
		F.ASC->AddLooseGameplayTag(ProjectRGameplayTags::Block_Move);
		F.Controller->OnSetDestinationTriggered();
		TestEqual(TEXT("Blocked hold stays Idle"), F.Move->GetMoveState(), EProjectRMoveState::Idle);
		TestTrue(TEXT("Blocked hold queues no input"), F.Pawn->GetPendingMovementInputVector().IsZero());
		F.ASC->RemoveLooseGameplayTag(ProjectRGameplayTags::Block_Move);
		F.Controller->OnSetDestinationTriggered();
		TestEqual(TEXT("Still held input resumes follow"), F.Move->GetMoveState(), EProjectRMoveState::Move);
		TestFalse(TEXT("Unblocked hold queues input"), F.Pawn->GetPendingMovementInputVector().IsZero());
	}
	else { AddError(TEXT("Unknown player controller move test case")); }
	return true;
}
#endif
