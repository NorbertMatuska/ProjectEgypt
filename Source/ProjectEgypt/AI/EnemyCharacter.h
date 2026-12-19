#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Components/WidgetComponent.h"
#include "AI/EnemyAbility.h"
#include "PlayerAbility.h"
#include "Engine/TimerHandle.h"
#include "EnemyCharacter.generated.h"

class UStaticMeshComponent;
class UHealthComponent;
class UAnimSequence;
class UJumpAnimationComponent;
class ASkyLaserAttack;
class ASetCharacter;
class UNiagaraSystem;
class AAbilityRemnant;

//Base class for enemy
UCLASS()
class PROJECTEGYPT_API AEnemyCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AEnemyCharacter();
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	UFUNCTION(BlueprintCallable, Category = "AI|Death")
	virtual void Die();

	UFUNCTION(BlueprintPure, Category = "AI|Death")
	bool IsDead() const { return bIsDead; }
	virtual bool CanBeExecuted() const { return !bIsDead; }
	virtual FVector GetCombatTargetLocation() const { return GetActorLocation(); }
	float GetHitReactionDuration() const { return FMath::Max(0.05f, HitReactionDuration); }
	float GetPerfectParryStaggerDuration() const { return FMath::Max(0.05f, PerfectParryStaggerDuration); }
	void ReactToPerfectParry();
	void RefreshAbilityRemnant(ASetCharacter* Player);

	UFUNCTION(BlueprintPure, Category = "AI|Combat")
	bool IsAttackMirrored() const { return bMirrorAttack; }
	void SetAttackMirrored(bool bMirrored) { bMirrorAttack = bMirrored; }

	const TArray<TObjectPtr<AActor>>& GetPatrolPoints() const { return PatrolPoints; }
	const TArray<FEnemyAbility>& GetAbilities() const { return Abilities; }

	// called by the controller when an ability starts (beginning of the windup), the place for the telegraph: anim, sound, glow...
	// override in the enemy Blueprint to do something per enemy type, the C++ default only logs
	UFUNCTION(BlueprintNativeEvent, Category = "AI|Combat")
	void OnAbilityStarted(const FEnemyAbility& Ability);

	// called by the controller at the end of the ability's Active phase, only if the player didn't parry it
	// this is where the ability actually does its thing (damage, spawn a projectile...), the C++ default only logs
	UFUNCTION(BlueprintNativeEvent, Category = "AI|Combat")
	void OnAbilityHit(const FEnemyAbility& Ability);

	//called by controller when the ability is interrupted
	UFUNCTION(BlueprintNativeEvent, Category = "AI|Combat")
	void OnAbilityInterrupted(const FEnemyAbility& Ability);

	UFUNCTION(BlueprintNativeEvent, Category = "AI|Combat")
	void OnHitReaction();

	// for the player's parry code: true while this enemy's ability is in its Active phase, so a parry right now counts
	// false when the enemy isn't attacking or isn't controlled by an AEnemyAIController
	UFUNCTION(BlueprintPure, Category = "AI|Combat")
	virtual bool IsInParryWindow() const;

	// for the player's parry code: call this when the player parried this enemy, the current ability then won't hit
	// does nothing outside the parry window, so it's safe to call any time
	UFUNCTION(BlueprintCallable, Category = "AI|Combat")
	virtual void NotifyParried();

	UPROPERTY(VisibleAnywhere, Category = "AI|Widgets")
	TObjectPtr<UWidgetComponent> OverheadWidget;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void PossessedBy(AController* NewController) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AI|Health")
	TObjectPtr<UHealthComponent> HealthComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animation")
	TObjectPtr<UJumpAnimationComponent> JumpAnimations;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AI|Death")
	TObjectPtr<UAnimSequence> DeathAnimation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AI|Hit Reaction")
	TObjectPtr<UAnimSequence> DamageAnimation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AI|Hit Reaction", meta = (ClampMin = "0.05", Units = "s"))
	float HitReactionDuration = 0.6f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AI|Hit Reaction", meta = (ClampMin = "0.0", Units = "s"))
	float HitReactionImmunity = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AI|Hit Reaction", meta = (ClampMin = "0.05", Units = "s"))
	float PerfectParryStaggerDuration = 2.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AI|Hit Reaction")
	FName HitReactionSlot = NAME_None;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "AI|Death")
	bool bIsDead = false;

	// placeholder body until the enemy gets a real skeletal mesh
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Placeholder")
	TObjectPtr<UStaticMeshComponent> PlaceholderBody;

	// small box sticking out the front of enemy to show which way it's facing
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Placeholder")
	TObjectPtr<UStaticMeshComponent> PlaceholderNose;

	// array of points that enemy patrols to
	UPROPERTY(EditInstanceOnly, Category = "AI|Patrol")
	TArray<TObjectPtr<AActor>> PatrolPoints;

	// everything this enemy type can do to the player, filled in per enemy Blueprint (BP_Mummy, BP_Skeleton...)
	// the controller picks a usable one (in range, off cooldown) and runs it
	UPROPERTY(EditDefaultsOnly, Category = "AI|Combat")
	TArray<FEnemyAbility> Abilities;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AI|Absorption")
	EPlayerAbilityType AbsorbableAbility = EPlayerAbilityType::None;

	UPROPERTY(EditDefaultsOnly, Category = "AI|Leap")
	TObjectPtr<UNiagaraSystem> LeapLandingDustEffect;
	UPROPERTY(EditDefaultsOnly, Category = "AI|Leap", meta = (ClampMin = "1.0"))
	float LeapLandingDustRadiusMultiplier = 1.1f;

private:
	void ApplyLeapImpact(const FEnemyAbility& Ability);
	void StopHitReactionAnimation();
	void CancelSkyLaser();
	void DropAbilityRemnant();
	TWeakObjectPtr<ASetCharacter> LastPlayerAttacker;
	TWeakObjectPtr<AAbilityRemnant> DroppedAbilityRemnant;

	UPROPERTY(Transient)
	TObjectPtr<ASkyLaserAttack> SkyLaser;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> HitReactionMontage;
	FTimerHandle HitReactionAnimationTimer;
	double NextHitReactionAllowedTime = 0.0;
	bool bMirrorAttack = false;

};
