#include "Animation/ProjectRAnimNotifyState_HitWindow.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "Animation/AnimSequenceBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "ProjectRGameplayTags.h"

namespace
{
void SendHitWindowEvent(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, FGameplayTag Tag)
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	// Preview actors have no ASC; SendGameplayEventToActor would log an error for them.
	if (Owner && UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Owner))
	{
		FGameplayEventData Payload;
		Payload.EventTag = Tag;
		Payload.Instigator = Owner;
		Payload.OptionalObject = Animation;
		UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(Owner, Tag, Payload);
	}
}
}

void UProjectRAnimNotifyState_HitWindow::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);
	SendHitWindowEvent(MeshComp, Animation, ProjectRGameplayTags::Event_Montage_HitWindowBegin);
}

void UProjectRAnimNotifyState_HitWindow::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);
	SendHitWindowEvent(MeshComp, Animation, ProjectRGameplayTags::Event_Montage_HitWindowEnd);
}

FString UProjectRAnimNotifyState_HitWindow::GetNotifyName_Implementation() const
{
	return TEXT("HitWindow");
}
