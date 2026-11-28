// Fill out your copyright notice in the Description page of Project Settings.


#include "ResourceBarWidget.h"
#include "ResourceComponent.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"

void UResourceBarWidget::OnValueChanged(float NewResourceValue, float MaxResourceValue) {
	if (ResourceProgressBar)
	{
		ResourceProgressBar->SetPercent(MaxResourceValue > 0.f ? FMath::Clamp(NewResourceValue / MaxResourceValue, 0.f, 1.f) : 0.f);
	}
	if (ResourceTextBlock)
	{
		ResourceTextBlock->SetText(FText::AsNumber(FMath::TruncToInt(NewResourceValue)));
	}
}

void UResourceBarWidget::SetTargetResourceComponent(UResourceComponent* NewResourceComponent) {

	if (NewResourceComponent && NewResourceComponent == TargetResourceComponent) {
		return;
	}

	if (TargetResourceComponent.IsValid()) {
		(TargetResourceComponent->OnResourceChanged).RemoveDynamic(this, &UResourceBarWidget::OnValueChanged);
	}

	TargetResourceComponent = NewResourceComponent;
	
	if (TargetResourceComponent.IsValid()) {
		(TargetResourceComponent->OnResourceChanged).AddDynamic(this, &UResourceBarWidget::OnValueChanged);
	}

	if (TargetResourceComponent.IsValid())
	{
		OnValueChanged(TargetResourceComponent->GetResourceValue(), TargetResourceComponent->GetMaxResourceValue());
	}
	else
	{
		OnValueChanged(0.f, 0.f);
	}
}
