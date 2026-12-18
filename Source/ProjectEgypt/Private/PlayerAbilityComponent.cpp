#include "PlayerAbilityComponent.h"
#include "SetCharacter.h"
#include "PlayerManaComponent.h"
#include "StaffCombatComponent.h"
#include "HealthComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimInstance.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/DamageType.h"
#include "AI/EnemyCharacter.h"
#include "PlayerFireballProjectile.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "PlayerPersistentState.h"

// Sets default values for this component's properties
UPlayerAbilityComponent::UPlayerAbilityComponent()
{
	// retry hud creation until the local viewport is ready
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.2f;
	FireballProjectileClass = APlayerFireballProjectile::StaticClass();
	FPlayerAbility Fireball;
	Fireball.ManaCost = 25.f;
	Fireball.CastDuration = 0.3f;
	Fireball.Cooldown = 1.25f;
	Fireball.bIsInterruptible = true;
	Abilities.Add(EPlayerAbilityType::Fireball, Fireball);
	StartingAbilities.Add(EPlayerAbilityType::Fireball);
}


// Called when the game starts
void UPlayerAbilityComponent::BeginPlay()
{
	Super::BeginPlay();

	PlayerCharacter = Cast<ASetCharacter>(GetOwner());
	if (!PlayerCharacter) return;
	Mana = PlayerCharacter->GetManaComponent();
	StaffCombat = PlayerCharacter->GetStaffCombat();
	CastMontage = nullptr;
	AbilityTarget = nullptr;

	UnlockedAbilities.Append(StartingAbilities);

}

void UPlayerAbilityComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!IsValid(PlayerCharacter) || !PlayerCharacter->IsLocallyControlled()) RemoveAbilityHUD();
	else CreateAbilityHUD();
}

void UPlayerAbilityComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	RemoveAbilityHUD();
	GetWorld()->GetTimerManager().ClearTimer(CastTimerHandle);
	Super::EndPlay(Reason);
}

float UPlayerAbilityComponent::GetCooldownRemaining(EPlayerAbilityType Type) const
{
	const float* EndsAt = PlayerAbilityCooldowns.Find(Type);
	return EndsAt && GetWorld() ? FMath::Max(0.f, *EndsAt - GetWorld()->GetTimeSeconds()) : 0.f;
}

float UPlayerAbilityComponent::GetCastProgress(EPlayerAbilityType Type) const
{
	const FPlayerAbility* Ability = Abilities.Find(Type);
	if (CurrentAbility != Type || !Ability || Ability->CastDuration <= 0.f || !GetWorld()) return 0.f;
	return FMath::Clamp(GetWorld()->GetTimerManager().GetTimerElapsed(CastTimerHandle) / Ability->CastDuration, 0.f, 1.f);
}

void UPlayerAbilityComponent::CreateAbilityHUD()
{
	if (AbilityHUD.IsValid() || !PlayerCharacter) return;
	APlayerController* PC = Cast<APlayerController>(PlayerCharacter->GetController());
	ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
	UGameViewportClient* Viewport = LocalPlayer ? LocalPlayer->ViewportClient : nullptr;
	if (!Viewport) return;
	const TWeakObjectPtr<UPlayerAbilityComponent> WeakThis(this);
	TSharedRef<SHorizontalBox> Squares = SNew(SHorizontalBox);
	for (EPlayerAbilityType Type : { EPlayerAbilityType::Heal, EPlayerAbilityType::Execute, EPlayerAbilityType::Fireball })
	{
		Squares->AddSlot().AutoWidth().Padding(0.f, 0.f, 14.f, 0.f)
		[
			SNew(SBox).WidthOverride(52.f).HeightOverride(52.f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).Padding(1.f)
					.BorderBackgroundColor_Lambda([WeakThis, Type]() -> FSlateColor
					{
						if (WeakThis.IsValid() && WeakThis->CurrentAbility == Type) return FLinearColor(0.1f, 0.8f, 1.f);
						return WeakThis.IsValid() && WeakThis->CanActivateAbility(Type) ? FLinearColor(1.f, 0.72f, 0.25f) : FLinearColor(0.4f, 0.43f, 0.5f);
					})
					[
						SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.015f, 0.025f, 0.06f, 0.9f))
					]
				]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0.f, 0.f, 0.f, -11.f)
				[
					SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 14)).ColorAndOpacity(FLinearColor::White)
					.ShadowOffset(FVector2D(1.f, 1.f)).ShadowColorAndOpacity(FLinearColor::Black)
					.Text_Lambda([WeakThis, Type]() { return WeakThis.IsValid() && WeakThis->PlayerCharacter ? WeakThis->PlayerCharacter->GetAbilityKeyText(Type) : FText::GetEmpty(); })
				]
			]
		];
	}
	AbilityHUD = SNew(SOverlay).Visibility_Lambda([WeakThis]()
	{
		const UPlayerAbilityComponent* Self = WeakThis.Get();
		return Self && Self->PlayerCharacter && Self->PlayerCharacter->IsLocallyControlled() && !Self->PlayerCharacter->IsDead() &&
			!UGameplayStatics::IsGamePaused(Self) ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
	})
	+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(30.f, 0.f, 0.f, 34.f)[Squares];
	HUDPlayer = LocalPlayer;
	Viewport->AddViewportWidgetForPlayer(LocalPlayer, AbilityHUD.ToSharedRef(), 4);
}

void UPlayerAbilityComponent::RemoveAbilityHUD()
{
	if (AbilityHUD.IsValid() && HUDPlayer.IsValid() && HUDPlayer->ViewportClient)
	{
		HUDPlayer->ViewportClient->RemoveViewportWidgetForPlayer(HUDPlayer.Get(), AbilityHUD.ToSharedRef());
	}
	AbilityHUD.Reset();
	HUDPlayer.Reset();
}

void UPlayerAbilityComponent::WriteState(FPlayerPersistentState& State) const
{
	State.CooldownsRemaining.Reset();
	State.UnlockedAbilities = UnlockedAbilities;
	const float Now = GetWorld()->GetTimeSeconds();
	for (const TPair<EPlayerAbilityType, float>& Pair : PlayerAbilityCooldowns)
	{
		const float Remaining = Pair.Value - Now;
		if (Remaining > 0) 
		{
			State.CooldownsRemaining.Add(Pair.Key, Remaining);
		}
	}
}

void UPlayerAbilityComponent::ReadState(const FPlayerPersistentState& State)
{
	UnlockedAbilities.Append(State.UnlockedAbilities);
	const float Now = GetWorld()->GetTimeSeconds();
	for (const TPair<EPlayerAbilityType, float>& Pair : State.CooldownsRemaining)
	{
		const float AbilityCooldown = Now + Pair.Value;
		PlayerAbilityCooldowns.Add(Pair.Key, AbilityCooldown);
	}
}


void UPlayerAbilityComponent::TryActivateAbility(EPlayerAbilityType Type) 
{
	if (!CanActivateAbility(Type)) return;

	PlayerCharacter->PrepareForStaffAttack();

	PlayerCharacter->ConsumeMovementInputVector();

	PlayerCharacter->GetCharacterMovement()->StopMovementImmediately();

	const FPlayerAbility* Ability = Abilities.Find(Type);

	const float RequiredMana = GetRequiredMana(*Ability);

	Mana->UpdateResourceValue(-RequiredMana);

	CurrentAbility = Type;

	AbilityTarget = PlayerCharacter->GetLockOnTarget();
	if (Type == EPlayerAbilityType::Execute) PlayerCharacter->BeginExecuteCamera();

	PlayerAbilityCooldowns.Add(CurrentAbility, GetWorld()->GetTimeSeconds() + Ability->Cooldown);

	OnAbilityStarted.Broadcast(Type, Ability->CastDuration);

	if (Ability->CastDuration <= 0) 
	{
		FinishCurrentAbility();
	}
	else 
	{
		UAnimInstance* Anim = PlayerCharacter->GetMesh()->GetAnimInstance();
		if (Anim && Ability->CastAnimation)
		{
			float PlayRate = Ability->CastAnimation->GetPlayLength() / Ability->CastDuration;
			float BlendIn, BlendOut;
			BlendIn = BlendOut = 0.1f;
			CastMontage = Anim->PlaySlotAnimationAsDynamicMontage(Ability->CastAnimation, StaffCombat->GetAnimationSlot(),
				BlendIn, BlendOut, PlayRate);
		}
		GetWorld()->GetTimerManager().SetTimer(CastTimerHandle, this, 
			&UPlayerAbilityComponent::FinishCurrentAbility, Ability->CastDuration, false);
	}
}


bool UPlayerAbilityComponent::CanActivateAbility(EPlayerAbilityType Type) const 
{
	if (!PlayerCharacter || !Mana || !StaffCombat) return false;

	const FPlayerAbility* Ability = Abilities.Find(Type);

	if (!Ability || Type == EPlayerAbilityType::None) return false;

	if (PlayerCharacter->IsDead() || CurrentAbility != EPlayerAbilityType::None) return false;

	if (PlayerCharacter->IsHitReacting() || PlayerCharacter->IsDodging())  return false;

	UCharacterMovementComponent* PlayerMovement = PlayerCharacter->GetCharacterMovement();

	if (!PlayerMovement || !PlayerMovement->IsMovingOnGround()) return false;

	if (StaffCombat->IsAttacking() || StaffCombat->IsGuarding()) return false;

	if (!IsAbilityUnlocked(Type)) return false;

	const float* AbilityCooldown = PlayerAbilityCooldowns.Find(Type);

	if (AbilityCooldown != nullptr && GetWorld()->GetTimeSeconds() < *AbilityCooldown) return false;

	const float RequiredMana = GetRequiredMana(*Ability);

	if (Mana->GetResourceValue() + UE_KINDA_SMALL_NUMBER < RequiredMana) return false;

	const AActor* LockOnTarget = PlayerCharacter->GetLockOnTarget();
	const AEnemyCharacter* EnemyTarget = Cast<AEnemyCharacter>(LockOnTarget);

	if (Ability->bRequiresLockOnTarget && !LockOnTarget) return false;
	if (Type == EPlayerAbilityType::Execute && EnemyTarget && !EnemyTarget->CanBeExecuted()) return false;

	if (Ability->MaxRange > 0 && LockOnTarget
		&& FVector::Dist2D(PlayerCharacter->GetActorLocation(), EnemyTarget ? EnemyTarget->GetCombatTargetLocation() : LockOnTarget->GetActorLocation()) > Ability->MaxRange) return false;

	return true;
}

bool UPlayerAbilityComponent::IsAbilityUnlocked(EPlayerAbilityType Type) const 
{
	return UnlockedAbilities.Contains(Type);
}

void UPlayerAbilityComponent::UnlockAbility(EPlayerAbilityType Type) 
{
	bool bAlreadyInSet = false;
	UnlockedAbilities.Add(Type, &bAlreadyInSet);
	if (!bAlreadyInSet) {
		OnAbilityUnlocked.Broadcast(Type);
	}
}

float UPlayerAbilityComponent::GetRequiredMana(const FPlayerAbility& Ability) const
{
	return Ability.bRequiresFullMana ? Mana->GetMaxResourceValue() : Ability.ManaCost;
}

void UPlayerAbilityComponent::FinishCurrentAbility() 
{
	EPlayerAbilityType CurrentAbilityType = CurrentAbility;
	CurrentAbility = EPlayerAbilityType::None;
	StopCastAnimation();
	switch (CurrentAbilityType) {
		case EPlayerAbilityType::Heal:
		{
			ApplyAbilityEffectHeal();
			break;
		}
		case EPlayerAbilityType::Execute:
		{
			ApplyAbilityEffectExecute();
			break;
		}
		case EPlayerAbilityType::Fireball:
		{
			ApplyAbilityEffectFireball();
			break;
		}
		case EPlayerAbilityType::None:
		{
			break;
		}
	}
	if (CurrentAbilityType == EPlayerAbilityType::Execute && PlayerCharacter) PlayerCharacter->EndExecuteCamera();
	AbilityTarget = nullptr;
	OnAbilityEnded.Broadcast(CurrentAbilityType, false);
}

void UPlayerAbilityComponent::CancelCurrentAbility()
{
	const bool bWasExecute = CurrentAbility == EPlayerAbilityType::Execute;
	GetWorld()->GetTimerManager().ClearTimer(CastTimerHandle);
	EPlayerAbilityType CurrentAbilityType = CurrentAbility;
	CurrentAbility = EPlayerAbilityType::None;
	StopCastAnimation();
	if (bWasExecute && PlayerCharacter) PlayerCharacter->EndExecuteCamera();
	AbilityTarget = nullptr;
	if (CurrentAbilityType == EPlayerAbilityType::None) return;
	OnAbilityEnded.Broadcast(CurrentAbilityType, true);
}

void UPlayerAbilityComponent::InterruptCurrentAbility() 
{
	if (CurrentAbility == EPlayerAbilityType::None) return;

	const FPlayerAbility* Ability = Abilities.Find(CurrentAbility);

	if (!Ability) return;

	if (Ability->bIsInterruptible) 
	{
		CancelCurrentAbility();
	}

	return;
}

bool UPlayerAbilityComponent::IsCasting() const
{
	return (CurrentAbility != EPlayerAbilityType::None);
}

bool UPlayerAbilityComponent::IsInvulnerable() const
{
	if (CurrentAbility == EPlayerAbilityType::None) return false;
	const FPlayerAbility* Ability = Abilities.Find(CurrentAbility);
	if (!Ability) return false;
	return (Ability->bIsInvulnerable);
}

void UPlayerAbilityComponent::StopCastAnimation() 
{
	if (!PlayerCharacter) return;

	if (UAnimInstance* Anim = PlayerCharacter->GetMesh()->GetAnimInstance(); Anim && CastMontage)
	{
		Anim->Montage_Stop(0.1, CastMontage);
		CastMontage = nullptr;
	}
}


void UPlayerAbilityComponent::ApplyAbilityEffectHeal() 
{
	if (!PlayerCharacter) return;
	UHealthComponent* Health = PlayerCharacter->GetHealthComponent();
	if (!Health) return;
	Health->UpdateResourceValue(+HealAmount);
	UGameplayStatics::PlaySoundAtLocation(this, SoundSpellHeal, PlayerCharacter->GetActorLocation(), 1.0f, 1.0f);
}

void UPlayerAbilityComponent::ApplyAbilityEffectExecute()
{
	AActor* Target = AbilityTarget.Get();
	if (!Target) return;
	if (const AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(Target); Enemy && !Enemy->CanBeExecuted()) return;
	UHealthComponent* TargetHealthComponent = Target->FindComponentByClass<UHealthComponent>();
	if (!TargetHealthComponent) return;
	float TargetHealth = TargetHealthComponent->GetResourceValue();
	if (TargetHealth <= 0) return;
	UGameplayStatics::ApplyDamage(Target, TargetHealth, PlayerCharacter->GetController(), PlayerCharacter, UDamageType::StaticClass());
	UGameplayStatics::PlaySoundAtLocation(this, SoundSpellExecute, Target->GetActorLocation(), 1.0f, 1.0f);
}

void UPlayerAbilityComponent::ApplyAbilityEffectFireball()
{
	if (!PlayerCharacter || !PlayerCharacter->GetController() || !FireballProjectileClass) return;
	const FVector Start = PlayerCharacter->GetActorLocation() + PlayerCharacter->GetActorForwardVector() * 65.f + FVector(0.f, 0.f, 35.f);
	FHitResult MuzzleHit;
	FCollisionQueryParams MuzzleParams(SCENE_QUERY_STAT(PlayerFireballMuzzle), false, PlayerCharacter);
	if (GetWorld()->LineTraceSingleByChannel(MuzzleHit, PlayerCharacter->GetActorLocation() + FVector(0.f, 0.f, 35.f), Start, ECC_Visibility, MuzzleParams)) return;
	FVector Velocity;
	AActor* Target = AbilityTarget.Get();
	if (const AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(Target); Enemy && Enemy->IsDead()) Target = nullptr;
	if (IsValid(Target))
	{
		const USceneComponent* Point = Target->FindComponentByTag<USceneComponent>(TEXT("LockOnPoint"));
		const AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(Target);
		const FVector Aim = Point ? Point->GetComponentLocation() : Enemy ? Enemy->GetCombatTargetLocation() : Target->GetActorLocation();
		const float TravelTime = FMath::Max(0.05f, FVector::Dist(Start, Aim) / FMath::Max(100.f, FireballSpeed));
		// compensate for gravity when aiming at a locked target
		Velocity = (Aim - Start) / TravelTime + FVector(0.f, 0.f, -0.5f * GetWorld()->GetGravityZ() * FireballGravityScale * TravelTime);
	}
	else
	{
		FVector ViewLocation;
		FRotator ViewRotation;
		PlayerCharacter->GetController()->GetPlayerViewPoint(ViewLocation, ViewRotation);
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerFireballAim), false, PlayerCharacter);
		const FVector End = ViewLocation + ViewRotation.Vector() * 4000.f;
		const FVector Aim = GetWorld()->LineTraceSingleByChannel(Hit, ViewLocation, End, ECC_Visibility, Params) ? Hit.ImpactPoint : End;
		Velocity = (Aim - Start).GetSafeNormal() * FMath::Max(100.f, FireballSpeed);
	}
	FActorSpawnParameters Params;
	Params.Owner = PlayerCharacter;
	Params.Instigator = PlayerCharacter;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (APlayerFireballProjectile* Projectile = GetWorld()->SpawnActor<APlayerFireballProjectile>(FireballProjectileClass, Start, Velocity.Rotation(), Params))
	{
		Projectile->Launch(Velocity, FireballDamage, FireballGravityScale);
		UGameplayStatics::PlaySoundAtLocation(this, SoundSpellFireball, Start, 1.0f, 1.0f);
	}
}
