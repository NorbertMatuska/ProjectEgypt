#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PlayerAbility.h"
#include "PlayerAbilityComponent.generated.h"

class ASetCharacter;
class UPlayerManaComponent;
class UStaffCombatComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnAbilityUnlockedSignature, EPlayerAbilityType, Type);

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class PROJECTEGYPT_API UPlayerAbilityComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	// Sets default values for this component's properties
	UPlayerAbilityComponent();

	bool IsAbilityUnlocked(EPlayerAbilityType Type) const;

	void UnlockAbility(EPlayerAbilityType Type);

	UPROPERTY(BlueprintAssignable, Category = "Abilities")
	FOnAbilityUnlockedSignature OnAbilityUnlocked;

	UFUNCTION(BlueprintCallable, Category = "Abilities")
	void TryActivateAbility(EPlayerAbilityType Type);

	void CancelCurrentAbility();

	void InterruptCurrentAbility();

	bool IsCasting() const;

	bool IsInvulnerable() const;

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

	bool CanActivateAbility(EPlayerAbilityType Type) const;

	EPlayerAbilityType CurrentAbility = EPlayerAbilityType::None;

	TMap<EPlayerAbilityType, float> PlayerAbilityCooldowns;

	float GetRequiredMana(const FPlayerAbility& Ability) const;

	FTimerHandle CastTimerHandle;

	void FinishCurrentAbility();

	void ApplyAbilityEffectHeal();

	void ApplyAbilityEffectExecute();

	void StopCastAnimation();

};
