#pragma once

#include "CoreMinimal.h"
#include "PlayerAbility.generated.h"

class UAnimSequenceBase;

UENUM(BlueprintType)
enum class EPlayerAbilityType : uint8
{
	None,
	Heal,
	Execute,
	Fireball,
	JumpSlam,
	SkyLaser,
	PoisonSpit,
	Absorb
};

USTRUCT(BlueprintType)
struct FPlayerAbility
{
	GENERATED_BODY()


	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability", meta = (EditCondition = "!bRequiresFullMana"))
	float ManaCost = 35.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability")
	float CastDuration = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability")
	bool bRequiresLockOnTarget = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability")
	bool bRequiresFullMana = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability")
	bool bIsInterruptible = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability")
	float Cooldown = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability")
	bool bIsInvulnerable = false;

	//at 0.f it doesnt have any range restriction
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability")
	float MaxRange = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability")
	TObjectPtr<UAnimSequenceBase> CastAnimation;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability")
	TObjectPtr<USoundBase> CastSound;

};
