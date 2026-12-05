#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PlayerAbilityComponent.generated.h"

class ASetCharacter;
class UPlayerManaComponent;
class UStaffCombatComponent;


UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class PROJECTEGYPT_API UPlayerAbilityComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	// Sets default values for this component's properties
	UPlayerAbilityComponent();

protected:
	// Called when the game starts
	virtual void BeginPlay() override;

private:
	UPROPERTY(Transient)
	TObjectPtr<ASetCharacter> PlayerCharacter;

	UPROPERTY(Transient)
	TObjectPtr<UPlayerManaComponent> Mana;

	UPROPERTY(Transient)
	TObjectPtr<UStaffCombatComponent> StaffCombat;
};
