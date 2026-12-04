#include "AI/EnemyAIController.h"
#include "AI/EnemyCharacter.h"
#include "SetCharacter.h"
#include "ProjectEgypt.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Sight.h"
#include "Perception/AISenseConfig_Hearing.h"
#include "Perception/AISense_Hearing.h"
#include "Navigation/PathFollowingComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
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

	//hearing config
	HearingConfig = CreateDefaultSubobject<UAISenseConfig_Hearing>(TEXT("HearingConfig"));

	HearingConfig->HearingRange = HearingRange;
	HearingConfig->SetMaxAge(HearingMaxAge);

	HearingConfig->DetectionByAffiliation.bDetectEnemies = true;
	HearingConfig->DetectionByAffiliation.bDetectNeutrals = true;
	HearingConfig->DetectionByAffiliation.bDetectFriendlies = true;

	//register hearing with the perception component
	PerceptionComponent->ConfigureSense(*HearingConfig);
}

void AEnemyAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	const AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(GetPawn());

	if (Enemy) 
	{
		AbilityCooldowns.Init(0.f, Enemy->GetAbilities().Num());
	}

	// push the final values into the sight config
	SightConfig->SightRadius = SightRadius;
	SightConfig->LoseSightRadius = FMath::Max(LoseSightRadius, SightRadius);
	SightConfig->PeripheralVisionAngleDegrees = PeripheralVisionHalfAngle;
	SightConfig->SetMaxAge(ForgetTime);
	PerceptionComponent->ConfigureSense(*SightConfig);

	//push the final values into the hearing config
	HearingConfig->HearingRange = HearingRange;
	HearingConfig->SetMaxAge(HearingMaxAge);
	PerceptionComponent->ConfigureSense(*HearingConfig);

	// listen for events when something entered/left enemys sight
	// AddUnique so re-possessing the same pawn doesn't bind the handler twice
	PerceptionComponent->OnTargetPerceptionUpdated.AddUniqueDynamic(this, &AEnemyAIController::HandleTargetPerceptionUpdated);
	EnterAwarenessState(Awareness);
}

void AEnemyAIController::HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus)
{
	const AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(GetPawn());
	const ASetCharacter* Player = Cast<ASetCharacter>(Actor);
	if (!Enemy || Enemy->IsDead() || (Player && Player->IsDead()))
	{
		return;
	}
	// ignore anything that isn't the player
	const APawn* SensedPawn = Cast<APawn>(Actor);
	if (!SensedPawn || !SensedPawn->IsPlayerControlled())
	{
		return;
	}

	const bool bIsHearing = Stimulus.Type == UAISense::GetSenseID<UAISense_Hearing>();

	if (bIsHearing) {
		HandleHeardNoise(Actor, Stimulus);
		return;
	}

	if (Stimulus.WasSuccessfullySensed())
	{
		// player just came into view, lock onto them and reset the search timer
		TargetActor = Actor;
		LastKnownTargetLocation = Stimulus.StimulusLocation;
		TimeSinceLostSight = 0.f;
		if (Awareness == EEnemyAwareness::Staggered)
		{
			AwarenessAfterHitReaction = EEnemyAwareness::Alerted;
		}
		else
		{
			SetAwareness(EEnemyAwareness::Alerted);
		}
	}
	else if (TargetActor == Actor)
	{
		// player that was tracked left view. StimulusLocation is where they were last seen, start searching there
		LastKnownTargetLocation = Stimulus.StimulusLocation;
		if (Awareness == EEnemyAwareness::Staggered)
		{
			AwarenessAfterHitReaction = EEnemyAwareness::Searching;
		}
		else
		{
			SetAwareness(EEnemyAwareness::Searching);
		}
	}
}

void AEnemyAIController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const AEnemyCharacter* ControlledEnemy = Cast<AEnemyCharacter>(GetPawn());
	if (!ControlledEnemy || ControlledEnemy->IsDead())
	{
		return;
	}
	if (const ASetCharacter* Player = Cast<ASetCharacter>(TargetActor.Get()); Player && Player->IsDead())
	{
		TargetActor.Reset();
		if (Awareness == EEnemyAwareness::Staggered)
		{
			AwarenessAfterHitReaction = EEnemyAwareness::Unaware;
		}
		else
		{
			StopMovement();
			SetAwareness(EEnemyAwareness::Unaware);
			return;
		}
	}

	for (float& Cooldown : AbilityCooldowns)
	{
		Cooldown =  FMath::Max(0.f, Cooldown - DeltaSeconds);
	}

	// transitions into alerted/searching come from the perception callback
	// tick only handles what needs to happen continuously, plus the timeout back to unaware
	switch (Awareness)
	{
	case EEnemyAwareness::Staggered:
		HitReactionTimeRemaining -= DeltaSeconds;
		if (HitReactionTimeRemaining <= 0.f)
		{
			SetAwareness(AwarenessAfterHitReaction);
		}
		break;

	case EEnemyAwareness::Alerted:
		// while we can see the player, keep their location fresh and keep the pawn facing them
		// SetFocus works together with bUseControllerDesiredRotation on the character to turn it
		if (AActor* Target = TargetActor.Get())
		{
			LastKnownTargetLocation = Target->GetActorLocation();
			SetFocus(Target);

			float DistanceFromPlayer = FVector::Dist(GetPawn()->GetActorLocation(), LastKnownTargetLocation);

			CurrentAbilityIndex = FindUsableAbility(DistanceFromPlayer);
			if (CurrentAbilityIndex != INDEX_NONE)
			{
				SetAwareness(EEnemyAwareness::Attacking);
				break;
			}
			// MoveToActor finishes once we're within the acceptance radius,
			// so if the player stepped away again we have to start a new chase
			if (GetMoveStatus() == EPathFollowingStatus::Idle && GetPawn())
			{
				ChaseTarget();
			}
		}
		break;

	case EEnemyAwareness::Attacking:
		{
			const FEnemyAbility* Ability = GetCurrentAbility();
			if (!Ability)
			{
				SetAwareness(EEnemyAwareness::Alerted);
				break;
			}
			UpdateAttackMovement(DeltaSeconds, *Ability);

			switch (AbilityPhase) {
				case EAbilityPhase::Windup:
					{
						PhaseTimeRemaining -= DeltaSeconds;
						if (PhaseTimeRemaining <= 0) {
							AbilityPhase = EAbilityPhase::Active;
							PhaseTimeRemaining = Ability->GetActiveDuration();

							// after the phase is set, NotifyParried ignores calls outside the parry window
							if (bDebugAutoParry)
							{
								NotifyParried();
							}
						}
						break;
					}
				case EAbilityPhase::Active:
					{
						PhaseTimeRemaining -= DeltaSeconds;
						if (PhaseTimeRemaining <= 0) {
							if (bWasParried) {
								UE_LOG(LogProjectEgyptAI, Log, TEXT("%s was parried"), *GetNameSafe(GetPawn()));
							}
							else {
								AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(GetPawn());
								Enemy->OnAbilityHit(*Ability);
								UE_LOG(LogProjectEgyptAI, Log, TEXT("%s uses %s"), *GetNameSafe(GetPawn()), *Ability->AbilityName.ToString());
							}
							if (Awareness != EEnemyAwareness::Attacking || AbilityPhase != EAbilityPhase::Active)
							{
								break;
							}
							AbilityPhase = EAbilityPhase::Recovery;
							PhaseTimeRemaining = GetStrikeRecoveryTime();
							StopAttackMovement();
						}
						break;
					}
				case EAbilityPhase::Recovery:
				{
					PhaseTimeRemaining -= DeltaSeconds;
					if (PhaseTimeRemaining <= 0) {
						if (HasFollowUpStrike())
						{
							++CurrentStrikeIndex;
							BeginAbilityStrike();
							break;
						}
						AbilityPhase = EAbilityPhase::None;
						AbilityCooldowns[CurrentAbilityIndex] = Ability->Cooldown;
						SetAwareness(EEnemyAwareness::Alerted);
					}
					break;
				}
				case EAbilityPhase::None: 
				{
					SetAwareness(EEnemyAwareness::Alerted);
					break;
				}
			}
			break;
		}
		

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
			: Awareness == EEnemyAwareness::Attacking ? FColor::Magenta
			: Awareness == EEnemyAwareness::Searching ? FColor::Yellow
			: Awareness == EEnemyAwareness::Staggered ? FColor::Orange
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

	const EEnemyAwareness OldAwareness = Awareness;
	if (NewAwareness != EEnemyAwareness::Attacking)
	{
		StopAttackMovement();
	}

	if (OldAwareness == EEnemyAwareness::Attacking && AbilityPhase != EAbilityPhase::None) {
		const FEnemyAbility* CurrentAbility = GetCurrentAbility();
		AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(GetPawn());
		if (Enemy && CurrentAbility) {
			Enemy->OnAbilityInterrupted(*CurrentAbility);
		}
	}

	Awareness = NewAwareness;

	// only stare at the player while we can actually see them
	if (Awareness != EEnemyAwareness::Alerted && Awareness != EEnemyAwareness::Attacking)
	{
		ClearFocus(EAIFocusPriority::Gameplay);
		AbilityPhase = EAbilityPhase::None;
	}

	if (Awareness != EEnemyAwareness::Attacking) {
		CurrentAbilityIndex = INDEX_NONE;
		CurrentStrikeIndex = 0;
		if (AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(GetPawn()))
		{
			Enemy->SetAttackMirrored(false);
		}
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
		ChaseTarget();
		break;

	case EEnemyAwareness::Attacking:
		//attack the player in range
		StopMovement();
		if (AActor* Target = TargetActor.Get())
		{
			LastKnownTargetLocation = Target->GetActorLocation();
			SetFocus(Target);
			if (const FEnemyAbility* Ability = GetCurrentAbility()) 
			{
				CurrentStrikeIndex = 0;
				BeginAbilityStrike();
			}
		}
		else 
		{
			SetAwareness(EEnemyAwareness::Alerted);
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

	case EEnemyAwareness::Staggered:
		StopMovement();
		if (AActor* Target = TargetActor.Get())
		{
			SetFocus(Target);
		}
		if (ACharacter* ControlledCharacter = Cast<ACharacter>(GetPawn()))
		{
			ControlledCharacter->GetCharacterMovement()->StopMovementImmediately();
		}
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

int32 AEnemyAIController::FindUsableAbility(float DistanceToTarget) const
{
	const AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(GetPawn());
	if (Enemy)
	{
		for (int32 i = 0; i < Enemy->GetAbilities().Num(); i++)
		{
			if ((DistanceToTarget >= Enemy->GetAbilities()[i].MinRange) 
				&& (DistanceToTarget <= Enemy->GetAbilities()[i].MaxRange) 
				&& (AbilityCooldowns.IsValidIndex(i))
				&& (AbilityCooldowns[i] <= 0.f))
			{
				return i;
			}
		}
	}
	return INDEX_NONE;
}

const FEnemyAbility* AEnemyAIController::GetCurrentAbility() const
{
	const FEnemyAbility* Definition = GetAbilityDefinition();
	return Definition && CurrentStrikeIndex > 0 ? &FollowUpAbility : Definition;
}

const FEnemyAbility* AEnemyAIController::GetAbilityDefinition() const
{
	const AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(GetPawn());
	if (Enemy) 
	{
		if (Enemy->GetAbilities().IsValidIndex(CurrentAbilityIndex)) {
			return &Enemy->GetAbilities()[CurrentAbilityIndex];
		}
	}
	return nullptr;
}

bool AEnemyAIController::HasFollowUpStrike() const
{
	const FEnemyAbility* Definition = GetAbilityDefinition();
	return Definition && CurrentStrikeIndex + 1 < FMath::Clamp(Definition->StrikeCount, 1, 8);
}

bool AEnemyAIController::IsComboContinuing() const
{
	return Awareness == EEnemyAwareness::Attacking && HasFollowUpStrike();
}

float AEnemyAIController::GetStrikeRecoveryTime() const
{
	const FEnemyAbility* Ability = GetCurrentAbility();
	return HasFollowUpStrike() ? FMath::Max(0.f, GetAbilityDefinition()->FollowUpDelay) :
		Ability ? Ability->GetRecoveryDuration() : 0.f;
}

void AEnemyAIController::BeginAbilityStrike()
{
	const FEnemyAbility* Definition = GetAbilityDefinition();
	AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(GetPawn());
	if (!Definition || !Enemy || Enemy->IsDead() || !TargetActor.IsValid())
	{
		SetAwareness(EEnemyAwareness::Unaware);
		return;
	}
	if (CurrentStrikeIndex > 0)
	{
		FollowUpAbility = *Definition;
		FollowUpAbility.MontagePlayRate = FMath::Max(0.1f, Definition->FollowUpPlayRate);
	}
	const FEnemyAbility* Strike = GetCurrentAbility();
	Enemy->SetAttackMirrored(Definition->bAlternateHands && CurrentStrikeIndex % 2 == 1);
	AbilityPhase = EAbilityPhase::Windup;
	PhaseTimeRemaining = Strike->GetWindupDuration();
	bWasParried = false;
	Enemy->OnAbilityStarted(*Strike);
	StartAttackMovement(*Strike);
}

FAIMoveRequest AEnemyAIController::BuildChaseMoveRequest(AActor* Target) const
{
	float Acceptance = FMath::Max(1.f, ChaseAcceptanceRadius);
	if (const AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(GetPawn()))
	{
		for (const FEnemyAbility& Ability : Enemy->GetAbilities())
		{
			if (Ability.MaxRange > 0.f)
			{
				Acceptance = FMath::Min(Acceptance, FMath::Max(1.f, Ability.MaxRange * 0.8f));
			}
		}
	}
	FAIMoveRequest Request;
	Request.SetGoalActor(Target);
	Request.SetAcceptanceRadius(Acceptance);
	Request.SetReachTestIncludesAgentRadius(false);
	Request.SetReachTestIncludesGoalRadius(false);
	Request.SetUsePathfinding(true);
	Request.SetAllowPartialPath(true);
	return Request;
}

void AEnemyAIController::ChaseTarget()
{
	if (AActor* Target = TargetActor.Get())
	{
		MoveTo(BuildChaseMoveRequest(Target));
	}
}

void AEnemyAIController::StartAttackMovement(const FEnemyAbility& Ability)
{
	StopAttackMovement();
	bAttackDirectionCommitted = false;
	CommittedDistanceMoved = 0.f;
	ACharacter* ControlledCharacter = Cast<ACharacter>(GetPawn());
	if (!ControlledCharacter || (Ability.WindupTrackingSpeed <= 0.f && Ability.CommittedAdvanceDistance <= 0.f))
	{
		return;
	}
	PreviousAttackLocation = ControlledCharacter->GetActorLocation();
	TSharedPtr<FRootMotionSource_ConstantForce> Motion = MakeShared<FRootMotionSource_ConstantForce>();
	Motion->InstanceName = TEXT("EnemyAttackAdvance");
	Motion->Priority = 100;
	Motion->AccumulateMode = ERootMotionAccumulateMode::Override;
	Motion->bInLocalSpace = false;
	Motion->Duration = FMath::Max(0.05f, Ability.GetWindupDuration() + Ability.GetActiveDuration() + 0.1f);
	Motion->Force = FVector::ZeroVector;
	Motion->Settings.SetFlag(ERootMotionSourceSettingsFlags::IgnoreZAccumulate);
	Motion->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::ClampVelocity;
	Motion->FinishVelocityParams.ClampVelocity = 0.f;
	AttackRootMotionSourceID = ControlledCharacter->GetCharacterMovement()->ApplyRootMotionSource(Motion);
}

void AEnemyAIController::UpdateAttackMovement(float DeltaSeconds, const FEnemyAbility& Ability)
{
	ACharacter* ControlledCharacter = Cast<ACharacter>(GetPawn());
	AActor* Target = TargetActor.Get();
	if (!ControlledCharacter || !Target || AttackRootMotionSourceID == 0 ||
		(AbilityPhase != EAbilityPhase::Windup && AbilityPhase != EAbilityPhase::Active))
	{
		return;
	}
	const TSharedPtr<FRootMotionSource> Source = ControlledCharacter->GetCharacterMovement()->GetRootMotionSourceByID(AttackRootMotionSourceID);
	if (!Source.IsValid())
	{
		AttackRootMotionSourceID = 0;
		return;
	}
	FRootMotionSource_ConstantForce* Motion = static_cast<FRootMotionSource_ConstantForce*>(Source.Get());
	const FVector Location = ControlledCharacter->GetActorLocation();
	if (bAttackDirectionCommitted)
	{
		CommittedDistanceMoved += FVector::Dist2D(Location, PreviousAttackLocation);
	}
	PreviousAttackLocation = Location;
	const FVector ToTarget = Target->GetActorLocation() - Location;
	const float Spacing = FMath::Max(0.f, Ability.MaxRange * 0.6f);
	if (IsAttackCommitted())
	{
		if (!bAttackDirectionCommitted)
		{
			bAttackDirectionCommitted = true;
			CommittedAttackDirection = ControlledCharacter->GetActorForwardVector().GetSafeNormal2D();
			ClearFocus(EAIFocusPriority::Gameplay);
			SetControlRotation(ControlledCharacter->GetActorRotation());
		}
		const float Remaining = FMath::Max(0.f, Ability.CommittedAdvanceDistance - CommittedDistanceMoved);
		float Step = FMath::Min(Remaining, Ability.CommittedAdvanceDistance /
			FMath::Max(0.05f, Ability.UninterruptibleTimeBeforeImpact) * FMath::Max(0.f, DeltaSeconds));
		if (FVector::DotProduct(ToTarget.GetSafeNormal2D(), CommittedAttackDirection) > 0.5f)
		{
			Step = FMath::Min(Step, FMath::Max(0.f, ToTarget.Size2D() - Spacing));
		}
		Motion->Force = CommittedAttackDirection * (Step / FMath::Max(0.001f, DeltaSeconds));
	}
	else
	{
		SetFocus(Target);
		const float Speed = FMath::Min(FMath::Max(0.f, Ability.WindupTrackingSpeed),
			FMath::Max(0.f, ToTarget.Size2D() - Spacing) / FMath::Max(0.001f, DeltaSeconds));
		Motion->Force = ToTarget.GetSafeNormal2D() * Speed;
	}
}

void AEnemyAIController::StopAttackMovement()
{
	if (AttackRootMotionSourceID != 0)
	{
		if (ACharacter* ControlledCharacter = Cast<ACharacter>(GetPawn()))
		{
			ControlledCharacter->GetCharacterMovement()->RemoveRootMotionSourceByID(AttackRootMotionSourceID);
			ControlledCharacter->GetCharacterMovement()->StopMovementImmediately();
		}
		AttackRootMotionSourceID = 0;
	}
}

bool AEnemyAIController::IsAttackCommitted() const
{
	if (Awareness != EEnemyAwareness::Attacking)
	{
		return false;
	}
	if (const FEnemyAbility* Ability = GetCurrentAbility())
	{
		const float Protection = FMath::Max(0.f, Ability->UninterruptibleTimeBeforeImpact);
		if (AbilityPhase == EAbilityPhase::Windup)
		{
			return PhaseTimeRemaining + Ability->GetActiveDuration() <= Protection;
		}
		if (AbilityPhase == EAbilityPhase::Active)
		{
			return PhaseTimeRemaining <= Protection;
		}
	}
	return false;
}

void AEnemyAIController::NotifyDamagedBy(AActor* Attacker)
{
	ASetCharacter* Player = Cast<ASetCharacter>(Attacker);
	const AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(GetPawn());
	if (!IsValid(Player) || Player->IsDead() || !Enemy || Enemy->IsDead())
	{
		return;
	}
	TargetActor = Player;
	LastKnownTargetLocation = Player->GetActorLocation();
	TimeSinceLostSight = 0.f;
	if (Awareness == EEnemyAwareness::Staggered)
	{
		AwarenessAfterHitReaction = EEnemyAwareness::Alerted;
	}
	else if (Awareness != EEnemyAwareness::Attacking)
	{
		SetAwareness(EEnemyAwareness::Alerted);
	}
	SetFocus(Player);
}

bool AEnemyAIController::TryStartHitReaction(float Duration)
{
	const AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(GetPawn());
	if (!Enemy || Enemy->IsDead() || Awareness == EEnemyAwareness::Staggered || IsAttackCommitted())
	{
		return false;
	}
	if (const FEnemyAbility* Ability = GetCurrentAbility(); Ability && AbilityCooldowns.IsValidIndex(CurrentAbilityIndex))
	{
		AbilityCooldowns[CurrentAbilityIndex] = FMath::Max(AbilityCooldowns[CurrentAbilityIndex], Ability->Cooldown);
	}
	AwarenessAfterHitReaction = Awareness == EEnemyAwareness::Searching ? EEnemyAwareness::Searching :
		TargetActor.IsValid() ? EEnemyAwareness::Alerted : EEnemyAwareness::Unaware;
	HitReactionTimeRemaining = FMath::Max(0.05f, Duration);
	SetAwareness(EEnemyAwareness::Staggered);
	return true;
}

void AEnemyAIController::StopForDeath()
{
	StopAttackMovement();
	if (const FEnemyAbility* Ability = GetCurrentAbility(); Ability && AbilityPhase != EAbilityPhase::None)
	{
		if (AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(GetPawn()))
		{
			Enemy->OnAbilityInterrupted(*Ability);
		}
	}
	AbilityPhase = EAbilityPhase::None;
	CurrentAbilityIndex = INDEX_NONE;
	CurrentStrikeIndex = 0;
	TargetActor.Reset();
	HitReactionTimeRemaining = 0.f;
	Awareness = EEnemyAwareness::Unaware;
	StopMovement();
	ClearFocus(EAIFocusPriority::Gameplay);
	PerceptionComponent->OnTargetPerceptionUpdated.RemoveDynamic(this, &AEnemyAIController::HandleTargetPerceptionUpdated);
	PerceptionComponent->Deactivate();
	SetActorTickEnabled(false);
}

bool AEnemyAIController::IsInParryWindow() const{
	return (Awareness == EEnemyAwareness::Attacking && AbilityPhase == EAbilityPhase::Active);
}

void AEnemyAIController::NotifyParried() {
	if (IsInParryWindow() && !bWasParried) {
		StopAttackMovement();
		bWasParried = true;
		if (const FEnemyAbility* Ability = GetCurrentAbility())
		{
			const float RecoveryTime = GetStrikeRecoveryTime();
			AbilityPhase = EAbilityPhase::Recovery;
			PhaseTimeRemaining = RecoveryTime;
			// an early deflection blocks this strike while the combo continues
			if (HasFollowUpStrike())
			{
				return;
			}
			if (AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(GetPawn()))
			{
				Enemy->OnAbilityInterrupted(*Ability);
				PhaseTimeRemaining = FMath::Max(PhaseTimeRemaining, Enemy->GetHitReactionDuration());
				Enemy->ReactToPerfectParry();
			}
		}
	}
}

void AEnemyAIController::HandleHeardNoise(AActor* Actor, const FAIStimulus& Stimulus)
{
	if (!Stimulus.WasSuccessfullySensed()) return;

	switch (Awareness) 
	{
		case EEnemyAwareness::Alerted:
		case EEnemyAwareness::Attacking:
			break; //sight already tracks the player, noise information is not needed
		case EEnemyAwareness::Unaware: 
			{
				TargetActor = Actor;
				LastKnownTargetLocation = Stimulus.StimulusLocation;
				SetAwareness(EEnemyAwareness::Searching);
				break;
			}
		case EEnemyAwareness::Searching:
			{
				LastKnownTargetLocation = Stimulus.StimulusLocation;
				EnterAwarenessState(EEnemyAwareness::Searching);
				break;
			}
		case EEnemyAwareness::Staggered:
			{
				LastKnownTargetLocation = Stimulus.StimulusLocation;
				if (AwarenessAfterHitReaction == EEnemyAwareness::Unaware) {
					AwarenessAfterHitReaction = EEnemyAwareness::Searching;
				}
				break;
			}
	}

}
