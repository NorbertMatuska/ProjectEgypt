// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ResourceComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnResourceChangedSignature, float, NewResourceValue, float, MaxResourceValue);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnResourceDepletedSignature);


UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class PROJECTEGYPT_API UResourceComponent : public UActorComponent
{
	GENERATED_BODY()

	UPROPERTY()
	float ResourceValue = 0.f;

protected:
	UPROPERTY(EditDefaultsOnly, Category = "Default", meta = (ClampMin = "0.0"))
	float MaxResourceValue = 100.f;

	UPROPERTY(EditDefaultsOnly, Category = "Default", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float StartingFraction = 1.f;

public:	
	// Sets default values for this component's properties
	UResourceComponent();

	UPROPERTY(BlueprintAssignable, Category = "Default")
	FOnResourceChangedSignature OnResourceChanged;
	UPROPERTY(BlueprintAssignable, Category = "Default")
	FOnResourceDepletedSignature OnResourceDepleted;

protected:
	// Called when the game starts
	virtual void BeginPlay() override;

public:
	UFUNCTION(BlueprintCallable)
	float GetResourceValue() const;

	UFUNCTION(BlueprintCallable)
	float GetMaxResourceValue() const;

	UFUNCTION(BlueprintCallable)
	void UpdateResourceValue(float Amount);

	UFUNCTION(BlueprintCallable)
	void SetResourceValue(float NewValue);
		
};
