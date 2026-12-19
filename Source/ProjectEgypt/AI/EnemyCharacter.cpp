#include "AI/EnemyCharacter.h"
#include "AI/EnemyAIController.h"
#include "AI/EnemyOverheadWidget.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "ProjectEgypt.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "HealthComponent.h"
#include "JumpAnimationComponent.h"
#include "Kismet/GameplayStatics.h"
#include "SetCharacter.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "EngineUtils.h"
#include "AI/SkyLaserAttack.h"
#include "AbilityRemnant.h"
#include "PlayerAbilityComponent.h"
#include "NiagaraSystem.h"
#include "NiagaraFunctionLibrary.h"


namespace
{
	// visual only, the capsule does all the collision
	void SetupPlaceholderMesh(UStaticMeshComponent* Mesh, UStaticMesh* Cube, USceneComponent* Parent)
	{
		Mesh->SetupAttachment(Parent);
		Mesh->SetStaticMesh(Cube);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
	}
}

AEnemyCharacter::AEnemyCharacter()
{
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> LandingDust(TEXT("/Game/efekty/Prach/NS_LeapLandingDust"));
	LeapLandingDustEffect = LandingDust.Object;
	AIControllerClass = AEnemyAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	HealthComponent = CreateDefaultSubobject<UHealthComponent>(TEXT("HealthComponent"));
	JumpAnimations = CreateDefaultSubobject<UJumpAnimationComponent>(TEXT("JumpAnimations"));

	OverheadWidget = CreateDefaultSubobject<UWidgetComponent>(TEXT("OverheadWidget"));
	OverheadWidget->SetupAttachment(GetRootComponent());
	OverheadWidget->SetRelativeLocation(FVector(0.f, 0.f, GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() + 10.f));

	//every enemy has this tag inherently, so player camera view can lock onto them
	Tags.AddUnique(FName(TEXT("LockOnTarget")));

	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bUseControllerDesiredRotation = true;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 360.f, 0.f);

	// every enemy can at least do a basic melee swing, Blueprints can tweak it, add more or replace it
	FEnemyAbility BasicSwing;
	BasicSwing.AbilityName = TEXT("Swing");
	Abilities.Add(BasicSwing);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));

	// placeholder mesh for the body and nose
	PlaceholderBody = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PlaceholderBody"));
	SetupPlaceholderMesh(PlaceholderBody, CubeMesh.Object, GetCapsuleComponent());
	PlaceholderBody->SetRelativeScale3D(FVector(0.6f, 0.6f, 1.75f));

	// nose is for seeing which way the enemy is facing
	PlaceholderNose = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PlaceholderNose"));
	SetupPlaceholderMesh(PlaceholderNose, CubeMesh.Object, GetCapsuleComponent());
	PlaceholderNose->SetRelativeLocation(FVector(40.f, 0.f, 55.f));
	PlaceholderNose->SetRelativeScale3D(FVector(0.3f, 0.2f, 0.2f));
}

void AEnemyCharacter::BeginPlay()
{
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	GetMesh()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	// the overhead display must not block weapon traces
	OverheadWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	OverheadWidget->SetCanEverAffectNavigation(false);
	HealthComponent->OnResourceDepleted.AddUniqueDynamic(this, &AEnemyCharacter::Die);
	Super::BeginPlay();

	// after Super, so the health component has its starting values and the widget component has created its widget
	if (UEnemyOverheadWidget* Overhead = Cast<UEnemyOverheadWidget>(OverheadWidget->GetUserWidgetObject()))
	{
		Overhead->BindToHealth(HealthComponent);
		Overhead->BindToController(Cast<AEnemyAIController>(GetController()));
	}
}

void AEnemyCharacter::EndPlay(const EEndPlayReason::Type Reason)
{
	CancelSkyLaser();
	Super::EndPlay(Reason);
}

void AEnemyCharacter::CancelSkyLaser()
{
	if (IsValid(SkyLaser)) SkyLaser->Destroy();
	SkyLaser = nullptr;
}

void AEnemyCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);

	// possession can happen before or after BeginPlay, so bind the awareness marker from both places
	if (UEnemyOverheadWidget* Overhead = Cast<UEnemyOverheadWidget>(OverheadWidget->GetUserWidgetObject()))
	{
		Overhead->BindToController(Cast<AEnemyAIController>(NewController));
	}
}

float AEnemyCharacter::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (bIsDead || !CanBeDamaged() || !FMath::IsFinite(DamageAmount) || DamageAmount <= 0.f)
	{
		return 0.f;
	}
	const float HealthBeforeHit = HealthComponent->GetResourceValue();
	AActor* InstigatorPawn = EventInstigator ? EventInstigator->GetPawn() : nullptr;
	ASetCharacter* PlayerAttacker = Cast<ASetCharacter>(InstigatorPawn);
	if (!PlayerAttacker && DamageCauser) PlayerAttacker = Cast<ASetCharacter>(DamageCauser->GetInstigator());
	if (!PlayerAttacker) PlayerAttacker = Cast<ASetCharacter>(DamageCauser);
	if (PlayerAttacker) LastPlayerAttacker = PlayerAttacker;
	const float AppliedDamage = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (!bIsDead && HealthComponent->GetResourceValue() < HealthBeforeHit)
	{
		AEnemyAIController* AI = Cast<AEnemyAIController>(GetController());
		AActor* Attacker = EventInstigator && EventInstigator->GetPawn() ? EventInstigator->GetPawn() : DamageCauser;
		if (Attacker && !Cast<ASetCharacter>(Attacker) && Attacker->GetInstigator())
		{
			Attacker = Attacker->GetInstigator();
		}
		if (AI)
		{
			AI->NotifyDamagedBy(Attacker);
		}
		if (GetWorld()->GetTimeSeconds() >= NextHitReactionAllowedTime &&
			(!AI || AI->TryStartHitReaction(HitReactionDuration)))
		{
			NextHitReactionAllowedTime = GetWorld()->GetTimeSeconds() + FMath::Max(0.05f, HitReactionDuration) +
				FMath::Max(0.f, HitReactionImmunity);
			OnHitReaction();
		}
	}
	return AppliedDamage;
}

void AEnemyCharacter::Die()
{
	if (bIsDead)
	{
		return;
	}
	bIsDead = true;
	DropAbilityRemnant();
	CancelSkyLaser();
	GetWorldTimerManager().ClearTimer(HitReactionAnimationTimer);
	HitReactionMontage = nullptr;
	SetCanBeDamaged(false);
	Tags.Remove(FName(TEXT("LockOnTarget")));
	if (AEnemyAIController* AI = Cast<AEnemyAIController>(GetController()))
	{
		AI->StopForDeath();
	}
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	SetActorEnableCollision(false);
	if (UAnimInstance* Anim = GetMesh()->GetAnimInstance())
	{
		Anim->Montage_Stop(0.f);
	}
	if (DeathAnimation)
	{
		GetMesh()->PlayAnimation(DeathAnimation, false);
	}
	else
	{
		GetMesh()->bPauseAnims = true;
	}
}

void AEnemyCharacter::DropAbilityRemnant()
{
	if (DroppedAbilityRemnant.IsValid()) return;
	ASetCharacter* Player = LastPlayerAttacker.Get();
	if (!IsValid(Player) || Player->IsDead() || !Player->GetAbilityComponent() ||
		!UPlayerAbilityComponent::IsOffensiveAbility(AbsorbableAbility) || Player->GetAbilityComponent()->IsAbilityUnlocked(AbsorbableAbility)) return;
	FVector Feet = GetCombatTargetLocation();
	FHitResult Floor;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(AbilityRemnantFloor), false, this);
	Query.AddIgnoredActor(Player);
	if (GetWorld()->LineTraceSingleByChannel(Floor, Feet + FVector(0, 0, 150), Feet - FVector(0, 0, 2000), ECC_Visibility, Query)) Feet = Floor.ImpactPoint;
	const FVector Position = Feet + FVector(0, 0, 55.f);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AAbilityRemnant* Remnant = GetWorld()->SpawnActor<AAbilityRemnant>(Position, FRotator::ZeroRotator, Params))
	{
		DroppedAbilityRemnant = Remnant;
		Remnant->Initialize(AbsorbableAbility);
	}
}

void AEnemyCharacter::RefreshAbilityRemnant(ASetCharacter* Player)
{
	if (!bIsDead || !IsValid(Player)) return;
	LastPlayerAttacker = Player;
	DropAbilityRemnant();
}

void AEnemyCharacter::OnAbilityStarted_Implementation(const FEnemyAbility& Ability)
{
	StopHitReactionAnimation();
	CancelSkyLaser();
	UE_LOG(LogProjectEgyptAI, Log, TEXT("%s ability %s Started"), *GetName(), *Ability.AbilityName.ToString());
	if (Ability.AbilityType == EEnemyAbilityType::SkyLaser)
	{
		const AEnemyAIController* AI = Cast<AEnemyAIController>(GetController());
		FActorSpawnParameters Spawn;
		Spawn.Owner = this;
		SkyLaser = GetWorld()->SpawnActor<ASkyLaserAttack>(ASkyLaserAttack::StaticClass(), GetActorLocation(), FRotator::ZeroRotator, Spawn);
		if (SkyLaser && !SkyLaser->StartWarning(this, AI ? AI->GetTargetActor() : nullptr, Ability)) CancelSkyLaser();
	}
	if (Ability.AbilityType == EEnemyAbilityType::LeapSlam)
	{
		if (Ability.CastSound) UGameplayStatics::PlaySoundAtLocation(this, Ability.CastSound, GetActorLocation());
		StopAnimMontage();
		return;
	}
	PlayAnimMontage(Ability.Montage, Ability.GetPlayRate(), NAME_None);
}

void AEnemyCharacter::OnAbilityHit_Implementation(const FEnemyAbility& Ability)
{
	if (Ability.AbilityType == EEnemyAbilityType::SkyLaser)
	{
		if (IsValid(SkyLaser) && !bIsDead)
		{
			SkyLaser->Fire();
			SkyLaser = nullptr;
		}
		return;
	}
	if (Ability.AbilityType == EEnemyAbilityType::LeapSlam)
	{
		ApplyLeapImpact(Ability);
		return;
	}
	const AEnemyAIController* AI = Cast<AEnemyAIController>(GetController());
	ASetCharacter* Target = AI ? Cast<ASetCharacter>(AI->GetTargetActor()) : nullptr;
	if (bIsDead || !IsValid(Target) || Target->IsDead() || !Target->CanBeDamaged())
	{
		return;
	}
	const FVector ToTarget = Target->GetActorLocation() - GetActorLocation();
	const float Distance = ToTarget.Size();
	const float MinFacingDot = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(Ability.AttackHalfAngle, 0.f, 180.f)));
	if (Distance < Ability.MinRange || Distance > Ability.MaxRange ||
		(!ToTarget.IsNearlyZero() && FVector::DotProduct(GetActorForwardVector(), ToTarget.GetSafeNormal2D()) < MinFacingDot))
	{
		return;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(EnemyMeleeObstruction), false, this);
	Params.AddIgnoredActor(Target);
	if (GetWorld()->LineTraceTestByChannel(GetActorLocation(), Target->GetActorLocation(), ECC_Visibility, Params))
	{
		return;
	}
	const FVector Direction = ToTarget.IsNearlyZero() ? GetActorForwardVector() : ToTarget.GetSafeNormal();
	const FHitResult Hit(Target, Target->GetCapsuleComponent(), Target->GetActorLocation(), -Direction);
	UGameplayStatics::ApplyPointDamage(Target, Ability.Damage, Direction, Hit, GetController(), this, nullptr);
}

void AEnemyCharacter::ApplyLeapImpact(const FEnemyAbility& Ability)
{
	if (bIsDead || !GetCharacterMovement()->IsMovingOnGround())
	{
		return;
	}
	const FVector Origin = GetActorLocation() - FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	if (LeapLandingDustEffect)
	{
		// match the player burst without inheriting the warrior's mesh or capsule scale
		const float Scale = FMath::Max(1.f, Ability.ImpactRadius) * FMath::Max(1.f, LeapLandingDustRadiusMultiplier) / 310.f;
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, LeapLandingDustEffect, Origin + FVector(0, 0, 3), FRotator::ZeroRotator, FVector(Scale));
	}
	for (TActorIterator<ASetCharacter> It(GetWorld()); It; ++It)
	{
		ASetCharacter* Player = *It;
		if (Player->IsDead() || !Player->CanBeDamaged() || Player->IsDodging())
		{
			continue;
		}
		const FVector Feet = Player->GetActorLocation() - FVector(0.f, 0.f, Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		if (FVector::DistSquared2D(Origin, Feet) > FMath::Square(FMath::Max(0.f, Ability.ImpactRadius)) ||
			FMath::Abs(Feet.Z - Origin.Z) > FMath::Max(0.f, Ability.ImpactHeight))
		{
			continue;
		}
		FCollisionQueryParams Params(SCENE_QUERY_STAT(EnemyLeapImpact), false, this);
		Params.AddIgnoredActor(Player);
		if (!GetWorld()->LineTraceTestByChannel(Origin + FVector(0.f, 0.f, 15.f), Feet + FVector(0.f, 0.f, 15.f),
			ECC_Visibility, Params))
		{
			// ground shockwaves bypass guard; dodge or lift both feet clear of the hit
			UGameplayStatics::ApplyDamage(Player, Ability.Damage, GetController(), this, nullptr);
		}
	}
}

void AEnemyCharacter::OnAbilityInterrupted_Implementation(const FEnemyAbility& Ability)
{
	CancelSkyLaser();
	SetAttackMirrored(false);
	UE_LOG(LogProjectEgyptAI, Log, TEXT("%s ability %s Interrupted"), *GetName(), *Ability.AbilityName.ToString());
	StopAnimMontage(Ability.Montage);
}

void AEnemyCharacter::OnHitReaction_Implementation()
{
	SetAttackMirrored(false);
	UAnimInstance* Anim = GetMesh()->GetAnimInstance();
	if (!Anim || !DamageAnimation)
	{
		return;
	}
	FName Slot = HitReactionSlot;
	if (Slot.IsNone())
	{
		Slot = TEXT("DefaultSlot");
		for (const FEnemyAbility& Ability : Abilities)
		{
			if (Ability.Montage && !Ability.Montage->SlotAnimTracks.IsEmpty())
			{
				Slot = Ability.Montage->SlotAnimTracks[0].SlotName;
				break;
			}
		}
	}
	StopHitReactionAnimation();
	HitReactionMontage = Anim->PlaySlotAnimationAsDynamicMontage(DamageAnimation, Slot, 0.04f, 0.08f, 1.f);
	if (HitReactionMontage)
	{
		GetWorldTimerManager().SetTimer(HitReactionAnimationTimer, this,
			&AEnemyCharacter::StopHitReactionAnimation, GetHitReactionDuration(), false);
	}
}

void AEnemyCharacter::StopHitReactionAnimation()
{
	GetWorldTimerManager().ClearTimer(HitReactionAnimationTimer);
	if (UAnimInstance* Anim = GetMesh()->GetAnimInstance(); Anim && HitReactionMontage)
	{
		Anim->Montage_Stop(0.08f, HitReactionMontage);
	}
	HitReactionMontage = nullptr;
}

void AEnemyCharacter::ReactToPerfectParry()
{
	// keep the next swing readable even if another callback requests a parry reaction
	if (const AEnemyAIController* AI = Cast<AEnemyAIController>(GetController()); AI && AI->IsComboContinuing())
	{
		return;
	}
	if (!bIsDead)
	{
		const float Duration = GetPerfectParryStaggerDuration();
		NextHitReactionAllowedTime = GetWorld()->GetTimeSeconds() + Duration + FMath::Max(0.f, HitReactionImmunity);
		OnHitReaction();
		if (UAnimInstance* Anim = GetMesh()->GetAnimInstance(); Anim && HitReactionMontage && DamageAnimation)
		{
			// stretch the existing damage animation across the stagger opening
			Anim->Montage_SetPlayRate(HitReactionMontage, FMath::Max(0.01f, DamageAnimation->GetPlayLength() / Duration));
			GetWorldTimerManager().SetTimer(HitReactionAnimationTimer, this,
				&AEnemyCharacter::StopHitReactionAnimation, Duration, false);
		}
	}
}

bool AEnemyCharacter::IsInParryWindow() const 
{
	if (const AEnemyAIController* AI = Cast<AEnemyAIController>(GetController())) 
	{
		return AI->IsInParryWindow();
	}
	return false;	
}

void AEnemyCharacter::NotifyParried() 
{
	if (AEnemyAIController* AI = Cast<AEnemyAIController>(GetController())) 
	{
		AI->NotifyParried();
	}
}
