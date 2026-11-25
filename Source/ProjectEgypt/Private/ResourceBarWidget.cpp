// Fill out your copyright notice in the Description page of Project Settings.


#include "ResourceBarWidget.h"
#include "ResourceComponent.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"

void UResourceBarWidget::OnValueChanged(float NewResourceValue, float MaxResourceValue) {
	ResourceProgressBar->SetPercent(NewResourceValue / MaxResourceValue);
	ResourceTextBlock->SetText(FText::FromString(FString::Printf(TEXT("%d"),static_cast<int32>(NewResourceValue))));
}

void UResourceBarWidget::SetTargetResourceComponent(UResourceComponent* NewResourceComponent) {

	if (NewResourceComponent == TargetResourceComponent) {
		return;
	}

	if (TargetResourceComponent.IsValid()) {
		(TargetResourceComponent->OnResourceChanged).RemoveDynamic(this, &UResourceBarWidget::OnValueChanged);
	}

	TargetResourceComponent = NewResourceComponent;
	
	if (TargetResourceComponent.IsValid()) {
		(TargetResourceComponent->OnResourceChanged).AddDynamic(this, &UResourceBarWidget::OnValueChanged);
	}

	//set default text value
	UResourceBarWidget::OnValueChanged(TargetResourceComponent->GetResourceValue(), TargetResourceComponent->GetMaxResourceValue());
}