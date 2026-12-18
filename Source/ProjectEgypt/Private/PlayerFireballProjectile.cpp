#include "PlayerFireballProjectile.h"
#include "AI/EnemyCharacter.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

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
	if (FlightEffect->GetAsset()) FlightEffect->Activate();
	// finish setup before enabling collision
	Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
}

void APlayerFireballProjectile::HandleHit(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*, FVector, const FHitResult& Hit)
{
	if (OtherActor != GetOwner()) Impact(OtherActor, Hit.ImpactPoint);
}

void APlayerFireballProjectile::HandleOverlap(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*, int32, bool, const FHitResult&)
{
	if (OtherActor != GetOwner() && Cast<AEnemyCharacter>(OtherActor)) Impact(OtherActor, GetActorLocation());
}

void APlayerFireballProjectile::Impact(AActor* OtherActor, const FVector& Location)
{
	if (bImpacted) return;
	bImpacted = true;
	Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Movement->StopMovementImmediately();
	if (AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(OtherActor); Enemy && !Enemy->IsDead())
	{
		UGameplayStatics::ApplyDamage(Enemy, ImpactDamage, GetInstigatorController(), this, nullptr);
	}
	if (ImpactEffect) UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, ImpactEffect, Location);
	Destroy();
}
