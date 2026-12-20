#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/ArrowComponent.h"
#include "LevelPortal.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class ASetCharacter;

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

	// the level loads once the screen is fully black, which hides the loading lag
	UPROPERTY(EditAnywhere, Category = "LevelPortal", meta = (ClampMin = "0.05", Units = "s"))
	float FadeOutTime = 0.5f;

	UPROPERTY(VisibleAnywhere)
	UArrowComponent* ArrivalPoint;

	UFUNCTION()
	void OnTriggerBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;

private:
	void OpenTargetLevel();

	FTimerHandle FadeTimerHandle;
	TWeakObjectPtr<ASetCharacter> TravellingPlayer;
	bool bIsTransitioning = false;
};