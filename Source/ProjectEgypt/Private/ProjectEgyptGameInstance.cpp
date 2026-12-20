#include "ProjectEgyptGameInstance.h"
#include "SetCharacter.h"
#include "Kismet/GameplayStatics.h"
#include "ProjectEgyptSaveGame.h"
#include "ProjectEgypt.h"
#include "Async/Async.h"


namespace
{
	const float AutosaveInterval = 10.f;
	const FString AutosaveSlotName = TEXT("Autosave");
	const FSoftObjectPath NewGameLevel(TEXT("/Game/Map_Hub/Map_Hub.Map_Hub"));
}

void UProjectEgyptGameInstance::Init()
{
	Super::Init();
	GetTimerManager().SetTimer(AutosaveTimerHandle, this, 
		&UProjectEgyptGameInstance::Autosave, AutosaveInterval, true);
	if (UGameplayStatics::DoesSaveGameExist(AutosaveSlotName, 0)) 
	{
		LastSave = Cast<UProjectEgyptSaveGame>(UGameplayStatics::LoadGameFromSlot(AutosaveSlotName, 0));
	}
}


void UProjectEgyptGameInstance::ClearPlayerState() 
{
	StoredPlayerState = FPlayerPersistentState();
	bHasPlayerState = false;
}

void UProjectEgyptGameInstance::Shutdown()
{
	GetTimerManager().ClearTimer(SaveCompletionTimer);
	if (ActiveSaveTask.IsValid() && !ActiveSaveTask.Get()) UE_LOG(LogProjectEgyptAI, Warning, TEXT("Could not finish saving player progress"));
	ActiveSave = nullptr;
	if (PendingSave) QueueSave(PendingSave, false);
	Super::Shutdown();
}

void UProjectEgyptGameInstance::StorePlayerState(const FPlayerPersistentState& State)
{
	StoredPlayerState = State;
	bHasPlayerState = true;
}

bool UProjectEgyptGameInstance::ConsumePlayerState(FPlayerPersistentState& Out) 
{
	if (!bHasPlayerState) return false;
	Out = StoredPlayerState;
	ClearPlayerState();
	return true;
}

void UProjectEgyptGameInstance::Autosave()
{
	ASetCharacter* Player = Cast<ASetCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	SavePlayer(Player);
}

void UProjectEgyptGameInstance::SaveBeforeLeaving() {
	ASetCharacter* Player = Cast<ASetCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	SavePlayer(Player, false);
}


void UProjectEgyptGameInstance::SavePlayer(ASetCharacter* Player, bool bAsync)
{
	if (!Player || Player->IsDead() || Player->IsInCombat() || bNewGamePending) return;
	FPlayerPersistentState State = Player->CapturePersistentState();
	if (LastSave) State.UnlockedAbilities.Append(LastSave->PlayerState.UnlockedAbilities);
	State.bHasTransform = true;
	UProjectEgyptSaveGame* Save = Cast<UProjectEgyptSaveGame>(UGameplayStatics::CreateSaveGameObject(UProjectEgyptSaveGame::StaticClass()));
	if (!Save) return;
	Save->PlayerState = State;
	QueueSave(Save, bAsync);
	if (bAsync) UE_LOG(LogProjectEgyptAI, Log, TEXT("Autosave"));
}

void UProjectEgyptGameInstance::SaveAbilityProgress(ASetCharacter* Player, bool bReplaceUnlockedAbilities)
{
	if (!Player || Player->IsDead() || bNewGamePending) return;
	UProjectEgyptSaveGame* Save = Cast<UProjectEgyptSaveGame>(UGameplayStatics::CreateSaveGameObject(UProjectEgyptSaveGame::StaticClass()));
	if (!Save) return;
	const FPlayerPersistentState Current = Player->CapturePersistentState();
	Save->PlayerState = LastSave ? LastSave->PlayerState : Current;
	if (!LastSave) Save->PlayerState.bHasTransform = true;
	// keep the safe respawn position while saving newly learned abilities immediately
	if (bReplaceUnlockedAbilities)
	{
		Save->PlayerState.UnlockedAbilities = Current.UnlockedAbilities;
		Save->PlayerState.CooldownsRemaining = Current.CooldownsRemaining;
		if (bHasPlayerState)
		{
			StoredPlayerState.UnlockedAbilities = Current.UnlockedAbilities;
			StoredPlayerState.SelectedOffensiveAbility = Current.SelectedOffensiveAbility;
			StoredPlayerState.CooldownsRemaining = Current.CooldownsRemaining;
		}
	}
	else Save->PlayerState.UnlockedAbilities.Append(Current.UnlockedAbilities);
	Save->PlayerState.SelectedOffensiveAbility = Current.SelectedOffensiveAbility;
	QueueSave(Save);
}

void UProjectEgyptGameInstance::QueueSave(UProjectEgyptSaveGame* Save, bool bAsync)
{
	LastSave = Save;
	if (!bAsync)
	{
		// finish the older write before the final save on quit can replace it
		GetTimerManager().ClearTimer(SaveCompletionTimer);
		if (ActiveSaveTask.IsValid() && !ActiveSaveTask.Get()) UE_LOG(LogProjectEgyptAI, Warning, TEXT("Could not finish saving player progress"));
		ActiveSaveTask = TFuture<bool>();
		ActiveSave = nullptr;
		PendingSave = nullptr;
		if (!UGameplayStatics::SaveGameToSlot(Save, AutosaveSlotName, 0)) UE_LOG(LogProjectEgyptAI, Warning, TEXT("Could not save player progress to %s"), *AutosaveSlotName);
		return;
	}
	if (ActiveSave)
	{
		PendingSave = Save;
		return;
	}
	TArray<uint8> Data;
	if (!UGameplayStatics::SaveGameToMemory(Save, Data)) return;
	ActiveSave = Save;
	// serialize objects on the game thread; only the byte write runs in the background
	ActiveSaveTask = Async(EAsyncExecution::ThreadPool, [Data = MoveTemp(Data)]()
	{
		return UGameplayStatics::SaveDataToSlot(Data, AutosaveSlotName, 0);
	});
	GetTimerManager().SetTimer(SaveCompletionTimer, this, &UProjectEgyptGameInstance::PollSaveCompleted, 0.05f, true);
}

void UProjectEgyptGameInstance::PollSaveCompleted()
{
	if (!ActiveSaveTask.IsValid() || !ActiveSaveTask.IsReady()) return;
	const bool bSuccess = ActiveSaveTask.Get();
	ActiveSaveTask = TFuture<bool>();
	GetTimerManager().ClearTimer(SaveCompletionTimer);
	HandleSaveCompleted(AutosaveSlotName, 0, bSuccess);
}

void UProjectEgyptGameInstance::HandleSaveCompleted(const FString& Slot, int32 UserIndex, bool bSuccess)
{
	ActiveSave = nullptr;
	if (!bSuccess) UE_LOG(LogProjectEgyptAI, Warning, TEXT("Could not save player progress to %s"), *Slot);
	if (bNewGamePending)
	{
		bNewGamePending = false;
		FinishNewGame();
		return;
	}
	if (PendingSave)
	{
		UProjectEgyptSaveGame* Next = PendingSave;
		PendingSave = nullptr;
		QueueSave(Next);
	}
}

UProjectEgyptSaveGame* UProjectEgyptGameInstance::GetLastSave() const
{
	return LastSave;
}

bool UProjectEgyptGameInstance::HasSave() const
{
	return LastSave != nullptr;
}

void UProjectEgyptGameInstance::ContinueGame()
{
	if (bNewGamePending || !HasSave() || LastSave->PlayerState.Level.IsNull()) return;
	StorePlayerState(LastSave->PlayerState);
	UGameplayStatics::OpenLevelBySoftObjectPtr(this, TSoftObjectPtr<UWorld>(LastSave->PlayerState.Level));
}

void UProjectEgyptGameInstance::NewGame()
{
	ClearPlayerState();
	PendingSave = nullptr;
	LastSave = nullptr;
	if (ActiveSave)
	{
		// finish the outstanding write before deleting the old save
		bNewGamePending = true;
		return;
	}
	FinishNewGame();
}

void UProjectEgyptGameInstance::FinishNewGame()
{
	UGameplayStatics::DeleteGameInSlot(AutosaveSlotName, 0);
	UGameplayStatics::DeleteGameInSlot(TEXT("Tutorial"), 0);
	UGameplayStatics::OpenLevelBySoftObjectPtr(this, TSoftObjectPtr<UWorld>(NewGameLevel));
}

void UProjectEgyptGameInstance::RespawnGame()
{
	if (!HasSave() || LastSave->PlayerState.Level.IsNull()) return;
	FPlayerPersistentState State = LastSave->PlayerState;
	State.bResetVitals = true;
	StorePlayerState(State);
	UGameplayStatics::OpenLevelBySoftObjectPtr(this, TSoftObjectPtr<UWorld>(LastSave->PlayerState.Level));
}
