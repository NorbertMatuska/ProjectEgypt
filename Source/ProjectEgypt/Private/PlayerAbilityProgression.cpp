#include "PlayerAbilityComponent.h"
#include "AbilityRemnant.h"
#include "SetCharacter.h"
#include "StaffCombatComponent.h"
#include "ProjectEgyptGameInstance.h"
#include "AI/EnemyCharacter.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Components/SkeletalMeshComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "TimerManager.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"

bool UPlayerAbilityComponent::IsOffensiveAbility(EPlayerAbilityType Type)
{
	return Type == EPlayerAbilityType::Fireball || Type == EPlayerAbilityType::JumpSlam ||
		Type == EPlayerAbilityType::SkyLaser || Type == EPlayerAbilityType::PoisonSpit;
}

FText UPlayerAbilityComponent::GetAbilityDisplayName(EPlayerAbilityType Type)
{
	switch (Type)
	{
	case EPlayerAbilityType::Fireball: return NSLOCTEXT("Abilities", "Fireball", "Fireball");
	case EPlayerAbilityType::JumpSlam: return NSLOCTEXT("Abilities", "LeapSlam", "Leap Slam");
	case EPlayerAbilityType::SkyLaser: return NSLOCTEXT("Abilities", "SkyLaser", "Sky Laser");
	case EPlayerAbilityType::PoisonSpit: return NSLOCTEXT("Abilities", "PoisonSpit", "Poison Spit");
	case EPlayerAbilityType::Heal: return NSLOCTEXT("Abilities", "Heal", "Heal");
	case EPlayerAbilityType::Execute: return NSLOCTEXT("Abilities", "Execute", "Execute");
	default: return FText::GetEmpty();
	}
}

EPlayerAbilityType UPlayerAbilityComponent::ResolveHUDAbility(EPlayerAbilityType Slot) const
{
	return Slot == EPlayerAbilityType::Fireball ? SelectedOffensiveAbility : Slot;
}

void UPlayerAbilityComponent::TryActivateSelectedAbility()
{
	TryActivateAbility(SelectedOffensiveAbility);
}

void UPlayerAbilityComponent::CycleOffensiveAbility()
{
	if (IsCasting() || !IsValid(PlayerCharacter) || PlayerCharacter->IsDead()) return;
	const EPlayerAbilityType Order[] = { EPlayerAbilityType::Fireball, EPlayerAbilityType::JumpSlam, EPlayerAbilityType::SkyLaser, EPlayerAbilityType::PoisonSpit };
	int32 Current = 0;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Order); ++Index) if (Order[Index] == SelectedOffensiveAbility) Current = Index;
	for (int32 Step = 1; Step <= UE_ARRAY_COUNT(Order); ++Step)
	{
		const EPlayerAbilityType Next = Order[(Current + Step) % UE_ARRAY_COUNT(Order)];
		if (Next != SelectedOffensiveAbility && Abilities.Contains(Next) && IsAbilityUnlocked(Next))
		{
			const EPlayerAbilityType Previous = SelectedOffensiveAbility;
			SelectedOffensiveAbility = Next;
			BeginSpellSwitch(Previous, Next);
			UnlockMessage = FText::Format(NSLOCTEXT("Abilities", "Selected", "{0} selected"), GetAbilityDisplayName(Next));
			UnlockMessageUntil = GetWorld()->GetTimeSeconds() + 1.5f;
			PersistAbilityProgress();
			return;
		}
	}
}

void UPlayerAbilityComponent::PersistAbilityProgress()
{
	if (UProjectEgyptGameInstance* Game = GetWorld()->GetGameInstance<UProjectEgyptGameInstance>()) Game->SaveAbilityProgress(PlayerCharacter);
}

bool UPlayerAbilityComponent::CanReachRemnant(const AAbilityRemnant* Remnant) const
{
	if (!IsValid(PlayerCharacter) || !IsValid(Remnant) || !Remnant->CanAbsorb(PlayerCharacter) ||
		FVector::DistSquared(PlayerCharacter->GetActorLocation(), Remnant->GetActorLocation()) > FMath::Square(AbsorptionRange)) return false;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AbilityAbsorption), false, PlayerCharacter);
	Params.AddIgnoredActor(Remnant);
	return !GetWorld()->LineTraceTestByChannel(PlayerCharacter->GetActorLocation(), Remnant->GetActorLocation(), ECC_Visibility, Params);
}

AAbilityRemnant* UPlayerAbilityComponent::FindNearbyRemnant() const
{
	if (!IsValid(PlayerCharacter) || PlayerCharacter->IsDead() || !GetWorld()) return nullptr;
	AAbilityRemnant* Best = nullptr;
	float BestDistance = FMath::Square(AbsorptionRange);
	for (TActorIterator<AAbilityRemnant> It(GetWorld()); It; ++It)
	{
		const float Distance = FVector::DistSquared(PlayerCharacter->GetActorLocation(), It->GetActorLocation());
		if (Distance < BestDistance && CanReachRemnant(*It))
		{
			Best = *It;
			BestDistance = Distance;
		}
	}
	return Best;
}

FText UPlayerAbilityComponent::GetAbsorptionPrompt() const
{
	if (IsAbsorbing()) return NSLOCTEXT("Abilities", "Absorbing", "Absorbing…");
	if (GetWorld() && GetWorld()->GetTimeSeconds() < UnlockMessageUntil) return UnlockMessage;
	if (IsCasting() || !NearbyRemnant.IsValid() || !PlayerCharacter || PlayerCharacter->IsHitReacting() ||
		PlayerCharacter->IsDodging() || (StaffCombat && (StaffCombat->IsAttacking() || StaffCombat->IsGuarding()))) return FText::GetEmpty();
	return FText::Format(NSLOCTEXT("Abilities", "AbsorbPrompt", "Hold {0} to absorb {1}"),
		PlayerCharacter->GetAbilityKeyText(EPlayerAbilityType::Absorb), GetAbilityDisplayName(NearbyRemnant->GetAbility()));
}

void UPlayerAbilityComponent::ReleaseAbsorption()
{
	if (IsAbsorbing()) CancelCurrentAbility();
}

void UPlayerAbilityComponent::ResetAbsorbedAbilities()
{
	if (!IsValid(PlayerCharacter) || PlayerCharacter->IsDead()) return;
	CancelCurrentAbility();
	for (EPlayerAbilityType Type : { EPlayerAbilityType::JumpSlam, EPlayerAbilityType::SkyLaser, EPlayerAbilityType::PoisonSpit })
	{
		UnlockedAbilities.Remove(Type);
		PlayerAbilityCooldowns.Remove(Type);
	}
	UnlockedAbilities.Add(EPlayerAbilityType::Fireball);
	SelectedOffensiveAbility = EPlayerAbilityType::Fireball;
	SpellSwitchVisibleUntil = 0;
	SpellSwitchOrder.Reset();
	if (UProjectEgyptGameInstance* Game = GetWorld()->GetGameInstance<UProjectEgyptGameInstance>()) Game->SaveAbilityProgress(PlayerCharacter, true);
	for (TActorIterator<AEnemyCharacter> It(GetWorld()); It; ++It) It->RefreshAbilityRemnant(PlayerCharacter);
	NearbyRemnant = FindNearbyRemnant();
	UnlockMessage = NSLOCTEXT("Abilities", "ResetAbsorbed", "Absorbed abilities reset");
	UnlockMessageUntil = GetWorld()->GetTimeSeconds() + 2.f;
}

void UPlayerAbilityComponent::FinishAbsorption()
{
	AAbilityRemnant* Remnant = Cast<AAbilityRemnant>(AbilityTarget.Get());
	if (CanReachRemnant(Remnant)) {
		Remnant->Claim(PlayerCharacter);
		UGameplayStatics::PlaySoundAtLocation(this, SoundSpellAbsorb, PlayerCharacter->GetActorLocation(), 1.0f, 1.0f);
	}
}

void UPlayerAbilityComponent::StartAbsorptionEffect()
{
	StopAbsorptionEffect(true);
	if (!IsValid(PlayerCharacter) || !AbilityTarget.IsValid() || !AbsorptionEffect) return;
	ActiveAbsorptionEffect = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, AbsorptionEffect,
		AbilityTarget->GetActorLocation(), FRotator::ZeroRotator, FVector::OneVector, true, false,
		ENCPoolMethod::None, false);
	if (!IsValid(ActiveAbsorptionEffect)) return;
	UpdateAbsorptionEffect();
	// hand animation is evaluated before timers; simulate the stream afterwards
	ActiveAbsorptionEffect->SetTickGroup(TG_PostUpdateWork);
	ActiveAbsorptionEffect->AddTickPrerequisiteComponent(PlayerCharacter->GetMesh());
	ActiveAbsorptionEffect->Activate(true);
	GetWorld()->GetTimerManager().SetTimer(AbsorptionEffectTimer, this,
		&UPlayerAbilityComponent::UpdateAbsorptionEffect, 1.f / 60.f, true);
}

void UPlayerAbilityComponent::UpdateAbsorptionEffect()
{
	if (!IsValid(ActiveAbsorptionEffect))
	{
		GetWorld()->GetTimerManager().ClearTimer(AbsorptionEffectTimer);
		ActiveAbsorptionEffect = nullptr;
		return;
	}
	if (!IsValid(PlayerCharacter) || PlayerCharacter->IsDead()) { StopAbsorptionEffect(true); return; }
	const USkeletalMeshComponent* Mesh = PlayerCharacter->GetMesh();
	const FVector Target = Mesh && Mesh->DoesSocketExist(AbsorptionHandSocket)
		? Mesh->GetSocketLocation(AbsorptionHandSocket)
		: PlayerCharacter->GetActorLocation() + FVector(0, 0, 35);
	const FVector Source = IsAbsorbing() && AbilityTarget.IsValid() ? AbilityTarget->GetActorLocation() : ActiveAbsorptionEffect->GetComponentLocation();
	ActiveAbsorptionEffect->SetVariablePosition(TEXT("User.SourcePosition"), Source);
	ActiveAbsorptionEffect->SetVariablePosition(TEXT("User.TargetPosition"), Target);
	ActiveAbsorptionEffect->SetVariableVec3(TEXT("User.FlowAxis"), (Target - Source).GetSafeNormal());
}

void UPlayerAbilityComponent::StopAbsorptionEffect(bool bImmediate)
{
	if (!bImmediate && IsValid(ActiveAbsorptionEffect))
	{
		// keep the last particles aimed at the moving hand after spawning stops
		ActiveAbsorptionEffect->Deactivate();
		return;
	}
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(AbsorptionEffectTimer);
	if (!IsValid(ActiveAbsorptionEffect)) return;
	ActiveAbsorptionEffect->DestroyComponent();
	ActiveAbsorptionEffect = nullptr;
}
