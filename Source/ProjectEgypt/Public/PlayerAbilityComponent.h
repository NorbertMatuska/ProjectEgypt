#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PlayerAbility.h"
#include "AI/EnemyAbility.h"
#include "AI/SnakeSpitProjectile.h"
#include "Styling/SlateBrush.h"

#include "PlayerAbilityComponent.generated.h"

class ASetCharacter;
class UPlayerManaComponent;
class UStaffCombatComponent;
class ULocalPlayer;
class SWidget;
class APlayerFireballProjectile;
class AGlyphDrawActor;
class UNiagaraSystem;
class UNiagaraComponent;
class UMaterialInterface;
class UCameraShakeBase;
class AAbilityRemnant;
class AEnemyCharacter;
class ASkyLaserAttack;
class UTexture2D;
class UMaterialInstanceDynamic;
struct FPlayerPersistentState;
struct FSpellSwitchIcon;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnAbilityUnlockedSignature, EPlayerAbilityType, Type);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnAbilityStartedSignature, EPlayerAbilityType, Type, float, CastDuration);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnAbilityEndedSignature, EPlayerAbilityType, Type, bool, bWasCancelled);

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class PROJECTEGYPT_API UPlayerAbilityComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	// Sets default values for this component's properties
	UPlayerAbilityComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UFUNCTION(BlueprintPure, Category = "Abilities")
	bool IsAbilityUnlocked(EPlayerAbilityType Type) const;

	void UnlockAbility(EPlayerAbilityType Type);
	static bool IsOffensiveAbility(EPlayerAbilityType Type);
	static FText GetAbilityDisplayName(EPlayerAbilityType Type);
	EPlayerAbilityType GetSelectedOffensiveAbility() const { return SelectedOffensiveAbility; }
	void TryActivateSelectedAbility();
	void CycleOffensiveAbility();
	void ReleaseAbsorption();
	void ResetAbsorbedAbilities();
	bool IsAbsorbing() const { return CurrentAbility == EPlayerAbilityType::Absorb; }
	void ApplyPoisonPuddleDamage(AEnemyCharacter* Enemy, float InitialDamage, float MaxDamage, float Interval);
	bool GetSkyLaserAim(FVector& Point, AActor*& Target) const;

	UPROPERTY(BlueprintAssignable, Category = "Abilities")
	FOnAbilityUnlockedSignature OnAbilityUnlocked;
	UPROPERTY(BlueprintAssignable, Category = "Abilities")
	FOnAbilityStartedSignature OnAbilityStarted;
	UPROPERTY(BlueprintAssignable, Category = "Abilities")
	FOnAbilityEndedSignature OnAbilityEnded;

	UFUNCTION(BlueprintCallable, Category = "Abilities")
	void TryActivateAbility(EPlayerAbilityType Type);

	void CancelCurrentAbility();

	void InterruptCurrentAbility();

	UFUNCTION(BlueprintPure, Category = "Abilities")
	bool IsCasting() const;
	UFUNCTION(BlueprintPure, Category = "Abilities")
	bool IsMobileCasting() const;
	bool BlocksMovement() const { return IsCasting() && !IsMobileCasting(); }

	bool IsInvulnerable() const;

	UFUNCTION(BlueprintPure, Category = "Abilities")
	bool CanActivateAbility(EPlayerAbilityType Type) const;

	UFUNCTION(BlueprintPure, Category = "Abilities")
	float GetCooldownRemaining(EPlayerAbilityType Type) const;

	UFUNCTION(BlueprintPure, Category = "Abilities")
	float GetCastProgress(EPlayerAbilityType Type) const;

	void WriteState(FPlayerPersistentState& State) const;

	void ReadState(const FPlayerPersistentState& State);

protected:
	// Called when the game starts
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditDefaultsOnly, Category = "Abilities")
	TMap<EPlayerAbilityType, FPlayerAbility> Abilities;

	UPROPERTY(EditDefaultsOnly, Category = "Abilities")
	TSet<EPlayerAbilityType> StartingAbilities;

	UPROPERTY(VisibleInstanceOnly, Category = "Abilities")
	TSet<EPlayerAbilityType> UnlockedAbilities;

	UPROPERTY(EditDefaultsOnly, Category = "Abilities|UI")
	TMap<EPlayerAbilityType, TObjectPtr<UTexture2D>> AbilityIcons;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|UI")
	TObjectPtr<UMaterialInterface> AbilityIconMaterial;

	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Heal")
	float HealAmount = 30.f;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Heal", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HealWalkSpeedMultiplier = 0.5f;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Heal")
	TObjectPtr<UNiagaraSystem> HealEffect;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Heal")
	TSubclassOf<AGlyphDrawActor> HealGlyphClass;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Execute")
	TSubclassOf<AGlyphDrawActor> ExecuteGlyphClass;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Execute", meta = (ClampMin = "0.01", ClampMax = "1"))
	float ExecuteTimeScale = 0.05f;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Execute", meta = (ClampMin = "0.01", Units = "s"))
	float ExecuteSlowInTime = 0.25f;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Execute", meta = (ClampMin = "0.01", Units = "s"))
	float ExecuteSlowOutTime = 0.45f;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Fireball")
	TSubclassOf<AGlyphDrawActor> FireballGlyphClass;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Fireball")
	TSubclassOf<APlayerFireballProjectile> FireballProjectileClass;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Fireball", meta = (ClampMin = "0"))
	float FireballDamage = 25.f;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Fireball", meta = (ClampMin = "100", Units = "cm/s"))
	float FireballSpeed = 1600.f;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Fireball", meta = (ClampMin = "0"))
	float FireballGravityScale = 0.35f;

	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Absorption", meta = (ClampMin = "50", Units = "cm"))
	float AbsorptionRange = 250.f;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Absorption")
	TObjectPtr<UNiagaraSystem> AbsorptionEffect;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Absorption")
	FName AbsorptionHandSocket = TEXT("LeftHand");
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Abilities")
	EPlayerAbilityType SelectedOffensiveAbility = EPlayerAbilityType::Fireball;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Leap") float LeapDamage = 40.f;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Leap") float LeapRadius = 220.f;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Leap") float LeapHeight = 350.f;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Leap") float LeapFlightTime = 0.55f;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Leap") float LeapRetreatDistance = 450.f;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Leap") float LeapRetreatDuration = 0.22f;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Leap") TObjectPtr<UNiagaraSystem> LeapImpactEffect;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Leap") TObjectPtr<UNiagaraSystem> LeapLandingDustEffect;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Leap", meta = (ClampMin = "1.0")) float LeapLandingDustRadiusMultiplier = 1.1f;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Leap") TSubclassOf<UCameraShakeBase> LeapImpactShake;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Sky Laser") FEnemyAbility SkyLaserSettings;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Sky Laser", meta = (ClampMin = "0.0", ClampMax = "1.0")) float SkyLaserWalkSpeedMultiplier = 0.5f;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Poison") FSnakeSpitSettings PoisonSettings;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Poison") TObjectPtr<UNiagaraSystem> PoisonHeadEffect;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Poison") TObjectPtr<UNiagaraSystem> PoisonTrailEffect;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Poison") TObjectPtr<UNiagaraSystem> PoisonImpactEffect;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Poison") TObjectPtr<UNiagaraSystem> PoisonPuddleEffect;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Poison") TObjectPtr<UMaterialInterface> PoisonMaterial;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Poison") TSubclassOf<AGlyphDrawActor> PoisonGlyphClass;

private:
	UPROPERTY(Transient)
	TObjectPtr<ASetCharacter> PlayerCharacter;

	UPROPERTY(Transient)
	TObjectPtr<UPlayerManaComponent> Mana;

	UPROPERTY(Transient)
	TObjectPtr<UStaffCombatComponent> StaffCombat;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> CastMontage;

	UPROPERTY(Transient)
	TObjectPtr<AGlyphDrawActor> ExecuteGlyph;
	UPROPERTY(Transient)
	TObjectPtr<AGlyphDrawActor> HealGlyph;
	UPROPERTY(Transient)
	TObjectPtr<AGlyphDrawActor> FireballGlyph;
	UPROPERTY(Transient) TObjectPtr<AGlyphDrawActor> PoisonGlyph;
	UPROPERTY(Transient) TObjectPtr<ASkyLaserAttack> ActiveSkyLaser;
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> ActiveHealEffect;
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> ActiveAbsorptionEffect;
	FTimerHandle AbsorptionEffectTimer;

	TWeakObjectPtr<AActor> AbilityTarget;
	TWeakObjectPtr<AAbilityRemnant> NearbyRemnant;
	FText UnlockMessage;
	float UnlockMessageUntil = 0.f;
	void EnsureAbilityDefinitions();
	void PersistAbilityProgress();
	AAbilityRemnant* FindNearbyRemnant() const;
	bool CanReachRemnant(const AAbilityRemnant* Remnant) const;
	FText GetAbsorptionPrompt() const;
	EPlayerAbilityType ResolveHUDAbility(EPlayerAbilityType Slot) const;
	void FinishAbsorption();
	void StartAbsorptionEffect();
	void UpdateAbsorptionEffect();
	void StopAbsorptionEffect(bool bImmediate = false);

	void CreateAbilityHUD();
	void RemoveAbilityHUD();
	const FSlateBrush* GetAbilityIcon(EPlayerAbilityType Slot) const;
	const FSlateBrush* GetAbilityIconForType(EPlayerAbilityType Type) const;
	bool IsAbilityIconAvailable(EPlayerAbilityType Type) const;
	bool HasAbilityMana(EPlayerAbilityType Type) const;
	float GetAbilityIconCooldown(EPlayerAbilityType Type) const;
	void BeginSpellSwitch(EPlayerAbilityType Previous, EPlayerAbilityType Next);
	double GetSpellSwitchPhase(double Now) const;
	TArray<FSpellSwitchIcon> GetSpellSwitchIcons() const;
	TSharedRef<SWidget> CreateAbilityOrb(EPlayerAbilityType Slot, float Diameter);
	TMap<EPlayerAbilityType, FSlateBrush> AbilityIconBrushes;
	UPROPERTY(Transient)
	TMap<EPlayerAbilityType, TObjectPtr<UMaterialInstanceDynamic>> AbilityIconMaterials;
	TArray<EPlayerAbilityType> SpellSwitchOrder;
	double SpellSwitchFrom = 0;
	double SpellSwitchTo = 0;
	double SpellSwitchStartedAt = 0;
	double SpellSwitchVisibleUntil = 0;
	TSharedPtr<SWidget> AbilityHUD;
	TWeakObjectPtr<ULocalPlayer> HUDPlayer;

	EPlayerAbilityType CurrentAbility = EPlayerAbilityType::None;

	TMap<EPlayerAbilityType, float> PlayerAbilityCooldowns;

	float GetRequiredMana(const FPlayerAbility& Ability) const;

	FTimerHandle CastTimerHandle;

	void FinishCurrentAbility();

	void ApplyAbilityEffectHeal();

	void ApplyAbilityEffectExecute();
	void ApplyAbilityEffectFireball();
	void ApplyAbilityEffectPoison();
	FVector GetAimPoint(float Range, AActor** AimActor = nullptr) const;
	bool ResolveGroundAim(float Range, FVector& GroundPoint, AActor*& AimActor) const;
	bool PrepareOffensiveAbility(EPlayerAbilityType Type);
	void BeginLeap();
	void LaunchLeap();
	void BeginLeapDive();
	void TickLeap(float DeltaSeconds);
	void StopLeap();
	void ApplyLeapImpact();
	FVector GetLeapLandingPoint() const;
	FVector GroundAim = FVector::ZeroVector;
	TWeakObjectPtr<AActor> AimTarget;
	bool bLeapActive = false;
	bool bLeapLaunched = false;
	bool bLeapDiving = false;
	bool bLeapWasAirborne = false;
	float LeapElapsed = 0.f;
	float LeapRetreatTime = 0.f;
	float LeapLaunchElapsed = 0.f;
	float LeapRiseTime = 0.f;
	float LeapDiveStartElapsed = 0.f;
	float GravityBeforeLeap = 1.f;
	float AirControlBeforeLeap = 0.f;
	float TickIntervalBeforeLeap = 0.2f;
	uint16 LeapRootMotionId = 0;
	struct FPoisonExposure { double NextDamageTime = 0; double LastContactTime = 0; float NextDamage = 0; };
	TMap<TWeakObjectPtr<AEnemyCharacter>, FPoisonExposure> PoisonExposure;

	void StopCastAnimation();
	void StartExecuteGlyph(float CastDuration);
	AGlyphDrawActor* SpawnCastGlyph(TSubclassOf<AGlyphDrawActor> GlyphClass, float CastDuration);
	void StartHealEffect();
	void StopHealEffect(bool bImmediate = false);
	void RestoreCastMovementSpeed();
	float WalkSpeedBeforeCast = 0.f;
	bool bCastMovementSlowed = false;
	void StartExecuteSlowdown();
	void EndExecuteSlowdown();
	void UpdateExecuteSlowdown(float RealDelta);
	void ResetExecuteSlowdown();
	float ExecuteCastElapsed = 0.f;
	float SlowElapsed = 0.f;
	float OriginalTimeScale = 1.f;
	float ReturnTimeScale = 1.f;
	float OriginalAnimRate = 1.f;
	float OriginalTickInterval = 0.2f;
	bool bExecuteSlowdown = false;
	bool bReturningTimeScale = false;

	UPROPERTY(EditAnywhere, meta = (AllowPrivateAccess = "true"))
	USoundBase* SoundSpellHeal;
	UPROPERTY(EditAnywhere, meta = (AllowPrivateAccess = "true"))
	USoundBase* SoundSpellExecute;
	UPROPERTY(EditAnywhere, meta = (AllowPrivateAccess = "true"))
	USoundBase* SoundSpellFireball;
	UPROPERTY(EditAnywhere, meta = (AllowPrivateAccess = "true"))
	USoundBase* SoundSpellAbsorb;
	UPROPERTY(EditAnywhere, meta = (AllowPrivateAccess = "true"))
	USoundBase* SoundSpellSlam;
	UPROPERTY(EditAnywhere, meta = (AllowPrivateAccess = "true"))
	USoundBase* SoundSpellPoison;
	UPROPERTY(EditAnywhere, meta = (AllowPrivateAccess = "true"))
	USoundBase* SoundCastInterrupted;
	UPROPERTY(Transient)
	UAudioComponent* CurrentCastSound;

};
