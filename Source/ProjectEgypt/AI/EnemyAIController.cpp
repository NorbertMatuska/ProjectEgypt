#include "AI/EnemyAIController.h"
#include "AI/EnemyCharacter.h"
#include "ProjectEgypt.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Sight.h"
#include "Navigation/PathFollowingComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "DrawDebugHelpers.h"

AEnemyAIController::AEnemyAIController()
{
	PrimaryActorTick.bCanEverTick = true;

	// perception component and a sight config 
	PerceptionComponent = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("PerceptionComponent"));
	SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("SightConfig"));

	// initial values from the defaults
	SightConfig->SightRadius = SightRadius;
	SightConfig->LoseSightRadius = LoseSightRadius;
	SightConfig->PeripheralVisionAngleDegrees = PeripheralVisionHalfAngle;


	SightConfig->SetMaxAge(ForgetTime); // how long a perceived stimulus stays remembered

	SightConfig->DetectionByAffiliation.bDetectEnemies = true;
	SightConfig->DetectionByAffiliation.bDetectNeutrals = true;
	SightConfig->DetectionByAffiliation.bDetectFriendlies = true;

	// register sight with the perception component and make it the primary sense
	PerceptionComponent->ConfigureSense(*SightConfig);
	PerceptionComponent->SetDominantSense(SightConfig->GetSenseImplementation());
}

void AEnemyAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	// push the final values into the sight config
	SightConfig->SightRadius = SightRadius;
	SightConfig->LoseSightRadius = FMath::Max(LoseSightRadius, SightRadius);
	SightConfig->PeripheralVisionAngleDegrees = PeripheralVisionHalfAngle;
	SightConfig->SetMaxAge(ForgetTime);
	PerceptionComponent->ConfigureSense(*SightConfig);

	// listen for events when something entered/left enemys sight
	// AddUnique so re-possessing the same pawn doesn't bind the handler twice
	PerceptionComponent->OnTargetPerceptionUpdated.AddUniqueDynamic(this, &AEnemyAIController::HandleTargetPerceptionUpdated);
	EnterAwarenessState(Awareness);
}

void AEnemyAIController::HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus)
{
	// ignore anything that isn't the player
	const APawn* SensedPawn = Cast<APawn>(Actor);
	if (!SensedPawn || !SensedPawn->IsPlayerControlled())
	{
		return;
	}

	if (Stimulus.WasSuccessfullySensed())
	{
		// player just came into view, lock onto them and reset the search timer
		TargetActor = Actor;
		LastKnownTargetLocation = Stimulus.StimulusLocation;
		TimeSinceLostSight = 0.f;
		SetAwareness(EEnemyAwareness::Alerted);
	}
	else if (TargetActor == Actor)
	{
		// player that was tracked left view. StimulusLocation is where they were last seen, start searching there
		LastKnownTargetLocation = Stimulus.StimulusLocation;
		SetAwareness(EEnemyAwareness::Searching);
	}
}

void AEnemyAIController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// transitions into alerted/searching come from the perception callback
	// tick only handles what needs to happen continuously, plus the timeout back to unaware
	switch (Awareness)
	{
	case EEnemyAwareness::Alerted:
		// while we can see the player, keep their location fresh and keep the pawn facing them
		// SetFocus works together with bUseControllerDesiredRotation on the character to turn it
		if (AActor* Target = TargetActor.Get())
		{
			LastKnownTargetLocation = Target->GetActorLocation();
			SetFocus(Target);

			// MoveToActor finishes once we're within the acceptance radius,
			// so if the player stepped away again we have to start a new chase
			if (GetMoveStatus() == EPathFollowingStatus::Idle && GetPawn()
				&& FVector::Dist(GetPawn()->GetActorLocation(), LastKnownTargetLocation) > ChaseAcceptanceRadius)
			{
				MoveToActor(Target, ChaseAcceptanceRadius);
			}
		}
		break;

	case EEnemyAwareness::Searching:
		if (!bAtSearchLocation)
		{
			// still walking there, there is no focus so face the next point on the path
			// otherwise bUseControllerDesiredRotation would keep the pawn looking where the player vanished
			SetFocalPoint(GetPathFollowingComponent()->GetCurrentTargetLocation());
			break;
		}

		// at the last known location, look around in random directions every LookAroundInterval
		TimeUntilNextLook -= DeltaSeconds;
		if (TimeUntilNextLook <= 0.f && GetPawn())
		{
			const FVector LookDirection = FRotator(0.f, FMath::FRandRange(-180.f, 180.f), 0.f).Vector();
			SetFocalPoint(GetPawn()->GetActorLocation() + LookDirection * 500.f);
			TimeUntilNextLook = LookAroundInterval;
		}

		// count how long we've been searching, after the ForgetTime enemy gives up and forgets them
		TimeSinceLostSight += DeltaSeconds;
		if (TimeSinceLostSight >= ForgetTime)
		{
			TargetActor.Reset();
			SetAwareness(EEnemyAwareness::Unaware);
		}
		break;

	case EEnemyAwareness::Unaware:
		// waiting at a patrol point, count down then walk to the next one
		// walking itself needs nothing here, OnMoveCompleted starts the wait on arrival
		if (bWaitingAtPatrolPoint)
		{
			TimeUntilNextPatrolMove -= DeltaSeconds;
			if (TimeUntilNextPatrolMove <= 0.f) 
			{
				bWaitingAtPatrolPoint = false;
				MoveToCurrentPatrolPoint();
			}
		}		
		break;
	}

	// debug visuals, compiled out of shipping builds.
	// The cone shows the field of view, colored by state: green = Unaware, yellow = Searching, red = Alerted.
#if ENABLE_DRAW_DEBUG
	if (bDrawDebug && GetPawn())
	{
		const FColor Color = Awareness == EEnemyAwareness::Alerted ? FColor::Red
			: Awareness == EEnemyAwareness::Searching ? FColor::Yellow
			: FColor::Green;

		// DrawDebugCone expects angles in radians, our property is in degrees.
		const FVector Origin = GetPawn()->GetActorLocation();
		DrawDebugCone(GetWorld(), Origin, GetPawn()->GetActorForwardVector(), SightRadius,
			FMath::DegreesToRadians(PeripheralVisionHalfAngle), FMath::DegreesToRadians(PeripheralVisionHalfAngle),
			16, Color, false, -1.f, 0, 1.f);

		// Small sphere marking where the enemy thinks the player is (or was).
		if (Awareness != EEnemyAwareness::Unaware)
		{
			DrawDebugSphere(GetWorld(), LastKnownTargetLocation, 30.f, 12, Color);
		}
	}
#endif
}

void AEnemyAIController::SetAwareness(EEnemyAwareness NewAwareness)
{
	// ignore "changes" to the same state so we don't spam the log or the event
	if (Awareness == NewAwareness)
	{
		return;
	}

	Awareness = NewAwareness;

	// only stare at the player while we can actually see them
	if (Awareness != EEnemyAwareness::Alerted)
	{
		ClearFocus(EAIFocusPriority::Gameplay);
	}

	EnterAwarenessState(Awareness);

	// log for debugging (filter the Output Log by LogProjectEgyptAI), then notify any Blueprint listeners
	UE_LOG(LogProjectEgyptAI, Log, TEXT("%s awareness -> %s"), *GetNameSafe(GetPawn()), *UEnum::GetValueAsString(Awareness));
	OnAwarenessChanged.Broadcast(Awareness, TargetActor.Get());
}

void AEnemyAIController::EnterAwarenessState(EEnemyAwareness NewAwareness)
{
	switch (NewAwareness)
	{
	case EEnemyAwareness::Alerted:
		// run at the player, the path following keeps updating the goal as the player moves
		SetMovementSpeed(ChaseSpeed);
		if (AActor* Target = TargetActor.Get())
		{
			MoveToActor(Target, ChaseAcceptanceRadius);
		}
		break;

	case EEnemyAwareness::Searching:
	{
		// walk to where the player was last seen, the forget timer only starts once we get there
		SetMovementSpeed(SearchSpeed);
		bAtSearchLocation = false;
		TimeSinceLostSight = 0.f;
		TimeUntilNextLook = 0.f;

		// this aborts the chase move, OnMoveCompleted ignores that abort
		// if there is no path (e.g. player was on a ledge) just search from where we are
		const EPathFollowingRequestResult::Type Result = MoveToLocation(LastKnownTargetLocation, 50.f);
		if (Result != EPathFollowingRequestResult::RequestSuccessful)
		{
			bAtSearchLocation = true;
		}
		break;
	}

	case EEnemyAwareness::Unaware:
		// Unaware: patrol between points, if any exist, otherwise stand still
		bWaitingAtPatrolPoint = false;
		MoveToCurrentPatrolPoint();
		break;
	}
}

void AEnemyAIController::OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result)
{
	Super::OnMoveCompleted(RequestID, Result);

	// aborted moves are ones we replaced ourselves (new state, new MoveTo), they don't mean we arrived
	if (Awareness == EEnemyAwareness::Searching && Result.Code != EPathFollowingResult::Aborted)
	{
		// reached the spot, or got blocked on the way, either way start looking around from here
		bAtSearchLocation = true;
	}
	else if (Awareness == EEnemyAwareness::Unaware && Result.Code != EPathFollowingResult::Aborted) 
	{
		CurrentPatrolIndex++;
		TimeUntilNextPatrolMove = PatrolWaitTime;
		bWaitingAtPatrolPoint = true;
	}
}

void AEnemyAIController::SetMovementSpeed(float Speed)
{
	if (const ACharacter* PossessedCharacter = GetCharacter())
	{
		PossessedCharacter->GetCharacterMovement()->MaxWalkSpeed = Speed;
	}
}

void AEnemyAIController::MoveToCurrentPatrolPoint()
{
	if (const AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(GetPawn()))
	{
		const auto& Points = Enemy->GetPatrolPoints();
		if (Points.Num() == 0) {
			StopMovement();
			return;
		}
		if (!Points.IsValidIndex(CurrentPatrolIndex)) 
		{ 
			CurrentPatrolIndex = 0; 
		}
		AActor* Point = Points[CurrentPatrolIndex];
		if (!Point) 
		{
			StopMovement();
			return;
		}
		SetMovementSpeed(PatrolSpeed);
		MoveToActor(Point, PatrolAcceptanceRadius);
	}
}

