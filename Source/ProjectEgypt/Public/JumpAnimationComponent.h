#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "JumpAnimationComponent.generated.h"

class ACharacter;
class UAnimMontage;
class UAnimSequence;

UCLASS(ClassGroup=(Animation), meta=(BlueprintSpawnableComponent))
class PROJECTEGYPT_API UJumpAnimationComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UJumpAnimationComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	bool HasAirborneAnimations() const { return JumpAnimation && FallAnimation; }

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Jump Animation")
	TObjectPtr<UAnimSequence> JumpAnimation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Jump Animation")
	TObjectPtr<UAnimSequence> FallAnimation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Jump Animation")
	TObjectPtr<UAnimSequence> LandAnimation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Jump Animation")
	FName AnimationSlot = TEXT("DefaultSlot");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Jump Animation", meta = (ClampMin = "0.0", Units = "s"))
	float BlendTime = 0.06f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Jump Animation", meta = (ClampMin = "0.1"))
	float LandingPlayRate = 1.5f;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	enum class EPhase : uint8 { None, Takeoff, Falling, Landing };
	void PlayAnimation(UAnimSequence* Sequence, EPhase Phase);
	void StopAnimation();

	UPROPERTY(Transient)
	TObjectPtr<ACharacter> Character;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> CurrentMontage;

	EPhase CurrentPhase = EPhase::None;
	bool bWasAirborne = false;
};
