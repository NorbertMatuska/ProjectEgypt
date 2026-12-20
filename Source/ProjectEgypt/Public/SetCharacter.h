#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Engine/TimerHandle.h"
#include "SetCharacter.generated.h"

class UCameraComponent;
class APlayerCameraManager;
class UAnimSequence;
class UAnimMontage;
class UInputAction;
class UInputMappingContext;
class USpringArmComponent;
class UStaticMeshComponent;
class UStaffCombatComponent;
class UJumpAnimationComponent;
struct FInputActionValue;
struct FKey;
enum class EPlayerAbilityType : uint8;
enum class ESlateVisibility : uint8;

class UResourceComponent;
class UHealthComponent;
class UPlayerNoiseComponent;
class UPlayerAbilityComponent;
class UPlayerManaComponent;
class AGlyphDrawActor;
class UUserWidget;
class UMaterialInterface;
struct FPlayerPersistentState;

UCLASS()
class PROJECTEGYPT_API ASetCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ASetCharacter();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaTime) override;
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
	virtual void UnPossessed() override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	bool CanStartStaffAttack() const;
	void PrepareForStaffAttack();
	void PrepareForLeapAbility();
	void BeginGuardMovement();
	void EndGuardMovement();
	void RefreshMovementFacing();
	void BeginExecuteCamera();
	void EndExecuteCamera();
	FText GetAbilityKeyText(EPlayerAbilityType Type) const;
	UStaticMeshComponent* GetStaffMesh() const { return Staff; }
	UPlayerManaComponent* GetManaComponent() const { return ManaComponent; }
	UStaffCombatComponent* GetStaffCombat() const { return StaffCombat; }
	UPlayerAbilityComponent* GetAbilityComponent() const { return PlayerAbilityComponent; }

	UFUNCTION(BlueprintCallable, Category = "Death")
	void Die();

	UFUNCTION(BlueprintPure, Category = "Death")
	bool IsDead() const { return bIsDead; }

	UFUNCTION(BlueprintPure, Category = "Movement|Dodge")
	bool IsDodging() const { return bIsDodging; }

	UFUNCTION(BlueprintPure, Category = "Hit Reaction")
	bool IsHitReacting() const { return bIsHitReacting; }

	// refreshes combat, which makes combat music play longer and makes game unable to autosave
	UFUNCTION(BlueprintCallable, Category = "Combat")
	void RefreshCombat();

	AActor* GetLockOnTarget() const;

	UHealthComponent* GetHealthComponent() const;

	UFUNCTION(BlueprintPure, Category = "Combat")
	bool IsInCombat() const;

	FPlayerPersistentState CapturePersistentState() const;

	void ApplyPersistentState(const FPlayerPersistentState& State);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UCameraComponent> FollowCamera;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Camera", meta = (ClampMin = "0.1"))
	float CameraFollowSpeed = 7.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Camera", meta = (ClampMin = "1.0", Units = "cm"))
	float CameraFollowMaxLagDistance = 90.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat")
	TObjectPtr<UStaticMeshComponent> Staff;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat")
	FName StaffAttachmentBone = TEXT("RightHand");

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat")
	TObjectPtr<UStaffCombatComponent> StaffCombat;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animation")
	TObjectPtr<UJumpAnimationComponent> JumpAnimations;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Death")
	TObjectPtr<UAnimSequence> DeathAnimation;
	UPROPERTY(EditDefaultsOnly, Category = "Death|Presentation")
	TSubclassOf<AGlyphDrawActor> DeathGlyphClass;
	UPROPERTY(EditDefaultsOnly, Category = "Death|Presentation")
	TObjectPtr<UMaterialInterface> DeathBackdropMaterial;
	UPROPERTY(EditDefaultsOnly, Category = "Death|Presentation", meta = (ClampMin = "0.01", Units = "s"))
	float DeathScreenFadeTime = 2.5f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AI")
	TObjectPtr<UPlayerNoiseComponent> NoiseComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Abilities")
	TObjectPtr<UPlayerAbilityComponent> PlayerAbilityComponent;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hit Reaction")
	TObjectPtr<UAnimSequence> DamageAnimation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hit Reaction", meta = (ClampMin = "0.05", Units = "s"))
	float HitReactionDuration = 0.5f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Poison Feedback", meta = (ClampMin = "0", ClampMax = "0.35"))
	float PoisonFlashStrength = 0.18f;
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Poison Feedback", meta = (ClampMin = "0.01"))
	float PoisonFlashFadeIn = 0.06f;
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Poison Feedback", meta = (ClampMin = "0.01"))
	float PoisonFlashFadeOut = 0.4f;
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Poison Feedback")
	FLinearColor PoisonFlashColor = FLinearColor(0.05f, 0.65f, 0.02f);

	// fade from black whenever a level starts
	UPROPERTY(EditDefaultsOnly, Category = "Level Transition", meta = (ClampMin = "0.01", Units = "s"))
	float LevelFadeInTime = 1.5f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Execute Camera", meta = (ClampMin = "0", ClampMax = "60"))
	float ExecuteCameraZoomAmount = 24.f;
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Execute Camera", meta = (ClampMin = "0.01", Units = "s"))
	float ExecuteCameraBlendInTime = 0.45f;
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Execute Camera", meta = (ClampMin = "0.01", Units = "s"))
	float ExecuteCameraBlendOutTime = 0.65f;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Hit Reaction")
	bool bIsHitReacting = false;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Death")
	bool bIsDead = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Debug", meta = (DisplayName = "Enable Death Test (K)"))
	bool bEnableDeathTest = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Debug", meta = (DisplayName = "Enable Parry Test (J)"))
	bool bEnableParryTest = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputMappingContext> DefaultMappingContext;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> JumpAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input", meta = (DisplayName = "Dodge / Sprint Action"))
	TObjectPtr<UInputAction> SprintAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input", meta = (DisplayName = "Heal"))
	TObjectPtr<UInputAction> HealAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input", meta = (DisplayName = "Execute"))
	TObjectPtr<UInputAction> ExecuteAction;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> FireballAction;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> AbsorbAction;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> CycleAbilityAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> LockOnAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement", meta = (ClampMin = "1.0", UIMin = "1.0"))
	float SprintSpeedMultiplier = 1.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Guard", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float GuardWalkSpeedMultiplier = 0.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement", meta = (ClampMin = "0.01", Units = "s"))
	float SprintHoldThreshold = 0.2f;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Movement")
	bool bIsSprinting = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Dodge", meta = (ClampMin = "1.0", Units = "cm"))
	float DodgeDistance = 200.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Dodge", meta = (ClampMin = "0.05", Units = "s"))
	float DodgeDuration = 0.2f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Dodge", meta = (ClampMin = "0.0", Units = "s"))
	float DodgeInvulnerabilityGraceTime = 0.05f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Dodge", meta = (ClampMin = "0.0", Units = "s"))
	float DodgeRecoveryTime = 0.2f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Dodge")
	TObjectPtr<UAnimSequence> DodgeAnimation;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Movement|Dodge")
	bool bIsDodging = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lock On")
	FName LockOnTargetTag = TEXT("LockOnTarget");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lock On", meta = (ClampMin = "1.0", Units = "cm"))
	float LockOnRange = 1500.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lock On", meta = (ClampMin = "1.0", Units = "cm"))
	float LockOnBreakDistance = 2000.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lock On", meta = (ClampMin = "0.0", Units = "s"))
	float LockOnObstructionGraceTime = 0.75f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lock On", meta = (ClampMin = "0.1"))
	float LockOnCameraInterpSpeed = 8.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lock On|Camera", meta = (ClampMin = "0.1"))
	float LockOnCameraCatchUpInterpSpeed = 18.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lock On|Camera", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LockOnCameraCatchUpStartFraction = 0.4f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lock On|Camera", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LockOnCameraCatchUpFullFraction = 0.8f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lock On|Camera", meta = (ClampMin = "0.0", ClampMax = "0.5", Units = "s"))
	float LockOnCameraCatchUpPredictionTime = 0.18f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lock On|Camera", meta = (ClampMin = "1.0", Units = "deg/s"))
	float LockOnCameraCatchUpMaxYawSpeed = 180.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lock On|Camera", meta = (Units = "cm"))
	float LockOnShoulderOffset = 60.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lock On|Camera", meta = (ClampMin = "-45.0", ClampMax = "20.0", Units = "deg"))
	float LockOnCameraPitch = -12.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lock On|Camera", meta = (ClampMin = "-45.0", ClampMax = "20.0", Units = "deg"))
	float LockOnCloseCameraPitch = -24.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lock On|Camera", meta = (ClampMin = "0.0", Units = "cm"))
	float LockOnCameraTiltStartDistance = 320.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lock On|Camera", meta = (ClampMin = "0.0", Units = "cm"))
	float LockOnCameraTiltCloseDistance = 100.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lock On|Camera", meta = (ClampMin = "0.1"))
	float LockOnCameraPitchInterpSpeed = 3.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lock On|Camera|Airborne", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LockOnAirborneCameraLiftRatio = 0.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lock On|Camera|Airborne", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LockOnAirborneCameraPullbackRatio = 0.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lock On|Camera|Airborne", meta = (ClampMin = "0.1"))
	float LockOnAirborneCameraInterpSpeed = 8.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lock On|Camera", meta = (ClampMin = "0.0", Units = "s"))
	float LockOnCameraRecenterDelay = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lock On|Camera", meta = (ClampMin = "0.1"))
	float LockOnCameraRecenterSpeed = 3.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lock On", meta = (ClampMin = "0.1"))
	float LockOnTurnInterpSpeed = 12.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lock On|Target Switching", meta = (ClampMin = "1.0"))
	float TargetSwitchMouseThreshold = 40.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lock On|Target Switching", meta = (ClampMin = "0.0", Units = "s"))
	float TargetSwitchCooldown = 0.3f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lock On|Target Switching", meta = (ClampMin = "0.01", Units = "s"))
	float TargetSwitchGestureResetTime = 0.2f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lock On")
	bool bDrawLockOnMarker = true;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Lock On")
	bool bIsLockedOn = false;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Lock On")
	TWeakObjectPtr<AActor> LockOnTarget;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Default, meta = (AllowPrivateAccess = "true"))
	UHealthComponent* HealthComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Default, meta = (AllowPrivateAccess = "true"))
	UPlayerManaComponent* ManaComponent;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Lock On|Animation")
	bool bUseLockOnLocomotion = false;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Lock On|Animation")
	FRotator LockOnLowerBodyRotation = FRotator::ZeroRotator;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Lock On|Animation")
	float LockOnLocomotionPlayRate = 1.f;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly)
	float TimeUntilCombatMusicEnd = 0.0f;
	
private:
	void UpdateExecuteCamera(float DeltaSeconds);
	void ResetExecuteCamera();
	float ExecuteCameraBaseFOV = 90.f;
	TWeakObjectPtr<AActor> ExecuteCameraTarget;
	FVector ExecuteCameraFocusPoint = FVector::ZeroVector;
	float ExecuteCameraWeight = 0.f;
	float ExecuteCameraStartWeight = 0.f;
	float ExecuteCameraElapsed = 0.f;
	bool bExecuteCameraActive = false;
	bool bExecuteCameraReturning = false;
	void StartPoisonFlash();
	void FadePoisonFlashOut();
	void StopPoisonFlash();
	FTimerHandle PoisonFlashTimer;
	TWeakObjectPtr<APlayerCameraManager> PoisonFlashCamera;
	bool bPoisonFlashActive = false;
	void StartHitReaction();
	void EndHitReaction();

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> HitReactionMontage;
	FTimerHandle HitReactionTimerHandle;

	UFUNCTION()
	void HandleStaffHit(AActor* Target, int32 ComboHit, float Damage);

	void RefreshGuardMovementSpeed();
	void TestDeath(FKey Key, FInputActionValue Value);
	void StartDeathPresentation();
	void StopDeathPresentation();
	UPROPERTY(Transient) TObjectPtr<AGlyphDrawActor> DeathGlyph;
	TMap<TWeakObjectPtr<UUserWidget>, ESlateVisibility> HiddenDeathWidgets;
	void TestIncomingAttack(FKey Key, FInputActionValue Value);
	void DeliverTestAttack();
	void Move(const FInputActionValue& Value);
	void StopMoving();
	void Look(const FInputActionValue& Value);
	void DodgeSprintPressed();
	void DodgeSprintReleased();
	void StartSprinting();
	void StopSprinting();
	void TryJump();
	void StartDodge();
	void EndDodge();
	void StopDodgeAnimation();
	void ToggleLockOn();
	void ClearLockOn();
	void UpdateLockOn(float DeltaTime);
	void UpdateLockOnCameraFraming(float DeltaTime);
	void UpdateLockOnLocomotion(float DeltaTime);
	void UpdateTargetSwitchInput();
	AActor* FindLockOnTarget(int32 SwitchDirection = 0) const;
	bool IsValidLockOnTarget(const AActor* Target) const;
	bool HasLockOnLineOfSight(const AActor* Target) const;
	FVector GetLockOnTargetPoint(const AActor* Target) const;
	float GetLockOnAirborneHeight() const;
	void UpdateCombatMusic(float DeltaTime);
	void HealPressed();
	void ExecutePressed();
	void FireballPressed();
	void AbsorbPressed();
	void AbsorbReleased();
	void CycleAbilityPressed();

	float WalkSpeedBeforeSprint = 0.f;
	float WalkSpeedBeforeGuard = 0.f;
	bool bGuardMovementActive = false;
	FVector DesiredMovementDirection = FVector::ZeroVector;
	bool bDodgeSprintHeld = false;
	FTimerHandle SprintHoldTimerHandle;
	float NextDodgeAllowedTime = 0.f;
	double DodgeInvulnerableUntil = 0.0;
	uint16 DodgeRootMotionSourceID = 0;
	FTimerHandle DodgeTimerHandle;
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> DodgeMontage;
	FTimerHandle TestAttackTimerHandle;
	FVector TestAttackOrigin = FVector::ZeroVector;
	float LockOnObstructedTime = 0.f;
	float TargetSwitchMouseTravel = 0.f;
	float LastTargetSwitchMouseDirection = 0.f;
	double LastTargetSwitchMouseTime = 0.0;
	double NextTargetSwitchTime = 0.0;
	bool bTargetSwitchGestureConsumed = false;
	bool bLockOnCameraFramingActive = false;
	FVector SocketOffsetBeforeLockOn = FVector::ZeroVector;
	FVector TargetOffsetBeforeLockOn = FVector::ZeroVector;
	float ArmLengthBeforeLockOn = 0.f;
	float LockOnAirborneCameraBlend = 0.f;
	float CameraRelativeStrafeInput = 0.f;
	float LockOnCameraIdleTime = 0.f;
	TWeakObjectPtr<AActor> CameraTrackedTarget;
	FVector PreviousCameraTargetPoint = FVector::ZeroVector;
	float LockOnCameraCatchUpBlend = 0.f;
	float CombatMusicTrailoff = 1.0f;
};
