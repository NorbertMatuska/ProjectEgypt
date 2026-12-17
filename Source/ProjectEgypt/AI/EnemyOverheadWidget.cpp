#include "AI/EnemyOverheadWidget.h"
#include "Components/ProgressBar.h"
#include "Components/Image.h"
#include "HealthComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"

void UEnemyOverheadWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// nothing shows until something happens. Hidden (not Collapsed) keeps the layout size stable,
	// so the widget doesn't jump around when parts appear
	HealthBar->SetVisibility(ESlateVisibility::Hidden);
	AwarenessIcon->SetVisibility(ESlateVisibility::Hidden);
}

void UEnemyOverheadWidget::BindToHealth(UHealthComponent* Health)
{
	if (UHealthComponent* Old = BoundHealth.Get(); Old && Old != Health)
	{
		Old->OnResourceChanged.RemoveDynamic(this, &ThisClass::HandleHealthChanged);
		Old->OnResourceDepleted.RemoveDynamic(this, &ThisClass::HandleDepleted);
	}

	BoundHealth = Health;
	if (!Health)
	{
		return;
	}

	Health->OnResourceChanged.AddUniqueDynamic(this, &ThisClass::HandleHealthChanged);
	Health->OnResourceDepleted.AddUniqueDynamic(this, &ThisClass::HandleDepleted);
	HandleHealthChanged(Health->GetResourceValue(), Health->GetMaxResourceValue());
}

void UEnemyOverheadWidget::BindToController(AEnemyAIController* Controller)
{
	if (AEnemyAIController* Old = BoundController.Get(); Old && Old != Controller)
	{
		Old->OnAwarenessChanged.RemoveDynamic(this, &ThisClass::HandleAwarenessChanged);
	}

	BoundController = Controller;
	if (!Controller)
	{
		return;
	}

	Controller->OnAwarenessChanged.AddUniqueDynamic(this, &ThisClass::HandleAwarenessChanged);
	HandleAwarenessChanged(Controller->GetAwareness(), Controller->GetTargetActor());
}

void UEnemyOverheadWidget::HandleHealthChanged(float NewHealth, float MaxHealth)
{
	const float Percent = MaxHealth > 0.f ? NewHealth / MaxHealth : 0.f;
	HealthBar->SetPercent(Percent);

	// Sekiro style: the bar only appears once the enemy has been hurt
	const bool bShow = !bDead && NewHealth < MaxHealth;
	HealthBar->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
}

void UEnemyOverheadWidget::HandleDepleted()
{
	// a boss can refill its health when the next phase begins
	if (BoundHealth.IsValid() && BoundHealth->GetResourceValue() > 0.f)
	{
		HandleHealthChanged(BoundHealth->GetResourceValue(), BoundHealth->GetMaxResourceValue());
		return;
	}
	bDead = true;
	HealthBar->SetVisibility(ESlateVisibility::Hidden);
	HideAwarenessIcon();
}

void UEnemyOverheadWidget::HandleAwarenessChanged(EEnemyAwareness NewState, AActor* Target)
{
	const EEnemyAwareness OldState = PreviousAwareness;
	PreviousAwareness = NewState;

	if (bDead)
	{
		return;
	}

	switch (NewState)
	{
	case EEnemyAwareness::Unaware:
		HideAwarenessIcon();
		break;

	case EEnemyAwareness::Searching:
		ShowAwarenessIcon(SearchingColor);
		break;

	case EEnemyAwareness::Alerted:
	case EEnemyAwareness::Attacking:
		// flash red only at the moment of discovery, not every time the fight goes Alerted <-> Attacking
		if (OldState == EEnemyAwareness::Unaware || OldState == EEnemyAwareness::Searching)
		{
			ShowAwarenessIcon(AlertedColor);
			if (AlertedIconDuration > 0.f)
			{
				GetWorld()->GetTimerManager().SetTimer(HideIconTimer, this, &ThisClass::HideAwarenessIcon, AlertedIconDuration, false);
			}
		}
		break;

	case EEnemyAwareness::Staggered:
		// keep whatever is showing
		break;
	}
}

void UEnemyOverheadWidget::ShowAwarenessIcon(const FLinearColor& Color)
{
	GetWorld()->GetTimerManager().ClearTimer(HideIconTimer);
	AwarenessIcon->SetColorAndOpacity(Color);
	AwarenessIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UEnemyOverheadWidget::HideAwarenessIcon()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(HideIconTimer);
	}
	AwarenessIcon->SetVisibility(ESlateVisibility::Hidden);
}
