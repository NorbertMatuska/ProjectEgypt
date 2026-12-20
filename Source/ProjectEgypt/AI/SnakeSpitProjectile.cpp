#include "AI/SnakeSpitProjectile.h"
#include "AI/SnakeBoss.h"
#include "SetCharacter.h"
#include "PlayerAbilityComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

ASnakeSpitProjectile::ASnakeSpitProjectile()
{
	Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
	SetRootComponent(Collision);
	Collision->InitSphereRadius(9.f);
	// launch and warning setup must finish before overlaps can deal damage
	Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Collision->SetCollisionObjectType(ECC_WorldDynamic);
	Collision->SetCollisionResponseToAllChannels(ECR_Ignore);
	Collision->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Collision->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	Collision->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Collision->SetGenerateOverlapEvents(true);
	Visual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Visual"));
	Visual->SetupAttachment(Collision);
	Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Visual->SetRelativeScale3D(FVector(0.18f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	Visual->SetStaticMesh(Sphere.Object);
	WarningRing = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("WarningRing"));
	WarningRing->SetupAttachment(Collision);
	WarningRing->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WarningRing->SetCanEverAffectNavigation(false);
	WarningRing->SetCastShadow(false);
	WarningRing->SetVisibility(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	WarningRing->SetStaticMesh(Cube.Object);
	Movement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("ProjectileMovement"));
	Movement->SetUpdatedComponent(Collision);
	Movement->bRotationFollowsVelocity = true;
	Movement->bAutoActivate = false;
	Movement->bForceSubStepping = true;
	Movement->ProjectileGravityScale = 0.2f;
	FlightEffect = CreateDefaultSubobject<UNiagaraComponent>(TEXT("FlightEffect"));
	FlightEffect->SetupAttachment(Collision);
	FlightEffect->SetAutoActivate(false);
	PuddleEffect = CreateDefaultSubobject<UNiagaraComponent>(TEXT("PuddleEffect"));
	PuddleEffect->SetupAttachment(Collision);
	PuddleEffect->SetAbsolute(false, false, true);
	PuddleEffect->SetAutoActivate(false);
	static ConstructorHelpers::FObjectFinder<USoundWave> ImpactSound(TEXT("/Game/Sound/Sound_PlayerSpell_Poison_Hit.Sound_PlayerSpell_Poison_Hit"));
	SoundImpact = ImpactSound.Object;
}

void ASnakeSpitProjectile::SetFlightEffects(UNiagaraSystem* Head, UNiagaraSystem* Trail, const FVector& HeadScale)
{
	FlightEffect->SetAsset(Head);
	FlightEffect->SetRelativeScale3D(HeadScale.ComponentMax(FVector(0.01f)));
	TrailVFX = Trail;
}

void ASnakeSpitProjectile::SetPuddleEffect(UNiagaraSystem* Effect)
{
	PuddleEffect->SetAsset(Effect);
}

void ASnakeSpitProjectile::BeginPlay()
{
	Super::BeginPlay();
	Collision->IgnoreActorWhenMoving(GetOwner(), true);
	Collision->OnComponentHit.AddDynamic(this, &ThisClass::HandleHit);
	Collision->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandleOverlap);
	SetLifeSpan(8.f);
}

void ASnakeSpitProjectile::EndPlay(const EEndPlayReason::Type Reason)
{
	StopFlightEffects(Reason == EEndPlayReason::Destroyed);
	PuddleEffect->DeactivateImmediate();
	// expired projectiles also start recovery
	if (Reason == EEndPlayReason::Destroyed)
	{
		if (ASnakeBoss* Boss = Cast<ASnakeBoss>(GetOwner()); IsValid(Boss) && !Boss->IsActorBeingDestroyed()) Boss->NotifySpitResolved(this);
	}
	Super::EndPlay(Reason);
}

void ASnakeSpitProjectile::Launch(const FVector& Velocity, const FSnakeSpitSettings& Settings, bool bLeavePuddle, UMaterialInterface* Material, UNiagaraSystem* ImpactEffect, bool bVisualOnly)
{
	for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
	{
		if (!IsHostileTarget(*It)) Collision->IgnoreActorWhenMoving(*It, true);
	}
	SpitSettings = Settings;
	bCreatesPuddle = bLeavePuddle;
	ImpactVFX = ImpactEffect;
	if (Material) Visual->SetMaterial(0, Material);
	Movement->ProjectileGravityScale = FMath::Max(0.f, Settings.GravityScale);
	Movement->Velocity = Velocity;
	LaunchVelocity = Velocity;
	SetActorRotation(Velocity.Rotation());
	Movement->Activate();
	if (FlightEffect->GetAsset())
	{
		Visual->SetVisibility(false);
		FlightEffect->Activate();
	}
	if (TrailVFX)
	{
		ActiveTrail = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, TrailVFX, GetActorLocation(), GetActorRotation(), FVector::OneVector, true, false);
		if (ActiveTrail.IsValid())
		{
			ActiveTrail->SetAbsolute(false, false, true);
			ActiveTrail->AttachToComponent(Collision, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
			ActiveTrail->Activate();
		}
	}
	if (bVisualOnly)
	{
		SetLifeSpan(0.8f);
	}
	else
	{
		Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}
}

void ASnakeSpitProjectile::StopFlightEffects(bool bFinishTrail)
{
	FlightEffect->DeactivateImmediate();
	if (ActiveTrail.IsValid())
	{
		// let the last tail particles finish where the projectile stopped
		ActiveTrail->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		if (bFinishTrail) ActiveTrail->Deactivate();
		else ActiveTrail->DestroyComponent();
		ActiveTrail.Reset();
	}
}

void ASnakeSpitProjectile::WarnPuddle(const FVector& Location, const FSnakeSpitSettings& Settings, float Delay, UMaterialInterface* Material, UNiagaraSystem* ImpactEffect)
{
	SpitSettings = Settings;
	bCreatesPuddle = true;
	ImpactVFX = ImpactEffect;
	WarningPoint = Location;
	Movement->StopMovementImmediately();
	Movement->Deactivate();
	Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Visual->SetVisibility(false);
	SetActorLocation(Location + FVector(0.f, 0.f, 4.f));
	if (Material)
	{
		Visual->SetMaterial(0, Material);
		WarningRing->SetMaterial(0, Material);
	}
	// small mesh segments keep the warning visible in packaged builds too
	constexpr int32 Segments = 48;
	const float Radius = FMath::Max(1.f, Settings.Radius);
	const float SegmentLength = 2.f * PI * Radius / Segments;
	for (int32 Index = 0; Index < Segments; ++Index)
	{
		const float Angle = 2.f * PI * Index / Segments;
		const FVector Position(Radius * FMath::Cos(Angle), Radius * FMath::Sin(Angle), 0.f);
		WarningRing->AddInstance(FTransform(FRotator(0.f, FMath::RadiansToDegrees(Angle) + 90.f, 0.f), Position,
			FVector(SegmentLength / 100.f, 0.04f, 0.02f)));
	}
	WarningRing->SetVisibility(true);
	const float WarningDelay = FMath::Max(0.1f, Delay);
	SetLifeSpan(WarningDelay + FMath::Max(0.1f, Settings.Duration) + 1.f);
	GetWorldTimerManager().SetTimer(WarningTimer, this, &ThisClass::FinishWarning, WarningDelay, false);
}

void ASnakeSpitProjectile::FinishWarning()
{
	WarningRing->SetVisibility(false);
	WarningRing->ClearInstances();
	Visual->SetVisibility(true);
	Impact(WarningPoint);
}

void ASnakeSpitProjectile::HandleHit(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*, FVector, const FHitResult& Hit)
{
	if (OtherActor == GetOwner() || bHasImpacted) return;
	if (Cast<ACharacter>(OtherActor) && !IsHostileTarget(OtherActor)) return;
	if (const ASetCharacter* Player = Cast<ASetCharacter>(OtherActor); Player && Player->IsDodging()) return;
	if (IsHostileTarget(OtherActor)) UGameplayStatics::ApplyDamage(OtherActor, FMath::Max(0.f, SpitSettings.Damage), GetInstigatorController(), this, nullptr);
	Impact(Hit.ImpactPoint, Hit.ImpactNormal, Hit.GetComponent(), Hit.BoneName);
}

void ASnakeSpitProjectile::HandleOverlap(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*, int32, bool, const FHitResult&)
{
	ACharacter* Target = Cast<ACharacter>(OtherActor);
	if (bHasImpacted || !Target || !IsHostileTarget(Target)) return;
	if (const ASetCharacter* Player = Cast<ASetCharacter>(Target); Player && Player->IsDodging()) return;
	// generic damage bypasses guard; the projectile has to be dodged
	UGameplayStatics::ApplyDamage(Target, FMath::Max(0.f, SpitSettings.Damage), GetInstigatorController(), this, nullptr);
	const UCapsuleComponent* Capsule = Target->GetCapsuleComponent();
	const FVector Axis = Capsule->GetUpVector();
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float HalfSegment = FMath::Max(0.f, Capsule->GetScaledCapsuleHalfHeight() - Radius);
	const FVector Centre = Capsule->GetComponentLocation();
	const FVector Closest = FMath::ClosestPointOnSegment(GetActorLocation(), Centre - Axis * HalfSegment, Centre + Axis * HalfSegment);
	FVector Normal = (GetActorLocation() - Closest).GetSafeNormal();
	if (Normal.IsNearlyZero()) Normal = -GetActorForwardVector();
	const FVector Location = Closest + Normal * Radius;
	USkeletalMeshComponent* Mesh = Target->GetMesh();
	Impact(Location, Normal, Mesh, Mesh ? Mesh->FindClosestBone(Location) : NAME_None);
}

void ASnakeSpitProjectile::Impact(const FVector& Location, const FVector& Normal, USceneComponent* Surface, FName Bone)
{
	if (bHasImpacted) return;
	bHasImpacted = true;
	// keep the incoming motion before movement is stopped
	FVector IncomingVelocity = Movement->Velocity.IsNearlyZero() ? LaunchVelocity : Movement->Velocity;
	if (IncomingVelocity.IsNearlyZero()) IncomingVelocity = -Normal.GetSafeNormal() * SpitSettings.Speed;
	FVector SurfaceNormal = Normal.GetSafeNormal();
	if (SurfaceNormal.IsNearlyZero()) SurfaceNormal = FVector::UpVector;
	StopFlightEffects(true);
	Movement->StopMovementImmediately();
	Movement->Deactivate();
	Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (ImpactVFX)
	{
		const FVector SplashPoint = Location + SurfaceNormal * 3.f;
		const FRotator Rotation = FRotationMatrix::MakeFromZ(SurfaceNormal).Rotator();
		UNiagaraComponent* Splash = Surface
			? UNiagaraFunctionLibrary::SpawnSystemAttached(ImpactVFX, Surface, Bone, SplashPoint, Rotation, EAttachLocation::KeepWorldPosition, true, false)
			: UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, ImpactVFX, SplashPoint, Rotation, FVector::OneVector, true, false);
		if (Splash)
		{
			// local-space flecks follow the hit surface without inheriting bone scale
			Splash->SetAbsolute(false, false, true);
			Splash->SetWorldScale3D(FVector::OneVector);
			const float OutwardSpeed = FMath::Clamp(-FVector::DotProduct(IncomingVelocity, SurfaceNormal) * 0.15f, 60.f, 200.f);
			const FVector SplashVelocity = FVector::VectorPlaneProject(IncomingVelocity, SurfaceNormal) * 0.35f + SurfaceNormal * OutwardSpeed;
			Splash->SetVariableVec3(TEXT("User.ImpactVelocity"), IncomingVelocity);
			Splash->SetVariableVec3(TEXT("User.SplashVelocity"), SplashVelocity);
			Splash->SetVariableVec3(TEXT("User.ImpactNormal"), SurfaceNormal);
			Splash->Activate();
		}
	}
	if (ASnakeBoss* Boss = Cast<ASnakeBoss>(GetOwner()); IsValid(Boss)) Boss->NotifySpitResolved(this);
	UGameplayStatics::PlaySoundAtLocation(this, SoundImpact, Location, 1.0f, 1.0f);
	if (!bCreatesPuddle)
	{
		Destroy();
		return;
	}
	FHitResult Floor;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SnakePuddleFloor), false, this);
	Params.AddIgnoredActor(GetOwner());
	Params.AddIgnoredActor(UGameplayStatics::GetPlayerPawn(this, 0));
	if (Surface && Cast<ACharacter>(Surface->GetOwner())) Params.AddIgnoredActor(Surface->GetOwner());
	if (!GetWorld()->LineTraceSingleByChannel(Floor, Location + FVector(0, 0, 150), Location - FVector(0, 0, 1200), ECC_Visibility, Params) || Floor.ImpactNormal.Z < 0.6f)
	{
		Destroy();
		return;
	}
	GroundPoint = Floor.ImpactPoint;
	SetActorLocation(GroundPoint + Floor.ImpactNormal * 2.f);
	SetActorRotation(Floor.ImpactNormal.Rotation() - FRotator(90.f, 0.f, 0.f));
	Visual->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
	Visual->SetRelativeScale3D(FVector(FMath::Max(1.f, SpitSettings.Radius) / 50.f, FMath::Max(1.f, SpitSettings.Radius) / 50.f, 0.02f));
	const float Duration = FMath::Max(0.1f, SpitSettings.Duration);
	if (PuddleEffect->GetAsset())
	{
		const float Radius = FMath::Max(1.f, SpitSettings.Radius);
		// keep the pool footprint and lifetime matched to its damage area
		PuddleEffect->SetVariableFloat(TEXT("User.PuddleRadius"), Radius);
		PuddleEffect->SetVariableFloat(TEXT("User.PuddleDuration"), Duration);
		PuddleEffect->SetVariableFloat(TEXT("User.BubbleRadius"), FMath::Max(0.f, Radius - 15.f));
		PuddleEffect->Activate(true);
		Visual->SetVisibility(false);
	}
	else Visual->SetVisibility(true);
	SetLifeSpan(Duration);
	// leave a grace interval after impact instead of dealing two hits at once
	GetWorldTimerManager().SetTimer(PuddleTimer, this, &ThisClass::DamagePuddle, FMath::Max(0.1f, SpitSettings.TickInterval), true);
}

void ASnakeSpitProjectile::DamagePuddle()
{
	if (ASetCharacter* SourcePlayer = Cast<ASetCharacter>(GetOwner()))
	{
		if (SourcePlayer->IsDead()) { Destroy(); return; }
		for (TActorIterator<AEnemyCharacter> It(GetWorld()); It; ++It)
		{
			if (ContainsEnemy(*It)) SourcePlayer->GetAbilityComponent()->ApplyPoisonPuddleDamage(*It, SpitSettings.TickDamage, SpitSettings.MaxTickDamage, SpitSettings.TickInterval);
		}
		return;
	}
	ASnakeBoss* Boss = Cast<ASnakeBoss>(GetOwner());
	if (!Boss || Boss->IsDead())
	{
		Destroy();
		return;
	}
	for (TActorIterator<ASetCharacter> It(GetWorld()); It; ++It)
	{
		ASetCharacter* Player = *It;
		if (Player->IsDead() || Player->IsDodging()) continue;
		if (ContainsPlayer(Player))
		{
			Boss->ApplyPuddleDamage(Player, SpitSettings.TickDamage, SpitSettings.MaxTickDamage, SpitSettings.TickInterval);
		}
	}
}

bool ASnakeSpitProjectile::ContainsPlayer(const ASetCharacter* Player) const
{
	if (!IsValid(Player) || Player->IsDead() || !bHasImpacted || !bCreatesPuddle || IsActorBeingDestroyed()) return false;
	const FVector Feet = Player->GetActorLocation() - FVector(0, 0, Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	return FVector::DistSquared2D(Feet, GroundPoint) <= FMath::Square(SpitSettings.Radius) && FMath::Abs(Feet.Z - GroundPoint.Z) < 40.f;
}

bool ASnakeSpitProjectile::IsHostileTarget(const AActor* Target) const
{
	if (Cast<ASetCharacter>(GetOwner()))
	{
		const AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(Target);
		return Enemy && !Enemy->IsDead();
	}
	const ASetCharacter* Player = Cast<ASetCharacter>(Target);
	return Player && !Player->IsDead();
}

bool ASnakeSpitProjectile::ContainsEnemy(const AEnemyCharacter* Enemy) const
{
	if (!IsValid(Enemy) || Enemy->IsDead() || !bHasImpacted || !bCreatesPuddle || IsActorBeingDestroyed()) return false;
	const float HalfHeight = Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Location = Enemy->GetCombatTargetLocation();
	return FVector::DistSquared2D(Location, GroundPoint) <= FMath::Square(SpitSettings.Radius) &&
		Enemy->GetActorLocation().Z - HalfHeight < GroundPoint.Z + 40.f && Enemy->GetActorLocation().Z + HalfHeight > GroundPoint.Z - 40.f;
}
