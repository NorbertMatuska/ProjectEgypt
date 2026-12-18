#include "LevelPortal.h"
#include "ProjectEgypt.h"
#include "SetCharacter.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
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
	if (!Player) return;
	
	if (TargetLevel.IsNull())
	{
		UE_LOG(LogProjectEgyptAI, Warning, TEXT("Portal doesnt have any destination level set"));
		return;
	}

	bIsTransitioning = true;
	UProjectEgyptGameInstance* GameInstance = GetGameInstance<UProjectEgyptGameInstance>();
	if (GameInstance) 
	{
		GameInstance->StorePlayerState(Player->CapturePersistentState());
	}

	UGameplayStatics::OpenLevelBySoftObjectPtr(this, TargetLevel);
}