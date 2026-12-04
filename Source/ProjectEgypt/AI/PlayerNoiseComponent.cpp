#include "AI/PlayerNoiseComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Perception/AISense_Hearing.h"

// Sets default values for this component's properties
UPlayerNoiseComponent::UPlayerNoiseComponent()
{
	// Set this component to be initialized when the game starts, and to be ticked every frame.  You can turn these features
	// off to improve performance if you don't need them.
	PrimaryComponentTick.bCanEverTick = true;

	// ...
}


// Called when the game starts
void UPlayerNoiseComponent::BeginPlay()
{
	Super::BeginPlay();

	ACharacter* Player = Cast<ACharacter>(GetOwner());

	if (!Player) return;
	Player->LandedDelegate.AddDynamic(this, &UPlayerNoiseComponent::HandleLanded);
}


// Called every frame
void UPlayerNoiseComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	ACharacter* Player = Cast<ACharacter>(GetOwner());
	if (!Player) return;

	UCharacterMovementComponent* Movement = Player->GetCharacterMovement();
	if (!Movement) return;

	const float Speed = Movement->Velocity.Size2D();

	if (!Movement->IsMovingOnGround() || (Speed < MinNoiseSpeed))
	{
		TimeUntilNextStep = 0.f;
		return;
	}
	else 
	{
		TimeUntilNextStep -= DeltaTime;
		if (TimeUntilNextStep <= 0.f) {
			const float Loudness = FMath::GetMappedRangeValueClamped(FVector2D(250.f, 750.f), FVector2D(WalkLoudness, SprintLoudness), Speed);
			MakeNoiseEvent(Loudness, TEXT("Footstep"));
			TimeUntilNextStep = FootstepInterval;
		}
	}
}


void UPlayerNoiseComponent::MakeNoiseEvent(float Loudness, FName Tag) {
	APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn) return;

	UAISense_Hearing::ReportNoiseEvent(GetWorld(), Pawn->GetActorLocation(), Loudness, Pawn, 0.f, Tag);
}

void UPlayerNoiseComponent::HandleLanded(const FHitResult& Hit) {
	MakeNoiseEvent(LandLoudness, TEXT("Landing"));
}