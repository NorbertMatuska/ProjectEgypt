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
#include "GlyphDrawActor.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "NiagaraFunctionLibrary.h"
#include "UObject/ConstructorHelpers.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "Engine/Texture2D.h"
#include "GameFramework/PlayerController.h"
#include "Components/SkeletalMeshComponent.h"
#include "HAL/IConsoleManager.h"
#include "PlayerPersistentState.h"
#include "Components/AudioComponent.h"
#include "ProjectEgyptGameInstance.h"
#include "ProjectEgyptSaveGame.h"
#include "AbilityRemnant.h"
#include "AI/SkyLaserAttack.h"
#include "Camera/CameraShakeBase.h"
#include "Materials/MaterialInterface.h"

namespace
{
	// session-only toggle for trying spells without spending mana
	TAutoConsoleVariable<int32> CVarFreeSpells(TEXT("egypt.FreeSpells"), 0,
		TEXT("Ignore spell mana costs while testing. 0 = normal costs, 1 = free spells."), ECVF_Cheat);
	FAutoConsoleCommandWithWorld ResetAbsorbedAbilitiesCommand(TEXT("egypt.ResetAbsorbedAbilities"),
		TEXT("Clear saved absorbed spells, equip Fireball, and restore available corpse pickups."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			ASetCharacter* Player = World ? Cast<ASetCharacter>(UGameplayStatics::GetPlayerCharacter(World, 0)) : nullptr;
			if (IsValid(Player) && !Player->IsDead() && Player->GetAbilityComponent()) Player->GetAbilityComponent()->ResetAbsorbedAbilities();
			else UE_LOG(LogTemp, Display, TEXT("Start Play with a living player to reset absorbed abilities."));
		}), ECVF_Cheat);
}

// Sets default values for this component's properties
UPlayerAbilityComponent::UPlayerAbilityComponent()
{
	// retry hud creation until the local viewport is ready
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.2f;
	FireballProjectileClass = APlayerFireballProjectile::StaticClass();
	static ConstructorHelpers::FClassFinder<AGlyphDrawActor> GlyphClass(TEXT("/Game/efekty/NS_Glyphs/BP_ExecuteGlyph"));
	if (GlyphClass.Succeeded()) ExecuteGlyphClass = GlyphClass.Class;
	FPlayerAbility Fireball;
	Fireball.ManaCost = 15.f;
	Fireball.CastDuration = 0.5f;
	Fireball.Cooldown = 0.8f;
	Fireball.bIsInterruptible = true;
	Abilities.Add(EPlayerAbilityType::Fireball, Fireball);
	StartingAbilities.Add(EPlayerAbilityType::Fireball);
	EnsureAbilityDefinitions();
	SkyLaserSettings.AbilityName = TEXT("Sky Laser");
	SkyLaserSettings.AbilityType = EEnemyAbilityType::SkyLaser;
	SkyLaserSettings.Damage = 50.f;
	SkyLaserSettings.ImpactRadius = 130.f;
	SkyLaserSettings.LaserDuration = 0.5f;
	PoisonSettings.Damage = 20.f;
	PoisonSettings.Speed = 1400.f;
	PoisonSettings.Duration = 6.f;
	PoisonSettings.TickInterval = 0.6f;
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> SkyEffect(TEXT("/Game/efekty/NS_SkyLaser/NS_SkyLaser"));
	SkyLaserSettings.LaserEffect = SkyEffect.Object;
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> LeapEffect(TEXT("/Game/efekty/NS_sparks/NS_sparks"));
	LeapImpactEffect = LeapEffect.Object;
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> LandingDust(TEXT("/Game/efekty/Prach/NS_LeapLandingDust"));
	LeapLandingDustEffect = LandingDust.Object;
	static ConstructorHelpers::FClassFinder<UCameraShakeBase> ImpactShake(TEXT("/Game/Player/Abilities/BP_FireballImpactShake"));
	LeapImpactShake = ImpactShake.Class;
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> PoisonHead(TEXT("/Game/efekty/NS_Poison/NS_PoisonSpit_Core"));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> PoisonTrail(TEXT("/Game/efekty/NS_Poison/NS_PoisonSpit_Trail"));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> PoisonImpact(TEXT("/Game/efekty/NS_Poison/NS_PoisonSpit_Impact"));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> PoisonPuddle(TEXT("/Game/efekty/NS_Poison/NS_PoisonPuddle"));
	PoisonHeadEffect = PoisonHead.Object;
	PoisonTrailEffect = PoisonTrail.Object;
	PoisonImpactEffect = PoisonImpact.Object;
	PoisonPuddleEffect = PoisonPuddle.Object;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Goo(TEXT("/Game/efekty/NS_Poison/M_PoisonGoo"));
	PoisonMaterial = Goo.Object;
	static ConstructorHelpers::FClassFinder<AGlyphDrawActor> PoisonRune(TEXT("/Game/efekty/NS_Glyphs/BP_PlayerPoisonGlyph"));
	PoisonGlyphClass = PoisonRune.Class;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> IconMaterial(TEXT("/Game/UI/Abilities/M_AbilityIcon"));
	AbilityIconMaterial = IconMaterial.Object;
	const struct { EPlayerAbilityType Type; const TCHAR* Path; } Icons[] = {
		{ EPlayerAbilityType::Heal, TEXT("/Game/UI/Abilities/T_Ability_Heal") },
		{ EPlayerAbilityType::Execute, TEXT("/Game/UI/Abilities/T_Ability_Execute") },
		{ EPlayerAbilityType::Fireball, TEXT("/Game/UI/Abilities/T_Ability_Fireball") },
		{ EPlayerAbilityType::JumpSlam, TEXT("/Game/UI/Abilities/T_Ability_Leap") },
		{ EPlayerAbilityType::SkyLaser, TEXT("/Game/UI/Abilities/T_Ability_SkyLaser") },
		{ EPlayerAbilityType::PoisonSpit, TEXT("/Game/UI/Abilities/T_Ability_PoisonSpit") }
	};
	for (const auto& Entry : Icons)
	{
		ConstructorHelpers::FObjectFinder<UTexture2D> Icon(Entry.Path);
		if (Icon.Succeeded()) AbilityIcons.Add(Entry.Type, Icon.Object);
	}
}

void UPlayerAbilityComponent::EnsureAbilityDefinitions()
{
	const auto Add = [this](EPlayerAbilityType Type, float Cost, float Duration, float Cooldown, float Range)
	{
		if (Abilities.Contains(Type)) return;
		FPlayerAbility Ability;
		Ability.ManaCost = Cost;
		Ability.CastDuration = Duration;
		Ability.Cooldown = Cooldown;
		Ability.MaxRange = Range;
		Ability.bIsInterruptible = true;
		Abilities.Add(Type, Ability);
	};
	Add(EPlayerAbilityType::JumpSlam, 0.f, 1.4f, 3.f, 1200.f);
	Add(EPlayerAbilityType::SkyLaser, 40.f, 0.9f, 4.f, 1600.f);
	Add(EPlayerAbilityType::PoisonSpit, 25.f, 0.6f, 3.f, 0.f);
	Add(EPlayerAbilityType::Absorb, 0.f, 1.4f, 0.f, 0.f);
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
	PlayerCharacter->GetMesh()->AddTickPrerequisiteComponent(this);

	UnlockedAbilities.Append(StartingAbilities);
	UnlockedAbilities.Add(EPlayerAbilityType::Fireball);
	EnsureAbilityDefinitions();
	if (const FPlayerAbility* Heal = Abilities.Find(EPlayerAbilityType::Heal)) Abilities[EPlayerAbilityType::Absorb].CastAnimation = Heal->CastAnimation;
	if (const FPlayerAbility* Fire = Abilities.Find(EPlayerAbilityType::Fireball))
	{
		if (!Abilities[EPlayerAbilityType::SkyLaser].CastAnimation) Abilities[EPlayerAbilityType::SkyLaser].CastAnimation = Fire->CastAnimation;
		if (!Abilities[EPlayerAbilityType::PoisonSpit].CastAnimation) Abilities[EPlayerAbilityType::PoisonSpit].CastAnimation = Fire->CastAnimation;
	}
	if (const UProjectEgyptGameInstance* Game = GetWorld()->GetGameInstance<UProjectEgyptGameInstance>())
	{
		if (const UProjectEgyptSaveGame* Save = Game->GetLastSave())
		{
			UnlockedAbilities.Append(Save->PlayerState.UnlockedAbilities);
			SelectedOffensiveAbility = Save->PlayerState.SelectedOffensiveAbility;
		}
	}
	if (!IsOffensiveAbility(SelectedOffensiveAbility) || !IsAbilityUnlocked(SelectedOffensiveAbility)) SelectedOffensiveAbility = EPlayerAbilityType::Fireball;

}

void UPlayerAbilityComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (bLeapActive) TickLeap(DeltaTime);
	if (IsValid(PlayerCharacter) && !PlayerCharacter->IsDead())
	{
		NearbyRemnant = FindNearbyRemnant();
		if (IsAbsorbing() && !CanReachRemnant(Cast<AAbilityRemnant>(AbilityTarget.Get()))) CancelCurrentAbility();
	}
	for (auto It = PoisonExposure.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid() || It.Key()->IsDead() || GetWorld()->GetTimeSeconds() - It.Value().LastContactTime > 3.f) It.RemoveCurrent();
	}
	if (bExecuteSlowdown)
	{
		const float RealDelta = GetWorld()->GetTime().GetDeltaRealTimeSeconds();
		UpdateExecuteSlowdown(RealDelta);
		if (CurrentAbility == EPlayerAbilityType::Execute)
		{
			ExecuteCastElapsed += RealDelta;
			const FPlayerAbility* Ability = Abilities.Find(CurrentAbility);
			if (Ability && ExecuteCastElapsed >= Ability->CastDuration) FinishCurrentAbility();
		}
	}
	if (!IsValid(PlayerCharacter) || !PlayerCharacter->IsLocallyControlled()) RemoveAbilityHUD();
	else CreateAbilityHUD();
}

void UPlayerAbilityComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	RemoveAbilityHUD();
	CancelCurrentAbility();
	ResetExecuteSlowdown();
	RestoreCastMovementSpeed();
	StopHealEffect(true);
	StopAbsorptionEffect(true);
	if (IsValid(ExecuteGlyph)) ExecuteGlyph->Destroy();
	ExecuteGlyph = nullptr;
	if (IsValid(HealGlyph)) HealGlyph->Destroy();
	HealGlyph = nullptr;
	if (IsValid(FireballGlyph)) FireballGlyph->Destroy();
	FireballGlyph = nullptr;
	if (IsValid(PoisonGlyph)) PoisonGlyph->Destroy();
	PoisonGlyph = nullptr;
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
	if (Type == EPlayerAbilityType::Execute) return FMath::Clamp(ExecuteCastElapsed / Ability->CastDuration, 0.f, 1.f);
	if (Type == EPlayerAbilityType::JumpSlam && bLeapActive) return FMath::Clamp(LeapElapsed / FMath::Max(0.1f, LeapRetreatTime + LeapRiseTime + LeapFlightTime), 0.f, 1.f);
	return FMath::Clamp(GetWorld()->GetTimerManager().GetTimerElapsed(CastTimerHandle) / Ability->CastDuration, 0.f, 1.f);
}

void UPlayerAbilityComponent::WriteState(FPlayerPersistentState& State) const
{
	State.CooldownsRemaining.Reset();
	State.UnlockedAbilities = UnlockedAbilities;
	State.SelectedOffensiveAbility = SelectedOffensiveAbility;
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
	SelectedOffensiveAbility = IsOffensiveAbility(State.SelectedOffensiveAbility) && IsAbilityUnlocked(State.SelectedOffensiveAbility)
		? State.SelectedOffensiveAbility : EPlayerAbilityType::Fireball;
	const float Now = GetWorld()->GetTimeSeconds();
	for (const TPair<EPlayerAbilityType, float>& Pair : State.CooldownsRemaining)
	{
		const FPlayerAbility* Definition = Abilities.Find(Pair.Key);
		if (!Definition) continue;
		const float Remaining = FMath::Clamp(Pair.Value, 0.f, FMath::Max(0.f, Definition->Cooldown));
		if (Remaining > 0.f) PlayerAbilityCooldowns.Add(Pair.Key, Now + Remaining);
	}
}


void UPlayerAbilityComponent::TryActivateAbility(EPlayerAbilityType Type) 
{
	if (!CanActivateAbility(Type)) return;
	if (!PrepareOffensiveAbility(Type)) return;

	if (Type == EPlayerAbilityType::JumpSlam)
	{
		PlayerCharacter->PrepareForLeapAbility();
	}
	else if (Type != EPlayerAbilityType::Fireball)
	{
		PlayerCharacter->PrepareForStaffAttack();
	}
	if (Type == EPlayerAbilityType::Execute)
	{
		PlayerCharacter->ConsumeMovementInputVector();
		PlayerCharacter->GetCharacterMovement()->StopMovementImmediately();
	}

	const FPlayerAbility* Ability = Abilities.Find(Type);

	const float RequiredMana = GetRequiredMana(*Ability);

	if (RequiredMana > 0.f) Mana->UpdateResourceValue(-RequiredMana);

	CurrentAbility = Type;

	CurrentCastSound = UGameplayStatics::SpawnSoundAttached(Ability->CastSound, PlayerCharacter->FindComponentByClass<USceneComponent>());

	AbilityTarget = Type == EPlayerAbilityType::Absorb ? static_cast<AActor*>(FindNearbyRemnant()) : PlayerCharacter->GetLockOnTarget();
	if (Type == EPlayerAbilityType::Absorb && !AbilityTarget.IsValid()) { CancelCurrentAbility(); return; }
	if (Type == EPlayerAbilityType::Absorb)
	{
		PlayerCharacter->ConsumeMovementInputVector();
		PlayerCharacter->GetCharacterMovement()->StopMovementImmediately();
		StartAbsorptionEffect();
	}
	if (Type == EPlayerAbilityType::Execute)
	{
		PlayerCharacter->BeginExecuteCamera();
		StartExecuteGlyph(Ability->CastDuration);
		StartExecuteSlowdown();
	}
	if ((Type == EPlayerAbilityType::Heal || Type == EPlayerAbilityType::SkyLaser) && Ability->CastDuration > 0.f)
	{
		// both casts allow slow walking, with normal movement restored on every exit
		UCharacterMovementComponent* Movement = PlayerCharacter->GetCharacterMovement();
		WalkSpeedBeforeCast = Movement->MaxWalkSpeed;
		bCastMovementSlowed = true;
		const float Multiplier = Type == EPlayerAbilityType::Heal ? HealWalkSpeedMultiplier : SkyLaserWalkSpeedMultiplier;
		Movement->MaxWalkSpeed = WalkSpeedBeforeCast * FMath::Clamp(Multiplier, 0.f, 1.f);
		Movement->Velocity = Movement->Velocity.GetClampedToMaxSize2D(Movement->MaxWalkSpeed);
	}
	if (Type == EPlayerAbilityType::Heal && Ability->CastDuration > 0.f)
	{
		StartHealEffect();
		if (IsValid(HealGlyph)) HealGlyph->Destroy();
		HealGlyph = SpawnCastGlyph(HealGlyphClass, Ability->CastDuration);
	}
	if (Type == EPlayerAbilityType::Fireball && Ability->CastDuration > 0.f)
	{
		if (IsValid(FireballGlyph)) FireballGlyph->Destroy();
		FireballGlyph = SpawnCastGlyph(FireballGlyphClass, Ability->CastDuration);
	}
	if (Type == EPlayerAbilityType::PoisonSpit && Ability->CastDuration > 0.f)
	{
		if (IsValid(PoisonGlyph)) PoisonGlyph->Destroy();
		PoisonGlyph = SpawnCastGlyph(PoisonGlyphClass, Ability->CastDuration);
	}

	PlayerAbilityCooldowns.Add(CurrentAbility, GetWorld()->GetTimeSeconds() + Ability->Cooldown);

	OnAbilityStarted.Broadcast(Type, Ability->CastDuration);
	if (Type == EPlayerAbilityType::JumpSlam)
	{
		BeginLeap();
		return;
	}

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
		// execute uses an undilated clock; other abilities keep their normal timers
		if (Type != EPlayerAbilityType::Execute)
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

	const bool bLeap = Type == EPlayerAbilityType::JumpSlam;
	if (PlayerCharacter->IsHitReacting() || (PlayerCharacter->IsDodging() && !bLeap)) return false;

	UCharacterMovementComponent* PlayerMovement = PlayerCharacter->GetCharacterMovement();

	if (!PlayerMovement || (!PlayerMovement->IsMovingOnGround() && !(bLeap && PlayerMovement->IsFalling()))) return false;

	if (StaffCombat->IsAttacking() || StaffCombat->IsGuarding()) return false;

	if (Type != EPlayerAbilityType::Absorb && !IsAbilityUnlocked(Type)) return false;
	if (Type == EPlayerAbilityType::Absorb && !FindNearbyRemnant()) return false;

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
		if (IsOffensiveAbility(Type))
		{
			const EPlayerAbilityType Previous = SelectedOffensiveAbility;
			SelectedOffensiveAbility = Type;
			BeginSpellSwitch(Previous, Type);
		}
		UnlockMessage = FText::Format(NSLOCTEXT("Abilities", "Absorbed", "{0} absorbed — equipped on F"), GetAbilityDisplayName(Type));
		UnlockMessageUntil = GetWorld()->GetTimeSeconds() + 4.f;
		PersistAbilityProgress();
		OnAbilityUnlocked.Broadcast(Type);
	}
}

float UPlayerAbilityComponent::GetRequiredMana(const FPlayerAbility& Ability) const
{
	if (CVarFreeSpells.GetValueOnGameThread() != 0) return 0.f;
	return Ability.bRequiresFullMana ? Mana->GetMaxResourceValue() : Ability.ManaCost;
}

bool UPlayerAbilityComponent::HasAbilityMana(EPlayerAbilityType Type) const
{
	const FPlayerAbility* Ability = Abilities.Find(Type);
	return Mana && Ability && Mana->GetResourceValue() + UE_KINDA_SMALL_NUMBER >= GetRequiredMana(*Ability);
}

void UPlayerAbilityComponent::FinishCurrentAbility() 
{
	EPlayerAbilityType CurrentAbilityType = CurrentAbility;
	CurrentAbility = EPlayerAbilityType::None;
	RestoreCastMovementSpeed();
	StopCastAnimation();
	switch (CurrentAbilityType) {
		case EPlayerAbilityType::Heal:
		{
			StopHealEffect();
			if (IsValid(HealGlyph)) HealGlyph->EndCameraPresentation(true);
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
			if (IsValid(FireballGlyph)) FireballGlyph->EndCameraPresentation(true);
			ApplyAbilityEffectFireball();
			break;
		}
		case EPlayerAbilityType::Absorb:
			StopAbsorptionEffect();
			FinishAbsorption();
			break;
		case EPlayerAbilityType::JumpSlam:
			StopLeap();
			break;
		case EPlayerAbilityType::SkyLaser:
			if (IsValid(ActiveSkyLaser)) ActiveSkyLaser->Fire();
			ActiveSkyLaser = nullptr;
			break;
		case EPlayerAbilityType::PoisonSpit:
			if (IsValid(PoisonGlyph)) PoisonGlyph->EndCameraPresentation(true);
			ApplyAbilityEffectPoison();
			break;
		case EPlayerAbilityType::None:
		{
			break;
		}
	}
	if (CurrentAbilityType == EPlayerAbilityType::Execute)
	{
		EndExecuteSlowdown();
		if (IsValid(ExecuteGlyph)) ExecuteGlyph->EndCameraPresentation(true);
		if (PlayerCharacter) PlayerCharacter->EndExecuteCamera();
	}
	AbilityTarget = nullptr;
	OnAbilityEnded.Broadcast(CurrentAbilityType, false);
}

void UPlayerAbilityComponent::CancelCurrentAbility()
{
	if (IsValid(ActiveSkyLaser)) ActiveSkyLaser->Destroy();
	ActiveSkyLaser = nullptr;
	StopLeap();
	const bool bWasExecute = CurrentAbility == EPlayerAbilityType::Execute;
	GetWorld()->GetTimerManager().ClearTimer(CastTimerHandle);
	EPlayerAbilityType CurrentAbilityType = CurrentAbility;
	CurrentAbility = EPlayerAbilityType::None;
	RestoreCastMovementSpeed();
	StopCastAnimation();
	if (CurrentAbilityType == EPlayerAbilityType::Heal)
	{
		StopHealEffect(PlayerCharacter && PlayerCharacter->IsDead());
		if (IsValid(HealGlyph)) HealGlyph->EndCameraPresentation(false);
	}
	if (CurrentAbilityType == EPlayerAbilityType::Absorb) StopAbsorptionEffect(true);
	if (CurrentAbilityType == EPlayerAbilityType::PoisonSpit && IsValid(PoisonGlyph)) PoisonGlyph->EndCameraPresentation(false);
	if (CurrentAbilityType == EPlayerAbilityType::Fireball && IsValid(FireballGlyph)) FireballGlyph->EndCameraPresentation(false);
	if (bWasExecute)
	{
		EndExecuteSlowdown();
		if (IsValid(ExecuteGlyph)) ExecuteGlyph->EndCameraPresentation(false);
		if (PlayerCharacter) PlayerCharacter->EndExecuteCamera();
	}
	AbilityTarget = nullptr;
	if (CurrentAbilityType == EPlayerAbilityType::None) return;
	OnAbilityEnded.Broadcast(CurrentAbilityType, true);
	if (IsValid(CurrentCastSound)) {
		CurrentCastSound->Stop();
	}
	UGameplayStatics::PlaySoundAtLocation(this, SoundCastInterrupted, PlayerCharacter->GetActorLocation(), 1.0f, 1.0f);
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

bool UPlayerAbilityComponent::IsMobileCasting() const
{
	return CurrentAbility == EPlayerAbilityType::Fireball || CurrentAbility == EPlayerAbilityType::Heal ||
		CurrentAbility == EPlayerAbilityType::PoisonSpit || CurrentAbility == EPlayerAbilityType::SkyLaser;
}

void UPlayerAbilityComponent::RestoreCastMovementSpeed()
{
	if (!bCastMovementSlowed) return;
	if (IsValid(PlayerCharacter))
	{
		PlayerCharacter->GetCharacterMovement()->MaxWalkSpeed = WalkSpeedBeforeCast;
	}
	bCastMovementSlowed = false;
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

void UPlayerAbilityComponent::StartExecuteSlowdown()
{
	ResetExecuteSlowdown();
	OriginalTimeScale = UGameplayStatics::GetGlobalTimeDilation(this);
	OriginalAnimRate = PlayerCharacter->GetMesh()->GlobalAnimRateScale;
	OriginalTickInterval = GetComponentTickInterval();
	SetComponentTickIntervalAndCooldown(0.f);
	ExecuteCastElapsed = SlowElapsed = 0.f;
	bExecuteSlowdown = true;
	bReturningTimeScale = false;
}

void UPlayerAbilityComponent::EndExecuteSlowdown()
{
	if (!bExecuteSlowdown || bReturningTimeScale) return;
	bReturningTimeScale = true;
	SlowElapsed = 0.f;
	ReturnTimeScale = UGameplayStatics::GetGlobalTimeDilation(this);
	if (IsValid(PlayerCharacter)) PlayerCharacter->GetMesh()->GlobalAnimRateScale = OriginalAnimRate;
}

void UPlayerAbilityComponent::UpdateExecuteSlowdown(float RealDelta)
{
	if (!IsValid(PlayerCharacter) || !PlayerCharacter->GetController())
	{
		CancelCurrentAbility();
		ResetExecuteSlowdown();
		return;
	}
	SlowElapsed += FMath::Max(0.f, RealDelta);
	const float Duration = bReturningTimeScale ? ExecuteSlowOutTime : ExecuteSlowInTime;
	const float Alpha = FMath::Clamp(SlowElapsed / FMath::Max(0.01f, Duration), 0.f, 1.f);
	const float Ease = FMath::SmoothStep(0.f, 1.f, Alpha);
	const float Scale = bReturningTimeScale ? FMath::Lerp(ReturnTimeScale, OriginalTimeScale, Ease) :
		FMath::Lerp(OriginalTimeScale, OriginalTimeScale * FMath::Clamp(ExecuteTimeScale, 0.01f, 1.f), Ease);
	UGameplayStatics::SetGlobalTimeDilation(this, Scale);
	if (!bReturningTimeScale)
	{
		// the casting animation stays in step with the glyph
		PlayerCharacter->GetMesh()->GlobalAnimRateScale = OriginalAnimRate * RealDelta /
			FMath::Max(UE_SMALL_NUMBER, GetWorld()->GetDeltaSeconds());
	}
	if (bReturningTimeScale && Alpha >= 1.f) ResetExecuteSlowdown();
}

void UPlayerAbilityComponent::ResetExecuteSlowdown()
{
	if (!bExecuteSlowdown) return;
	UGameplayStatics::SetGlobalTimeDilation(this, OriginalTimeScale);
	if (IsValid(PlayerCharacter)) PlayerCharacter->GetMesh()->GlobalAnimRateScale = OriginalAnimRate;
	SetComponentTickInterval(OriginalTickInterval);
	bExecuteSlowdown = bReturningTimeScale = false;
}

void UPlayerAbilityComponent::StartExecuteGlyph(float CastDuration)
{
	if (IsValid(ExecuteGlyph)) ExecuteGlyph->Destroy();
	ExecuteGlyph = SpawnCastGlyph(ExecuteGlyphClass, CastDuration);
}

AGlyphDrawActor* UPlayerAbilityComponent::SpawnCastGlyph(TSubclassOf<AGlyphDrawActor> GlyphClass, float CastDuration)
{
	if (!PlayerCharacter || !PlayerCharacter->IsLocallyControlled() || !GlyphClass) return nullptr;
	APlayerController* Player = Cast<APlayerController>(PlayerCharacter->GetController());
	if (!Player) return nullptr;
	const FTransform Transform(PlayerCharacter->GetActorLocation());
	AGlyphDrawActor* Glyph = GetWorld()->SpawnActorDeferred<AGlyphDrawActor>(GlyphClass, Transform,
		PlayerCharacter, PlayerCharacter, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Glyph) return nullptr;
	Glyph->BeginCameraPresentation(Player);
	UGameplayStatics::FinishSpawningActor(Glyph, Transform);
	Glyph->StartDrawing(FMath::Max(0.f, CastDuration));
	return Glyph;
}


void UPlayerAbilityComponent::StartHealEffect()
{
	StopHealEffect(true);
	UNiagaraSystem* Effect = HealEffect.Get();
	if (!IsValid(PlayerCharacter) || !Effect) return;
	ActiveHealEffect = UNiagaraFunctionLibrary::SpawnSystemAttached(Effect, PlayerCharacter->GetRootComponent(),
		NAME_None, FVector::ZeroVector, FRotator::ZeroRotator, EAttachLocation::SnapToTarget, true, false,
		ENCPoolMethod::None, false);
	if (!IsValid(ActiveHealEffect)) return;
	// keep the effect upright and independent of the character's mesh scale
	ActiveHealEffect->SetAbsolute(false, true, true);
	ActiveHealEffect->SetWorldRotation(FRotator::ZeroRotator);
	ActiveHealEffect->SetWorldScale3D(FVector::OneVector);
	ActiveHealEffect->Activate(true);
}

void UPlayerAbilityComponent::StopHealEffect(bool bImmediate)
{
	if (!IsValid(ActiveHealEffect)) return;
	if (bImmediate) ActiveHealEffect->DestroyComponent();
	else
	{
		// stop spawning while the last particles finish falling
		ActiveHealEffect->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		ActiveHealEffect->Deactivate();
	}
	ActiveHealEffect = nullptr;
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
	UGameplayStatics::PlaySoundAtLocation(this, SoundSpellExecute, PlayerCharacter->GetActorLocation(), 1.0f, 1.0f);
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
