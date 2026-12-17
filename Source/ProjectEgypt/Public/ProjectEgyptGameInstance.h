#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "PlayerPersistentState.h"
#include "ProjectEgyptGameInstance.generated.h"

UCLASS()
class PROJECTEGYPT_API UProjectEgyptGameInstance : public UGameInstance
{
	GENERATED_BODY()

public: 
	UFUNCTION(BlueprintCallable, Category = "Player State")
	void ClearPlayerState();

	void StorePlayerState(const FPlayerPersistentState& State);
	bool ConsumePlayerState(FPlayerPersistentState& Out);
	

private:
	bool bHasPlayerState = false;
	UPROPERTY()
	FPlayerPersistentState StoredPlayerState;
};
