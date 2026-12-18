#include "AI/SkyLaserAttack.h"

#include "AI/EnemyCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GlyphDrawActor.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "SetCharacter.h"
#include "UObject/ConstructorHelpers.h"
#include "Camera/CameraShakeBase.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "NiagaraSystem.h"
#include "NiagaraFunctionLibrary.h"

ASkyLaserAttack::ASkyLaserAttack()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Beam = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Beam"));
	Beam->SetupAttachment(RootComponent);
	Beam->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Beam->SetGenerateOverlapEvents(false);
	Beam->SetCanEverAffectNavigation(false);
	Beam->SetCastShadow(false);
	Beam->SetReceivesDecals(false);
	Beam->SetVisibility(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	Beam->SetStaticMesh(Cylinder.Object);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Game/efekty/NS_SkyLaser/M_SkyLaser.M_SkyLaser"));
	LaserMaterial = Material.Object;
	static ConstructorHelpers::FClassFinder<AGlyphDrawActor> Rune(TEXT("/Game/efekty/NS_Glyphs/BP_SkyGlyph"));
	GlyphClass = Rune.Class;
	static ConstructorHelpers::FClassFinder<UCameraShakeBase> Shake(TEXT("/Game/Player/Abilities/BP_FireballImpactShake"));
	CameraShake = Shake.Class;
	static ConstructorHelpers::FClassFinder<UCameraShakeBase> CastShake(TEXT("/Game/efekty/NS_SkyLaser/BP_SkyLaserCastShake"));
	CastCameraShake = CastShake.Class;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Scorch(TEXT("/Game/efekty/NS_SkyLaser/M_SkyLaserScorch.M_SkyLaserScorch"));
	ScorchMaterial = Scorch.Object;
}

bool ASkyLaserAttack::StartWarning(AEnemyCharacter* Caster, AActor* Target, const FEnemyAbility& Ability)
{
	if (!IsValid(Caster) || !IsValid(Target)) return false;
	Source = Caster;
	Radius = FMath::Max(1.f, Ability.ImpactRadius);
	Height = FMath::Max(100.f, Ability.LaserHeight);
	Damage = FMath::Max(0.f, Ability.Damage);
	Duration = FMath::Max(0.05f, Ability.LaserDuration);
	LaserEffect = Ability.LaserEffect;
	CameraShakeScale = FMath::Clamp(Ability.LaserCameraShakeScale, 0.f, 1.f);
	ScorchLifetime = FMath::Max(0.f, Ability.LaserScorchLifetime);
	FVector Feet = Target->GetActorLocation();
	if (const ACharacter* Character = Cast<ACharacter>(Target))
	{
		Feet.Z -= Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SkyLaserGround), false, Caster);
	Params.AddIgnoredActor(Target);
	FHitResult Ground;
	if (!GetWorld()->LineTraceSingleByChannel(Ground, Feet + FVector(0, 0, 50), Feet - FVector(0, 0, 2000), ECC_Visibility, Params) ||
		Ground.ImpactNormal.Z < 0.5f)
	{
		return false;
	}
	// lock the warning to the ground so the player can leave it behind
	SetActorLocation(Ground.ImpactPoint + Ground.ImpactNormal * 3.f);
	FHitResult Ceiling;
	if (GetWorld()->LineTraceSingleByChannel(Ceiling, GetActorLocation(), GetActorLocation() + FVector(0, 0, Height), ECC_Visibility, Params))
	{
		Height = FMath::Max(1.f, Ceiling.Distance);
	}
	MaterialInstance = UMaterialInstanceDynamic::Create(LaserMaterial, this);
	Beam->SetMaterial(0, MaterialInstance);
	if (GlyphClass)
	{
		const FVector UpOnGround = FVector::VectorPlaneProject(Caster->GetActorLocation() - GetActorLocation(), Ground.ImpactNormal).GetSafeNormal();
		const FRotator Rotation = FRotationMatrix::MakeFromXZ(Ground.ImpactNormal,
			UpOnGround.IsNearlyZero() ? FVector::ForwardVector : UpOnGround).Rotator();
		FActorSpawnParameters Spawn;
		Spawn.Owner = Caster;
		Glyph = GetWorld()->SpawnActor<AGlyphDrawActor>(GlyphClass, GetActorLocation() + Ground.ImpactNormal, Rotation, Spawn);
		if (Glyph)
		{
			Glyph->SetActorScale3D(FVector(Radius / 110.f));
			Glyph->StartDrawing(Ability.GetWindupDuration() + Ability.GetActiveDuration());
		}
	}
	SetLifeSpan(Ability.GetWindupDuration() + Ability.GetActiveDuration() + Duration + 2.f);
	StartCastShake();
	return true;
}

void ASkyLaserAttack::StartCastShake()
{
	if (!CastCameraShake || CameraShakeScale <= 0.f) return;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* Player = It->Get();
		if (!Player || !Player->IsLocalController() || !Player->PlayerCameraManager) continue;
		const float Distance = FVector::Dist(Player->PlayerCameraManager->GetCameraLocation(), GetActorLocation());
		const float Falloff = 1.f - FMath::Clamp((Distance - Radius) / 1400.f, 0.f, 1.f);
		if (Falloff > 0.f)
		{
			if (UCameraShakeBase* Shake = Player->PlayerCameraManager->StartCameraShake(CastCameraShake, CameraShakeScale * 0.75f * Falloff * Falloff))
			{
				ActiveCastShakes.Add(Shake);
			}
		}
	}
}

void ASkyLaserAttack::Fire()
{
	AEnemyCharacter* Caster = Source.Get();
	if (bFired || !Caster || Caster->IsDead()) return;
	bFired = true;
	if (IsValid(Glyph))
	{
		if (Glyph->LeaveGroundImprint(ScorchMaterial, ScorchLifetime, 2.f))
		{
			// keep the brush mark close to the floor after the warning light goes out
			Glyph->AddActorWorldOffset(-Glyph->GetActorForwardVector() * 3.5f);
			Glyph->SetOwner(nullptr);
			Glyph = nullptr;
		}
		else Glyph->FadeOut();
	}
	Beam->SetRelativeLocation(FVector(0, 0, Height * 0.5f));
	Beam->SetRelativeScale3D(FVector(Radius / 50.f, Radius / 50.f, Height / 100.f));
	Beam->SetVisibility(!LaserEffect);
	if (LaserEffect)
	{
		// the one-shot effect finishes naturally after the beam fades
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, LaserEffect, GetActorLocation());
	}
	if (CameraShake && CameraShakeScale > 0.f)
	{
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			APlayerController* Player = It->Get();
			if (!Player || !Player->IsLocalController() || !Player->PlayerCameraManager) continue;
			const float Distance = FVector::Dist(Player->PlayerCameraManager->GetCameraLocation(), GetActorLocation());
			const float Falloff = 1.f - FMath::Clamp((Distance - Radius) / 1400.f, 0.f, 1.f);
			if (Falloff > 0.f) Player->PlayerCameraManager->StartCameraShake(CameraShake, CameraShakeScale * Falloff * Falloff);
		}
	}
	SetActorTickEnabled(true);
	SetLifeSpan(Duration);
	for (TActorIterator<ASetCharacter> It(GetWorld()); It; ++It)
	{
		ASetCharacter* Player = *It;
		const UCapsuleComponent* Capsule = Player->GetCapsuleComponent();
		const FVector Location = Player->GetActorLocation();
		if (Player->IsDead() || FVector::DistSquared2D(Location, GetActorLocation()) > FMath::Square(Radius + Capsule->GetScaledCapsuleRadius()) ||
			Location.Z + Capsule->GetScaledCapsuleHalfHeight() < GetActorLocation().Z ||
			Location.Z - Capsule->GetScaledCapsuleHalfHeight() > GetActorLocation().Z + Height)
		{
			continue;
		}
		FCollisionQueryParams Params(SCENE_QUERY_STAT(SkyLaserObstruction), false, Caster);
		Params.AddIgnoredActor(Player);
		if (!GetWorld()->LineTraceTestByChannel(GetActorLocation() + FVector(0, 0, 10), Location, ECC_Visibility, Params))
		{
			// area damage bypasses guard; the player's dodge still grants protection
			UGameplayStatics::ApplyDamage(Player, Damage, Caster->GetController(), Caster, nullptr);
		}
	}
}

void ASkyLaserAttack::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Elapsed += DeltaSeconds;
	const float Progress = FMath::Clamp(Elapsed / Duration, 0.f, 1.f);
	if (MaterialInstance) MaterialInstance->SetScalarParameterValue(TEXT("Opacity"), 0.65f * (1.f - Progress * Progress));
}

void ASkyLaserAttack::EndPlay(const EEndPlayReason::Type Reason)
{
	for (const TWeakObjectPtr<UCameraShakeBase>& WeakShake : ActiveCastShakes)
	{
		if (UCameraShakeBase* Shake = WeakShake.Get())
		{
			if (APlayerCameraManager* Camera = Shake->GetCameraManager()) Camera->StopCameraShake(Shake, false);
		}
	}
	ActiveCastShakes.Reset();
	if (IsValid(Glyph)) Glyph->Destroy();
	Super::EndPlay(Reason);
}
