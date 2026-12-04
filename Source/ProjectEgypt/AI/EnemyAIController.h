#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Perception/AIPerceptionTypes.h"
#include "AI/EnemyAbility.h"
#include "EnemyAIController.generated.h"

class UAIPerceptionComponent;
class UAISenseConfig_Sight;
class UAISenseConfig_Hearing;
struct FEnemyAbility;

// the enemy's alert level
UENUM(BlueprintType)
enum class EEnemyAwareness : uint8
{
	Unaware,	// has never seen the player, or forgot about them
	Searching,	// lost sight, remembers the last known location
	Alerted,	// player currently in sight
	Attacking,	// currently attacking player
	Staggered
};

UENUM()
enum class EAbilityPhase : uint8
{
	None,
	Windup,
	Active,
	Recovery,
	Retreat,
	Rising,
	Leaping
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

	UFUNCTION(BlueprintPure, Category = "AI|Combat")
	bool IsInParryWindow() const;

	UFUNCTION(BlueprintCallable, Category = "AI|Combat")
	void NotifyParried();

	void StopForDeath();
	bool TryStartHitReaction(float Duration);
	void NotifyDamagedBy(AActor* Attacker);

	UFUNCTION(BlueprintPure, Category = "AI|Combat")
	bool IsAttackCommitted() const;

	UFUNCTION(BlueprintPure, Category = "AI|Combat")
	bool IsComboContinuing() const;

protected:
	// called when this controller takes control of a pawn
	virtual void OnPossess(APawn* InPawn) override;

	// called by the path following component when a MoveTo finishes, succeeds, fails or gets aborted
	virtual void OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result) override;

	// callback from the perception component whenever an actor enters or leaves our sight
	UFUNCTION()
	void HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus);

	void HandleHeardNoise(AActor* Actor, const FAIStimulus& Stimulus);

	// single place where the state changes
	void SetAwareness(EEnemyAwareness NewAwareness);

	// kicks off the movement that belongs to the state we just entered
	void EnterAwarenessState(EEnemyAwareness NewAwareness);

	// sets MaxWalkSpeed on the possessed character, does nothing if the pawn isn't a character
	void SetMovementSpeed(float Speed);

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

	// the hearing sense settings
	UPROPERTY(VisibleAnywhere, Category = "AI")
	TObjectPtr<UAISenseConfig_Hearing> HearingConfig;

	// how far (in cm) the enemy can hear the player
	UPROPERTY(EditDefaultsOnly, Category = "AI|Hearing") 
	float HearingRange = 1200.f;

	//how long (in seconds) does enemy remember hearing a noise
	UPROPERTY(EditDefaultsOnly, Category = "AI|Hearing")
	float HearingMaxAge = 2.f;

	// walk speed while chasing the player, below the player's walk speed (500) so the player can slowly get away, sprinting (750) loses it fast
	UPROPERTY(EditDefaultsOnly, Category = "AI|Movement")
	float ChaseSpeed = 400.f;

	// walk speed while walking to the last known location, slower so it reads as cautious
	UPROPERTY(EditDefaultsOnly, Category = "AI|Movement")
	float SearchSpeed = 250.f;

	// patrol speed while patroling between the patrol points
	UPROPERTY(EditDefaultsOnly, Category = "AI|Movement")
	float PatrolSpeed = 200.f;

	// how close (in cm) the enemy gets to the player before it stops chasing
	// TODO: make this the attack range
	UPROPERTY(EditDefaultsOnly, Category = "AI|Movement")
	float ChaseAcceptanceRadius = 50.f;

	// how close (in cm) the enemy gets to a patrol point before it counts as arrived
	UPROPERTY(EditDefaultsOnly, Category = "AI|Movement")
	float PatrolAcceptanceRadius = 50.f;

	// how often (in seconds) the enemy turns to look in a new direction while searching
	UPROPERTY(EditDefaultsOnly, Category = "AI|Search")
	float LookAroundInterval = 1.5f;

	// how long (in seconds) the enemy waits at each patrol point before walking to the next one
	UPROPERTY(EditDefaultsOnly, Category = "AI|Patrol")
	float PatrolWaitTime = 2.f;

	// toggle the vision cone / last-known-location sphere, only exists in non-shipping builds.
	UPROPERTY(EditDefaultsOnly, Category = "AI|Debug")
	bool bDrawDebug = true;

	// testing only: parry every ability automatically as soon as its Active phase starts,
	// so the parried branch can be tested without the player's parry code
	UPROPERTY(EditAnywhere, Category = "AI|Debug")
	bool bDebugAutoParry = false;

	// walks to the current patrol point, stands still if there are none or it's invalid
	void MoveToCurrentPatrolPoint();

	// chooses among abilities that are in range and off cooldown
	int32 FindUsableAbility(float DistanceToTarget) const;

	// the ability being used right now, nullptr if none (or the pawn isn't an AEnemyCharacter)
	const FEnemyAbility* GetCurrentAbility() const;

private:
	friend class FEnemyMeleeTest;
	friend class FEnemyHitReactionTest;
	friend class FEnemyReactionAnimationTest;
	friend class FEnemyChaseTest;
	friend class FEnemyAttackMovementTest;
	friend class FEnemyComboTest;
	friend class FEnemyVariantTest;
	friend class FEnemyLeapTest;
	friend class FEnemyAbilitySelectionTest;
	int32 SelectWeightedAbility(float DistanceToTarget, float SelectionFraction) const;
	void BeginLeapAttack(const FEnemyAbility& Ability);
	void BeginLeapRise(const FEnemyAbility& Ability);
	void BeginLeapTravel(const FEnemyAbility& Ability);
	void TickLeapAttack(float DeltaSeconds, const FEnemyAbility& Ability);
	void FinishLeapAttack(const FEnemyAbility& Ability, bool bApplyImpact);
	FVector LeapLandingLocation = FVector::ZeroVector;
	bool bLeapInProgress = false;
	const FEnemyAbility* GetAbilityDefinition() const;
	bool HasFollowUpStrike() const;
	void BeginAbilityStrike();
	float GetStrikeRecoveryTime() const;
	void StartAttackMovement(const FEnemyAbility& Ability);
	void UpdateAttackMovement(float DeltaSeconds, const FEnemyAbility& Ability);
	void StopAttackMovement();
	uint16 AttackRootMotionSourceID = 0;
	bool bAttackDirectionCommitted = false;
	FVector CommittedAttackDirection = FVector::ZeroVector;
	FVector PreviousAttackLocation = FVector::ZeroVector;
	float CommittedDistanceMoved = 0.f;
	FAIMoveRequest BuildChaseMoveRequest(AActor* Target) const;
	void ChaseTarget();

	EEnemyAwareness AwarenessAfterHitReaction = EEnemyAwareness::Unaware;
	float HitReactionTimeRemaining = 0.f;

	EEnemyAwareness Awareness = EEnemyAwareness::Unaware;

	// weak pointer so we don't keep the player alive if they get destroyed, e.g. on death/respawn.
	TWeakObjectPtr<AActor> TargetActor;

	// where we last saw the player. updated every frame while Alerted, frozen once we lose sight.
	FVector LastKnownTargetLocation = FVector::ZeroVector;

	// timer for the Searching state, starts once the enemy reaches the last known location.
	// once it reaches ForgetTime enemys state goes back to Unaware.
	float TimeSinceLostSight = 0.f;

	// true once the enemy reached the last known location (or couldn't path there) and is looking around
	bool bAtSearchLocation = false;

	// countdown until the enemy picks a new direction to look at while searching
	float TimeUntilNextLook = 0.f;

	// index of the current patrol point that the enemy is heading to
	int32 CurrentPatrolIndex = 0;

	// countdown while waiting at a patrol point, the enemy walks to the next point once it reaches 0
	float TimeUntilNextPatrolMove = 0.f;

	// true while the enemy stands at a patrol point, Tick only counts the wait down while this is set
	bool bWaitingAtPatrolPoint = false;

	// which part of the current ability we're in (Windup -> Active -> Recovery), None when not attacking
	EAbilityPhase AbilityPhase = EAbilityPhase::None;

	// countdown (in seconds) until the current phase ends, set from the ability's WindupTime/ActiveTime/RecoveryTime
	float PhaseTimeRemaining = 0.f;

	// index into the pawn's GetAbilities() of the ability being used, INDEX_NONE when not attacking
	int32 CurrentAbilityIndex = INDEX_NONE;

	// remaining cooldown per ability, same order as the pawn's GetAbilities(), 0 = ready. sized in OnPossess
	TArray<float> AbilityCooldowns;

	// set by NotifyParried during the Active phase, checked when Active ends to skip the hit. reset when a new ability starts
	bool bWasParried = false;
	int32 CurrentStrikeIndex = 0;

	UPROPERTY(Transient)
	FEnemyAbility FollowUpAbility;
};
