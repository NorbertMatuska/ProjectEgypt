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
	ResourceValue = MaxResourceValue;

	// ...
	
}

float UResourceComponent::GetResourceValue() const{
	return ResourceValue;
}
float UResourceComponent::GetMaxResourceValue() const {
	return MaxResourceValue;
}
void UResourceComponent::UpdateResourceValue(float ResourceDelta) {
	ResourceValue += ResourceDelta;
	ResourceValue = FMath::Clamp(ResourceValue, 0.0f , MaxResourceValue);
	OnResourceChanged.Broadcast(ResourceValue, MaxResourceValue);
	if (ResourceValue == 0.0f) {
		OnResourceDepleted.Broadcast();
	}
}