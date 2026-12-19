#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "Async/Future.h"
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

	UFUNCTION(BlueprintCallable, Category = "Save")
	void SaveBeforeLeaving();
	void Autosave();
	void SavePlayer(ASetCharacter* Player, bool bAsync = true);
	void SaveAbilityProgress(ASetCharacter* Player, bool bReplaceUnlockedAbilities = false);

	UProjectEgyptSaveGame* GetLastSave() const;	

	UFUNCTION(BlueprintPure, Category = "Save")
	bool HasSave() const;

	UFUNCTION(BlueprintCallable, Category = "Save")
	void ContinueGame();

	UFUNCTION(BlueprintCallable, Category = "Save")
	void NewGame();

	UFUNCTION(BlueprintCallable, Category = "Save")
	void RespawnGame();

protected:
	virtual void Init() override;
	virtual void Shutdown() override;

private:
	void QueueSave(UProjectEgyptSaveGame* Save, bool bAsync = true);
	void PollSaveCompleted();
	void HandleSaveCompleted(const FString& Slot, int32 UserIndex, bool bSuccess);
	void FinishNewGame();
	UPROPERTY() TObjectPtr<UProjectEgyptSaveGame> ActiveSave;
	UPROPERTY() TObjectPtr<UProjectEgyptSaveGame> PendingSave;
	TFuture<bool> ActiveSaveTask;
	FTimerHandle SaveCompletionTimer;
	bool bNewGamePending = false;
	bool bHasPlayerState = false;
	UPROPERTY()
	FPlayerPersistentState StoredPlayerState;
	FTimerHandle AutosaveTimerHandle;
	UPROPERTY()
	TObjectPtr<UProjectEgyptSaveGame> LastSave;
};
