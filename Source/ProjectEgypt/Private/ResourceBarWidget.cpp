// Fill out your copyright notice in the Description page of Project Settings.


#include "ResourceBarWidget.h"
#include "ResourceComponent.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"

void UResourceBarWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (TargetResourceComponent.IsValid())
	{
		TargetResourceComponent->OnResourceChanged.AddUniqueDynamic(this, &UResourceBarWidget::OnValueChanged);
		bHasResourceValue = false;
		OnValueChanged(TargetResourceComponent->GetResourceValue(), TargetResourceComponent->GetMaxResourceValue());
	}
}

void UResourceBarWidget::NativeDestruct()
{
	if (TargetResourceComponent.IsValid())
	{
		TargetResourceComponent->OnResourceChanged.RemoveDynamic(this, &UResourceBarWidget::OnValueChanged);
	}
	bHasResourceValue = false;
	bTrailActive = false;
	TrailDelayRemaining = 0.f;
	Super::NativeDestruct();
}

void UResourceBarWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	AdvanceTrail(InDeltaTime);
}

void UResourceBarWidget::AdvanceTrail(float DeltaTime)
{
	if (!bTrailActive || !FMath::IsFinite(DeltaTime) || DeltaTime <= 0.f)
	{
		return;
	}

	const float HoldTime = FMath::Min(TrailDelayRemaining, DeltaTime);
	TrailDelayRemaining -= HoldTime;
	const float DrainTime = DeltaTime - HoldTime;
	if (DrainTime > 0.f)
	{
		TrailPercent = FMath::FInterpConstantTo(TrailPercent, CurrentPercent, DrainTime, TrailDrainSpeed);
		if (FMath::IsNearlyEqual(TrailPercent, CurrentPercent))
		{
			TrailPercent = CurrentPercent;
			bTrailActive = false;
		}
	}
	if (ResourceTrailBar)
	{
		ResourceTrailBar->SetPercent(TrailPercent);
	}
}

void UResourceBarWidget::OnValueChanged(float NewResourceValue, float MaxResourceValue) {
	const bool bResourceDecreased = bHasResourceValue && NewResourceValue < LastResourceValue;
	LastResourceValue = NewResourceValue;
	const float NewPercent = FMath::IsFinite(NewResourceValue) && FMath::IsFinite(MaxResourceValue) && MaxResourceValue > 0.f
		? FMath::Clamp(NewResourceValue / MaxResourceValue, 0.f, 1.f) : 0.f;
	if (!bHasResourceValue)
	{
		// binding a bar should show its current value without a damage trail
		TrailPercent = NewPercent;
		TrailDelayRemaining = 0.f;
		bTrailActive = false;
		bHasResourceValue = true;
	}
	else if (NewPercent < CurrentPercent)
	{
		// further losses only move the destination; they never restart the hold
		if (!bTrailActive)
		{
			TrailDelayRemaining = TrailDelay;
		}
		bTrailActive = true;
	}
	CurrentPercent = NewPercent;
	TrailPercent = FMath::Max(TrailPercent, CurrentPercent);
	if (TrailPercent <= CurrentPercent)
	{
		bTrailActive = false;
		TrailDelayRemaining = 0.f;
	}
	if (ResourceProgressBar)
	{
		ResourceProgressBar->SetPercent(CurrentPercent);
	}
	if (ResourceTrailBar)
	{
		ResourceTrailBar->SetPercent(TrailPercent);
	}
	if (ResourceTextBlock)
	{
		ResourceTextBlock->SetText(FText::AsNumber(FMath::TruncToInt(NewResourceValue)));
	}
	if (bResourceDecreased)
	{
		ResourceDecreased();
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
	bHasResourceValue = false;
	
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
