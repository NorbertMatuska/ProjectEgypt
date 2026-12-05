#include "PlayerAbilityComponent.h"
#include "SetCharacter.h"
#include "PlayerManaComponent.h"
#include "StaffCombatComponent.h"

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
}
