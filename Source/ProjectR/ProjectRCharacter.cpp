// Copyright Epic Games, Inc. All Rights Reserved.

#include "ProjectRCharacter.h"
#include "ProjectR.h"
#include "ProjectRGameMode.h"
#include "ProjectRCharacterData.h"
#include "Components/StaticMeshComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Movement/ProjectRMoveCommandComponent.h"
#include "AbilitySystem/ProjectRActionStateViewComponent.h"
#include "AbilitySystem/ProjectRAbilitySystemComponent.h"
#include "AbilitySystem/ProjectRSkillModifierComponent.h"
#include "ProjectRGameplayTags.h"
#include "UObject/ConstructorHelpers.h"
#include "Camera/CameraComponent.h"
#include "Combat/ProjectRAimIndicatorComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Materials/Material.h"
#include "Engine/World.h"

AProjectRCharacter::AProjectRCharacter()
{
	TeamId = FGenericTeamId(0);

	ActionStateViewComponent = CreateDefaultSubobject<UProjectRActionStateViewComponent>(TEXT("ActionStateViewComponent"));

	SkillModifierComponent = CreateDefaultSubobject<UProjectRSkillModifierComponent>(TEXT("SkillModifierComponent"));

	MoveCommandComponent = CreateDefaultSubobject<UProjectRMoveCommandComponent>(TEXT("MoveCommandComponent"));

	AimIndicatorComponent = CreateDefaultSubobject<UProjectRAimIndicatorComponent>(TEXT("AimIndicatorComponent"));
	AimIndicatorComponent->SetupAttachment(GetRootComponent());

	// Set size for player capsule
	GetCapsuleComponent()->InitCapsuleSize(42.f, 96.0f);

	// Don't rotate character to camera direction
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	// Configure character movement
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 640.f, 0.f);
	GetCharacterMovement()->bConstrainToPlane = true;
	GetCharacterMovement()->bSnapToPlaneAtStart = true;

	// non-zero acceleration and plays the locomotion animation. (Short Click Defense)
	GetCharacterMovement()->MaxAcceleration = 1024.f;
	if (FNavMovementProperties* NavMovementProperties = GetCharacterMovement()->GetNavMovementProperties())
	{
		NavMovementProperties->bUseAccelerationForPaths = true;
		NavMovementProperties->bUseFixedBrakingDistanceForPaths = true;
		NavMovementProperties->FixedPathBrakingDistance = 200.f;
	}

	// Create the camera boom component
	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));

	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->SetUsingAbsoluteRotation(true);
	CameraBoom->TargetArmLength = 800.f;
	CameraBoom->SetRelativeRotation(FRotator(-60.f, 0.f, 0.f));
	CameraBoom->bDoCollisionTest = false;

	// Create the camera component
	TopDownCameraComponent = CreateDefaultSubobject<UCameraComponent>(TEXT("TopDownCamera"));

	TopDownCameraComponent->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	TopDownCameraComponent->bUsePawnControlRotation = false;

	// Activate ticking in order to update the cursor every frame.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
}

void AProjectRCharacter::SetCharacterData(const UProjectRCharacterData* InData)
{
	if (IsActorInitialized())
	{
		UE_LOG(LogProjectR, Warning, TEXT("Ignoring SetCharacterData after initialization on %s"), *GetName());
		return;
	}
	CharacterData = InData;
}

void AProjectRCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	if (!CharacterData) { return; }

	// Blueprint construction has finished, and re-possession won't multiply the speed again.
	GetCharacterMovement()->MaxWalkSpeed *= CharacterData->MoveSpeedRate;
	USkeletalMeshComponent* Body = GetMesh();
	if (CharacterData->Mesh)
	{
		Body->SetSkeletalMesh(CharacterData->Mesh);
	}
	else
	{
		UE_LOG(LogProjectR, Warning, TEXT("Missing character mesh on %s, keeping Blueprint mesh"), *GetNameSafe(CharacterData.Get()));
	}
	if (CharacterData->AnimClass)
	{
		Body->SetAnimInstanceClass(CharacterData->AnimClass);
	}
	else
	{
		UE_LOG(LogProjectR, Warning, TEXT("Missing character anim class on %s, keeping Blueprint anim class"), *GetNameSafe(CharacterData.Get()));
	}

	for (const FProjectRCharacterWeapon& Entry : CharacterData->Weapons)
	{
		if (!Entry.Mesh)
		{
			UE_LOG(LogProjectR, Warning, TEXT("Skipping weapon with no mesh on %s at %s"), *GetName(), *Entry.Socket.ToString());
			continue;
		}
		// DoesSocketExist also accepts bones, which lack the authored socket scale.
		if (!Body->GetSkeletalMeshAsset() || !Body->GetSocketByName(Entry.Socket))
		{
			UE_LOG(LogProjectR, Warning, TEXT("Skipping weapon on %s, missing socket %s"), *GetName(), *Entry.Socket.ToString());
			continue;
		}
		UStaticMeshComponent* Weapon = NewObject<UStaticMeshComponent>(this);
		Weapon->SetStaticMesh(Entry.Mesh);
		Weapon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Weapon->SetGenerateOverlapEvents(false);
		Weapon->SetupAttachment(Body, Entry.Socket);
		Weapon->SetRelativeTransform(Entry.RelativeTransform);
		Weapon->RegisterComponent();
	}
}

void AProjectRCharacter::BeginPlay()
{
	Super::BeginPlay();

	// Read the component so Blueprint overrides of the starting arm length are respected.
	TargetZoomLength = FMath::Clamp(CameraBoom->TargetArmLength, MinZoomLength, MaxZoomLength);
	CameraBoom->TargetArmLength = TargetZoomLength;
}

void AProjectRCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!FMath::IsNearlyEqual(CameraBoom->TargetArmLength, TargetZoomLength))
	{
		CameraBoom->TargetArmLength = FMath::FInterpTo(CameraBoom->TargetArmLength, TargetZoomLength, GetWorld()->GetDeltaSeconds(), ZoomInterpSpeed);
	}
}

void AProjectRCharacter::AddZoomInput(float AxisValue)
{
	TargetZoomLength = FMath::Clamp(TargetZoomLength - AxisValue * ZoomStep, MinZoomLength, MaxZoomLength);
}

const UProjectRAbilitySet* AProjectRCharacter::GetStartupAbilitySet() const
{
	return CharacterData ? CharacterData->AbilitySet.Get() : Super::GetStartupAbilitySet();
}

UAnimMontage* AProjectRCharacter::GetDeathMontage() const
{
	return CharacterData ? CharacterData->DeathMontage.Get() : DeathMontage.Get();
}

float AProjectRCharacter::GetInitialMaxHealth() const
{
	// The base calls this only on the first possession, as with enemy setup.
	if (!GetDeathMontage())
	{
		UE_LOG(LogProjectR, Warning, TEXT("Missing player death montage on %s"), *GetName());
	}
	return CharacterData ? CharacterData->MaxHealth : Super::GetInitialMaxHealth();
}

void AProjectRCharacter::HandleDeath()
{
	if (IsDead()) { return; }
	Super::HandleDeath();
	if (UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance())
	{
		AnimInstance->Montage_Stop(0.f);
	}
	UAnimMontage* Montage = GetDeathMontage();
	const float DeathAnimDuration = Montage ? PlayAnimMontage(Montage) : 0.f;
	if (AProjectRGameMode* GameMode = GetWorld()->GetAuthGameMode<AProjectRGameMode>())
	{
		GameMode->HandlePlayerDeath(this, DeathAnimDuration);
	}
}
