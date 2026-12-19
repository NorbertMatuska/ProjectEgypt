#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PlayerAbility.h"
#include "AbilityRemnant.generated.h"

class ASetCharacter;
class UStaticMeshComponent;

UCLASS()
class PROJECTEGYPT_API AAbilityRemnant : public AActor
{
	GENERATED_BODY()
public:
	AAbilityRemnant();
	virtual void Tick(float DeltaSeconds) override;
	void Initialize(EPlayerAbilityType Type);
	EPlayerAbilityType GetAbility() const { return Ability; }
	bool CanAbsorb(const ASetCharacter* Player) const;
	bool Claim(ASetCharacter* Player);

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Visual;
	UPROPERTY(VisibleInstanceOnly)
	EPlayerAbilityType Ability = EPlayerAbilityType::None;
	bool bClaimed = false;
	float Age = 0.f;
};
