#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AI/EnemyAIController.h"
#include "Engine/TimerHandle.h"
#include "EnemyOverheadWidget.generated.h"

class UProgressBar;
class UImage;
class UHealthComponent;

// the floating UI above an enemy's head: health bar + Sekiro style awareness marker
// logic lives here, the look lives in a Blueprint child (WBP_EnemyOverhead) that must contain
// a ProgressBar named "HealthBar" and an Image named "AwarenessIcon"
UCLASS(Abstract)
class PROJECTEGYPT_API UEnemyOverheadWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// listen to the enemy's health, safe to call more than once
	void BindToHealth(UHealthComponent* Health);

	// listen to the controller's awareness changes, safe to call more than once (nullptr = unbind)
	void BindToController(AEnemyAIController* Controller);

protected:
	virtual void NativeOnInitialized() override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UProgressBar> HealthBar;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> AwarenessIcon;

	UPROPERTY(EditAnywhere, Category = "Awareness")
	FLinearColor SearchingColor = FLinearColor(1.f, 0.75f, 0.1f);

	UPROPERTY(EditAnywhere, Category = "Awareness")
	FLinearColor AlertedColor = FLinearColor(0.9f, 0.05f, 0.05f);

	// how long the red marker stays up after the enemy spots the player, 0 = stays until the state changes
	UPROPERTY(EditAnywhere, Category = "Awareness", meta = (ClampMin = "0.0", Units = "s"))
	float AlertedIconDuration = 2.f;

private:
	UFUNCTION()
	void HandleHealthChanged(float NewHealth, float MaxHealth);

	UFUNCTION()
	void HandleDepleted();

	UFUNCTION()
	void HandleAwarenessChanged(EEnemyAwareness NewState, AActor* Target);

	void ShowAwarenessIcon(const FLinearColor& Color);
	void HideAwarenessIcon();

	TWeakObjectPtr<UHealthComponent> BoundHealth;
	TWeakObjectPtr<AEnemyAIController> BoundController;
	FTimerHandle HideIconTimer;
	EEnemyAwareness PreviousAwareness = EEnemyAwareness::Unaware;
	bool bDead = false;
};
