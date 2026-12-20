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
#include "PlayerAbilityComponent.h"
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
	static ConstructorHelpers::FObjectFinder<USoundWave> LaserSound(TEXT("/Game/Sound/Sound_PlayerSpell_Laser.Sound_PlayerSpell_Laser"));
	SoundSpellLaser = LaserSound.Object;
}

bool ASkyLaserAttack::StartWarning(AEnemyCharacter* Caster, AActor* Target, const FEnemyAbility& Ability)
{
	if (!IsValid(Caster) || !IsValid(Target)) return false;
	FVector Feet = Target->GetActorLocation();
	if (const ACharacter* Character = Cast<ACharacter>(Target)) Feet.Z -= Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	return StartWarningAtLocation(Caster, Feet, Ability, Target);
}

bool ASkyLaserAttack::StartWarningAtLocation(APawn* Caster, const FVector& Location, const FEnemyAbility& Ability, AActor* IgnoreTarget)
{
	if (!IsValid(Caster)) return false;
	Source = Caster;
	WarningTarget = IgnoreTarget;
	Radius = FMath::Max(1.f, Ability.ImpactRadius);
	MaxHeight = FMath::Max(100.f, Ability.LaserHeight);
	Damage = FMath::Max(0.f, Ability.Damage);
	Duration = FMath::Max(0.05f, Ability.LaserDuration);
	const float WarningDuration = Ability.GetWindupDuration() + Ability.GetActiveDuration();
	TrackingDuration = FMath::Max(0.f, WarningDuration - FMath::Clamp(Ability.LaserLockInTime, 0.f, WarningDuration));
	WarningElapsed = 0.f;
	LaserEffect = Ability.LaserEffect;
	CameraShakeScale = FMath::Clamp(Ability.LaserCameraShakeScale, 0.f, 1.f);
	ScorchLifetime = FMath::Max(0.f, Ability.LaserScorchLifetime);
	if (!UpdateWarningLocation(Location, IgnoreTarget)) return false;
	MaterialInstance = UMaterialInstanceDynamic::Create(LaserMaterial, this);
	Beam->SetMaterial(0, MaterialInstance);
	if (GlyphClass)
	{
		const FVector UpOnGround = FVector::VectorPlaneProject(Caster->GetActorLocation() - GetActorLocation(), GroundNormal).GetSafeNormal();
		const FRotator Rotation = FRotationMatrix::MakeFromXZ(GroundNormal,
			UpOnGround.IsNearlyZero() ? FVector::ForwardVector : UpOnGround).Rotator();
		FActorSpawnParameters Spawn;
		Spawn.Owner = Caster;
		Glyph = GetWorld()->SpawnActor<AGlyphDrawActor>(GlyphClass, GetActorLocation() + GroundNormal, Rotation, Spawn);
		if (Glyph)
		{
			Glyph->SetActorScale3D(FVector(Radius / 110.f));
			Glyph->StartDrawing(WarningDuration);
		}
	}
	SetLifeSpan(WarningDuration + Duration + 2.f);
	SetActorTickEnabled(true);
	StartCastShake();
	if (Ability.CastSound) UGameplayStatics::PlaySoundAtLocation(this, Ability.CastSound, Caster->GetActorLocation());
	return true;
}

bool ASkyLaserAttack::HasLivingSource() const
{
	const APawn* Caster = Source.Get();
	const AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(Caster);
	const ASetCharacter* Player = Cast<ASetCharacter>(Caster);
	return IsValid(Caster) && (!Enemy || !Enemy->IsDead()) && (!Player || !Player->IsDead());
}

bool ASkyLaserAttack::UpdateWarningLocation(const FVector& Location, AActor* IgnoreTarget)
{
	APawn* Caster = Source.Get();
	if (!Caster) return false;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SkyLaserGround), false, Caster);
	if (Cast<APawn>(IgnoreTarget)) Params.AddIgnoredActor(IgnoreTarget);
	FHitResult Ground;
	if (!GetWorld()->LineTraceSingleByChannel(Ground, Location + FVector(0, 0, 50), Location - FVector(0, 0, 2000), ECC_Visibility, Params) || Ground.ImpactNormal.Z < 0.5f) return false;
	GroundNormal = Ground.ImpactNormal;
	SetActorLocation(Ground.ImpactPoint + GroundNormal * 3.f);
	Height = MaxHeight;
	FHitResult Ceiling;
	if (GetWorld()->LineTraceSingleByChannel(Ceiling, GetActorLocation(), GetActorLocation() + FVector(0, 0, Height), ECC_Visibility, Params)) Height = FMath::Max(1.f, Ceiling.Distance);
	if (IsValid(Glyph))
	{
		const FVector UpOnGround = FVector::VectorPlaneProject(Caster->GetActorLocation() - GetActorLocation(), GroundNormal).GetSafeNormal();
		const FRotator Rotation = FRotationMatrix::MakeFromXZ(GroundNormal, UpOnGround.IsNearlyZero() ? FVector::ForwardVector : UpOnGround).Rotator();
		// move the drawing without restarting any of its strokes
		Glyph->SetActorLocationAndRotation(GetActorLocation() + GroundNormal, Rotation);
	}
	return true;
}

void ASkyLaserAttack::UpdateWarningTarget()
{
	if (const ASetCharacter* Player = Cast<ASetCharacter>(Source.Get()))
	{
		FVector Point;
		AActor* Target = nullptr;
		if (const UPlayerAbilityComponent* Abilities = Player->GetAbilityComponent(); Abilities && Abilities->GetSkyLaserAim(Point, Target)) UpdateWarningLocation(Point, Target);
		return;
	}
	AActor* Target = WarningTarget.Get();
	if (!IsValid(Target)) return;
	FVector Feet = Target->GetActorLocation();
	if (const ACharacter* Character = Cast<ACharacter>(Target)) Feet.Z -= Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	UpdateWarningLocation(Feet, Target);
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
	APawn* Caster = Source.Get();
	if (bFired || !HasLivingSource()) return;
	bFired = true;
	Elapsed = 0.f;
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
	ApplyBeamDamage();
	UGameplayStatics::PlaySoundAtLocation(this, SoundSpellLaser, GetActorLocation(), 1.0f, 1.0f);
}

void ASkyLaserAttack::ApplyBeamDamage()
{
	APawn* Caster = Source.Get();
	if (!Caster) return;
	const bool bPlayerCast = Cast<ASetCharacter>(Caster) != nullptr;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SkyLaserObstruction), false, Caster);
	TArray<ACharacter*> Targets;
	for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
	{
		// characters cannot shield other targets inside the same column
		Params.AddIgnoredActor(*It);
		if (bPlayerCast ? Cast<AEnemyCharacter>(*It) != nullptr : Cast<ASetCharacter>(*It) != nullptr) Targets.Add(*It);
	}
	for (ACharacter* Target : Targets)
	{
		const TWeakObjectPtr<AActor> Key(Target);
		if (!IsValid(Target) || DamagedTargets.Contains(Key)) continue;
		const AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(Target);
		const ASetCharacter* Player = Cast<ASetCharacter>(Target);
		if ((Enemy && Enemy->IsDead()) || (Player && (Player->IsDead() || Player->IsDodging()))) continue;
		const UCapsuleComponent* Capsule = Target->GetCapsuleComponent();
		const FVector Location = Enemy ? Enemy->GetCombatTargetLocation() : Target->GetActorLocation();
		if (FVector::DistSquared2D(Location, GetActorLocation()) > FMath::Square(Radius + Capsule->GetScaledCapsuleRadius()) ||
			Location.Z + Capsule->GetScaledCapsuleHalfHeight() < GetActorLocation().Z ||
			Location.Z - Capsule->GetScaledCapsuleHalfHeight() > GetActorLocation().Z + Height) continue;
		if (GetWorld()->LineTraceTestByChannel(GetActorLocation() + FVector(0, 0, 10), Location, ECC_Visibility, Params)) continue;
		// entry during the beam can hit once; invulnerable dodges do not consume that hit
		if (UGameplayStatics::ApplyDamage(Target, Damage, Caster->GetController(), Caster, nullptr) > 0.f) DamagedTargets.Add(Key);
	}
}

void ASkyLaserAttack::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!HasLivingSource()) { Destroy(); return; }
	if (!bFired)
	{
		WarningElapsed += FMath::Max(0.f, DeltaSeconds);
		if (WarningElapsed < TrackingDuration) UpdateWarningTarget();
		return;
	}
	Elapsed += DeltaSeconds;
	if (Elapsed <= Duration) ApplyBeamDamage();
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
