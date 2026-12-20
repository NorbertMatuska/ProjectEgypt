#include "PlayerAbilityComponent.h"
#include "SetCharacter.h"
#include "AI/EnemyCharacter.h"
#include "AI/EnemyAIController.h"
#include "AI/SkyLaserAttack.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "PoisonDamageType.h"

FVector UPlayerAbilityComponent::GetAimPoint(float Range, AActor** AimActor) const
{
	AActor* Target = PlayerCharacter->GetLockOnTarget();
	if (const AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(Target); Enemy && Enemy->IsDead()) Target = nullptr;
	if (IsValid(Target))
	{
		if (AimActor) *AimActor = Target;
		if (const AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(Target)) return Enemy->GetCombatTargetLocation();
		if (const USceneComponent* Point = Target->FindComponentByTag<USceneComponent>(TEXT("LockOnPoint"))) return Point->GetComponentLocation();
		return Target->GetActorLocation();
	}
	FVector View;
	FRotator Rotation;
	PlayerCharacter->GetController()->GetPlayerViewPoint(View, Rotation);
	const FVector End = View + Rotation.Vector() * (Range + FVector::Dist(View, PlayerCharacter->GetActorLocation()));
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AbsorbedAbilityAim), false, PlayerCharacter);
	FHitResult Hit;
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, View, End, ECC_Visibility, Params);
	if (AimActor) *AimActor = bHit ? Hit.GetActor() : nullptr;
	return bHit ? Hit.ImpactPoint : End;
}

bool UPlayerAbilityComponent::ResolveGroundAim(float Range, FVector& GroundPoint, AActor*& Target) const
{
	const FVector Aim = GetAimPoint(Range, &Target);
	const FVector Origin = PlayerCharacter->GetActorLocation();
	const FVector Offset = (Aim - Origin).GetClampedToMaxSize2D(Range);
	const FVector Point = Origin + Offset;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AbsorbedAbilityGround), false, PlayerCharacter);
	if (Cast<APawn>(Target)) Params.AddIgnoredActor(Target);
	FHitResult Ground;
	if (!GetWorld()->LineTraceSingleByChannel(Ground, Point + FVector(0, 0, 200), Point - FVector(0, 0, 2000), ECC_Visibility, Params) ||
		Ground.ImpactNormal.Z < PlayerCharacter->GetCharacterMovement()->GetWalkableFloorZ()) return false;
	GroundPoint = Ground.ImpactPoint;
	return true;
}

bool UPlayerAbilityComponent::GetSkyLaserAim(FVector& Point, AActor*& Target) const
{
	const FPlayerAbility* Ability = Abilities.Find(EPlayerAbilityType::SkyLaser);
	return IsValid(PlayerCharacter) && !PlayerCharacter->IsDead() && PlayerCharacter->GetController() && Ability &&
		ResolveGroundAim(Ability->MaxRange > 0.f ? Ability->MaxRange : 1600.f, Point, Target);
}

bool UPlayerAbilityComponent::PrepareOffensiveAbility(EPlayerAbilityType Type)
{
	if (Type != EPlayerAbilityType::JumpSlam && Type != EPlayerAbilityType::SkyLaser) return true;
	const FPlayerAbility& Ability = Abilities[Type];
	AActor* Target = nullptr;
	if (!PlayerCharacter->GetController() || !ResolveGroundAim(Ability.MaxRange, GroundAim, Target))
	{
		UnlockMessage = NSLOCTEXT("Abilities", "AimAtGround", "Aim at reachable ground");
		UnlockMessageUntil = GetWorld()->GetTimeSeconds() + 1.5f;
		return false;
	}
	AimTarget = Cast<AEnemyCharacter>(Target);
	if (Type == EPlayerAbilityType::JumpSlam) return true;
	FActorSpawnParameters Params;
	Params.Owner = PlayerCharacter;
	Params.Instigator = PlayerCharacter;
	ActiveSkyLaser = GetWorld()->SpawnActor<ASkyLaserAttack>(ASkyLaserAttack::StaticClass(), GroundAim, FRotator::ZeroRotator, Params);
	FEnemyAbility Settings = SkyLaserSettings;
	Settings.MontagePlayRate = 1.f;
	Settings.WindupTime = Ability.CastDuration;
	Settings.ActiveTime = 0.f;
	if (!ActiveSkyLaser || !ActiveSkyLaser->StartWarningAtLocation(PlayerCharacter, GroundAim, Settings, Cast<APawn>(Target)))
	{
		if (ActiveSkyLaser) ActiveSkyLaser->Destroy();
		ActiveSkyLaser = nullptr;
		return false;
	}
	return true;
}

void UPlayerAbilityComponent::BeginLeap()
{
	UCharacterMovementComponent* Movement = PlayerCharacter->GetCharacterMovement();
	GravityBeforeLeap = Movement->GravityScale;
	AirControlBeforeLeap = Movement->AirControl;
	TickIntervalBeforeLeap = GetComponentTickInterval();
	SetComponentTickIntervalAndCooldown(0.f);
	Movement->StopMovementImmediately();
	PlayerCharacter->ConsumeMovementInputVector();
	Movement->AirControl = 0.f;
	bLeapActive = true;
	bLeapLaunched = bLeapDiving = bLeapWasAirborne = false;
	LeapElapsed = LeapRetreatTime = 0.f;
	LeapRiseTime = 0.f;
	if (Movement->IsFalling())
	{
		LaunchLeap();
		return;
	}
	AEnemyCharacter* Closest = nullptr;
	float ClosestDistance = FMath::Max(0.f, LeapRetreatDistance);
	for (TActorIterator<AEnemyCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsDead()) continue;
		const AEnemyAIController* AI = Cast<AEnemyAIController>(It->GetController());
		if ((!AI || AI->GetAwareness() == EEnemyAwareness::Unaware) && It->GetVelocity().SizeSquared2D() < 100.f) continue;
		const float Distance = FVector::Dist2D(PlayerCharacter->GetActorLocation(), It->GetCombatTargetLocation());
		if (Distance < ClosestDistance) { ClosestDistance = Distance; Closest = *It; }
	}
	if (Closest)
	{
		const FVector Away = (PlayerCharacter->GetActorLocation() - Closest->GetCombatTargetLocation()).GetSafeNormal2D();
		const float ApproachSpeed = FMath::Max(0.f, FVector::DotProduct(Closest->GetVelocity(), Away));
		float Distance = FMath::Clamp(LeapRetreatDistance - ClosestDistance + ApproachSpeed * LeapRetreatDuration, 0.f, LeapRetreatDistance);
		const FVector Start = PlayerCharacter->GetActorLocation();
		FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerLeapRetreat), false, PlayerCharacter);
		FHitResult Hit;
		const UCapsuleComponent* Capsule = PlayerCharacter->GetCapsuleComponent();
		const FVector End = Start + Away * Distance;
		if (GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_Pawn,
			FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight() * 0.9f), Params)) Distance *= FMath::Max(0.f, Hit.Time - 0.05f);
		FHitResult Floor;
		if (!GetWorld()->LineTraceSingleByChannel(Floor, Start + Away * Distance, Start + Away * Distance - FVector(0, 0, Capsule->GetScaledCapsuleHalfHeight() + 60), ECC_Visibility, Params)) Distance = 0.f;
		if (Distance > 10.f && !Away.IsNearlyZero())
		{
			LeapRetreatTime = FMath::Max(0.05f, LeapRetreatDuration);
			TSharedPtr<FRootMotionSource_ConstantForce> Retreat = MakeShared<FRootMotionSource_ConstantForce>();
			Retreat->InstanceName = TEXT("PlayerLeapRetreat");
			Retreat->Priority = 1000;
			Retreat->AccumulateMode = ERootMotionAccumulateMode::Override;
			Retreat->Force = Away * Distance / LeapRetreatTime;
			Retreat->Duration = LeapRetreatTime;
			LeapRootMotionId = Movement->ApplyRootMotionSource(Retreat);
		}
	}
	if (LeapRetreatTime <= 0.f) LaunchLeap();
}

FVector UPlayerAbilityComponent::GetLeapLandingPoint() const
{
	FVector Point = GroundAim;
	const AEnemyCharacter* Target = Cast<AEnemyCharacter>(AimTarget.Get());
	if (IsValid(Target) && !Target->IsDead())
	{
		const float Remaining = bLeapDiving ? FMath::Max(0.f, LeapFlightTime - (LeapElapsed - LeapDiveStartElapsed)) : LeapFlightTime;
		Point = Target->GetCombatTargetLocation() + Target->GetVelocity().GetClampedToMaxSize2D(650.f) * FMath::Min(0.5f, Remaining);
		const FVector TowardPlayer = (PlayerCharacter->GetActorLocation() - Point).GetSafeNormal2D();
		Point += TowardPlayer * (Target->GetCapsuleComponent()->GetScaledCapsuleRadius() + PlayerCharacter->GetCapsuleComponent()->GetScaledCapsuleRadius() + 30.f);
	}
	const float Range = Abilities[EPlayerAbilityType::JumpSlam].MaxRange;
	Point = GroundAim + (Point - GroundAim).GetClampedToMaxSize2D(Range * 0.35f);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerLeapLanding), false, PlayerCharacter);
	Params.AddIgnoredActor(Target);
	FHitResult Floor;
	if (GetWorld()->LineTraceSingleByChannel(Floor, Point + FVector(0, 0, 200), Point - FVector(0, 0, 2000), ECC_Visibility, Params) && Floor.ImpactNormal.Z >= PlayerCharacter->GetCharacterMovement()->GetWalkableFloorZ()) Point = Floor.ImpactPoint;
	else Point = GroundAim;
	Point.Z += PlayerCharacter->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.f;
	return Point;
}

void UPlayerAbilityComponent::LaunchLeap()
{
	UCharacterMovementComponent* Movement = PlayerCharacter->GetCharacterMovement();
	if (!Movement->IsMovingOnGround() && !Movement->IsFalling()) { CancelCurrentAbility(); return; }
	if (LeapRootMotionId) Movement->RemoveRootMotionSourceByID(LeapRootMotionId);
	LeapRootMotionId = 0;
	const float Gravity = FMath::Max(1.f, FMath::Abs(Movement->GetGravityZ()));
	const float RiseSpeed = FMath::Sqrt(2.f * Gravity * FMath::Max(50.f, LeapHeight));
	LeapRiseTime = RiseSpeed / Gravity;
	Movement->SetMovementMode(MOVE_Falling);
	// rise vertically first, including when taking over an ordinary jump
	PlayerCharacter->LaunchCharacter(FVector(0, 0, RiseSpeed), true, true);
	bLeapLaunched = true;
	LeapLaunchElapsed = LeapElapsed;
}

void UPlayerAbilityComponent::BeginLeapDive()
{
	UCharacterMovementComponent* Movement = PlayerCharacter->GetCharacterMovement();
	const FVector Delta = GetLeapLandingPoint() - PlayerCharacter->GetActorLocation();
	if (Delta.Z >= -1.f) { CancelCurrentAbility(); return; }
	// a straight descent gives the attack its vertical rise and diagonal slam
	Movement->GravityScale = 0.f;
	const float Time = FMath::Max(0.2f, LeapFlightTime);
	PlayerCharacter->LaunchCharacter(Delta / Time, true, true);
	bLeapDiving = true;
	LeapDiveStartElapsed = LeapElapsed;
}

void UPlayerAbilityComponent::TickLeap(float DeltaSeconds)
{
	if (!IsValid(PlayerCharacter) || PlayerCharacter->IsDead()) { CancelCurrentAbility(); return; }
	LeapElapsed += DeltaSeconds;
	if (!bLeapLaunched)
	{
		if (LeapElapsed >= LeapRetreatTime) LaunchLeap();
		return;
	}
	UCharacterMovementComponent* Movement = PlayerCharacter->GetCharacterMovement();
	bLeapWasAirborne |= Movement->IsFalling();
	if (bLeapWasAirborne && Movement->IsMovingOnGround())
	{
		ApplyLeapImpact();
		FinishCurrentAbility();
		return;
	}
	if (!bLeapDiving)
	{
		const float RiseElapsed = LeapElapsed - LeapLaunchElapsed;
		if (RiseElapsed >= LeapRiseTime || (RiseElapsed > 0.05f && Movement->Velocity.Z <= 0.f)) BeginLeapDive();
		return;
	}
	const float AirTime = LeapElapsed - LeapDiveStartElapsed;
	const float Remaining = LeapFlightTime - AirTime;
	if (AimTarget.IsValid() && Remaining > 0.2f && Movement->IsFalling())
	{
		const float MaxSpeed = FMath::Max(1800.f, Abilities[EPlayerAbilityType::JumpSlam].MaxRange / FMath::Max(0.2f, LeapFlightTime) * 1.25f);
		const FVector Desired = ((GetLeapLandingPoint() - PlayerCharacter->GetActorLocation()) / FMath::Max(0.2f, Remaining)).GetClampedToMaxSize2D(MaxSpeed);
		const FVector Steering = FMath::VInterpTo(Movement->Velocity, Desired, DeltaSeconds, 5.f);
		Movement->Velocity.X = Steering.X;
		Movement->Velocity.Y = Steering.Y;
	}
	if (AirTime > FMath::Max(0.3f, LeapFlightTime) + 2.f) CancelCurrentAbility();
}

void UPlayerAbilityComponent::StopLeap()
{
	if (!bLeapActive) return;
	if (IsValid(PlayerCharacter))
	{
		UCharacterMovementComponent* Movement = PlayerCharacter->GetCharacterMovement();
		if (LeapRootMotionId) Movement->RemoveRootMotionSourceByID(LeapRootMotionId);
		Movement->GravityScale = GravityBeforeLeap;
		Movement->AirControl = AirControlBeforeLeap;
	}
	SetComponentTickInterval(TickIntervalBeforeLeap);
	LeapRootMotionId = 0;
	bLeapActive = bLeapLaunched = bLeapDiving = false;
}

void UPlayerAbilityComponent::ApplyLeapImpact()
{
	const FVector Feet = PlayerCharacter->GetActorLocation() - FVector(0, 0, PlayerCharacter->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	UGameplayStatics::PlaySoundAtLocation(this, SoundSpellSlam, Feet, 1.0f, 1.0f);
	if (LeapImpactEffect) UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, LeapImpactEffect, Feet);
	if (LeapLandingDustEffect)
	{
		// allow for outward drift and sprite size beyond the 250 cm spawn radius
		const float Scale = FMath::Max(1.f, LeapRadius) * FMath::Max(1.f, LeapLandingDustRadiusMultiplier) / 310.f;
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, LeapLandingDustEffect, Feet + FVector(0, 0, 3), FRotator::ZeroRotator, FVector(Scale));
	}
	if (APlayerController* PC = Cast<APlayerController>(PlayerCharacter->GetController()); PC && LeapImpactShake) PC->ClientStartCameraShake(LeapImpactShake, 0.6f);
	for (TActorIterator<AEnemyCharacter> It(GetWorld()); It; ++It)
	{
		AEnemyCharacter* Enemy = *It;
		const float HalfHeight = Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		if (Enemy->IsDead() || FVector::DistSquared2D(Feet, Enemy->GetCombatTargetLocation()) > FMath::Square(LeapRadius + Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius()) ||
			Enemy->GetActorLocation().Z - HalfHeight > Feet.Z + 50.f || Enemy->GetActorLocation().Z + HalfHeight < Feet.Z - 50.f) continue;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerLeapImpact), false, PlayerCharacter);
		Params.AddIgnoredActor(Enemy);
		if (!GetWorld()->LineTraceTestByChannel(Feet + FVector(0, 0, 20), Enemy->GetCombatTargetLocation(), ECC_Visibility, Params))
			UGameplayStatics::ApplyDamage(Enemy, LeapDamage, PlayerCharacter->GetController(), PlayerCharacter, nullptr);
	}
}

void UPlayerAbilityComponent::ApplyAbilityEffectPoison()
{
	if (!PlayerCharacter || !PlayerCharacter->GetController()) return;
	const FVector Start = PlayerCharacter->GetActorLocation() + PlayerCharacter->GetActorForwardVector() * 65.f + FVector(0, 0, 35);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(PlayerPoisonMuzzle), false, PlayerCharacter);
	if (GetWorld()->LineTraceTestByChannel(PlayerCharacter->GetActorLocation() + FVector(0, 0, 35), Start, ECC_Visibility, Query)) return;
	AActor* Target = nullptr;
	const FVector Aim = GetAimPoint(4000.f, &Target);
	const float TravelTime = FMath::Max(0.05f, FVector::Dist(Start, Aim) / FMath::Max(100.f, PoisonSettings.Speed));
	const FVector Velocity = Target ? (Aim - Start) / TravelTime + FVector(0, 0, -0.5f * GetWorld()->GetGravityZ() * PoisonSettings.GravityScale * TravelTime)
		: (Aim - Start).GetSafeNormal() * PoisonSettings.Speed;
	FActorSpawnParameters Params;
	Params.Owner = PlayerCharacter;
	Params.Instigator = PlayerCharacter;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ASnakeSpitProjectile* Projectile = GetWorld()->SpawnActor<ASnakeSpitProjectile>(ASnakeSpitProjectile::StaticClass(), Start, Velocity.Rotation(), Params))
	{
		Projectile->SetFlightEffects(PoisonHeadEffect, PoisonTrailEffect, FVector::OneVector);
		Projectile->SetPuddleEffect(PoisonPuddleEffect);
		Projectile->Launch(Velocity, PoisonSettings, true, PoisonMaterial, PoisonImpactEffect);
		UGameplayStatics::PlaySoundAtLocation(this, SoundSpellPoison, Start, 1.0f, 1.0f);
	}
}

void UPlayerAbilityComponent::ApplyPoisonPuddleDamage(AEnemyCharacter* Enemy, float InitialDamage, float MaxDamage, float Interval)
{
	if (!IsValid(Enemy) || Enemy->IsDead() || !IsValid(PlayerCharacter) || PlayerCharacter->IsDead()) return;
	const double Now = GetWorld()->GetTimeSeconds();
	FPoisonExposure& Exposure = PoisonExposure.FindOrAdd(Enemy);
	if (Now - Exposure.LastContactTime > FMath::Max(0.1f, Interval) * 1.5f) Exposure.NextDamage = InitialDamage;
	Exposure.LastContactTime = Now;
	if (Now + 0.01 < Exposure.NextDamageTime) return;
	const float Damage = FMath::Clamp(Exposure.NextDamage > 0.f ? Exposure.NextDamage : InitialDamage, 0.f, FMath::Max(InitialDamage, MaxDamage));
	Exposure.NextDamageTime = Now + FMath::Max(0.1f, Interval);
	Exposure.NextDamage = FMath::Min(FMath::Max(InitialDamage, MaxDamage), Damage * 2.f);
	UGameplayStatics::ApplyDamage(Enemy, Damage, PlayerCharacter->GetController(), PlayerCharacter, UPoisonDamageType::StaticClass());
}
