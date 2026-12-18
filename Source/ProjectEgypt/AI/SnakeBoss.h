#pragma once

#include "CoreMinimal.h"
#include "AI/EnemyCharacter.h"
#include "AI/SnakeSpitProjectile.h"
#include "Styling/SlateTypes.h"
#include "SnakeBoss.generated.h"

class ASetCharacter;
class USphereComponent;
class UMaterialInterface;
class UNiagaraSystem;
class UNiagaraComponent;
class ULocalPlayer;
class SWidget;
class UCapsuleComponent;
class AGlyphDrawActor;

UENUM(BlueprintType)
enum class ESnakeBossAction : uint8
{
	Idle, Bite, Spit, Staggered, PhaseTransition, Dead, PoisonRain, Recovering
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FSnakePhaseChanged, int32, Phase, int32, TotalPhases);

UCLASS()
class PROJECTEGYPT_API ASnakeBoss : public AEnemyCharacter
{
	GENERATED_BODY()
public:
	ASnakeBoss();
	virtual void Tick(float DeltaSeconds) override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Die() override;
	virtual bool IsInParryWindow() const override;
	virtual void NotifyParried() override;
	virtual bool CanBeExecuted() const override;
	virtual FVector GetCombatTargetLocation() const override;
	void ApplyPuddleDamage(ASetCharacter* Player, float InitialDamage, float MaxDamage, float Interval);
	void NotifySpitResolved(ASnakeSpitProjectile* Projectile);
	UPROPERTY(BlueprintAssignable, Category = "Boss") FSnakePhaseChanged OnPhaseChanged;
protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Boss") TObjectPtr<USphereComponent> HeadHitbox;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Boss") TObjectPtr<UStaticMeshComponent> SpitCharge;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Boss") TObjectPtr<UNiagaraComponent> SpitChargeEffect;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Boss") TObjectPtr<UCapsuleComponent> BodyCollision;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Boss") TObjectPtr<UCapsuleComponent> HeadCollision;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Appearance", meta = (ClampMin = "0.1")) float BossSize = 2.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss|Animation") TObjectPtr<UAnimSequence> IdleAnimation;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss|Animation") TObjectPtr<UAnimSequence> MovementAnimation;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Animation") bool bLoopIdleAnimation = false;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss|Animation") TObjectPtr<UAnimSequence> BiteAnimation;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss|Animation") TObjectPtr<UAnimSequence> SpitAnimation;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Head") FName HeadBone = TEXT("Bone_011");
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Head", meta = (ClampMin = "1")) float HeadHitRadius = 70.f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Head") float MouthForwardOffset = 35.f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Combat", meta = (ClampMin = "1")) float EngageRange = 1900.f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Combat", meta = (ClampMin = "0")) float TurnSpeed = 40.f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Phase One", meta = (ClampMin = "0")) float PhaseOneBiteWeight = 3.f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Phase One", meta = (ClampMin = "0")) float PhaseOneSpitWeight = 4.5f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Phase One", meta = (ClampMin = "0")) float PhaseOneBiteSpitWeight = 2.5f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Phase One", meta = (ClampMin = "0")) float PhaseOneSpitCooldown = 2.5f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Phase One", meta = (ClampMin = "0.05", Units = "s")) float BiteSpitFollowUpDelay = 0.15f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Phase One", meta = (ClampMin = "0.1", Units = "s")) float BiteSpitWindup = 0.25f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Recovery", meta = (ClampMin = "0", Units = "s")) float BiteSpitRecovery = 1.3f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Recovery", meta = (ClampMin = "0", Units = "s")) float RecoveryInputAllowance = 0.3f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Recovery", meta = (ClampMin = "0", Units = "s")) float RainApproachAllowance = 0.75f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Phase Two", meta = (ClampMin = "0")) float PhaseTwoBiteWeight = 3.f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Phase Two", meta = (ClampMin = "0")) float PhaseTwoSpitWeight = 1.f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Phase Two", meta = (ClampMin = "0")) float PhaseTwoRainWeight = 1.5f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Poison Rain", meta = (ClampMin = "0.1", Units = "s")) float RainWindup = 0.8f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Poison Rain", meta = (ClampMin = "0.5", Units = "s")) float RainDuration = 4.f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Poison Rain", meta = (ClampMin = "0.1", Units = "s")) float RainInterval = 0.5f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Poison Rain", meta = (ClampMin = "0.1", Units = "s")) float RainWarningDuration = 0.75f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Poison Rain", meta = (ClampMin = "0", Units = "s")) float RainRecovery = 1.f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Poison Rain", meta = (ClampMin = "0", Units = "s")) float RainCooldown = 12.f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Poison Rain|Animation", meta = (ClampMin = "0")) int32 RainLoopStartFrame = 8;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Poison Rain|Animation", meta = (ClampMin = "0")) int32 RainLoopEndFrame = 10;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Poison Rain|Animation", meta = (ClampMin = "0.05", Units = "s")) float RainPoseHoldTime = 0.25f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Bite", meta = (ClampMin = "0")) float BiteRange = 280.f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Bite", meta = (ClampMin = "0")) float BiteDamage = 25.f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Bite", meta = (ClampMin = "0", ClampMax = "1")) float BiteImpactFraction = 0.75f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Bite", meta = (ClampMin = "1")) float BiteHitRadius = 100.f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Bite", meta = (ClampMin = "0", ClampMax = "180")) float BiteHalfAngle = 70.f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Bite", meta = (ClampMin = "0")) float BiteRecovery = 0.7f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Bite", meta = (ClampMin = "0")) float BiteCooldown = 1.2f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Spit") FSnakeSpitSettings SpitSettings;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Spit", meta = (ClampMin = "0", ClampMax = "1")) float SpitReleaseFraction = 0.65f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Spit", meta = (ClampMin = "0")) float SpitRecovery = 1.f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Spit", meta = (ClampMin = "0")) float SpitCooldown = 4.f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Spit") TObjectPtr<UMaterialInterface> SpitMaterial;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Spit") TObjectPtr<UNiagaraSystem> SpitImpactEffect;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Spit") TObjectPtr<UNiagaraSystem> SpitHeadEffect;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Spit") TObjectPtr<UNiagaraSystem> SpitTrailEffect;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Spit") TObjectPtr<UNiagaraSystem> SpitPuddleEffect;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Spit") FVector SpitHeadScale = FVector(1.5f, 1.f, 1.f);
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Spit|Rune") TSubclassOf<AGlyphDrawActor> PoisonGlyphClass;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Spit|Rune", meta = (ClampMin = "0.1")) float PoisonGlyphScale = 1.5f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Phases", meta = (ClampMin = "1", ClampMax = "3")) int32 PhaseCount = 2;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Phases", meta = (ClampMin = "0.1")) float PhaseTransitionDuration = 1.5f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Phases", meta = (ClampMin = "0", Units = "s")) float PhaseEmptyHoldTime = 0.15f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|UI", meta = (ClampMin = "0", Units = "s")) float HealthTrailDelay = 0.5f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|UI", meta = (ClampMin = "0.01")) float HealthTrailDrainSpeed = 0.6f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|UI") FText BossName = NSLOCTEXT("SnakeBoss", "Name", "Snake");
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Boss") int32 CurrentPhase = 1;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Boss") ESnakeBossAction Action = ESnakeBossAction::Idle;
private:
	void SelectAttack(bool bCanBite, bool bCanSpit);
	void StartAction(ESnakeBossAction NewAction, bool bCombo = false);
	void StartPoisonRain();
	void UpdatePoisonRain(ASetCharacter* Target);
	void SpawnRainWave(ASetCharacter* Target);
	void MarkRainPuddle(const FVector& Location);
	void BeginRecovery(float MinimumDuration, int32 CounterHits, float ApproachAllowance = 0.f);
	void TryBeginPatternRecovery();
	float GetRecoveryDuration(float MinimumDuration, int32 CounterHits, float ApproachAllowance) const;
	void ReturnToIdle();
	void PlayIdleAnimation(bool bMoving);
	void ConfigureCollision();
	bool FindBiteHit(const ASetCharacter* Target, const FVector& Origin, const FVector& Direction, FHitResult& Hit) const;
	void UpdateFacing(ASetCharacter* Target, float DeltaSeconds);
	void ResolveBite(ASetCharacter* Target);
	void ReleaseSpit(ASetCharacter* Target);
	void UpdateSpitCharge(bool bActive, float Scale = 1.f);
	void StartPoisonGlyph(float Duration);
	void UpdatePoisonGlyph();
	UPROPERTY(Transient) TObjectPtr<AGlyphDrawActor> ActivePoisonGlyph;
	void ClearSpit();
	void CreateBossHUD(ASetCharacter* Player);
	void RemoveBossHUD();
	void UpdateHealthDisplay(float DeltaSeconds);
	void SetDisplayedHealth(float Percent);
	void AdvanceHealthTrail(float DeltaSeconds);
	FVector GetMouthLocation() const;
	FVector GetBiteOrigin() const;
	UPROPERTY(Transient) FSlateBrush HealthFrameBrush;
	UPROPERTY(Transient) FProgressBarStyle HealthBarStyle;
	UPROPERTY(Transient) FProgressBarStyle HealthTrailStyle;
	TSharedPtr<SWidget> BossHUD;
	TWeakObjectPtr<ULocalPlayer> HUDPlayer;
	UPROPERTY(Transient) TArray<TObjectPtr<ASnakeSpitProjectile>> ActiveSpit;
	TSet<TWeakObjectPtr<ASnakeSpitProjectile>> PendingPatternImpacts;
	struct FPuddleExposure
	{
		double NextDamageTime = 0.0;
		float NextDamage = 0.f;
	};
	TMap<TWeakObjectPtr<ASetCharacter>, FPuddleExposure> PuddleExposure;
	FVector BiteStart = FVector::ZeroVector;
	FVector BiteDirection = FVector::ForwardVector;
	FVector RestingMouthOffset = FVector::ZeroVector;
	FVector PreviousLocation = FVector::ZeroVector;
	float ActionTime = 0.f;
	float ActionDuration = 0.f;
	float ReleaseTime = 0.f;
	float BiteCooldownLeft = 0.f;
	float SpitCooldownLeft = 1.5f;
	float RainCooldownLeft = 0.f;
	float NextRainWaveTime = 0.f;
	double RecoveryEndsAt = 0.0;
	float DisplayedHealthPercent = 1.f;
	float HealthTrailPercent = 1.f;
	float HealthTrailDelayRemaining = 0.f;
	float PhaseEmptyElapsed = 0.f;
	float PhaseRefillElapsed = 0.f;
	bool bHealthDisplayInitialized = false;
	bool bHealthTrailActive = false;
	bool bPhaseHealthRefilling = false;
	bool bHideHUDWhenDrained = false;
	bool bReleased = false;
	bool bBiteSpitPending = false;
	bool bSpitIsCombo = false;
	bool bPatternEmissionFinished = false;
	bool bResolvingBite = false;
	bool bEngaged = false;
	bool bPlayingMovementAnimation = false;
};
