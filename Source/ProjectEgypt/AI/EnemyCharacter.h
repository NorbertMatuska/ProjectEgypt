#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AI/EnemyAbility.h"
#include "EnemyCharacter.generated.h"

class UStaticMeshComponent;

//Base class for enemy
UCLASS()
class PROJECTEGYPT_API AEnemyCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AEnemyCharacter();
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

	// for the player's parry code: true while this enemy's ability is in its Active phase, so a parry right now counts
	// false when the enemy isn't attacking or isn't controlled by an AEnemyAIController
	UFUNCTION(BlueprintPure, Category = "AI|Combat")
	bool IsInParryWindow() const;

	// for the player's parry code: call this when the player parried this enemy, the current ability then won't hit
	// does nothing outside the parry window, so it's safe to call any time
	UFUNCTION(BlueprintCallable, Category = "AI|Combat")
	void NotifyParried();

protected:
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


};
