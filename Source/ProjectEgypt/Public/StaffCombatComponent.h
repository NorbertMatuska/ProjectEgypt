#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "StaffCombatComponent.generated.h"

class ASetCharacter;
class UAnimMontage;
class UAnimSequenceBase;
class UEnhancedInputComponent;
class UInputAction;
class UNiagaraComponent;
class UNiagaraSystem;

UENUM(BlueprintType)
enum class EStaffDefenseResult : uint8
{
	Unblocked,
	Guarded,
	PerfectParry
};

USTRUCT(BlueprintType)
struct FStaffComboStep
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation")
	TObjectPtr<UAnimSequenceBase> Animation;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Timing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HitOpen = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Timing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HitClose = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage", meta = (ClampMin = "0.0"))
	float Damage = 20.f;

};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FStaffHitEvent, AActor*, Target, int32, ComboHit, float, Damage);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FStaffDefenseEvent, EStaffDefenseResult, Result, AActor*, Attacker);

UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class PROJECTEGYPT_API UStaffCombatComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UStaffCombatComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	void BindInput(UEnhancedInputComponent* Input);
	FName GetAnimationSlot() const { return AnimationSlot; }
	float GetComboStepDuration(int32 StepIndex) const;
	UFUNCTION(BlueprintPure, Category = "Animation")
	bool ShouldUseUpperBodyPose() const;
	void SetMovementIntent(bool bWantsToMove);

	UFUNCTION(BlueprintCallable, Category = "Staff Combat")
	void Attack();

	UFUNCTION(BlueprintCallable, Category = "Staff Combat")
	void CancelAttack();

	UFUNCTION(BlueprintPure, Category = "Staff Combat")
	bool IsAttacking() const { return ComboHit > 0; }

	UFUNCTION(BlueprintCallable, Category = "Staff Combat|Parry")
	void StartGuard();

	UFUNCTION(BlueprintCallable, Category = "Staff Combat|Parry")
	void StopGuard();

	UFUNCTION(BlueprintPure, Category = "Staff Combat|Parry")
	bool IsGuarding() const { return bIsGuarding; }

	UFUNCTION(BlueprintPure, Category = "Staff Combat|Parry")
	bool IsPerfectParryWindowOpen() const;

	UFUNCTION(BlueprintCallable, Category = "Staff Combat|Parry")
	EStaffDefenseResult ResolveIncomingAttack(const FVector& AttackDirection, AActor* Attacker);

	UFUNCTION(BlueprintCallable, Category = "Staff Combat|Effects")
	UNiagaraComponent* SpawnImpactSparks(FVector Location);

	void PlayIncomingHitSparks(const FVector& AttackDirection);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Effects")
	TObjectPtr<UNiagaraSystem> ImpactSparks;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> AttackAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> ParryAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Parry")
	TObjectPtr<UAnimSequenceBase> ParryAnimation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Parry")
	TObjectPtr<UAnimSequenceBase> ParryDeflectAnimation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Parry", meta = (ClampMin = "0.0", Units = "s"))
	float PerfectParryWindow = 0.2f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Parry", meta = (ClampMin = "0.0", ClampMax = "360.0", Units = "deg"))
	float GuardAngle = 180.f;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Parry")
	bool bIsGuarding = false;

	UPROPERTY(BlueprintAssignable, Category = "Parry")
	FStaffDefenseEvent OnDefenseResolved;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combo")
	TArray<FStaffComboStep> Combo;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combo", meta = (ClampMin = "0.01"))
	float ComboPlayRate = 2.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combo")
	FName AnimationSlot = TEXT("DefaultSlot");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combo", meta = (ClampMin = "0.0"))
	float AnimationBlendTime = 0.08f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combo", meta = (ClampMin = "0.0", Units = "s"))
	float ComboGracePeriod = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hits", meta = (ClampMin = "0.1", Units = "cm"))
	float HitRadius = 4.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hits")
	bool bUseForgivingHitDetection = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hits", meta = (ClampMin = "1.0", Units = "cm"))
	float AttackReach = 160.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hits", meta = (ClampMin = "0.0", ClampMax = "180.0", Units = "deg"))
	float AttackHalfAngle = 60.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hits")
	FName DamageableTargetTag = TEXT("LockOnTarget");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Debug")
	bool bShowCombatDebug = true;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Combo")
	int32 ComboHit = 0;

	UPROPERTY(BlueprintAssignable, Category = "Hits")
	FStaffHitEvent OnStaffHit;

private:
	void PlayGuardAnimation(UAnimSequenceBase* Animation, bool bHoldLastPose, float StartTime = 0.f);
	void OnDeflectBlendingOut(UAnimMontage* Montage, bool bInterrupted);
	bool StartStep(int32 StepIndex);
	float GetStepProgress() const;
	void FinishCombo(bool bStopAnimation, bool bAllowContinuation = false);
	void TraceStaffHits(bool bFirstActiveFrame);
	void TraceForwardHits();
	void ProcessHit(const FHitResult& Hit);
	FVector GetIncomingImpactLocation(const FVector& AttackDirection) const;

	UPROPERTY(Transient)
	TObjectPtr<ASetCharacter> Character;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveMontage;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> GuardMontage;

	double PerfectParryExpiresAt = 0.0;
	bool bNextHitBuffered = false;
	bool bHitWindowWasActive = false;
	float PreviousStepProgress = 0.f;
	bool bHasMovementIntent = false;
	int32 NextComboStep = INDEX_NONE;
	double ComboExpiresAt = 0.0;
	FVector PreviousStaffBase = FVector::ZeroVector;
	FVector PreviousStaffTip = FVector::ZeroVector;
	TSet<TWeakObjectPtr<AActor>> HitTargets;

	UPROPERTY(EditAnywhere, meta = (AllowPrivateAccess = "true"))
	USoundBase* ParrySound;
};
