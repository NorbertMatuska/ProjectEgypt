#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PlayerAbility.h"

#include "PlayerAbilityComponent.generated.h"

class ASetCharacter;
class UPlayerManaComponent;
class UStaffCombatComponent;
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

	void UnlockAbility(EPlayerAbilityType Type);

	UFUNCTION(BlueprintPure, Category = "Abilities")
	bool IsAbilityUnlocked(EPlayerAbilityType Type) const;

	UFUNCTION(BlueprintPure, Category = "Abilities")
	bool CanActivateAbility(EPlayerAbilityType Type) const;

	UFUNCTION(BlueprintPure, Category = "Abilities")
	bool IsCasting() const;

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

	bool IsInvulnerable() const;

	void WriteState(FPlayerPersistentState& State) const;

	void ReadState(const FPlayerPersistentState& State);

protected:
	// Called when the game starts
	virtual void BeginPlay() override;

	UPROPERTY(EditDefaultsOnly, Category = "Abilities")
	TMap<EPlayerAbilityType, FPlayerAbility> Abilities;

	UPROPERTY(EditDefaultsOnly, Category = "Abilities")
	TSet<EPlayerAbilityType> StartingAbilities;

	UPROPERTY(VisibleInstanceOnly, Category = "Abilities")
	TSet<EPlayerAbilityType> UnlockedAbilities;

	UPROPERTY(EditDefaultsOnly, Category = "Abilities|Heal")
	float HealAmount = 30.f;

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

	EPlayerAbilityType CurrentAbility = EPlayerAbilityType::None;

	TMap<EPlayerAbilityType, float> PlayerAbilityCooldowns;

	float GetRequiredMana(const FPlayerAbility& Ability) const;

	FTimerHandle CastTimerHandle;

	void FinishCurrentAbility();

	void ApplyAbilityEffectHeal();

	void ApplyAbilityEffectExecute();

	void StopCastAnimation();

};
