#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Perception/AIPerceptionTypes.h"
#include "EnemyAIController.generated.h"

class UAIPerceptionComponent;
class UAISenseConfig_Sight;

// the enemy's alert level
UENUM(BlueprintType)
enum class EEnemyAwareness : uint8
{
	Unaware,	// has never seen the player, or forgot about them
	Searching,	// lost sight, remembers the last known location
	Alerted		// player currently in sight
};

// fired whenever the awareness state changes
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnAwarenessChanged, EEnemyAwareness, NewState, AActor*, Target);

// see the player through Unreal's perception system and track how aware the enemy is of them
// AEnemyCharacter uses this as its AIControllerClass, so every enemy gets one automatically
UCLASS()
class PROJECTEGYPT_API AEnemyAIController : public AAIController
{
	GENERATED_BODY()

public:
	AEnemyAIController();

	// runs every frame, advances the state machine and draws debug visuals
	virtual void Tick(float DeltaSeconds) override;

	// readonly getters so Blueprints can query the AI's state.
	UFUNCTION(BlueprintPure, Category = "AI")
	EEnemyAwareness GetAwareness() const { return Awareness; }

	UFUNCTION(BlueprintPure, Category = "AI")
	AActor* GetTargetActor() const { return TargetActor.Get(); }

	UFUNCTION(BlueprintPure, Category = "AI")
	FVector GetLastKnownTargetLocation() const { return LastKnownTargetLocation; }

	UPROPERTY(BlueprintAssignable, Category = "AI")
	FOnAwarenessChanged OnAwarenessChanged;

protected:
	// called when this controller takes control of a pawn
	virtual void OnPossess(APawn* InPawn) override;

	// callback from the perception component whenever an actor enters or leaves our sight
	UFUNCTION()
	void HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus);

	// single place where the state changes
	void SetAwareness(EEnemyAwareness NewAwareness);

	// the sight sense settings, the perception component itself is inherited from AAIController
	UPROPERTY(VisibleAnywhere, Category = "AI")
	TObjectPtr<UAISenseConfig_Sight> SightConfig;

	// how far (in cm) the enemy can spot the player.
	UPROPERTY(EditDefaultsOnly, Category = "AI|Sight")
	float SightRadius = 1500.f;

	// must be larger than SightRadius, prevents flickering at the edge of vision.
	UPROPERTY(EditDefaultsOnly, Category = "AI|Sight")
	float LoseSightRadius = 2000.f;

	// half of the angle of the vision cone, in degrees.
	UPROPERTY(EditDefaultsOnly, Category = "AI|Sight")
	float PeripheralVisionHalfAngle = 60.f;

	// how long the enemy keeps searching after losing sight before giving up.
	UPROPERTY(EditDefaultsOnly, Category = "AI|Sight")
	float ForgetTime = 5.f;

	// toggle the vision cone / last-known-location sphere, only exists in non-shipping builds.
	UPROPERTY(EditDefaultsOnly, Category = "AI|Debug")
	bool bDrawDebug = true;

private:
	EEnemyAwareness Awareness = EEnemyAwareness::Unaware;

	// weak pointer so we don't keep the player alive if they get destroyed, e.g. on death/respawn.
	TWeakObjectPtr<AActor> TargetActor;

	// where we last saw the player. updated every frame while Alerted, frozen once we lose sight.
	FVector LastKnownTargetLocation = FVector::ZeroVector;

	// timer for the Searching state, once it reaches ForgetTime enemys state goes back to Unaware.
	float TimeSinceLostSight = 0.f;
};
