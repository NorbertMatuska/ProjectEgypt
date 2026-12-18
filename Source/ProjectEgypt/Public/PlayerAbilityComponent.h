#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PlayerAbility.h"

#include "PlayerAbilityComponent.generated.h"

class ASetCharacter;
class UPlayerManaComponent;
class UStaffCombatComponent;
class ULocalPlayer;
class SWidget;
class APlayerFireballProjectile;
struct FPlayerPersistentState;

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

	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Heal")
	float HealAmount = 30.f;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Fireball")
	TSubclassOf<APlayerFireballProjectile> FireballProjectileClass;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Fireball", meta = (ClampMin = "0"))
	float FireballDamage = 40.f;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Fireball", meta = (ClampMin = "100", Units = "cm/s"))
	float FireballSpeed = 1600.f;
	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Fireball", meta = (ClampMin = "0"))
	float FireballGravityScale = 0.35f;

private:
	UPROPERTY(Transient)
	TObjectPtr<ASetCharacter> PlayerCharacter;

	UPROPERTY(Transient)
	TObjectPtr<UPlayerManaComponent> Mana;

	UPROPERTY(Transient)
	TObjectPtr<UStaffCombatComponent> StaffCombat;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> CastMontage;

	TWeakObjectPtr<AActor> AbilityTarget;

	void CreateAbilityHUD();
	void RemoveAbilityHUD();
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

	void StopCastAnimation();

	UPROPERTY(EditAnywhere, meta = (AllowPrivateAccess = "true"))
	USoundBase* SoundSpellHeal;
	UPROPERTY(EditAnywhere, meta = (AllowPrivateAccess = "true"))
	USoundBase* SoundSpellExecute;
	UPROPERTY(EditAnywhere, meta = (AllowPrivateAccess = "true"))
	USoundBase* SoundSpellFireball;

};
