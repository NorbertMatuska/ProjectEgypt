#include "AI/SnakeSpitProjectile.h"
#include "AI/SnakeBoss.h"
#include "SetCharacter.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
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
	Movement->bRotationFollowsVelocity = false;
	Movement->bForceSubStepping = true;
	Movement->ProjectileGravityScale = 0.2f;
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
	// expired projectiles also start recovery
	if (Reason == EEndPlayReason::Destroyed)
	{
		if (ASnakeBoss* Boss = Cast<ASnakeBoss>(GetOwner()); IsValid(Boss) && !Boss->IsActorBeingDestroyed()) Boss->NotifySpitResolved(this);
	}
	Super::EndPlay(Reason);
}

void ASnakeSpitProjectile::Launch(const FVector& Velocity, const FSnakeSpitSettings& Settings, bool bLeavePuddle, UMaterialInterface* Material, UNiagaraSystem* ImpactEffect, bool bVisualOnly)
{
	SpitSettings = Settings;
	bCreatesPuddle = bLeavePuddle;
	ImpactVFX = ImpactEffect;
	if (Material) Visual->SetMaterial(0, Material);
	Movement->ProjectileGravityScale = FMath::Max(0.f, Settings.GravityScale);
	Movement->Velocity = Velocity;
	Movement->Activate();
	if (bVisualOnly)
	{
		SetLifeSpan(0.8f);
	}
	else
	{
		Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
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
	if (OtherActor != GetOwner()) Impact(Hit.ImpactPoint);
}

void ASnakeSpitProjectile::HandleOverlap(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*, int32, bool, const FHitResult&)
{
	ASetCharacter* Player = Cast<ASetCharacter>(OtherActor);
	if (bHasImpacted || !Player || Player->IsDead() || Player->IsDodging()) return;
	// generic damage bypasses guard; the projectile has to be dodged
	UGameplayStatics::ApplyDamage(Player, FMath::Max(0.f, SpitSettings.Damage), GetInstigatorController(), this, nullptr);
	Impact(Player->GetActorLocation());
}

void ASnakeSpitProjectile::Impact(const FVector& Location)
{
	if (bHasImpacted) return;
	bHasImpacted = true;
	Movement->StopMovementImmediately();
	Movement->Deactivate();
	Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (ImpactVFX) UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, ImpactVFX, Location);
	if (ASnakeBoss* Boss = Cast<ASnakeBoss>(GetOwner()); IsValid(Boss)) Boss->NotifySpitResolved(this);
	if (!bCreatesPuddle)
	{
		Destroy();
		return;
	}
	FHitResult Floor;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SnakePuddleFloor), false, this);
	Params.AddIgnoredActor(GetOwner());
	Params.AddIgnoredActor(UGameplayStatics::GetPlayerPawn(this, 0));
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
	SetLifeSpan(FMath::Max(0.1f, SpitSettings.Duration));
	// leave a grace interval after impact instead of dealing two hits at once
	GetWorldTimerManager().SetTimer(PuddleTimer, this, &ThisClass::DamagePuddle, FMath::Max(0.1f, SpitSettings.TickInterval), true);
}

void ASnakeSpitProjectile::DamagePuddle()
{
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
