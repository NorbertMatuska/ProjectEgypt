#include "SetCharacter.h"
#include "StaffCombatComponent.h"
#include "Animation/AnimSequence.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "DrawDebugHelpers.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/RootMotionSource.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputActionValue.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "ResourceComponent.h"
#include "HealthComponent.h"

ASetCharacter::ASetCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(42.f, 96.f);

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bOrientRotationToMovement = true;
	Movement->RotationRate = FRotator(0.f, 540.f, 0.f);
	Movement->MaxWalkSpeed = 500.f;
	Movement->MinAnalogWalkSpeed = 20.f;
	Movement->BrakingDecelerationWalking = 2000.f;
	Movement->JumpZVelocity = 700.f;
	Movement->AirControl = 0.35f;

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(GetRootComponent());
	CameraBoom->TargetArmLength = 400.f;
	CameraBoom->TargetOffset = FVector(0.f, 0.f, 60.f);
	CameraBoom->bUsePawnControlRotation = true;
	CameraBoom->bDoCollisionTest = true;

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;

	Staff = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Staff"));
	Staff->SetupAttachment(GetMesh(), StaffAttachmentBone);
	Staff->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Staff->SetRelativeLocation(FVector(-8.f, -30.f, 0.f));
	Staff->SetRelativeRotation(FRotator(0.f, 0.f, 90.f));
	Staff->SetRelativeScale3D(FVector(0.03f, 0.03f, 2.f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> StaffShape(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (StaffShape.Succeeded())
	{
		Staff->SetStaticMesh(StaffShape.Object);
	}
	StaffCombat = CreateDefaultSubobject<UStaffCombatComponent>(TEXT("StaffCombat"));

	HealthComponent = CreateDefaultSubobject<UHealthComponent>(TEXT("HealthComponent"));
	ManaComponent = CreateDefaultSubobject<UResourceComponent>(TEXT("ManaComponent"));
}

void ASetCharacter::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Staff->AttachToComponent(GetMesh(), FAttachmentTransformRules::KeepRelativeTransform, StaffAttachmentBone);
}

void ASetCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UpdateLockOn(DeltaTime);
	UpdateLockOnLocomotion(DeltaTime);
}

void ASetCharacter::UnPossessed()
{
	GetWorldTimerManager().ClearTimer(TestAttackTimerHandle);
	StaffCombat->StopGuard();
	StaffCombat->CancelAttack();
	StopMoving();
	ClearLockOn();
	DodgeSprintReleased();
	EndDodge();
	Super::UnPossessed();
}

bool ASetCharacter::CanStartStaffAttack() const
{
	return !bIsDead && Controller && !bIsDodging && !StaffCombat->IsGuarding() && GetCharacterMovement()->IsMovingOnGround();
}

float ASetCharacter::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (bIsDead || !CanBeDamaged() || DamageAmount <= 0.f)
	{
		return 0.f;
	}
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& PointDamage = static_cast<const FPointDamageEvent&>(DamageEvent);
		AActor* Attacker = EventInstigator && EventInstigator->GetPawn() ? EventInstigator->GetPawn() : DamageCauser;
		if (StaffCombat->ResolveIncomingAttack(PointDamage.ShotDirection, Attacker) != EStaffDefenseResult::Unblocked)
		{
			return 0.f;
		}
	}
	return Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
}

void ASetCharacter::Die()
{
	if (bIsDead)
	{
		return;
	}
	if (!DeathAnimation)
	{
		UE_LOG(LogTemp, Warning, TEXT("Assign Death Animation in %s's Blueprint Class Defaults."), *GetName());
		return;
	}

	bIsDead = true;
	GetWorldTimerManager().ClearTimer(TestAttackTimerHandle);
	StaffCombat->StopGuard();
	StaffCombat->CancelAttack();
	DodgeSprintReleased();
	EndDodge();
	StopJumping();
	StopMoving();
	ConsumeMovementInputVector();
	ClearLockOn();
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	GetMesh()->PlayAnimation(DeathAnimation, false);
}

void ASetCharacter::PrepareForStaffAttack()
{
	DodgeSprintReleased();
	StopJumping();
}

void ASetCharacter::BeginGuardMovement()
{
	if (bGuardMovementActive)
	{
		return;
	}
	GetWorldTimerManager().ClearTimer(SprintHoldTimerHandle);
	StopSprinting();
	StopJumping();
	WalkSpeedBeforeGuard = GetCharacterMovement()->MaxWalkSpeed;
	bGuardMovementActive = true;
	RefreshGuardMovementSpeed();
}

void ASetCharacter::EndGuardMovement()
{
	if (!bGuardMovementActive)
	{
		return;
	}
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeedBeforeGuard;
	bGuardMovementActive = false;
	if (bDodgeSprintHeld)
	{
		StartSprinting();
	}
}

void ASetCharacter::RefreshGuardMovementSpeed()
{
	if (!bGuardMovementActive)
	{
		return;
	}
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->MaxWalkSpeed = WalkSpeedBeforeGuard *
		(bDodgeSprintHeld ? 1.f : FMath::Clamp(GuardWalkSpeedMultiplier, 0.f, 1.f));
	Movement->Velocity = Movement->Velocity.GetClampedToMaxSize2D(Movement->MaxWalkSpeed);
}

void ASetCharacter::RefreshMovementFacing()
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	const bool bCanTurnFreely = !bIsDead && !bIsDodging && !bIsLockedOn && !StaffCombat->IsAttacking();
	Movement->bOrientRotationToMovement = bCanTurnFreely;
	Movement->bUseControllerDesiredRotation = false;
}

void ASetCharacter::UpdateLockOnLocomotion(float DeltaTime)
{
	const UCharacterMovementComponent* Movement = GetCharacterMovement();
	bUseLockOnLocomotion = bIsLockedOn && LockOnTarget.IsValid() && !bIsDead && !bIsDodging &&
		!StaffCombat->IsAttacking() && Movement->IsMovingOnGround();
	if (!bUseLockOnLocomotion)
	{
		LockOnLowerBodyRotation = FRotator::ZeroRotator;
		LockOnLocomotionPlayRate = 1.f;
		return;
	}

	FVector MoveDirection = GetVelocity().GetSafeNormal2D();
	if (MoveDirection.IsNearlyZero())
	{
		MoveDirection = DesiredMovementDirection.GetSafeNormal2D();
	}
	float DesiredYaw = 0.f;
	LockOnLocomotionPlayRate = 1.f;
	if (!MoveDirection.IsNearlyZero())
	{
		DesiredYaw = FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, MoveDirection.Rotation().Yaw);
		if (FMath::Abs(DesiredYaw) > 90.f)
		{
			DesiredYaw = FRotator::NormalizeAxis(DesiredYaw + (DesiredYaw > 0.f ? -180.f : 180.f));
			LockOnLocomotionPlayRate = -1.f;
		}
	}
	LockOnLowerBodyRotation = FRotator(0.f, FRotator::NormalizeAxis(FMath::FixedTurn(
		LockOnLowerBodyRotation.Yaw, DesiredYaw, Movement->GetDeltaRotation(DeltaTime).Yaw)), 0.f);
}

void ASetCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!EnhancedInput)
	{
		UE_LOG(LogTemp, Error, TEXT("%s requires an Enhanced Input component."), *GetName());
		return;
	}

	if (!DefaultMappingContext || !MoveAction || !LookAction || !JumpAction)
	{
		UE_LOG(LogTemp, Error, TEXT("Assign the mapping context and Move, Look, and Jump actions in %s's Blueprint Class Defaults."), *GetName());
		return;
	}

	if (APlayerController* PlayerController = Cast<APlayerController>(GetController()))
	{
		if (ULocalPlayer* LocalPlayer = PlayerController->GetLocalPlayer())
		{
			if (UEnhancedInputLocalPlayerSubsystem* InputSubsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
			{
				InputSubsystem->AddMappingContext(DefaultMappingContext, 0);
			}
		}
	}

	EnhancedInput->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ASetCharacter::Move);
	EnhancedInput->BindAction(MoveAction, ETriggerEvent::Completed, this, &ASetCharacter::StopMoving);
	EnhancedInput->BindAction(MoveAction, ETriggerEvent::Canceled, this, &ASetCharacter::StopMoving);
	EnhancedInput->BindAction(LookAction, ETriggerEvent::Triggered, this, &ASetCharacter::Look);
	EnhancedInput->BindAction(JumpAction, ETriggerEvent::Started, this, &ASetCharacter::TryJump);
	EnhancedInput->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);
	EnhancedInput->BindAction(JumpAction, ETriggerEvent::Canceled, this, &ACharacter::StopJumping);

	if (SprintAction)
	{
		EnhancedInput->BindAction(SprintAction, ETriggerEvent::Started, this, &ASetCharacter::DodgeSprintPressed);
		EnhancedInput->BindAction(SprintAction, ETriggerEvent::Completed, this, &ASetCharacter::DodgeSprintReleased);
		EnhancedInput->BindAction(SprintAction, ETriggerEvent::Canceled, this, &ASetCharacter::DodgeSprintReleased);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("Assign Dodge / Sprint Action in %s's Blueprint Class Defaults to enable dodging and sprinting."), *GetName());
	}

	if (LockOnAction)
	{
		EnhancedInput->BindAction(LockOnAction, ETriggerEvent::Started, this, &ASetCharacter::ToggleLockOn);
	}
	StaffCombat->BindInput(EnhancedInput);

#ifdef DEV_ONLY_KEY_BINDINGS_AVAILABLE
	if (bEnableDeathTest)
	{
		EnhancedInput->BindDebugKey(FInputChord(EKeys::K), IE_Pressed, this, &ASetCharacter::TestDeath, false);
	}
	if (bEnableParryTest)
	{
		EnhancedInput->BindDebugKey(FInputChord(EKeys::J), IE_Pressed, this, &ASetCharacter::TestIncomingAttack, false);
	}
#endif
}

void ASetCharacter::TestDeath(FKey Key, FInputActionValue Value)
{
	Die();
}

void ASetCharacter::TestIncomingAttack(FKey Key, FInputActionValue Value)
{
	if (bIsDead)
	{
		return;
	}
	TestAttackOrigin = GetActorLocation() + GetActorForwardVector() * 150.f;
	GetWorldTimerManager().SetTimer(TestAttackTimerHandle, this, &ASetCharacter::DeliverTestAttack, 0.75f, false);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(7145, 0.75f, FColor::White, TEXT("Test attack in 0.75 seconds"));
	}
}

void ASetCharacter::DeliverTestAttack()
{
	if (bIsDead)
	{
		return;
	}
	FHitResult Hit;
	Hit.Location = GetActorLocation();
	Hit.ImpactPoint = Hit.Location;
	UGameplayStatics::ApplyPointDamage(this, 10.f, (GetActorLocation() - TestAttackOrigin).GetSafeNormal(),
		Hit, nullptr, nullptr, UDamageType::StaticClass());
}

void ASetCharacter::DodgeSprintPressed()
{
	if (bIsDead || bDodgeSprintHeld)
	{
		return;
	}

	bDodgeSprintHeld = true;
	if (StaffCombat->IsGuarding())
	{
		RefreshGuardMovementSpeed();
		return;
	}
	StartDodge();
	GetWorldTimerManager().SetTimer(SprintHoldTimerHandle, this, &ASetCharacter::StartSprinting,
		FMath::Max(0.01f, SprintHoldThreshold), false);
}

void ASetCharacter::DodgeSprintReleased()
{
	bDodgeSprintHeld = false;
	GetWorldTimerManager().ClearTimer(SprintHoldTimerHandle);
	StopSprinting();
	RefreshGuardMovementSpeed();
}

void ASetCharacter::StartSprinting()
{
	if (bIsDead || !bDodgeSprintHeld || bIsSprinting || bIsDodging || StaffCombat->IsAttacking() || StaffCombat->IsGuarding())
	{
		return;
	}

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	WalkSpeedBeforeSprint = Movement->MaxWalkSpeed;
	Movement->MaxWalkSpeed = WalkSpeedBeforeSprint * FMath::Max(1.f, SprintSpeedMultiplier);
	bIsSprinting = true;
}

void ASetCharacter::StopSprinting()
{
	if (!bIsSprinting)
	{
		return;
	}

	GetCharacterMovement()->MaxWalkSpeed = WalkSpeedBeforeSprint;
	bIsSprinting = false;
}

void ASetCharacter::TryJump()
{
	if (!bIsDead && !bIsDodging && !StaffCombat->IsAttacking())
	{
		StaffCombat->StopGuard();
		StaffCombat->CancelAttack();
		Jump();
	}
}

void ASetCharacter::StartDodge()
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	UWorld* World = GetWorld();
	if (bIsDead || !World || !Controller || bIsDodging || !Movement->IsMovingOnGround() ||
		World->GetTimeSeconds() < NextDodgeAllowedTime || DodgeDistance <= 0.f || DodgeDuration <= 0.f)
	{
		return;
	}

	StaffCombat->StopGuard();
	StaffCombat->CancelAttack();
	FVector DodgeDirection = DesiredMovementDirection.GetSafeNormal2D();
	if (DodgeDirection.IsNearlyZero())
	{
		DodgeDirection = GetPendingMovementInputVector().GetSafeNormal2D();
	}
	if (DodgeDirection.IsNearlyZero())
	{
		DodgeDirection = -GetActorForwardVector().GetSafeNormal2D();
	}

	TSharedPtr<FRootMotionSource_ConstantForce> DodgeMotion = MakeShared<FRootMotionSource_ConstantForce>();
	DodgeMotion->InstanceName = TEXT("PlayerDodge");
	DodgeMotion->Priority = 100;
	DodgeMotion->AccumulateMode = ERootMotionAccumulateMode::Override;
	DodgeMotion->bInLocalSpace = false;
	DodgeMotion->Duration = DodgeDuration;
	DodgeMotion->Force = DodgeDirection * (DodgeDistance / DodgeDuration);
	DodgeMotion->Settings.SetFlag(ERootMotionSourceSettingsFlags::IgnoreZAccumulate);
	DodgeMotion->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::MaintainLastRootMotionVelocity;
	DodgeRootMotionSourceID = Movement->ApplyRootMotionSource(DodgeMotion);
	if (DodgeRootMotionSourceID == 0)
	{
		UE_LOG(LogTemp, Error, TEXT("Could not start dodge movement for %s."), *GetName());
		return;
	}

	StopJumping();
	bIsDodging = true;
	RefreshMovementFacing();
	NextDodgeAllowedTime = World->GetTimeSeconds() + DodgeDuration + FMath::Max(0.f, DodgeRecoveryTime);
	World->GetTimerManager().SetTimer(DodgeTimerHandle, this, &ASetCharacter::EndDodge, DodgeDuration, false);
}

void ASetCharacter::EndDodge()
{
	if (!bIsDodging)
	{
		return;
	}

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	bIsDodging = false;
	RefreshMovementFacing();
	GetWorldTimerManager().ClearTimer(DodgeTimerHandle);

	const bool bHoldThresholdElapsed = !GetWorldTimerManager().IsTimerActive(SprintHoldTimerHandle) ||
		GetWorldTimerManager().GetTimerRemaining(SprintHoldTimerHandle) <= UE_KINDA_SMALL_NUMBER;
	if (bDodgeSprintHeld && bHoldThresholdElapsed)
	{
		StartSprinting();
	}

	const bool bHasMovementInput = GetPendingMovementInputVector().SizeSquared2D() > UE_KINDA_SMALL_NUMBER ||
		GetLastMovementInputVector().SizeSquared2D() > UE_KINDA_SMALL_NUMBER;
	const float ExitSpeed = bDodgeSprintHeld && bHasMovementInput ? Movement->MaxWalkSpeed : 0.f;
	if (TSharedPtr<FRootMotionSource> DodgeMotion = Movement->GetRootMotionSourceByID(DodgeRootMotionSourceID))
	{
		DodgeMotion->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::ClampVelocity;
		DodgeMotion->FinishVelocityParams.ClampVelocity = ExitSpeed;
	}
	Movement->RemoveRootMotionSourceByID(DodgeRootMotionSourceID);
	DodgeRootMotionSourceID = 0;

	Movement->Velocity = Movement->Velocity.GetClampedToMaxSize2D(ExitSpeed);
	Movement->Velocity.Z = FMath::Min<FVector::FReal>(Movement->Velocity.Z, ExitSpeed);
}

void ASetCharacter::Move(const FInputActionValue& Value)
{
	if (bIsDead || !Controller)
	{
		return;
	}

	FVector2D MovementInput = Value.Get<FVector2D>();
	if (MovementInput.SizeSquared() > 1.f)
	{
		MovementInput.Normalize();
	}

	FRotator YawRotation(0.f, Controller->GetControlRotation().Yaw, 0.f);
	if (const AActor* Target = LockOnTarget.Get())
	{
		const FVector ToTarget = GetLockOnTargetPoint(Target) - GetActorLocation();
		if (ToTarget.SizeSquared2D() > UE_KINDA_SMALL_NUMBER)
		{
			YawRotation.Yaw = ToTarget.Rotation().Yaw;
		}
	}
	const FRotationMatrix MovementRotation(YawRotation);
	DesiredMovementDirection = MovementRotation.GetUnitAxis(EAxis::X) * MovementInput.Y +
		MovementRotation.GetUnitAxis(EAxis::Y) * MovementInput.X;
	StaffCombat->SetMovementIntent(!DesiredMovementDirection.IsNearlyZero());
	if (!StaffCombat->IsAttacking())
	{
		AddMovementInput(DesiredMovementDirection, 1.f);
	}
}

void ASetCharacter::StopMoving()
{
	DesiredMovementDirection = FVector::ZeroVector;
	StaffCombat->SetMovementIntent(false);
}

void ASetCharacter::Look(const FInputActionValue& Value)
{
	if (!Controller || bIsLockedOn)
	{
		return;
	}

	const FVector2D LookInput = Value.Get<FVector2D>();
	AddControllerYawInput(LookInput.X);
	AddControllerPitchInput(LookInput.Y);
}

bool ASetCharacter::IsValidLockOnTarget(const AActor* Target) const
{
	return IsValid(Target) && Target != this && !Target->IsActorBeingDestroyed() &&
		!Target->IsHidden() && Target->ActorHasTag(LockOnTargetTag);
}

FVector ASetCharacter::GetLockOnTargetPoint(const AActor* Target) const
{
	FVector BoundsOrigin;
	FVector BoundsExtent;
	Target->GetActorBounds(true, BoundsOrigin, BoundsExtent);
	return BoundsExtent.IsNearlyZero() ? Target->GetActorLocation() : BoundsOrigin;
}

bool ASetCharacter::HasLockOnLineOfSight(const AActor* Target) const
{
	FCollisionQueryParams TraceParams(SCENE_QUERY_STAT(LockOnVisibility), false, this);
	FHitResult Hit;
	const bool bBlocked = GetWorld()->LineTraceSingleByChannel(Hit, FollowCamera->GetComponentLocation(),
		GetLockOnTargetPoint(Target), ECC_Visibility, TraceParams);
	return !bBlocked || Hit.GetActor() == Target;
}

AActor* ASetCharacter::FindLockOnTarget(int32 SwitchDirection) const
{
	APlayerController* PlayerController = Cast<APlayerController>(GetController());
	if (!PlayerController)
	{
		return nullptr;
	}

	int32 ViewportWidth = 0;
	int32 ViewportHeight = 0;
	PlayerController->GetViewportSize(ViewportWidth, ViewportHeight);
	if (ViewportWidth <= 0 || ViewportHeight <= 0)
	{
		return nullptr;
	}

	const AActor* CurrentTarget = LockOnTarget.Get();
	FVector2D CurrentTargetScreenPosition;
	if (SwitchDirection != 0 && (!IsValidLockOnTarget(CurrentTarget) ||
		!PlayerController->ProjectWorldLocationToScreen(GetLockOnTargetPoint(CurrentTarget), CurrentTargetScreenPosition, true)))
	{
		return nullptr;
	}

	TArray<AActor*> Candidates;
	UGameplayStatics::GetAllActorsWithTag(this, LockOnTargetTag, Candidates);
	AActor* BestTarget = nullptr;
	double BestScore = TNumericLimits<double>::Max();
	const FVector2D ScreenCenter(ViewportWidth * 0.5, ViewportHeight * 0.5);
	for (AActor* Candidate : Candidates)
	{
		if (!IsValidLockOnTarget(Candidate) || (SwitchDirection != 0 && Candidate == CurrentTarget) ||
			FVector::DistSquared(GetActorLocation(), Candidate->GetActorLocation()) > FMath::Square(LockOnRange))
		{
			continue;
		}

		FVector2D ScreenPosition;
		if (!PlayerController->ProjectWorldLocationToScreen(GetLockOnTargetPoint(Candidate), ScreenPosition, true) ||
			ScreenPosition.X < 0 || ScreenPosition.X > ViewportWidth ||
			ScreenPosition.Y < 0 || ScreenPosition.Y > ViewportHeight || !HasLockOnLineOfSight(Candidate))
		{
			continue;
		}

		double Score;
		if (SwitchDirection != 0)
		{
			const FVector2D OffsetFromTarget = ScreenPosition - CurrentTargetScreenPosition;
			if (OffsetFromTarget.X * SwitchDirection <= 1.0)
			{
				continue;
			}
			Score = OffsetFromTarget.SizeSquared();
		}
		else
		{
			const FVector2D ScreenOffset((ScreenPosition.X - ScreenCenter.X) / ScreenCenter.X,
				(ScreenPosition.Y - ScreenCenter.Y) / ScreenCenter.Y);
			const double DistanceScore = FVector::DistSquared(GetActorLocation(), Candidate->GetActorLocation()) /
				FMath::Square(FMath::Max(1.f, LockOnRange));
			Score = ScreenOffset.SizeSquared() + 0.05 * DistanceScore;
		}
		if (Score < BestScore)
		{
			BestScore = Score;
			BestTarget = Candidate;
		}
	}
	return BestTarget;
}

void ASetCharacter::ToggleLockOn()
{
	if (bIsDead)
	{
		return;
	}
	if (bIsLockedOn)
	{
		ClearLockOn();
		return;
	}

	AActor* BestTarget = FindLockOnTarget();
	if (!BestTarget)
	{
		UE_LOG(LogTemp, Display, TEXT("No visible target tagged %s within lock-on range."), *LockOnTargetTag.ToString());
		return;
	}

	LockOnTarget = BestTarget;
	bIsLockedOn = true;
	RefreshMovementFacing();
	LockOnObstructedTime = 0.f;
	TargetSwitchMouseTravel = 0.f;
	LastTargetSwitchMouseDirection = 0.f;
	bTargetSwitchGestureConsumed = false;
	LastTargetSwitchMouseTime = GetWorld()->GetTimeSeconds();
	NextTargetSwitchTime = LastTargetSwitchMouseTime + FMath::Max(0.f, TargetSwitchCooldown);
}

void ASetCharacter::ClearLockOn()
{
	if (!bIsLockedOn)
	{
		return;
	}

	LockOnTarget.Reset();
	bIsLockedOn = false;
	RefreshMovementFacing();
	LockOnObstructedTime = 0.f;
	TargetSwitchMouseTravel = 0.f;
	LastTargetSwitchMouseDirection = 0.f;
	bTargetSwitchGestureConsumed = false;
}

void ASetCharacter::UpdateTargetSwitchInput()
{
	APlayerController* PlayerController = Cast<APlayerController>(GetController());
	if (!PlayerController)
	{
		return;
	}

	float MouseX = 0.f;
	float MouseY = 0.f;
	PlayerController->GetInputMouseDelta(MouseX, MouseY);
	if (FMath::Abs(MouseX) <= UE_KINDA_SMALL_NUMBER)
	{
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	const float Direction = FMath::Sign(MouseX);
	if (Now - LastTargetSwitchMouseTime >= FMath::Max(0.01f, TargetSwitchGestureResetTime) ||
		Direction != LastTargetSwitchMouseDirection)
	{
		TargetSwitchMouseTravel = 0.f;
		bTargetSwitchGestureConsumed = false;
	}
	LastTargetSwitchMouseTime = Now;
	LastTargetSwitchMouseDirection = Direction;
	if (Now < NextTargetSwitchTime || bTargetSwitchGestureConsumed)
	{
		return;
	}

	TargetSwitchMouseTravel += MouseX;
	if (FMath::Abs(TargetSwitchMouseTravel) < FMath::Max(1.f, TargetSwitchMouseThreshold))
	{
		return;
	}

	if (AActor* NextTarget = FindLockOnTarget(Direction < 0.f ? -1 : 1))
	{
		LockOnTarget = NextTarget;
		LockOnObstructedTime = 0.f;
	}
	TargetSwitchMouseTravel = 0.f;
	bTargetSwitchGestureConsumed = true;
	NextTargetSwitchTime = Now + FMath::Max(0.f, TargetSwitchCooldown);
}

void ASetCharacter::UpdateLockOn(float DeltaTime)
{
	if (!bIsLockedOn)
	{
		return;
	}

	AActor* Target = LockOnTarget.Get();
	const float BreakDistance = FMath::Max(LockOnRange, LockOnBreakDistance);
	if (!Controller || !IsValidLockOnTarget(Target) ||
		FVector::DistSquared(GetActorLocation(), Target->GetActorLocation()) > FMath::Square(BreakDistance))
	{
		ClearLockOn();
		return;
	}

	UpdateTargetSwitchInput();
	Target = LockOnTarget.Get();
	LockOnObstructedTime = HasLockOnLineOfSight(Target) ? 0.f : LockOnObstructedTime + DeltaTime;
	if (LockOnObstructedTime > 0.f && LockOnObstructedTime >= LockOnObstructionGraceTime)
	{
		ClearLockOn();
		return;
	}

	const FVector TargetPoint = GetLockOnTargetPoint(Target);
	const FVector ToTarget = TargetPoint - GetActorLocation();
	if (!bIsDodging && ToTarget.SizeSquared2D() > UE_KINDA_SMALL_NUMBER)
	{
		const FRotator FacingRotation(0.f, ToTarget.Rotation().Yaw, 0.f);
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), FacingRotation, DeltaTime, LockOnTurnInterpSpeed));
	}

	const FVector PlayerFocus = GetActorLocation() + CameraBoom->TargetOffset;
	const FVector CombatFocus = (PlayerFocus + TargetPoint) * 0.5;
	FRotator DesiredView = (CombatFocus - FollowCamera->GetComponentLocation()).Rotation();
	DesiredView.Pitch = FMath::ClampAngle(DesiredView.Pitch, -45.f, 20.f);
	DesiredView.Roll = 0.f;
	Controller->SetControlRotation(FMath::RInterpTo(Controller->GetControlRotation(), DesiredView,
		DeltaTime, LockOnCameraInterpSpeed));

	if (bDrawLockOnMarker)
	{
		FVector BoundsOrigin;
		FVector BoundsExtent;
		Target->GetActorBounds(true, BoundsOrigin, BoundsExtent);
		const FVector MarkerLocation = TargetPoint + FVector(0.f, 0.f, BoundsExtent.Z + 20.f);
		DrawDebugSphere(GetWorld(), MarkerLocation, 12.f, 12, FColor::Yellow, false, 0.f, 0, 1.5f);
	}
}

