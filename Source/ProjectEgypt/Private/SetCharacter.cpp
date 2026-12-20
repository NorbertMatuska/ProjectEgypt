#include "SetCharacter.h"
#include "StaffCombatComponent.h"
#include "JumpAnimationComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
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
#include "InputAction.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "ResourceComponent.h"
#include "HealthComponent.h"
#include "PoisonDamageType.h"
#include "AI/PlayerNoiseComponent.h"
#include "PlayerAbilityComponent.h"
#include "PlayerManaComponent.h"
#include "GlyphDrawActor.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Materials/MaterialInterface.h"
#include "PlayerPersistentState.h"
#include "ProjectEgyptGameInstance.h"
#include "LevelPortal.h"
#include "EngineUtils.h"

ASetCharacter::ASetCharacter()
{
	static ConstructorHelpers::FObjectFinder<UInputAction> AbsorbInput(TEXT("/Game/Player/Abilities/IA_Absorb"));
	AbsorbAction = AbsorbInput.Object;
	static ConstructorHelpers::FObjectFinder<UInputAction> CycleInput(TEXT("/Game/Player/Abilities/IA_CycleAbilities"));
	CycleAbilityAction = CycleInput.Object;
	static ConstructorHelpers::FClassFinder<AGlyphDrawActor> DeathRune(TEXT("/Game/efekty/NS_Glyphs/BP_DeathGlyph"));
	if (DeathRune.Succeeded()) DeathGlyphClass = DeathRune.Class;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> DeathBlack(TEXT("/Game/efekty/NS_Glyphs/M_DeathBackdrop"));
	if (DeathBlack.Succeeded()) DeathBackdropMaterial = DeathBlack.Object;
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
	static ConstructorHelpers::FObjectFinder<UStaticMesh> StaffShape(TEXT("/Game/weapons/staff.staff"));
	if (StaffShape.Succeeded())
	{
		Staff->SetStaticMesh(StaffShape.Object);
		const UStaticMeshSocket* Grip = StaffShape.Object->FindSocket(TEXT("StaffGrip"));
		const UStaticMeshSocket* Base = StaffShape.Object->FindSocket(TEXT("StaffBase"));
		const UStaticMeshSocket* Tip = StaffShape.Object->FindSocket(TEXT("StaffTip"));
		if (Grip && Base && Tip)
		{
			// align the diagonal art mesh with the existing hold
			const float Scale = 200.f / FMath::Max(1.f, (Tip->RelativeLocation - Base->RelativeLocation).Size());
			const FQuat Rotation = Staff->GetRelativeRotation().Quaternion() * Grip->RelativeRotation.Quaternion().Inverse();
			Staff->SetRelativeLocation(Staff->GetRelativeLocation() - Rotation.RotateVector(Grip->RelativeLocation * Scale));
			Staff->SetRelativeRotation(Rotation);
			Staff->SetRelativeScale3D(FVector(Scale));
		}
	}
	StaffCombat = CreateDefaultSubobject<UStaffCombatComponent>(TEXT("StaffCombat"));
	JumpAnimations = CreateDefaultSubobject<UJumpAnimationComponent>(TEXT("JumpAnimations"));

	HealthComponent = CreateDefaultSubobject<UHealthComponent>(TEXT("HealthComponent"));
	ManaComponent = CreateDefaultSubobject<UPlayerManaComponent>(TEXT("ManaComponent"));
	NoiseComponent = CreateDefaultSubobject<UPlayerNoiseComponent>(TEXT("NoiseComponent"));
	PlayerAbilityComponent = CreateDefaultSubobject<UPlayerAbilityComponent>(TEXT("PlayerAbilityComponent"));
}

void ASetCharacter::BeginPlay()
{
	// let the character lead while the camera catches up
	CameraBoom->bEnableCameraLag = true;
	CameraBoom->CameraLagSpeed = FMath::Max(0.1f, CameraFollowSpeed);
	CameraBoom->CameraLagMaxDistance = FMath::Max(1.f, CameraFollowMaxLagDistance);
	CameraBoom->bUseCameraLagSubstepping = true;
	CameraBoom->CameraLagMaxTimeStep = 1.f / 120.f;
	// lock-on already smooths rotation, so avoid a second rotation delay
	CameraBoom->bEnableCameraRotationLag = false;
	HealthComponent->OnResourceDepleted.AddUniqueDynamic(this, &ASetCharacter::Die);
	StaffCombat->OnStaffHit.AddUniqueDynamic(this, &ASetCharacter::HandleStaffHit);
	Super::BeginPlay();

	UProjectEgyptGameInstance* GameInstance = GetGameInstance<UProjectEgyptGameInstance>();
	if (GameInstance) 
	{
		FPlayerPersistentState State;
		if (GameInstance->ConsumePlayerState(State)) 
		{
			ApplyPersistentState(State);
			if (State.bArriveAtPortal)
			{
				const FString CameFrom = State.Level.ToString();
				for (TActorIterator<ALevelPortal> It(GetWorld()); It; ++It)
				{
					if (UWorld::RemovePIEPrefix(It->TargetLevel.ToString()) != CameFrom) continue;

					const FRotator Facing(0.f, It->ArrivalPoint->GetComponentRotation().Yaw, 0.f);
					TeleportTo(It->ArrivalPoint->GetComponentLocation(), Facing);
					if (Controller) Controller->SetControlRotation(Facing);
					break;
				}
			}
		}
		GameInstance->SavePlayer(this);
	}

	// every level starts from black now
	if (APlayerCameraManager* CameraManager = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		CameraManager->StartCameraFade(1.f, 0.f, FMath::Max(0.01f, LevelFadeInTime), FLinearColor::Black, true, false);
	}
}

void ASetCharacter::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Staff->AttachToComponent(GetMesh(), FAttachmentTransformRules::KeepRelativeTransform, StaffAttachmentBone);
}

void ASetCharacter::EndPlay(const EEndPlayReason::Type Reason)
{
	StopDodgeAnimation();
	StopDeathPresentation();
	StopPoisonFlash();
	ResetExecuteCamera();
	Super::EndPlay(Reason);
}

void ASetCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UpdateLockOn(DeltaTime);
	UpdateLockOnCameraFraming(DeltaTime);
	UpdateLockOnLocomotion(DeltaTime);
	UpdateCombatMusic(DeltaTime);
	// keep the execute camera smooth during its time slowdown
	UpdateExecuteCamera(GetWorld()->GetTime().GetDeltaRealTimeSeconds());
}

void ASetCharacter::UnPossessed()
{
	StopDodgeAnimation();
	StopDeathPresentation();
	StopPoisonFlash();
	ResetExecuteCamera();
	DodgeInvulnerableUntil = 0.0;
	EndHitReaction();
	GetWorldTimerManager().ClearTimer(TestAttackTimerHandle);
	StaffCombat->StopGuard();
	StaffCombat->CancelAttack();
	PlayerAbilityComponent->CancelCurrentAbility();
	StopMoving();
	ClearLockOn();
	DodgeSprintReleased();
	EndDodge();
	Super::UnPossessed();
}

void ASetCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);
	if (!bExecuteCameraActive || ExecuteCameraWeight <= UE_KINDA_SMALL_NUMBER) return;
	const FVector ToFocus = ExecuteCameraFocusPoint - OutResult.Location;
	if (ToFocus.IsNearlyZero()) return;
	// centre the execute zoom on its target
	OutResult.Rotation = FQuat::Slerp(OutResult.Rotation.Quaternion(), ToFocus.Rotation().Quaternion(), ExecuteCameraWeight).Rotator();
}

FText ASetCharacter::GetAbilityKeyText(EPlayerAbilityType Type) const
{
	const UInputAction* Action = UPlayerAbilityComponent::IsOffensiveAbility(Type) ? FireballAction :
		Type == EPlayerAbilityType::Absorb ? AbsorbAction : Type == EPlayerAbilityType::Execute ? ExecuteAction : HealAction;
	const APlayerController* PC = Cast<APlayerController>(GetController());
	const ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
	const UEnhancedInputLocalPlayerSubsystem* Input = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (Action && Input)
	{
		for (const FKey& Key : Input->QueryKeysMappedToAction(Action))
		{
			if (!Key.IsGamepadKey()) return Key.GetDisplayName();
		}
	}
	return FText::FromString(TEXT("—"));
}

bool ASetCharacter::CanStartStaffAttack() const
{
	return !bIsDead && !bIsHitReacting && Controller && !bIsDodging && !StaffCombat->IsGuarding() && GetCharacterMovement()->IsMovingOnGround() && !PlayerAbilityComponent->IsCasting();
}

float ASetCharacter::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	// keep dodge protection consistent for bites, projectiles and area damage
	const bool bDodgeProtected = bIsDodging || (GetWorld() && GetWorld()->GetTimeSeconds() < DodgeInvulnerableUntil);
	if (bIsDead || bDodgeProtected || !CanBeDamaged() || !FMath::IsFinite(DamageAmount) || DamageAmount <= 0.f || PlayerAbilityComponent->IsInvulnerable())
	{
		return 0.f;
	}

	//reset combat
	RefreshCombat();

	// resolve guard and parry before applying damage
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& PointDamage = static_cast<const FPointDamageEvent&>(DamageEvent);
		AActor* Attacker = EventInstigator && EventInstigator->GetPawn() ? EventInstigator->GetPawn() : DamageCauser;
		if (StaffCombat->ResolveIncomingAttack(PointDamage.ShotDirection, Attacker) != EStaffDefenseResult::Unblocked)
		{
			return 0.f;
		}
	}
	const float HealthBeforeHit = HealthComponent->GetResourceValue();
	const float AppliedDamage = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (HealthComponent->GetResourceValue() < HealthBeforeHit)
	{
		if (PlayerAbilityComponent->IsAbsorbing()) PlayerAbilityComponent->InterruptCurrentAbility();
		if (DamageEvent.DamageTypeClass && DamageEvent.DamageTypeClass->IsChildOf(UPoisonDamageType::StaticClass()))
		{
			// poison gives feedback without locking movement in a hit reaction
			StartPoisonFlash();
			return AppliedDamage;
		}
		FVector AttackDirection = -GetActorForwardVector();
		if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
		{
			AttackDirection = static_cast<const FPointDamageEvent&>(DamageEvent).ShotDirection;
		}
		else if (IsValid(DamageCauser))
		{
			AttackDirection = GetActorLocation() - DamageCauser->GetActorLocation();
		}
		StaffCombat->PlayIncomingHitSparks(AttackDirection);
		if (!bIsDead)
		{
			StartHitReaction();
		}
	}
	return AppliedDamage;
}

void ASetCharacter::BeginExecuteCamera()
{
	if (!FollowCamera) return;
	if (!bExecuteCameraActive) ExecuteCameraBaseFOV = FollowCamera->FieldOfView;
	bExecuteCameraActive = true;
	ExecuteCameraTarget = GetLockOnTarget();
	ExecuteCameraFocusPoint = ExecuteCameraTarget.IsValid() ? GetLockOnTargetPoint(ExecuteCameraTarget.Get()) : GetActorLocation();
	bExecuteCameraReturning = false;
	ExecuteCameraStartWeight = ExecuteCameraWeight;
	ExecuteCameraElapsed = 0.f;
}

void ASetCharacter::EndExecuteCamera()
{
	if (!bExecuteCameraActive || bExecuteCameraReturning) return;
	bExecuteCameraReturning = true;
	ExecuteCameraStartWeight = ExecuteCameraWeight;
	ExecuteCameraElapsed = 0.f;
	if (ExecuteCameraWeight <= UE_KINDA_SMALL_NUMBER) ResetExecuteCamera();
}

void ASetCharacter::UpdateExecuteCamera(float DeltaSeconds)
{
	if (!bExecuteCameraActive || !FollowCamera) return;
	if (ExecuteCameraTarget.IsValid())
	{
		ExecuteCameraFocusPoint = FMath::VInterpTo(ExecuteCameraFocusPoint, GetLockOnTargetPoint(ExecuteCameraTarget.Get()), DeltaSeconds, 10.f);
	}
	ExecuteCameraElapsed += FMath::Max(0.f, DeltaSeconds);
	const float Duration = bExecuteCameraReturning ? ExecuteCameraBlendOutTime : ExecuteCameraBlendInTime;
	const float Alpha = FMath::Clamp(ExecuteCameraElapsed / FMath::Max(0.01f, Duration), 0.f, 1.f);
	const float Ease = Alpha * Alpha * (3.f - 2.f * Alpha);
	ExecuteCameraWeight = FMath::Lerp(ExecuteCameraStartWeight, bExecuteCameraReturning ? 0.f : 1.f, Ease);
	// change fov without moving the spring arm
	FollowCamera->SetFieldOfView(FMath::Max(20.f, ExecuteCameraBaseFOV - FMath::Clamp(ExecuteCameraZoomAmount, 0.f, 60.f) * ExecuteCameraWeight));
	if (bExecuteCameraReturning && Alpha >= 1.f) ResetExecuteCamera();
}

void ASetCharacter::ResetExecuteCamera()
{
	if (bExecuteCameraActive && FollowCamera) FollowCamera->SetFieldOfView(ExecuteCameraBaseFOV);
	bExecuteCameraActive = false;
	ExecuteCameraTarget.Reset();
	bExecuteCameraReturning = false;
	ExecuteCameraWeight = 0.f;
	ExecuteCameraElapsed = 0.f;
}

void ASetCharacter::StartPoisonFlash()
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	APlayerCameraManager* Camera = PC ? PC->PlayerCameraManager : nullptr;
	if (!Camera) return;
	if (PoisonFlashCamera.IsValid() && PoisonFlashCamera.Get() != Camera) StopPoisonFlash();
	// leave fades from scene transitions alone
	if (Camera->bEnableFading && !Camera->FadeColor.Equals(PoisonFlashColor)) return;
	const float From = bPoisonFlashActive ? FMath::Clamp(Camera->FadeAmount, 0.f, 0.35f) : 0.f;
	bPoisonFlashActive = true;
	PoisonFlashCamera = Camera;
	Camera->StartCameraFade(From, FMath::Clamp(PoisonFlashStrength, 0.f, 0.35f), FMath::Max(0.01f, PoisonFlashFadeIn), PoisonFlashColor, false, true);
	GetWorldTimerManager().SetTimer(PoisonFlashTimer, this, &ASetCharacter::FadePoisonFlashOut, FMath::Max(0.01f, PoisonFlashFadeIn), false);
}

void ASetCharacter::FadePoisonFlashOut()
{
	APlayerCameraManager* Camera = PoisonFlashCamera.Get();
	if (!Camera || !Camera->FadeColor.Equals(PoisonFlashColor))
	{
		bPoisonFlashActive = false;
		return;
	}
	// reach the peak even if a slow frame skips the short fade in
	Camera->StartCameraFade(FMath::Clamp(PoisonFlashStrength, 0.f, 0.35f), 0.f, FMath::Max(0.01f, PoisonFlashFadeOut), PoisonFlashColor, false, false);
}

void ASetCharacter::StopPoisonFlash()
{
	GetWorldTimerManager().ClearTimer(PoisonFlashTimer);
	APlayerCameraManager* Camera = PoisonFlashCamera.Get();
	if (bPoisonFlashActive && Camera && Camera->FadeColor.Equals(PoisonFlashColor)) Camera->StopCameraFade();
	bPoisonFlashActive = false;
	PoisonFlashCamera.Reset();
}

void ASetCharacter::StartHitReaction()
{
	if (bIsDead || bIsHitReacting)
	{
		return;
	}
	bIsHitReacting = true;
	StopDodgeAnimation();
	StaffCombat->StopGuard();
	StaffCombat->CancelAttack();
	PlayerAbilityComponent->InterruptCurrentAbility();
	DodgeSprintReleased();
	EndDodge();
	StopJumping();
	StopMoving();
	ConsumeMovementInputVector();
	GetCharacterMovement()->StopMovementImmediately();
	RefreshMovementFacing();
	UpdateLockOnLocomotion(0.f);
	UAnimInstance* Anim = GetMesh()->GetAnimInstance();
	if (Anim && DamageAnimation)
	{
		HitReactionMontage = Anim->PlaySlotAnimationAsDynamicMontage(DamageAnimation, StaffCombat->GetAnimationSlot(),
			0.04f, 0.08f, 1.f);
	}
	if (HitReactionMontage)
	{
		GetWorldTimerManager().SetTimer(HitReactionTimerHandle, this, &ASetCharacter::EndHitReaction,
			FMath::Max(0.05f, HitReactionDuration), false);
	}
	else
	{
		EndHitReaction();
	}
}

void ASetCharacter::EndHitReaction()
{
	GetWorldTimerManager().ClearTimer(HitReactionTimerHandle);
	if (UAnimInstance* Anim = GetMesh()->GetAnimInstance(); Anim && HitReactionMontage)
	{
		Anim->Montage_Stop(bIsDead ? 0.f : 0.08f, HitReactionMontage);
	}
	HitReactionMontage = nullptr;
	bIsHitReacting = false;
	RefreshMovementFacing();
}

void ASetCharacter::Die()
{
	if (bIsDead)
	{
		return;
	}
	bIsDead = true;
	StopDodgeAnimation();
	HealthComponent->PlayDeathSound();
	EndHitReaction();
	SetCanBeDamaged(false);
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
	PlayerAbilityComponent->CancelCurrentAbility();
	if (DeathAnimation)
	{
		GetMesh()->PlayAnimation(DeathAnimation, false);
	}
	StartDeathPresentation();
}

void ASetCharacter::StartDeathPresentation()
{
	APlayerController* Player = Cast<APlayerController>(GetController());
	if (!Player || !Player->IsLocalController() || !DeathGlyphClass || IsValid(DeathGlyph)) return;
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	DeathGlyph = GetWorld()->SpawnActor<AGlyphDrawActor>(DeathGlyphClass, GetActorTransform(), Params);
	if (!IsValid(DeathGlyph)) return;
	DeathGlyph->BeginDeathPresentation(Player, DeathBackdropMaterial, DeathScreenFadeTime);
	StopPoisonFlash();
	// hide the resource hud without removing anyone else's menus
	TArray<UUserWidget*> Widgets;
	if (UClass* HUDClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UMG/WBP_HUD.WBP_HUD_C")))
	{
		UWidgetBlueprintLibrary::GetAllWidgetsOfClass(this, Widgets, HUDClass, true);
		for (UUserWidget* Widget : Widgets)
		{
			if (Widget->GetOwningPlayer() != Player) continue;
			HiddenDeathWidgets.Add(Widget, Widget->GetVisibility());
			Widget->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

void ASetCharacter::StopDeathPresentation()
{
	if (IsValid(DeathGlyph)) DeathGlyph->Destroy();
	DeathGlyph = nullptr;
	for (const auto& Entry : HiddenDeathWidgets)
	{
		if (UUserWidget* Widget = Entry.Key.Get()) Widget->SetVisibility(Entry.Value);
	}
	HiddenDeathWidgets.Empty();
}

void ASetCharacter::RefreshCombat()
{
	TimeUntilCombatMusicEnd = std::max(TimeUntilCombatMusicEnd, CombatMusicTrailoff);
}

void ASetCharacter::PrepareForStaffAttack()
{
	DodgeSprintReleased();
	StopJumping();
}

void ASetCharacter::PrepareForLeapAbility()
{
	StopDodgeAnimation();
	PrepareForStaffAttack();
	EndDodge();
	DodgeInvulnerableUntil = 0.f;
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
	const bool bCanTurnFreely = !bIsDead && !bIsHitReacting && !bIsDodging && !bIsLockedOn && !StaffCombat->IsAttacking();
	Movement->bOrientRotationToMovement = bCanTurnFreely;
	Movement->bUseControllerDesiredRotation = false;
}

void ASetCharacter::UpdateLockOnLocomotion(float DeltaTime)
{
	const UCharacterMovementComponent* Movement = GetCharacterMovement();
	bUseLockOnLocomotion = bIsLockedOn && LockOnTarget.IsValid() && !bIsDead && !bIsHitReacting && !bIsDodging &&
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
			PlayerController->SetInputMode(FInputModeGameOnly());
			PlayerController->SetShowMouseCursor(false);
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

	if (HealAction)
	{
		EnhancedInput->BindAction(HealAction, ETriggerEvent::Started, this, &ASetCharacter::HealPressed);
	}

	if (ExecuteAction)
	{
		EnhancedInput->BindAction(ExecuteAction, ETriggerEvent::Started, this, &ASetCharacter::ExecutePressed);
	}
	if (FireballAction)
	{
		EnhancedInput->BindAction(FireballAction, ETriggerEvent::Started, this, &ASetCharacter::FireballPressed);
	}
	if (AbsorbAction)
	{
		EnhancedInput->BindAction(AbsorbAction, ETriggerEvent::Started, this, &ASetCharacter::AbsorbPressed);
		EnhancedInput->BindAction(AbsorbAction, ETriggerEvent::Completed, this, &ASetCharacter::AbsorbReleased);
		EnhancedInput->BindAction(AbsorbAction, ETriggerEvent::Canceled, this, &ASetCharacter::AbsorbReleased);
	}
	if (CycleAbilityAction) EnhancedInput->BindAction(CycleAbilityAction, ETriggerEvent::Started, this, &ASetCharacter::CycleAbilityPressed);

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
	if (bIsDead || bIsHitReacting || bDodgeSprintHeld || PlayerAbilityComponent->BlocksMovement())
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
	if (bIsDead || bIsHitReacting || !bDodgeSprintHeld || bIsSprinting || bIsDodging || StaffCombat->IsAttacking() || StaffCombat->IsGuarding())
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
	if (!bIsDead && !bIsHitReacting && !bIsDodging && !StaffCombat->IsAttacking() && !PlayerAbilityComponent->IsCasting())
	{
		StaffCombat->StopGuard();
		StaffCombat->CancelAttack();
		StopDodgeAnimation();
		Jump();
	}
}

void ASetCharacter::StartDodge()
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	UWorld* World = GetWorld();
	if (bIsDead || bIsHitReacting || !World || !Controller || bIsDodging || !Movement->IsMovingOnGround() ||
		World->GetTimeSeconds() < NextDodgeAllowedTime || DodgeDistance <= 0.f || DodgeDuration <= 0.f)
	{
		return;
	}

	StaffCombat->StopGuard();
	StaffCombat->CancelAttack();
	FVector DodgeDirection = DesiredMovementDirection.GetSafeNormal2D();
	if (PlayerAbilityComponent->IsMobileCasting()) PlayerAbilityComponent->CancelCurrentAbility();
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
	StopDodgeAnimation();
	if (UAnimInstance* Anim = GetMesh()->GetAnimInstance(); Anim && DodgeAnimation)
	{
		SetActorRotation(DodgeDirection.Rotation());
		// the roll finishes during recovery; movement and invulnerability keep their own timings
		const float VisualDuration = DodgeDuration + FMath::Max(0.f, DodgeRecoveryTime);
		const float PlayRate = DodgeAnimation->GetPlayLength() / VisualDuration;
		DodgeMontage = Anim->PlaySlotAnimationAsDynamicMontage(DodgeAnimation, StaffCombat->GetAnimationSlot(),
			0.04f, 0.06f, PlayRate, 1);
	}
	DodgeInvulnerableUntil = World->GetTimeSeconds() + DodgeDuration + FMath::Max(0.f, DodgeInvulnerabilityGraceTime);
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

void ASetCharacter::StopDodgeAnimation()
{
	if (DodgeMontage)
	{
		if (UAnimInstance* Anim = GetMesh()->GetAnimInstance())
		{
			Anim->Montage_Stop(0.06f, DodgeMontage);
		}
		DodgeMontage = nullptr;
	}
}

void ASetCharacter::Move(const FInputActionValue& Value)
{
	if (bIsDead || bIsHitReacting || !Controller)
	{
		return;
	}

	FVector2D MovementInput = Value.Get<FVector2D>();
	if (MovementInput.SizeSquared() > 1.f)
	{
		MovementInput.Normalize();
	}

	CameraRelativeStrafeInput = MovementInput.X;
	if (!MovementInput.IsNearlyZero())
	{
		LockOnCameraIdleTime = 0.f;
	}
	// locked movement follows the view rather than orbiting the target
	const float MovementYaw = bIsLockedOn ? FollowCamera->GetComponentRotation().Yaw : Controller->GetControlRotation().Yaw;
	const FRotator YawRotation(0.f, MovementYaw, 0.f);
	const FRotationMatrix MovementRotation(YawRotation);
	DesiredMovementDirection = MovementRotation.GetUnitAxis(EAxis::X) * MovementInput.Y +
		MovementRotation.GetUnitAxis(EAxis::Y) * MovementInput.X;
	StaffCombat->SetMovementIntent(!DesiredMovementDirection.IsNearlyZero());
	if (!StaffCombat->IsAttacking() && !PlayerAbilityComponent->BlocksMovement())
	{
		AddMovementInput(DesiredMovementDirection, 1.f);
	}
}

void ASetCharacter::StopMoving()
{
	CameraRelativeStrafeInput = 0.f;
	DesiredMovementDirection = FVector::ZeroVector;
	StaffCombat->SetMovementIntent(false);
}

void ASetCharacter::Look(const FInputActionValue& Value)
{
	// keep the finished death screen still, without locking the next pawn's input
	if (!Controller || bIsLockedOn || (bIsDead && IsValid(DeathGlyph) && DeathGlyph->IsDeathFadeComplete()))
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
	if (const USceneComponent* Point = Target->FindComponentByTag<USceneComponent>(TEXT("LockOnPoint")))
	{
		return Point->GetComponentLocation();
	}
	FVector BoundsOrigin;
	FVector BoundsExtent;
	Target->GetActorBounds(true, BoundsOrigin, BoundsExtent);
	return BoundsExtent.IsNearlyZero() ? Target->GetActorLocation() : BoundsOrigin;
}

float ASetCharacter::GetLockOnAirborneHeight() const
{
	const ACharacter* Target = Cast<ACharacter>(LockOnTarget.Get());
	if (!bIsLockedOn || !Target)
	{
		return 0.f;
	}
	// a high head needs the same camera space as a jumping target
	const USceneComponent* Focus = Target->FindComponentByTag<USceneComponent>(TEXT("LockOnPoint"));
	const float FocusHeight = Focus ? FMath::Max(0.f, Focus->GetComponentLocation().Z - GetActorLocation().Z - 150.f) : 0.f;
	if (!Target->GetCharacterMovement()->IsFalling()) return FocusHeight;
	const float TargetFeet = Target->GetActorLocation().Z - Target->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float PlayerFeet = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	return FMath::Max(FocusHeight, TargetFeet - PlayerFeet - 35.f);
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
			FVector::DistSquared(GetActorLocation(), GetLockOnTargetPoint(Candidate)) > FMath::Square(LockOnRange))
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
			const double DistanceScore = FVector::DistSquared(GetActorLocation(), GetLockOnTargetPoint(Candidate)) /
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
	LockOnCameraIdleTime = 0.f;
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
	CameraTrackedTarget.Reset();
	LockOnCameraCatchUpBlend = 0.f;
	bIsLockedOn = false;
	LockOnCameraIdleTime = 0.f;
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
		LockOnCameraIdleTime = 0.f;
	}
	TargetSwitchMouseTravel = 0.f;
	bTargetSwitchGestureConsumed = true;
	NextTargetSwitchTime = Now + FMath::Max(0.f, TargetSwitchCooldown);
}

void ASetCharacter::UpdateLockOnCameraFraming(float DeltaTime)
{
	if (bIsLockedOn && !bLockOnCameraFramingActive)
	{
		SocketOffsetBeforeLockOn = CameraBoom->SocketOffset;
		TargetOffsetBeforeLockOn = CameraBoom->TargetOffset;
		ArmLengthBeforeLockOn = CameraBoom->TargetArmLength;
		bLockOnCameraFramingActive = true;
	}
	if (!bLockOnCameraFramingActive)
	{
		return;
	}
	const bool bCanStrafe = bIsLockedOn && !bIsDead && !bIsHitReacting && !StaffCombat->IsAttacking();
	// shift away from the strafe to keep the enemy visible
	const float ShoulderOffset = bCanStrafe ? -CameraRelativeStrafeInput * LockOnShoulderOffset : 0.f;
	const FVector Offset = SocketOffsetBeforeLockOn + FVector(0.f, ShoulderOffset, 0.f);
	CameraBoom->SocketOffset = FMath::VInterpTo(CameraBoom->SocketOffset, Offset, DeltaTime, 5.f);
	// make room for elevated heads and airborne targets
	const float AirHeight = GetLockOnAirborneHeight();
	const float Alpha = 1.f - FMath::Exp(-FMath::Max(0.1f, LockOnAirborneCameraInterpSpeed) * FMath::Max(0.f, DeltaTime));
	LockOnAirborneCameraBlend = FMath::Lerp(LockOnAirborneCameraBlend, FMath::Clamp(AirHeight / 120.f, 0.f, 1.f), Alpha);
	const float Lift = FMath::Clamp(AirHeight * LockOnAirborneCameraLiftRatio, 0.f, 400.f);
	const float Pullback = FMath::Clamp(AirHeight * LockOnAirborneCameraPullbackRatio, 0.f, 350.f);
	CameraBoom->TargetOffset = FMath::Lerp(CameraBoom->TargetOffset, TargetOffsetBeforeLockOn + FVector(0.f, 0.f, Lift), Alpha);
	CameraBoom->TargetArmLength = FMath::Lerp(CameraBoom->TargetArmLength, ArmLengthBeforeLockOn + Pullback, Alpha);
	if (!bIsLockedOn && CameraBoom->SocketOffset.Equals(SocketOffsetBeforeLockOn, 0.01f) &&
		CameraBoom->TargetOffset.Equals(TargetOffsetBeforeLockOn, 0.01f) &&
		FMath::IsNearlyEqual(CameraBoom->TargetArmLength, ArmLengthBeforeLockOn, 0.01f))
	{
		CameraBoom->SocketOffset = SocketOffsetBeforeLockOn;
		CameraBoom->TargetOffset = TargetOffsetBeforeLockOn;
		CameraBoom->TargetArmLength = ArmLengthBeforeLockOn;
		LockOnAirborneCameraBlend = 0.f;
		bLockOnCameraFramingActive = false;
	}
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
		FVector::DistSquared(GetActorLocation(), GetLockOnTargetPoint(Target)) > FMath::Square(BreakDistance))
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
	const float ShoulderShift = bLockOnCameraFramingActive ? CameraBoom->SocketOffset.Y - SocketOffsetBeforeLockOn.Y : 0.f;
	const FVector ArmOrigin = CameraBoom->GetComponentLocation() + CameraBoom->TargetOffset;
	// measure the actual sweep so camera lag is not mistaken for a wall
	const float ArmFraction = CameraBoom->IsCollisionFixApplied() ? FMath::Clamp(
		FVector::Dist(ArmOrigin, FollowCamera->GetComponentLocation()) /
		FMath::Max(1.f, FVector::Dist(ArmOrigin, CameraBoom->GetUnfixedCameraPosition())), 0.f, 1.f) : 1.f;
	const FVector CameraLocation = FollowCamera->GetComponentLocation() - FollowCamera->GetRightVector() * ShoulderShift * ArmFraction;
	const float SafeDeltaTime = FMath::Max(0.f, DeltaTime);
	float TargetAngularSpeed = 0.f;
	const FVector CameraToTarget = TargetPoint - CameraLocation;
	const FVector CameraToPreviousTarget = PreviousCameraTargetPoint - CameraLocation;
	if (CameraTrackedTarget.Get() == Target)
	{
		if (SafeDeltaTime > UE_KINDA_SMALL_NUMBER && CameraToTarget.SizeSquared2D() > 1.f && CameraToPreviousTarget.SizeSquared2D() > 1.f)
		{
			TargetAngularSpeed = FMath::Clamp(FMath::FindDeltaAngleDegrees(CameraToPreviousTarget.Rotation().Yaw,
				CameraToTarget.Rotation().Yaw) / SafeDeltaTime, -720.f, 720.f);
		}
	}
	else
	{
		CameraTrackedTarget = Target;
		LockOnCameraCatchUpBlend = 0.f;
	}
	PreviousCameraTargetPoint = TargetPoint;

	// catch an escaping target without speeding up every small movement
	const float TargetViewAngle = FMath::FindDeltaAngleDegrees(FollowCamera->GetComponentRotation().Yaw, CameraToTarget.Rotation().Yaw);
	const float PredictedAngle = TargetViewAngle + TargetAngularSpeed * FMath::Clamp(LockOnCameraCatchUpPredictionTime, 0.f, 0.5f);
	const float HalfFOV = FMath::Clamp(FollowCamera->FieldOfView * 0.5f, 1.f, 89.f);
	const float StartFraction = FMath::Clamp(LockOnCameraCatchUpStartFraction, 0.f, 0.99f);
	const float FullFraction = FMath::Clamp(LockOnCameraCatchUpFullFraction, StartFraction + 0.01f, 1.f);
	const float FramePressure = FMath::Max(FMath::Abs(TargetViewAngle), FMath::Abs(PredictedAngle)) / HalfFOV;
	const float CatchUpAmount = FMath::Clamp((FramePressure - StartFraction) / (FullFraction - StartFraction), 0.f, 1.f);
	const bool bTargetMovingAcrossView = FMath::Abs(TargetAngularSpeed) > 5.f;
	const float CatchUpGoal = bTargetMovingAcrossView || LockOnCameraCatchUpBlend > 0.01f ?
		CatchUpAmount * CatchUpAmount * (3.f - 2.f * CatchUpAmount) : 0.f;
	const float CatchUpEaseSpeed = CatchUpGoal > LockOnCameraCatchUpBlend ? 8.f : 3.f;
	LockOnCameraCatchUpBlend = FMath::Lerp(LockOnCameraCatchUpBlend, CatchUpGoal,
		1.f - FMath::Exp(-CatchUpEaseSpeed * SafeDeltaTime));

	// wait for both sides to settle before recentering
	const ACharacter* TargetCharacter = Cast<ACharacter>(Target);
	const bool bTargetAirborne = TargetCharacter && TargetCharacter->GetCharacterMovement()->IsFalling();
	const bool bStationary = DesiredMovementDirection.IsNearlyZero() && GetVelocity().IsNearlyZero(5.f) &&
		!bIsDodging && !bIsHitReacting && !bIsDead && !bTargetMovingAcrossView && LockOnCameraCatchUpBlend < 0.05f &&
		!bTargetAirborne;
	LockOnCameraIdleTime = bStationary ? LockOnCameraIdleTime + SafeDeltaTime : 0.f;
	const bool bRecenter = bStationary && LockOnCameraIdleTime >= FMath::Max(0.f, LockOnCameraRecenterDelay);
	const FVector ToTarget = TargetPoint - GetActorLocation();
	if (!bIsDodging && ToTarget.SizeSquared2D() > UE_KINDA_SMALL_NUMBER)
	{
		const FRotator FacingRotation(0.f, ToTarget.Rotation().Yaw, 0.f);
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), FacingRotation, DeltaTime, LockOnTurnInterpSpeed));
	}

	FRotator DesiredView = Controller->GetControlRotation();
	// ease toward the close-range camera angle
	const float CloseDistance = FMath::Max(0.f, LockOnCameraTiltCloseDistance);
	const float TiltRange = FMath::Max(1.f, LockOnCameraTiltStartDistance - CloseDistance);
	const float Proximity = FMath::Clamp(1.f - (ToTarget.Size2D() - CloseDistance) / TiltRange, 0.f, 1.f);
	const float TiltBlend = Proximity * Proximity * (3.f - 2.f * Proximity);
	float TargetPitch = FMath::Clamp(FMath::Lerp(LockOnCameraPitch, LockOnCloseCameraPitch, TiltBlend), -45.f, 20.f);
	if (LockOnAirborneCameraBlend > 0.001f)
	{
		const FVector PlayerFocus = GetActorLocation() + TargetOffsetBeforeLockOn;
		const float PlayerViewPitch = (PlayerFocus - CameraLocation).Rotation().Pitch;
		const float EnemyViewPitch = CameraToTarget.Rotation().Pitch;
		const float AirPitch = FMath::Lerp(PlayerViewPitch, EnemyViewPitch, 0.6f);
		TargetPitch = FMath::Lerp(TargetPitch, FMath::Clamp(AirPitch, -45.f, 55.f), LockOnAirborneCameraBlend);
	}
	const float PitchSpeed = FMath::Lerp(LockOnCameraPitchInterpSpeed,
		FMath::Max(LockOnCameraPitchInterpSpeed, LockOnAirborneCameraInterpSpeed), LockOnAirborneCameraBlend);
	const float PitchAlpha = 1.f - FMath::Exp(-FMath::Max(0.1f, PitchSpeed) * SafeDeltaTime);
	float PitchStep = FMath::FindDeltaAngleDegrees(Controller->GetControlRotation().Pitch, TargetPitch) * PitchAlpha;
	if (LockOnAirborneCameraBlend > 0.01f)
	{
		PitchStep = FMath::Clamp(PitchStep, -90.f * SafeDeltaTime, 90.f * SafeDeltaTime);
	}
	DesiredView.Pitch = Controller->GetControlRotation().Pitch + PitchStep;
	const FVector CombatFocus = (GetActorLocation() + CameraBoom->TargetOffset + TargetPoint) * 0.5;
	const FVector CameraToFocus = CombatFocus - CameraLocation;
	if (bRecenter)
	{
		DesiredView.Yaw = GetActorRotation().Yaw;
	}
	else if (CameraToFocus.SizeSquared2D() > UE_KINDA_SMALL_NUMBER)
	{
		DesiredView.Yaw = CameraToFocus.Rotation().Yaw;
	}
	DesiredView.Roll = 0.f;
	const float TrackingSpeed = FMath::Lerp(LockOnCameraInterpSpeed,
		FMath::Max(LockOnCameraInterpSpeed, LockOnCameraCatchUpInterpSpeed), LockOnCameraCatchUpBlend);
	const float YawSpeed = bRecenter ? LockOnCameraRecenterSpeed : TrackingSpeed;
	const float YawAlpha = 1.f - FMath::Exp(-FMath::Max(0.1f, YawSpeed) * FMath::Max(0.f, DeltaTime));
	float YawStep = FMath::FindDeltaAngleDegrees(Controller->GetControlRotation().Yaw, DesiredView.Yaw) * YawAlpha;
	if (LockOnCameraCatchUpBlend > 0.01f)
	{
		const float MaxYawStep = FMath::Max(1.f, LockOnCameraCatchUpMaxYawSpeed) * SafeDeltaTime;
		YawStep = FMath::Clamp(YawStep, -MaxYawStep, MaxYawStep);
	}
	DesiredView.Yaw = Controller->GetControlRotation().Yaw + YawStep;
	Controller->SetControlRotation(DesiredView);

	if (bDrawLockOnMarker)
	{
		FVector BoundsOrigin;
		FVector BoundsExtent;
		Target->GetActorBounds(true, BoundsOrigin, BoundsExtent);
		const bool bHasFocusPoint = Target->FindComponentByTag<USceneComponent>(TEXT("LockOnPoint")) != nullptr;
		const FVector MarkerLocation = bHasFocusPoint ? TargetPoint : TargetPoint + FVector(0.f, 0.f, BoundsExtent.Z + 20.f);
		// bone markers stay visible when the focus point is inside the mesh
		DrawDebugSphere(GetWorld(), MarkerLocation, 12.f, 12, FColor::Yellow, false, 0.f,
			bHasFocusPoint ? SDPG_Foreground : SDPG_World, 1.5f);
	}
}

void ASetCharacter::UpdateCombatMusic(float DeltaTime) {
	TimeUntilCombatMusicEnd -= DeltaTime;
	TimeUntilCombatMusicEnd = std::max(0.0f, TimeUntilCombatMusicEnd);
}

AActor* ASetCharacter::GetLockOnTarget() const 
{
	return LockOnTarget.Get();
}

UHealthComponent* ASetCharacter::GetHealthComponent() const 
{
	return HealthComponent;
}

bool ASetCharacter::IsInCombat() const
{
	return TimeUntilCombatMusicEnd > 0.f;
}


void ASetCharacter::HandleStaffHit(AActor* Target, int32 ComboHit, float Damage)
{
	RefreshCombat();
}

//this captures current state of the player such as his mana, health etc.
FPlayerPersistentState ASetCharacter::CapturePersistentState() const
{
	FPlayerPersistentState CurrentPlayerState;
	CurrentPlayerState.Health = HealthComponent->GetResourceValue();
	CurrentPlayerState.Mana = ManaComponent->GetResourceValue();
	PlayerAbilityComponent->WriteState(CurrentPlayerState);
	CurrentPlayerState.Level = FSoftObjectPath(UWorld::RemovePIEPrefix(GetWorld()->GetPathName()));
	CurrentPlayerState.Transform = GetActorTransform();	
	return CurrentPlayerState;
}

//this applies current state of the player such as his mana, health etc.
void ASetCharacter::ApplyPersistentState(const FPlayerPersistentState& State) {
	if(!State.bResetVitals)
	{
		HealthComponent->SetResourceValue(State.Health);
		ManaComponent->SetResourceValue(State.Mana);
	}
	PlayerAbilityComponent->ReadState(State);
	if (State.bHasTransform)
	{
		SetActorTransform(State.Transform);
		if(Controller)
		{
			Controller->SetControlRotation(State.Transform.Rotator());
		}
	}
}


void ASetCharacter::HealPressed() 
{
	PlayerAbilityComponent->TryActivateAbility(EPlayerAbilityType::Heal);
}

void ASetCharacter::ExecutePressed()
{
	PlayerAbilityComponent->TryActivateAbility(EPlayerAbilityType::Execute);
}

void ASetCharacter::FireballPressed()
{
	PlayerAbilityComponent->TryActivateSelectedAbility();
}

void ASetCharacter::AbsorbPressed()
{
	PlayerAbilityComponent->TryActivateAbility(EPlayerAbilityType::Absorb);
}

void ASetCharacter::AbsorbReleased()
{
	PlayerAbilityComponent->ReleaseAbsorption();
}

void ASetCharacter::CycleAbilityPressed()
{
	PlayerAbilityComponent->CycleOffensiveAbility();
}
