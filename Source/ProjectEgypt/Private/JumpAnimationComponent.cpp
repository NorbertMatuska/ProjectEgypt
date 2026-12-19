#include "JumpAnimationComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

UJumpAnimationComponent::UJumpAnimationComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UJumpAnimationComponent::BeginPlay()
{
	Super::BeginPlay();
	Character = Cast<ACharacter>(GetOwner());
	if (!Character || !HasAirborneAnimations())
	{
		SetComponentTickEnabled(false);
		return;
	}
	AddTickPrerequisiteComponent(Character->GetCharacterMovement());
	Character->GetMesh()->AddTickPrerequisiteComponent(this);
}

void UJumpAnimationComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopAnimation();
	if (IsValid(Character) && Character->GetMesh())
	{
		Character->GetMesh()->RemoveTickPrerequisiteComponent(this);
	}
	Super::EndPlay(EndPlayReason);
}

void UJumpAnimationComponent::StopAnimation()
{
	if (IsValid(Character) && Character->GetMesh())
	{
		if (UAnimInstance* Anim = Character->GetMesh()->GetAnimInstance(); Anim && CurrentMontage)
		{
			Anim->Montage_Stop(BlendTime, CurrentMontage);
		}
	}
	CurrentMontage = nullptr;
	CurrentPhase = EPhase::None;
}

void UJumpAnimationComponent::PlayAnimation(UAnimSequence* Sequence, EPhase Phase)
{
	StopAnimation();
	UAnimInstance* Anim = Character->GetMesh()->GetAnimInstance();
	if (!Anim || !Sequence)
	{
		return;
	}
	const float PlayRate = Phase == EPhase::Landing ? FMath::Max(0.1f, LandingPlayRate) : 1.f;
	UAnimMontage* Montage = UAnimMontage::CreateSlotAnimationAsDynamicMontage(Sequence, AnimationSlot, BlendTime, BlendTime);
	if (!Montage)
	{
		return;
	}
	// keep the takeoff pose until descent, and loop the fall until touching ground
	Montage->bEnableAutoBlendOut = Phase == EPhase::Landing;
	if (Anim->Montage_Play(Montage, PlayRate, EMontagePlayReturnType::MontageLength, 0.f, false) <= 0.f)
	{
		return;
	}
	CurrentMontage = Montage;
	CurrentPhase = Phase;
	if (Phase == EPhase::Falling)
	{
		const FName Section = Montage->GetSectionName(0);
		Anim->Montage_SetNextSection(Section, Section, Montage);
	}
}

void UJumpAnimationComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!IsValid(Character))
	{
		return;
	}
	USkeletalMeshComponent* Mesh = Character->GetMesh();
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	UAnimInstance* Anim = Mesh->GetAnimInstance();
	if (!Anim || Mesh->bPauseAnims || Mesh->GetAnimationMode() != EAnimationMode::AnimationBlueprint || Movement->MovementMode == MOVE_None)
	{
		StopAnimation();
		bWasAirborne = false;
		return;
	}
	const bool bAirborne = Movement->IsFalling();
	UAnimMontage* Other = Anim->GetCurrentActiveMontage();
	if (Other && Other != CurrentMontage && Anim->Montage_IsPlaying(Other))
	{
		// damage reactions and combat animations take priority
		StopAnimation();
		bWasAirborne = bAirborne;
		return;
	}
	if (bAirborne)
	{
		if (!bWasAirborne || !CurrentMontage || !Anim->Montage_IsActive(CurrentMontage))
		{
			const bool bTakeoff = !bWasAirborne && Movement->Velocity.Z > 0.f;
			PlayAnimation(bTakeoff ? JumpAnimation : FallAnimation, bTakeoff ? EPhase::Takeoff : EPhase::Falling);
		}
		else if (CurrentPhase == EPhase::Takeoff && Movement->Velocity.Z <= 0.f)
		{
			PlayAnimation(FallAnimation, EPhase::Falling);
		}
		else if (CurrentPhase == EPhase::Falling && Movement->Velocity.Z > 50.f)
		{
			// an airborne launch starts a new ascent rather than holding the falling pose
			PlayAnimation(JumpAnimation, EPhase::Takeoff);
		}
	}
	else if (bWasAirborne)
	{
		PlayAnimation(LandAnimation, EPhase::Landing);
	}
	else if (CurrentPhase == EPhase::Landing && Character->IsPlayerControlled() && Movement->Velocity.SizeSquared2D() > 100.f)
	{
		// let moving players return straight to locomotion
		StopAnimation();
	}
	else if (CurrentMontage && !Anim->Montage_IsActive(CurrentMontage))
	{
		CurrentMontage = nullptr;
		CurrentPhase = EPhase::None;
	}
	bWasAirborne = bAirborne;
}
