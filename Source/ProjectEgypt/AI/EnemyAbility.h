#pragma once

#include "CoreMinimal.h"
#include "EnemyAbility.generated.h"

class UAnimMontage;
class UNiagaraSystem;
class USoundBase;

UENUM(BlueprintType)
enum class EEnemyAbilityType : uint8
{
	Melee,
	LeapSlam,
	SkyLaser
};

// one thing an enemy can do to the player: a melee swing, a spell, a lunge...
// this only holds the settings, the runtime cooldown is tracked by whoever uses it (the controller)
// simple enemies have one of these, bosses can have many
USTRUCT(BlueprintType)
struct PROJECTEGYPT_API FEnemyAbility
{
	GENERATED_BODY()

	// name for logs and for telling abilities apart, e.g. "Swing" or "Fireball"
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability")
	FName AbilityName = TEXT("Attack");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability")
	EEnemyAbilityType AbilityType = EEnemyAbilityType::Melee;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability", meta = (ClampMin = "0.0"))
	float SelectionWeight = 1.f;

	// the ability can't be used if the player is closer than this (in cm), e.g. a spell that shouldn't be cast point blank
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability", meta = (ClampMin = "0.0"))
	float MinRange = 0.f;

	// the ability can't be used if the player is further away than this (in cm)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability", meta = (ClampMin = "0.0"))
	float MaxRange = 150.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability", meta = (ClampMin = "0.0"))
	float Damage = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability", meta = (ClampMin = "0.0", ClampMax = "180.0", Units = "deg"))
	float AttackHalfAngle = 60.f;

	// how long (in seconds) the enemy winds up before the ability lands
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability", meta = (ClampMin = "0.0"))
	float WindupTime = 0.3f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability", meta = (ClampMin = "0.0", Units = "s"))
	float UninterruptibleTimeBeforeImpact = 0.2f;

	// how long (in seconds) the swing/cast lasts after the windup, it is also the parry/dodge window
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability", meta = (ClampMin = "0.0"))
	float ActiveTime = 0.3f;

	// how long (in seconds) the recovery lasts after the active part, before the enemy goes back to chasing
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability", meta = (ClampMin = "0.0"))
	float RecoveryTime = 0.3f;

	// how long (in seconds) after finishing before this ability can be used again
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability", meta = (ClampMin = "0.0"))
	float Cooldown = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability")
	TObjectPtr<UAnimMontage> Montage = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability", meta = (ClampMin = "0.1"))
	float MontagePlayRate = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability|Combo", meta = (ClampMin = "1", ClampMax = "8"))
	int32 StrikeCount = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability|Combo", meta = (ClampMin = "0.0", Units = "s"))
	float FollowUpDelay = 0.08f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability|Combo", meta = (ClampMin = "0.1"))
	float FollowUpPlayRate = 1.75f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability|Combo")
	bool bAlternateHands = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability|Movement", meta = (ClampMin = "0.0", Units = "cm/s"))
	float WindupTrackingSpeed = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability|Movement", meta = (ClampMin = "0.0", Units = "cm"))
	float CommittedAdvanceDistance = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability|Leap", meta = (ClampMin = "0.0", Units = "cm"))
	float RetreatDistance = 180.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability|Leap", meta = (ClampMin = "0.05", Units = "s"))
	float RetreatDuration = 0.22f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability|Leap", meta = (ClampMin = "1.0", Units = "cm"))
	float LeapHeight = 160.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability|Leap", meta = (ClampMin = "0.1", Units = "s"))
	float LeapTravelTime = 0.45f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability|Leap", meta = (ClampMin = "1.0", Units = "cm"))
	float MaxLeapDistance = 650.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability|Area", meta = (ClampMin = "1.0", Units = "cm"))
	float ImpactRadius = 220.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability|Leap", meta = (ClampMin = "0.0", Units = "cm"))
	float ImpactHeight = 35.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability|Sky Laser", meta = (ClampMin = "100.0", Units = "cm", EditCondition = "AbilityType == EEnemyAbilityType::SkyLaser"))
	float LaserHeight = 1800.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability|Sky Laser", meta = (ClampMin = "0.05", Units = "s", EditCondition = "AbilityType == EEnemyAbilityType::SkyLaser"))
	float LaserDuration = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability|Sky Laser", meta = (ClampMin = "0.0", Units = "s", EditCondition = "AbilityType == EEnemyAbilityType::SkyLaser"))
	float LaserLockInTime = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability|Sky Laser", meta = (EditCondition = "AbilityType == EEnemyAbilityType::SkyLaser"))
	TObjectPtr<UNiagaraSystem> LaserEffect;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability|Audio")
	TObjectPtr<USoundBase> CastSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability|Sky Laser", meta = (ClampMin = "0.0", ClampMax = "1.0", EditCondition = "AbilityType == EEnemyAbilityType::SkyLaser"))
	float LaserCameraShakeScale = 0.45f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability|Sky Laser", meta = (ClampMin = "0.0", Units = "s", EditCondition = "AbilityType == EEnemyAbilityType::SkyLaser"))
	float LaserScorchLifetime = 10.f;

	float GetPlayRate() const { return FMath::Max(0.1f, MontagePlayRate); }
	float GetWindupDuration() const { return FMath::Max(0.f, WindupTime) / GetPlayRate(); }
	float GetActiveDuration() const { return FMath::Max(0.f, ActiveTime) / GetPlayRate(); }
	float GetRecoveryDuration() const { return FMath::Max(0.f, RecoveryTime) / GetPlayRate(); }
};
