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
	TWeakObjectPtr<UResourceComponent> TargetResourceComponent;

	UFUNCTION()
	void OnValueChanged(float NewResourceValue , float MaxResourceValue);

protected:
	UPROPERTY(BluePrintReadOnly, meta = (BindWidget))
	TObjectPtr<UProgressBar> ResourceProgressBar;

	UPROPERTY(BluePrintReadOnly, meta = (BindWidget))
	TObjectPtr<UTextBlock> ResourceTextBlock;

	UPROPERTY(BlueprintReadWrite)
	FColor ResourceColor;

public:
	UFUNCTION(BlueprintCallable)
	void SetTargetResourceComponent(UResourceComponent* NewResourceComponent);
	
};
