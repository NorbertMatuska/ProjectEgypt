#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "PlayerPersistentState.h"
#include "ProjectEgyptSaveGame.generated.h"

UCLASS()
class PROJECTEGYPT_API UProjectEgyptSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY() 
	FPlayerPersistentState PlayerState;
	UPROPERTY() 
	int32 SaveVersion = 1;
};
