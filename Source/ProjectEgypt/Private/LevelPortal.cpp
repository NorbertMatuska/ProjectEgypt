#include "LevelPortal.h"
#include "ProjectEgypt.h"
#include "SetCharacter.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "Kismet/GameplayStatics.h"
#include "ProjectEgyptGameInstance.h"

// Sets default values
ALevelPortal::ALevelPortal()
{
 	// Set this actor to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = false;
	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	PortalMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PortalMesh"));
	RootComponent = PortalMesh;
	TriggerBox->SetupAttachment(PortalMesh);
	TriggerBox->SetCollisionProfileName(TEXT("Trigger"));
	ArrivalPoint = CreateDefaultSubobject<UArrowComponent>(TEXT("ArrivalPoint"));
	ArrivalPoint->SetupAttachment(PortalMesh);
}

// Called when the game starts or when spawned
void ALevelPortal::BeginPlay()
{
	Super::BeginPlay();
	
	TriggerBox->OnComponentBeginOverlap.AddDynamic(this, &ALevelPortal::OnTriggerBeginOverlap);
}

void ALevelPortal::OnTriggerBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult) 
{
	if (bIsTransitioning) return;

	ASetCharacter* Player = Cast<ASetCharacter>(OtherActor);
	if (!Player || Player->IsDead()) return;
	
	if (TargetLevel.IsNull())
	{
		UE_LOG(LogProjectEgyptAI, Warning, TEXT("Portal doesnt have any destination level set"));
		return;
	}

	bIsTransitioning = true;
	TravellingPlayer = Player;

	// the player must not die or walk away while the screen fades
	Player->SetCanBeDamaged(false);
	Player->DisableInput(Cast<APlayerController>(Player->GetController()));

	const float FadeTime = FMath::Max(0.05f, FadeOutTime);
	if (APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		// hold the black screen until the new level replaces this one
		Camera->StartCameraFade(0.f, 1.f, FadeTime, FLinearColor::Black, true, true);
	}

	GetWorldTimerManager().SetTimer(FadeTimerHandle, this, &ALevelPortal::OpenTargetLevel, FadeTime + 0.1f, false);
}

void ALevelPortal::OpenTargetLevel()
{
	ASetCharacter* Player = TravellingPlayer.Get();
	UProjectEgyptGameInstance* GameInstance = GetGameInstance<UProjectEgyptGameInstance>();
	if (GameInstance && Player)
	{
		FPlayerPersistentState State = Player->CapturePersistentState();
		State.bArriveAtPortal = true;
		GameInstance->StorePlayerState(State);
	}

	UGameplayStatics::OpenLevelBySoftObjectPtr(this, TargetLevel);
}