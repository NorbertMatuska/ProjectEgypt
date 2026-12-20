#pragma once

#include "CoreMinimal.h"
#include "PlayerAbility.h"
#include "PlayerPersistentState.generated.h"

USTRUCT(BlueprintType)
struct FPlayerPersistentState
{
	GENERATED_BODY()	


	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player State")
	float Health = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player State")
	float Mana = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player State")
	TMap<EPlayerAbilityType, float> CooldownsRemaining;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player State")
	TSet<EPlayerAbilityType> UnlockedAbilities;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player State")
	EPlayerAbilityType SelectedOffensiveAbility = EPlayerAbilityType::Fireball;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player State")
	FSoftObjectPath Level;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player State")
	FTransform Transform;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player State")
	bool bHasTransform = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player State")
	bool bResetVitals = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player State")
	bool bArriveAtPortal = false;

};
