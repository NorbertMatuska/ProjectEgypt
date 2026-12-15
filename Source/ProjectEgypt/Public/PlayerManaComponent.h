#pragma once

#include "CoreMinimal.h"
#include "ResourceComponent.h"
#include "StaffCombatComponent.h"
#include "PlayerManaComponent.generated.h"

class ASetCharacter;


 // The player's mana. It is gained from staff hits and parries, and regens up to a low floor.
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class PROJECTEGYPT_API UPlayerManaComponent : public UResourceComponent
{
	GENERATED_BODY()

public:
	UPlayerManaComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	//amount of mana replenished, when player successfully hits the enemy
	UPROPERTY(EditDefaultsOnly, Category = "Mana|Gain", meta = (ClampMin = "0.0"))
	float ManaPerHit = 5.f;

	//amount of mana replenished, when player guards the enemy hit
	UPROPERTY(EditDefaultsOnly, Category = "Mana|Gain", meta = (ClampMin = "0.0"))
	float ManaPerGuard = 0.f;

	//amount of mana replenished, when player perfectly parries enemy hit
	UPROPERTY(EditDefaultsOnly, Category = "Mana|Gain", meta = (ClampMin = "0.0"))
	float ManaPerPerfectParry = 15.f;

	//threshold till which mana naturally regenerates
	UPROPERTY(EditDefaultsOnly, Category = "Mana|Regen", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ManaRegenFloorFraction = 0.1f;

	//mana regeneration rate per second
	UPROPERTY(EditDefaultsOnly, Category = "Mana|Regen", meta = (ClampMin = "0.0"))
	float ManaRegenPerSecond = 1.f;

private:
	UFUNCTION()
	void HandleStaffHit(AActor* Target, int32 ComboHit, float Damage);

	UFUNCTION()
	void HandleDefenseResolved(EStaffDefenseResult Result, AActor* Attacker);

	UPROPERTY(Transient)
	TObjectPtr<ASetCharacter> PlayerCharacter;

	UPROPERTY(Transient)
	TObjectPtr<UStaffCombatComponent> StaffCombat;
};
