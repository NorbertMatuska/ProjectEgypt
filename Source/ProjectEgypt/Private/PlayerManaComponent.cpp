#include "PlayerManaComponent.h"
#include "SetCharacter.h"

UPlayerManaComponent::UPlayerManaComponent()
{
	// the base resource component doesn't tick; mana needs it for the regen
	PrimaryComponentTick.bCanEverTick = true;
	StartingFraction = 0.1f;
}

void UPlayerManaComponent::BeginPlay()
{
	Super::BeginPlay();

	PlayerCharacter = Cast<ASetCharacter>(GetOwner());
	if (!PlayerCharacter)
	{
		return;
	}
	StaffCombat = PlayerCharacter->GetStaffCombat();
	if (StaffCombat)
	{
		StaffCombat->OnStaffHit.AddDynamic(this, &UPlayerManaComponent::HandleStaffHit);
		StaffCombat->OnDefenseResolved.AddDynamic(this, &UPlayerManaComponent::HandleDefenseResolved);
	}
}

void UPlayerManaComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (StaffCombat)
	{
		StaffCombat->OnStaffHit.RemoveDynamic(this, &UPlayerManaComponent::HandleStaffHit);
		StaffCombat->OnDefenseResolved.RemoveDynamic(this, &UPlayerManaComponent::HandleDefenseResolved);
	}
	Super::EndPlay(EndPlayReason);
}

void UPlayerManaComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!PlayerCharacter || PlayerCharacter->IsDead())
	{
		return;
	}
	// regenerate only up to the floor, mana above it has to be earned in combat
	const float Current = GetResourceValue();
	const float Floor = GetMaxResourceValue() * ManaRegenFloorFraction;
	if (Current < Floor)
	{
		UpdateResourceValue(FMath::Min(ManaRegenPerSecond * DeltaTime, Floor - Current));
	}
}

void UPlayerManaComponent::HandleStaffHit(AActor* Target, int32 ComboHit, float Damage)
{
	UpdateResourceValue(ManaPerHit);
}

void UPlayerManaComponent::HandleDefenseResolved(EStaffDefenseResult Result, AActor* Attacker)
{
	switch (Result)
	{
	case EStaffDefenseResult::Guarded:
		if (ManaPerGuard > 0.f)
		{
			UpdateResourceValue(ManaPerGuard);
		}
		break;
	case EStaffDefenseResult::PerfectParry:
		UpdateResourceValue(ManaPerPerfectParry);
		break;
	default:
		break;
	}
}
