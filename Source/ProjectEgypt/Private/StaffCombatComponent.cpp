#include "StaffCombatComponent.h"

#include "SetCharacter.h"
#include "PlayerAbilityComponent.h"
#include "AI/EnemyCharacter.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequenceBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "EnhancedInputComponent.h"
#include "InputAction.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "UObject/ConstructorHelpers.h"

bool UStaffCombatComponent::ShouldUseUpperBodyPose() const
{
	const UPlayerAbilityComponent* Abilities = GetOwner() ? GetOwner()->FindComponentByClass<UPlayerAbilityComponent>() : nullptr;
	return bIsGuarding || (Abilities && Abilities->IsMobileCasting());
}

UStaffCombatComponent::UStaffCombatComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	Combo.SetNum(3);
	Combo[2].Damage = 30.f;
	// keep the guard binding available when a blueprint has no override
	static ConstructorHelpers::FObjectFinder<UInputAction> GuardInput(TEXT("/Game/Player/Combat/IA_Parry.IA_Parry"));
	if (GuardInput.Succeeded())
	{
		ParryAction = GuardInput.Object;
	}
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> Sparks(TEXT("/Game/efekty/NS_sparks/NS_sparks.NS_sparks"));
	if (Sparks.Succeeded())
	{
		ImpactSparks = Sparks.Object;
	}
}

void UStaffCombatComponent::BeginPlay()
{
	Super::BeginPlay();
	Character = Cast<ASetCharacter>(GetOwner());
	if (Character)
	{
		AddTickPrerequisiteComponent(Character->GetMesh());
	}
}

void UStaffCombatComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopGuard();
	CancelAttack();
	Super::EndPlay(EndPlayReason);
}

void UStaffCombatComponent::BindInput(UEnhancedInputComponent* Input)
{
	if (Input && AttackAction)
	{
		Input->BindAction(AttackAction, ETriggerEvent::Started, this, &UStaffCombatComponent::Attack);
	}
	if (Input && ParryAction)
	{
		Input->BindAction(ParryAction, ETriggerEvent::Started, this, &UStaffCombatComponent::StartGuard);
		Input->BindAction(ParryAction, ETriggerEvent::Completed, this, &UStaffCombatComponent::StopGuard);
		Input->BindAction(ParryAction, ETriggerEvent::Canceled, this, &UStaffCombatComponent::StopGuard);
	}
}

void UStaffCombatComponent::StartGuard()
{
	if (!IsValid(Character) || bIsGuarding || !Character->CanStartStaffAttack())
	{
		return;
	}

	CancelAttack();
	bIsGuarding = true;
	Character->BeginGuardMovement();
	PerfectParryExpiresAt = GetWorld()->GetTimeSeconds() + FMath::Max(0.f, PerfectParryWindow);
	Character->RefreshMovementFacing();

	PlayGuardAnimation(ParryAnimation, true);
	if (bShowCombatDebug && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(7143, 1.f, FColor::Cyan, TEXT("Guard raised"));
	}
}

void UStaffCombatComponent::PlayGuardAnimation(UAnimSequenceBase* Animation, bool bHoldLastPose, float StartTime)
{
	UAnimInstance* Anim = IsValid(Character) ? Character->GetMesh()->GetAnimInstance() : nullptr;
	if (!Anim || !Animation) return;
	UAnimMontage* Montage = UAnimMontage::CreateSlotAnimationAsDynamicMontage(Animation, AnimationSlot,
		AnimationBlendTime, AnimationBlendTime);
	if (!Montage) return;
	Montage->bEnableAutoBlendOut = !bHoldLastPose;
	if (Anim->Montage_Play(Montage, 1.f, EMontagePlayReturnType::MontageLength, StartTime) <= 0.f) return;
	GuardMontage = Montage;
	if (!bHoldLastPose)
	{
		FOnMontageBlendingOutStarted BlendOut;
		BlendOut.BindUObject(this, &UStaffCombatComponent::OnDeflectBlendingOut);
		Anim->Montage_SetBlendingOutDelegate(BlendOut, Montage);
	}
}

void UStaffCombatComponent::OnDeflectBlendingOut(UAnimMontage* Montage, bool bInterrupted)
{
	if (!bInterrupted && bIsGuarding && Montage == GuardMontage && ParryAnimation &&
		IsValid(Character) && !Character->IsDead())
	{
		// resume the raised pose without replaying the guard entrance
		PlayGuardAnimation(ParryAnimation, true, FMath::Max(0.f, ParryAnimation->GetPlayLength() - UE_KINDA_SMALL_NUMBER));
	}
}

void UStaffCombatComponent::StopGuard()
{
	if (!bIsGuarding && !GuardMontage)
	{
		return;
	}
	bIsGuarding = false;
	PerfectParryExpiresAt = 0.0;
	if (IsValid(Character))
	{
		if (UAnimInstance* Anim = Character->GetMesh()->GetAnimInstance(); Anim && GuardMontage)
		{
			Anim->Montage_Stop(AnimationBlendTime, GuardMontage);
		}
		Character->EndGuardMovement();
		Character->RefreshMovementFacing();
	}
	GuardMontage = nullptr;
}

bool UStaffCombatComponent::IsPerfectParryWindowOpen() const
{
	return bIsGuarding && GetWorld() && GetWorld()->GetTimeSeconds() < PerfectParryExpiresAt;
}

EStaffDefenseResult UStaffCombatComponent::ResolveIncomingAttack(const FVector& AttackDirection, AActor* Attacker)
{
	EStaffDefenseResult Result = EStaffDefenseResult::Unblocked;
	if (IsValid(Character) && !Character->IsDead())
	{
		const FVector ToAttacker = -AttackDirection.GetSafeNormal2D();
		const float MinFacingDot = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(GuardAngle, 0.f, 360.f) * 0.5f));
		const bool bInGuardArc = !ToAttacker.IsNearlyZero() &&
			FVector::DotProduct(Character->GetActorForwardVector(), ToAttacker) >= MinFacingDot;
		if (bIsGuarding && bInGuardArc)
		{
			Result = IsPerfectParryWindowOpen() ? EStaffDefenseResult::PerfectParry : EStaffDefenseResult::Guarded;
			PerfectParryExpiresAt = 0.0;
		}
	}
	if (bShowCombatDebug && GEngine)
	{
		const TCHAR* Message = Result == EStaffDefenseResult::PerfectParry ? TEXT("Perfect parry") :
			Result == EStaffDefenseResult::Guarded ? TEXT("Guarded hit") : TEXT("Unblocked hit");
		const FColor Color = Result == EStaffDefenseResult::PerfectParry ? FColor::Green :
			Result == EStaffDefenseResult::Guarded ? FColor::Yellow : FColor::Red;
		GEngine->AddOnScreenDebugMessage(7144, 2.f, Color, Message);
	}
	if (Result == EStaffDefenseResult::PerfectParry)
	{
		if (AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(Attacker))
		{
			Enemy->NotifyParried();
		}
		UGameplayStatics::PlaySoundAtLocation(this, ParrySound, Character->GetActorLocation(), 1.0f, 1.0f);
	}
	if (Result != EStaffDefenseResult::Unblocked)
	{
		PlayGuardAnimation(ParryDeflectAnimation, false);
		SpawnImpactSparks(GetIncomingImpactLocation(AttackDirection));
	}
	OnDefenseResolved.Broadcast(Result, Attacker);
	return Result;
}

FVector UStaffCombatComponent::GetIncomingImpactLocation(const FVector& AttackDirection) const
{
	const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
	const FVector ToAttacker = -AttackDirection.GetSafeNormal2D();
	const FVector Facing = ToAttacker.IsNearlyZero() ? Character->GetActorForwardVector() : ToAttacker;
	return Character->GetActorLocation() + Facing * (Capsule->GetScaledCapsuleRadius() + 8.f) +
		FVector(0.f, 0.f, Capsule->GetScaledCapsuleHalfHeight() * 0.2f);
}

void UStaffCombatComponent::PlayIncomingHitSparks(const FVector& AttackDirection)
{
	if (IsValid(Character))
	{
		SpawnImpactSparks(GetIncomingImpactLocation(AttackDirection));
	}
}

UNiagaraComponent* UStaffCombatComponent::SpawnImpactSparks(FVector Location)
{
	if (!ImpactSparks || !GetWorld() || Location.ContainsNaN())
	{
		return nullptr;
	}
	// use the authored effect settings; particle counts stay in niagara
	return UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, ImpactSparks, Location);
}

void UStaffCombatComponent::Attack()
{
	if (!IsValid(Character))
	{
		return;
	}
	StopGuard();
	if (IsAttacking())
	{
		if (ComboHit < Combo.Num())
		{
			bNextHitBuffered = true;
		}
		return;
	}
	if (!Character->CanStartStaffAttack() || Combo.IsEmpty())
	{
		return;
	}

	Character->PrepareForStaffAttack();
	const bool bCanContinue = Combo.IsValidIndex(NextComboStep) && GetWorld()->GetTimeSeconds() <= ComboExpiresAt;
	const int32 StepIndex = bCanContinue ? NextComboStep : 0;
	NextComboStep = INDEX_NONE;
	if (StartStep(StepIndex))
	{
		Character->RefreshMovementFacing();
		SetComponentTickEnabled(true);
	}
}

void UStaffCombatComponent::SetMovementIntent(bool bWantsToMove)
{
	bHasMovementIntent = bWantsToMove;
	if (bWantsToMove && !IsAttacking())
	{
		NextComboStep = INDEX_NONE;
		ComboExpiresAt = 0.0;
	}
}

bool UStaffCombatComponent::StartStep(int32 StepIndex)
{
	UAnimInstance* Anim = Character->GetMesh()->GetAnimInstance();
	if (!Anim || !Combo.IsValidIndex(StepIndex) || !Combo[StepIndex].Animation)
	{
		UE_LOG(LogTemp, Warning, TEXT("Assign all three staff animations on the Staff Combat component."));
		return false;
	}
	const FStaffComboStep& Step = Combo[StepIndex];
	Anim->SetRootMotionMode(ERootMotionMode::RootMotionFromMontagesOnly);
	UAnimMontage* Montage = Anim->PlaySlotAnimationAsDynamicMontage(Step.Animation, AnimationSlot,
		AnimationBlendTime, AnimationBlendTime, FMath::Max(0.01f, ComboPlayRate), 1);
	if (!Montage)
	{
		UE_LOG(LogTemp, Error, TEXT("Could not play staff combo hit %d."), StepIndex + 1);
		return false;
	}
	ActiveMontage = Montage;
	ComboHit = StepIndex + 1;
	bNextHitBuffered = false;
	bHitWindowWasActive = false;
	PreviousStepProgress = 0.f;
	HitTargets.Reset();
	Character->ConsumeMovementInputVector();
	Character->GetCharacterMovement()->StopMovementImmediately();
	if (bShowCombatDebug && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(7141, 0.8f, FColor::Cyan,
			FString::Printf(TEXT("Staff combo: %d / %d"), ComboHit, Combo.Num()));
	}
	return true;
}

float UStaffCombatComponent::GetComboStepDuration(int32 StepIndex) const
{
	if (!Combo.IsValidIndex(StepIndex) || !Combo[StepIndex].Animation) return 0.f;
	const UAnimSequenceBase* Animation = Combo[StepIndex].Animation;
	return Animation->GetPlayLength() / FMath::Max(0.01f, FMath::Abs(Animation->RateScale) * ComboPlayRate);
}

float UStaffCombatComponent::GetStepProgress() const
{
	if (!IsValid(Character) || !ActiveMontage || !Combo.IsValidIndex(ComboHit - 1))
	{
		return 0.f;
	}
	const UAnimInstance* Anim = Character->GetMesh()->GetAnimInstance();
	const float Length = ActiveMontage->GetPlayLength();
	return Anim && Length > UE_SMALL_NUMBER ? Anim->Montage_GetPosition(ActiveMontage) / Length : 0.f;
}

void UStaffCombatComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!IsAttacking() || !IsValid(Character))
	{
		return;
	}
	UAnimInstance* Anim = Character->GetMesh()->GetAnimInstance();
	if (!Anim || !ActiveMontage || !Anim->Montage_IsActive(ActiveMontage))
	{
		if (Anim && !bHasMovementIntent && bNextHitBuffered && Combo.IsValidIndex(ComboHit) && StartStep(ComboHit))
		{
			return;
		}
		FinishCombo(false, Anim != nullptr && !bHasMovementIntent);
		return;
	}
	const FStaffComboStep& Step = Combo[ComboHit - 1];
	const float Progress = GetStepProgress();
	const float HitOpen = FMath::Clamp(Step.HitOpen, 0.f, 1.f);
	const float HitClose = FMath::Clamp(Step.HitClose, HitOpen, 1.f);
	const bool bHitActive = Progress >= HitOpen && PreviousStepProgress <= HitClose;
	if (bHitActive)
	{
		if (bUseForgivingHitDetection)
		{
			TraceForwardHits();
		}
		else
		{
			TraceStaffHits(!bHitWindowWasActive);
		}
		if (!IsAttacking())
		{
			return;
		}
	}
	bHitWindowWasActive = bHitActive;
	PreviousStepProgress = Progress;
}

void UStaffCombatComponent::FinishCombo(bool bStopAnimation, bool bAllowContinuation)
{
	if (!IsAttacking())
	{
		return;
	}
	if (IsValid(Character))
	{
		if (bStopAnimation && ActiveMontage)
		{
			if (UAnimInstance* Anim = Character->GetMesh()->GetAnimInstance())
			{
				Anim->Montage_Stop(0.f, ActiveMontage);
			}
		}
	}
	NextComboStep = bAllowContinuation && Combo.IsValidIndex(ComboHit) ? ComboHit : INDEX_NONE;
	ComboExpiresAt = GetWorld()->GetTimeSeconds() + FMath::Max(0.f, ComboGracePeriod);
	if (IsValid(Character))
	{
		Character->GetCharacterMovement()->StopMovementImmediately();
	}
	ComboHit = 0;
	ActiveMontage = nullptr;
	bNextHitBuffered = false;
	bHitWindowWasActive = false;
	HitTargets.Reset();
	SetComponentTickEnabled(false);
	if (IsValid(Character))
	{
		Character->RefreshMovementFacing();
	}
}

void UStaffCombatComponent::CancelAttack()
{
	FinishCombo(true);
	NextComboStep = INDEX_NONE;
	ComboExpiresAt = 0.0;
}

void UStaffCombatComponent::TraceForwardHits()
{
	// keep placeholder swings usable with a wider hit area
	const FVector Origin = Character->GetActorLocation();
	const FVector Forward = Character->GetActorForwardVector();
	const float MinFacingDot = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(AttackHalfAngle, 0.f, 180.f)));
	FCollisionObjectQueryParams Objects(ECC_Pawn);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(StaffForwardAttack), false, Character);
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, Origin, FQuat::Identity, Objects,
		FCollisionShape::MakeSphere(FMath::Max(1.f, AttackReach)), Params);
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Target = Overlap.GetActor();
		if (!IsValid(Target) || Target == Character)
		{
			continue;
		}
		const AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(Target);
		const FVector TargetPoint = Enemy ? Enemy->GetCombatTargetLocation() : Target->GetActorLocation();
		const FVector ToTarget = (TargetPoint - Origin).GetSafeNormal2D();
		if (!ToTarget.IsNearlyZero() && FVector::DotProduct(Forward, ToTarget) < MinFacingDot)
		{
			continue;
		}
		ProcessHit(FHitResult(Target, Overlap.GetComponent(), TargetPoint, -ToTarget));
	}
	if (bShowCombatDebug)
	{
		DrawDebugCone(GetWorld(), Origin, Forward, AttackReach, FMath::DegreesToRadians(AttackHalfAngle),
			FMath::DegreesToRadians(30.f), 16, FColor::Orange, false, 0.05f);
	}
}

void UStaffCombatComponent::TraceStaffHits(bool bFirstActiveFrame)
{
	const UStaticMeshComponent* Staff = Character->GetStaffMesh();
	if (!Staff || !Staff->GetStaticMesh())
	{
		return;
	}
	FVector Base;
	FVector Tip;
	if (Staff->DoesSocketExist(TEXT("StaffBase")) && Staff->DoesSocketExist(TEXT("StaffTip")))
	{
		// the trace follows the shaft even when the mesh has an offset pivot
		Base = Staff->GetSocketLocation(TEXT("StaffBase"));
		Tip = Staff->GetSocketLocation(TEXT("StaffTip"));
	}
	else
	{
		const FBox Bounds = Staff->GetStaticMesh()->GetBoundingBox();
		const FVector HalfLength(0.f, 0.f, Bounds.GetExtent().Z);
		Base = Staff->GetComponentTransform().TransformPosition(Bounds.GetCenter() - HalfLength);
		Tip = Staff->GetComponentTransform().TransformPosition(Bounds.GetCenter() + HalfLength);
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(StaffAttack), false, Character);
	const FCollisionShape Shape = FCollisionShape::MakeSphere(FMath::Max(0.1f, HitRadius));
	auto Sweep = [&](const FVector& Start, const FVector& End)
	{
		TArray<FHitResult> Hits;
		GetWorld()->SweepMultiByObjectType(Hits, Start, End, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn), Shape, Params);
		for (const FHitResult& Hit : Hits)
		{
			ProcessHit(Hit);
		}
	};
	Sweep(Base, Tip);
	if (!bFirstActiveFrame)
	{
		for (int32 Sample = 0; Sample <= 6; ++Sample)
		{
			const float Alpha = Sample / 6.f;
			Sweep(FMath::Lerp(PreviousStaffBase, PreviousStaffTip, Alpha), FMath::Lerp(Base, Tip, Alpha));
		}
	}
	PreviousStaffBase = Base;
	PreviousStaffTip = Tip;
	if (bShowCombatDebug)
	{
		DrawDebugLine(GetWorld(), Base, Tip, FColor::Orange, false, 0.08f, 0, 3.f);
	}
}

void UStaffCombatComponent::ProcessHit(const FHitResult& Hit)
{
	AActor* Target = Hit.GetActor();
	if (!IsAttacking() || !Combo.IsValidIndex(ComboHit - 1) ||
		!IsValid(Target) || !Target->CanBeDamaged() || !Target->ActorHasTag(DamageableTargetTag) || HitTargets.Contains(Target))
	{
		return;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(StaffHitObstruction), false, Character);
	Params.AddIgnoredActor(Target);
	if (GetWorld()->LineTraceTestByChannel(Character->GetActorLocation(), Hit.ImpactPoint, ECC_Visibility, Params))
	{
		return;
	}
	// each enemy can only take one hit per swing
	HitTargets.Add(Target);
	const int32 HitNumber = ComboHit;
	const float Damage = Combo[ComboHit - 1].Damage;
	FVector ImpactLocation = Hit.ImpactPoint;
	if (!Hit.bBlockingHit && Hit.GetComponent())
	{
		// the forgiving query supplies a capsule center rather than a surface hit
		FVector SurfacePoint;
		if (Hit.GetComponent()->GetClosestPointOnCollision(Character->GetActorLocation(), SurfacePoint) > 0.f)
		{
			ImpactLocation = SurfacePoint;
		}
	}
	const float AppliedDamage = UGameplayStatics::ApplyPointDamage(Target, Damage, Character->GetActorForwardVector(), Hit,
		Character->GetController(), Character, UDamageType::StaticClass());
	if (AppliedDamage > 0.f)
	{
		SpawnImpactSparks(ImpactLocation);
	}
	OnStaffHit.Broadcast(Target, HitNumber, AppliedDamage);
	if (bShowCombatDebug)
	{
		DrawDebugSphere(GetWorld(), Hit.ImpactPoint, 8.f, 12, FColor::Green, false, 0.3f);
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(7142, 1.f, FColor::Green,
				FString::Printf(TEXT("Hit %d: %s (%.0f damage)"), HitNumber, *Target->GetName(), AppliedDamage));
		}
	}
}
