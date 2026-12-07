// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ResourceBarWidget.generated.h"

class UProgressBar;
class UTextBlock;
class UResourceComponent;

/**
 * 
 */
UCLASS()
class PROJECTEGYPT_API UResourceBarWidget : public UUserWidget
{
	GENERATED_BODY()
	friend class FResourceBarTrailTest;

	TWeakObjectPtr<UResourceComponent> TargetResourceComponent;
	float LastResourceValue = 0.f;
	float CurrentPercent = 0.f;
	float TrailPercent = 0.f;
	float TrailDelayRemaining = 0.f;
	bool bHasResourceValue = false;
	bool bTrailActive = false;
	void AdvanceTrail(float DeltaTime);

	UFUNCTION()
	void OnValueChanged(float NewResourceValue , float MaxResourceValue);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UFUNCTION(BlueprintImplementableEvent, Category = "Resource Bar")
	void ResourceDecreased();

	UPROPERTY(BluePrintReadOnly, meta = (BindWidget))
	TObjectPtr<UProgressBar> ResourceProgressBar;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> ResourceTrailBar;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Resource Trail", meta = (ClampMin = "0.0", Units = "s"))
	float TrailDelay = 0.5f;

	// fraction of the full bar drained per second
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Resource Trail", meta = (ClampMin = "0.01"))
	float TrailDrainSpeed = 0.6f;

	UPROPERTY(BluePrintReadOnly, meta = (BindWidget))
	TObjectPtr<UTextBlock> ResourceTextBlock;

public:
	UFUNCTION(BlueprintCallable)
	void SetTargetResourceComponent(UResourceComponent* NewResourceComponent);
	
};
