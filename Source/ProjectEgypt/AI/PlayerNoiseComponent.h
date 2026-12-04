#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PlayerNoiseComponent.generated.h"


UCLASS( ClassGroup=(AI), meta=(BlueprintSpawnableComponent) )
class PROJECTEGYPT_API UPlayerNoiseComponent : public UActorComponent
{
	GENERATED_BODY()

public:	
	// Sets default values for this component's properties
	UPlayerNoiseComponent();

	void MakeNoiseEvent(float Loudness, FName Tag);

protected:
	// Called when the game starts
	virtual void BeginPlay() override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Noises")
	float FootstepInterval = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Noises")
	float MinNoiseSpeed = 50.f;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Noises")
	float WalkLoudness = 0.4f;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Noises")
	float SprintLoudness = 0.9f;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Noises")
	float LandLoudness = 1.f;

private:
	UFUNCTION(Category = "Noises")
	void HandleLanded(const FHitResult& Hit);

	float TimeUntilNextStep = 0.f;

public:	
	// Called every frame
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

		
};
