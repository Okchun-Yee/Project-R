#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AIController.h"
#include "AbilitySystem/Abilities/ProjectRAbility_Dodge.h"
#include "AbilitySystem/Effects/ProjectRGameplayEffect_Steadfast.h"
#include "AbilitySystem/ProjectRAbilitySet.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRAttributeSet.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ProjectRCharacterData.h"
#include "ProjectRGameplayTags.h"
#include "Tests/Support/ProjectRTestGameMode.h"
#include "Tests/Support/ProjectRTestPlayerCharacter.h"
#include "Tests/Support/ProjectRTestWorld.h"
#include "UObject/UnrealType.h"

namespace ProjectRCharacterDataTests
{
UProjectRAbilitySet* MakeSet(UObject* Outer)
{
	UProjectRAbilitySet* Set = NewObject<UProjectRAbilitySet>(Outer);
	Set->Abilities = {{UProjectRAbility_Dodge::StaticClass(), ProjectRGameplayTags::Event_Input_Dodge}};
	Set->Effects.Add(UProjectRGameplayEffect_Steadfast::StaticClass());
	return Set;
}

UProjectRCharacterData* MakeData(UObject* Outer, FName ID)
{
	UProjectRCharacterData* Data = NewObject<UProjectRCharacterData>(Outer);
	Data->CharacterID = ID;
	Data->MaxHealth = 175.f;
	Data->MoveSpeedRate = 1.5f;
	Data->Mesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/KayKit/Adventurers/SK_Knight.SK_Knight"));
	Data->AnimClass = LoadClass<UAnimInstance>(nullptr, TEXT("/Game/ProjectR/Characters/Player/ABP_Player_Knight.ABP_Player_Knight_C"));
	Data->AbilitySet = MakeSet(Data);
	Data->DeathMontage = NewObject<UAnimMontage>(Data);
	return Data;
}

void CheckAbilities(FAutomationTestBase& Test, UAbilitySystemComponent* ASC, bool bGranted)
{
	Test.TestEqual(TEXT("Dodge granted"), ASC->FindAbilitySpecFromClass(UProjectRAbility_Dodge::StaticClass()) != nullptr, bGranted);
	const float FrontDamage = ASC->GetSetChecked<UProjectRAttributeSet>()->GetFrontDamageTaken();
	Test.TestTrue(TEXT("Steadfast passive multiplier"), FMath::IsNearlyEqual(FrontDamage, bGranted ? 0.8f : 1.f));
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectRCharacterDataWeaponsTest, "ProjectR.Character.Data.Weapons",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectRCharacterDataWeaponsTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRCharacterDataTests;
	FProjectRTestWorld World;
	auto* Player = World.Get().SpawnActorDeferred<AProjectRTestPlayerCharacter>(
		AProjectRTestPlayerCharacter::StaticClass(), FTransform::Identity);
	if (!TestNotNull(TEXT("Deferred player"), Player)) { return false; }
	auto* Data = MakeData(Player, TEXT("Knight"));
	if (!TestNotNull(TEXT("Knight mesh"), Data->Mesh.Get()) || !TestNotNull(TEXT("Animation class"), Data->AnimClass.Get())) { return false; }
	FProjectRCharacterWeapon Sword;
	Sword.Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/KayKit/Weapons/SM_Sword_A.SM_Sword_A"));
	Sword.RelativeTransform = FTransform(FRotator(0, 30, 0), FVector(1, 2, 3), FVector(1.25));
	FProjectRCharacterWeapon Shield;
	Shield.Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/KayKit/Weapons/SM_Shield_B.SM_Shield_B"));
	Shield.Socket = TEXT("WeaponSocket_L");
	if (!TestNotNull(TEXT("Sword"), Sword.Mesh.Get()) || !TestNotNull(TEXT("Shield"), Shield.Mesh.Get())) { return false; }
	Data->Weapons = {Sword, Shield, FProjectRCharacterWeapon()};
	Data->Weapons.Add_GetRef(Sword).Socket = TEXT("MissingSocket");
	// A real bone is a valid attach target in UE but is not a weapon socket.
	const FName Bone = Data->Mesh->GetRefSkeleton().GetBoneName(0);
	Data->Weapons.Add_GetRef(Sword).Socket = Bone;
	AddExpectedMessagePlain(TEXT("Skipping weapon with no mesh"), ELogVerbosity::Warning);
	AddExpectedMessagePlain(TEXT("missing socket MissingSocket"), ELogVerbosity::Warning);
	AddExpectedMessagePlain(FString::Printf(TEXT("missing socket %s"), *Bone.ToString()), ELogVerbosity::Warning);

	Player->GetCharacterMovement()->MaxWalkSpeed = 320.f;
	Player->SetCharacterData(Data);
	Player->FinishSpawning(FTransform::Identity);
	TestEqual(TEXT("Speed at initialization"), Player->GetCharacterMovement()->MaxWalkSpeed, 480.f);
	TestTrue(TEXT("Selected mesh"), Player->GetMesh()->GetSkeletalMeshAsset() == Data->Mesh.Get());
	TestTrue(TEXT("Selected animation"), Player->GetMesh()->GetAnimClass() == Data->AnimClass.Get());
	AddExpectedMessagePlain(TEXT("Ignoring SetCharacterData after initialization"), ELogVerbosity::Warning);
	Player->SetCharacterData(nullptr);
	TestTrue(TEXT("Late change ignored before possession"), Player->GetCharacterData() == Data);
	auto* Controller = World.Get().SpawnActor<AAIController>();
	Controller->Possess(Player);
	if (!Player->HasActorBegunPlay()) { Player->DispatchBeginPlay(); }
	Controller->UnPossess();
	Controller->Possess(Player);
	TestEqual(TEXT("Speed multiplied only once"), Player->GetCharacterMovement()->MaxWalkSpeed, 480.f);
	TInlineComponentArray<UStaticMeshComponent*> Weapons(Player);
	// In the editor the camera adds its own static mesh component to show the camera model.
	Weapons.RemoveAll([](const UStaticMeshComponent* Component) { return Component->IsVisualizationComponent(); });
	TestEqual(TEXT("Only valid weapons registered once"), Weapons.Num(), 2);
	for (const auto& Entry : {Sword, Shield})
	{
		auto* Found = Weapons.FindByPredicate([&Entry](UStaticMeshComponent* Component)
		{
			return Component->GetStaticMesh() == Entry.Mesh.Get();
		});
		if (!TestTrue(TEXT("Weapon mesh found"), Found != nullptr)) { continue; }
		UStaticMeshComponent* Weapon = *Found;
		TestTrue(TEXT("Registered"), Weapon->IsRegistered());
		TestTrue(TEXT("Attached to body"), Weapon->GetAttachParent() == Player->GetMesh());
		TestEqual(TEXT("Socket"), Weapon->GetAttachSocketName(), Entry.Socket);
		TestTrue(TEXT("Relative transform including scale"), Weapon->GetRelativeTransform().Equals(Entry.RelativeTransform));
		TestEqual(TEXT("No collision"), Weapon->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
		TestFalse(TEXT("No overlaps"), Weapon->GetGenerateOverlapEvents());
	}
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRCharacterDataDefaultsTest, "ProjectR.Character.Data.Defaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRCharacterDataDefaultsTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("NoData"), TEXT("MissingFields")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRCharacterDataDefaultsTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRCharacterDataTests;
	FProjectRTestWorld World;
	auto* Player = World.Get().SpawnActorDeferred<AProjectRTestPlayerCharacter>(
		AProjectRTestPlayerCharacter::StaticClass(), FTransform::Identity);
	if (!TestNotNull(TEXT("Deferred player"), Player)) { return false; }
	auto* Defaults = MakeData(Player, TEXT("Defaults"));
	if (!TestNotNull(TEXT("Default mesh"), Defaults->Mesh.Get()) || !TestNotNull(TEXT("Default animation"), Defaults->AnimClass.Get())) { return false; }
	Player->GetMesh()->SetSkeletalMesh(Defaults->Mesh);
	Player->GetMesh()->SetAnimInstanceClass(Defaults->AnimClass);
	Player->GetCharacterMovement()->MaxWalkSpeed = 370.f;
	FindFProperty<FFloatProperty>(Player->GetClass(), TEXT("DefaultMaxHealth"))->SetPropertyValue_InContainer(Player, 123.f);
	FindFProperty<FObjectProperty>(Player->GetClass(), TEXT("StartupAbilitySet"))->SetObjectPropertyValue_InContainer(Player, Defaults->AbilitySet.Get());
	FindFProperty<FObjectProperty>(Player->GetClass(), TEXT("DeathMontage"))->SetObjectPropertyValue_InContainer(Player, Defaults->DeathMontage.Get());

	const bool bNoData = Parameters == TEXT("NoData");
	if (!bNoData)
	{
		AddExpectedMessagePlain(TEXT("Missing character mesh"), ELogVerbosity::Warning);
		AddExpectedMessagePlain(TEXT("Missing character anim class"), ELogVerbosity::Warning);
		AddExpectedMessagePlain(TEXT("No startup ability set"), ELogVerbosity::Warning);
		AddExpectedMessagePlain(TEXT("Missing player death montage"), ELogVerbosity::Warning);
		Player->SetCharacterData(NewObject<UProjectRCharacterData>(Player));
	}
	Player->FinishSpawning(FTransform::Identity);
	World.Get().SpawnActor<AAIController>()->Possess(Player);
	if (!Player->HasActorBegunPlay()) { Player->DispatchBeginPlay(); }
	TestTrue(TEXT("Property mesh retained"), Player->GetMesh()->GetSkeletalMeshAsset() == Defaults->Mesh.Get());
	TestTrue(TEXT("Property animation retained"), Player->GetMesh()->GetAnimClass() == Defaults->AnimClass.Get());
	TestEqual(TEXT("Property speed retained"), Player->GetCharacterMovement()->MaxWalkSpeed, 370.f);
	TestTrue(TEXT("Property montage only without data"), Player->GetDeathMontage() == (bNoData ? Defaults->DeathMontage.Get() : nullptr));
	auto* ASC = Player->GetAbilitySystemComponent();
	TestEqual(TEXT("Health source"), ASC->GetSetChecked<UProjectRAttributeSet>()->GetHealth(), bNoData ? 123.f : 100.f);
	CheckAbilities(*this, ASC, bNoData);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectRCharacterDataGameModeTest, "ProjectR.Character.Data.GameMode",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FProjectRCharacterDataGameModeTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const TArray<FString> Cases = {TEXT("Find"), TEXT("Option"), TEXT("Default"), TEXT("Unknown"), TEXT("NoDefault")};
	Names.Append(Cases);
	Commands.Append(Cases);
}

bool FProjectRCharacterDataGameModeTest::RunTest(const FString& Parameters)
{
	using namespace ProjectRCharacterDataTests;
	FProjectRTestWorld World(false, AProjectRTestGameMode::StaticClass());
	auto* Mode = World.Get().GetAuthGameMode<AProjectRTestGameMode>();
	if (!TestNotNull(TEXT("Test game mode"), Mode)) { return false; }
	Mode->DefaultPawnClass = AProjectRTestPlayerCharacter::StaticClass();
	auto* Knight = MakeData(Mode, TEXT("Knight"));
	auto* Other = MakeData(Mode, TEXT("Other"));
	Other->MaxHealth = 210.f;
	Mode->Characters = {nullptr, NewObject<UProjectRCharacterData>(Mode), Knight, Other};
	if (Parameters == TEXT("Find"))
	{
		TestNull(TEXT("None cannot match unnamed entry"), Mode->FindCharacterData(NAME_None));
		TestNull(TEXT("Unknown ID"), Mode->FindCharacterData(TEXT("Unknown")));
		TestTrue(TEXT("Search skips null entries"), Mode->FindCharacterData(TEXT("Other")) == Other);
		return true;
	}

	const bool bNoDefault = Parameters == TEXT("NoDefault");
	Mode->DefaultCharacter = bNoDefault ? nullptr : Knight;
	Mode->OptionsString.Empty();
	if (Parameters == TEXT("Option"))
	{
		Mode->OptionsString = TEXT("?OtherOption=1?Character=Other");
	}
	else if (Parameters == TEXT("Unknown"))
	{
		AddExpectedMessagePlain(TEXT("Unknown character ID 'Unknown'"), ELogVerbosity::Warning);
		Mode->OptionsString = TEXT("?Character=Unknown");
	}

	auto* Controller = World.Get().SpawnActor<AAIController>();
	FAutomationTestExecutionInfo Before;
	GetExecutionInfo(Before);
	auto* Player = Cast<AProjectRTestPlayerCharacter>(Mode->SpawnDefaultPawnAtTransform(Controller, FTransform::Identity));
	if (!TestNotNull(TEXT("Default pawn spawned"), Player)) { return false; }
	TestTrue(TEXT("Transient pawn"), Player->HasAnyFlags(RF_Transient));
	TestTrue(TEXT("Spawn finished"), Player->IsActorInitialized());
	TestNull(TEXT("Not yet possessed"), Player->GetController());
	if (bNoDefault)
	{
		FAutomationTestExecutionInfo After;
		GetExecutionInfo(After);
		TestEqual(TEXT("No warning for unconfigured spawn"), After.GetWarningTotal(), Before.GetWarningTotal());
		TestNull(TEXT("Engine spawn without data"), Player->GetCharacterData());
		return true;
	}

	const auto* Expected = Parameters == TEXT("Option") ? Other : Knight;
	TestTrue(TEXT("Data selected before possession"), Player->GetCharacterData() == Expected);
	TestTrue(TEXT("Mesh applied before possession"), Player->GetMesh()->GetSkeletalMeshAsset() == Expected->Mesh.Get());
	TestTrue(TEXT("Data montage"), Player->GetDeathMontage() == Expected->DeathMontage.Get());
	Controller->Possess(Player);
	auto* ASC = Player->GetAbilitySystemComponent();
	const auto* Attributes = ASC->GetSetChecked<UProjectRAttributeSet>();
	TestEqual(TEXT("Selected maximum"), Attributes->GetMaxHealth(), Expected->MaxHealth);
	TestEqual(TEXT("Starts at full health"), Attributes->GetHealth(), Expected->MaxHealth);
	CheckAbilities(*this, ASC, true);
	return true;
}
#endif
