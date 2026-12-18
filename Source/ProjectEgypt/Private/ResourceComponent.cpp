// Fill out your copyright notice in the Description page of Project Settings.


#include "ResourceComponent.h"

// Sets default values for this component's properties
UResourceComponent::UResourceComponent()
{
	// Set this component to be initialized when the game starts, and to be ticked every frame.  You can turn these features
	// off to improve performance if you don't need them.
	PrimaryComponentTick.bCanEverTick = false;

	// ...
}


// Called when the game starts
void UResourceComponent::BeginPlay()
{
	Super::BeginPlay();
	MaxResourceValue = FMath::IsFinite(MaxResourceValue) ? FMath::Max(0.f, MaxResourceValue) : 0.f;
	ResourceValue = MaxResourceValue * StartingFraction;

	// ...
	
}

float UResourceComponent::GetResourceValue() const{
	return ResourceValue;
}
float UResourceComponent::GetMaxResourceValue() const {
	return MaxResourceValue;
}
void UResourceComponent::UpdateResourceValue(float ResourceDelta) {
	if (!FMath::IsFinite(ResourceDelta))
	{
		return;
	}
	const float PreviousValue = ResourceValue;
	ResourceValue = FMath::Clamp(ResourceValue + ResourceDelta, 0.f, MaxResourceValue);
	OnResourceChanged.Broadcast(ResourceValue, MaxResourceValue);
	if (PreviousValue > 0.f && ResourceValue == 0.f) {
		OnResourceDepleted.Broadcast();
	}
}

void UResourceComponent::SetResourceValue(float NewValue)
{
	if (!FMath::IsFinite(NewValue))
	{
		return;
	}
	ResourceValue = FMath::Clamp(NewValue, 0.f, MaxResourceValue);
	OnResourceChanged.Broadcast(ResourceValue, MaxResourceValue);
}