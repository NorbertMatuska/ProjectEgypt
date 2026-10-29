#include "AI/EnemyAIController.h"
#include "ProjectEgypt.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Sight.h"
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
		if (const AActor* Target = TargetActor.Get())
		{
			LastKnownTargetLocation = Target->GetActorLocation();
			SetFocus(TargetActor.Get());
		}
		break;

	case EEnemyAwareness::Searching:
		// count how long the player has been out of sight, after the ForgetTime enemy gives up and forgets them
		TimeSinceLostSight += DeltaSeconds;
		if (TimeSinceLostSight >= ForgetTime)
		{
			TargetActor.Reset();
			SetAwareness(EEnemyAwareness::Unaware);
		}
		break;

	default:
		// Unaware: nothing to do, we just wait for the perception callback.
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

	// log for debugging (filter the Output Log by LogProjectEgyptAI), then notify any Blueprint listeners
	UE_LOG(LogProjectEgyptAI, Log, TEXT("%s awareness -> %s"), *GetNameSafe(GetPawn()), *UEnum::GetValueAsString(Awareness));
	OnAwarenessChanged.Broadcast(Awareness, TargetActor.Get());
}
