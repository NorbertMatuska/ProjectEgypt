#include "ProjectEgyptGameInstance.h"
#include "SetCharacter.h"
#include "Kismet/GameplayStatics.h"
#include "ProjectEgyptSaveGame.h"
#include "ProjectEgypt.h"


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

void UProjectEgyptGameInstance::SavePlayer(ASetCharacter* Player)
{
	if (!Player || Player->IsDead() || Player->IsInCombat() || bNewGamePending) return;
	FPlayerPersistentState State = Player->CapturePersistentState();
	if (LastSave) State.UnlockedAbilities.Append(LastSave->PlayerState.UnlockedAbilities);
	State.bHasTransform = true;
	UProjectEgyptSaveGame* Save = Cast<UProjectEgyptSaveGame>(UGameplayStatics::CreateSaveGameObject(UProjectEgyptSaveGame::StaticClass()));
	if (!Save) return;
	Save->PlayerState = State;
	QueueSave(Save);
	UE_LOG(LogProjectEgyptAI, Log, TEXT("Autosave"));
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

void UProjectEgyptGameInstance::QueueSave(UProjectEgyptSaveGame* Save)
{
	LastSave = Save;
	if (ActiveSave)
	{
		PendingSave = Save;
		return;
	}
	ActiveSave = Save;
	UGameplayStatics::AsyncSaveGameToSlot(Save, AutosaveSlotName, 0,
		FAsyncSaveGameToSlotDelegate::CreateUObject(this, &UProjectEgyptGameInstance::HandleSaveCompleted));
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
	UGameplayStatics::OpenLevelBySoftObjectPtr(this, TSoftObjectPtr<UWorld>(NewGameLevel));
}
