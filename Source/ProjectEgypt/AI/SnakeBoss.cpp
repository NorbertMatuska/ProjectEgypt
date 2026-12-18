#include "AI/SnakeBoss.h"
#include "SetCharacter.h"
#include "StaffCombatComponent.h"
#include "HealthComponent.h"
#include "PoisonDamageType.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/Text/STextBlock.h"
#include "UObject/ConstructorHelpers.h"
#include "GlyphDrawActor.h"
#include "Camera/PlayerCameraManager.h"

ASnakeBoss::ASnakeBoss()
{
	static ConstructorHelpers::FClassFinder<AGlyphDrawActor> PoisonRune(TEXT("/Game/efekty/NS_Glyphs/BP_PoisonGlyph"));
	if (PoisonRune.Succeeded()) PoisonGlyphClass = PoisonRune.Class;
	PrimaryActorTick.bCanEverTick = true;
	AIControllerClass = nullptr;
	AutoPossessAI = EAutoPossessAI::Disabled;
	Abilities.Empty();
	GetCharacterMovement()->bUseControllerDesiredRotation = false;
	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCapsuleComponent()->InitCapsuleSize(80.f, 80.f);
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	PlaceholderBody->SetVisibility(false);
	PlaceholderNose->SetVisibility(false);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetCollisionObjectType(ECC_WorldDynamic);
	GetMesh()->SetCollisionResponseToAllChannels(ECR_Ignore);
	GetMesh()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	// fixed blockers keep moving jaws and coils from trapping the player
	BodyCollision = CreateDefaultSubobject<UCapsuleComponent>(TEXT("BodyCollision"));
	BodyCollision->SetupAttachment(GetRootComponent());
	BodyCollision->InitCapsuleSize(60.f, 400.f);
	BodyCollision->SetRelativeLocation(FVector(-60.f, 0.f, -20.f));
	BodyCollision->SetRelativeRotation(FRotator(90.f, 0.f, 0.f));
	HeadCollision = CreateDefaultSubobject<UCapsuleComponent>(TEXT("HeadCollision"));
	HeadCollision->SetupAttachment(GetRootComponent());
	HeadCollision->InitCapsuleSize(110.f, 145.f);
	for (UCapsuleComponent* Blocker : { BodyCollision.Get(), HeadCollision.Get() })
	{
		Blocker->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Blocker->SetCollisionObjectType(ECC_WorldDynamic);
		Blocker->SetCollisionResponseToAllChannels(ECR_Ignore);
		Blocker->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		Blocker->CanCharacterStepUpOn = ECB_No;
		Blocker->SetCanEverAffectNavigation(false);
	}

	HeadHitbox = CreateDefaultSubobject<USphereComponent>(TEXT("HeadHitbox"));
	HeadHitbox->SetupAttachment(GetMesh(), HeadBone);
	// imported bone scale must not enlarge the gameplay hitbox
	HeadHitbox->SetAbsolute(false, true, true);
	HeadHitbox->InitSphereRadius(70.f);
	HeadHitbox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HeadHitbox->SetCollisionObjectType(ECC_Pawn);
	HeadHitbox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HeadHitbox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	HeadHitbox->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Overlap);
	HeadHitbox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HeadHitbox->ComponentTags.Add(TEXT("LockOnPoint"));

	SpitCharge = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SpitCharge"));
	SpitCharge->SetupAttachment(HeadHitbox);
	SpitCharge->SetAbsolute(false, false, true);
	SpitCharge->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SpitCharge->SetRelativeScale3D(FVector(0.15f));
	SpitCharge->SetVisibility(false);
	SpitCharge->SetHiddenInGame(true);
	SpitChargeEffect = CreateDefaultSubobject<UNiagaraComponent>(TEXT("SpitChargeEffect"));
	SpitChargeEffect->SetupAttachment(HeadHitbox);
	SpitChargeEffect->SetAbsolute(false, true, true);
	SpitChargeEffect->SetAutoActivate(false);
	OverheadWidget->SetupAttachment(HeadHitbox);
	OverheadWidget->SetAbsolute(false, false, true);
	OverheadWidget->SetRelativeLocation(FVector(0.f, 0.f, 110.f));
}

void ASnakeBoss::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	HeadHitbox->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, HeadBone);
	HeadHitbox->ComponentTags.AddUnique(TEXT("LockOnPoint"));
	HeadHitbox->SetWorldScale3D(FVector::OneVector);
	ConfigureCollision();
	SpitCharge->SetVisibility(false);
}

void ASnakeBoss::BeginPlay()
{
	Super::BeginPlay();
	HeadHitbox->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, HeadBone);
	HeadHitbox->ComponentTags.AddUnique(TEXT("LockOnPoint"));
	GetCharacterMovement()->DisableMovement();
	ConfigureCollision();
	PreviousLocation = GetActorLocation();
	if (!MovementAnimation) MovementAnimation = IdleAnimation;
	ReturnToIdle();
	UpdateHealthDisplay(0.f);
	OnPhaseChanged.Broadcast(CurrentPhase, PhaseCount);
}

void ASnakeBoss::EndPlay(const EEndPlayReason::Type Reason)
{
	UpdateSpitCharge(false);
	RemoveBossHUD();
	ClearSpit();
	Super::EndPlay(Reason);
}

void ASnakeBoss::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const bool bMoved = !GetActorLocation().Equals(PreviousLocation, 0.1f);
	PreviousLocation = GetActorLocation();
	UpdateHealthDisplay(DeltaSeconds);
	UpdatePoisonGlyph();
	if (bIsDead) return;
	BiteCooldownLeft = FMath::Max(0.f, BiteCooldownLeft - DeltaSeconds);
	SpitCooldownLeft = FMath::Max(0.f, SpitCooldownLeft - DeltaSeconds);
	RainCooldownLeft = FMath::Max(0.f, RainCooldownLeft - DeltaSeconds);
	ActiveSpit.RemoveAll([](const TObjectPtr<ASnakeSpitProjectile>& Spit) { return !IsValid(Spit); });
	for (auto It = PuddleExposure.CreateIterator(); It; ++It)
	{
		const ASetCharacter* Player = It.Key().Get();
		if (!IsValid(Player) || !ActiveSpit.ContainsByPredicate([Player](const TObjectPtr<ASnakeSpitProjectile>& Spit)
		{
			return IsValid(Spit) && Spit->ContainsPlayer(Player);
		}))
		{
			It.RemoveCurrent();
		}
	}
	if (Action == ESnakeBossAction::PhaseTransition) return;
	if (Action == ESnakeBossAction::Staggered)
	{
		ActionTime += DeltaSeconds;
		if (ActionTime >= ActionDuration) ReturnToIdle();
		return;
	}
	ASetCharacter* Target = Cast<ASetCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	if (!IsValid(Target) || Target->IsDead() || FVector::DistSquared2D(Target->GetActorLocation(), GetCombatTargetLocation()) > FMath::Square(EngageRange))
	{
		if (bEngaged)
		{
			ClearSpit();
			ReturnToIdle();
		}
		bEngaged = false;
		return;
	}
	bEngaged = true;
	CreateBossHUD(Target);
	Target->RefreshCombat();
	if (Action == ESnakeBossAction::Recovering)
	{
		ActionTime += DeltaSeconds;
		if (GetWorld()->GetTimeSeconds() >= RecoveryEndsAt) ReturnToIdle();
		return;
	}
	if (Action == ESnakeBossAction::Idle)
	{
		if (bMoved != bPlayingMovementAnimation) PlayIdleAnimation(bMoved);
		UpdateFacing(Target, DeltaSeconds);
		FHitResult BiteHit;
		const bool bCanBite = BiteAnimation && BiteCooldownLeft <= 0.f &&
			FindBiteHit(Target, GetBiteOrigin(), GetActorForwardVector(), BiteHit);
		const bool bCanSpit = SpitAnimation && SpitCooldownLeft <= 0.f;
		SelectAttack(bCanBite, bCanSpit);
		return;
	}
	ActionTime += DeltaSeconds;
	if (Action == ESnakeBossAction::PoisonRain)
	{
		UpdatePoisonRain(Target);
		return;
	}
	const float AimCutoff = Action == ESnakeBossAction::Bite ? ReleaseTime - 0.2f : ReleaseTime;
	if (ActionTime < AimCutoff)
	{
		UpdateFacing(Target, DeltaSeconds);
		if (Action == ESnakeBossAction::Bite)
		{
			BiteStart = GetBiteOrigin();
			BiteDirection = GetActorForwardVector();
		}
	}
	if (Action == ESnakeBossAction::Spit && !bReleased)
	{
		UpdateSpitCharge(true, FMath::Lerp(0.5f, 1.25f, FMath::Clamp(ActionTime / FMath::Max(0.01f, ReleaseTime), 0.f, 1.f)));
	}
	if (!bReleased && ActionTime >= ReleaseTime)
	{
		bReleased = true;
		UpdateSpitCharge(false);
		if (Action == ESnakeBossAction::Bite) ResolveBite(Target);
		else if (Action == ESnakeBossAction::Spit) ReleaseSpit(Target);
		if (bIsDead || Action == ESnakeBossAction::Staggered || Action == ESnakeBossAction::PhaseTransition) return;
		if (Action == ESnakeBossAction::Bite && !bBiteSpitPending)
		{
			BeginRecovery(BiteRecovery, 1);
			return;
		}
	}
	if (Action == ESnakeBossAction::Bite && bBiteSpitPending && ActionTime >= ActionDuration)
	{
		// a parried bite still leads into the combo's spit
		StartAction(ESnakeBossAction::Spit, true);
	}
}

void ASnakeBoss::SelectAttack(bool bCanBite, bool bCanSpit)
{
	if (CurrentPhase == 1)
	{
		const float BiteWeight = bCanBite ? FMath::Max(0.f, PhaseOneBiteWeight) : 0.f;
		const float SpitWeight = bCanSpit ? FMath::Max(0.f, PhaseOneSpitWeight) : 0.f;
		const float ComboWeight = bCanBite && bCanSpit ? FMath::Max(0.f, PhaseOneBiteSpitWeight) : 0.f;
		const float Total = BiteWeight + SpitWeight + ComboWeight;
		if (Total > 0.f)
		{
			const float Roll = FMath::FRand() * Total;
			if (Roll < SpitWeight) StartAction(ESnakeBossAction::Spit);
			else StartAction(ESnakeBossAction::Bite, Roll >= SpitWeight + BiteWeight);
			return;
		}
	}
	else
	{
		const float BiteWeight = bCanBite ? FMath::Max(0.f, PhaseTwoBiteWeight) : 0.f;
		const float SpitWeight = bCanSpit ? FMath::Max(0.f, PhaseTwoSpitWeight) : 0.f;
		const float RainWeight = BiteAnimation && RainCooldownLeft <= 0.f ? FMath::Max(0.f, PhaseTwoRainWeight) : 0.f;
		const float Total = BiteWeight + SpitWeight + RainWeight;
		if (Total > 0.f)
		{
			const float Roll = FMath::FRand() * Total;
			if (Roll < RainWeight) StartPoisonRain();
			else if (Roll < RainWeight + SpitWeight) StartAction(ESnakeBossAction::Spit);
			else StartAction(ESnakeBossAction::Bite);
			return;
		}
	}
	if (bCanBite && (!bCanSpit || FMath::FRand() < 0.75f)) StartAction(ESnakeBossAction::Bite);
	else if (bCanSpit) StartAction(ESnakeBossAction::Spit);
}

void ASnakeBoss::StartAction(ESnakeBossAction NewAction, bool bCombo)
{
	UAnimSequence* Clip = NewAction == ESnakeBossAction::Bite ? BiteAnimation : SpitAnimation;
	if (!Clip) return;
	Action = NewAction;
	ActionTime = 0.f;
	bReleased = false;
	const bool bBite = Action == ESnakeBossAction::Bite;
	bBiteSpitPending = bBite && bCombo;
	bSpitIsCombo = !bBite && bCombo;
	bPatternEmissionFinished = false;
	PendingPatternImpacts.Reset();
	const float ClipReleaseTime = Clip->GetPlayLength() * FMath::Clamp(bBite ? BiteImpactFraction : SpitReleaseFraction, 0.f, 1.f);
	const float PlayRate = !bBite && bCombo ? FMath::Max(0.01f, ClipReleaseTime / FMath::Max(0.1f, BiteSpitWindup)) : 1.f;
	ReleaseTime = ClipReleaseTime / PlayRate;
	ActionDuration = Clip->GetPlayLength() / PlayRate;
	if (bBiteSpitPending) ActionDuration = ReleaseTime + FMath::Max(0.05f, BiteSpitFollowUpDelay);
	BiteStart = GetBiteOrigin();
	BiteDirection = GetActorForwardVector();
	if (bBite) BiteCooldownLeft = FMath::Max(0.f, BiteCooldown);
	else SpitCooldownLeft = FMath::Max(0.f, CurrentPhase == 1 ? PhaseOneSpitCooldown : SpitCooldown);
	GetMesh()->bPauseAnims = false;
	GetMesh()->PlayAnimation(Clip, false);
	GetMesh()->SetPlayRate(PlayRate);
	UpdateSpitCharge(!bBite, 0.5f);
	if (!bBite) StartPoisonGlyph(ReleaseTime);
}

void ASnakeBoss::StartPoisonRain()
{
	if (!BiteAnimation) return;
	Action = ESnakeBossAction::PoisonRain;
	ActionTime = 0.f;
	bBiteSpitPending = false;
	bReleased = false;
	bSpitIsCombo = false;
	bPatternEmissionFinished = false;
	PendingPatternImpacts.Reset();
	NextRainWaveTime = FMath::Max(0.1f, RainWindup);
	ActionDuration = NextRainWaveTime + FMath::Max(0.5f, RainDuration);
	RainCooldownLeft = FMath::Max(0.f, RainCooldown);
	GetMesh()->bPauseAnims = false;
	GetMesh()->PlayAnimation(BiteAnimation, false);
	GetMesh()->SetPlayRate(0.f);
	GetMesh()->SetPosition(0.f, false);
	UpdateSpitCharge(true, 0.8f);
	StartPoisonGlyph(RainWindup);
}

void ASnakeBoss::UpdatePoisonRain(ASetCharacter* Target)
{
	const float RainEnd = FMath::Max(0.1f, RainWindup) + FMath::Max(0.5f, RainDuration);
	const FFrameRate FrameRate = BiteAnimation->GetSamplingFrameRate();
	const float ClipLength = BiteAnimation->GetPlayLength();
	const float LoopStart = FMath::Clamp(float(FrameRate.AsSeconds(FFrameTime(FMath::Max(0, RainLoopStartFrame)))), 0.f, ClipLength);
	const float LoopEnd = FMath::Clamp(float(FrameRate.AsSeconds(FFrameTime(FMath::Max(RainLoopStartFrame, RainLoopEndFrame)))), LoopStart, ClipLength);
	float Position = FMath::Min(ActionTime, LoopStart);
	if (ActionTime >= RainEnd)
	{
		if (!bReleased)
		{
			bReleased = true;
			GetMesh()->SetPosition(LoopEnd, false);
			GetMesh()->SetPlayRate(1.f);
		}
	}
	else if (ActionTime >= LoopStart)
	{
		// alternate the rain poses
		const int32 Pose = FMath::FloorToInt((ActionTime - LoopStart) / FMath::Max(0.05f, RainPoseHoldTime));
		Position = Pose % 2 == 0 ? LoopStart : LoopEnd;
	}
	if (ActionTime < RainEnd) GetMesh()->SetPosition(Position, false);
	UpdateSpitCharge(ActionTime < RainEnd, 0.8f);
	while (ActionTime >= NextRainWaveTime && NextRainWaveTime < RainEnd)
	{
		SpawnRainWave(Target);
		NextRainWaveTime += FMath::Max(0.1f, RainInterval);
	}
	if (NextRainWaveTime >= RainEnd) bPatternEmissionFinished = true;
	TryBeginPatternRecovery();
}

void ASnakeBoss::SpawnRainWave(ASetCharacter* Target)
{
	// keep warnings fixed after they appear
	MarkRainPuddle(Target->GetActorLocation());
	MarkRainPuddle(GetBiteOrigin() + GetActorForwardVector() * FMath::FRandRange(250.f, 1100.f) +
		GetActorRightVector() * FMath::FRandRange(-650.f, 650.f));
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.Instigator = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ASnakeSpitProjectile* SkySpit = GetWorld()->SpawnActor<ASnakeSpitProjectile>(GetMouthLocation(), FRotator::ZeroRotator, Params))
	{
		FSnakeSpitSettings VisualSettings = SpitSettings;
		VisualSettings.GravityScale = 0.f;
		SkySpit->SetFlightEffects(SpitHeadEffect, SpitTrailEffect, SpitHeadScale);
		SkySpit->Launch(FVector(0.f, 0.f, 1200.f), VisualSettings, false, SpitMaterial, nullptr, true);
		ActiveSpit.Add(SkySpit);
	}
}

void ASnakeBoss::MarkRainPuddle(const FVector& Location)
{
	FHitResult Floor;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SnakeRainFloor), false, this);
	Params.AddIgnoredActor(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!GetWorld()->LineTraceSingleByChannel(Floor, Location + FVector(0.f, 0.f, 1500.f),
		Location - FVector(0.f, 0.f, 2000.f), ECC_Visibility, Params) || Floor.ImpactNormal.Z < 0.6f) return;
	FActorSpawnParameters Spawn;
	Spawn.Owner = this;
	Spawn.Instigator = this;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ASnakeSpitProjectile* Puddle = GetWorld()->SpawnActor<ASnakeSpitProjectile>(Floor.ImpactPoint, FRotator::ZeroRotator, Spawn))
	{
		ActiveSpit.Add(Puddle);
		PendingPatternImpacts.Add(Puddle);
		Puddle->SetPuddleEffect(SpitPuddleEffect);
		Puddle->WarnPuddle(Floor.ImpactPoint, SpitSettings, RainWarningDuration, SpitMaterial, SpitImpactEffect);
	}
}

float ASnakeBoss::GetRecoveryDuration(float MinimumDuration, int32 CounterHits, float ApproachAllowance) const
{
	float SwingTime = 0.f;
	const ASetCharacter* Player = Cast<ASetCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	const UStaffCombatComponent* Combat = Player ? Player->GetStaffCombat() : nullptr;
	if (Combat)
	{
		for (int32 Index = 0; Index < FMath::Min(CounterHits, Combat->Combo.Num()); ++Index)
		{
			if (Combat->Combo[Index].Animation) SwingTime += Combat->Combo[Index].Animation->GetPlayLength();
		}
	}
	return FMath::Max(FMath::Max(0.05f, MinimumDuration), SwingTime + FMath::Max(0.f, RecoveryInputAllowance) + FMath::Max(0.f, ApproachAllowance));
}

void ASnakeBoss::BeginRecovery(float MinimumDuration, int32 CounterHits, float ApproachAllowance)
{
	if (bIsDead || Action == ESnakeBossAction::PhaseTransition || Action == ESnakeBossAction::Recovering) return;
	if (Action == ESnakeBossAction::PoisonRain) GetMesh()->SetPlayRate(1.f);
	Action = ESnakeBossAction::Recovering;
	ActionTime = 0.f;
	ActionDuration = GetRecoveryDuration(MinimumDuration, CounterHits, ApproachAllowance);
	RecoveryEndsAt = GetWorld()->GetTimeSeconds() + ActionDuration;
	bBiteSpitPending = false;
	bPatternEmissionFinished = false;
	UpdateSpitCharge(false);
}

void ASnakeBoss::TryBeginPatternRecovery()
{
	if (!bPatternEmissionFinished || !PendingPatternImpacts.IsEmpty()) return;
	if (Action == ESnakeBossAction::Spit) BeginRecovery(bSpitIsCombo ? BiteSpitRecovery : SpitRecovery, bSpitIsCombo ? 2 : 1);
	else if (Action == ESnakeBossAction::PoisonRain) BeginRecovery(RainRecovery, 3, RainApproachAllowance);
}

void ASnakeBoss::NotifySpitResolved(ASnakeSpitProjectile* Projectile)
{
	// landing resolves the attack; the puddle can keep dealing poison afterward
	if (PendingPatternImpacts.Remove(Projectile) == 0) return;
	TryBeginPatternRecovery();
}

void ASnakeBoss::ReturnToIdle()
{
	Action = ESnakeBossAction::Idle;
	RecoveryEndsAt = 0.0;
	ActionTime = 0.f;
	bReleased = false;
	bBiteSpitPending = false;
	bSpitIsCombo = false;
	bPatternEmissionFinished = false;
	PendingPatternImpacts.Reset();
	UpdateSpitCharge(false);
	PlayIdleAnimation(false);
}

void ASnakeBoss::PlayIdleAnimation(bool bMoving)
{
	bPlayingMovementAnimation = bMoving && MovementAnimation;
	UAnimSequence* Clip = bPlayingMovementAnimation ? MovementAnimation : IdleAnimation;
	GetMesh()->bPauseAnims = false;
	if (Clip)
	{
		const bool bLoop = bPlayingMovementAnimation || bLoopIdleAnimation;
		GetMesh()->PlayAnimation(Clip, bLoop);
		GetMesh()->SetPosition(0.f, false);
		GetMesh()->SetPlayRate(bLoop ? 1.f : 0.f);
	}
}

void ASnakeBoss::ConfigureCollision()
{
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (!GetMesh()->GetSkeletalMeshAsset() || !GetMesh()->DoesSocketExist(HeadBone)) return;
	const float Size = FMath::Max(0.1f, BossSize);
	const float Ground = -GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	const float MeshScale = 10.f * Size;
	const float MeshBottom = GetMesh()->GetSkeletalMeshAsset()->GetBounds().GetBox().Min.Z;
	GetMesh()->SetRelativeScale3D(FVector(MeshScale));
	GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, Ground - MeshBottom * MeshScale));
	const FVector HeadOffset = GetActorTransform().InverseTransformPosition(GetMesh()->GetSocketLocation(HeadBone));
	RestingMouthOffset = HeadOffset + FVector(MouthForwardOffset * Size, 0.f, 0.f);
	BodyCollision->SetCapsuleSize(60.f * Size, 400.f * Size);
	BodyCollision->SetRelativeLocation(FVector(-60.f * Size, 0.f, Ground + 60.f * Size));
	const float HalfHeight = FMath::Max(110.f * Size, (HeadOffset.Z + HeadHitRadius * Size - Ground) * 0.5f);
	HeadCollision->SetCapsuleSize(110.f * Size, HalfHeight);
	HeadCollision->SetRelativeLocation(FVector(HeadOffset.X, HeadOffset.Y, Ground + HalfHeight));
	HeadCollision->SetCollisionObjectType(ECC_Pawn);
	HeadHitbox->SetSphereRadius(FMath::Max(1.f, HeadHitRadius * Size * GetActorScale3D().GetMax()));
}

void ASnakeBoss::UpdateFacing(ASetCharacter* Target, float DeltaSeconds)
{
	const FVector Direction = Target->GetActorLocation() - GetActorLocation();
	const float Yaw = FMath::FixedTurn(GetActorRotation().Yaw, Direction.Rotation().Yaw, FMath::Max(0.f, TurnSpeed) * DeltaSeconds);
	const FQuat Turn = FRotator(0.f, Yaw, 0.f).Quaternion() * GetActorQuat().Inverse();
	for (const UCapsuleComponent* Blocker : { BodyCollision.Get(), HeadCollision.Get() })
	{
		const FVector NextPosition = GetActorLocation() + Turn.RotateVector(Blocker->GetComponentLocation() - GetActorLocation());
		if (Target->GetCapsuleComponent()->OverlapComponent(NextPosition, Turn * Blocker->GetComponentQuat(), Blocker->GetCollisionShape())) return;
	}
	SetActorRotation(FRotator(0.f, Yaw, 0.f));
}

FVector ASnakeBoss::GetMouthLocation() const
{
	return GetCombatTargetLocation() + GetActorForwardVector() * MouthForwardOffset * FMath::Max(0.1f, BossSize) * GetActorScale3D().GetMax();
}

FVector ASnakeBoss::GetBiteOrigin() const
{
	FVector Origin = GetActorTransform().TransformPosition(RestingMouthOffset);
	const float Ground = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	// keep a large snake's bite volume reachable by a player on the ground
	Origin.Z = FMath::Min(Origin.Z, Ground + FMath::Max(1.f, BiteHitRadius * BossSize * GetActorScale3D().GetMax()));
	return Origin;
}

FVector ASnakeBoss::GetCombatTargetLocation() const
{
	return HeadHitbox->GetComponentLocation();
}

bool ASnakeBoss::FindBiteHit(const ASetCharacter* Target, const FVector& Origin, const FVector& Direction, FHitResult& Hit) const
{
	if (!IsValid(Target) || Target->IsDead()) return false;
	const FVector ToTarget = (Target->GetActorLocation() - Origin).GetSafeNormal2D();
	if (FVector::DotProduct(Direction, ToTarget) < FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(BiteHalfAngle, 0.f, 180.f)))) return false;
	const float Size = FMath::Max(0.1f, BossSize) * GetActorScale3D().GetMax();
	const float Radius = FMath::Max(1.f, BiteHitRadius * Size);
	const FVector End = Origin + Direction * FMath::Max(0.f, BiteRange * Size - Radius);
	// selection and impact use the same volume, independent of the animated head
	if (!Target->GetCapsuleComponent()->SweepComponent(Hit, Origin, End, FQuat::Identity, FCollisionShape::MakeSphere(Radius), false)) return false;
	FCollisionQueryParams Obstruction(SCENE_QUERY_STAT(SnakeBiteWall), false, this);
	Obstruction.AddIgnoredActor(Target);
	return !GetWorld()->LineTraceTestByChannel(Origin, Target->GetActorLocation(), ECC_Visibility, Obstruction);
}

void ASnakeBoss::ResolveBite(ASetCharacter* Target)
{
	if (Target->IsDodging()) return;
	FHitResult Hit;
	if (!FindBiteHit(Target, BiteStart, BiteDirection, Hit)) return;
	TGuardValue<bool> Resolving(bResolvingBite, true);
	UGameplayStatics::ApplyPointDamage(Target, FMath::Max(0.f, BiteDamage), BiteDirection, Hit, GetController(), this, nullptr);
}

void ASnakeBoss::ReleaseSpit(ASetCharacter* Target)
{
	const FVector Start = GetMouthLocation();
	const FVector Goal = Target->GetActorLocation() - FVector(0, 0, Target->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 10.f);
	const float TravelTime = FMath::Clamp(FVector::Dist2D(Start, Goal) / FMath::Max(100.f, SpitSettings.Speed), 0.35f, 1.25f);
	FVector Velocity = (Goal - Start) / TravelTime;
	Velocity.Z -= 0.5f * GetWorld()->GetGravityZ() * FMath::Max(0.f, SpitSettings.GravityScale) * TravelTime;
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.Instigator = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ASnakeSpitProjectile* Spit = GetWorld()->SpawnActor<ASnakeSpitProjectile>(Start, FRotator::ZeroRotator, Params))
	{
		ActiveSpit.Add(Spit);
		PendingPatternImpacts.Add(Spit);
		Spit->SetFlightEffects(SpitHeadEffect, SpitTrailEffect, SpitHeadScale);
		Spit->SetPuddleEffect(SpitPuddleEffect);
		Spit->Launch(Velocity, SpitSettings, CurrentPhase >= 2, SpitMaterial, SpitImpactEffect);
	}
	bPatternEmissionFinished = true;
	TryBeginPatternRecovery();
}

void ASnakeBoss::UpdateSpitCharge(bool bActive, float Scale)
{
	if (!bActive && IsValid(ActivePoisonGlyph))
	{
		ActivePoisonGlyph->FadeOut();
		ActivePoisonGlyph = nullptr;
	}
	SpitCharge->SetVisibility(false);
	SpitCharge->SetHiddenInGame(true);
	if (!bActive || !SpitHeadEffect)
	{
		SpitChargeEffect->DeactivateImmediate();
		return;
	}
	if (SpitChargeEffect->GetAsset() != SpitHeadEffect) SpitChargeEffect->SetAsset(SpitHeadEffect);
	SpitChargeEffect->SetWorldLocation(GetMouthLocation());
	SpitChargeEffect->SetWorldScale3D(FVector(FMath::Max(0.01f, Scale)));
	// keep the charge running while its size changes
	if (!SpitChargeEffect->IsActive()) SpitChargeEffect->Activate(true);
}

void ASnakeBoss::StartPoisonGlyph(float Duration)
{
	if (IsValid(ActivePoisonGlyph)) ActivePoisonGlyph->Destroy();
	ActivePoisonGlyph = nullptr;
	if (!PoisonGlyphClass) return;
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ActivePoisonGlyph = GetWorld()->SpawnActor<AGlyphDrawActor>(PoisonGlyphClass, GetMouthLocation(), FRotator::ZeroRotator, Params);
	if (!IsValid(ActivePoisonGlyph)) return;
	ActivePoisonGlyph->SetActorScale3D(FVector(FMath::Max(0.1f, PoisonGlyphScale)));
	UpdatePoisonGlyph();
	ActivePoisonGlyph->StartDrawing(FMath::Max(0.01f, Duration));
}

void ASnakeBoss::UpdatePoisonGlyph()
{
	if (!IsValid(ActivePoisonGlyph)) return;
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!Camera) return;
	// keep the rune readable in front of the head, clear of the charge effect
	const FVector Anchor = GetMouthLocation() + FVector(0.f, 0.f, 80.f);
	const FVector Facing = (Camera->GetCameraLocation() - Anchor).GetSafeNormal();
	ActivePoisonGlyph->SetActorLocationAndRotation(Anchor + Facing * 120.f,
		FRotationMatrix::MakeFromXZ(Facing, FVector::UpVector).ToQuat());
}

bool ASnakeBoss::IsInParryWindow() const
{
	return Action == ESnakeBossAction::Bite && bResolvingBite;
}

void ASnakeBoss::NotifyParried()
{
	// a parry blocks the bite without staggering the boss
}

bool ASnakeBoss::CanBeExecuted() const
{
	return !bIsDead && Action != ESnakeBossAction::PhaseTransition;
}

void ASnakeBoss::Die()
{
	if (bIsDead) return;
	bBiteSpitPending = false;
	ClearSpit();
	UpdateSpitCharge(false);
	SetDisplayedHealth(0.f);
	if (CurrentPhase < FMath::Clamp(PhaseCount, 1, 3))
	{
		++CurrentPhase;
		Action = ESnakeBossAction::PhaseTransition;
		ActionTime = 0.f;
		ActionDuration = FMath::Max(0.1f, PhaseTransitionDuration);
		PhaseEmptyElapsed = 0.f;
		PhaseRefillElapsed = 0.f;
		bPhaseHealthRefilling = false;
		PlayIdleAnimation(false);
		// grant the new phase once; hits during its visual refill stay deducted
		HealthComponent->UpdateResourceValue(HealthComponent->GetMaxResourceValue() - HealthComponent->GetResourceValue());
		OnPhaseChanged.Broadcast(CurrentPhase, PhaseCount);
		UE_LOG(LogTemp, Log, TEXT("%s: phase %d / %d"), *GetName(), CurrentPhase, PhaseCount);
		return;
	}
	Action = ESnakeBossAction::Dead;
	bHideHUDWhenDrained = true;
	Super::Die();
}

void ASnakeBoss::SetDisplayedHealth(float Percent)
{
	const float Next = FMath::Clamp(Percent, 0.f, 1.f);
	if (Next < DisplayedHealthPercent)
	{
		if (!bHealthTrailActive) HealthTrailDelayRemaining = FMath::Max(0.f, HealthTrailDelay);
		bHealthTrailActive = true;
	}
	DisplayedHealthPercent = Next;
	HealthTrailPercent = FMath::Max(HealthTrailPercent, Next);
	if (HealthTrailPercent <= Next)
	{
		bHealthTrailActive = false;
		HealthTrailDelayRemaining = 0.f;
	}
}

void ASnakeBoss::AdvanceHealthTrail(float DeltaSeconds)
{
	if (!bHealthTrailActive) return;
	const float Held = FMath::Min(HealthTrailDelayRemaining, DeltaSeconds);
	HealthTrailDelayRemaining -= Held;
	HealthTrailPercent = FMath::FInterpConstantTo(HealthTrailPercent, DisplayedHealthPercent,
		DeltaSeconds - Held, FMath::Max(0.01f, HealthTrailDrainSpeed));
	if (FMath::IsNearlyEqual(HealthTrailPercent, DisplayedHealthPercent))
	{
		HealthTrailPercent = DisplayedHealthPercent;
		bHealthTrailActive = false;
	}
}

void ASnakeBoss::UpdateHealthDisplay(float DeltaSeconds)
{
	const float Maximum = HealthComponent->GetMaxResourceValue();
	const float Actual = !bIsDead && Maximum > 0.f ? FMath::Clamp(HealthComponent->GetResourceValue() / Maximum, 0.f, 1.f) : 0.f;
	if (!bHealthDisplayInitialized)
	{
		DisplayedHealthPercent = HealthTrailPercent = Actual;
		bHealthDisplayInitialized = true;
	}
	if (Action == ESnakeBossAction::PhaseTransition)
	{
		if (bPhaseHealthRefilling)
		{
			PhaseRefillElapsed += DeltaSeconds;
			const float Alpha = FMath::Clamp(PhaseRefillElapsed / FMath::Max(0.1f, PhaseTransitionDuration), 0.f, 1.f);
			const float Fill = Alpha * Alpha * (3.f - 2.f * Alpha);
			SetDisplayedHealth(FMath::Min(Actual, Fill));
		}
		else SetDisplayedHealth(0.f);
	}
	else SetDisplayedHealth(Actual);
	AdvanceHealthTrail(FMath::Max(0.f, DeltaSeconds));
	if (Action == ESnakeBossAction::PhaseTransition)
	{
		if (!bPhaseHealthRefilling && !bHealthTrailActive && HealthTrailPercent <= 0.f)
		{
			PhaseEmptyElapsed += DeltaSeconds;
			if (PhaseEmptyElapsed >= FMath::Max(0.f, PhaseEmptyHoldTime)) bPhaseHealthRefilling = true;
		}
		else if (bPhaseHealthRefilling && PhaseRefillElapsed >= FMath::Max(0.1f, PhaseTransitionDuration)) ReturnToIdle();
	}
	if (bHideHUDWhenDrained && !bHealthTrailActive && HealthTrailPercent <= 0.f)
	{
		bHideHUDWhenDrained = false;
		RemoveBossHUD();
	}
}

void ASnakeBoss::CreateBossHUD(ASetCharacter* Player)
{
	if (BossHUD.IsValid()) return;
	APlayerController* PC = Cast<APlayerController>(Player->GetController());
	ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
	UGameViewportClient* Viewport = LocalPlayer ? LocalPlayer->ViewportClient : nullptr;
	if (!Viewport) return;

	HealthFrameBrush.SetResourceObject(LoadObject<UObject>(nullptr, TEXT("/Game/UMG/Textures/S_UI_HealthFrame.S_UI_HealthFrame")));
	HealthFrameBrush.ImageSize = FVector2D(640.f, 36.f);
	FSlateBrush FillBrush;
	FillBrush.SetResourceObject(LoadObject<UObject>(nullptr, TEXT("/Game/UMG/Textures/S_UI_HealthFill.S_UI_HealthFill")));
	FillBrush.ImageSize = FVector2D(600.f, 22.f);
	HealthBarStyle.SetBackgroundImage(FSlateNoResource()).SetFillImage(FillBrush);
	FSlateBrush TrailBrush = FillBrush;
	if (UMaterialInterface* WhiteFill = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/UMG/Materials/M_UI_WhiteHealthFill.M_UI_WhiteHealthFill")))
	{
		TrailBrush.SetResourceObject(WhiteFill);
	}
	HealthTrailStyle.SetBackgroundImage(FSlateNoResource()).SetFillImage(TrailBrush);
	const TWeakObjectPtr<ASnakeBoss> WeakBoss(this);
	const FLinearColor Gold(1.f, 0.72f, 0.25f);
	TSharedRef<SHorizontalBox> Markers = SNew(SHorizontalBox);
	for (int32 Index = 1; Index <= FMath::Clamp(PhaseCount, 1, 3); ++Index)
	{
		Markers->AddSlot().AutoWidth().Padding(4.f, 0.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("\u25cf")))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 20))
			.ColorAndOpacity_Lambda([WeakBoss, Index, Gold]() -> FSlateColor
			{
				return WeakBoss.IsValid() && Index >= WeakBoss->CurrentPhase ? Gold : FLinearColor(0.18f, 0.14f, 0.1f);
			})
		];
	}
	BossHUD = SNew(SOverlay)
		.Visibility_Lambda([WeakBoss]()
		{
			const ASnakeBoss* Boss = WeakBoss.Get();
			const APlayerController* Owner = Boss && Boss->HUDPlayer.IsValid() ? Boss->HUDPlayer->GetPlayerController(Boss->GetWorld()) : nullptr;
			const ASetCharacter* Pawn = Owner ? Cast<ASetCharacter>(Owner->GetPawn()) : nullptr;
			return Boss && Boss->bEngaged && (!Boss->bIsDead || Boss->bHideHUDWhenDrained) && Pawn && !Pawn->IsDead() ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
		})
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(20.f, 0.f, 20.f, 55.f)
		[
			SNew(SBox)
			// player layers already apply the project's ui scale
			.WidthOverride(960.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(10.f, 0.f, 10.f, 3.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Text(BossName).Font(FCoreStyle::GetDefaultFontStyle("Regular", 24))
						.ColorAndOpacity(Gold).ShadowOffset(FVector2D(1.f, 1.f))
					]
					+ SHorizontalBox::Slot().AutoWidth()[Markers]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox).HeightOverride(36.f)
					[
						SNew(SOverlay)
						+ SOverlay::Slot()[SNew(SImage).Image(&HealthFrameBrush)]
						+ SOverlay::Slot().Padding(12.f, 7.f)
						[
							SNew(SProgressBar).Style(&HealthTrailStyle)
							.BarFillStyle(EProgressBarFillStyle::Scale)
							.FillColorAndOpacity(FLinearColor::White)
							.Percent_Lambda([WeakBoss]() -> TOptional<float>
							{
								return WeakBoss.IsValid() ? WeakBoss->HealthTrailPercent : 0.f;
							})
						]
						+ SOverlay::Slot().Padding(12.f, 7.f)
						[
							SNew(SProgressBar).Style(&HealthBarStyle)
							.BarFillStyle(EProgressBarFillStyle::Scale)
							.FillColorAndOpacity(FLinearColor::White)
							.Percent_Lambda([WeakBoss]() -> TOptional<float>
							{
								const ASnakeBoss* Boss = WeakBoss.Get();
								return Boss ? Boss->DisplayedHealthPercent : 0.f;
							})
						]
					]
				]
			]
		];
	HUDPlayer = LocalPlayer;
	Viewport->AddViewportWidgetForPlayer(LocalPlayer, BossHUD.ToSharedRef(), 5);
	OverheadWidget->SetVisibility(false);
}

void ASnakeBoss::RemoveBossHUD()
{
	if (BossHUD.IsValid() && HUDPlayer.IsValid() && HUDPlayer->ViewportClient)
	{
		HUDPlayer->ViewportClient->RemoveViewportWidgetForPlayer(HUDPlayer.Get(), BossHUD.ToSharedRef());
	}
	BossHUD.Reset();
	HUDPlayer.Reset();
}

void ASnakeBoss::ApplyPuddleDamage(ASetCharacter* Player, float InitialDamage, float MaxDamage, float Interval)
{
	if (!IsValid(Player) || Player->IsDead() || Player->IsDodging() || bIsDead || Action == ESnakeBossAction::PhaseTransition) return;
	const double Now = GetWorld()->GetTimeSeconds();
	FPuddleExposure& Exposure = PuddleExposure.FindOrAdd(Player);
	if (Now < Exposure.NextDamageTime) return;
	Exposure.NextDamageTime = Now + FMath::Max(0.1f, Interval);
	const float Limit = FMath::Max(0.f, MaxDamage);
	const float Damage = FMath::Clamp(Exposure.NextDamage > 0.f ? Exposure.NextDamage : InitialDamage, 0.f, Limit);
	if (Damage <= 0.f) return;
	const float HealthBefore = Player->GetHealthComponent()->GetResourceValue();
	// overlapping puddles share both the interval and the damage ramp
	UGameplayStatics::ApplyDamage(Player, Damage, GetController(), this, UPoisonDamageType::StaticClass());
	if (Player->GetHealthComponent()->GetResourceValue() < HealthBefore)
	{
		if (FPuddleExposure* Current = PuddleExposure.Find(Player)) Current->NextDamage = FMath::Min(Limit, Damage * 2.f);
	}
}

void ASnakeBoss::ClearSpit()
{
	bPatternEmissionFinished = false;
	PendingPatternImpacts.Reset();
	for (ASnakeSpitProjectile* Spit : ActiveSpit)
	{
		if (IsValid(Spit)) Spit->Destroy();
	}
	ActiveSpit.Reset();
	PuddleExposure.Reset();
}
