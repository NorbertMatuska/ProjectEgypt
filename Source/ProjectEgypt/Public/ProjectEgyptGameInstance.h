#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "PlayerPersistentState.h"
#include "ProjectEgyptGameInstance.generated.h"

class UProjectEgyptSaveGame;
class ASetCharacter;
UCLASS()
class PROJECTEGYPT_API UProjectEgyptGameInstance : public UGameInstance
{
	GENERATED_BODY()

public: 
	UFUNCTION(BlueprintCallable, Category = "Player State")
	void ClearPlayerState();

	void StorePlayerState(const FPlayerPersistentState& State);
	bool ConsumePlayerState(FPlayerPersistentState& Out);

	void Autosave();
	void SavePlayer(ASetCharacter* Player);

	UProjectEgyptSaveGame* GetLastSave() const;	

	UFUNCTION(BlueprintPure, Category = "Save")
	bool HasSave() const;

	UFUNCTION(BlueprintCallable, Category = "Save")
	void ContinueGame();

	UFUNCTION(BlueprintCallable, Category = "Save")
	void NewGame();

protected:
	virtual void Init() override;

private:
	bool bHasPlayerState = false;
	UPROPERTY()
	FPlayerPersistentState StoredPlayerState;
	FTimerHandle AutosaveTimerHandle;
	UPROPERTY()
	TObjectPtr<UProjectEgyptSaveGame> LastSave;
};
