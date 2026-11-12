#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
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
};
