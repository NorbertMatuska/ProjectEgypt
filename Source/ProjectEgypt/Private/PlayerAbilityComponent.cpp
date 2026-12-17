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
#include "PlayerPersistentState.h"

// Sets default values for this component's properties
UPlayerAbilityComponent::UPlayerAbilityComponent()
{
	// ability phases will run on timers, so no tick is needed
	PrimaryComponentTick.bCanEverTick = false;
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

	if (Ability->bRequiresLockOnTarget && !LockOnTarget) return false;

	if (Ability->MaxRange > 0 && LockOnTarget
		&& FVector::Dist2D(PlayerCharacter->GetActorLocation(), LockOnTarget->GetActorLocation()) > Ability->MaxRange) return false;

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
		case EPlayerAbilityType::None:
		{
			break;
		}
	}
	AbilityTarget = nullptr;
	OnAbilityEnded.Broadcast(CurrentAbilityType, false);
}

void UPlayerAbilityComponent::CancelCurrentAbility()
{
	GetWorld()->GetTimerManager().ClearTimer(CastTimerHandle);
	EPlayerAbilityType CurrentAbilityType = CurrentAbility;
	CurrentAbility = EPlayerAbilityType::None;
	StopCastAnimation();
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
}

void UPlayerAbilityComponent::ApplyAbilityEffectExecute()
{
	AActor* Target = AbilityTarget.Get();
	if (!Target) return;
	UHealthComponent* TargetHealthComponent = Target->FindComponentByClass<UHealthComponent>();
	if (!TargetHealthComponent) return;
	float TargetHealth = TargetHealthComponent->GetResourceValue();
	if (TargetHealth <= 0) return;
	UGameplayStatics::ApplyDamage(Target, TargetHealth, PlayerCharacter->GetController(), PlayerCharacter, UDamageType::StaticClass());
}