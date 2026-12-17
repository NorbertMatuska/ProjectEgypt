#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LevelPortal.generated.h"

class UBoxComponent;
class UStaticMeshComponent;

UCLASS()
class PROJECTEGYPT_API ALevelPortal : public AActor
{
	GENERATED_BODY()

public:
	// Sets default values for this actor's properties
	ALevelPortal();

	UPROPERTY(VisibleAnywhere, Category = "LevelPortal")
	UBoxComponent* TriggerBox;

	UPROPERTY(VisibleAnywhere, Category = "LevelPortal")
	UStaticMeshComponent* PortalMesh;

	UPROPERTY(EditAnywhere, Category = "LevelPortal")
	TSoftObjectPtr<UWorld> TargetLevel;

	UFUNCTION()
	void OnTriggerBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;

private:
	bool bIsTransitioning = false;
};