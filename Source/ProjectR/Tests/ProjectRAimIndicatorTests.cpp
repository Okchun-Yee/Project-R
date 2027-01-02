#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include <limits>
#include "AIController.h"
#include "AbilitySystem/Abilities/ProjectRAbility_HitReact.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Damage.h"
#include "AbilitySystem/ProjectRAbilitySet.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "Combat/ProjectRAimIndicatorComponent.h"
#include "Engine/World.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestPlayerCharacter.h"
#include "Tests/Support/ProjectRTestSkills.h"
#include "Tests/Support/ProjectRTestWorld.h"
#include "UObject/UnrealType.h"

namespace ProjectRAimIndicatorTests
{
using namespace ProjectRGameplayTags;

struct FFixture
{
	FProjectRTestWorld World;
	AProjectRTestPlayerCharacter* Player;
	UAbilitySystemComponent* ASC;
	UProjectRAimIndicatorComponent* Indicator;

	explicit FFixture(FAutomationTestBase& Test)
	{
		Player = World.Get().SpawnActorDeferred<AProjectRTestPlayerCharacter>(AProjectRTestPlayerCharacter::StaticClass(),
			FTransform::Identity, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		Player->AutoPossessAI = EAutoPossessAI::Disabled;
		Player->AutoPossessPlayer = EAutoReceiveInput::Disabled;
		auto* Set = NewObject<UProjectRAbilitySet>(Player);
		Set->Abilities = {
			{UProjectRAbility_SkillCharge::StaticClass(), Event_Input_Skill_Q},
			{UProjectRAbility_Skill_TestA::StaticClass(), Event_Input_Skill_W},
			{UProjectRAbility_SkillCone::StaticClass(), Event_Input_Skill_E},
			{UProjectRAbility_SkillLeap::StaticClass(), Event_Input_Skill_R},
			{UProjectRAbility_HitReact::StaticClass(), Event_Hit_React}};
		FindFProperty<FObjectProperty>(Player->GetClass(), TEXT("StartupAbilitySet"))->SetObjectPropertyValue_InContainer(Player, Set);
		Test.AddExpectedMessagePlain(TEXT("Missing player death montage"), ELogVerbosity::Warning);
		Player->FinishSpawning(FTransform::Identity);
		World.Get().SpawnActor<AAIController>()->Possess(Player);
		if (!Player->HasActorBegunPlay()) { Player->DispatchBeginPlay(); }
		ASC = Player->GetAbilitySystemComponent();
		Indicator = Player->GetAimIndicatorComponent();
	}

	~FFixture() { ASC->CancelAllAbilities(); }

	void Send(FGameplayTag Tag)
	{
		FGameplayEventData Payload;
		Payload.EventTag = Tag;
		ASC->HandleGameplayEvent(Tag, &Payload);
	}

	template<typename T>
	T* Skill() const
	{
		return CastChecked<T>(ASC->FindAbilitySpecFromClass(T::StaticClass())->GetPrimaryInstance());
	}
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRAimGeometryTest, "ProjectR.Combat.AimIndicator.Geometry", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRAimGeometryTest::RunTest(const FString& Parameters)
{
	const FVector Origin(10, 20, 130);
	const FVector Feet(10, 20, 30);
	const FVector Cursor(10, 820, -500);
	const FProjectRAimShape Line{EProjectRAimShape::Line, 400.f, 0.f, 60.f};
	const FTransform Dash = Line.GetDecalTransform(Origin, Feet.Z, 180, Cursor);
	TestTrue(TEXT("Projection points down"), Dash.GetUnitAxis(EAxis::X).Equals(FVector::DownVector));
	TestTrue(TEXT("Line starts at feet"), Dash.TransformPosition(-FVector::UpVector).Equals(Feet));
	TestTrue(TEXT("Line ends at range"), Dash.TransformPosition(FVector::UpVector).Equals(FVector(10, 420, 30)));
	TestEqual(TEXT("Sweep half width"), Dash.GetScale3D().Y, 60.0);
	for (const TOptional<FVector>& Target : {TOptional<FVector>(), TOptional<FVector>(Feet)})
	{
		const FTransform Fallback = Line.GetDecalTransform(Origin, Feet.Z, 180, Target);
		TestTrue(TEXT("Missing or coincident cursor uses facing"), Fallback.GetUnitAxis(EAxis::Z).Equals(-FVector::ForwardVector));
	}

	const FProjectRAimShape Cone{EProjectRAimShape::Cone, 300.f, 420.f};
	const FTransform Sector = Cone.GetDecalTransform(Origin, Feet.Z, 0, Cursor);
	TestTrue(TEXT("Cone centered at feet"), Sector.GetLocation().Equals(Feet));
	TestTrue(TEXT("Cone faces cursor"), Sector.GetUnitAxis(EAxis::Z).Equals(FVector::RightVector));
	TestTrue(TEXT("Cone extents"), Sector.GetScale3D().Y == 300 && Sector.GetScale3D().Z == 300);
	TestEqual(TEXT("Full coverage"), Cone.HalfAngle(), 180.f);

	const FProjectRAimShape Circle{EProjectRAimShape::Circle, 500.f, 0.f, 0.f, 125.f};
	const FTransform Landing = Circle.GetDecalTransform(Origin, Feet.Z, 0, FVector(610, 820, 5000));
	TestTrue(TEXT("Horizontal clamp"), Landing.GetLocation().Equals(FVector(310, 420, 30)));
	TestTrue(TEXT("Circle extents"), Landing.GetScale3D().Y == 125 && Landing.GetScale3D().Z == 125);
	TestTrue(TEXT("Inside range"), Circle.GetDecalTransform(Origin, Feet.Z, 0, FVector(110, 220, -20)).GetLocation().Equals(FVector(110, 220, 30)));
	TestTrue(TEXT("In-place leap"), Circle.GetDecalTransform(Origin, Feet.Z, 0, Origin).GetLocation().Equals(Feet));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRAimOwnershipTest, "ProjectR.Combat.AimIndicator.Ownership", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRAimOwnershipTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRAimIndicatorTests;
	FFixture F(*this);
	auto* Indicator = F.Indicator;
	TestFalse(TEXT("Idle tick disabled"), Indicator->IsComponentTickEnabled());
	F.Send(Event_Input_Skill_W);
	auto* First = F.Skill<UProjectRAbility_Skill_TestA>();
	TestTrue(TEXT("None still tracks aim"), Indicator->IsAimingFor(First) && !Indicator->IsVisible());
	const FVector Point(150, 230, 1);
	Indicator->SetAimLocation(Point);
	FVector Invalid = Point;
	Invalid.X = std::numeric_limits<double>::quiet_NaN();
	Indicator->SetAimLocation(Invalid);
	TestTrue(TEXT("Live cursor rejects NaN"), First->TestLiveAimLocation().Get(FVector::ZeroVector).Equals(Point));

	auto* Second = NewObject<UDataTable>(); // Any concrete object can request aiming.
	Indicator->BeginAim(Second, {});
	TestFalse(TEXT("Replacement clears cursor"), Indicator->GetAimLocation().IsSet());
	Indicator->SetAimLocation(Point);
	Indicator->UpdateShape(First, {EProjectRAimShape::Cone, 400.f, 90.f});
	TestTrue(TEXT("Stale update ignored"), Indicator->GetShape().Shape == EProjectRAimShape::None);
	TestFalse(TEXT("Old skill cannot read new cursor"), First->TestLiveAimLocation().IsSet());
	F.Send(Event_Input_Cancel);
	TestTrue(TEXT("Old skill cannot end replacement"), Indicator->IsAimingFor(Second));
	AddExpectedMessagePlain(TEXT("Missing AimMaterial"), ELogVerbosity::Warning);
	Indicator->UpdateShape(Second, {EProjectRAimShape::Cone, 400.f, 90.f});
	Indicator->UpdateShape(Second, {EProjectRAimShape::Line, 400.f, 0.f, 60.f});
	F.World.Advance(0.05f);
	TestFalse(TEXT("Missing material stays hidden"), Indicator->IsVisible());
	TestTrue(TEXT("Missing material preserves aim"), Indicator->IsAiming() && Indicator->IsComponentTickEnabled());
	Indicator->SetVisibility(true);
	Second->MarkAsGarbage();
	F.World.Advance(0.05f);
	TestFalse(TEXT("Expired requester hides decal"), Indicator->IsVisible());
	TestFalse(TEXT("Expired requester stops tick"), Indicator->IsComponentTickEnabled());
	TestFalse(TEXT("Expired requester clears location"), Indicator->GetAimLocation().IsSet());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRAimShapesTest, "ProjectR.Combat.AimIndicator.ModifiedShapes", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRAimShapesTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRAimIndicatorTests;
	FFixture F(*this);
	auto* Table = NewObject<UDataTable>(F.Player);
	Table->RowStruct = FProjectRSkillRow::StaticStruct();
	FProjectRSkillRow Values;
	Values.Range = 400.f;
	Values.Angle = 90.f;
	Table->AddRow(TEXT("Test"), Values);
	UProjectRAbility_Skill* Skills[] = {F.Skill<UProjectRAbility_SkillCone>(), F.Skill<UProjectRAbility_SkillCharge>(), F.Skill<UProjectRAbility_SkillLeap>()};
	for (auto* Skill : Skills)
	{
		auto* Row = FindFProperty<FStructProperty>(Skill->GetClass(), TEXT("SkillRow"))->ContainerPtrToValuePtr<FDataTableRowHandle>(Skill);
		Row->DataTable = Table;
		Row->RowName = TEXT("Test");
	}
	FProjectRSkillModifier Modifier;
	Modifier.Changes = {{EProjectRSkillStat::Range, 100.f, 0.f}, {EProjectRSkillStat::SizeScale, 0.f, 0.5f}};
	F.Player->GetSkillModifierComponent()->AddModifier(Modifier);
	AddExpectedMessagePlain(TEXT("Missing AimMaterial"), ELogVerbosity::Warning);
	F.Send(Event_Input_Skill_E);
	const auto& Shape = F.Indicator->GetShape();
	TestTrue(TEXT("Cone scales reach"), Shape.Shape == EProjectRAimShape::Cone && Shape.Range == 750.f && Shape.HalfAngle() == 45.f);
	F.Send(Event_Input_Skill_Q);
	TestTrue(TEXT("Charge scales sweep only"), Shape.Shape == EProjectRAimShape::Line && Shape.Range == 500.f && Shape.HalfWidth == 90.f);
	F.Send(Event_Input_Skill_R);
	TestTrue(TEXT("Leap scales impact only"), Shape.Shape == EProjectRAimShape::Circle && Shape.Range == 500.f && Shape.Radius == 375.f);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRAimLifecycleTest, "ProjectR.Combat.AimIndicator.Lifecycle", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRAimLifecycleTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Confirm"), TEXT("Cancel"), TEXT("HitStun"), TEXT("Death"), TEXT("CastOnActivate")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRAimLifecycleTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRAimIndicatorTests;
	FFixture F(*this);
	auto* Skill = F.Skill<UProjectRAbility_Skill_TestA>();
	const bool bImmediate = Parameters == TEXT("CastOnActivate");
	FindFProperty<FBoolProperty>(Skill->GetClass(), TEXT("bCastOnActivate"))->SetPropertyValue_InContainer(Skill, bImmediate);
	F.Send(Event_Input_Skill_W);
	if (!bImmediate)
	{
		TestTrue(TEXT("Aiming started"), F.Indicator->IsAimingFor(Skill) && F.Indicator->IsComponentTickEnabled());
		// Simulate prior visibility without allocating a renderer scene.
		F.Indicator->SetVisibility(true);
		if (Parameters == TEXT("Confirm")) { F.Send(Event_Input_Confirm); }
		if (Parameters == TEXT("Cancel")) { F.Send(Event_Input_Cancel); }
		if (Parameters == TEXT("HitStun"))
		{
			F.Send(Event_Hit_React);
			TestTrue(TEXT("Stun applied"), F.ASC->HasMatchingGameplayTag(Status_HitStun));
		}
		if (Parameters == TEXT("Death"))
		{
			auto Spec = F.ASC->MakeOutgoingSpec(UProjectRGameplayEffect_Damage::StaticClass(), 1.f, F.ASC->MakeEffectContext());
			Spec.Data->SetSetByCallerMagnitude(SetByCaller_Damage, 1000.f);
			F.ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
			TestTrue(TEXT("Player died"), F.Player->IsDead());
		}
	}
	if (bImmediate || Parameters == TEXT("Confirm"))
	{
		TestTrue(TEXT("Cast committed"), Skill->WasCommittedThisActivation());
	}
	TestFalse(TEXT("No requester"), F.Indicator->IsAiming());
	TestFalse(TEXT("Decal hidden"), F.Indicator->IsVisible());
	TestFalse(TEXT("Tick stopped"), F.Indicator->IsComponentTickEnabled());
	return true;
}
#endif
