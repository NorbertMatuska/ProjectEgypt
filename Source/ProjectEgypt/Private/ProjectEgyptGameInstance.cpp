#include "ProjectEgyptGameInstance.h"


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

