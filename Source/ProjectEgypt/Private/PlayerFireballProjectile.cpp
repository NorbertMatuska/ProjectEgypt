#include "PlayerFireballProjectile.h"
#include "AI/EnemyCharacter.h"
#include "Camera/CameraShakeBase.h"
#include "Components/SphereComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "EngineUtils.h"

APlayerFireballProjectile::APlayerFireballProjectile()
{
	Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
	SetRootComponent(Collision);
	Collision->InitSphereRadius(12.f);
	Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Collision->SetCollisionObjectType(ECC_WorldDynamic);
	Collision->SetCollisionResponseToAllChannels(ECR_Block);
	Collision->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Collision->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Collision->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	Collision->SetGenerateOverlapEvents(true);
	Collision->OnComponentHit.AddDynamic(this, &ThisClass::HandleHit);
	Collision->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandleOverlap);
	Visual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Visual"));
	Visual->SetupAttachment(Collision);
	Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Visual->SetRelativeScale3D(FVector(0.2f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	Visual->SetStaticMesh(Sphere.Object);
	Movement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Movement"));
	Movement->SetUpdatedComponent(Collision);
	Movement->bAutoActivate = false;
	Movement->bRotationFollowsVelocity = true;
	Movement->bForceSubStepping = true;
	FlightEffect = CreateDefaultSubobject<UNiagaraComponent>(TEXT("FlightEffect"));
	FlightEffect->SetupAttachment(Collision);
	FlightEffect->SetAutoActivate(false);
	InitialLifeSpan = 4.f;
}

void APlayerFireballProjectile::Launch(const FVector& Velocity, float Damage, float GravityScale)
{
	ImpactDamage = FMath::Max(0.f, Damage);
	Collision->IgnoreActorWhenMoving(GetOwner(), true);
	Movement->ProjectileGravityScale = FMath::Max(0.f, GravityScale);
	Movement->Velocity = Velocity;
	Movement->Activate();
	if (FlightEffect->GetAsset())
	{
		Visual->SetVisibility(false);
		FlightEffect->Activate();
	}
	if (TrailSystem)
	{
		// keep the trail alive long enough for its last particles to fade
		ActiveTrail = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, TrailSystem, GetActorLocation(), GetActorRotation(), FVector::OneVector, true, false);
		if (ActiveTrail.IsValid())
		{
			ActiveTrail->SetAbsolute(false, false, true);
			ActiveTrail->AttachToComponent(Collision, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
			ActiveTrail->Activate();
		}
	}
	// finish setup before enabling collision
	Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
}

void APlayerFireballProjectile::EndPlay(const EEndPlayReason::Type Reason)
{
	if (ActiveTrail.IsValid())
	{
		ActiveTrail->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		if (Reason == EEndPlayReason::Destroyed) ActiveTrail->Deactivate();
		else ActiveTrail->DestroyComponent();
		ActiveTrail.Reset();
	}
	Super::EndPlay(Reason);
}

void APlayerFireballProjectile::HandleHit(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*, FVector, const FHitResult& Hit)
{
	if (OtherActor != GetOwner()) Impact(OtherActor, Hit.ImpactPoint, Hit.ImpactNormal);
}

void APlayerFireballProjectile::HandleOverlap(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*, int32, bool, const FHitResult&)
{
	if (OtherActor != GetOwner() && Cast<AEnemyCharacter>(OtherActor)) Impact(OtherActor, GetActorLocation());
}

void APlayerFireballProjectile::Impact(AActor* OtherActor, const FVector& Location, const FVector& Normal)
{
	if (bImpacted) return;
	bImpacted = true;
	Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Movement->StopMovementImmediately();
	ApplyExplosionDamage(Cast<AEnemyCharacter>(OtherActor), Location + Normal.GetSafeNormal() * 3.f);
	if (ImpactEffect) UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, ImpactEffect, Location);
	if (ImpactCameraShake) UGameplayStatics::PlayWorldCameraShake(this, ImpactCameraShake, Location, 150.f, 1800.f);
	Destroy();
}

void APlayerFireballProjectile::ApplyExplosionDamage(AEnemyCharacter* HitEnemy, const FVector& Location)
{
	FCollisionQueryParams Query(SCENE_QUERY_STAT(FireballExplosion), false, this);
	Query.AddIgnoredActor(GetOwner());
	Query.AddIgnoredActor(GetInstigator());
	TArray<AEnemyCharacter*> Enemies;
	for (TActorIterator<AEnemyCharacter> It(GetWorld()); It; ++It)
	{
		// overlapping bodies must not shield each other from the same blast
		Query.AddIgnoredActor(*It);
		if (!It->IsDead()) Enemies.Add(*It);
	}
	for (AEnemyCharacter* Enemy : Enemies)
	{
		if (!IsValid(Enemy) || Enemy->IsDead() || Enemy == GetOwner()) continue;
		if (Enemy != HitEnemy)
		{
			FVector Point = Enemy->GetCombatTargetLocation();
			if (Point.Equals(Enemy->GetActorLocation(), 1.f))
			{
				const UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();
				const FVector Centre = Capsule->GetComponentLocation();
				const FVector Axis = Capsule->GetUpVector();
				const float Radius = Capsule->GetScaledCapsuleRadius();
				const float HalfSegment = FMath::Max(0.f, Capsule->GetScaledCapsuleHalfHeight() - Radius);
				const FVector OnAxis = FMath::ClosestPointOnSegment(Location, Centre - Axis * HalfSegment, Centre + Axis * HalfSegment);
				const FVector Offset = Location - OnAxis;
				Point = OnAxis + Offset.GetClampedToMaxSize(Radius);
			}
			if (FVector::DistSquared(Location, Point) > FMath::Square(FMath::Max(0.f, ExplosionRadius)) ||
				GetWorld()->LineTraceTestByChannel(Location, Point, ECC_Visibility, Query)) continue;
		}
		UGameplayStatics::ApplyDamage(Enemy, ImpactDamage, GetInstigatorController(), this, nullptr);
	}
}
