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

void UProjectEgyptGameInstance::SaveBeforeLeaving() {
	ASetCharacter* Player = Cast<ASetCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	SavePlayer(Player, false);
}


void UProjectEgyptGameInstance::SavePlayer(ASetCharacter* Player, bool bAsync)
{
	if (!Player || Player->IsDead() || Player->IsInCombat()) return;
	FPlayerPersistentState State = Player->CapturePersistentState();
	State.bHasTransform = true;
	UProjectEgyptSaveGame* Save = Cast<UProjectEgyptSaveGame>(UGameplayStatics::CreateSaveGameObject(UProjectEgyptSaveGame::StaticClass()));
	if (!Save) return;
	Save->PlayerState = State;
	LastSave = Save;
	if (bAsync) 
	{
		UGameplayStatics::AsyncSaveGameToSlot(Save, AutosaveSlotName, 0);
		UE_LOG(LogProjectEgyptAI, Log, TEXT("Autosave"));
	}
	else
	{
		UGameplayStatics::SaveGameToSlot(Save, AutosaveSlotName, 0);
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
	if (!HasSave() || LastSave->PlayerState.Level.IsNull()) return;
	StorePlayerState(LastSave->PlayerState);
	UGameplayStatics::OpenLevelBySoftObjectPtr(this, TSoftObjectPtr<UWorld>(LastSave->PlayerState.Level));
}

void UProjectEgyptGameInstance::NewGame()
{
	ClearPlayerState();
	UGameplayStatics::DeleteGameInSlot(AutosaveSlotName, 0);
	LastSave = nullptr;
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