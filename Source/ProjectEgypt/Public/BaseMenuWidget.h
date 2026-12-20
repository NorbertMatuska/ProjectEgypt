#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "BaseMenuWidget.generated.h"

/** Parent of the menus. Takes keyboard focus when shown and lets Escape press one of its buttons. */
UCLASS(Abstract)
class PROJECTEGYPT_API UBaseMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UBaseMenuWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeConstruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	// name of the button that Escape presses, e.g. ResumeButton
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Menu")
	FName EscapeButtonName;
};
